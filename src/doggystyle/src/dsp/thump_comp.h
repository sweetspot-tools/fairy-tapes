/**
 * Fairy Tapes · Doggystyle — Thump: heavy feed-forward VCA-style compressor with a tube stage.
 * RMS + peak detector, threshold -6..-30 dB with Amount, 8:1 with a 6 dB knee, two-stage release, 12BH7 triode after
 * the gain stage, static level compensation.
 */

#pragma once

#include "detector_hp.h"
#include "util.h"
#include "hardware_emulation/TubeEmulation.h"

namespace FairyTapes::Doggystyle::DSP {

class ThumpComp {
public:
  void prepare(double sampleRate);
  void setParams(float amount, float attackMs, float releaseMs);
  void setDetectorHpHz(float hz) { detector_.setCutoffHz(hz); }
  void process(float* left, float* right, int numSamples);   // in place; 0 samples = no-op
  void reset();
  /// Largest gain reduction (dB, >= 0, before make-up) since the last call; starts over from 0. Audio thread only.
  float takeMaxReductionDb() { const float r = maxReductionDb_; maxReductionDb_ = 0.0f; return r; }

private:
  void resetStages();
  void update();
  float reductionFor(float levelDb) const;

  double sampleRate_ = 48000.0;
  float amount_ = 0.4f;
  float attackMs_ = 13.0f;
  float releaseMs_ = 180.0f;

  float thresholdDb_ = -15.6f;
  float makeupDb_ = 0.0f;
  float tubeGain_ = 1.0f;
  float attackCoeff_ = 0.0f;
  float releaseCoeff_ = 0.0f;
  float fastReleaseCoeff_ = 0.0f;
  float rmsCoeff_ = 0.0f;

  float meanSquare_ = 0.0f;
  float fastDb_ = 0.0f;
  float slowDb_ = 0.0f;
  float maxReductionDb_ = 0.0f;

  DetectorHp detector_;
  SilenceGate silence_;
  Shared::HardwareEmulation::TubeEmulation tube_;
};

} // namespace FairyTapes::Doggystyle::DSP
