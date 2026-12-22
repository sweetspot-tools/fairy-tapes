#include "chain.h"
#include <algorithm>
#include <cmath>

namespace FairyTapes::Doggystyle {

DSP::ParallelParams toParallelParams(const double* p) {
  DSP::ParallelParams out;
  out.slapAmount = static_cast<float>(p[kSlapAmount]);
  out.slapRatioIndex = slapRatioIndexFromNorm(p[kSlapRatio]);
  out.slapAttackMs = static_cast<float>(slapAttackMsFromNorm(p[kSlapAttack]));
  out.slapReleaseMs = static_cast<float>(slapReleaseMsFromNorm(p[kSlapRelease]));
  out.thumpAmount = static_cast<float>(p[kThumpAmount]);
  out.thumpAttackMs = static_cast<float>(thumpAttackMsFromNorm(p[kThumpAttack]));
  out.thumpReleaseMs = static_cast<float>(thumpReleaseMsFromNorm(p[kThumpRelease]));
  out.detectorHpHz = static_cast<float>(detectorHpHzFromNorm(p[kDetectorHp]));
  out.blend = static_cast<float>(p[kBlend]);
  out.mix = static_cast<float>(p[kMix]);
  return out;
}

namespace {
// A NaN or an infinity would index the colour stages' tables out of bounds (and stay in the filters for good): it
// becomes silence, and absurd levels (36 dB over full scale) are clipped.
float sane(float x) { return std::isfinite(x) ? std::clamp(x, -64.0f, 64.0f) : 0.0f; }
}

void Chain::prepare(double sampleRate, int maxBlockSize) {
  sampleRate_ = sampleRate;
  parallel_.prepare(sampleRate, maxBlockSize);
  for (DSP::Ramp* ramp : {&inputGain_, &outputGain_, &active_})
    ramp->prepare(sampleRate);
  for (auto& d : dry_)
    d.assign(static_cast<std::size_t>(std::max(1, maxBlockSize)), 0.0f);
  // A new rate resets the NAM model (it allocates): here rather than on the audio thread.
  nam_.setSampleRate(sampleRate);
}

void Chain::setParams(const double* p) {
  active_.set(p[kBypass] >= 0.5 ? 0.0f : 1.0f);
  inputGain_.set(static_cast<float>(dbToLinear(gainDbFromNorm(p[kInput]))));
  outputGain_.set(static_cast<float>(dbToLinear(gainDbFromNorm(p[kOutput]))));
  namOn_ = namStageOn(p[kNamBypass]);   // never while NAM is unavailable (kNamEnabled, params.h)
  namDrive_ = static_cast<float>(p[kNamDrive]);
  parallel_.setParams(toParallelParams(p));
}

namespace {
float peakOf(const float* x, int n, float peak) {
  for (int i = 0; i < n; ++i) {
    const float a = std::fabs(x[i]);
    if (a > peak) peak = a;   // false for NaN
  }
  return peak;
}
}  // namespace

void Chain::process(float* left, float* right, int numSamples) {
  inputPeak_[0] = inputPeak_[1] = 0.0f;
  const int capacity = static_cast<int>(dry_[0].size());
  if (capacity == 0 || active_.restsAt(0.0f)) {
    inputPeak_[0] = peakOf(left, numSamples, 0.0f);   // not prepared, or bypassed: the buffers stay as they are
    inputPeak_[1] = peakOf(right, numSamples, 0.0f);
    return;
  }
  for (int offset = 0; offset < numSamples; offset += capacity)
    processChunk(left + offset, right + offset, std::min(capacity, numSamples - offset));
}

void Chain::processChunk(float* left, float* right, int numSamples) {
  std::copy(left, left + numSamples, dry_[0].begin());
  std::copy(right, right + numSamples, dry_[1].begin());
  for (int i = 0; i < numSamples; ++i) {
    const float gain = inputGain_.next();
    left[i] = sane(left[i]) * gain;
    right[i] = sane(right[i]) * gain;
  }
  inputPeak_[0] = peakOf(left, numSamples, inputPeak_[0]);   // after the INPUT gain: the IN meter
  inputPeak_[1] = peakOf(right, numSamples, inputPeak_[1]);
  parallel_.process(left, right, numSamples);
  if (namOn_) {
    nam_.setSampleRate(sampleRate_);   // free while unchanged
    nam_.setDrive(namDrive_);
    nam_.process(left, right, numSamples);
  }
  for (int i = 0; i < numSamples; ++i) {
    const float gain = outputGain_.next();
    const float active = active_.next();
    left[i] *= gain;
    right[i] *= gain;
    if (active != 1.0f) {
      left[i] = dry_[0][i] + active * (left[i] - dry_[0][i]);
      right[i] = dry_[1][i] + active * (right[i] - dry_[1][i]);
    }
  }
}

} // namespace FairyTapes::Doggystyle
