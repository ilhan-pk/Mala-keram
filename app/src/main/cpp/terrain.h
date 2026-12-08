#pragma once
#include <vector>

#include "meshbuilder.h"
#include "vmath.h"

namespace jeep {

// Trees and boulders are generated deterministically per cell, so they never need to be stored.
struct Prop {
  Vec3 pos;
  float scale = 1.f;
  float rot = 0.f;
  int type = 0;  // 0 pine, 1 round tree, 2 boulder
  float radius = 0.4f;  // collision radius on the ground plane
  float topHeight = 4.f;  // height above ground used for collision tests
  uint32_t seed = 0;
};

class Terrain {
 public:
  static constexpr float kChunk = 64.f;     // metres per streamed chunk
  static constexpr float kPropCell = 9.f;   // one possible prop per cell

  explicit Terrain(uint32_t seed = 1337u) : seed_(seed) {}

  // Direction towards the sun, shared with the renderer so baked shadows match the lighting.
  static Vec3 sunDir() { return normalize(Vec3(0.45f, 0.60f, 0.42f)); }

  float height(float x, float z) const;
  Vec3 normal(float x, float z) const;
  float waterLevel() const { return -14.f; }
  float grip(float x, float z, float h) const;  // tyre friction coefficient of the surface
  float trail(float x, float z) const;          // 0..1, 1 on a dirt trail

  bool propInCell(int ix, int iz, Prop& out) const;
  void propsAround(float x, float z, std::vector<Prop>& out) const;  // 3x3 cells around a point

  // Builds one chunk. cells = quads per side. propLevel: 0 terrain only, 1 + trees/boulders/bushes, 2 + grass tufts.
  void buildChunk(int cx, int cz, int cells, int propLevel, MeshData& out) const;

 private:
  Vec3 colorAt(float x, float z, float h, const Vec3& n, float trailV) const;
  float sunShadow(float x, float y, float z) const;
  uint32_t seed_;
};

}  // namespace jeep
