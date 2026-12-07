#pragma once
#include <vector>

#include "renderer.h"
#include "vehicle.h"

namespace jeep {

struct Pointer {
  int id = -1;
  float x = 0.f, y = 0.f;
  bool fresh = false;  // finger went down since the last HUD update
};

struct HudState {
  float speedKmh = 0.f;
  float rpm = 900.f;
  int gear = 1;
  bool lowRange = false;
  bool handbrake = false;
  float odometerKm = 0.f;
  int cameraMode = 0;
};

// Pixel-space drawing helpers
struct Canvas {
  Batch b;
  void quad(float x, float y, float w, float h, uint32_t col);
  void quadGrad(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
  void roundRect(float x, float y, float w, float h, float r, uint32_t col);
  void line(float x0, float y0, float x1, float y1, float thick, uint32_t col);
  void disc(float cx, float cy, float r, int seg, uint32_t centre, uint32_t edge);
  void arc(float cx, float cy, float rIn, float rOut, float a0, float a1, int seg, uint32_t col);
  void text(const char* s, float x, float y, float px, uint32_t col, bool centred = false);
  float textWidth(const char* s, float px) const;
};

class Hud {
 public:
  void layout(int w, int h);
  // reads the pointer list, returns driver input; sets one-shot flags
  VehicleInput update(const std::vector<Pointer>& ptrs, float dt);
  void draw(Renderer& r, const HudState& s);

  bool consumeReset() { const bool v = reset_; reset_ = false; return v; }
  bool consumeCamera() { const bool v = camera_; camera_ = false; return v; }
  bool lowRange() const { return lowRange_; }

 private:
  struct Rect { float x = 0, y = 0, w = 0, h = 0; bool hit(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };
  void button(Canvas& c, const Rect& r, bool active, const char* label, uint32_t tint);

  int W_ = 1, H_ = 1;
  float u_ = 1.f;
  Rect left_, right_, gas_, brake_, hand_, btnReset_, btnCam_, btnLow_;
  bool pLeft_ = false, pRight_ = false, pGas_ = false, pBrake_ = false, pHand_ = false;
  float steer_ = 0.f, gasV_ = 0.f, brakeV_ = 0.f;
  bool lowRange_ = false, reset_ = false, camera_ = false;
};

}  // namespace jeep
