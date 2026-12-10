/**
 * Fairy Tapes · Doggystyle — the whole signal path: input gain, parallel compression, optional NAM, output gain.
 * Independent of the VST3 SDK classes, so the tests run exactly what the processor runs.
 */

#pragma once

#include "params.h"
#include "dsp/parallel_comp.h"
#include "nam_drive.h"

namespace FairyTapes::Doggystyle {

/// The compression parameters from the normalised table (kNumParams values).
DSP::ParallelParams toParallelParams(const double* params);

class Chain {
public:
  void prepare(double sampleRate, int maxBlockSize);   // allocates
  void setParams(const double* params);
  void process(float* left, float* right, int numSamples);   // in place; never allocates

  Shared::DSP::NamDrive& nam() { return nam_; }

private:
  DSP::ParallelComp parallel_;
  Shared::DSP::NamDrive nam_;
  double sampleRate_ = 48000.0;
  float inputGain_ = 1.0f;
  float outputGain_ = 1.0f;
  float namDrive_ = 0.0f;
  bool bypass_ = false;
  bool namOn_ = false;
};

} // namespace FairyTapes::Doggystyle
