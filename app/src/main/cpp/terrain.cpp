#include "terrain.h"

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

}  // namespace

float Terrain::height(float x, float z) const {
  // broad valleys and hills
  const float base = (fbm(x * 0.0028f, z * 0.0028f, 3, seed_) - 0.5f) * 70.f;
  // ridged mountain ranges, masked so they only appear in some regions
  const float mask = smoothstep(0.58f, 0.80f, vnoise(x * 0.0015f + 50.f, z * 0.0015f - 20.f, seed_ + 7u));
  float r = 1.f - std::fabs(2.f * fbm(x * 0.0045f + 11.f, z * 0.0045f + 7.f, 2, seed_ + 3u) - 1.f);
  r *= r;
  const float mountains = r * mask * 55.f;
  // rolling bumps and washboard detail (kept below ~6 m wavelength so the mesh can show it)
  const float rough = (fbm(x * 0.04f + 3.f, z * 0.04f - 9.f, 3, seed_ + 5u) - 0.5f) * 2.0f;
  const float bumps = (vnoise(x * 0.17f, z * 0.17f, seed_ + 9u) - 0.5f) * 0.30f;
  const float h = base + mountains + rough + bumps;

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
  return lerpf(0.98f, 0.88f, dirt);
}

Vec3 Terrain::colorAt(float x, float z, float h, const Vec3& n) const {
  const float slope = 1.f - n.y;
  const float n1 = vnoise(x * 0.07f, z * 0.07f, seed_ + 21u);
  const float n2 = vnoise(x * 0.55f, z * 0.55f, seed_ + 22u);
  const float n3 = vnoise(x * 0.012f, z * 0.012f, seed_ + 23u);
  const Vec3 grass = lerp(lerp(Vec3(0.20f, 0.36f, 0.11f), Vec3(0.36f, 0.50f, 0.18f), n1), Vec3(0.30f, 0.42f, 0.14f), n2 * 0.4f);
  const Vec3 dirt = lerp(Vec3(0.42f, 0.30f, 0.18f), Vec3(0.52f, 0.39f, 0.25f), n2);
  const Vec3 rock = lerp(Vec3(0.36f, 0.35f, 0.34f), Vec3(0.55f, 0.52f, 0.49f), n2);
  const Vec3 sand = lerp(Vec3(0.72f, 0.64f, 0.43f), Vec3(0.80f, 0.72f, 0.50f), n2);
  const Vec3 snow(0.93f, 0.95f, 0.98f);

  const float wl = waterLevel();
  const float dirtMask = smoothstep(0.50f, 0.60f, vnoise(x * 0.02f + 9.f, z * 0.02f + 4.f, seed_ + 13u));
  Vec3 c = lerp(grass, dirt, dirtMask);
  c = lerp(c, sand, 1.f - smoothstep(wl + 0.2f, wl + 3.2f, h));            // beach
  c = lerp(c, rock, smoothstep(0.10f, 0.28f, slope + (n3 - 0.5f) * 0.06f)); // steep = rock
  c = lerp(c, snow, smoothstep(52.f, 66.f, h + (n1 - 0.5f) * 10.f) * (1.f - smoothstep(0.25f, 0.45f, slope)));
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

void Terrain::buildChunk(int cx, int cz, int cells, bool withProps, MeshData& out) const {
  out.clear();
  const float x0 = static_cast<float>(cx) * kChunk, z0 = static_cast<float>(cz) * kChunk;
  const float step = kChunk / static_cast<float>(cells);
  const int n = cells + 1;
  out.v.reserve(static_cast<size_t>(n) * n + 4u * n + 6000u);
  out.i.reserve(static_cast<size_t>(cells) * cells * 6u + 8u * n * 3u + 12000u);

  for (int j = 0; j < n; ++j) {
    for (int i = 0; i < n; ++i) {
      const float x = x0 + static_cast<float>(i) * step, z = z0 + static_cast<float>(j) * step;
      const float h = height(x, z);
      const Vec3 nr = normal(x, z);
      Vec3 col = colorAt(x, z, h, nr);
      // cheap ambient occlusion: valleys darker, crests slightly brighter
      const float avg = 0.25f * (height(x + 5.f, z) + height(x - 5.f, z) + height(x, z + 5.f) + height(x, z - 5.f));
      const float ao = 1.f + clampf((h - avg) * 0.05f, -0.25f, 0.08f);
      col = col * ao;
      out.v.push_back({x, h, z, nr.x, nr.y, nr.z, packColor(col)});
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
    e0.push_back(k);                // z = z0 row
    e1.push_back(cells * n + k);    // z = z0 + chunk row
    e2.push_back(k * n);            // x = x0 column
    e3.push_back(k * n + cells);    // x = x0 + chunk column
  }
  skirt(e0);
  skirt(e1);
  skirt(e2);
  skirt(e3);

  if (!withProps) return;

  const int ix0 = static_cast<int>(std::floor(x0 / kPropCell)), ix1 = static_cast<int>(std::floor((x0 + kChunk) / kPropCell));
  const int iz0 = static_cast<int>(std::floor(z0 / kPropCell)), iz1 = static_cast<int>(std::floor((z0 + kChunk) / kPropCell));
  for (int iz = iz0; iz <= iz1; ++iz) {
    for (int ix = ix0; ix <= ix1; ++ix) {
      Prop p;
      if (!propInCell(ix, iz, p)) continue;
      if (p.pos.x < x0 || p.pos.x >= x0 + kChunk || p.pos.z < z0 || p.pos.z >= z0 + kChunk) continue;
      const float s = p.scale;
      const float v1 = u01(hashU32(p.seed)), v2 = u01(hashU32(p.seed + 5u));
      Xform base = makeTranslate(p.pos) * makeRotY(p.rot);
      if (p.type == 0) {  // pine
        const Vec3 trunk(0.28f, 0.19f, 0.11f);
        const Vec3 leaf = lerp(Vec3(0.05f, 0.20f, 0.09f), Vec3(0.10f, 0.29f, 0.13f), v1);
        mesh::addCylinder(out, base * makeTranslate({0.f, 1.0f * s, 0.f}), 0.20f * s, 1.0f * s, 6, packColor(trunk), false);
        mesh::addCone(out, base * makeTranslate({0.f, 1.2f * s, 0.f}), 1.75f * s, 2.5f * s, 8, packColor(leaf));
        mesh::addCone(out, base * makeTranslate({0.f, 2.5f * s, 0.f}), 1.35f * s, 2.3f * s, 8, packColor(leaf * 1.08f));
        mesh::addCone(out, base * makeTranslate({0.f, 3.7f * s, 0.f}), 0.95f * s, 2.0f * s, 7, packColor(leaf * 1.16f));
      } else if (p.type == 1) {  // broadleaf
        const Vec3 trunk(0.33f, 0.22f, 0.13f);
        const Vec3 leaf = lerp(Vec3(0.17f, 0.34f, 0.10f), Vec3(0.30f, 0.45f, 0.12f), v2);
        mesh::addCylinder(out, base * makeTranslate({0.f, 1.3f * s, 0.f}), 0.24f * s, 1.3f * s, 6, packColor(trunk), false);
        mesh::addRock(out, base * makeTranslate({0.f, 3.2f * s, 0.f}), 1.9f * s, p.seed, leaf);
        mesh::addRock(out, base * makeTranslate({0.8f * s, 2.7f * s, 0.5f * s}), 1.2f * s, p.seed + 3u, leaf * 1.1f);
      } else {  // boulder
        const Vec3 rockCol = lerp(Vec3(0.40f, 0.38f, 0.36f), Vec3(0.55f, 0.50f, 0.45f), v1);
        mesh::addRock(out, base * makeTranslate({0.f, 0.35f * s, 0.f}), 1.0f * s, p.seed, rockCol);
      }
    }
  }
}

}  // namespace jeep
