// Small self-contained math helpers (no bgfx/bx dependency, so physics can be unit-tested on a PC).
// Coordinate system: left-handed, +X right, +Y up, +Z forward  (same as bgfx / bx default).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace jeep {

constexpr float kPi = 3.14159265358979323846f;

struct Vec3 {
  float x = 0.f, y = 0.f, z = 0.f;
  constexpr Vec3() = default;
  constexpr Vec3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
  constexpr Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  constexpr Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  constexpr Vec3 operator-() const { return {-x, -y, -z}; }
  constexpr Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  constexpr Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
  Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
  Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
  Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
  float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
  float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float lengthSq(const Vec3& v) { return dot(v, v); }
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(const Vec3& v) {
  const float l = length(v);
  return l > 1e-8f ? v / l : Vec3(0.f, 1.f, 0.f);
}

inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clampf(v, 0.f, 1.f); }
inline float smoothstep(float e0, float e1, float x) {
  const float t = saturate((x - e0) / (e1 - e0));
  return t * t * (3.f - 2.f * t);
}
inline float wrapPi(float a) {
  while (a > kPi) a -= 2.f * kPi;
  while (a < -kPi) a += 2.f * kPi;
  return a;
}

// Rotate v around the (unit) axis by angle (Rodrigues).
inline Vec3 rotateAxis(const Vec3& v, const Vec3& axis, float ang) {
  const float c = std::cos(ang), s = std::sin(ang);
  return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.f - c));
}

// ---------------------------------------------------------------- hashing / random
inline uint32_t hashU32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU;
  x ^= x >> 15; x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}
inline uint32_t hash3(int a, int b, uint32_t s) {
  return hashU32(static_cast<uint32_t>(a) * 0x9E3779B1u ^ hashU32(static_cast<uint32_t>(b) + s * 0x85EBCA6Bu));
}
inline float u01(uint32_t h) { return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f; }

// ---------------------------------------------------------------- affine transform (rotation columns + translation)
struct Xform {
  Vec3 c0{1.f, 0.f, 0.f}, c1{0.f, 1.f, 0.f}, c2{0.f, 0.f, 1.f}, t{0.f, 0.f, 0.f};
  Vec3 point(const Vec3& p) const { return c0 * p.x + c1 * p.y + c2 * p.z + t; }
  Vec3 dir(const Vec3& d) const { return c0 * d.x + c1 * d.y + c2 * d.z; }
};
// (a * b) applies b first, then a
inline Xform operator*(const Xform& a, const Xform& b) {
  Xform r;
  r.c0 = a.dir(b.c0); r.c1 = a.dir(b.c1); r.c2 = a.dir(b.c2);
  r.t = a.point(b.t);
  return r;
}
inline Xform makeTranslate(const Vec3& t) { Xform x; x.t = t; return x; }
inline Xform makeRotX(float a) {
  Xform x; const float c = std::cos(a), s = std::sin(a);
  x.c1 = {0.f, c, s}; x.c2 = {0.f, -s, c}; return x;
}
inline Xform makeRotY(float a) {  // positive angle turns +Z towards +X (heading)
  Xform x; const float c = std::cos(a), s = std::sin(a);
  x.c0 = {c, 0.f, -s}; x.c2 = {s, 0.f, c}; return x;
}
inline Xform makeRotZ(float a) {
  Xform x; const float c = std::cos(a), s = std::sin(a);
  x.c0 = {c, s, 0.f}; x.c1 = {-s, c, 0.f}; return x;
}
// column-major float[16] as expected by bgfx::setTransform
inline void toMat4(const Xform& x, float* m) {
  m[0] = x.c0.x; m[1] = x.c0.y; m[2] = x.c0.z; m[3] = 0.f;
  m[4] = x.c1.x; m[5] = x.c1.y; m[6] = x.c1.z; m[7] = 0.f;
  m[8] = x.c2.x; m[9] = x.c2.y; m[10] = x.c2.z; m[11] = 0.f;
  m[12] = x.t.x; m[13] = x.t.y; m[14] = x.t.z; m[15] = 1.f;
}
inline void identity4(float* m) {
  for (int i = 0; i < 16; ++i) m[i] = 0.f;
  m[0] = m[5] = m[10] = m[15] = 1.f;
}

// ---------------------------------------------------------------- camera matrices (same layout as bx::mtxLookAt/mtxProj/mtxOrtho, left-handed)
inline void mtxLookAt(float* r, const Vec3& eye, const Vec3& at, const Vec3& up = Vec3(0.f, 1.f, 0.f)) {
  const Vec3 view = normalize(at - eye);
  Vec3 right = cross(up, view);
  if (lengthSq(right) < 1e-10f) right = Vec3(1.f, 0.f, 0.f);
  right = normalize(right);
  const Vec3 u = cross(view, right);
  r[0] = right.x; r[1] = u.x; r[2] = view.x; r[3] = 0.f;
  r[4] = right.y; r[5] = u.y; r[6] = view.y; r[7] = 0.f;
  r[8] = right.z; r[9] = u.z; r[10] = view.z; r[11] = 0.f;
  r[12] = -dot(right, eye); r[13] = -dot(u, eye); r[14] = -dot(view, eye); r[15] = 1.f;
}
inline void mtxProj(float* r, float fovyDeg, float aspect, float nearZ, float farZ, bool homogeneousDepth) {
  const float height = 1.f / std::tan(fovyDeg * kPi / 360.f);
  const float width = height / aspect;
  const float diff = farZ - nearZ;
  const float aa = homogeneousDepth ? (farZ + nearZ) / diff : farZ / diff;
  const float bb = homogeneousDepth ? (2.f * farZ * nearZ) / diff : nearZ * aa;
  for (int i = 0; i < 16; ++i) r[i] = 0.f;
  r[0] = width; r[5] = height; r[10] = aa; r[11] = 1.f; r[14] = -bb;
}
inline void mtxOrtho(float* r, float left, float right, float bottom, float top, float nearZ, float farZ,
                     bool homogeneousDepth) {
  const float aa = 2.f / (right - left);
  const float bb = 2.f / (top - bottom);
  const float cc = (homogeneousDepth ? 2.f : 1.f) / (farZ - nearZ);
  const float dd = (left + right) / (left - right);
  const float ee = (top + bottom) / (bottom - top);
  const float ff = homogeneousDepth ? (nearZ + farZ) / (nearZ - farZ) : nearZ / (nearZ - farZ);
  for (int i = 0; i < 16; ++i) r[i] = 0.f;
  r[0] = aa; r[5] = bb; r[10] = cc; r[12] = dd; r[13] = ee; r[14] = ff; r[15] = 1.f;
}

}  // namespace jeep
