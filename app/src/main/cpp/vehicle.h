#pragma once
#include <vector>

#include "terrain.h"
#include "vmath.h"

namespace jeep {

struct VehicleInput {
  float steer = 0.f;     // -1 (left) .. +1 (right)
  float throttle = 0.f;  // 0..1
  float brake = 0.f;     // 0..1 (also reverse when stopped)
  bool handbrake = false;
  bool lowRange = false;  // 4-LO transfer case: more torque, lower top speed
};

// Raycast-suspension 4x4 with a rigid-body chassis. 4 wheel rays against the heightfield,
// friction-circle tyres, automatic gearbox, hull + prop collisions.
class Vehicle {
 public:
  static constexpr int kWheels = 4;
  static constexpr float kWheelRadius = 0.40f;
  static constexpr float kSuspMax = 0.55f;   // full droop travel
  static constexpr float kGroundOffset = 0.73f;  // COM height above ground at rest (approx)

  void reset(const Terrain& t, float x, float z, float heading);
  void resetUpright(const Terrain& t);  // keeps position and heading, puts the jeep back on its wheels
  void update(const Terrain& t, const VehicleInput& in, float frameDt);

  Xform body() const;
  static Vec3 wheelAttachLocal(int i);
  Vec3 wheelCenterLocal(int i) const { return wheelAttachLocal(i) - Vec3(0.f, suspLen[i], 0.f); }
  static bool isFront(int i) { return i < 2; }

  float speedMs() const { return length(vel); }
  float speedKmh() const { return length(vel) * 3.6f; }
  float forwardSpeed() const { return dot(vel, right_up_fwd[2]); }
  int groundedCount() const;

  // ---- state (public for the renderer / audio / camera)
  Vec3 pos{0.f, 2.f, 0.f};
  Vec3 vel{0.f, 0.f, 0.f};
  Vec3 omega{0.f, 0.f, 0.f};
  Vec3 right_up_fwd[3] = {{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}};

  float suspLen[kWheels] = {0.4f, 0.4f, 0.4f, 0.4f};  // distance from attach point to wheel centre
  float spin[kWheels] = {0.f, 0.f, 0.f, 0.f};         // wheel rotation (rad), for rendering
  float slip[kWheels] = {0.f, 0.f, 0.f, 0.f};         // 0..1 how much the tyre is sliding / spinning
  bool grounded[kWheels] = {false, false, false, false};
  Vec3 contact[kWheels];                              // contact point on the ground (valid when grounded)
  bool wet[kWheels] = {false, false, false, false};   // wheel in the water
  float steerAngle = 0.f;

  float rpm = 900.f;
  int gear = 1;        // 1..5 forward, -1 reverse
  float throttleOut = 0.f;
  float impact = 0.f;  // strongest collision speed this frame (m/s), reset every update()
  float upsideDownTime = 0.f;
  float odometer = 0.f;  // metres driven

 private:
  void step(const Terrain& t, const VehicleInput& in, float dt);
  bool groundRay(const Terrain& t, const Vec3& from, const Vec3& dir, float maxLen, float& outT) const;

  std::vector<Prop> props_;
  float prevSusp_[kWheels] = {0.38f, 0.38f, 0.38f, 0.38f};
  float shiftTimer_ = 0.f;
  float mass_ = 1500.f;
};

}  // namespace jeep
