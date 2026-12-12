#include "slap_comp.h"
#include "params.h"
#include "hardware_emulation/HardwareProfiles.h"

namespace FairyTapes::Doggystyle::DSP {

namespace {
constexpr float kThresholdDb = -12.0f;
constexpr float kMaxInputGainDb = 30.0f;
// Level the peak detector effectively works at for programme material of -18 dBFS RMS: the compensation is the input
// gain minus the reduction expected there (calibrated by the level test).
constexpr float kNominalDetectorDb = -9.0f;
// The transformer model is polynomial: keep absurd levels (30 dB over full scale) out of it.
constexpr float kTransformerLimit = 32.0f;
}

void SlapComp::prepare(double sampleRate) {
  sampleRate_ = sampleRate;
  const auto& profile = Shared::HardwareEmulation::HardwareProfiles::getFET1176();
  inputTransformer_.prepare(sampleRate, 2);
  inputTransformer_.setProfile(profile.inputTransformer);
  outputTransformer_.prepare(sampleRate, 2);
  outputTransformer_.setProfile(profile.outputTransformer);
  detector_.prepare(sampleRate);
  silence_.prepare(sampleRate);
  update();
  reset();
}

void SlapComp::setParams(float amount, int ratioIndex, float attackMs, float releaseMs) {
  amount_ = std::clamp(amount, 0.0f, 1.0f);
  ratioIndex_ = ratioIndex;
  attackMs_ = attackMs;
  releaseMs_ = releaseMs;
  update();
}

void SlapComp::update() {
  const bool all = slapRatioIsAll(ratioIndex_);
  const float inputDb = kMaxInputGainDb * amount_;
  inputGain_ = dbToGain(inputDb);
  slope_ = 1.0f - 1.0f / static_cast<float>(slapRatioFromIndex(ratioIndex_));
  makeupDb_ = std::max(0.0f, kNominalDetectorDb + inputDb - kThresholdDb) * slope_ - inputDb;
  const float timeScale = all ? 0.5f : 1.0f;
  attackCoeff_ = timeCoeff(attackMs_ * timeScale, sampleRate_);
  releaseCoeff_ = timeCoeff(releaseMs_ * timeScale, sampleRate_);
  outputPush_ = all ? 3.0f : 1.0f;
}

void SlapComp::resetStages() {
  inputTransformer_.reset();
  outputTransformer_.reset();
  detector_.reset();
  envelope_ = 0.0f;
}

void SlapComp::reset() {
  resetStages();
  silence_.reset();
}

void SlapComp::process(float* left, float* right, int numSamples) {
  for (int i = 0; i < numSamples; ++i) {
    const float inL = left[i];
    const float inR = right[i];
    const auto gate = silence_.feed(inL, inR);
    if (gate != SilenceGate::State::Running) {
      if (gate == SilenceGate::State::JustClosed)
        resetStages();
      left[i] = right[i] = 0.0f;
      continue;
    }

    const float l = inputTransformer_.processSample(std::clamp(inL * inputGain_, -kTransformerLimit, kTransformerLimit), 0);
    const float r = inputTransformer_.processSample(std::clamp(inR * inputGain_, -kTransformerLimit, kTransformerLimit), 1);

    // Peak detector with attack and release on the level itself: on a hard onset the reduction in dB gets there much
    // sooner than by smoothing the reduction, so the overshoot stays small.
    const float rectified = std::max(std::fabs(detector_.process(l, 0)), std::fabs(detector_.process(r, 1)));
    const float coeff = rectified > envelope_ ? attackCoeff_ : releaseCoeff_;
    envelope_ = flushTiny(rectified + coeff * (envelope_ - rectified));
    const float over = gainToDb(envelope_) - kThresholdDb;
    const float reductionDb = over > 0.0f ? over * slope_ : 0.0f;
    if (std::isfinite(reductionDb))
      maxReductionDb_ = std::max(maxReductionDb_, reductionDb);

    const float gain = dbToGain(makeupDb_ - reductionDb) * outputPush_;
    left[i] = softCeiling(outputTransformer_.processSample(l * gain, 0) / outputPush_);
    right[i] = softCeiling(outputTransformer_.processSample(r * gain, 1) / outputPush_);
  }
}

} // namespace FairyTapes::Doggystyle::DSP
