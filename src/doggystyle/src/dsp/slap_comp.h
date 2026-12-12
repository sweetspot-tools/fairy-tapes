/**
 * Fairy Tapes · Doggystyle — Slap: fast FET-style peak compressor.
 * Input gain (0..+30 dB with Amount) through a transformer stage, fixed threshold, ratios 4/8/12/20/All, static level
 * compensation, output transformer.
 */

#pragma once

#include "detector_hp.h"
#include "util.h"
#include "hardware_emulation/TransformerEmulation.h"

namespace FairyTapes::Doggystyle::DSP {

class SlapComp {
public:
  void prepare(double sampleRate);
  void setParams(float amount, int ratioIndex, float attackMs, float releaseMs);
  void setDetectorHpHz(float hz) { detector_.setCutoffHz(hz); }
  void process(float* left, float* right, int numSamples);   // in place; 0 samples = no-op
  void reset();
  /// Largest gain reduction (dB, >= 0, before make-up) since the last call; starts over from 0. Audio thread only.
  float takeMaxReductionDb() { const float r = maxReductionDb_; maxReductionDb_ = 0.0f; return r; }

private:
  void resetStages();
  void update();

  double sampleRate_ = 48000.0;
  float amount_ = 0.5f;
  int ratioIndex_ = 2;
  float attackMs_ = 0.06f;
  float releaseMs_ = 80.0f;

  float inputGain_ = 1.0f;
  float slope_ = 0.0f;
  float makeupDb_ = 0.0f;
  float attackCoeff_ = 0.0f;
  float releaseCoeff_ = 0.0f;
  float outputPush_ = 1.0f;
  float envelope_ = 0.0f;
  float maxReductionDb_ = 0.0f;

  DetectorHp detector_;
  SilenceGate silence_;
  Shared::HardwareEmulation::TransformerEmulation inputTransformer_;
  Shared::HardwareEmulation::TransformerEmulation outputTransformer_;
};

} // namespace FairyTapes::Doggystyle::DSP
