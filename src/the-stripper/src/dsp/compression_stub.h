/**
 * Fairy Tapes · The Stripper — Compression stage.
 * Multi-Comp DSP (port from Dusk Audio Multi-Comp, GPL-3.0): Voice (Opto), Drums (FET), Classic (VCA), Bus.
 * Same API as before; implementation uses multicomp_engines. See COMPRESSION_MODES.md.
 */

#pragma once

#include "multicomp_engines.h"

namespace FairyTapes::TheStripper::DSP {

class CompressionStub {
public:
  CompressionStub() = default;

  void setSampleRate(double sampleRate);
  void prepare(int maxBlockSize);
  void prepareChannel();
  void markBusIdle() { busNeedsPrepare_ = true; }
  /** The Channel engine starts from silence the next time it runs (stage back in after a bypass). */
  void markChannelIdle() { preparedChannelMode_ = -1; }

  /** Mode: 0=Opto (Voice), 1=FET (Drums), 2=VCA (Classic), 3=Bus (Mix bus). */
  void setMode(int mode);
  /** Amount and mix are 0..1. Transient recovery applies to the Bus engine. */
  void setParams(float amount, float mix, float transient = 0.f);
  /** Gain reduction (dB, >= 0) of the active engine right now. */
  float currentGainReductionDb() const;
  /** Process stereo in place. Optional sidechain: when non-null, used for envelope detection only. */
  void process(float* left, float* right, int numSamples,
               const float* sidechainL = nullptr, const float* sidechainR = nullptr);

private:
  double sampleRate_{44100.0};
  int mode_{0};
  float amount_{0.f};
  float mix_{1.f};
  bool busNeedsPrepare_{true};
  int preparedChannelMode_{-1};   // the Channel engine whose state is live; -1 = none (prepare on the next block)

  MultiCompOpto opto_;
  MultiCompFET fet_;
  MultiCompVCA vca_;
  MultiCompBus bus_;
};

}  // namespace FairyTapes::TheStripper::DSP
