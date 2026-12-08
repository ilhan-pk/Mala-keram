#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "audio.h"
#include "hud.h"
#include "models.h"
#include "renderer.h"
#include "terrain.h"
#include "vehicle.h"

namespace jeep {

struct ChunkRequest { int cx, cz, cells, props; };
struct ChunkResult { int cx, cz, cells; MeshData mesh; };

// Builds terrain chunks on a worker thread so driving never hitches.
class ChunkStreamer {
 public:
  ~ChunkStreamer() { stop(); }
  void start(const Terrain* t);
  void stop();
  void setFocus(int cx, int cz) { fx_ = cx; fz_ = cz; }
  void request(const ChunkRequest& r);
  bool poll(ChunkResult& out);
  void clearPending();

 private:
  void run();
  const Terrain* terrain_ = nullptr;
  std::thread th_;
  std::mutex m_;
  std::condition_variable cv_;
  std::vector<ChunkRequest> pending_;
  std::deque<ChunkResult> done_;
  bool quit_ = false;
  std::atomic<int> fx_{0}, fz_{0};
};

struct Particle {
  Vec3 p, v;
  Vec3 col;
  float life = 0.f, maxLife = 1.f, size = 0.5f, grow = 1.f, alpha = 0.5f, gravity = 0.3f;
};

class Game {
 public:
  Game();
  ~Game();

  bool initGraphics(void* window, int w, int h);
  void termGraphics();
  bool hasGraphics() const { return renderer_.ready(); }
  void onPause();
  void onResume();
  // action: 0 down, 1 move, 2 up/cancel
  void touch(int action, int id, float x, float y);
  void frame(float dt, int w, int h);

 private:
  struct Chunk {
    GpuMesh mesh;
    int cells = 0;
    int requestedCells = 0;
  };
  static long long key(int x, int z) { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned int>(z); }

  void update(float dt);
  void updateCamera(float dt);
  void updateChunks();
  void updateParticles(float dt);
  void render();
  void drawSky();
  void buildShadow(Batch& out) const;
  void buildParticles(Batch& out) const;

  Terrain terrain_{1337u};
  Vehicle jeep_;
  Hud hud_;
  Audio audio_;
  Renderer renderer_;
  ChunkStreamer streamer_;

  GpuMesh bodyMesh_, wheelMesh_, waterMesh_;
  std::unordered_map<long long, Chunk> chunks_;
  std::vector<Pointer> pointers_;
  std::vector<Particle> particles_;
  uint32_t rng_ = 99u;

  // camera
  Vec3 camPos_{0.f, 5.f, -8.f}, camTarget_;
  float camYaw_ = 0.f, fov_ = 62.f, shake_ = 0.f;
  int camMode_ = 0;
  float viewM_[16], projM_[16];

  float time_ = 0.f;
  bool started_ = false;
  bool streamerRunning_ = false;
  int wPx_ = 0, hPx_ = 0;
  SceneLight light_;
  float fps_ = 60.f, frameMs_ = 16.6f;
  Canvas sky_;
  Batch shadowB_, dustB_;
};

}  // namespace jeep
