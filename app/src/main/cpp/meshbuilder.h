#pragma once
#include <cstdint>
#include <vector>

#include "vmath.h"

namespace jeep {

// One vertex layout for everything: position, normal, colour (ABGR, normalised bytes)
struct Vertex {
  float x, y, z;
  float nx, ny, nz;
  uint32_t abgr;
};

struct MeshData {
  std::vector<Vertex> v;
  std::vector<uint16_t> i;
  void clear() { v.clear(); i.clear(); }
  bool empty() const { return v.empty() || i.empty(); }
};

inline uint32_t packColor(float r, float g, float b, float a = 1.f) {
  auto q = [](float x) { return static_cast<uint32_t>(clampf(x, 0.f, 1.f) * 255.f + 0.5f); };
  return (q(a) << 24) | (q(b) << 16) | (q(g) << 8) | q(r);
}
inline uint32_t packColor(const Vec3& c, float a = 1.f) { return packColor(c.x, c.y, c.z, a); }

namespace mesh {

// 16-bit indices: refuse to grow past this many vertices
bool canAdd(const MeshData& m, size_t extraVerts);

void addTri(MeshData& m, uint16_t a, uint16_t b, uint16_t c);
void addQuad(MeshData& m, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec3& n, uint32_t col);

// Box centred on the transform origin, half extents in local space
void addBox(MeshData& m, const Xform& xf, const Vec3& half, uint32_t col);
// Cylinder around local Y
void addCylinder(MeshData& m, const Xform& xf, float radius, float halfLen, int seg, uint32_t col, bool caps = true);
// Cone with base disc at local y=0 and tip at y=height
void addCone(MeshData& m, const Xform& xf, float radius, float height, int seg, uint32_t col, bool cap = false);
// Faceted low-poly boulder / foliage blob
void addRock(MeshData& m, const Xform& xf, float radius, uint32_t seed, const Vec3& col);

}  // namespace mesh
}  // namespace jeep
