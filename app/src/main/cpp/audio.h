#pragma once
#include <aaudio/AAudio.h>

#include <atomic>

namespace jeep {

// Fully synthesised engine / wind / tyre / crash sound through AAudio (no asset files).
class Audio {
 public:
  ~Audio() { stop(); }
  bool start();
  void stop();
  bool running() const { return stream_ != nullptr; }

  void setParams(float rpm, float throttle, float speedMs, float slip, bool inWater) {
    rpm_.store(rpm);
    throttle_.store(throttle);
    speed_.store(speedMs);
    slip_.store(slip);
    water_.store(inWater ? 1.f : 0.f);
  }
  void impact(float strength) {
    float cur = impact_.load();
    while (strength > cur && !impact_.compare_exchange_weak(cur, strength)) {}
  }

  // called from the audio thread
  void render(float* out, int frames);

 private:
  AAudioStream* stream_ = nullptr;
  int sampleRate_ = 44100;

  std::atomic<float> rpm_{900.f}, throttle_{0.f}, speed_{0.f}, slip_{0.f}, water_{0.f}, impact_{0.f};

  // synth state (audio thread only)
  float phase_ = 0.f, subPhase_ = 0.f, rpmS_ = 900.f, loadS_ = 0.f, speedS_ = 0.f, slipS_ = 0.f;
  float lp1_ = 0.f, lp2_ = 0.f, windLp_ = 0.f, roadLp_ = 0.f, crashEnv_ = 0.f, crashLp_ = 0.f;
  unsigned rng_ = 12345u;
  float noise() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int>(rng_ >> 8) - (1 << 23)) / static_cast<float>(1 << 23);
  }
};

}  // namespace jeep
