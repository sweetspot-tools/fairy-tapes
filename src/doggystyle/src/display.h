/**
 * Fairy Tapes · Doggystyle — Display publishing helpers (pure, no SDK).
 * The processor writes the hidden meter/reduction/clip parameters at most once per kDisplayIntervalMs of audio time;
 * between two writes the accumulator keeps the extremes so a short peak or clip is never missed. The clip flags are held:
 * once a block clipped they stay set in every following take() until clearClips() (the click on the clip LED).
 */

#pragma once

#include <algorithm>

namespace FairyTapes::Doggystyle {

// Allows one display write per kDisplayIntervalMs of audio time; the first block writes.
constexpr double kDisplayIntervalMs = 16.0;
constexpr float kDisplayFloorDb = -120.0f;

struct DisplayValues {
  float inPeakDb[2], outPeakDb[2];
  float slapReductionDb, thumpReductionDb;
  bool clipIn, clipOut;
};

class DisplayRateLimiter {
public:
  void prepare(double sampleRate) {
    interval_ = static_cast<long long>((sampleRate > 0.0 ? sampleRate : 48000.0) * 0.001 * kDisplayIntervalMs);
    since_ = interval_;
  }
  // Call once per block with its length; true when a write is due now.
  bool advance(int numSamples) {
    if (numSamples <= 0) return false;
    since_ += numSamples;
    if (since_ < interval_) return false;
    since_ = 0;
    return true;
  }

private:
  long long interval_ = 768, since_ = 768;
};

// Max of the peaks and of the reductions until take(); OR of the clip flags until clearClips() (they survive take()).
class DisplayAccumulator {
public:
  void add(const DisplayValues& d) {
    for (int c = 0; c < 2; ++c) {
      acc_.inPeakDb[c] = std::max(acc_.inPeakDb[c], d.inPeakDb[c]);
      acc_.outPeakDb[c] = std::max(acc_.outPeakDb[c], d.outPeakDb[c]);
    }
    acc_.slapReductionDb = std::max(acc_.slapReductionDb, d.slapReductionDb);
    acc_.thumpReductionDb = std::max(acc_.thumpReductionDb, d.thumpReductionDb);
    acc_.clipIn = acc_.clipIn || d.clipIn;
    acc_.clipOut = acc_.clipOut || d.clipOut;
  }
  DisplayValues take() {
    const DisplayValues r = acc_;
    const bool clipIn = acc_.clipIn, clipOut = acc_.clipOut;   // held: only clearClips() resets them
    acc_ = kEmpty;
    acc_.clipIn = clipIn;
    acc_.clipOut = clipOut;
    return r;
  }
  void clearClips() { acc_.clipIn = acc_.clipOut = false; }

private:
  static constexpr DisplayValues kEmpty{{kDisplayFloorDb, kDisplayFloorDb}, {kDisplayFloorDb, kDisplayFloorDb},
                                        0.f, 0.f, false, false};
  DisplayValues acc_ = kEmpty;
};

} // namespace FairyTapes::Doggystyle
