/**
 * Fairy Tapes · Doggystyle — 12 dB/oct Butterworth high-pass for the detectors (never in the audio path).
 */

#pragma once

#include "util.h"

namespace FairyTapes::Doggystyle::DSP {

class DetectorHp {
public:
  void prepare(double sampleRate) {
    sampleRate_ = sampleRate;
    update();
    reset();
  }

  void setCutoffHz(float hz) {
    if (hz == cutoffHz_)
      return;
    cutoffHz_ = hz;
    update();
  }

  float process(float x, int channel) {
    State& s = state_[channel & 1];
    const float y = b0_ * x + s.z1;   // transposed direct form II
    s.z1 = flushTiny(b1_ * x - a1_ * y + s.z2);
    s.z2 = flushTiny(b2_ * x - a2_ * y);
    return y;
  }

  void reset() { state_[0] = state_[1] = State{}; }

private:
  struct State {
    float z1 = 0.0f, z2 = 0.0f;
  };

  void update() {
    const double hz = std::clamp(static_cast<double>(cutoffHz_), 1.0, 0.45 * sampleRate_);
    const double w = 6.283185307179586 * hz / sampleRate_;
    const double cosw = std::cos(w);
    const double alpha = std::sin(w) / (2.0 * 0.7071067811865476);
    const double a0 = 1.0 + alpha;
    b0_ = static_cast<float>((1.0 + cosw) / 2.0 / a0);
    b1_ = static_cast<float>(-(1.0 + cosw) / a0);
    b2_ = b0_;
    a1_ = static_cast<float>(-2.0 * cosw / a0);
    a2_ = static_cast<float>((1.0 - alpha) / a0);
  }

  double sampleRate_ = 48000.0;
  float cutoffHz_ = 80.0f;
  float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f, a1_ = 0.0f, a2_ = 0.0f;
  State state_[2];
};

} // namespace FairyTapes::Doggystyle::DSP
