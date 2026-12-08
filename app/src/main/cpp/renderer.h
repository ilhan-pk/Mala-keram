#pragma once
#include <bgfx/bgfx.h>

#include <vector>

#include "meshbuilder.h"
#include "vmath.h"

namespace jeep {

struct GpuMesh {
  bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
  bgfx::IndexBufferHandle ib = BGFX_INVALID_HANDLE;
  uint32_t indexCount = 0;
  bool valid() const { return bgfx::isValid(vb) && bgfx::isValid(ib) && indexCount > 0; }
};

enum View : bgfx::ViewId { kViewSky = 0, kViewWorld = 1, kViewUi = 2 };

// Immediate-mode batch of coloured triangles (used for HUD, sky, particles, shadows).
struct Batch {
  std::vector<Vertex> v;
  std::vector<uint16_t> i;
  void clear() { v.clear(); i.clear(); }
  bool full() const { return v.size() > 64000; }
  uint16_t add(float x, float y, float z, uint32_t col, float nx = 0.f, float ny = 1.f, float nz = 0.f) {
    v.push_back({x, y, z, nx, ny, nz, col});
    return static_cast<uint16_t>(v.size() - 1);
  }
  void tri(uint16_t a, uint16_t b, uint16_t c) { i.push_back(a); i.push_back(b); i.push_back(c); }
};

struct SceneLight {
  Vec3 sunDir{0.45f, 0.62f, 0.40f};      // towards the sun
  Vec3 sunColor{1.35f, 1.15f, 0.90f};    // linear
  Vec3 ambient{0.55f, 0.68f, 0.90f};     // sRGB sky colour
  Vec3 fogColor{0.70f, 0.79f, 0.90f};    // sRGB
  float fogDensity = 0.0055f;
};

class Renderer {
 public:
  bool init(void* nativeWindow, int w, int h);
  void shutdown();
  bool ready() const { return ready_; }
  void resize(int w, int h);
  int width() const { return w_; }
  int height() const { return h_; }
  bool homogeneousDepth() const;

  GpuMesh upload(const MeshData& m);
  void destroy(GpuMesh& m);

  // one frame: sky (view 0), world (view 1), UI (view 2)
  void beginFrame(const float* view, const float* proj, const Vec3& camPos, const SceneLight& light, float time);
  void drawLit(const GpuMesh& m, const Xform& xf, bool blend = false, float detail = 0.f);
  // world-space dynamic geometry with the flat shader (shadows, dust ...). Vertices are already in world space.
  void drawWorldBatch(const Batch& b, bool blend);
  // pixel-space batches; sky = view 0, ui = view 2
  void drawScreenBatch(bgfx::ViewId view, const Batch& b, bool blend);
  void endFrame();

 private:
  void applyLitUniforms(float detail);
  void submitBatch(bgfx::ViewId view, const Batch& b, uint64_t state);

  bool ready_ = false;
  int w_ = 0, h_ = 0;
  bgfx::VertexLayout layout_;
  bgfx::ProgramHandle progLit_ = BGFX_INVALID_HANDLE;
  bgfx::ProgramHandle progFlat_ = BGFX_INVALID_HANDLE;
  bgfx::UniformHandle uSunDir_ = BGFX_INVALID_HANDLE, uSunColor_ = BGFX_INVALID_HANDLE,
                      uAmbient_ = BGFX_INVALID_HANDLE, uFog_ = BGFX_INVALID_HANDLE,
                      uCam_ = BGFX_INVALID_HANDLE, uParams_ = BGFX_INVALID_HANDLE;
  SceneLight light_;
  Vec3 camPos_;
  float time_ = 0.f;
};

}  // namespace jeep
