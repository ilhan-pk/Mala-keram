#include "renderer.h"

#include <bgfx/platform.h>

#include <cstring>

#include "fs_flat_essl.bin.h"
#include "fs_lit_essl.bin.h"
#include "vs_flat_essl.bin.h"
#include "vs_lit_essl.bin.h"

namespace jeep {
namespace {

// 2x MSAA is a good balance on mid-range phones; use BGFX_RESET_MSAA_X4 for the best edges.
constexpr uint32_t kResetFlags = BGFX_RESET_VSYNC | BGFX_RESET_MSAA_X2;

bgfx::ProgramHandle makeProgram(const uint8_t* vs, uint32_t vsSize, const uint8_t* fs, uint32_t fsSize) {
  const bgfx::ShaderHandle v = bgfx::createShader(bgfx::makeRef(vs, vsSize));
  const bgfx::ShaderHandle f = bgfx::createShader(bgfx::makeRef(fs, fsSize));
  return bgfx::createProgram(v, f, true);
}

}  // namespace

bool Renderer::init(void* window, int w, int h) {
  if (ready_) return true;
  bgfx::Init init;
  init.type = bgfx::RendererType::OpenGLES;
  init.platformData.nwh = window;
  init.resolution.width = static_cast<uint32_t>(w);
  init.resolution.height = static_cast<uint32_t>(h);
  init.resolution.reset = kResetFlags;
  if (!bgfx::init(init)) return false;
  w_ = w;
  h_ = h;

  layout_.begin()
      .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
      .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
      .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
      .end();

  progLit_ = makeProgram(vs_lit_essl, sizeof(vs_lit_essl), fs_lit_essl, sizeof(fs_lit_essl));
  progFlat_ = makeProgram(vs_flat_essl, sizeof(vs_flat_essl), fs_flat_essl, sizeof(fs_flat_essl));

  uSunDir_ = bgfx::createUniform("u_sunDir", bgfx::UniformType::Vec4);
  uSunColor_ = bgfx::createUniform("u_sunColor", bgfx::UniformType::Vec4);
  uAmbient_ = bgfx::createUniform("u_ambient", bgfx::UniformType::Vec4);
  uFog_ = bgfx::createUniform("u_fogColor", bgfx::UniformType::Vec4);
  uCam_ = bgfx::createUniform("u_camPos", bgfx::UniformType::Vec4);
  uParams_ = bgfx::createUniform("u_params", bgfx::UniformType::Vec4);

  bgfx::setViewClear(kViewSky, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x9db9dcff, 1.0f, 0);
  bgfx::setViewClear(kViewWorld, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
  bgfx::setViewMode(kViewUi, bgfx::ViewMode::Sequential);
  bgfx::setViewMode(kViewSky, bgfx::ViewMode::Sequential);
  ready_ = true;
  return true;
}

void Renderer::shutdown() {
  if (!ready_) return;
  bgfx::destroy(uSunDir_);
  bgfx::destroy(uSunColor_);
  bgfx::destroy(uAmbient_);
  bgfx::destroy(uFog_);
  bgfx::destroy(uCam_);
  bgfx::destroy(uParams_);
  bgfx::destroy(progLit_);
  bgfx::destroy(progFlat_);
  bgfx::shutdown();
  ready_ = false;
}

void Renderer::resize(int w, int h) {
  if (!ready_ || (w == w_ && h == h_)) return;
  w_ = w;
  h_ = h;
  bgfx::reset(static_cast<uint32_t>(w), static_cast<uint32_t>(h), kResetFlags);
}

bool Renderer::homogeneousDepth() const { return bgfx::getCaps()->homogeneousDepth; }

GpuMesh Renderer::upload(const MeshData& m) {
  GpuMesh g;
  if (m.empty()) return g;
  g.vb = bgfx::createVertexBuffer(bgfx::copy(m.v.data(), static_cast<uint32_t>(m.v.size() * sizeof(Vertex))), layout_);
  g.ib = bgfx::createIndexBuffer(bgfx::copy(m.i.data(), static_cast<uint32_t>(m.i.size() * sizeof(uint16_t))));
  g.indexCount = static_cast<uint32_t>(m.i.size());
  return g;
}

void Renderer::destroy(GpuMesh& m) {
  if (bgfx::isValid(m.vb)) bgfx::destroy(m.vb);
  if (bgfx::isValid(m.ib)) bgfx::destroy(m.ib);
  m = GpuMesh();
}

void Renderer::beginFrame(const float* view, const float* proj, const Vec3& camPos, const SceneLight& light, float time) {
  light_ = light;
  camPos_ = camPos;
  time_ = time;

  const uint16_t W = static_cast<uint16_t>(w_), H = static_cast<uint16_t>(h_);
  float ortho[16], ident[16];
  mtxOrtho(ortho, 0.f, static_cast<float>(w_), static_cast<float>(h_), 0.f, -1.f, 1.f, homogeneousDepth());
  identity4(ident);

  bgfx::setViewRect(kViewSky, 0, 0, W, H);
  bgfx::setViewRect(kViewWorld, 0, 0, W, H);
  bgfx::setViewRect(kViewUi, 0, 0, W, H);
  bgfx::setViewTransform(kViewSky, ident, ortho);
  bgfx::setViewTransform(kViewUi, ident, ortho);
  bgfx::setViewTransform(kViewWorld, view, proj);
  bgfx::touch(kViewSky);
  bgfx::touch(kViewWorld);
}

void Renderer::applyLitUniforms(float detail) {
  const float sd[4] = {light_.sunDir.x, light_.sunDir.y, light_.sunDir.z, 0.f};
  const float sc[4] = {light_.sunColor.x, light_.sunColor.y, light_.sunColor.z, 0.f};
  const float am[4] = {light_.ambient.x, light_.ambient.y, light_.ambient.z, 0.f};
  const float fg[4] = {light_.fogColor.x, light_.fogColor.y, light_.fogColor.z, light_.fogDensity};
  const float cp[4] = {camPos_.x, camPos_.y, camPos_.z, 0.f};
  const float pr[4] = {time_, detail, 0.f, 0.f};
  bgfx::setUniform(uSunDir_, sd);
  bgfx::setUniform(uSunColor_, sc);
  bgfx::setUniform(uAmbient_, am);
  bgfx::setUniform(uFog_, fg);
  bgfx::setUniform(uCam_, cp);
  bgfx::setUniform(uParams_, pr);
}

void Renderer::drawLit(const GpuMesh& m, const Xform& xf, bool blend, float detail) {
  if (!m.valid()) return;
  float mtx[16];
  toMat4(xf, mtx);
  bgfx::setTransform(mtx);
  applyLitUniforms(detail);
  bgfx::setVertexBuffer(0, m.vb);
  bgfx::setIndexBuffer(m.ib);
  uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;
  if (blend) state |= BGFX_STATE_BLEND_ALPHA;
  else state |= BGFX_STATE_WRITE_Z;
  bgfx::setState(state);
  bgfx::submit(kViewWorld, progLit_);
}

void Renderer::submitBatch(bgfx::ViewId view, const Batch& b, uint64_t state) {
  if (b.v.empty() || b.i.empty()) return;
  const uint32_t nv = static_cast<uint32_t>(b.v.size()), ni = static_cast<uint32_t>(b.i.size());
  if (bgfx::getAvailTransientVertexBuffer(nv, layout_) < nv || bgfx::getAvailTransientIndexBuffer(ni) < ni) return;
  bgfx::TransientVertexBuffer tvb;
  bgfx::TransientIndexBuffer tib;
  bgfx::allocTransientVertexBuffer(&tvb, nv, layout_);
  bgfx::allocTransientIndexBuffer(&tib, ni);
  std::memcpy(tvb.data, b.v.data(), nv * sizeof(Vertex));
  std::memcpy(tib.data, b.i.data(), ni * sizeof(uint16_t));
  bgfx::setVertexBuffer(0, &tvb);
  bgfx::setIndexBuffer(&tib);
  bgfx::setState(state);
  bgfx::submit(view, progFlat_);
}

void Renderer::drawWorldBatch(const Batch& b, bool blend) {
  uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;
  state |= blend ? BGFX_STATE_BLEND_ALPHA : BGFX_STATE_WRITE_Z;
  submitBatch(kViewWorld, b, state);
}

void Renderer::drawScreenBatch(bgfx::ViewId view, const Batch& b, bool blend) {
  uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA;
  if (blend) state |= BGFX_STATE_BLEND_ALPHA;
  submitBatch(view, b, state);
}

void Renderer::endFrame() { bgfx::frame(); }

}  // namespace jeep
