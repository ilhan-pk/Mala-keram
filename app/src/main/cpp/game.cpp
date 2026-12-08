#include "game.h"

#include <algorithm>
#include <cmath>

namespace jeep {
namespace {

constexpr int kViewChunks = 4;  // chunk radius that is kept loaded (x 64 m)

void transform4(const float* m, float x, float y, float z, float w, float* out) {
  for (int r = 0; r < 4; ++r) out[r] = m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r] * w;
}

}  // namespace

// ============================================================ ChunkStreamer
void ChunkStreamer::start(const Terrain* t) {
  terrain_ = t;
  quit_ = false;
  th_ = std::thread([this] { run(); });
}

void ChunkStreamer::stop() {
  {
    std::lock_guard<std::mutex> lk(m_);
    quit_ = true;
  }
  cv_.notify_all();
  if (th_.joinable()) th_.join();
}

void ChunkStreamer::request(const ChunkRequest& r) {
  {
    std::lock_guard<std::mutex> lk(m_);
    for (ChunkRequest& p : pending_) {
      if (p.cx == r.cx && p.cz == r.cz) { p = r; cv_.notify_one(); return; }
    }
    pending_.push_back(r);
  }
  cv_.notify_one();
}

bool ChunkStreamer::poll(ChunkResult& out) {
  std::lock_guard<std::mutex> lk(m_);
  if (done_.empty()) return false;
  out = std::move(done_.front());
  done_.pop_front();
  return true;
}

void ChunkStreamer::clearPending() {
  std::lock_guard<std::mutex> lk(m_);
  pending_.clear();
  done_.clear();
}

void ChunkStreamer::run() {
  for (;;) {
    ChunkRequest r;
    {
      std::unique_lock<std::mutex> lk(m_);
      cv_.wait(lk, [this] { return quit_ || !pending_.empty(); });
      if (quit_) return;
      // always build the chunk closest to the player first
      size_t best = 0;
      int bestD = 1 << 30;
      for (size_t i = 0; i < pending_.size(); ++i) {
        const int dx = pending_[i].cx - fx_.load(), dz = pending_[i].cz - fz_.load();
        const int d = std::max(std::abs(dx), std::abs(dz)) * 1000 + dx * dx + dz * dz;
        if (d < bestD) { bestD = d; best = i; }
      }
      r = pending_[best];
      pending_.erase(pending_.begin() + static_cast<long>(best));
    }
    ChunkResult res;
    res.cx = r.cx;
    res.cz = r.cz;
    res.cells = r.cells;
    terrain_->buildChunk(r.cx, r.cz, r.cells, r.props, res.mesh);
    {
      std::lock_guard<std::mutex> lk(m_);
      done_.push_back(std::move(res));
    }
  }
}

// ============================================================ Game
Game::Game() {
  light_.sunDir = Terrain::sunDir();
  identity4(viewM_);
  identity4(projM_);
}

Game::~Game() {
  streamer_.stop();
  audio_.stop();
}

bool Game::initGraphics(void* window, int w, int h) {
  if (!renderer_.init(window, w, h)) return false;
  wPx_ = w;
  hPx_ = h;

  bodyMesh_ = renderer_.upload(buildJeepBody());
  wheelMesh_ = renderer_.upload(buildJeepWheel());

  MeshData water;
  const float e = 1400.f, y = terrain_.waterLevel();
  const uint32_t wc = packColor(0.10f, 0.32f, 0.40f, 0.72f);
  water.v = {{-e, y, -e, 0, 1, 0, wc}, {-e, y, e, 0, 1, 0, wc}, {e, y, e, 0, 1, 0, wc}, {e, y, -e, 0, 1, 0, wc}};
  water.i = {0, 1, 2, 0, 2, 3};
  waterMesh_ = renderer_.upload(water);

  chunks_.clear();
  streamer_.clearPending();
  if (!streamerRunning_) {
    streamer_.start(&terrain_);
    streamerRunning_ = true;
  }
  if (!started_) {
    jeep_.reset(terrain_, 0.f, 0.f, 0.f);
    camYaw_ = 0.f;
    camPos_ = jeep_.pos + Vec3(0.f, 3.f, -8.f);
    camTarget_ = jeep_.pos;
    started_ = true;
  }
  hud_.layout(w, h);
  audio_.start();
  return true;
}

void Game::termGraphics() {
  if (!renderer_.ready()) return;
  for (auto& kv : chunks_) renderer_.destroy(kv.second.mesh);
  chunks_.clear();
  streamer_.clearPending();
  renderer_.destroy(bodyMesh_);
  renderer_.destroy(wheelMesh_);
  renderer_.destroy(waterMesh_);
  renderer_.shutdown();
}

void Game::onPause() { audio_.stop(); }
void Game::onResume() {
  if (renderer_.ready()) audio_.start();
}

void Game::touch(int action, int id, float x, float y) {
  auto it = std::find_if(pointers_.begin(), pointers_.end(), [id](const Pointer& p) { return p.id == id; });
  if (action == 0) {
    if (it == pointers_.end()) pointers_.push_back({id, x, y, true});
    else { it->x = x; it->y = y; it->fresh = true; }
  } else if (action == 1) {
    if (it != pointers_.end()) { it->x = x; it->y = y; }
  } else if (it != pointers_.end()) {
    pointers_.erase(it);
  }
}

void Game::frame(float dt, int w, int h) {
  if (!renderer_.ready()) return;
  if (w != wPx_ || h != hPx_) {
    wPx_ = w;
    hPx_ = h;
    renderer_.resize(w, h);
    hud_.layout(w, h);
  }
  if (dt > 0.0005f) {
    const float k = 0.06f;
    frameMs_ += (dt * 1000.f - frameMs_) * k;
    fps_ += (1.f / dt - fps_) * k;
  }
  dt = clampf(dt, 0.001f, 0.05f);
  update(dt);
  render();
}

void Game::update(float dt) {
  time_ += dt;
  const VehicleInput in = hud_.update(pointers_, dt);
  for (Pointer& p : pointers_) p.fresh = false;
  if (hud_.consumeReset()) jeep_.resetUpright(terrain_);
  if (hud_.consumeCamera()) camMode_ = (camMode_ + 1) % 3;
  if (jeep_.upsideDownTime > 4.f || jeep_.pos.y < terrain_.height(jeep_.pos.x, jeep_.pos.z) - 6.f) jeep_.resetUpright(terrain_);

  jeep_.update(terrain_, in, dt);

  float slipMax = 0.f;
  bool wetAny = false;
  for (int i = 0; i < Vehicle::kWheels; ++i) {
    if (jeep_.grounded[i]) slipMax = std::max(slipMax, jeep_.slip[i]);
    wetAny = wetAny || jeep_.wet[i];
  }
  audio_.setParams(jeep_.rpm, jeep_.throttleOut, jeep_.speedMs(), slipMax, wetAny);
  if (jeep_.impact > 0.f) audio_.impact(jeep_.impact);
  shake_ = std::max(shake_ * std::exp(-dt * 5.f), std::min(0.5f, jeep_.impact * 0.035f));

  updateCamera(dt);
  updateChunks();
  updateParticles(dt);
}

void Game::updateCamera(float dt) {
  const Xform B = jeep_.body();
  const float sp = jeep_.speedMs();
  Vec3 fwdH = normalize(Vec3(B.c2.x, 0.f, B.c2.z));
  Vec3 dir = fwdH;
  if (sp > 4.f && jeep_.forwardSpeed() > 0.f) {
    const Vec3 vh = normalize(Vec3(jeep_.vel.x, 0.f, jeep_.vel.z));
    dir = normalize(lerp(fwdH, vh, 0.4f));
  }
  const float targetYaw = std::atan2(dir.x, dir.z);
  camYaw_ += wrapPi(targetYaw - camYaw_) * (1.f - std::exp(-dt * (camMode_ == 2 ? 10.f : 2.6f)));
  const Vec3 d(std::sin(camYaw_), 0.f, std::cos(camYaw_));
  const Vec3 focus = jeep_.pos + Vec3(0.f, 0.9f, 0.f);

  Vec3 wantPos, look;
  if (camMode_ == 0) {
    wantPos = focus - d * 7.2f + Vec3(0.f, 2.7f, 0.f);
    look = focus + d * 3.f + Vec3(0.f, 0.3f, 0.f);
  } else if (camMode_ == 1) {
    wantPos = focus - d * 11.5f + Vec3(0.f, 5.0f, 0.f);
    look = focus + d * 2.f;
  } else {
    wantPos = B.point(Vec3(0.33f, 0.66f, 0.15f));
    look = wantPos + normalize(Vec3(d.x, 0.f, d.z) * 0.9f + B.c2 * 0.6f) * 14.f;
  }
  const float follow = camMode_ == 2 ? 1.f : 1.f - std::exp(-dt * 7.f);
  camPos_ = lerp(camPos_, wantPos, follow);
  camTarget_ = camMode_ == 2 ? look : lerp(camTarget_, look, 1.f - std::exp(-dt * 12.f));

  const float gh = terrain_.height(camPos_.x, camPos_.z) + 0.8f;
  if (camPos_.y < gh && camMode_ != 2) camPos_.y = gh;
  if (shake_ > 0.001f) {
    camPos_.x += std::sin(time_ * 61.f) * shake_ * 0.15f;
    camPos_.y += std::sin(time_ * 73.f + 1.f) * shake_ * 0.15f;
  }
  const float baseFov = camMode_ == 2 ? 74.f : 62.f;
  fov_ = lerpf(fov_, baseFov + saturate(sp / 35.f) * 14.f, 1.f - std::exp(-dt * 3.f));
}

void Game::updateChunks() {
  const int pcx = static_cast<int>(std::floor(jeep_.pos.x / Terrain::kChunk));
  const int pcz = static_cast<int>(std::floor(jeep_.pos.z / Terrain::kChunk));
  streamer_.setFocus(pcx, pcz);

  for (int dz = -kViewChunks; dz <= kViewChunks; ++dz) {
    for (int dx = -kViewChunks; dx <= kViewChunks; ++dx) {
      const int d = std::max(std::abs(dx), std::abs(dz));
      const int cells = d <= 1 ? 40 : (d <= 3 ? 20 : 10);
      Chunk& c = chunks_[key(pcx + dx, pcz + dz)];
      if (c.cells != cells && c.requestedCells != cells) {
        streamer_.request({pcx + dx, pcz + dz, cells, d <= 1 ? 2 : (d <= 3 ? 1 : 0)});
        c.requestedCells = cells;
      }
    }
  }

  ChunkResult r;
  for (int uploads = 0; uploads < 2 && streamer_.poll(r);) {
    auto it = chunks_.find(key(r.cx, r.cz));
    if (it == chunks_.end()) continue;  // chunk was dropped while it was being built
    renderer_.destroy(it->second.mesh);
    it->second.mesh = renderer_.upload(r.mesh);
    it->second.cells = r.cells;
    ++uploads;
  }

  for (auto it = chunks_.begin(); it != chunks_.end();) {
    const int cx = static_cast<int>(it->first >> 32);
    const int cz = static_cast<int>(static_cast<unsigned int>(it->first & 0xFFFFFFFFll));
    if (std::max(std::abs(cx - pcx), std::abs(cz - pcz)) > kViewChunks + 1) {
      renderer_.destroy(it->second.mesh);
      it = chunks_.erase(it);
    } else {
      ++it;
    }
  }
}

void Game::updateParticles(float dt) {
  auto rnd = [this]() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return static_cast<float>(rng_ >> 8) / 16777216.f;
  };
  const float sp = jeep_.speedMs();
  const Xform B = jeep_.body();
  const Vec3 fwdH = normalize(Vec3(B.c2.x, 0.f, B.c2.z));
  for (int i = 0; i < Vehicle::kWheels; ++i) {
    if (!jeep_.grounded[i]) continue;
    const bool wet = jeep_.wet[i];
    float rate = std::min(70.f, sp * 0.9f + jeep_.slip[i] * 50.f);
    if (wet) rate = std::min(90.f, sp * 3.f);
    if (sp < 0.5f && jeep_.slip[i] < 0.3f) continue;
    float n = rate * dt;
    int count = static_cast<int>(n);
    if (rnd() < n - static_cast<float>(count)) ++count;
    for (int k = 0; k < count && particles_.size() < 600; ++k) {
      Particle p;
      p.p = jeep_.contact[i] + Vec3(0.f, 0.12f, 0.f);
      const Vec3 side(fwdH.z, 0.f, -fwdH.x);
      p.v = jeep_.vel * 0.12f - fwdH * (0.5f + rnd()) + side * ((rnd() - 0.5f) * 2.4f) + Vec3(0.f, 0.6f + rnd() * (wet ? 3.f : 1.2f), 0.f);
      if (wet) {
        p.col = Vec3(0.85f, 0.92f, 0.97f);
        p.gravity = -9.f;
        p.maxLife = 0.6f + rnd() * 0.4f;
        p.size = 0.10f + rnd() * 0.10f;
        p.grow = 0.2f;
        p.alpha = 0.55f;
      } else {
        const float g = terrain_.grip(jeep_.contact[i].x, jeep_.contact[i].z, jeep_.contact[i].y);
        p.col = g > 0.93f ? Vec3(0.46f, 0.42f, 0.28f) : Vec3(0.60f, 0.48f, 0.34f);
        p.gravity = 0.35f;
        p.maxLife = 0.9f + rnd() * 0.9f;
        p.size = 0.28f + rnd() * 0.25f;
        p.grow = 1.6f;
        p.alpha = 0.40f;
      }
      p.life = 0.f;
      particles_.push_back(p);
    }
  }
  for (size_t i = 0; i < particles_.size();) {
    Particle& p = particles_[i];
    p.life += dt;
    if (p.life >= p.maxLife) {
      particles_[i] = particles_.back();
      particles_.pop_back();
      continue;
    }
    p.v.y += p.gravity * dt;
    p.v = p.v * std::max(0.f, 1.f - 1.6f * dt);
    p.p += p.v * dt;
    ++i;
  }
}

void Game::buildShadow(Batch& out) const {
  const Xform B = jeep_.body();
  const Vec3 f = normalize(Vec3(B.c2.x, 0.f, B.c2.z));
  const Vec3 r(f.z, 0.f, -f.x);
  const float gh = terrain_.height(jeep_.pos.x, jeep_.pos.z);
  const float clearance = jeep_.pos.y - gh - Vehicle::kGroundOffset;
  const float fade = saturate(1.f - clearance / 2.5f);
  if (fade < 0.02f) return;
  constexpr int N = 7;
  for (int j = 0; j < N; ++j) {
    for (int i = 0; i < N; ++i) {
      const float u = static_cast<float>(i) / (N - 1) * 2.f - 1.f;
      const float v = static_cast<float>(j) / (N - 1) * 2.f - 1.f;
      const Vec3 p = jeep_.pos + r * (u * 1.35f) + f * (v * 2.55f);
      const float e = std::min(1.f, u * u + v * v);
      const float a = 0.55f * fade * (1.f - e) * (1.f - e);
      out.add(p.x, terrain_.height(p.x, p.z) + 0.07f, p.z, packColor(0.f, 0.f, 0.f, a));
    }
  }
  for (int j = 0; j < N - 1; ++j) {
    for (int i = 0; i < N - 1; ++i) {
      const uint16_t a = static_cast<uint16_t>(j * N + i), b = static_cast<uint16_t>(a + 1);
      const uint16_t c = static_cast<uint16_t>(a + N), d = static_cast<uint16_t>(c + 1);
      out.tri(a, c, b);
      out.tri(b, c, d);
    }
  }
}

void Game::buildParticles(Batch& out) const {
  const Vec3 right(viewM_[0], viewM_[4], viewM_[8]);
  const Vec3 up(viewM_[1], viewM_[5], viewM_[9]);
  for (const Particle& p : particles_) {
    if (out.full()) break;
    const float t = p.life / p.maxLife;
    const float s = p.size + p.grow * t * p.size;
    const float a = p.alpha * (1.f - t) * (1.f - t);
    const uint32_t col = packColor(p.col, a);
    const Vec3 r = right * s, u = up * s;
    const uint16_t i0 = out.add(p.p.x - r.x - u.x, p.p.y - r.y - u.y, p.p.z - r.z - u.z, col);
    const uint16_t i1 = out.add(p.p.x + r.x - u.x, p.p.y + r.y - u.y, p.p.z + r.z - u.z, col);
    const uint16_t i2 = out.add(p.p.x + r.x + u.x, p.p.y + r.y + u.y, p.p.z + r.z + u.z, col);
    const uint16_t i3 = out.add(p.p.x - r.x + u.x, p.p.y - r.y + u.y, p.p.z - r.z + u.z, col);
    out.tri(i0, i1, i2);
    out.tri(i0, i2, i3);
  }
}

void Game::drawSky() {
  const float W = static_cast<float>(renderer_.width()), H = static_cast<float>(renderer_.height());
  Canvas& c = sky_;
  c.clear();
  const uint32_t top = packColor(0.17f, 0.38f, 0.76f), mid = packColor(light_.fogColor), low = packColor(light_.fogColor);
  c.quadGrad(0.f, 0.f, W, H * 0.62f, top, mid);
  c.quadGrad(0.f, H * 0.62f, W, H * 0.38f, mid, low);

  // sun disc + halo, projected from its direction
  const Vec3 sp = camPos_ + light_.sunDir * 1000.f;
  float v[4], clip[4];
  transform4(viewM_, sp.x, sp.y, sp.z, 1.f, v);
  transform4(projM_, v[0], v[1], v[2], v[3], clip);
  if (clip[3] > 0.1f) {
    const float sx = (clip[0] / clip[3] * 0.5f + 0.5f) * W;
    const float sy = (1.f - (clip[1] / clip[3] * 0.5f + 0.5f)) * H;
    c.disc(sx, sy, H * 0.40f, 28, packColor(1.f, 0.93f, 0.75f, 0.30f), packColor(1.f, 0.93f, 0.75f, 0.f));
    c.disc(sx, sy, H * 0.10f, 24, packColor(1.f, 0.96f, 0.85f, 0.85f), packColor(1.f, 0.93f, 0.78f, 0.f));
    c.disc(sx, sy, H * 0.028f, 20, packColor(1.f, 1.f, 0.95f, 1.f), packColor(1.f, 1.f, 0.95f, 1.f));
  }
  // soft drifting clouds on a distant dome, projected like the sun
  for (int k = 0; k < 9; ++k) {
    const float a = static_cast<float>(k) * 0.7f + time_ * 0.004f * (1.f + 0.2f * static_cast<float>(k % 3));
    const float el = 0.16f + 0.10f * static_cast<float>((k * 5) % 4);
    const Vec3 dir(std::cos(a) * std::cos(el), std::sin(el), std::sin(a) * std::cos(el));
    const Vec3 cp = camPos_ + dir * 1000.f;
    transform4(viewM_, cp.x, cp.y, cp.z, 1.f, v);
    transform4(projM_, v[0], v[1], v[2], v[3], clip);
    if (clip[3] < 0.1f) continue;
    const float cx = (clip[0] / clip[3] * 0.5f + 0.5f) * W;
    const float cy = (1.f - (clip[1] / clip[3] * 0.5f + 0.5f)) * H;
    if (cx < -H || cx > W + H) continue;
    const float sz = H * (0.10f + 0.03f * static_cast<float>(k % 3));
    for (int b = 0; b < 3; ++b) {
      const float ox = (static_cast<float>(b) - 1.f) * sz * 0.8f;
      c.disc(cx + ox, cy + (b == 1 ? -sz * 0.12f : 0.f), sz * (b == 1 ? 1.0f : 0.75f), 14, packColor(1.f, 1.f, 1.f, 0.30f), packColor(1.f, 1.f, 1.f, 0.f));
    }
  }
  renderer_.drawScreenBatch(kViewSky, c.b, true);
}

void Game::render() {
  const float aspect = static_cast<float>(renderer_.width()) / static_cast<float>(std::max(1, renderer_.height()));
  mtxProj(projM_, fov_, aspect, 0.15f, 900.f, renderer_.homogeneousDepth());
  mtxLookAt(viewM_, camPos_, camTarget_);
  renderer_.beginFrame(viewM_, projM_, camPos_, light_, time_);
  drawSky();

  // terrain chunks: view-cone culling against a bounding sphere (no per-frame allocations)
  const Vec3 camFwd = normalize(camTarget_ - camPos_);
  const Vec3 camRight = normalize(cross(camFwd, Vec3(0.f, 1.f, 0.f)));
  const Vec3 camUp = cross(camRight, camFwd);
  const float tanV = std::tan(fov_ * kPi / 360.f), tanH = tanV * aspect;
  const float R = Terrain::kChunk * 0.72f + 45.f;  // half diagonal + height margin
  Xform ident;
  for (const auto& kv : chunks_) {
    if (!kv.second.mesh.valid()) continue;
    const int cx = static_cast<int>(kv.first >> 32);
    const int cz = static_cast<int>(static_cast<unsigned int>(kv.first & 0xFFFFFFFFll));
    const Vec3 c((static_cast<float>(cx) + 0.5f) * Terrain::kChunk - camPos_.x, 0.f, (static_cast<float>(cz) + 0.5f) * Terrain::kChunk - camPos_.z);
    const float zc = dot(c, camFwd);
    const float dist = std::sqrt(c.x * c.x + c.z * c.z);
    if (dist > R + 20.f) {  // always keep the chunk the camera is inside of
      if (zc < -R) continue;
      const float zz = std::max(zc, 0.f);
      if (std::fabs(dot(c, camRight)) > zz * tanH + R * 1.15f) continue;
    }
    (void)camUp;
    renderer_.drawLit(kv.second.mesh, ident, false, 1.f);
  }

  // jeep
  const Xform B = jeep_.body();
  renderer_.drawLit(bodyMesh_, B);
  for (int i = 0; i < Vehicle::kWheels; ++i) {
    Xform local = makeTranslate(jeep_.wheelCenterLocal(i));
    if (Vehicle::isFront(i)) local = local * makeRotY(jeep_.steerAngle);
    local = local * makeRotX(std::fmod(jeep_.spin[i], 2.f * kPi));
    renderer_.drawLit(wheelMesh_, B * local);
  }

  // blended things last: shadow, water, particles
  shadowB_.clear();
  buildShadow(shadowB_);
  renderer_.drawWorldBatch(shadowB_, true);

  const float snap = 50.f;
  renderer_.drawLit(waterMesh_, makeTranslate(Vec3(std::floor(camPos_.x / snap) * snap, 0.f, std::floor(camPos_.z / snap) * snap)), true);

  dustB_.clear();
  buildParticles(dustB_);
  renderer_.drawWorldBatch(dustB_, true);

  HudState hs;
  hs.speedKmh = jeep_.speedKmh();
  hs.rpm = jeep_.rpm;
  hs.gear = jeep_.gear;
  hs.lowRange = hud_.lowRange();
  hs.odometerKm = jeep_.odometer / 1000.f;
  hs.cameraMode = camMode_;
  hs.fps = fps_;
  hs.frameMs = frameMs_;
  hud_.draw(renderer_, hs);

  renderer_.endFrame();
}

}  // namespace jeep
