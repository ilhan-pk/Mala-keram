#include "hud.h"

#include <cstdio>
#include <cstring>

namespace jeep {
namespace {

struct Glyph { char c; const char* rows[7]; };
const Glyph kFont[] = {
    {'0', {"01110", "10001", "10011", "10101", "11001", "10001", "01110"}},
    {'1', {"00100", "01100", "00100", "00100", "00100", "00100", "01110"}},
    {'2', {"01110", "10001", "00001", "00010", "00100", "01000", "11111"}},
    {'3', {"11110", "00001", "00001", "01110", "00001", "00001", "11110"}},
    {'4', {"00010", "00110", "01010", "10010", "11111", "00010", "00010"}},
    {'5', {"11111", "10000", "11110", "00001", "00001", "10001", "01110"}},
    {'6', {"00110", "01000", "10000", "11110", "10001", "10001", "01110"}},
    {'7', {"11111", "00001", "00010", "00100", "01000", "01000", "01000"}},
    {'8', {"01110", "10001", "10001", "01110", "10001", "10001", "01110"}},
    {'9', {"01110", "10001", "10001", "01111", "00001", "00010", "01100"}},
    {'A', {"01110", "10001", "10001", "11111", "10001", "10001", "10001"}},
    {'B', {"11110", "10001", "10001", "11110", "10001", "10001", "11110"}},
    {'C', {"01110", "10001", "10000", "10000", "10000", "10001", "01110"}},
    {'D', {"11110", "10001", "10001", "10001", "10001", "10001", "11110"}},
    {'E', {"11111", "10000", "10000", "11110", "10000", "10000", "11111"}},
    {'G', {"01110", "10001", "10000", "10111", "10001", "10001", "01111"}},
    {'H', {"10001", "10001", "10001", "11111", "10001", "10001", "10001"}},
    {'K', {"10001", "10010", "10100", "11000", "10100", "10010", "10001"}},
    {'L', {"10000", "10000", "10000", "10000", "10000", "10000", "11111"}},
    {'M', {"10001", "11011", "10101", "10101", "10001", "10001", "10001"}},
    {'N', {"10001", "11001", "10101", "10011", "10001", "10001", "10001"}},
    {'O', {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
    {'R', {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
    {'S', {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
    {'T', {"11111", "00100", "00100", "00100", "00100", "00100", "00100"}},
    {'/', {"00001", "00001", "00010", "00100", "01000", "10000", "10000"}},
    {'.', {"00000", "00000", "00000", "00000", "00000", "01100", "01100"}},
};

const Glyph* findGlyph(char c) {
  for (const Glyph& g : kFont) if (g.c == c) return &g;
  return nullptr;
}

constexpr uint32_t kWhite = 0xFFFFFFFFu;

uint32_t rgba(float r, float g, float b, float a) { return packColor(r, g, b, a); }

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

float Canvas::textWidth(const char* s, float px) const { return static_cast<float>(std::strlen(s)) * 6.f * px; }

void Canvas::text(const char* s, float x, float y, float px, uint32_t col, bool centred) {
  if (centred) x -= textWidth(s, px) * 0.5f - px * 0.5f;
  for (; *s; ++s) {
    if (const Glyph* g = findGlyph(*s)) {
      for (int r = 0; r < 7; ++r) {
        int c = 0;
        while (c < 5) {
          if (g->rows[r][c] != '1') { ++c; continue; }
          int e = c;
          while (e < 5 && g->rows[r][e] == '1') ++e;  // merge horizontal runs
          quad(x + static_cast<float>(c) * px, y + static_cast<float>(r) * px, static_cast<float>(e - c) * px, px, col);
          c = e;
        }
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
  left_ = {3.f * u, fh - 27.f * u, 24.f * u, 24.f * u};
  right_ = {30.f * u, fh - 27.f * u, 24.f * u, 24.f * u};
  gas_ = {fw - 22.f * u, fh - 40.f * u, 19.f * u, 37.f * u};
  brake_ = {fw - 45.f * u, fh - 27.f * u, 21.f * u, 24.f * u};
  hand_ = {fw - 45.f * u, fh - 43.f * u, 21.f * u, 13.f * u};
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

void Hud::button(Canvas& c, const Rect& r, bool active, const char* label, uint32_t tint) {
  const float u = u_;
  c.roundRect(r.x - 0.4f * u, r.y - 0.4f * u, r.w + 0.8f * u, r.h + 0.8f * u, 2.2f * u, rgba(0.f, 0.f, 0.f, 0.35f));
  c.roundRect(r.x, r.y, r.w, r.h, 2.f * u, active ? tint : rgba(0.10f, 0.11f, 0.13f, 0.55f));
  const float px = std::max(1.f, std::floor(u * 0.42f));
  c.text(label, r.x + r.w * 0.5f, r.y + r.h * 0.5f - 3.5f * px, px, kWhite, true);
}

void Hud::draw(Renderer& rn, const HudState& s) {
  Canvas c;
  const float u = u_, fw = static_cast<float>(W_), fh = static_cast<float>(H_);
  const uint32_t orange = rgba(0.95f, 0.55f, 0.12f, 0.85f);

  // ---- steering arrows
  for (int k = 0; k < 2; ++k) {
    const Rect& r = k == 0 ? left_ : right_;
    const bool act = k == 0 ? pLeft_ : pRight_;
    c.roundRect(r.x - 0.4f * u, r.y - 0.4f * u, r.w + 0.8f * u, r.h + 0.8f * u, 3.f * u, rgba(0.f, 0.f, 0.f, 0.35f));
    c.roundRect(r.x, r.y, r.w, r.h, 2.8f * u, act ? orange : rgba(0.10f, 0.11f, 0.13f, 0.55f));
    const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f, d = (k == 0 ? -1.f : 1.f);
    const uint16_t a = c.b.add(cx + d * 6.f * u, cy, 0.f, kWhite);
    const uint16_t bb = c.b.add(cx - d * 4.f * u, cy - 6.f * u, 0.f, kWhite);
    const uint16_t cc = c.b.add(cx - d * 4.f * u, cy + 6.f * u, 0.f, kWhite);
    c.b.tri(a, bb, cc);
  }

  // ---- pedals
  c.roundRect(gas_.x - 0.4f * u, gas_.y - 0.4f * u, gas_.w + 0.8f * u, gas_.h + 0.8f * u, 3.f * u, rgba(0.f, 0.f, 0.f, 0.35f));
  c.roundRect(gas_.x, gas_.y, gas_.w, gas_.h, 2.8f * u, pGas_ ? rgba(0.25f, 0.8f, 0.35f, 0.9f) : rgba(0.10f, 0.11f, 0.13f, 0.55f));
  for (int i = 0; i < 6; ++i) c.quad(gas_.x + 3.f * u, gas_.y + 4.f * u + static_cast<float>(i) * 5.2f * u, gas_.w - 6.f * u, 1.2f * u, rgba(1.f, 1.f, 1.f, 0.35f));
  c.text("GAS", gas_.x + gas_.w * 0.5f, gas_.y + gas_.h - 6.f * u, std::max(1.f, std::floor(u * 0.5f)), kWhite, true);

  c.roundRect(brake_.x - 0.4f * u, brake_.y - 0.4f * u, brake_.w + 0.8f * u, brake_.h + 0.8f * u, 3.f * u, rgba(0.f, 0.f, 0.f, 0.35f));
  c.roundRect(brake_.x, brake_.y, brake_.w, brake_.h, 2.8f * u, pBrake_ ? rgba(0.85f, 0.2f, 0.18f, 0.9f) : rgba(0.10f, 0.11f, 0.13f, 0.55f));
  for (int i = 0; i < 4; ++i) c.quad(brake_.x + 3.f * u, brake_.y + 3.f * u + static_cast<float>(i) * 4.6f * u, brake_.w - 6.f * u, 1.2f * u, rgba(1.f, 1.f, 1.f, 0.35f));
  c.text("BRAKE", brake_.x + brake_.w * 0.5f, brake_.y + brake_.h - 5.5f * u, std::max(1.f, std::floor(u * 0.42f)), kWhite, true);

  button(c, hand_, pHand_, "HAND", rgba(0.9f, 0.7f, 0.1f, 0.9f));
  button(c, btnReset_, false, "RST", orange);
  button(c, btnCam_, false, "CAM", orange);
  button(c, btnLow_, s.lowRange, "4LO", rgba(0.2f, 0.65f, 0.95f, 0.9f));

  // ---- gauge (bottom centre)
  const float gx = fw * 0.5f, gy = fh - 17.f * u, gr = 17.f * u;
  const float a0 = 225.f * kPi / 180.f, a1 = -45.f * kPi / 180.f;
  c.disc(gx, gy, gr + 1.2f * u, 36, rgba(0.f, 0.f, 0.f, 0.45f), rgba(0.f, 0.f, 0.f, 0.45f));
  c.arc(gx, gy, gr - 3.2f * u, gr, a0, a1, 40, rgba(0.2f, 0.22f, 0.25f, 0.9f));
  const float sp = saturate(s.speedKmh / 120.f);
  if (sp > 0.005f) c.arc(gx, gy, gr - 3.2f * u, gr, a0, lerpf(a0, a1, sp), std::max(2, static_cast<int>(40.f * sp)), orange);
  for (int i = 0; i <= 6; ++i) {
    const float a = lerpf(a0, a1, static_cast<float>(i) / 6.f);
    c.line(gx + (gr - 5.f * u) * std::cos(a), gy - (gr - 5.f * u) * std::sin(a), gx + (gr - 3.6f * u) * std::cos(a), gy - (gr - 3.6f * u) * std::sin(a), 0.5f * u, rgba(1.f, 1.f, 1.f, 0.6f));
  }
  // rpm (inner ring, red above 5500)
  const float rp = saturate((s.rpm - 800.f) / 5800.f);
  c.arc(gx, gy, gr - 6.4f * u, gr - 5.2f * u, a0, a1, 40, rgba(0.2f, 0.22f, 0.25f, 0.9f));
  c.arc(gx, gy, gr - 6.4f * u, gr - 5.2f * u, a0, lerpf(a0, a1, rp), std::max(2, static_cast<int>(40.f * rp)), rp > 0.8f ? rgba(0.95f, 0.2f, 0.15f, 0.95f) : rgba(0.4f, 0.8f, 1.f, 0.95f));

  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(s.speedKmh + 0.5f));
  const float big = std::max(2.f, std::floor(u * 1.05f));
  c.text(buf, gx, gy - 4.5f * big, big, kWhite, true);
  c.text("KM/H", gx, gy + 4.5f * u, std::max(1.f, std::floor(u * 0.42f)), rgba(1.f, 1.f, 1.f, 0.7f), true);
  if (s.gear < 0) std::snprintf(buf, sizeof(buf), "R");
  else std::snprintf(buf, sizeof(buf), "D%d", s.gear);
  c.text(buf, gx, gy + 9.f * u, std::max(1.f, std::floor(u * 0.6f)), orange, true);

  // ---- trip meter (top left)
  std::snprintf(buf, sizeof(buf), "%.2f KM", static_cast<double>(s.odometerKm));
  c.roundRect(2.f * u, 2.f * u, 26.f * u, 6.f * u, 1.5f * u, rgba(0.f, 0.f, 0.f, 0.4f));
  c.text(buf, 4.f * u, 3.6f * u, std::max(1.f, std::floor(u * 0.5f)), kWhite);
  (void)s.cameraMode;

  rn.drawScreenBatch(kViewUi, c.b, true);
}

}  // namespace jeep
