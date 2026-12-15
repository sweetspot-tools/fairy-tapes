/**
 * Fairy Tapes · Doggystyle — the whole signal path: input gain, parallel compression, optional NAM, output gain.
 * Independent of the VST3 SDK classes, so the tests run exactly what the processor runs.
 */

#pragma once

#include "params.h"
#include "dsp/parallel_comp.h"
#include "nam_drive.h"
#include <vector>

namespace FairyTapes::Doggystyle {

using DSP::BranchReduction;

/// The compression parameters from the normalised table (kNumParams values).
DSP::ParallelParams toParallelParams(const double* params);

class Chain {
public:
  void prepare(double sampleRate, int maxBlockSize);   // allocates
  void setParams(const double* params);
  void process(float* left, float* right, int numSamples);   // in place; never allocates

  /// The largest reduction of each branch since the last call; starts over from 0. Audio thread only.
  BranchReduction takeReductionDb() { return parallel_.takeReductionDb(); }

  Shared::DSP::NamDrive& nam() { return nam_; }

private:
  void processChunk(float* left, float* right, int numSamples);

  DSP::ParallelComp parallel_;
  Shared::DSP::NamDrive nam_;
  double sampleRate_ = 48000.0;
  DSP::Ramp inputGain_, outputGain_;
  DSP::Ramp active_;                 // 1 = processing, 0 = bypassed
  std::vector<float> dry_[2];        // the untouched input while crossfading into or out of bypass
  float namDrive_ = 0.0f;
  bool namOn_ = false;
};

} // namespace FairyTapes::Doggystyle
