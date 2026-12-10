/**
 * Fairy Tapes · Doggystyle — small DSP helpers shared by the two compressors.
 */

#pragma once

#include <algorithm>
#include <cmath>

namespace FairyTapes::Doggystyle::DSP {

inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float gainToDb(float g) { return 20.0f * std::log10(std::max(g, 1e-9f)); }

/// One-pole smoothing coefficient for a time constant in milliseconds.
inline float timeCoeff(float ms, double sampleRate) {
  return static_cast<float>(std::exp(-1.0 / (std::max(ms, 0.001f) * 0.001 * sampleRate)));
}

/// Keeps decaying states out of the denormal range.
inline float flushTiny(float v) { return std::fabs(v) < 1e-15f ? 0.0f : v; }

/// Soft ceiling: transparent up to `knee`, then bends towards `ceiling` without ever passing it.
inline float softCeiling(float x, float knee = 2.0f, float ceiling = 3.9f) {
  const float a = std::fabs(x);
  if (a <= knee)
    return x;
  const float room = ceiling - knee;
  return std::copysign(knee + room * std::tanh((a - knee) / room), x);
}

/**
 * Digital silence at the input. The colour stages have DC blockers that keep a tiny residue (and end up in denormals):
 * after 200 ms of exact zeros the owner resets them and writes zeros until signal returns.
 */
class SilenceGate {
public:
  enum class State { Running, JustClosed, Closed };

  void prepare(double sampleRate) { hold_ = static_cast<int>(0.2 * sampleRate); reset(); }
  void reset() { count_ = 0; }

  State feed(float left, float right) {
    if (left != 0.0f || right != 0.0f) {
      count_ = 0;
      return State::Running;
    }
    if (count_ > hold_)
      return State::Closed;
    return ++count_ > hold_ ? State::JustClosed : State::Running;
  }

private:
  int hold_ = 9600;
  int count_ = 0;
};

} // namespace FairyTapes::Doggystyle::DSP
