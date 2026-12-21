/**
 * Fairy Tapes · The Stripper — Compression stage (Multi-Comp DSP).
 * Delegates to Opto / FET / VCA / Bus engines. Real-time safe. See COMPRESSION_MODES.md.
 */

#include "compression_stub.h"
#include "multicomp_engines.h"
#include <algorithm>

namespace FairyTapes::TheStripper::DSP {

void CompressionStub::setSampleRate(double sampleRate) {
  if (sampleRate > 0. && sampleRate < 500000. && sampleRate != sampleRate_) {
    sampleRate_ = sampleRate;
    prepareChannel();
    markBusIdle();
  }
}

void CompressionStub::prepare(int /* maxBlockSize */) {
  prepareChannel();
  markBusIdle();
}

void CompressionStub::prepareChannel() {
  opto_.prepare(sampleRate_);
  fet_.prepare(sampleRate_);
  vca_.prepare(sampleRate_);
  preparedChannelMode_ = mode_ != 3 ? mode_ : -1;
}

void CompressionStub::setMode(int mode) {
  mode_ = std::max(0, std::min(3, mode));
  if (mode_ != 3)
    markBusIdle();
}

void CompressionStub::setParams(float amount, float mix, float transient) {
  amount_ = std::max(0.f, std::min(1.f, amount));
  mix_ = std::max(0.f, std::min(1.f, mix));
  opto_.setParams(amount_, mix_);
  fet_.setParams(amount_, mix_);
  vca_.setParams(amount_, mix_);
  bus_.setParams(amount_, mix_, transient);
}

float CompressionStub::currentGainReductionDb() const {
  switch (mode_) {
    case 0: return opto_.currentGainReductionDb();
    case 1: return fet_.currentGainReductionDb();
    case 2: return vca_.currentGainReductionDb();
    case 3: return bus_.currentGainReductionDb();
    default: return vca_.currentGainReductionDb();
  }
}

void CompressionStub::process(float* left, float* right, int numSamples,
                              const float* sidechainL, const float* sidechainR) {
  const float* scL = sidechainL;
  const float* scR = (sidechainR != nullptr) ? sidechainR : sidechainL;
  // A Channel engine is prepared only when it comes in (new mode, new rate, stage back in): its envelope, transformers and
  // tube must carry across blocks. Preparing it at every block reset them and made Voice and Drums distort.
  if (mode_ != 3 && preparedChannelMode_ != mode_) {
    switch (mode_) {
      case 0: opto_.prepare(sampleRate_); break;
      case 1: fet_.prepare(sampleRate_); break;
      default: vca_.prepare(sampleRate_); break;
    }
    preparedChannelMode_ = mode_;
  }
  switch (mode_) {
    case 0:
      opto_.processStereo(left, right, numSamples, scL, scR);
      break;
    case 1:
      fet_.processStereo(left, right, numSamples, scL, scR);
      break;
    case 2:
      vca_.processStereo(left, right, numSamples, scL, scR);
      break;
    case 3:
      if (busNeedsPrepare_) {
        bus_.prepare(sampleRate_);
        busNeedsPrepare_ = false;
      }
      bus_.processStereo(left, right, numSamples, scL, scR);
      break;
    default:
      vca_.processStereo(left, right, numSamples, scL, scR);
  }
}

}  // namespace FairyTapes::TheStripper::DSP
