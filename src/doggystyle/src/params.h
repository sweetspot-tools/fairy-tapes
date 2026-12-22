/**
 * Fairy Tapes · Doggystyle — Parameter IDs, defaults and mappings (normalised 0..1 -> units).
 */

#pragma once

#include "pluginterfaces/vst/vsttypes.h"
#include <algorithm>
#include <cmath>

namespace FairyTapes::Doggystyle {

enum ParamID : Steinberg::Vst::ParamID {
  kBypass = 0,
  kInput,
  kSlapAmount,
  kSlapRatio,
  kSlapAttack,
  kSlapRelease,
  kThumpAmount,
  kThumpAttack,
  kThumpRelease,
  kDetectorHp,
  kBlend,         // 0 = Slap only, 1 = Thump only
  kMix,           // 0 = dry, 1 = compressed
  kNamBypass,
  kNamDrive,
  kOutput,
  kNumParams
};

// Read-only hidden display parameters (processor -> editor), outside the persistent table.
// Peaks use the dB map below (meterNormFromDb); branch reductions 0..kReductionMaxDb dB map to 0..1; clip flags are 0/1.
constexpr Steinberg::Vst::ParamID kMeterBase = 1000;
enum DisplayID : Steinberg::Vst::ParamID {
  kMeterInL = kMeterBase,
  kMeterInR,
  kMeterOutL,
  kMeterOutR,
  kReductionSlap,
  kReductionThump,
  kClipIn,
  kClipOut,
  kClearClips,   // the only writable one: the editor sets it to 1, the processor clears the clip flags and answers 0
  kNumDisplayIDs
};

constexpr double kMeterMinDb = -60.0;
constexpr double kMeterMaxDb = 6.0;
constexpr double kReductionMaxDb = 24.0;

// Linear maps, clamped. NaN -> 0 in the *NormFromDb functions (the neutral end); +Inf clamps to 1, -Inf to 0.
// The *FromNorm functions map a non-finite input to 0.
inline double meterNormFromDb(double db) {
  if (std::isnan(db)) return 0.0;
  return std::clamp((db - kMeterMinDb) / (kMeterMaxDb - kMeterMinDb), 0.0, 1.0);
}
inline double meterDbFromNorm(double n) {
  return kMeterMinDb + (std::isfinite(n) ? std::clamp(n, 0.0, 1.0) : 0.0) * (kMeterMaxDb - kMeterMinDb);
}
inline double reductionNormFromDb(double db) {
  if (std::isnan(db)) return 0.0;
  return std::clamp(db / kReductionMaxDb, 0.0, 1.0);
}
inline double reductionDbFromNorm(double n) {
  return (std::isfinite(n) ? std::clamp(n, 0.0, 1.0) : 0.0) * kReductionMaxDb;
}

// Defaults (normalised)
constexpr double kDefaultBypass = 0.0;
constexpr double kDefaultInput = 0.5;          // 0 dB
constexpr double kDefaultSlapAmount = 0.5;
constexpr double kDefaultSlapRatio = 0.5;      // 12:1
constexpr double kDefaultSlapAttack = 0.3;
constexpr double kDefaultSlapRelease = 0.35;
constexpr double kDefaultThumpAmount = 0.4;
constexpr double kDefaultThumpAttack = 0.4;
constexpr double kDefaultThumpRelease = 0.5;
constexpr double kDefaultDetectorHp = 0.55;    // about 80 Hz
constexpr double kDefaultBlend = 0.5;
constexpr double kDefaultMix = 1.0;
constexpr double kDefaultNamBypass = 1.0;
constexpr double kDefaultNamDrive = 0.3;
constexpr double kDefaultOutput = 0.5;         // 0 dB

// NAM is bypassed for now and cannot be switched on (owner decision, 2026-12-19). The code stays compiled and the parameter
// stays (NAM Bypass, default 1.0, state format unchanged), but while this is false the chain never runs the NAM stage, the
// processor loads no model, the IN button and the model strip ignore clicks and FOLDERS... on the back is disabled.
// Turning NAM back on is this one line (and the tests gated on it).
inline constexpr bool kNamEnabled = false;

// Whether the NAM stage runs for a NAM Bypass value: never while NAM is unavailable, whatever the parameter or the state says.
constexpr bool namStageOn(double namBypassNorm) { return kNamEnabled && namBypassNorm < 0.5; }

inline void fillDefaultParams(double* p) {
  p[kBypass] = kDefaultBypass;
  p[kInput] = kDefaultInput;
  p[kSlapAmount] = kDefaultSlapAmount;
  p[kSlapRatio] = kDefaultSlapRatio;
  p[kSlapAttack] = kDefaultSlapAttack;
  p[kSlapRelease] = kDefaultSlapRelease;
  p[kThumpAmount] = kDefaultThumpAmount;
  p[kThumpAttack] = kDefaultThumpAttack;
  p[kThumpRelease] = kDefaultThumpRelease;
  p[kDetectorHp] = kDefaultDetectorHp;
  p[kBlend] = kDefaultBlend;
  p[kMix] = kDefaultMix;
  p[kNamBypass] = kDefaultNamBypass;
  p[kNamDrive] = kDefaultNamDrive;
  p[kOutput] = kDefaultOutput;
}

// Input / Output gain: -12..+12 dB
constexpr double kGainRangeDb = 12.0;
inline double gainDbFromNorm(double n) { return -kGainRangeDb + std::clamp(n, 0.0, 1.0) * 2.0 * kGainRangeDb; }
inline double dbToLinear(double db) { return std::pow(10.0, db / 20.0); }

// Slap ratio: 5 steps (4, 8, 12, 20, All)
constexpr int kNumSlapRatios = 5;
inline int slapRatioIndexFromNorm(double n) {
  return std::min(kNumSlapRatios - 1, static_cast<int>(std::clamp(n, 0.0, 1.0) * kNumSlapRatios));
}
inline double slapRatioFromIndex(int i) {
  constexpr double ratios[kNumSlapRatios] = {4.0, 8.0, 12.0, 20.0, 20.0};
  return ratios[std::clamp(i, 0, kNumSlapRatios - 1)];
}
inline bool slapRatioIsAll(int i) { return i == kNumSlapRatios - 1; }

// Logarithmic ranges
inline double logFromNorm(double n, double min, double max) { return min * std::pow(max / min, std::clamp(n, 0.0, 1.0)); }
inline double slapAttackMsFromNorm(double n) { return logFromNorm(n, 0.02, 0.8); }
inline double slapReleaseMsFromNorm(double n) { return logFromNorm(n, 20.0, 1100.0); }
inline double thumpAttackMsFromNorm(double n) { return logFromNorm(n, 5.0, 60.0); }
inline double thumpReleaseMsFromNorm(double n) { return logFromNorm(n, 40.0, 800.0); }
inline double detectorHpHzFromNorm(double n) { return logFromNorm(n, 20.0, 250.0); }

// Crossfade between the two branches (constant amplitude, see blendGains)
struct BlendGains {
  float slap;
  float thump;
};
// Constant amplitude: the branches carry the same hits in phase and add in amplitude (a constant-power law, cos and sin,
// put the middle 3 dB above the ends).
inline BlendGains blendGains(float blend) {
  const float b = std::clamp(blend, 0.0f, 1.0f);
  return {1.0f - b, b};
}

} // namespace FairyTapes::Doggystyle
