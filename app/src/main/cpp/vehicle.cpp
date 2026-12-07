#include "vehicle.h"

namespace jeep {
namespace {

constexpr float kGravity = 9.81f;
constexpr float kSpring = 22000.f;
constexpr float kDampCompress = 3000.f;
constexpr float kDampRebound = 5200.f;

const float kGearRatio[6] = {0.f, 3.55f, 2.15f, 1.45f, 1.00f, 0.78f};
constexpr float kReverseRatio = 3.4f;
constexpr float kFinalDrive = 4.1f;

// Hull sample points (local space) for ground collisions: skid plate, bumpers, roll bar.
const Vec3 kHull[] = {
    {0.60f, -0.42f, 1.40f},  {-0.60f, -0.42f, 1.40f}, {0.60f, -0.42f, -1.40f}, {-0.60f, -0.42f, -1.40f},
    {0.f, -0.42f, 0.f},      {0.80f, -0.15f, 1.90f},  {-0.80f, -0.15f, 1.90f}, {0.80f, -0.15f, -1.85f},
    {-0.80f, -0.15f, -1.85f}, {0.72f, 0.90f, 0.45f},  {-0.72f, 0.90f, 0.45f},  {0.72f, 0.90f, -1.20f},
    {-0.72f, 0.90f, -1.20f}, {0.f, 0.45f, 1.70f},     {0.f, 0.45f, -1.80f},
};
constexpr int kHullCount = sizeof(kHull) / sizeof(kHull[0]);

// Points that push against trees / boulders (local z, radius)
const float kPropPoints[3][2] = {{1.45f, 0.85f}, {0.f, 0.95f}, {-1.45f, 0.85f}};

float smoothSign(float v, float width) { return clampf(v / width, -1.f, 1.f); }

float torqueCurve(float rpm) {
  if (rpm > 6300.f) return 0.f;
  const float x = clampf((rpm - 900.f) / 5300.f, 0.f, 1.f);
  return 290.f * (0.55f + 1.6f * x * (1.f - x));
}

}  // namespace

Vec3 Vehicle::wheelAttachLocal(int i) {
  const float x = (i & 1) ? 0.84f : -0.84f;
  const float z = (i < 2) ? 1.22f : -1.22f;
  return {x, 0.05f, z};
}

Xform Vehicle::body() const {
  Xform x;
  x.c0 = right_up_fwd[0];
  x.c1 = right_up_fwd[1];
  x.c2 = right_up_fwd[2];
  x.t = pos;
  return x;
}

int Vehicle::groundedCount() const {
  int n = 0;
  for (int i = 0; i < kWheels; ++i) n += grounded[i] ? 1 : 0;
  return n;
}

void Vehicle::reset(const Terrain& t, float x, float z, float heading) {
  const Xform r = makeRotY(heading);
  right_up_fwd[0] = r.c0;
  right_up_fwd[1] = r.c1;
  right_up_fwd[2] = r.c2;
  pos = Vec3(x, t.height(x, z) + kGroundOffset + 0.25f, z);
  vel = Vec3();
  omega = Vec3();
  for (int i = 0; i < kWheels; ++i) {
    suspLen[i] = 0.38f;
    prevSusp_[i] = 0.38f;
    spin[i] = 0.f;
    slip[i] = 0.f;
    grounded[i] = false;
    wet[i] = false;
  }
  steerAngle = 0.f;
  rpm = 900.f;
  gear = 1;
  upsideDownTime = 0.f;
  odometer = 0.f;
}

void Vehicle::resetUpright(const Terrain& t) {
  const Vec3 f = normalize(Vec3(right_up_fwd[2].x, 0.f, right_up_fwd[2].z));
  const float heading = std::atan2(f.x, f.z);
  const float x = pos.x, z = pos.z;
  const float keepOdo = odometer;
  reset(t, x, z, heading);
  pos.y += 0.6f;
  odometer = keepOdo;
}

// Finds the distance along `dir` (unit, pointing down-ish) at which the ray meets the heightfield.
bool Vehicle::groundRay(const Terrain& t, const Vec3& from, const Vec3& dir, float maxLen, float& outT) const {
  auto f = [&](float s) {
    const Vec3 p = from + dir * s;
    return p.y - t.height(p.x, p.z);
  };
  if (f(maxLen) > 0.f) return false;  // still above the ground at the end of the ray
  if (f(0.f) <= 0.f) {                 // already below ground at the start
    outT = 0.f;
    return true;
  }
  float lo = 0.f, hi = maxLen;
  for (int i = 0; i < 9; ++i) {
    const float mid = 0.5f * (lo + hi);
    if (f(mid) > 0.f) lo = mid; else hi = mid;
  }
  outT = 0.5f * (lo + hi);
  return true;
}

void Vehicle::update(const Terrain& t, const VehicleInput& in, float frameDt) {
  impact = 0.f;
  t.propsAround(pos.x, pos.z, props_);
  int steps = static_cast<int>(std::ceil(frameDt / (1.f / 120.f)));
  steps = steps < 1 ? 1 : (steps > 8 ? 8 : steps);
  const float dt = frameDt / static_cast<float>(steps);
  for (int s = 0; s < steps; ++s) step(t, in, dt);

  if (right_up_fwd[1].y < 0.25f && speedMs() < 2.5f) upsideDownTime += frameDt; else upsideDownTime = 0.f;
}

void Vehicle::step(const Terrain& t, const VehicleInput& in, float dt) {
  const Vec3 right = right_up_fwd[0], up = right_up_fwd[1], fwd = right_up_fwd[2];
  const float speed = length(vel);
  const float vLongBody = dot(vel, fwd);

  // ------------------------------------------------ steering (speed sensitive, smoothed)
  const float maxSteer = lerpf(0.62f, 0.17f, saturate(speed / 30.f));
  const float target = in.steer * maxSteer;
  const float rate = (std::fabs(target) < std::fabs(steerAngle) ? 2.6f : 1.5f) * dt;
  steerAngle += clampf(target - steerAngle, -rate, rate);

  // ------------------------------------------------ driver intent
  float driveCmd = 0.f, brakeCmd = 0.f;
  bool reverse = false;
  if (in.throttle > 0.02f) {
    if (vLongBody < -1.0f) brakeCmd = std::max(brakeCmd, in.throttle);
    else driveCmd = in.throttle;
  }
  if (in.brake > 0.02f) {
    if (vLongBody > 1.0f) brakeCmd = std::max(brakeCmd, in.brake);
    else if (in.throttle < 0.02f) { driveCmd = in.brake; reverse = true; }
  }
  const float rangeMul = in.lowRange ? 2.0f : 1.0f;

  // ------------------------------------------------ gearbox / engine speed
  float avgWheelSpeed = 0.f;
  int gcount = 0;
  for (int i = 0; i < kWheels; ++i) if (grounded[i]) { avgWheelSpeed += std::fabs(vLongBody); ++gcount; }
  const float wheelW = (gcount ? std::fabs(vLongBody) : 0.f) / kWheelRadius;  // rad/s
  shiftTimer_ -= dt;
  if (reverse) {
    gear = -1;
  } else {
    if (gear < 1) gear = 1;
    auto rpmOf = [&](int g) { return wheelW * kGearRatio[g] * kFinalDrive * rangeMul * 9.549f; };
    if (shiftTimer_ <= 0.f) {
      if (gear < 5 && rpmOf(gear) > 5300.f) { ++gear; shiftTimer_ = 0.35f; }
      else if (gear > 1 && rpmOf(gear) < 1900.f && rpmOf(gear - 1) < 5000.f) { --gear; shiftTimer_ = 0.35f; }
    }
  }
  const float ratio = (gear < 0 ? kReverseRatio : kGearRatio[gear]) * kFinalDrive * rangeMul;
  float targetRpm = wheelW * ratio * 9.549f;
  if (gcount == 0 || driveCmd > 0.f) targetRpm = std::max(targetRpm, 900.f + driveCmd * 2600.f * (gcount ? 0.f : 1.f));
  targetRpm = clampf(targetRpm, 900.f, 6500.f);
  rpm = lerpf(rpm, targetRpm, 1.f - std::exp(-dt * 10.f));
  throttleOut = driveCmd;

  float driveForce = 0.f;  // total at the contact patches (N), positive = push along wheel heading
  if (driveCmd > 0.f) {
    float limiter = 1.f;
    const float vmax = (reverse ? 9.f : 41.f) / rangeMul;
    if (std::fabs(vLongBody) > vmax) limiter = 0.f;
    driveForce = driveCmd * torqueCurve(rpm) * ratio * 0.88f / kWheelRadius * limiter;
    if (reverse) driveForce = -driveForce;
  }

  // ------------------------------------------------ forces
  Vec3 force(0.f, -kGravity * mass_, 0.f);
  Vec3 torque;
  const float waterY = t.waterLevel();
  int wetCount = 0;

  for (int i = 0; i < kWheels; ++i) {
    const Vec3 attach = body().point(wheelAttachLocal(i));
    float dist = 0.f;
    const float maxLen = kSuspMax + kWheelRadius;
    grounded[i] = groundRay(t, attach, -up, maxLen, dist);

    float s = kSuspMax;
    if (grounded[i]) s = dist - kWheelRadius;
    float extra = 0.f;
    if (s < 0.f) { extra = -s * 90000.f; s = 0.f; }
    suspLen[i] = s;

    const Vec3 wheelCentre = attach - up * s;
    wet[i] = wheelCentre.y < waterY + 0.1f;
    if (wet[i]) ++wetCount;

    if (!grounded[i]) {
      prevSusp_[i] = s;
      slip[i] *= 0.9f;
      spin[i] += (vLongBody / kWheelRadius + (in.handbrake && i >= 2 ? 0.f : driveCmd * (reverse ? -1.f : 1.f) * 25.f)) * dt;
      continue;
    }

    const Vec3 cp = attach - up * dist;
    contact[i] = cp;
    const float compression = kSuspMax - s;
    const float sVel = (s - prevSusp_[i]) / dt;
    prevSusp_[i] = s;
    float Fs = kSpring * compression - (sVel < 0.f ? kDampCompress : kDampRebound) * sVel + extra;
    Fs = clampf(Fs, 0.f, 4.f * mass_ * kGravity);

    const Vec3 gn = t.normal(cp.x, cp.z);
    const float mu = t.grip(cp.x, cp.z, cp.y) * (wet[i] ? 0.55f : 1.f);

    // wheel frame on the ground plane
    Vec3 wf = isFront(i) ? rotateAxis(fwd, up, steerAngle) : fwd;
    wf = normalize(wf - gn * dot(wf, gn));
    const Vec3 side = normalize(cross(gn, wf));

    const Vec3 r = cp - pos;
    const Vec3 vc = vel + cross(omega, r);
    const float vLong = dot(vc, wf), vLat = dot(vc, side);
    const float N = Fs;
    const float maxF = mu * N;

    float Fx = (gcount > 0 ? driveForce / static_cast<float>(gcount) : 0.f);
    const bool rearLocked = in.handbrake && i >= 2;
    float latMu = maxF;
    if (rearLocked) {
      Fx -= smoothSign(vLong, 0.4f) * maxF * 0.95f;
      latMu = maxF * 0.42f;
    }
    if (brakeCmd > 0.f) Fx -= smoothSign(vLong, 0.5f) * maxF * 0.92f * brakeCmd;
    if (driveCmd <= 0.f && brakeCmd <= 0.f) Fx -= smoothSign(vLong, 0.5f) * 220.f;  // engine braking
    Fx -= smoothSign(vLong, 0.3f) * 0.018f * N;                                    // rolling resistance

    float Fy = -vLat * (mass_ * 0.25f) * 11.f;
    Fy = clampf(Fy, -latMu, latMu);

    float slipAmt = 0.f;
    const float mag = std::sqrt(Fx * Fx + Fy * Fy);
    if (mag > maxF && mag > 1e-3f) {
      slipAmt = saturate((mag - maxF) / (maxF + 1.f) * 2.f + 0.35f);
      Fx *= maxF / mag;
      Fy *= maxF / mag;
    }
    slipAmt = std::max(slipAmt, saturate((std::fabs(vLat) - 2.5f) * 0.25f));
    slip[i] = lerpf(slip[i], slipAmt, 0.3f);

    const Vec3 F = up * Fs + wf * Fx + side * Fy;
    force += F;
    torque += cross(r, F);

    float w = vLong / kWheelRadius;
    if (rearLocked) w = 0.f;
    else if (driveForce != 0.f && slipAmt > 0.5f) w += (driveForce > 0.f ? 1.f : -1.f) * 18.f * slipAmt;
    spin[i] += w * dt;
  }

  // ------------------------------------------------ hull vs ground
  const Xform B = body();
  for (int k = 0; k < kHullCount; ++k) {
    const Vec3 p = B.point(kHull[k]);
    const float h = t.height(p.x, p.z);
    const float depth = h - p.y;
    if (depth <= 0.f) continue;
    const Vec3 n = t.normal(p.x, p.z);
    const Vec3 r = p - pos;
    const Vec3 vp = vel + cross(omega, r);
    const float vn = dot(vp, n);
    float Fn = depth * 70000.f - (vn < 0.f ? vn * 3200.f : 0.f);
    Fn = clampf(Fn, 0.f, 8.f * mass_ * kGravity);
    const Vec3 vt = vp - n * vn;
    Vec3 Ff = vt * -1800.f;
    const float fl = length(Ff);
    if (fl > 0.65f * Fn) Ff = Ff * (0.65f * Fn / fl);
    const Vec3 F = n * Fn + Ff;
    force += F;
    torque += cross(r, F);
    if (vn < -2.5f) impact = std::max(impact, -vn);
  }

  // ------------------------------------------------ hull vs trees / boulders
  for (const Prop& pr : props_) {
    for (int k = 0; k < 3; ++k) {
      const Vec3 p = B.point(Vec3(0.f, 0.f, kPropPoints[k][0]));
      if (p.y - 0.5f > pr.pos.y + pr.topHeight) continue;
      Vec3 d(p.x - pr.pos.x, 0.f, p.z - pr.pos.z);
      const float dl = length(d);
      const float minD = pr.radius + kPropPoints[k][1];
      if (dl >= minD) continue;
      const Vec3 n = dl > 1e-4f ? d / dl : Vec3(1.f, 0.f, 0.f);
      const Vec3 r = p - pos;
      const Vec3 vp = vel + cross(omega, r);
      const float vn = dot(vp, n);
      float Fn = (minD - dl) * 90000.f - (vn < 0.f ? vn * 5000.f : 0.f);
      Fn = clampf(Fn, 0.f, 10.f * mass_ * kGravity);
      const Vec3 F = n * Fn;
      force += F;
      torque += cross(r, F);
      if (vn < -1.5f) impact = std::max(impact, -vn);
    }
  }

  // ------------------------------------------------ drag (air + water)
  force -= vel * (1.1f * speed);
  if (wetCount) force -= vel * (450.f * static_cast<float>(wetCount));

  // ------------------------------------------------ integrate
  vel += force / mass_ * dt;
  const float Ix = mass_ / 12.f * (1.5f * 1.5f + 3.8f * 3.8f) * 1.3f;
  const float Iy = mass_ / 12.f * (1.8f * 1.8f + 3.8f * 3.8f) * 1.3f;
  const float Iz = mass_ / 12.f * (1.8f * 1.8f + 1.5f * 1.5f) * 1.8f;
  const Vec3 tl(dot(torque, right), dot(torque, up), dot(torque, fwd));
  omega += (right * (tl.x / Ix) + up * (tl.y / Iy) + fwd * (tl.z / Iz)) * dt;
  omega *= std::max(0.f, 1.f - 0.35f * dt);

  // keep numbers sane after violent collisions
  const float vl = length(vel);
  if (vl > 70.f) vel *= 70.f / vl;
  const float ol = length(omega);
  if (ol > 12.f) omega *= 12.f / ol;

  pos += vel * dt;
  odometer += vl * dt;

  const float ang = length(omega) * dt;
  if (ang > 1e-7f) {
    const Vec3 axis = omega / length(omega);
    for (int k = 0; k < 3; ++k) right_up_fwd[k] = rotateAxis(right_up_fwd[k], axis, ang);
  }
  Vec3 f = normalize(right_up_fwd[2]);
  Vec3 rt = cross(right_up_fwd[1], f);
  if (lengthSq(rt) < 1e-8f) rt = Vec3(1.f, 0.f, 0.f);
  rt = normalize(rt);
  right_up_fwd[2] = f;
  right_up_fwd[0] = rt;
  right_up_fwd[1] = cross(f, rt);
}

}  // namespace jeep
