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
// Automatic makeup per character, every 0.05 of AMOUNT: minus the level pink noise at -18 dBFS RMS (the reference level,
// high passed at 20 Hz) takes through the engine at 48 kHz. Pink noise has the peaks of programme material, about 12 dB
// over its RMS: a first calibration on a steady sine (3 dB) left DRUMS and BUS 3 to 4 dB under the bypass on music. With
// it, AMOUNT changes the dynamics and not the loudness (measured on 2026-12-21; the test fails if an engine drifts).
constexpr int kMakeupPoints = 21;
constexpr float kMakeupDb[4][kMakeupPoints] = {
    // Opto (VOICE): +3 dB of tube and transformers at rest, then the reduction.
    {-3.05f, -3.05f, -3.05f, -3.05f, -3.05f, -3.05f, -2.42f, -0.95f, 0.68f, 2.38f, 4.12f,
     5.89f, 7.68f, 9.47f, 11.27f, 13.06f, 14.85f, 16.64f, 18.43f, 20.22f, 22.00f},
    // FET (DRUMS): the input gain (-10 to +40 dB) into a fixed threshold, minus the reduction (4:1 to 20:1).
    {10.30f, 7.81f, 5.32f, 2.88f, 1.20f, 0.21f, -0.52f, -1.11f, -1.61f, -2.02f, -2.37f,
     -2.66f, -2.91f, -3.12f, -3.29f, -3.43f, -3.55f, -3.65f, -3.73f, -3.80f, -3.85f},
    // VCA (CLASSIC)
    {0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.12f, 0.58f,
     1.63f, 3.10f, 4.47f, 5.71f, 6.91f, 8.11f, 9.31f, 10.51f, 11.70f, 12.90f},
    // Bus (Mix bus): transformers at rest, then the reduction.
    {0.33f, 0.33f, 0.33f, 0.33f, 0.33f, 0.34f, 0.42f, 0.74f, 1.24f, 1.85f, 2.53f,
     3.24f, 3.99f, 4.76f, 5.55f, 6.35f, 7.17f, 8.00f, 8.83f, 9.67f, 10.52f},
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
