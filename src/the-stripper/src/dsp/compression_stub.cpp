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

namespace {
// Automatic makeup per character, every 0.05 of AMOUNT: minus the level a steady 1 kHz sine at -18 dBFS (the reference
// level) takes through the engine at 48 kHz. With it the reference comes out at its input level over the whole travel, so
// AMOUNT changes the dynamics and not the loudness (measured on 2026-12-21; the test fails if an engine drifts from it).
constexpr int kMakeupPoints = 21;
constexpr float kMakeupDb[4][kMakeupPoints] = {
    // Opto (VOICE): +3.5 dB of tube and transformers at rest, then the reduction.
    {-3.54f, -3.54f, -3.54f, -3.54f, -3.54f, -3.54f, -3.54f, -3.00f, -1.51f, 0.13f, 1.84f,
     3.60f, 5.37f, 7.16f, 8.96f, 10.76f, 12.56f, 14.35f, 16.15f, 17.94f, 19.72f},
    // FET (DRUMS): the input gain (-10 to +40 dB) into a fixed threshold, minus the reduction.
    {9.93f, 7.43f, 4.93f, 2.43f, -0.07f, -2.57f, -5.06f, -7.56f, -9.19f, -10.62f, -12.06f,
     -13.49f, -14.92f, -16.35f, -17.78f, -19.21f, -20.61f, -22.00f, -23.40f, -24.81f, -26.22f},
    // VCA (CLASSIC)
    {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f,
     0.f, 0.15f, 0.92f, 2.46f, 4.05f, 5.23f, 6.43f, 7.63f, 8.82f, 10.02f},
    // Bus (Mix bus): transformers -0.05 dB at rest.
    {0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.05f,
     0.05f, 0.06f, 0.88f, 1.75f, 2.62f, 3.50f, 4.38f, 5.26f, 6.15f, 7.04f},
};

float makeupDb(int engine, float amount) {
  const float x = std::max(0.f, std::min(1.f, amount)) * (kMakeupPoints - 1);
  const int i = std::min(static_cast<int>(x), kMakeupPoints - 2);
  const float t = x - static_cast<float>(i);
  return kMakeupDb[engine][i] + t * (kMakeupDb[engine][i + 1] - kMakeupDb[engine][i]);
}
}  // namespace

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
  opto_.setMakeupDb(makeupDb(0, amount_));
  fet_.setMakeupDb(makeupDb(1, amount_));
  vca_.setMakeupDb(makeupDb(2, amount_));
  bus_.setMakeupDb(makeupDb(3, amount_));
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
