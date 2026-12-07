#include "models.h"

namespace jeep {
namespace {

using namespace mesh;

uint32_t C(float r, float g, float b) { return packColor(r, g, b); }

void box(MeshData& m, const Vec3& c, const Vec3& half, uint32_t col) {
  addBox(m, makeTranslate(c), half, col);
}
void boxRot(MeshData& m, const Xform& x, const Vec3& half, uint32_t col) { addBox(m, x, half, col); }

// cylinder whose axis runs along local Z
void cylZ(MeshData& m, const Vec3& c, float r, float halfLen, int seg, uint32_t col) {
  addCylinder(m, makeTranslate(c) * makeRotX(kPi * 0.5f), r, halfLen, seg, col, true);
}

}  // namespace

MeshData buildJeepBody() {
  MeshData m;
  const uint32_t paint = C(0.16f, 0.36f, 0.20f);      // forest green
  const uint32_t paintDark = C(0.10f, 0.24f, 0.13f);
  const uint32_t black = C(0.05f, 0.05f, 0.055f);
  const uint32_t grey = C(0.30f, 0.31f, 0.33f);
  const uint32_t chrome = C(0.72f, 0.74f, 0.78f);
  const uint32_t glass = C(0.42f, 0.60f, 0.70f);
  const uint32_t seat = C(0.12f, 0.10f, 0.09f);
  const uint32_t stripe = C(0.92f, 0.55f, 0.10f);

  // tub + hood
  box(m, {0.f, -0.05f, -0.15f}, {0.74f, 0.30f, 1.30f}, paint);
  box(m, {0.f, 0.08f, 1.15f}, {0.70f, 0.24f, 0.62f}, paint);
  box(m, {0.f, 0.325f, 1.15f}, {0.22f, 0.012f, 0.60f}, stripe);  // bonnet stripe
  box(m, {0.f, -0.40f, 0.f}, {0.56f, 0.06f, 1.55f}, black);       // underbody / skid plate
  box(m, {0.f, 0.28f, -0.15f}, {0.77f, 0.03f, 1.28f}, paintDark); // tub rim

  // grille
  box(m, {0.f, 0.10f, 1.78f}, {0.56f, 0.21f, 0.03f}, black);
  for (int i = 0; i < 7; ++i) box(m, {-0.42f + 0.14f * static_cast<float>(i), 0.10f, 1.805f}, {0.035f, 0.19f, 0.02f}, paint);
  // headlights + rings
  for (int s = -1; s <= 1; s += 2) {
    const float x = 0.50f * static_cast<float>(s);
    cylZ(m, {x, 0.15f, 1.79f}, 0.15f, 0.03f, 14, chrome);
    cylZ(m, {x, 0.15f, 1.825f}, 0.115f, 0.03f, 14, C(1.f, 0.95f, 0.75f));
    box(m, {0.74f * static_cast<float>(s), 0.10f, 1.70f}, {0.03f, 0.04f, 0.05f}, C(1.f, 0.55f, 0.1f));  // indicators
  }
  // bumpers + tow hooks
  box(m, {0.f, -0.22f, 1.88f}, {0.86f, 0.09f, 0.09f}, grey);
  box(m, {0.f, -0.22f, -1.78f}, {0.86f, 0.09f, 0.09f}, grey);
  box(m, {-0.35f, -0.30f, 1.97f}, {0.05f, 0.04f, 0.05f}, C(0.8f, 0.1f, 0.1f));
  box(m, {0.35f, -0.30f, 1.97f}, {0.05f, 0.04f, 0.05f}, C(0.8f, 0.1f, 0.1f));
  // fender flares
  for (int s = -1; s <= 1; s += 2) {
    const float x = 0.93f * static_cast<float>(s);
    box(m, {x, 0.27f, 1.22f}, {0.17f, 0.035f, 0.52f}, black);
    box(m, {x, 0.27f, -1.22f}, {0.17f, 0.035f, 0.52f}, black);
    box(m, {0.80f * static_cast<float>(s), 0.14f, 1.22f}, {0.05f, 0.14f, 0.50f}, paintDark);
    box(m, {0.80f * static_cast<float>(s), 0.14f, -1.22f}, {0.05f, 0.14f, 0.50f}, paintDark);
  }
  // tail lights
  box(m, {0.60f, 0.03f, -1.455f}, {0.09f, 0.12f, 0.02f}, C(0.85f, 0.05f, 0.05f));
  box(m, {-0.60f, 0.03f, -1.455f}, {0.09f, 0.12f, 0.02f}, C(0.85f, 0.05f, 0.05f));

  // windshield: frame + glass, leaned back
  const Xform wsT = makeTranslate({0.f, 0.60f, 0.52f}) * makeRotX(-0.28f);
  boxRot(m, wsT * makeTranslate({0.f, 0.f, 0.f}), {0.66f, 0.24f, 0.012f}, glass);
  boxRot(m, wsT * makeTranslate({-0.70f, 0.f, 0.f}), {0.03f, 0.27f, 0.03f}, black);
  boxRot(m, wsT * makeTranslate({0.70f, 0.f, 0.f}), {0.03f, 0.27f, 0.03f}, black);
  boxRot(m, wsT * makeTranslate({0.f, 0.26f, 0.f}), {0.73f, 0.025f, 0.03f}, black);
  boxRot(m, wsT * makeTranslate({0.f, -0.25f, 0.f}), {0.73f, 0.025f, 0.03f}, black);
  // mirrors
  box(m, {-0.84f, 0.50f, 0.62f}, {0.05f, 0.07f, 0.02f}, black);
  box(m, {0.84f, 0.50f, 0.62f}, {0.05f, 0.07f, 0.02f}, black);

  // roll cage
  const float cageY = 0.92f;
  for (int s = -1; s <= 1; s += 2) {
    const float x = 0.72f * static_cast<float>(s);
    box(m, {x, cageY, -0.35f}, {0.028f, 0.028f, 0.95f}, black);               // top rail
    box(m, {x, 0.58f, -1.28f}, {0.028f, 0.34f, 0.028f}, black);               // rear upright
    box(m, {x, 0.58f, -0.35f}, {0.028f, 0.34f, 0.028f}, black);               // mid upright
  }
  box(m, {0.f, cageY, -0.35f}, {0.72f, 0.028f, 0.028f}, black);
  box(m, {0.f, cageY, -1.28f}, {0.72f, 0.028f, 0.028f}, black);
  // light bar
  box(m, {0.f, 1.02f, 0.30f}, {0.55f, 0.05f, 0.05f}, black);
  for (int i = 0; i < 4; ++i) box(m, {-0.33f + 0.22f * static_cast<float>(i), 1.02f, 0.355f}, {0.07f, 0.035f, 0.015f}, C(1.f, 0.97f, 0.85f));

  // seats + steering wheel (right-hand drive)
  for (int s = -1; s <= 1; s += 2) {
    const float x = 0.33f * static_cast<float>(s);
    box(m, {x, 0.20f, -0.05f}, {0.26f, 0.05f, 0.28f}, seat);
    boxRot(m, makeTranslate({x, 0.52f, -0.32f}) * makeRotX(-0.12f), {0.26f, 0.30f, 0.05f}, seat);
  }
  box(m, {0.f, 0.20f, -0.85f}, {0.60f, 0.05f, 0.24f}, seat);  // rear bench
  box(m, {0.f, 0.20f, 0.55f}, {0.60f, 0.12f, 0.08f}, black);  // dashboard
  addCylinder(m, makeTranslate({0.33f, 0.42f, 0.30f}) * makeRotX(1.0f), 0.17f, 0.012f, 12, black, true);

  // snorkel (right A-pillar)
  box(m, {0.80f, 0.62f, 0.78f}, {0.035f, 0.38f, 0.035f}, black);
  box(m, {0.80f, 0.98f, 0.70f}, {0.04f, 0.04f, 0.10f}, black);

  // spare wheel on the tailgate
  addCylinder(m, makeTranslate({0.f, 0.08f, -1.55f}) * makeRotX(kPi * 0.5f), 0.40f, 0.14f, 20, black, true);
  addCylinder(m, makeTranslate({0.f, 0.08f, -1.69f}) * makeRotX(kPi * 0.5f), 0.24f, 0.01f, 14, chrome, true);
  return m;
}

MeshData buildJeepWheel() {
  MeshData m;
  const uint32_t rubber = packColor(0.045f, 0.045f, 0.05f);
  const uint32_t tread = packColor(0.07f, 0.07f, 0.075f);
  const uint32_t rim = packColor(0.62f, 0.64f, 0.68f);
  const uint32_t hub = packColor(0.18f, 0.18f, 0.20f);
  const Xform axisX = makeRotZ(kPi * 0.5f);  // cylinder axis Y -> X

  constexpr float R = 0.40f, HW = 0.16f;
  // tyre body
  addCylinder(m, axisX, R, HW, 22, rubber, true);
  // chunky tread blocks around the circumference (they make the spin visible)
  constexpr int kBlocks = 22;
  for (int i = 0; i < kBlocks; ++i) {
    const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(kBlocks);
    const Xform x = makeRotX(a) * makeTranslate({0.f, R + 0.008f, 0.f});
    addBox(m, x, {HW * 0.92f, 0.022f, 0.055f}, tread);
  }
  // rim, dark hub cap and bolts on both faces
  addCylinder(m, axisX, 0.245f, HW + 0.006f, 16, rim, true);
  for (int side = -1; side <= 1; side += 2) {
    const float x = (HW + 0.012f) * static_cast<float>(side);
    addCylinder(m, makeTranslate({x, 0.f, 0.f}) * axisX, 0.085f, 0.01f, 10, hub, true);
    for (int b = 0; b < 6; ++b) {
      const float a = 2.f * kPi * static_cast<float>(b) / 6.f;
      addBox(m, makeTranslate({x, 0.15f * std::cos(a), 0.15f * std::sin(a)}), {0.012f, 0.014f, 0.014f}, hub);
    }
  }
  return m;
}

}  // namespace jeep
