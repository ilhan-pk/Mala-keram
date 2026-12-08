#include "terrain.h"
#include <algorithm>
#include <cmath>

namespace jeep {
namespace {

inline float fade(float t) { return t * t * (3.f - 2.f * t); }

float vnoise(float x, float z, uint32_t seed) {
  const int xi = static_cast<int>(std::floor(x));
  const int zi = static_cast<int>(std::floor(z));
  const float fx = x - static_cast<float>(xi), fz = z - static_cast<float>(zi);
  const float a = u01(hash3(xi, zi, seed)), b = u01(hash3(xi + 1, zi, seed));
  const float c = u01(hash3(xi, zi + 1, seed)), d = u01(hash3(xi + 1, zi + 1, seed));
  const float u = fade(fx), v = fade(fz);
  return lerpf(lerpf(a, b, u), lerpf(c, d, u), v);
}

float fbm(float x, float z, int oct, uint32_t seed) {
  float s = 0.f, a = 0.5f, norm = 0.f;
  for (int i = 0; i < oct; ++i) {
    s += a * vnoise(x, z, seed + static_cast<uint32_t>(i) * 131u);
    norm += a;
    x = x * 2.03f + 17.1f;
    z = z * 2.03f - 9.7f;
    a *= 0.5f;
  }
  return s / norm;
}

// value noise with analytic derivatives (quintic interpolation)
struct N3 { float v, dx, dz; };
N3 noised(float x, float z, uint32_t seed) {
  const int xi = static_cast<int>(std::floor(x));
  const int zi = static_cast<int>(std::floor(z));
  const float fx = x - static_cast<float>(xi), fz = z - static_cast<float>(zi);
  const float a = u01(hash3(xi, zi, seed)), b = u01(hash3(xi + 1, zi, seed));
  const float c = u01(hash3(xi, zi + 1, seed)), d = u01(hash3(xi + 1, zi + 1, seed));
  const float u = fx * fx * fx * (fx * (fx * 6.f - 15.f) + 10.f);
  const float w = fz * fz * fz * (fz * (fz * 6.f - 15.f) + 10.f);
  const float du = 30.f * fx * fx * (fx - 1.f) * (fx - 1.f);
  const float dw = 30.f * fz * fz * (fz - 1.f) * (fz - 1.f);
  const float k1 = b - a, k2 = c - a, k4 = a - b - c + d;
  return {a + k1 * u + k2 * w + k4 * u * w, du * (k1 + k4 * w), dw * (k2 + k4 * u)};
}

// "erosion" fbm: slopes accumulated from lower octaves damp the higher ones, which gives smooth valley
// floors, sharper ridges and natural looking drainage-like structure.
float erosionFbm(float x, float z, int oct, uint32_t seed) {
  float a = 0.f, b = 0.5f, dx = 0.f, dz = 0.f;
  for (int i = 0; i < oct; ++i) {
    const N3 n = noised(x, z, seed + static_cast<uint32_t>(i) * 131u);
    dx += n.dx;
    dz += n.dz;
    a += b * n.v / (1.f + dx * dx + dz * dz);
    b *= 0.5f;
    const float nx = 1.6f * x - 1.2f * z + 7.3f, nz = 1.2f * x + 1.6f * z - 3.1f;  // rotate + scale (x2)
    x = nx;
    z = nz;
  }
  return a;
}

}  // namespace

float Terrain::trail(float x, float z) const {
  const float n = vnoise(x * 0.0034f + 31.f, z * 0.0034f - 17.f, seed_ + 55u);
  return 1.f - smoothstep(0.008f, 0.022f, std::fabs(n - 0.5f));
}

float Terrain::height(float x, float z) const {
  // domain warp: bends everything so features never look like a noise grid
  const float wx = (vnoise(x * 0.0023f + 7.f, z * 0.0023f + 3.f, seed_ + 40u) - 0.5f) * 160.f;
  const float wz = (vnoise(x * 0.0023f - 5.f, z * 0.0023f + 11.f, seed_ + 41u) - 0.5f) * 160.f;
  const float px = x + wx, pz = z + wz;

  // broad eroded hills and valleys
  const float base = (erosionFbm(px * 0.0021f, pz * 0.0021f, 5, seed_) - 0.34f) * 78.f;
  // ridged mountain ranges, masked so they only appear in some regions
  const float mask = smoothstep(0.58f, 0.80f, vnoise(px * 0.0015f + 50.f, pz * 0.0015f - 20.f, seed_ + 7u));
  float r = 1.f - std::fabs(2.f * fbm(px * 0.0045f + 11.f, pz * 0.0045f + 7.f, 2, seed_ + 3u) - 1.f);
  r *= r;
  const float mountains = r * mask * 38.f;
  // surface roughness and washboard bumps (kept above ~6 m wavelength so the mesh can show it)
  const float rough = (fbm(x * 0.04f + 3.f, z * 0.04f - 9.f, 3, seed_ + 5u) - 0.5f) * 1.2f;
  const float bumps = (vnoise(x * 0.17f, z * 0.17f, seed_ + 9u) - 0.5f) * 0.22f;
  float h = base + mountains + rough + bumps;

  // trails: the land under them is graded smooth, like a bulldozed track
  const float tr = trail(x, z);
  if (tr > 0.001f) h = lerpf(h, base + mountains * 0.6f, tr * 0.9f);

  // gentle, flat-ish start area around the origin
  const float d = std::sqrt(x * x + z * z);
  const float k = smoothstep(25.f, 110.f, d);
  const float spawn = 2.0f + (vnoise(x * 0.05f, z * 0.05f, seed_ + 11u) - 0.5f) * 1.0f;
  return lerpf(spawn, h, k);
}

Vec3 Terrain::normal(float x, float z) const {
  const float e = 0.5f;
  const float dx = height(x + e, z) - height(x - e, z);
  const float dz = height(x, z + e) - height(x, z - e);
  return normalize(Vec3(-dx / (2.f * e), 1.f, -dz / (2.f * e)));
}

float Terrain::grip(float x, float z, float h) const {
  const float wl = waterLevel();
  if (h < wl + 0.5f) return 0.55f;  // under water
  if (h < wl + 2.5f) return 0.70f;  // wet sand / mud at the shore
  const float dirt = smoothstep(0.52f, 0.62f, vnoise(x * 0.02f + 9.f, z * 0.02f + 4.f, seed_ + 13u));
  const float g = lerpf(0.98f, 0.88f, dirt);
  return lerpf(g, 0.92f, trail(x, z));
}

float Terrain::sunShadow(float x, float y, float z) const {
  static const float kSteps[] = {1.5f, 4.f, 8.f, 14.f, 22.f, 34.f, 50.f, 75.f, 110.f};
  const Vec3 s = sunDir();
  float res = 1.f;
  for (float t : kSteps) {
    const float hd = (y + 0.3f + s.y * t) - height(x + s.x * t, z + s.z * t);
    res = std::min(res, 6.f * hd / t);
    if (res <= 0.f) return 0.f;
  }
  return saturate(res);
}

Vec3 Terrain::colorAt(float x, float z, float h, const Vec3& n, float trailV) const {
  const float slope = 1.f - n.y;
  const float m1 = vnoise(x * 0.006f, z * 0.006f, seed_ + 21u);
  const float m2 = vnoise(x * 0.03f, z * 0.03f, seed_ + 22u);
  const float n2 = vnoise(x * 0.55f, z * 0.55f, seed_ + 24u);
  const float n3 = vnoise(x * 1.9f, z * 1.9f, seed_ + 25u);
  const float moist = vnoise(x * 0.01f + 40.f, z * 0.01f - 40.f, seed_ + 26u);

  // lush <-> dry grass, patchy
  const Vec3 lush = lerp(Vec3(0.15f, 0.31f, 0.08f), Vec3(0.24f, 0.42f, 0.11f), m2);
  const Vec3 dry = lerp(Vec3(0.40f, 0.40f, 0.18f), Vec3(0.50f, 0.45f, 0.22f), m2);
  Vec3 grass = lerp(dry, lush, smoothstep(0.30f, 0.65f, moist * 0.7f + m1 * 0.3f));
  grass = grass * (0.88f + 0.24f * n2);

  const Vec3 dirt = lerp(Vec3(0.40f, 0.28f, 0.17f), Vec3(0.53f, 0.40f, 0.26f), n2);
  const Vec3 gravel = lerp(Vec3(0.46f, 0.40f, 0.31f), Vec3(0.60f, 0.54f, 0.43f), n3);
  // layered rock: banded by height, tinted warm/cool
  const float band = 0.5f + 0.5f * std::sin(h * 1.7f + m1 * 6.f);
  const Vec3 rock = lerp(lerp(Vec3(0.34f, 0.33f, 0.33f), Vec3(0.52f, 0.47f, 0.42f), band), Vec3(0.58f, 0.56f, 0.53f), n3 * 0.5f);
  const Vec3 sand = lerp(Vec3(0.72f, 0.64f, 0.43f), Vec3(0.82f, 0.74f, 0.52f), n2);
  const Vec3 snow(0.93f, 0.95f, 0.98f);

  const float wl = waterLevel();
  const float dirtMask = smoothstep(0.50f, 0.60f, vnoise(x * 0.02f + 9.f, z * 0.02f + 4.f, seed_ + 13u));
  Vec3 c = lerp(grass, dirt, dirtMask);
  c = lerp(c, gravel, trailV * (0.75f + 0.25f * n3));                          // graded trail
  c = lerp(c, sand, 1.f - smoothstep(wl + 0.2f, wl + 3.2f, h));                // beach
  c = lerp(c, Vec3(0.20f, 0.17f, 0.11f), (1.f - smoothstep(wl + 2.0f, wl + 4.5f, h)) * 0.5f * moist);  // wet mud edge
  c = lerp(c, rock, smoothstep(0.10f, 0.26f, slope + (m2 - 0.5f) * 0.07f));    // steep = rock
  c = lerp(c, snow, smoothstep(50.f, 64.f, h + (m1 - 0.5f) * 10.f) * (1.f - smoothstep(0.25f, 0.45f, slope)));
  c = lerp(c, Vec3(0.12f, 0.18f, 0.20f), smoothstep(wl + 0.3f, wl - 3.f, h));  // lake bed
  return c;
}

bool Terrain::propInCell(int ix, int iz, Prop& p) const {
  const uint32_t s = seed_ + 101u;
  const float r0 = u01(hash3(ix, iz, s + 1u)), r1 = u01(hash3(ix, iz, s + 2u));
  const float r2 = u01(hash3(ix, iz, s + 3u)), r3 = u01(hash3(ix, iz, s + 4u));
  const float r4 = u01(hash3(ix, iz, s + 5u)), r5 = u01(hash3(ix, iz, s + 6u));
  const float x = (static_cast<float>(ix) + 0.15f + 0.7f * r1) * kPropCell;
  const float z = (static_cast<float>(iz) + 0.15f + 0.7f * r2) * kPropCell;
  if (x * x + z * z < 30.f * 30.f) return false;  // keep the spawn area clear
  if (trail(x, z) > 0.25f) return false;          // keep trails clear

  const float forest = vnoise(x * 0.012f + 100.f, z * 0.012f + 200.f, seed_ + 31u);
  const float h = height(x, z);
  if (h < waterLevel() + 1.2f) return false;
  const float slope = 1.f - normal(x, z).y;

  if (r0 < 0.08f + 0.55f * smoothstep(0.45f, 0.70f, forest) && slope < 0.18f && h < 48.f) {
    p.type = (h > 30.f || r3 > 0.55f) ? 0 : 1;
    p.scale = 0.8f + 0.9f * r4;
    p.radius = 0.32f * p.scale;
    p.topHeight = 5.f * p.scale;
  } else if (r0 > 0.945f) {
    p.type = 2;
    p.scale = 0.7f + 2.3f * r4 * r4;
    p.radius = 0.95f * p.scale;
    p.topHeight = 0.7f * p.scale;
  } else {
    return false;
  }
  p.pos = Vec3(x, h - (p.type == 2 ? 0.15f * p.scale : 0.05f), z);
  p.rot = r5 * 2.f * kPi;
  p.seed = hash3(ix, iz, s + 9u);
  return true;
}

void Terrain::propsAround(float x, float z, std::vector<Prop>& out) const {
  out.clear();
  const int cx = static_cast<int>(std::floor(x / kPropCell));
  const int cz = static_cast<int>(std::floor(z / kPropCell));
  for (int dz = -1; dz <= 1; ++dz) {
    for (int dx = -1; dx <= 1; ++dx) {
      Prop p;
      if (propInCell(cx + dx, cz + dz, p)) out.push_back(p);
    }
  }
}

namespace {

// smooth-shaded cone with a colour gradient (dark at the base, bright at the tip)
void addTier(MeshData& m, const Xform& xf, float r, float h, int seg, const Vec3& cb, const Vec3& ct) {
  if (!mesh::canAdd(m, static_cast<size_t>(seg) * 2)) return;
  const uint16_t base = static_cast<uint16_t>(m.v.size());
  const uint32_t kb = packColor(cb), kt = packColor(ct);
  for (int s = 0; s < seg; ++s) {
    const float a = 2.f * kPi * static_cast<float>(s) / static_cast<float>(seg);
    const Vec3 n = normalize(xf.dir({std::cos(a) * h, r * 0.9f, std::sin(a) * h}));
    const Vec3 p = xf.point({r * std::cos(a), 0.f, r * std::sin(a)});
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, kb});
  }
  for (int s = 0; s < seg; ++s) {
    const float a = 2.f * kPi * (static_cast<float>(s) + 0.5f) / static_cast<float>(seg);
    const Vec3 n = normalize(xf.dir({std::cos(a) * h, r * 0.9f, std::sin(a) * h}));
    const Vec3 p = xf.point({0.f, h, 0.f});
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, kt});
  }
  for (int s = 0; s < seg; ++s) {
    const int s2 = (s + 1) % seg;
    mesh::addTri(m, static_cast<uint16_t>(base + s), static_cast<uint16_t>(base + s2), static_cast<uint16_t>(base + seg + s));
  }
}

// smooth ellipsoid (foliage blob): dark underside, bright top, softly lit from normals
void addBlob(MeshData& m, const Xform& xf, float rx, float ry, int seg, int stacks, const Vec3& cb, const Vec3& ct, uint32_t seed) {
  const size_t nv = static_cast<size_t>(seg) * static_cast<size_t>(stacks - 1) + 2u;
  if (!mesh::canAdd(m, nv)) return;
  const uint16_t base = static_cast<uint16_t>(m.v.size());
  auto push = [&](float cx, float cy, float cz, float t) {
    const Vec3 p = xf.point({cx * rx, cy * ry, cz * rx});
    const Vec3 n = normalize(xf.dir({cx / rx, cy / ry, cz / rx}));
    const Vec3 c = lerp(cb, ct, t);
    m.v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, packColor(c)});
  };
  push(0.f, -1.f, 0.f, 0.f);
  for (int i = 1; i < stacks; ++i) {
    const float phi = kPi * static_cast<float>(i) / static_cast<float>(stacks);
    for (int j = 0; j < seg; ++j) {
      const float th = 2.f * kPi * static_cast<float>(j) / static_cast<float>(seg);
      const float wob = 0.88f + 0.24f * u01(hash3(i, j, seed));
      push(-std::cos(phi) * 0.f + std::sin(phi) * std::cos(th) * wob, -std::cos(phi), std::sin(phi) * std::sin(th) * wob,
           saturate(0.5f - 0.5f * std::cos(phi)));
    }
  }
  push(0.f, 1.f, 0.f, 1.f);
  const uint16_t top = static_cast<uint16_t>(base + nv - 1);
  for (int j = 0; j < seg; ++j) mesh::addTri(m, base, static_cast<uint16_t>(base + 1 + (j + 1) % seg), static_cast<uint16_t>(base + 1 + j));
  for (int i = 0; i < stacks - 2; ++i) {
    for (int j = 0; j < seg; ++j) {
      const int j2 = (j + 1) % seg;
      const uint16_t a = static_cast<uint16_t>(base + 1 + i * seg + j), b = static_cast<uint16_t>(base + 1 + i * seg + j2);
      const uint16_t c = static_cast<uint16_t>(a + seg), d = static_cast<uint16_t>(b + seg);
      mesh::addTri(m, a, b, c);
      mesh::addTri(m, b, d, c);
    }
  }
  const int last = (stacks - 2) * seg;
  for (int j = 0; j < seg; ++j) mesh::addTri(m, top, static_cast<uint16_t>(base + 1 + last + j), static_cast<uint16_t>(base + 1 + last + (j + 1) % seg));
}

}  // namespace

void Terrain::buildChunk(int cx, int cz, int cells, int propLevel, MeshData& out) const {
  out.clear();
  const float x0 = static_cast<float>(cx) * kChunk, z0 = static_cast<float>(cz) * kChunk;
  const float step = kChunk / static_cast<float>(cells);
  const int n = cells + 1;
  out.v.reserve(static_cast<size_t>(n) * n + 4u * n + 9000u);
  out.i.reserve(static_cast<size_t>(cells) * cells * 6u + 8u * n * 3u + 18000u);

  // one height sample per grid point (+2 cell margin) shared by normals and ambient occlusion
  constexpr int M = 2;
  const int G = n + 2 * M;
  std::vector<float> H(static_cast<size_t>(G) * G);
  for (int j = 0; j < G; ++j)
    for (int i = 0; i < G; ++i) H[static_cast<size_t>(j) * G + i] = height(x0 + static_cast<float>(i - M) * step, z0 + static_cast<float>(j - M) * step);
  auto h = [&](int i, int j) { return H[static_cast<size_t>(j + M) * G + (i + M)]; };

  for (int j = 0; j < n; ++j) {
    for (int i = 0; i < n; ++i) {
      const float x = x0 + static_cast<float>(i) * step, z = z0 + static_cast<float>(j) * step;
      const float hc = h(i, j);
      const Vec3 nr = normalize(Vec3(-(h(i + 1, j) - h(i - 1, j)) / (2.f * step), 1.f, -(h(i, j + 1) - h(i, j - 1)) / (2.f * step)));
      Vec3 col = colorAt(x, z, hc, nr, trail(x, z));
      // cheap ambient occlusion from curvature: valleys darker, crests slightly brighter
      const float avg = 0.25f * (h(i + 2, j) + h(i - 2, j) + h(i, j + 2) + h(i, j - 2));
      const float curv = (hc - avg) / (2.f * step);
      col = col * (1.f + clampf(curv * 0.25f, -0.25f, 0.08f));
      // baked soft cast shadows from the surrounding hills (zero runtime cost)
      col = col * lerpf(0.52f, 1.f, sunShadow(x, hc, z));
      out.v.push_back({x, hc, z, nr.x, nr.y, nr.z, packColor(col)});
    }
  }
  for (int j = 0; j < cells; ++j) {
    for (int i = 0; i < cells; ++i) {
      const uint16_t a = static_cast<uint16_t>(j * n + i), b = static_cast<uint16_t>(a + 1);
      const uint16_t c = static_cast<uint16_t>(a + n), d = static_cast<uint16_t>(c + 1);
      mesh::addTri(out, a, c, b);
      mesh::addTri(out, b, c, d);
    }
  }

  // skirts hide cracks between neighbouring chunks of different detail
  auto skirt = [&](const std::vector<int>& edge) {
    const int base = static_cast<int>(out.v.size());
    for (int e : edge) {
      Vertex v = out.v[static_cast<size_t>(e)];
      v.y -= 4.f;
      out.v.push_back(v);
    }
    for (size_t k = 0; k + 1 < edge.size(); ++k) {
      const uint16_t a = static_cast<uint16_t>(edge[k]), b = static_cast<uint16_t>(edge[k + 1]);
      const uint16_t c = static_cast<uint16_t>(base + static_cast<int>(k)), d = static_cast<uint16_t>(c + 1);
      mesh::addTri(out, a, b, c);
      mesh::addTri(out, b, d, c);
    }
  };
  std::vector<int> e0, e1, e2, e3;
  for (int k = 0; k < n; ++k) {
    e0.push_back(k);
    e1.push_back(cells * n + k);
    e2.push_back(k * n);
    e3.push_back(k * n + cells);
  }
  skirt(e0);
  skirt(e1);
  skirt(e2);
  skirt(e3);

  if (propLevel <= 0) return;

  const int ix0 = static_cast<int>(std::floor(x0 / kPropCell)), ix1 = static_cast<int>(std::floor((x0 + kChunk) / kPropCell));
  const int iz0 = static_cast<int>(std::floor(z0 / kPropCell)), iz1 = static_cast<int>(std::floor((z0 + kChunk) / kPropCell));
  for (int iz = iz0; iz <= iz1; ++iz) {
    for (int ix = ix0; ix <= ix1; ++ix) {
      Prop p;
      if (!propInCell(ix, iz, p)) continue;
      if (p.pos.x < x0 || p.pos.x >= x0 + kChunk || p.pos.z < z0 || p.pos.z >= z0 + kChunk) continue;
      const float s = p.scale;
      const float v1 = u01(hashU32(p.seed)), v2 = u01(hashU32(p.seed + 5u));
      // props sit in the sun-shadow of the terrain too
      const float sh = lerpf(0.60f, 1.f, sunShadow(p.pos.x, p.pos.y, p.pos.z));
      Xform base = makeTranslate(p.pos) * makeRotY(p.rot);
      if (p.type == 0) {  // pine: trunk + three smooth tiers
        const Vec3 trunk = Vec3(0.30f, 0.20f, 0.12f) * sh;
        const Vec3 dk = lerp(Vec3(0.04f, 0.17f, 0.08f), Vec3(0.07f, 0.22f, 0.10f), v1) * sh;
        const Vec3 lt = dk * 1.9f;
        mesh::addCylinder(out, base * makeTranslate({0.f, 0.9f * s, 0.f}), 0.17f * s, 0.9f * s, 5, packColor(trunk), false);
        addTier(out, base * makeTranslate({0.f, 1.1f * s, 0.f}), 1.7f * s, 2.6f * s, 8, dk, lt * 0.8f);
        addTier(out, base * makeTranslate({0.f, 2.5f * s, 0.f}), 1.3f * s, 2.3f * s, 8, dk * 1.1f, lt * 0.95f);
        addTier(out, base * makeTranslate({0.f, 3.8f * s, 0.f}), 0.9f * s, 2.0f * s, 7, dk * 1.2f, lt * 1.1f);
      } else if (p.type == 1) {  // broadleaf: trunk + two soft canopy blobs
        const Vec3 trunk = Vec3(0.34f, 0.24f, 0.14f) * sh;
        const Vec3 top = lerp(Vec3(0.26f, 0.46f, 0.12f), Vec3(0.40f, 0.52f, 0.14f), v2) * sh;
        const Vec3 bot = Vec3(0.10f, 0.22f, 0.07f) * sh;
        mesh::addCylinder(out, base * makeTranslate({0.f, 1.1f * s, 0.f}), 0.20f * s, 1.1f * s, 5, packColor(trunk), false);
        addBlob(out, base * makeTranslate({0.f, 3.0f * s, 0.f}), 1.7f * s, 1.5f * s, 8, 4, bot, top, p.seed);
        addBlob(out, base * makeTranslate({0.9f * s, 2.5f * s, 0.4f * s}), 1.1f * s, 1.0f * s, 6, 3, bot, top * 0.95f, p.seed + 7u);
      } else {  // boulder
        const Vec3 rockCol = lerp(Vec3(0.40f, 0.38f, 0.36f), Vec3(0.55f, 0.50f, 0.45f), v1) * sh;
        mesh::addRock(out, base * makeTranslate({0.f, 0.35f * s, 0.f}), 1.0f * s, p.seed, rockCol);
      }
    }
  }

  // bushes (no collision): sparse, 9 m grid with its own hash
  for (int iz = iz0; iz <= iz1; ++iz) {
    for (int ix = ix0; ix <= ix1; ++ix) {
      const uint32_t s = seed_ + 701u;
      if (u01(hash3(ix, iz, s + 1u)) > 0.28f) continue;
      const float x = (static_cast<float>(ix) + u01(hash3(ix, iz, s + 2u))) * kPropCell;
      const float z = (static_cast<float>(iz) + u01(hash3(ix, iz, s + 3u))) * kPropCell;
      if (x < x0 || x >= x0 + kChunk || z < z0 || z >= z0 + kChunk) continue;
      if (x * x + z * z < 20.f * 20.f || trail(x, z) > 0.2f) continue;
      const float y = height(x, z);
      if (y < waterLevel() + 1.5f || y > 42.f || normal(x, z).y < 0.88f) continue;
      const float sc = 0.45f + 0.55f * u01(hash3(ix, iz, s + 4u));
      const Vec3 leaf = lerp(Vec3(0.14f, 0.30f, 0.09f), Vec3(0.28f, 0.40f, 0.10f), u01(hash3(ix, iz, s + 5u))) * lerpf(0.65f, 1.f, sunShadow(x, y, z));
      addBlob(out, makeTranslate({x, y + 0.1f * sc, z}), 0.9f * sc, 0.6f * sc, 6, 3, leaf * 0.45f, leaf * 1.2f, hash3(ix, iz, s + 6u));
    }
  }

}

}  // namespace jeep
