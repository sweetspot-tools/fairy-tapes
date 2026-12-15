#include "thump_comp.h"

namespace FairyTapes::Doggystyle::DSP {

namespace {
constexpr float kRatio = 8.0f;
constexpr float kKneeDb = 6.0f;
constexpr float kRmsMs = 10.0f;
constexpr float kPeakWeight = 0.7f;      // detector = max(RMS, weighted peak)
constexpr float kFastShare = 0.4f;       // share of the reduction held by the fast stage
constexpr float kFastReleaseScale = 0.25f;
// Detector level for programme material of -18 dBFS RMS, used by the static level compensation.
constexpr float kNominalDetectorDb = -15.0f;
}

void ThumpComp::prepare(double sampleRate) {
  sampleRate_ = sampleRate;
  tube_.prepare(sampleRate, 2);
  tube_.setTubeType(Shared::HardwareEmulation::TubeEmulation::TubeType::Triode_12BH7);
  detector_.prepare(sampleRate);
  silence_.prepare(sampleRate);
  update();
  reset();
}

void ThumpComp::setParams(float amount, float attackMs, float releaseMs) {
  amount_ = std::clamp(amount, 0.0f, 1.0f);
  attackMs_ = attackMs;
  releaseMs_ = releaseMs;
  update();
}

float ThumpComp::reductionFor(float levelDb) const {
  const float over = levelDb - thresholdDb_;
  const float slope = 1.0f - 1.0f / kRatio;
  if (over >= kKneeDb / 2.0f)
    return over * slope;
  if (over <= -kKneeDb / 2.0f)
    return 0.0f;
  const float x = over + kKneeDb / 2.0f;
  return slope * x * x / (2.0f * kKneeDb);
}

void ThumpComp::update() {
  thresholdDb_ = -6.0f - 24.0f * amount_;
  const float drive = 0.2f + 0.4f * amount_;
  tube_.setDrive(drive);
  tubeGain_ = 1.0f + 2.0f * drive;   // small-signal gain of the tube stage, taken back after it
  // The make-up sits before the tube, so the tube works at programme level.
  makeupDb_ = reductionFor(kNominalDetectorDb);
  attackCoeff_ = timeCoeff(attackMs_, sampleRate_);
  releaseCoeff_ = timeCoeff(releaseMs_, sampleRate_);
  fastReleaseCoeff_ = timeCoeff(releaseMs_ * kFastReleaseScale, sampleRate_);
  rmsCoeff_ = timeCoeff(kRmsMs, sampleRate_);
}

void ThumpComp::resetStages() {
  tube_.reset();
  detector_.reset();
  meanSquare_ = fastDb_ = slowDb_ = 0.0f;
}

void ThumpComp::reset() {
  resetStages();
  silence_.reset();
}

void ThumpComp::process(float* left, float* right, int numSamples) {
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

    const float detL = detector_.process(inL, 0);
    const float detR = detector_.process(inR, 1);
    const float peak = std::max(std::fabs(detL), std::fabs(detR));
    const float square = std::max(detL * detL, detR * detR);
    meanSquare_ = flushTiny(square + rmsCoeff_ * (meanSquare_ - square));
    const float level = std::max(std::sqrt(meanSquare_), kPeakWeight * peak);

    const float target = reductionFor(gainToDb(level));
    const float fastCoeff = target > fastDb_ ? attackCoeff_ : fastReleaseCoeff_;
    const float slowCoeff = target > slowDb_ ? attackCoeff_ : releaseCoeff_;
    fastDb_ = flushTiny(target + fastCoeff * (fastDb_ - target));
    slowDb_ = flushTiny(target + slowCoeff * (slowDb_ - target));
    const float reductionDb = kFastShare * fastDb_ + (1.0f - kFastShare) * slowDb_;
    if (std::isfinite(reductionDb))
      maxReductionDb_ = std::max(maxReductionDb_, reductionDb);

    const float gain = dbToGain(makeupDb_ - reductionDb);
    const float l = tube_.processSample(inL * gain, 0) / tubeGain_;
    const float r = tube_.processSample(inR * gain, 1) / tubeGain_;
    // A silent input must give exact zeros: drop the tube's DC residue.
    left[i] = (inL == 0.0f && std::fabs(l) < 1e-6f) ? 0.0f : softCeiling(l);
    right[i] = (inR == 0.0f && std::fabs(r) < 1e-6f) ? 0.0f : softCeiling(r);
  }
}

} // namespace FairyTapes::Doggystyle::DSP
