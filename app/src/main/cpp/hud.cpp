#include "hud.h"

#include <cstdio>
#include <cstring>

#include "font_data.h"

namespace jeep {
namespace {

uint32_t rgba(float r, float g, float b, float a) { return packColor(r, g, b, a); }
uint32_t rgba(const Vec3& c, float a) { return packColor(c.x, c.y, c.z, a); }

const Vec3 kCyan(0.20f, 0.88f, 1.00f);
const Vec3 kGreen(0.25f, 0.95f, 0.55f);
const Vec3 kRed(1.00f, 0.32f, 0.30f);
const Vec3 kAmber(1.00f, 0.72f, 0.20f);
const Vec3 kBlue(0.35f, 0.62f, 1.00f);
const Vec3 kWhite(1.f, 1.f, 1.f);

const float* findGlyph(char c) {
  for (const StrokeGlyph& g : kStrokeFont) if (g.c == c) return g.pts;
  return nullptr;
}

constexpr float kDeg = kPi / 180.f;

}  // namespace

// ------------------------------------------------------------------ Canvas
void Canvas::quad(float x, float y, float w, float h, uint32_t col) {
  if (b.full()) return;
  const uint16_t a = b.add(x, y, 0.f, col), bb = b.add(x + w, y, 0.f, col);
  const uint16_t c = b.add(x + w, y + h, 0.f, col), d = b.add(x, y + h, 0.f, col);
  b.tri(a, bb, c);
  b.tri(a, c, d);
}

void Canvas::quadGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
  if (b.full()) return;
  const uint16_t a = b.add(x, y, 0.f, top), bb = b.add(x + w, y, 0.f, top);
  const uint16_t c = b.add(x + w, y + h, 0.f, bottom), d = b.add(x, y + h, 0.f, bottom);
  b.tri(a, bb, c);
  b.tri(a, c, d);
}

void Canvas::tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t col) {
  if (b.full()) return;
  b.tri(b.add(x0, y0, 0.f, col), b.add(x1, y1, 0.f, col), b.add(x2, y2, 0.f, col));
}

void Canvas::roundRect(float x, float y, float w, float h, float r, uint32_t col) {
  r = std::min(r, std::min(w, h) * 0.5f);
  quad(x + r, y, w - 2.f * r, h, col);
  quad(x, y + r, r, h - 2.f * r, col);
  quad(x + w - r, y + r, r, h - 2.f * r, col);
  const float cs[4][2] = {{x + r, y + r}, {x + w - r, y + r}, {x + w - r, y + h - r}, {x + r, y + h - r}};
  for (int k = 0; k < 4; ++k) disc(cs[k][0], cs[k][1], r, 8, col, col);
}

void Canvas::line(float x0, float y0, float x1, float y1, float thick, uint32_t col) {
  if (b.full()) return;
  const float dx = x1 - x0, dy = y1 - y0;
  const float l = std::sqrt(dx * dx + dy * dy);
  if (l < 1e-4f) return;
  const float nx = -dy / l * thick * 0.5f, ny = dx / l * thick * 0.5f;
  const uint16_t a = b.add(x0 + nx, y0 + ny, 0.f, col), bb = b.add(x1 + nx, y1 + ny, 0.f, col);
  const uint16_t c = b.add(x1 - nx, y1 - ny, 0.f, col), d = b.add(x0 - nx, y0 - ny, 0.f, col);
  b.tri(a, bb, c);
  b.tri(a, c, d);
}

void Canvas::disc(float cx, float cy, float r, int seg, uint32_t centre, uint32_t edge) {
  if (b.full()) return;
  const uint16_t c0 = b.add(cx, cy, 0.f, centre);
  const uint16_t first = static_cast<uint16_t>(b.v.size());
  for (int i = 0; i < seg; ++i) {
    const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(seg);
    b.add(cx + r * std::cos(a), cy + r * std::sin(a), 0.f, edge);
  }
  for (int i = 0; i < seg; ++i) b.tri(c0, static_cast<uint16_t>(first + i), static_cast<uint16_t>(first + (i + 1) % seg));
}

// angles in radians, mathematical orientation (counter-clockwise, y up on screen)
void Canvas::arc(float cx, float cy, float rIn, float rOut, float a0, float a1, int seg, uint32_t col) {
  if (b.full() || seg < 1) return;
  const uint16_t first = static_cast<uint16_t>(b.v.size());
  for (int i = 0; i <= seg; ++i) {
    const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(seg);
    const float c = std::cos(a), s = -std::sin(a);
    b.add(cx + rIn * c, cy + rIn * s, 0.f, col);
    b.add(cx + rOut * c, cy + rOut * s, 0.f, col);
  }
  for (int i = 0; i < seg; ++i) {
    const uint16_t k = static_cast<uint16_t>(first + 2 * i);
    b.tri(k, static_cast<uint16_t>(k + 1), static_cast<uint16_t>(k + 2));
    b.tri(static_cast<uint16_t>(k + 1), static_cast<uint16_t>(k + 3), static_cast<uint16_t>(k + 2));
  }
}

float Canvas::textWidth(const char* s, float px) const {
  const size_t n = std::strlen(s);
  return n ? (static_cast<float>(n) * 6.f - 2.f) * px : 0.f;
}

void Canvas::text(const char* s, float x, float y, float px, uint32_t col, bool centred) {
  if (centred) x -= textWidth(s, px) * 0.5f;
  const float thick = std::max(1.f, px * 0.95f);
  const bool joints = thick >= 2.5f;
  for (; *s; ++s) {
    if (const float* p = findGlyph(*s)) {
      float px0 = 0.f, py0 = 0.f;
      bool have = false;
      for (; p[0] > -1.5f; p += 2) {
        if (p[0] < -0.5f) { have = false; continue; }  // stroke end
        const float X = x + p[0] * px, Y = y + p[1] * px;
        if (have) line(px0, py0, X, Y, thick, col);
        if (joints) disc(X, Y, thick * 0.5f, 6, col, col);
        px0 = X; py0 = Y; have = true;
      }
    }
    x += 6.f * px;
  }
}

// ------------------------------------------------------------------ Hud
void Hud::layout(int w, int h) {
  W_ = w;
  H_ = h;
  u_ = static_cast<float>(h) / 100.f;
  const float u = u_, fw = static_cast<float>(w), fh = static_cast<float>(h);
  left_ = {3.f * u, fh - 26.f * u, 23.f * u, 23.f * u};
  right_ = {28.f * u, fh - 26.f * u, 23.f * u, 23.f * u};
  gas_ = {fw - 21.f * u, fh - 40.f * u, 18.f * u, 37.f * u};
  brake_ = {fw - 43.f * u, fh - 26.f * u, 20.f * u, 23.f * u};
  hand_ = {fw - 43.f * u, fh - 42.f * u, 20.f * u, 12.f * u};
  btnReset_ = {fw - 14.f * u, 3.f * u, 11.f * u, 11.f * u};
  btnCam_ = {fw - 27.f * u, 3.f * u, 11.f * u, 11.f * u};
  btnLow_ = {fw - 40.f * u, 3.f * u, 11.f * u, 11.f * u};
}

VehicleInput Hud::update(const std::vector<Pointer>& ptrs, float dt) {
  bool l = false, r = false, g = false, b = false, hb = false;
  for (const Pointer& p : ptrs) {
    if (p.id < 0) continue;
    if (left_.hit(p.x, p.y)) l = true;
    if (right_.hit(p.x, p.y)) r = true;
    if (gas_.hit(p.x, p.y)) g = true;
    if (brake_.hit(p.x, p.y)) b = true;
    if (hand_.hit(p.x, p.y)) hb = true;
    if (p.fresh) {
      if (btnReset_.hit(p.x, p.y)) reset_ = true;
      if (btnCam_.hit(p.x, p.y)) camera_ = true;
      if (btnLow_.hit(p.x, p.y)) lowRange_ = !lowRange_;
    }
  }
  pLeft_ = l; pRight_ = r; pGas_ = g; pBrake_ = b; pHand_ = hb;

  const float target = (r ? 1.f : 0.f) - (l ? 1.f : 0.f);
  steer_ += (target - steer_) * std::min(1.f, dt * (target == 0.f ? 9.f : 5.f));
  gasV_ += ((g ? 1.f : 0.f) - gasV_) * std::min(1.f, dt * 7.f);
  brakeV_ += ((b ? 1.f : 0.f) - brakeV_) * std::min(1.f, dt * 10.f);

  VehicleInput in;
  in.steer = steer_;
  in.throttle = gasV_;
  in.brake = brakeV_;
  in.handbrake = hb;
  in.lowRange = lowRange_;
  return in;
}

// frosted-glass rounded panel with soft shadow, gloss line and optional accent fill level (0..1 from the bottom)
void Hud::glass(const Rect& r, float radius, bool active, const Vec3& accent, float level) {
  const float u = u_;
  c_.roundRect(r.x - 0.5f * u, r.y - 0.2f * u, r.w + 1.0f * u, r.h + 1.2f * u, radius + 0.5f * u, rgba(0.f, 0.f, 0.f, 0.18f));  // shadow
  if (active) c_.roundRect(r.x - 0.7f * u, r.y - 0.7f * u, r.w + 1.4f * u, r.h + 1.4f * u, radius + 0.7f * u, rgba(accent, 0.20f));  // glow
  c_.roundRect(r.x, r.y, r.w, r.h, radius, rgba(0.05f, 0.07f, 0.10f, 0.52f));
  if (level > 0.01f) {
    const float h = r.h * saturate(level);
    c_.roundRect(r.x, r.y + r.h - h, r.w, h, std::min(radius, h * 0.5f), rgba(accent, 0.55f));
  } else if (active) {
    c_.roundRect(r.x, r.y, r.w, r.h, radius, rgba(accent, 0.45f));
  }
  c_.quad(r.x + radius, r.y + 0.35f * u, r.w - 2.f * radius, 0.22f * u, rgba(1.f, 1.f, 1.f, 0.16f));  // top gloss
}

void Hud::draw(Renderer& rn, const HudState& s) {
  c_.clear();
  const float u = u_, fw = static_cast<float>(W_), fh = static_cast<float>(H_);
  const Vec3 accent = kCyan;
  char buf[48];

  // ---- vignette
  c_.quadGrad(0.f, 0.f, fw, 16.f * u, rgba(0.f, 0.f, 0.f, 0.30f), rgba(0.f, 0.f, 0.f, 0.f));
  c_.quadGrad(0.f, fh - 22.f * u, fw, 22.f * u, rgba(0.f, 0.f, 0.f, 0.f), rgba(0.f, 0.f, 0.f, 0.38f));

  // ---- steering buttons (chevrons) + live steering wheel
  for (int k = 0; k < 2; ++k) {
    const Rect& r = k == 0 ? left_ : right_;
    const bool act = k == 0 ? pLeft_ : pRight_;
    glass(r, 5.f * u, act, accent);
    const float d = k == 0 ? -1.f : 1.f, cx = r.cx(), cy = r.cy();
    const uint32_t ic = rgba(1.f, 1.f, 1.f, act ? 1.f : 0.85f);
    c_.line(cx - d * 2.0f * u, cy - 5.0f * u, cx + d * 2.6f * u, cy, 1.5f * u, ic);
    c_.line(cx + d * 2.6f * u, cy, cx - d * 2.0f * u, cy + 5.0f * u, 1.5f * u, ic);
    c_.disc(cx - d * 2.0f * u, cy - 5.0f * u, 0.75f * u, 8, ic, ic);
    c_.disc(cx - d * 2.0f * u, cy + 5.0f * u, 0.75f * u, 8, ic, ic);
    c_.disc(cx + d * 2.6f * u, cy, 0.75f * u, 8, ic, ic);
  }
  {
    const float wx = (left_.x + right_.x + right_.w) * 0.5f, wy = left_.y - 6.2f * u, wr = 4.6f * u;
    const float rot = steer_ * 100.f * kDeg;  // radians, positive = clockwise on screen
    c_.disc(wx, wy, wr + 0.9f * u, 24, rgba(0.f, 0.f, 0.f, 0.28f), rgba(0.f, 0.f, 0.f, 0.28f));
    c_.arc(wx, wy, wr - 0.55f * u, wr, 0.f, 2.f * kPi, 28, rgba(1.f, 1.f, 1.f, 0.85f));
    for (int k = 0; k < 3; ++k) {
      const float a = rot + (k == 0 ? -90.f : (k == 1 ? 30.f : 150.f)) * kDeg;  // two lower spokes + top marker
      c_.line(wx, wy, wx + (wr - 0.4f * u) * std::cos(a), wy + (wr - 0.4f * u) * std::sin(a), 0.6f * u, k == 0 ? rgba(accent, 0.95f) : rgba(1.f, 1.f, 1.f, 0.8f));
    }
    c_.disc(wx, wy, 0.9f * u, 10, rgba(1.f, 1.f, 1.f, 0.9f), rgba(1.f, 1.f, 1.f, 0.9f));
  }

  // ---- pedals: fill level follows the real throttle / brake input
  glass(gas_, 5.f * u, pGas_, kGreen, gasV_);
  for (int i = 1; i < 7; ++i) c_.quad(gas_.x + 3.f * u, gas_.y + static_cast<float>(i) * gas_.h / 7.f, gas_.w - 6.f * u, 0.35f * u, rgba(1.f, 1.f, 1.f, 0.22f));
  c_.text("GAS", gas_.cx(), gas_.y + gas_.h - 5.5f * u, std::max(1.f, std::floor(u * 0.40f)), rgba(1.f, 1.f, 1.f, 0.95f), true);

  glass(brake_, 5.f * u, pBrake_, kRed, brakeV_);
  for (int i = 1; i < 5; ++i) c_.quad(brake_.x + 3.f * u, brake_.y + static_cast<float>(i) * brake_.h / 5.f, brake_.w - 6.f * u, 0.35f * u, rgba(1.f, 1.f, 1.f, 0.22f));
  c_.text("BRAKE", brake_.cx(), brake_.y + brake_.h - 5.f * u, std::max(1.f, std::floor(u * 0.38f)), rgba(1.f, 1.f, 1.f, 0.95f), true);

  glass(hand_, 4.f * u, pHand_, kAmber);
  c_.text("HAND", hand_.cx(), hand_.cy() - 1.4f * u, std::max(1.f, std::floor(u * 0.40f)), rgba(1.f, 1.f, 1.f, 0.95f), true);

  // ---- top-right icon buttons
  glass(btnReset_, 3.2f * u, false, accent);
  {
    const float cx = btnReset_.cx(), cy = btnReset_.cy(), r = 3.1f * u;
    c_.arc(cx, cy, r - 0.55f * u, r, 50.f * kDeg, 330.f * kDeg, 22, rgba(1.f, 1.f, 1.f, 0.92f));
    const float a = 330.f * kDeg;  // arrow head at the arc end
    const float ex = cx + r * std::cos(a), ey = cy - r * std::sin(a);
    const float tx = -std::sin(a), ty = -std::cos(a), nx = std::cos(a), ny = -std::sin(a);
    c_.tri(ex + tx * 1.7f * u, ey + ty * 1.7f * u, ex + nx * 1.5f * u, ey + ny * 1.5f * u, ex - nx * 1.5f * u, ey - ny * 1.5f * u, rgba(1.f, 1.f, 1.f, 0.95f));
  }
  glass(btnCam_, 3.2f * u, false, accent);
  {
    const float cx = btnCam_.cx(), cy = btnCam_.cy();
    c_.roundRect(cx - 3.4f * u, cy - 2.0f * u, 4.8f * u, 4.0f * u, 0.9f * u, rgba(1.f, 1.f, 1.f, 0.92f));
    c_.tri(cx + 1.9f * u, cy, cx + 3.8f * u, cy - 1.9f * u, cx + 3.8f * u, cy + 1.9f * u, rgba(1.f, 1.f, 1.f, 0.92f));
  }
  glass(btnLow_, 3.2f * u, s.lowRange, kBlue);
  c_.text("4LO", btnLow_.cx(), btnLow_.cy() - 1.5f * u, std::max(1.f, std::floor(u * 0.42f)), rgba(1.f, 1.f, 1.f, s.lowRange ? 1.f : 0.85f), true);

  // ---- dial speedometer (bottom centre)
  {
    const float gx = fw * 0.5f, gy = fh - 17.5f * u, R = 17.f * u;
    const float a0 = 225.f * kDeg, a1 = -45.f * kDeg;
    c_.disc(gx, gy + 0.5f * u, R + 1.4f * u, 44, rgba(0.f, 0.f, 0.f, 0.20f), rgba(0.f, 0.f, 0.f, 0.20f));
    c_.disc(gx, gy, R, 44, rgba(0.04f, 0.06f, 0.09f, 0.58f), rgba(0.04f, 0.06f, 0.09f, 0.58f));
    c_.arc(gx, gy, R - 0.28f * u, R, 0.f, 2.f * kPi, 48, rgba(1.f, 1.f, 1.f, 0.22f));

    const int N = 36;
    const float sp = saturate(s.speedKmh / 140.f);
    for (int i = 0; i <= N; ++i) {
      const float f = static_cast<float>(i) / static_cast<float>(N);
      const float a = lerpf(a0, a1, f);
      const bool major = (i % 6) == 0;
      Vec3 col = f < 0.55f ? lerp(kCyan, kAmber, f / 0.55f) : lerp(kAmber, kRed, (f - 0.55f) / 0.45f);
      const bool lit = f <= sp + 0.001f;
      const uint32_t cc = lit ? rgba(col, 1.f) : rgba(1.f, 1.f, 1.f, 0.16f);
      const float r0 = R - (major ? 3.6f : 2.7f) * u, r1 = R - 1.0f * u;
      c_.line(gx + r0 * std::cos(a), gy - r0 * std::sin(a), gx + r1 * std::cos(a), gy - r1 * std::sin(a), major ? 0.55f * u : 0.38f * u, cc);
    }
    // rpm arc
    const float rp = saturate((s.rpm - 800.f) / 5800.f);
    c_.arc(gx, gy, R - 5.6f * u, R - 5.0f * u, a0, a1, 40, rgba(1.f, 1.f, 1.f, 0.14f));
    if (rp > 0.01f) c_.arc(gx, gy, R - 5.6f * u, R - 5.0f * u, a0, lerpf(a0, a1, rp), std::max(2, static_cast<int>(40.f * rp)), rp > 0.82f ? rgba(kRed, 1.f) : rgba(kCyan, 0.95f));

    std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(s.speedKmh + 0.5f));
    const float big = std::max(2.f, std::floor(u * 0.92f));
    c_.text(buf, gx, gy - 6.0f * big, big, rgba(1.f, 1.f, 1.f, 1.f), true);
    c_.text("KM/H", gx, gy + 3.8f * u, std::max(1.f, std::floor(u * 0.36f)), rgba(1.f, 1.f, 1.f, 0.65f), true);

    // gear chip
    const Rect chip{gx - 5.f * u, gy + 8.f * u, 10.f * u, 4.6f * u};
    c_.roundRect(chip.x, chip.y, chip.w, chip.h, 2.3f * u, rgba(1.f, 1.f, 1.f, 0.12f));
    if (s.gear < 0) std::snprintf(buf, sizeof(buf), "R");
    else std::snprintf(buf, sizeof(buf), "D%d", s.gear);
    c_.text(buf, chip.cx(), chip.y + 0.95f * u, std::max(1.f, std::floor(u * 0.40f)), s.gear < 0 ? rgba(kAmber, 1.f) : rgba(accent, 1.f), true);
  }

  // ---- top-left: trip + FPS pills
  {
    const Rect trip{2.f * u, 2.f * u, 25.f * u, 6.6f * u};
    glass(trip, 3.3f * u, false, accent);
    std::snprintf(buf, sizeof(buf), "%.2f KM", static_cast<double>(s.odometerKm));
    c_.text(buf, trip.cx(), trip.y + 1.45f * u, std::max(1.f, std::floor(u * 0.50f)), rgba(1.f, 1.f, 1.f, 0.95f), true);

    const Rect fpsR{29.f * u, 2.f * u, 21.f * u, 6.6f * u};
    glass(fpsR, 3.3f * u, false, accent);
    const Vec3 fc = s.fps >= 50.f ? kGreen : (s.fps >= 30.f ? kAmber : kRed);
    c_.disc(fpsR.x + 3.2f * u, fpsR.cy(), 0.9f * u, 10, rgba(fc, 1.f), rgba(fc, 1.f));
    std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(s.fps + 0.5f));
    const float px = std::max(1.f, std::floor(u * 0.50f));
    c_.text(buf, fpsR.x + 5.2f * u, fpsR.y + 1.45f * u, px, rgba(1.f, 1.f, 1.f, 0.97f), false);
    c_.text("FPS", fpsR.x + fpsR.w - 1.8f * u - c_.textWidth("FPS", px * 0.8f), fpsR.y + 1.9f * u, px * 0.8f, rgba(1.f, 1.f, 1.f, 0.6f), false);
    // thin bar: fps / 60
    const float bw = fpsR.w - 5.f * u, bx = fpsR.x + 2.5f * u, by = fpsR.y + fpsR.h + 0.7f * u;
    c_.roundRect(bx, by, bw, 0.7f * u, 0.35f * u, rgba(0.f, 0.f, 0.f, 0.35f));
    c_.roundRect(bx, by, std::max(0.7f * u, bw * saturate(s.fps / 60.f)), 0.7f * u, 0.35f * u, rgba(fc, 0.95f));
  }

  rn.drawScreenBatch(kViewUi, c_.b, true);
}

}  // namespace jeep
