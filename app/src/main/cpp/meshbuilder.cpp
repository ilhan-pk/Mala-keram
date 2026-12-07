#include "meshbuilder.h"

namespace jeep {
namespace mesh {

bool canAdd(const MeshData& m, size_t extraVerts) { return m.v.size() + extraVerts <= 65000u; }

void addTri(MeshData& m, uint16_t a, uint16_t b, uint16_t c) {
  m.i.push_back(a);
  m.i.push_back(b);
  m.i.push_back(c);
}

void addQuad(MeshData& m, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec3& n, uint32_t col) {
  if (!canAdd(m, 4)) return;
  const uint16_t base = static_cast<uint16_t>(m.v.size());
  const Vec3* p[4] = {&a, &b, &c, &d};
  for (int k = 0; k < 4; ++k) m.v.push_back({p[k]->x, p[k]->y, p[k]->z, n.x, n.y, n.z, col});
  addTri(m, base, base + 1, base + 2);
  addTri(m, base, base + 2, base + 3);
}

void addBox(MeshData& m, const Xform& xf, const Vec3& half, uint32_t col) {
  if (!canAdd(m, 24)) return;
  static const float su[4] = {-1.f, -1.f, 1.f, 1.f};
  static const float sw[4] = {-1.f, 1.f, 1.f, -1.f};
  for (int f = 0; f < 6; ++f) {
    const int axis = f / 2;
    const float sgn = (f & 1) ? -1.f : 1.f;
    const int u = (axis + 1) % 3, w = (axis + 2) % 3;
    Vec3 nl;
    nl[axis] = sgn;
    const Vec3 n = normalize(xf.dir(nl));
    const uint16_t base = static_cast<uint16_t>(m.v.size());
    for (int k = 0; k < 4; ++k) {
      Vec3 p;
      p[axis] = sgn * half[axis];
      p[u] = su[k] * half[u];
      p[w] = sw[k] * half[w];
      const Vec3 q = xf.point(p);
      m.v.push_back({q.x, q.y, q.z, n.x, n.y, n.z, col});
    }
    addTri(m, base, base + 1, base + 2);
    addTri(m, base, base + 2, base + 3);
  }
}

void addCylinder(MeshData& m, const Xform& xf, float r, float hl, int seg, uint32_t col, bool caps) {
  if (seg < 3) seg = 3;
  if (!canAdd(m, static_cast<size_t>(seg) * 2 + (caps ? static_cast<size_t>(seg + 1) * 2 : 0))) return;
  const uint16_t base = static_cast<uint16_t>(m.v.size());
  for (int s = 0; s < seg; ++s) {
    const float a = 2.f * kPi * static_cast<float>(s) / static_cast<float>(seg);
    const float c = std::cos(a), sn = std::sin(a);
    const Vec3 n = normalize(xf.dir({c, 0.f, sn}));
    const Vec3 p0 = xf.point({r * c, -hl, r * sn});
    const Vec3 p1 = xf.point({r * c, hl, r * sn});
    m.v.push_back({p0.x, p0.y, p0.z, n.x, n.y, n.z, col});
    m.v.push_back({p1.x, p1.y, p1.z, n.x, n.y, n.z, col});
  }
  for (int s = 0; s < seg; ++s) {
    const int s2 = (s + 1) % seg;
    const uint16_t a = static_cast<uint16_t>(base + 2 * s), b = static_cast<uint16_t>(base + 2 * s + 1);
    const uint16_t c = static_cast<uint16_t>(base + 2 * s2), d = static_cast<uint16_t>(base + 2 * s2 + 1);
    addTri(m, a, b, c);
    addTri(m, b, d, c);
  }
  if (!caps) return;
  for (int side = 0; side < 2; ++side) {
    const float y = side ? hl : -hl;
    const Vec3 n = normalize(xf.dir({0.f, side ? 1.f : -1.f, 0.f}));
    const uint16_t cBase = static_cast<uint16_t>(m.v.size());
    const Vec3 cp = xf.point({0.f, y, 0.f});
    m.v.push_back({cp.x, cp.y, cp.z, n.x, n.y, n.z, col});
    for (int s = 0; s < seg; ++s) {
      const float a = 2.f * kPi * static_cast<float>(s) / static_cast<float>(seg);
      const Vec3 p = xf.point({r * std::cos(a), y, r * std::sin(a)});
      m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, col});
    }
    for (int s = 0; s < seg; ++s) {
      const int s2 = (s + 1) % seg;
      addTri(m, cBase, static_cast<uint16_t>(cBase + 1 + s), static_cast<uint16_t>(cBase + 1 + s2));
    }
  }
}

void addCone(MeshData& m, const Xform& xf, float r, float h, int seg, uint32_t col, bool cap) {
  if (seg < 3) seg = 3;
  if (!canAdd(m, static_cast<size_t>(seg) * 2 + (cap ? static_cast<size_t>(seg + 1) : 0))) return;
  const uint16_t base = static_cast<uint16_t>(m.v.size());
  // ring (smooth slanted normals) followed by one apex vertex per segment
  for (int s = 0; s < seg; ++s) {
    const float a = 2.f * kPi * static_cast<float>(s) / static_cast<float>(seg);
    const float c = std::cos(a), sn = std::sin(a);
    const Vec3 n = normalize(xf.dir({c * h, r, sn * h}));
    const Vec3 p = xf.point({r * c, 0.f, r * sn});
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, col});
  }
  for (int s = 0; s < seg; ++s) {
    const float a = 2.f * kPi * (static_cast<float>(s) + 0.5f) / static_cast<float>(seg);
    const Vec3 n = normalize(xf.dir({std::cos(a) * h, r, std::sin(a) * h}));
    const Vec3 p = xf.point({0.f, h, 0.f});
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, col});
  }
  for (int s = 0; s < seg; ++s) {
    const int s2 = (s + 1) % seg;
    addTri(m, static_cast<uint16_t>(base + s), static_cast<uint16_t>(base + s2), static_cast<uint16_t>(base + seg + s));
  }
  if (cap) {
    const Vec3 n = normalize(xf.dir({0.f, -1.f, 0.f}));
    const uint16_t cBase = static_cast<uint16_t>(m.v.size());
    const Vec3 cp = xf.point({0.f, 0.f, 0.f});
    m.v.push_back({cp.x, cp.y, cp.z, n.x, n.y, n.z, col});
    for (int s = 0; s < seg; ++s) {
      const float a = 2.f * kPi * static_cast<float>(s) / static_cast<float>(seg);
      const Vec3 p = xf.point({r * std::cos(a), 0.f, r * std::sin(a)});
      m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, col});
    }
    for (int s = 0; s < seg; ++s) {
      const int s2 = (s + 1) % seg;
      addTri(m, cBase, static_cast<uint16_t>(cBase + 1 + s2), static_cast<uint16_t>(cBase + 1 + s));
    }
  }
}

void addRock(MeshData& m, const Xform& xf, float r, uint32_t seed, const Vec3& col) {
  constexpr int kStacks = 4, kSlices = 7;
  if (!canAdd(m, 200)) return;
  Vec3 P[kStacks + 1][kSlices];
  for (int i = 0; i <= kStacks; ++i) {
    const float phi = kPi * static_cast<float>(i) / static_cast<float>(kStacks);
    for (int j = 0; j < kSlices; ++j) {
      const float th = 2.f * kPi * static_cast<float>(j) / static_cast<float>(kSlices);
      const int jj = (i == 0 || i == kStacks) ? 0 : j;  // poles are a single point
      const float rr = r * (0.78f + 0.40f * u01(hash3(i, jj, seed)));
      const Vec3 p(rr * std::sin(phi) * std::cos(th), rr * std::cos(phi) * 0.72f, rr * std::sin(phi) * std::sin(th));
      P[i][j] = xf.point(p);
    }
  }
  const Vec3 centre = xf.t;
  auto emit = [&](const Vec3& a, const Vec3& b, const Vec3& c, uint32_t faceSeed) {
    Vec3 n = cross(b - a, c - a);
    if (lengthSq(n) < 1e-12f) return;
    n = normalize(n);
    if (dot(n, (a + b + c) * (1.f / 3.f) - centre) < 0.f) n = -n;
    const float shade = 0.82f + 0.30f * u01(hashU32(faceSeed));
    const uint32_t cc = packColor(col.x * shade, col.y * shade, col.z * shade);
    const uint16_t base = static_cast<uint16_t>(m.v.size());
    m.v.push_back({a.x, a.y, a.z, n.x, n.y, n.z, cc});
    m.v.push_back({b.x, b.y, b.z, n.x, n.y, n.z, cc});
    m.v.push_back({c.x, c.y, c.z, n.x, n.y, n.z, cc});
    addTri(m, base, base + 1, base + 2);
  };
  for (int i = 0; i < kStacks; ++i) {
    for (int j = 0; j < kSlices; ++j) {
      const int j2 = (j + 1) % kSlices;
      const uint32_t fs = seed * 31u + static_cast<uint32_t>(i * 17 + j);
      if (i == 0) {
        emit(P[0][j], P[1][j2], P[1][j], fs);
      } else if (i == kStacks - 1) {
        emit(P[i][j], P[i][j2], P[i + 1][j], fs);
      } else {
        emit(P[i][j], P[i][j2], P[i + 1][j2], fs);
        emit(P[i][j], P[i + 1][j2], P[i + 1][j], fs + 7u);
      }
    }
  }
}

}  // namespace mesh
}  // namespace jeep
