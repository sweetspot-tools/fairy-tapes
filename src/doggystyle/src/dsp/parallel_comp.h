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

class ParallelComp {
public:
  void prepare(double sampleRate, int maxBlockSize);   // allocates
  void setParams(const ParallelParams& params);
  void process(float* left, float* right, int numSamples);   // in place; 0 samples = no-op; never allocates
  void reset();

private:
  SlapComp slap_;
  ThumpComp thump_;
  std::vector<float> slapBuf_[2], thumpBuf_[2];
  float slapGain_ = 0.7071f;
  float thumpGain_ = 0.7071f;
  float mix_ = 1.0f;
};

} // namespace FairyTapes::Doggystyle::DSP
