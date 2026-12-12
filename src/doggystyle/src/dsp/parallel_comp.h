/**
 * Fairy Tapes · Doggystyle — Slap and Thump side by side, constant-power blend, then mix with the dry signal.
 * Neither branch has latency, so dry and wet stay aligned.
 */

#pragma once

#include "slap_comp.h"
#include "thump_comp.h"
#include <vector>

namespace FairyTapes::Doggystyle::DSP {

struct ParallelParams {
  float slapAmount;
  int slapRatioIndex;
  float slapAttackMs;
  float slapReleaseMs;
  float thumpAmount;
  float thumpAttackMs;
  float thumpReleaseMs;
  float detectorHpHz;
  float blend;   // 0 = Slap only, 1 = Thump only
  float mix;     // 0 = dry, 1 = compressed
};

/// Gain reduction of each branch (dB, >= 0).
struct BranchReduction {
  float slapDb = 0.0f;
  float thumpDb = 0.0f;
};

class ParallelComp {
public:
  void prepare(double sampleRate, int maxBlockSize);   // allocates
  void setParams(const ParallelParams& params);
  void process(float* left, float* right, int numSamples);   // in place; 0 samples = no-op; never allocates
  void reset();
  /// The largest reduction of each branch since the last call (before the blend); starts over from 0. Audio thread only.
  BranchReduction takeReductionDb() { return {slap_.takeMaxReductionDb(), thump_.takeMaxReductionDb()}; }

private:
  SlapComp slap_;
  ThumpComp thump_;
  std::vector<float> slapBuf_[2], thumpBuf_[2];
  Ramp slapGain_, thumpGain_, mix_;
};

} // namespace FairyTapes::Doggystyle::DSP
