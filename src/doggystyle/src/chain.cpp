#include "chain.h"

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

void Chain::prepare(double sampleRate, int maxBlockSize) {
  sampleRate_ = sampleRate;
  parallel_.prepare(sampleRate, maxBlockSize);
  // A new rate resets the NAM model (it allocates): here rather than on the audio thread.
  nam_.setSampleRate(sampleRate);
}

void Chain::setParams(const double* p) {
  bypass_ = p[kBypass] >= 0.5;
  inputGain_ = static_cast<float>(dbToLinear(gainDbFromNorm(p[kInput])));
  outputGain_ = static_cast<float>(dbToLinear(gainDbFromNorm(p[kOutput])));
  namOn_ = p[kNamBypass] < 0.5;
  namDrive_ = static_cast<float>(p[kNamDrive]);
  parallel_.setParams(toParallelParams(p));
}

void Chain::process(float* left, float* right, int numSamples) {
  if (bypass_ || numSamples <= 0)
    return;
  for (int i = 0; i < numSamples; ++i) {
    left[i] *= inputGain_;
    right[i] *= inputGain_;
  }
  parallel_.process(left, right, numSamples);
  if (namOn_) {
    nam_.setSampleRate(sampleRate_);   // free while unchanged; resets a model adopted after prepare()
    nam_.setDrive(namDrive_);
    nam_.process(left, right, numSamples);
  }
  for (int i = 0; i < numSamples; ++i) {
    left[i] *= outputGain_;
    right[i] *= outputGain_;
  }
}

} // namespace FairyTapes::Doggystyle
