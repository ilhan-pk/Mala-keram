#include "audio.h"

#include <android/log.h>

#include <algorithm>
#include <cmath>

#include "vmath.h"

namespace jeep {
namespace {

constexpr float kTwoPi = 2.f * kPi;

aaudio_data_callback_result_t dataCallback(AAudioStream*, void* user, void* data, int32_t frames) {
  static_cast<Audio*>(user)->render(static_cast<float*>(data), frames);
  return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

}  // namespace

bool Audio::start() {
  if (stream_) return true;
  AAudioStreamBuilder* b = nullptr;
  if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
  AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
  AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
  AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
  AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
  AAudioStreamBuilder_setChannelCount(b, 1);
#if __ANDROID_API__ >= 28
  AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
#endif
  AAudioStreamBuilder_setDataCallback(b, dataCallback, this);
  const aaudio_result_t res = AAudioStreamBuilder_openStream(b, &stream_);
  AAudioStreamBuilder_delete(b);
  if (res != AAUDIO_OK) {
    __android_log_print(ANDROID_LOG_WARN, "OffroadJeep", "AAudio open failed: %s", AAudio_convertResultToText(res));
    stream_ = nullptr;
    return false;
  }
  sampleRate_ = AAudioStream_getSampleRate(stream_);
  if (sampleRate_ <= 0) sampleRate_ = 44100;
  AAudioStream_requestStart(stream_);
  return true;
}

void Audio::stop() {
  if (!stream_) return;
  AAudioStream_requestStop(stream_);
  AAudioStream_close(stream_);
  stream_ = nullptr;
}

void Audio::render(float* out, int frames) {
  const float inv = 1.f / static_cast<float>(sampleRate_);
  const float rpmT = rpm_.load(), loadT = throttle_.load(), speedT = speed_.load(), slipT = slip_.load();
  const float water = water_.load();
  const float hit = impact_.exchange(0.f);
  if (hit > 0.f) crashEnv_ = std::min(1.5f, crashEnv_ + hit * 0.08f);

  const float kRpm = inv / 0.06f, kLoad = inv / 0.10f, kSlow = inv / 0.25f;
  for (int n = 0; n < frames; ++n) {
    rpmS_ += (rpmT - rpmS_) * kRpm;
    loadS_ += (loadT - loadS_) * kLoad;
    speedS_ += (speedT - speedS_) * kSlow;
    slipS_ += (slipT - slipS_) * kSlow;

    // 4-cylinder four-stroke: two firing pulses per crank revolution
    const float f = rpmS_ / 60.f * 2.f * (1.f + 0.004f * noise());
    phase_ += f * inv;
    if (phase_ >= 1.f) phase_ -= 1.f;
    subPhase_ += f * 0.5f * inv;
    if (subPhase_ >= 1.f) subPhase_ -= 1.f;

    float eng = 0.f;
    const float drive = 0.55f + 0.7f * loadS_;
    float amp = 1.f;
    for (int k = 1; k <= 9; ++k) {
      eng += amp * std::sin(kTwoPi * static_cast<float>(k) * phase_);
      amp *= 0.70f + 0.12f * loadS_;
    }
    eng += 0.7f * std::sin(kTwoPi * subPhase_);  // lumpy sub-harmonic
    eng *= 0.11f * drive;

    // intake / mechanical noise, louder with load
    const float nz = noise();
    lp1_ += (nz - lp1_) * 0.15f;
    const float intake = lp1_ * (0.03f + 0.10f * loadS_);

    // wind
    lp2_ += (nz - lp2_) * 0.05f;
    const float wind = lp2_ * std::min(0.22f, speedS_ * speedS_ * 0.00022f);

    // gravel / dirt rumble on the tyres, plus a squeal-ish hiss when sliding
    roadLp_ += (nz - roadLp_) * 0.25f;
    const float road = roadLp_ * std::min(0.12f, speedS_ * 0.004f) * (1.f + 2.f * slipS_);

    // crash thump: low-passed noise with exponential decay
    crashLp_ += (nz - crashLp_) * 0.04f;
    crashEnv_ *= 0.99985f;
    const float crash = crashLp_ * crashEnv_ * 1.6f;

    float s = (eng + intake + wind + road + crash) * (water > 0.5f ? 0.75f : 1.f);
    s = s / (1.f + std::fabs(s));  // soft clip
    out[n] = s * 0.9f;
  }
}

}  // namespace jeep
