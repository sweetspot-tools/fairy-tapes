/**
 * Fairy Tapes · Doggystyle — unit tests for params, DSP, state and model config.
 * Run via CTest; build target: doggystyle_tests.
 */

#include "params.h"
#include "chain.h"
#include "display.h"
#include "model_config.h"
#include "messages.h"
#include "state.h"
#include "dsp/detector_hp.h"
#include "dsp/slap_comp.h"
#include "dsp/thump_comp.h"
#include "dsp/parallel_comp.h"
#include <iterator>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <new>
#include <string>
#include <tuple>
#include <vector>

// Counts heap allocations while g_countAllocs is set.
static std::atomic<bool> g_countAllocs{false};
static std::atomic<int> g_allocs{0};
void* operator new(std::size_t n) {
  if (g_countAllocs) ++g_allocs;
  if (void* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {

int g_failed = 0;
int g_run = 0;

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)

#define ASSERT_NEAR(a, b, eps) do { \
  if (!(std::fabs(double(a) - double(b)) <= double(eps))) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s ~ %s (got %.9f vs %.9f, eps=%.9f)\n", \
                 __FILE__, __LINE__, #a, #b, double(a), double(b), double(eps)); \
    ++g_failed; return; \
  } \
} while(0)

#define RUN_TEST(fn) do { fn(); ++g_run; } while(0)

using namespace FairyTapes::Doggystyle;
using DSP::DetectorHp;
using DSP::SlapComp;
using DSP::ThumpComp;
using DSP::ParallelComp;
using DSP::ParallelParams;

constexpr double kSr = 48000.0;
constexpr double kTwoPi = 6.283185307179586;
constexpr int kBlock = 256;

// ---- signals ----

float lin(double db) { return static_cast<float>(std::pow(10.0, db / 20.0)); }

double rms(const std::vector<float>& x, std::size_t from = 0) {
  double sum = 0.0;
  for (std::size_t i = from; i < x.size(); ++i) sum += double(x[i]) * x[i];
  return std::sqrt(sum / double(x.size() - from));
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

float peak(const std::vector<float>& x) {
  float p = 0.0f;
  for (float v : x) p = std::max(p, std::fabs(v));
  return p;
}

std::vector<float> sine(double hz, double peakDb, double seconds) {
  std::vector<float> x(static_cast<std::size_t>(seconds * kSr));
  for (std::size_t i = 0; i < x.size(); ++i)
    x[i] = lin(peakDb) * static_cast<float>(std::sin(kTwoPi * hz * double(i) / kSr));
  return x;
}

/// Deterministic pink noise (filtered white noise) scaled to the given RMS level.
std::vector<float> pinkNoise(double rmsDb, double seconds) {
  std::vector<float> x(static_cast<std::size_t>(seconds * kSr));
  std::uint32_t seed = 22222;
  double b0 = 0, b1 = 0, b2 = 0;
  for (float& v : x) {
    seed = seed * 1664525u + 1013904223u;
    const double white = double(seed >> 8) / 8388608.0 - 1.0;
    b0 = 0.99765 * b0 + white * 0.0990460;
    b1 = 0.96300 * b1 + white * 0.2965164;
    b2 = 0.57000 * b2 + white * 1.0526913;
    v = static_cast<float>(b0 + b1 + b2 + white * 0.1848);
  }
  const float g = lin(rmsDb) / static_cast<float>(rms(x));
  for (float& v : x) v *= g;
  return x;
}

/// Drum-like hits at 120 BPM: a short decaying burst, starting at its peak unless a rise time is given.
std::vector<float> clicks(double peakDb, double seconds, double decayMs = 8.0, double riseMs = 0.0) {
  std::vector<float> x(static_cast<std::size_t>(seconds * kSr), 0.0f);
  const std::size_t period = static_cast<std::size_t>(0.5 * kSr);
  for (std::size_t i = 0; i < x.size(); ++i) {
    const double t = double(i % period) / kSr;
    const double rise = riseMs > 0.0 ? std::min(1.0, t * 1000.0 / riseMs) : 1.0;
    if (t < 0.06)
      x[i] = lin(peakDb) * static_cast<float>(rise * std::cos(kTwoPi * 180.0 * t) * std::exp(-t * 1000.0 / decayMs));
  }
  return x;
}

/// Amplitude of the component at `hz` over [from, end): the window must hold whole periods.
double amplitudeAt(const std::vector<float>& x, double hz, std::size_t from) {
  double re = 0.0, im = 0.0;
  for (std::size_t i = from; i < x.size(); ++i) {
    const double a = kTwoPi * hz * double(i - from) / kSr;
    re += x[i] * std::cos(a);
    im += x[i] * std::sin(a);
  }
  return 2.0 * std::sqrt(re * re + im * im) / double(x.size() - from);
}

/// Second and third harmonic together, relative to the fundamental (dBc), over the last second.
double harmonicsDbc(const std::vector<float>& x, double f0) {
  const std::size_t from = x.size() - static_cast<std::size_t>(kSr);
  const double h2 = amplitudeAt(x, 2.0 * f0, from), h3 = amplitudeAt(x, 3.0 * f0, from);
  return db(std::sqrt(h2 * h2 + h3 * h3) / amplitudeAt(x, f0, from));
}

/// Runs a stereo processor over a mono signal (L = R) in blocks; returns the left output.
template <class P>
std::vector<float> run(P& proc, const std::vector<float>& in) {
  std::vector<float> l = in, r = in;
  for (std::size_t off = 0; off < l.size(); off += kBlock) {
    const int n = static_cast<int>(std::min<std::size_t>(kBlock, l.size() - off));
    proc.process(l.data() + off, r.data() + off, n);
  }
  return l;
}

/// Output level (dB, after one second of settling) of a processor made by `make`.
template <class Make>
double outDb(Make make, const std::vector<float>& in) {
  auto p = make();
  return db(rms(run(p, in), static_cast<std::size_t>(kSr)));
}

template <class P>
bool zeroAndOneSampleBlocks(P& p) {
  p.process(nullptr, nullptr, 0);
  float l = 0.5f, r = 0.5f;
  p.process(&l, &r, 0);
  if (l != 0.5f || r != 0.5f) return false;
  for (int i = 0; i < 2000; ++i) {
    l = r = 0.5f * static_cast<float>(std::sin(kTwoPi * 100.0 * i / kSr));
    p.process(&l, &r, 1);
    if (!std::isfinite(l) || !std::isfinite(r) || std::fabs(l) > 4.0f) return false;
  }
  return true;
}

// ---- params ----

void test_blendGains_endpoints() {
  const BlendGains a = blendGains(0.0f);
  ASSERT_NEAR(a.slap, 1.0, 1e-6);
  ASSERT_NEAR(a.thump, 0.0, 1e-6);
  const BlendGains b = blendGains(1.0f);
  ASSERT_NEAR(b.slap, 0.0, 1e-6);
  ASSERT_NEAR(b.thump, 1.0, 1e-6);
}

// The two branches carry the same hits in phase, so they add in amplitude: the gains sum to one. The constant-power law
// (cos, sin) put the middle of Blend 3 dB above its ends.
void test_blendGains_constant_amplitude() {
  for (float x : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
    const BlendGains g = blendGains(x);
    ASSERT_NEAR(g.slap + g.thump, 1.0, 1e-6);
    ASSERT_NEAR(g.thump, x, 1e-6);
  }
}

void test_gainDb_range() {
  ASSERT_NEAR(gainDbFromNorm(0.0), -12.0, 1e-9);
  ASSERT_NEAR(gainDbFromNorm(0.5), 0.0, 1e-9);
  ASSERT_NEAR(gainDbFromNorm(1.0), 12.0, 1e-9);
  ASSERT_NEAR(dbToLinear(0.0), 1.0, 1e-12);
  ASSERT_NEAR(dbToLinear(-20.0), 0.1, 1e-12);
}

void test_slap_ratio_steps() {
  const double expected[5] = {4, 8, 12, 20, 20};
  for (int i = 0; i < 5; ++i) {
    ASSERT_TRUE(slapRatioIndexFromNorm(i / 4.0) == i);
    ASSERT_NEAR(slapRatioFromIndex(i), expected[i], 1e-12);
    ASSERT_TRUE(slapRatioIsAll(i) == (i == 4));
  }
}

void test_time_ranges_boundaries() {
  ASSERT_NEAR(slapAttackMsFromNorm(0.0), 0.02, 1e-9);
  ASSERT_NEAR(slapAttackMsFromNorm(1.0), 0.8, 1e-9);
  ASSERT_NEAR(slapReleaseMsFromNorm(0.0), 20.0, 1e-6);
  ASSERT_NEAR(slapReleaseMsFromNorm(1.0), 1100.0, 1e-6);
  ASSERT_NEAR(thumpAttackMsFromNorm(0.0), 5.0, 1e-6);
  ASSERT_NEAR(thumpAttackMsFromNorm(1.0), 60.0, 1e-6);
  ASSERT_NEAR(thumpReleaseMsFromNorm(0.0), 40.0, 1e-6);
  ASSERT_NEAR(thumpReleaseMsFromNorm(1.0), 800.0, 1e-6);
  ASSERT_NEAR(detectorHpHzFromNorm(0.0), 20.0, 1e-6);
  ASSERT_NEAR(detectorHpHzFromNorm(1.0), 250.0, 1e-6);
}

void test_default_detector_hp_about_80hz() {
  const double hz = detectorHpHzFromNorm(kDefaultDetectorHp);
  ASSERT_TRUE(hz > 78.0 && hz < 82.0);
}

void test_param_enum_count() {
  ASSERT_TRUE(kNumParams == 15);
  ASSERT_TRUE(kBypass == 0 && kOutput == 14);
}

void test_defaults_in_range() {
  double p[kNumParams];
  for (double& v : p) v = -1.0;
  fillDefaultParams(p);
  for (double v : p) ASSERT_TRUE(v >= 0.0 && v <= 1.0);
  ASSERT_NEAR(p[kInput], 0.5, 1e-12);
  ASSERT_NEAR(p[kSlapAmount], 0.5, 1e-12);
  ASSERT_TRUE(slapRatioFromIndex(slapRatioIndexFromNorm(p[kSlapRatio])) == 12.0);
  ASSERT_NEAR(p[kSlapAttack], 0.3, 1e-12);
  ASSERT_NEAR(p[kSlapRelease], 0.35, 1e-12);
  ASSERT_NEAR(p[kThumpAmount], 0.4, 1e-12);
  ASSERT_NEAR(p[kThumpAttack], 0.4, 1e-12);
  ASSERT_NEAR(p[kThumpRelease], 0.5, 1e-12);
  ASSERT_NEAR(p[kBlend], 0.5, 1e-12);
  ASSERT_NEAR(p[kMix], 1.0, 1e-12);
  ASSERT_NEAR(p[kNamBypass], 1.0, 1e-12);
  ASSERT_NEAR(p[kNamDrive], 0.3, 1e-12);
  ASSERT_NEAR(p[kOutput], 0.5, 1e-12);
  ASSERT_NEAR(p[kBypass], 0.0, 1e-12);
}

// ---- detector high-pass ----

void test_detectorHp_attenuates_below_cutoff() {
  for (auto [hz, lo, hi] : {std::tuple{40.0, 0.0, 0.2}, std::tuple{1000.0, 0.95, 1.01}}) {
    DetectorHp f;
    f.prepare(kSr);
    f.setCutoffHz(250.0f);
    std::vector<float> x = sine(hz, 0.0, 1.0);
    for (float& v : x) v = f.process(v, 0);
    std::vector<float> tail(x.begin() + x.size() / 2, x.end());
    ASSERT_TRUE(peak(tail) >= lo && peak(tail) <= hi);
  }
}

// ---- Slap ----

SlapComp makeSlap(float amount, int ratio, double attackNorm = kDefaultSlapAttack,
                  double releaseNorm = kDefaultSlapRelease, double hpNorm = kDefaultDetectorHp) {
  SlapComp c;
  c.prepare(kSr);
  c.setParams(amount, ratio, static_cast<float>(slapAttackMsFromNorm(attackNorm)),
              static_cast<float>(slapReleaseMsFromNorm(releaseNorm)));
  c.setDetectorHpHz(static_cast<float>(detectorHpHzFromNorm(hpNorm)));
  return c;
}

void test_slap_higher_ratio_more_reduction() {
  // Level compensation cancels out: compare how much 12 dB of input difference is left at the output.
  const auto loud = pinkNoise(-12.0, 3.0), quiet = pinkNoise(-24.0, 3.0);
  auto range = [&](int ratio) {
    auto make = [&] { return makeSlap(0.5f, ratio); };
    return outDb(make, loud) - outDb(make, quiet);
  };
  ASSERT_TRUE(range(3) < range(0) - 0.5);
}

void test_slap_faster_attack_lower_peak() {
  const auto in = clicks(-6.0, 3.0);
  auto fast = makeSlap(0.7f, 2, 0.0);
  auto slow = makeSlap(0.7f, 2, 1.0);
  ASSERT_TRUE(peak(run(fast, in)) < peak(run(slow, in)));
}

// A -6 dBFS click at full Amount stays within 1 dB over full scale (1.106 measured). Below 1.0 until 2026-12-21: the
// transformers' false 8 kHz pole rounded the leading edge of the click that the attack lets through.
void test_slap_hard_onset_does_not_overshoot_full_scale() {
  auto c = makeSlap(1.0f, 2);
  ASSERT_TRUE(peak(run(c, clicks(-6.0, 3.0))) < 1.122f);
}

void test_slap_level_compensation() {
  const auto in = pinkNoise(-18.0, 3.0);
  for (int ratio = 0; ratio < kNumSlapRatios; ++ratio)
    for (float amount : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
      const double out = outDb([&] { return makeSlap(amount, ratio); }, in);
      if (std::fabs(out + 18.0) > 3.0)
        std::fprintf(stderr, "  slap ratio %d amount %.2f: %.2f dB\n", ratio, amount, out);
      ASSERT_NEAR(out, -18.0, 3.0);
    }
}

void test_slap_all_mode_is_bounded() {
  auto c = makeSlap(1.0f, 4, 0.0, 0.0, 0.0);
  const auto out = run(c, sine(60.0, 0.0, 5.0));
  for (float v : out) ASSERT_TRUE(std::isfinite(v) && std::fabs(v) < 4.0f);
}

void test_slap_all_mode_is_dirtier_than_20() {
  const auto in = sine(100.0, -12.0, 3.0);
  auto twenty = makeSlap(0.7f, 3);
  auto all = makeSlap(0.7f, 4);
  ASSERT_TRUE(harmonicsDbc(run(all, in), 100.0) > harmonicsDbc(run(twenty, in), 100.0) + 1.0);
}

void test_slap_detector_hp_reduces_lf_pumping() {
  const auto in = sine(40.0, -12.0, 3.0);
  const double low = outDb([] { return makeSlap(0.5f, 2, kDefaultSlapAttack, kDefaultSlapRelease, 0.0); }, in);
  const double high = outDb([] { return makeSlap(0.5f, 2, kDefaultSlapAttack, kDefaultSlapRelease, 1.0); }, in);
  ASSERT_TRUE(high >= low + 2.0);
}

void test_slap_silence_stays_silent() {
  auto c = makeSlap(1.0f, 4);
  run(c, pinkNoise(-6.0, 0.5));
  const auto out = run(c, std::vector<float>(static_cast<std::size_t>(10 * kSr), 0.0f));
  for (std::size_t i = static_cast<std::size_t>(2 * kSr); i < out.size(); ++i) ASSERT_TRUE(out[i] == 0.0f);
}

void test_slap_zero_and_one_sample_blocks() {
  auto c = makeSlap(1.0f, 4);
  ASSERT_TRUE(zeroAndOneSampleBlocks(c));
}

// ---- Thump ----

ThumpComp makeThump(float amount, double attackNorm = kDefaultThumpAttack, double releaseNorm = kDefaultThumpRelease,
                    double hpNorm = kDefaultDetectorHp) {
  ThumpComp c;
  c.prepare(kSr);
  c.setParams(amount, static_cast<float>(thumpAttackMsFromNorm(attackNorm)),
              static_cast<float>(thumpReleaseMsFromNorm(releaseNorm)));
  c.setDetectorHpHz(static_cast<float>(detectorHpHzFromNorm(hpNorm)));
  return c;
}

void test_thump_slow_attack_lets_transient_through() {
  // A kick-like onset (10 ms to the crest): a peak on the very first sample would pass at any attack time.
  const auto in = clicks(-9.0, 3.0, 80.0, 10.0);
  auto slow = makeThump(0.7f, 1.0);
  auto fast = makeThump(0.7f, 0.0);
  const double slowDb = db(peak(run(slow, in)) / peak(in)), fastDb = db(peak(run(fast, in)) / peak(in));
  ASSERT_TRUE(slowDb >= fastDb + 1.5);
}

void test_thump_more_amount_more_reduction() {
  // As for Slap: how much of a 12 dB input difference is left at the output.
  const auto loud = pinkNoise(-12.0, 3.0), quiet = pinkNoise(-24.0, 3.0);
  auto range = [&](float amount) {
    auto make = [&] { return makeThump(amount); };
    return outDb(make, loud) - outDb(make, quiet);
  };
  ASSERT_TRUE(range(0.8f) < range(0.2f) - 1.0);
}

void test_thump_level_compensation() {
  const auto in = pinkNoise(-18.0, 3.0);
  for (float amount : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
    const double out = outDb([&] { return makeThump(amount); }, in);
    if (std::fabs(out + 18.0) > 3.0)
      std::fprintf(stderr, "  thump amount %.2f: %.2f dB\n", amount, out);
    ASSERT_NEAR(out, -18.0, 3.0);
  }
}

void test_thump_adds_harmonics() {
  // The tube always runs (drive 0.2 at Amount 0), so "negligible" means below -45 dBc and clearly under Amount 1.
  const auto in = sine(100.0, -12.0, 3.0);
  auto none = makeThump(0.0f);
  auto full = makeThump(1.0f);
  const double clean = harmonicsDbc(run(none, in), 100.0), dirty = harmonicsDbc(run(full, in), 100.0);
  ASSERT_TRUE(dirty > -60.0);
  ASSERT_TRUE(clean < -45.0);
  ASSERT_TRUE(dirty > clean + 3.0);
}

void test_thump_detector_hp() {
  const auto in = sine(40.0, -12.0, 3.0);
  const double low = outDb([] { return makeThump(0.7f, kDefaultThumpAttack, kDefaultThumpRelease, 0.0); }, in);
  const double high = outDb([] { return makeThump(0.7f, kDefaultThumpAttack, kDefaultThumpRelease, 1.0); }, in);
  ASSERT_TRUE(high >= low + 2.0);
}

void test_thump_silence_stays_silent() {
  auto c = makeThump(1.0f);
  const std::vector<float> zeros(static_cast<std::size_t>(60 * kSr), 0.0f);
  for (float v : run(c, zeros)) ASSERT_TRUE(v == 0.0f);
}

void test_thump_zero_and_one_sample_blocks() {
  auto c = makeThump(1.0f);
  ASSERT_TRUE(zeroAndOneSampleBlocks(c));
}

// ---- ParallelComp ----

ParallelParams parallelDefaults() {
  ParallelParams p;
  p.slapAmount = static_cast<float>(kDefaultSlapAmount);
  p.slapRatioIndex = slapRatioIndexFromNorm(kDefaultSlapRatio);
  p.slapAttackMs = static_cast<float>(slapAttackMsFromNorm(kDefaultSlapAttack));
  p.slapReleaseMs = static_cast<float>(slapReleaseMsFromNorm(kDefaultSlapRelease));
  p.thumpAmount = static_cast<float>(kDefaultThumpAmount);
  p.thumpAttackMs = static_cast<float>(thumpAttackMsFromNorm(kDefaultThumpAttack));
  p.thumpReleaseMs = static_cast<float>(thumpReleaseMsFromNorm(kDefaultThumpRelease));
  p.detectorHpHz = static_cast<float>(detectorHpHzFromNorm(kDefaultDetectorHp));
  p.blend = 0.5f;
  p.mix = 1.0f;
  return p;
}

ParallelComp makeParallel(const ParallelParams& p, int maxBlock = kBlock) {
  ParallelComp c;
  c.prepare(kSr, maxBlock);
  c.setParams(p);
  return c;
}

bool sameWithin(const std::vector<float>& a, const std::vector<float>& b, float eps) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i)
    if (!(std::fabs(a[i] - b[i]) <= eps)) return false;
  return true;
}

void test_mix_zero_is_dry() {
  ParallelParams p = parallelDefaults();
  p.mix = 0.0f;
  const auto in = pinkNoise(-12.0, 1.0);
  auto c = makeParallel(p);
  ASSERT_TRUE(sameWithin(run(c, in), in, 1e-6f));
}

void test_blend_middle_keeps_the_level_of_its_ends() {
  const auto in = pinkNoise(-18.0, 3.0);
  const auto level = [&](float blend) {
    ParallelParams p = parallelDefaults();
    p.slapAmount = p.thumpAmount = 0.0f;
    p.blend = blend;
    return outDb([&] { return makeParallel(p); }, in);
  };
  const double ends = 0.5 * (level(0.0f) + level(1.0f));
  ASSERT_NEAR(level(0.5f), ends, 1.0);
}

void test_blend_zero_equals_slap_alone() {
  ParallelParams p = parallelDefaults();
  p.blend = 0.0f;
  const auto in = pinkNoise(-12.0, 1.0);
  auto c = makeParallel(p);
  auto s = makeSlap(p.slapAmount, p.slapRatioIndex);
  ASSERT_TRUE(sameWithin(run(c, in), run(s, in), 1e-5f));
}

void test_blend_one_equals_thump_alone() {
  ParallelParams p = parallelDefaults();
  p.blend = 1.0f;
  const auto in = pinkNoise(-12.0, 1.0);
  auto c = makeParallel(p);
  auto t = makeThump(p.thumpAmount);
  ASSERT_TRUE(sameWithin(run(c, in), run(t, in), 1e-5f));
}

void test_blocks_longer_than_prepared() {
  const ParallelParams p = parallelDefaults();
  const auto in = pinkNoise(-12.0, 1.0);
  auto whole = makeParallel(p, 64);
  auto blocks = makeParallel(p);
  std::vector<float> l = in, r = in;
  whole.process(l.data(), r.data(), static_cast<int>(l.size()));
  ASSERT_TRUE(sameWithin(l, run(blocks, in), 1e-6f));
}

void test_slap_peak_lower_than_thump_on_clicks() {
  ParallelParams p = parallelDefaults();
  p.slapAmount = p.thumpAmount = 0.7f;
  // A drum-like onset of 1 ms: a step faster than the attack passes either branch.
  const auto in = clicks(-6.0, 3.0, 8.0, 1.0);
  p.blend = 0.0f;
  auto slap = makeParallel(p);
  p.blend = 1.0f;
  auto thump = makeParallel(p);
  ASSERT_TRUE(peak(run(slap, in)) < peak(run(thump, in)));
}

void test_mono_input_stays_identical_on_both_channels() {
  auto c = makeParallel(parallelDefaults());
  std::vector<float> l = pinkNoise(-12.0, 1.0), r = l;
  for (std::size_t off = 0; off < l.size(); off += kBlock)
    c.process(l.data() + off, r.data() + off, static_cast<int>(std::min<std::size_t>(kBlock, l.size() - off)));
  ASSERT_TRUE(sameWithin(l, r, 1e-6f));
}

void test_amounts_zero_wet_close_to_dry() {
  ParallelParams p = parallelDefaults();
  p.slapAmount = p.thumpAmount = 0.0f;
  const auto in = pinkNoise(-18.0, 3.0);
  ASSERT_NEAR(outDb([&] { return makeParallel(p); }, in), -18.0, 3.0);
}

void test_zero_and_one_sample_blocks() {
  auto c = makeParallel(parallelDefaults());
  ASSERT_TRUE(zeroAndOneSampleBlocks(c));
}

void test_no_nan_on_silence_and_full_scale() {
  ParallelParams p = parallelDefaults();
  p.slapAmount = p.thumpAmount = 1.0f;
  p.slapRatioIndex = 4;
  auto c = makeParallel(p);
  std::vector<float> in = sine(60.0, 0.0, 2.0);
  for (std::size_t i = 0; i < in.size() / 2; ++i) in[i] = in[i] >= 0.0f ? 1.0f : -1.0f;   // full-scale square
  in.insert(in.end(), static_cast<std::size_t>(10 * kSr), 0.0f);
  const auto out = run(c, in);
  for (float v : out) ASSERT_TRUE(std::isfinite(v) && std::fabs(v) < 6.0f && std::fpclassify(v) != FP_SUBNORMAL);
  for (std::size_t i = out.size() - static_cast<std::size_t>(kSr); i < out.size(); ++i) ASSERT_TRUE(out[i] == 0.0f);
}

// ---- model config ----

namespace fs = std::filesystem;

/// A scratch folder holding "amp.nam" and, when text is given, "doggystyle.json".
struct ConfigDir {
  fs::path dir = fs::temp_directory_path() / "doggystyle_config_test";
  fs::path config = dir / "doggystyle.json";
  explicit ConfigDir(const std::string& json) {
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "amp.nam") << "{}";
    if (!json.empty()) std::ofstream(config) << json;
  }
  ~ConfigDir() { fs::remove_all(dir); }
};

void test_readModelConfig_valid() {
  const fs::path abs = fs::temp_directory_path() / "doggystyle_config_test" / "amp.nam";
  ConfigDir d("{\"nam_model\": \"" + abs.generic_string() + "\"}");
  const auto got = readModelConfig(d.config);
  ASSERT_TRUE(got.has_value() && fs::equivalent(*got, abs));
}

void test_readModelConfig_relative_to_the_config() {
  ConfigDir d("{\"nam_model\": \"amp.nam\"}");
  const auto got = readModelConfig(d.config);
  ASSERT_TRUE(got.has_value() && fs::equivalent(*got, d.dir / "amp.nam"));
}

void test_readModelConfig_missing_key() {
  ConfigDir d("{\"other\": 1}");
  ASSERT_TRUE(!readModelConfig(d.config));
  ConfigDir notString("{\"nam_model\": 3}");
  ASSERT_TRUE(!readModelConfig(notString.config));
}

void test_readModelConfig_malformed_json() {
  ConfigDir d("{\"nam_model\": ");
  ASSERT_TRUE(!readModelConfig(d.config));
  ConfigDir array("[1, 2]");
  ASSERT_TRUE(!readModelConfig(array.config));
}

void test_readModelConfig_missing_file() {
  ConfigDir noConfig("");
  ASSERT_TRUE(!readModelConfig(noConfig.config));
  ConfigDir noModel("{\"nam_model\": \"gone.nam\"}");
  ASSERT_TRUE(!readModelConfig(noModel.config));
}

// ---- state ----

using Bytes = std::vector<std::uint8_t>;

// A v1 blob built by hand (what the plug-in saved before the editor): version, parameters, path length + path.
Bytes v1Bytes(const double* p, const std::string& path = {}) {
  Bytes out;
  detail::putLE(out, 1u, 4);
  for (int i = 0; i < kNumParams; ++i) {
    std::uint64_t bits;
    std::memcpy(&bits, &p[i], sizeof bits);
    detail::putLE(out, bits, 8);
  }
  detail::putLE(out, static_cast<std::uint32_t>(path.size()), 4);
  out.insert(out.end(), path.begin(), path.end());
  return out;
}

PluginState sampleState() {
  PluginState s;
  defaultState(s);
  for (int i = 0; i < kNumParams; ++i) s.params[i] = (i + 1) / 20.0;
  s.modelPath = "/home/utente/Modelli/Chitarra \xC3\xA8 \xE2\x82\xAC/amp.nam";   // non-ASCII UTF-8
  s.decor.seed = 0xCAFEBABEu;
  s.decor.screwAngles[0] = 12.5f;
  s.decor.screwAngles[3] = 359.f;
  s.decor.tapeTexts = {"SLAP", "thump 2"};
  s.decor.behaviour.recallMode = 1;
  s.decor.recall.valid = true;
  for (int i = 0; i < kNumParams; ++i) s.decor.recall.values[i] = 1.0 - (i + 1) / 20.0;
  return s;
}

void test_state_v1_loads_with_default_decor() {
  double p[kNumParams];
  fillDefaultParams(p);
  p[kMix] = 0.3;
  const Bytes v1 = v1Bytes(p, "amp.nam");
  PluginState out;
  defaultState(out);
  ASSERT_TRUE(deserializeState(v1.data(), v1.size(), out));
  ASSERT_TRUE(out.params[kMix] == 0.3);
  ASSERT_TRUE(out.modelPath == "amp.nam");
  ASSERT_TRUE(out.decor.seed == 0);
  for (float a : out.decor.screwAngles) ASSERT_TRUE(a == 0.f);
  ASSERT_TRUE(out.decor.tapeTexts.empty());
  ASSERT_TRUE(out.decor.behaviour.recallMode == 0);
  ASSERT_TRUE(!out.decor.recall.valid);
  // v1 without model, and a non-finite parameter that takes its default.
  p[kInput] = std::nan("");
  const Bytes v1b = v1Bytes(p);
  ASSERT_TRUE(deserializeState(v1b.data(), v1b.size(), out));
  ASSERT_TRUE(out.modelPath.empty() && out.params[kInput] == kDefaultInput);
}

void test_state_v2_roundtrip() {
  const PluginState in = sampleState();
  Bytes b;
  serializeState(in, b);
  ASSERT_TRUE(b.size() <= kMaxStateBytes);
  PluginState out;
  defaultState(out);
  ASSERT_TRUE(deserializeState(b.data(), b.size(), out));
  for (int i = 0; i < kNumParams; ++i) ASSERT_TRUE(out.params[i] == in.params[i]);
  ASSERT_TRUE(out.modelPath == in.modelPath);
  ASSERT_TRUE(out.decor.seed == in.decor.seed);
  for (int i = 0; i < kNumScrews; ++i) ASSERT_TRUE(out.decor.screwAngles[i] == in.decor.screwAngles[i]);
  ASSERT_TRUE(out.decor.tapeTexts == in.decor.tapeTexts);
  ASSERT_TRUE(out.decor.behaviour.recallMode == 1);
  ASSERT_TRUE(out.decor.recall.valid);
  for (int i = 0; i < kNumParams; ++i) ASSERT_TRUE(out.decor.recall.values[i] == in.decor.recall.values[i]);
  // The prefix is the v1 layout with version 2.
  ASSERT_TRUE(detail::getLE(b.data(), 4) == 2);
  ASSERT_TRUE(detail::getLE(b.data() + 4 + 8 * kNumParams, 4) == in.modelPath.size());
}

void test_state_rejects_bad_recall_flag() {
  PluginState in = sampleState();
  Bytes b;
  serializeState(in, b);
  // The flag sits after the model path, the decor head, the texts and the mode.
  std::size_t pos = 4 + 8 * kNumParams + 4 + in.modelPath.size() + 4 + 16 + 4;
  for (const auto& t : in.decor.tapeTexts) pos += 4 + t.size();
  pos += 4;   // mode
  ASSERT_TRUE(detail::getLE(b.data() + pos, 4) == 1);
  PluginState out;
  defaultState(out);
  for (std::uint32_t flag : {2u, 0xFFFFFFFFu}) {
    Bytes bad = b;
    for (int k = 0; k < 4; ++k) bad[pos + k] = static_cast<std::uint8_t>(flag >> (8 * k));
    ASSERT_TRUE(!deserializeState(bad.data(), bad.size(), out));
  }
  Bytes zero = b;
  for (int k = 0; k < 4; ++k) zero[pos + k] = 0;
  ASSERT_TRUE(deserializeState(zero.data(), zero.size(), out));
  ASSERT_TRUE(!out.decor.recall.valid && out.decor.recall.values[0] == 0.0);
}

void test_state_rejects_truncated() {
  const PluginState in = sampleState();
  Bytes full;
  serializeState(in, full);
  PluginState out;
  defaultState(out);
  out.params[kMix] = 0.123;
  for (std::size_t len = 0; len < full.size(); ++len) {
    ASSERT_TRUE(!deserializeState(full.data(), len, out));   // every cut v2 blob is refused
  }
  ASSERT_TRUE(out.params[kMix] == 0.123);   // untouched
  ASSERT_TRUE(!deserializeState(nullptr, 10, out));
  // Unknown versions and an oversized model path.
  for (std::uint32_t version : {0u, 3u, 0xFFFFFFFFu}) {
    Bytes bad = full;
    for (int k = 0; k < 4; ++k) bad[k] = static_cast<std::uint8_t>(version >> (8 * k));
    ASSERT_TRUE(!deserializeState(bad.data(), bad.size(), out));
  }
  double p[kNumParams];
  fillDefaultParams(p);
  Bytes huge = v1Bytes(p);
  huge.resize(huge.size() - 4);
  detail::putLE(huge, static_cast<std::uint32_t>(kMaxModelPathBytes) + 1, 4);
  huge.insert(huge.end(), static_cast<std::size_t>(kMaxModelPathBytes) + 1, 'a');
  ASSERT_TRUE(!deserializeState(huge.data(), huge.size(), out));
  // A path of exactly the limit is accepted; a longer one is not saved.
  PluginState longPath = in;
  longPath.modelPath.assign(static_cast<std::size_t>(kMaxModelPathBytes) + 1, 'a');
  Bytes lb;
  serializeState(longPath, lb);
  ASSERT_TRUE(deserializeState(lb.data(), lb.size(), out) && out.modelPath.empty());
  longPath.modelPath.assign(static_cast<std::size_t>(kMaxModelPathBytes), 'a');
  serializeState(longPath, lb);
  ASSERT_TRUE(lb.size() <= kMaxStateBytes);
  ASSERT_TRUE(deserializeState(lb.data(), lb.size(), out) && out.modelPath.size() == static_cast<std::size_t>(kMaxModelPathBytes));
}

void test_state_sanitizes_angles_and_texts() {
  PluginState in = sampleState();
  in.decor.screwAngles[0] = 400.f;
  in.decor.screwAngles[1] = -90.f;
  in.decor.screwAngles[2] = std::numeric_limits<float>::infinity();
  in.decor.screwAngles[3] = std::nanf("");
  in.decor.tapeTexts = {"  a very long tape text indeed  ", "caf\xC3\xA9", "ok", "", "e", "f", "g", "h"};
  in.decor.behaviour.recallMode = 7;
  in.decor.recall.values[2] = std::nan("");
  in.decor.recall.values[3] = 5.0;
  Bytes b;
  serializeState(in, b);   // sanitized on write ...
  PluginState out;
  defaultState(out);
  ASSERT_TRUE(deserializeState(b.data(), b.size(), out));
  ASSERT_TRUE(out.decor.screwAngles[0] == 40.f && out.decor.screwAngles[1] == 270.f);
  ASSERT_TRUE(out.decor.screwAngles[2] == 0.f && out.decor.screwAngles[3] == 0.f);
  ASSERT_TRUE(out.decor.tapeTexts.size() == static_cast<std::size_t>(kMaxTapeTexts));
  for (const auto& t : out.decor.tapeTexts) {
    ASSERT_TRUE(t.size() <= static_cast<std::size_t>(kMaxTapeChars));
    for (char c : t) ASSERT_TRUE(c >= 0x20 && c <= 0x7E);
  }
  ASSERT_TRUE(out.decor.tapeTexts[0] == "a very long ta");
  ASSERT_TRUE(out.decor.behaviour.recallMode == 0);
  ASSERT_TRUE(out.decor.recall.values[2] == out.params[2] && out.decor.recall.values[3] == 1.0);
  // ... and on read: hand-made bytes with an out-of-range angle and a text of non-ASCII bytes.
  Decor d;
  d.screwAngles[0] = 725.f;
  d.tapeTexts = {"x"};
  std::vector<std::uint8_t> raw;
  serializeDecor(d, raw);
  const float huge = 1e30f;   // the first angle (float32 LE), finite but far out of range
  std::memcpy(&raw[4], &huge, sizeof huge);
  Decor back;
  ASSERT_TRUE(deserializeDecor(raw.data(), raw.size(), back));
  ASSERT_TRUE(std::isfinite(back.screwAngles[0]) && back.screwAngles[0] >= 0.f && back.screwAngles[0] < 360.f);
}

void test_ensure_seed_never_zero() {
  Decor d;
  ASSERT_TRUE(ensureSeed(d, [] { return 0u; }));
  ASSERT_TRUE(d.seed != 0);
  const std::uint32_t kept = d.seed;
  ASSERT_TRUE(!ensureSeed(d, [] { return 5u; }) && d.seed == kept);
  for (int i = 0; i < 50; ++i) {
    Decor f;
    ASSERT_TRUE(ensureSeed(f) && f.seed != 0);
    ASSERT_TRUE(newRandomSeed() != 0);
  }
}

// A message with the surface the real IMessage has (setMessageID/getMessageID/getAttributes with setBinary/getBinary).
struct FakeMessage {
  struct Attrs {
    std::string name;
    Bytes blob;
    bool has = false;
    int setBinary(const char* id, const void* data, unsigned size) {
      name = id;
      blob.assign(static_cast<const std::uint8_t*>(data), static_cast<const std::uint8_t*>(data) + size);
      has = true;
      return 0;
    }
    int getBinary(const char* id, const void*& data, unsigned& size) {
      if (!has || name != id) return 1;
      data = blob.data();
      size = static_cast<unsigned>(blob.size());
      return 0;
    }
  } attrs;
  std::string id;
  void setMessageID(const char* s) { id = s; }
  const char* getMessageID() { return id.c_str(); }
  Attrs* getAttributes() { return &attrs; }
};

// A message with several attributes, as the model messages need (state, name, error, gpu).
struct MapMessage {
  struct Attrs {
    std::map<std::string, Bytes> bins;
    int setBinary(const char* id, const void* data, unsigned size) {
      bins[id].assign(static_cast<const std::uint8_t*>(data), static_cast<const std::uint8_t*>(data) + size);
      return 0;
    }
    int getBinary(const char* id, const void*& data, unsigned& size) {
      const auto it = bins.find(id);
      if (it == bins.end()) return 1;
      data = it->second.data();
      size = static_cast<unsigned>(it->second.size());
      return 0;
    }
  } attrs;
  std::string id;
  void setMessageID(const char* s) { id = s; }
  const char* getMessageID() { return id.c_str(); }
  Attrs* getAttributes() { return &attrs; }
};

void test_load_message_roundtrip_non_ascii_and_oversize_rejected() {
  ASSERT_TRUE(std::string(kMsgLoadModel) == "LoadModel" && kMaxMessageString == 4096);
  const std::string path = "/home/u/Modelli/Chitarra \xC3\xA8 \xE2\x82\xAC \xF0\x9F\x8E\xB8/amp.nam";
  MapMessage m;
  encodeLoadMessage(&m, path);
  ASSERT_TRUE(m.id == kMsgLoadModel);
  std::string out = "x";
  ASSERT_TRUE(decodeLoadMessage(&m, out) && out == path);
  MapMessage empty;
  encodeLoadMessage(&empty, "");   // empty = unload
  out = "x";
  ASSERT_TRUE(decodeLoadMessage(&empty, out) && out.empty());
  MapMessage max;
  encodeLoadMessage(&max, std::string(kMaxMessageString, 'a'));
  ASSERT_TRUE(decodeLoadMessage(&max, out) && out.size() == kMaxMessageString);
  MapMessage big;
  encodeLoadMessage(&big, std::string(kMaxMessageString + 1, 'a'));
  out = "untouched";
  ASSERT_TRUE(!decodeLoadMessage(&big, out) && out == "untouched");
  MapMessage other;
  other.id = "Other";
  other.attrs.setBinary("path", "a", 1);
  ASSERT_TRUE(!decodeLoadMessage(&other, out));
  MapMessage none;
  none.id = kMsgLoadModel;   // no "path" attribute
  ASSERT_TRUE(!decodeLoadMessage(&none, out));
  ASSERT_TRUE(!decodeLoadMessage(static_cast<MapMessage*>(nullptr), out));
}

void test_status_message_roundtrip() {
  ASSERT_TRUE(std::string(kMsgModelStatus) == "ModelStatus");
  ModelStatus out;
  MapMessage a;
  encodeStatusMessage(&a, ModelStatus{2, "Amp \xC3\xA8.nam", "", true});
  ASSERT_TRUE(a.id == kMsgModelStatus && decodeStatusMessage(&a, out));
  ASSERT_TRUE(out.state == 2 && out.name == "Amp \xC3\xA8.nam" && out.error.empty() && out.gpu);
  MapMessage f;
  encodeStatusMessage(&f, ModelStatus{3, "", "File not found", false});
  out.gpu = true;
  ASSERT_TRUE(decodeStatusMessage(&f, out));
  ASSERT_TRUE(out.state == 3 && out.name.empty() && out.error == "File not found" && !out.gpu);
  MapMessage old;   // a sender without the gpu flag means CPU
  old.id = kMsgModelStatus;
  old.attrs.setBinary("state", "1", 1);
  old.attrs.setBinary("name", "", 0);
  old.attrs.setBinary("error", "", 0);
  out.gpu = true;
  ASSERT_TRUE(decodeStatusMessage(&old, out) && out.state == 1 && !out.gpu);
  MapMessage bad = old;
  bad.attrs.setBinary("state", "4", 1);
  ASSERT_TRUE(!decodeStatusMessage(&bad, out));
  bad.attrs.setBinary("state", "22", 2);
  ASSERT_TRUE(!decodeStatusMessage(&bad, out));
  MapMessage other;
  other.id = "Nope";
  ASSERT_TRUE(!decodeStatusMessage(&other, out));
  MapMessage none;
  none.id = kMsgModelStatus;
  ASSERT_TRUE(!decodeStatusMessage(&none, out));
  MapMessage longErr;
  encodeStatusMessage(&longErr, ModelStatus{3, "", std::string(kMaxMessageString + 1, 'e'), false});
  ASSERT_TRUE(decodeStatusMessage(&longErr, out) && out.error.size() == kMaxMessageString);   // cut, not lost
  MapMessage hugeErr = longErr;   // a hostile sender: over the limit on the wire
  hugeErr.attrs.setBinary("error", std::string(kMaxMessageString + 1, 'e').data(), kMaxMessageString + 1);
  out.state = 0;
  ASSERT_TRUE(!decodeStatusMessage(&hugeErr, out) && out.state == 0);
}

void test_decor_message_roundtrip_and_oversize_rejected() {
  const Decor in = sampleState().decor;
  FakeMessage m;
  encodeDecorMessage(&m, in);
  ASSERT_TRUE(m.id == kMsgDecor && std::string(kMsgDecor) == "Decor");
  Decor out;
  ASSERT_TRUE(decodeDecorMessage(&m, out));
  ASSERT_TRUE(out.seed == in.seed && out.tapeTexts == in.tapeTexts && out.recall.valid);
  ASSERT_TRUE(out.screwAngles[0] == 12.5f && out.behaviour.recallMode == 1);
  // Another message, a missing attribute, an oversized or a truncated blob.
  FakeMessage other = m;
  other.id = "Other";
  Decor untouched;
  untouched.seed = 77;
  ASSERT_TRUE(!decodeDecorMessage(&other, untouched) && untouched.seed == 77);
  FakeMessage none;
  none.id = kMsgDecor;
  ASSERT_TRUE(!decodeDecorMessage(&none, untouched));
  FakeMessage big = m;
  big.attrs.blob.assign(kMaxStateBytes + 1, 0);
  ASSERT_TRUE(!decodeDecorMessage(&big, untouched) && untouched.seed == 77);
  FakeMessage cut = m;
  cut.attrs.blob.resize(cut.attrs.blob.size() - 1);
  ASSERT_TRUE(!decodeDecorMessage(&cut, untouched) && untouched.seed == 77);
  ASSERT_TRUE(!decodeDecorMessage(static_cast<FakeMessage*>(nullptr), untouched));
}

// A project load takes the RECALL MARKS mode from the user's Common.prefs (given here), not from the state: the mode saved
// in the state is replaced by it, then Auto marks the values just loaded and Manual keeps the saved marks.
void test_apply_recall_on_load_auto_marks_loaded_values() {
  using FairyTapes::Ui::RecallMode;
  PluginState s = sampleState();
  s.decor.behaviour.recallMode = 1;   // saved in MANUAL: the user's Auto decides, the loaded values become the marks
  applyRecallOnLoad(s, RecallMode::Auto);
  ASSERT_TRUE(s.decor.recall.valid && s.decor.behaviour.recallMode == 0);
  for (int i = 0; i < kNumParams; ++i) ASSERT_TRUE(s.decor.recall.values[i] == s.params[i]);
  PluginState m = sampleState();
  m.decor.behaviour.recallMode = 0;   // saved in AUTO: the user's Manual decides, the saved marks stay
  const auto saved = m.decor.recall.values;
  applyRecallOnLoad(m, RecallMode::Manual);
  ASSERT_TRUE(m.decor.recall.valid && m.decor.behaviour.recallMode == 1 && m.decor.recall.values == saved);
  PluginState none;   // Manual without marks: still none
  defaultState(none);
  applyRecallOnLoad(none, RecallMode::Manual);
  ASSERT_TRUE(!none.decor.recall.valid && none.decor.behaviour.recallMode == 1);
  PluginState older;   // a v1 state has no marks: Auto marks its values all the same
  defaultState(older);
  older.params[kMix] = 0.3;
  applyRecallOnLoad(older, RecallMode::Auto);
  ASSERT_TRUE(older.decor.recall.valid && older.decor.recall.values[kMix] == 0.3);
}

// ---- chain ----

void test_params_to_parallel_params_mapping() {
  double p[kNumParams];
  fillDefaultParams(p);
  ParallelParams d = toParallelParams(p);
  ASSERT_NEAR(d.slapAmount, 0.5, 1e-6);
  ASSERT_TRUE(d.slapRatioIndex == 2);
  ASSERT_NEAR(d.slapAttackMs, slapAttackMsFromNorm(0.3), 1e-6);
  ASSERT_NEAR(d.slapReleaseMs, slapReleaseMsFromNorm(0.35), 1e-3);
  ASSERT_NEAR(d.thumpAmount, 0.4, 1e-6);
  ASSERT_NEAR(d.thumpAttackMs, thumpAttackMsFromNorm(0.4), 1e-5);
  ASSERT_NEAR(d.thumpReleaseMs, thumpReleaseMsFromNorm(0.5), 1e-3);
  ASSERT_NEAR(d.detectorHpHz, detectorHpHzFromNorm(0.55), 1e-4);
  ASSERT_NEAR(d.blend, 0.5, 1e-6);
  ASSERT_NEAR(d.mix, 1.0, 1e-6);
  for (double v : {0.0, 1.0}) {
    for (double& x : p) x = v;
    d = toParallelParams(p);
    ASSERT_NEAR(d.slapAmount, v, 1e-6);
    ASSERT_TRUE(d.slapRatioIndex == (v == 0.0 ? 0 : 4));
    ASSERT_NEAR(d.slapAttackMs, v == 0.0 ? 0.02 : 0.8, 1e-6);
    ASSERT_NEAR(d.slapReleaseMs, v == 0.0 ? 20.0 : 1100.0, 1e-3);
    ASSERT_NEAR(d.thumpAttackMs, v == 0.0 ? 5.0 : 60.0, 1e-5);
    ASSERT_NEAR(d.thumpReleaseMs, v == 0.0 ? 40.0 : 800.0, 1e-3);
    ASSERT_NEAR(d.detectorHpHz, v == 0.0 ? 20.0 : 250.0, 1e-4);
    ASSERT_NEAR(d.blend, v, 1e-6);
    ASSERT_NEAR(d.mix, v, 1e-6);
  }
}

Chain& prepared(Chain& c, const double* p) {
  c.prepare(kSr, kBlock);
  c.setParams(p);
  return c;
}

void test_chain_nam_bypassed_is_transparent() {
  double p[kNumParams];
  fillDefaultParams(p);
  const auto in = pinkNoise(-12.0, 1.0);
  Chain chain;
  auto alone = makeParallel(toParallelParams(p));
  ASSERT_TRUE(sameWithin(run(prepared(chain, p), in), run(alone, in), 1e-6f));
  // NAM switched on with no model loaded: still the compressor alone.
  p[kNamBypass] = 0.0;
  Chain noModel;
  auto again = makeParallel(toParallelParams(p));
  ASSERT_TRUE(sameWithin(run(prepared(noModel, p), in), run(again, in), 1e-6f));
}

void test_chain_runs_the_loaded_model_only_when_nam_is_on() {
  double p[kNumParams];
  fillDefaultParams(p);
  const auto in = pinkNoise(-12.0, 1.0);
  const fs::path model = fs::path(NAM_DRIVE_FIXTURES) / "linear_delay3.nam";
  Chain bypassed, on;
  prepared(bypassed, p);
  ASSERT_TRUE(bypassed.nam().loadModel(model));
  auto alone = makeParallel(toParallelParams(p));
  const auto dry = run(alone, in);
  ASSERT_TRUE(sameWithin(run(bypassed, in), dry, 1e-6f));
  p[kNamBypass] = 0.0;
  prepared(on, p);
  ASSERT_TRUE(on.nam().loadModel(model));
  if constexpr (kNamEnabled) {
    ASSERT_TRUE(!sameWithin(run(on, in), dry, 1e-3f));
  } else {
    // NAM unavailable for now (kNamEnabled, params.h): NAM Bypass at 0 and a model loaded, still the compressor alone
    ASSERT_TRUE(sameWithin(run(on, in), dry, 1e-6f));
    // the stage the chain skips still works: the model alone changes the signal
    ASSERT_TRUE(!sameWithin(run(on.nam(), dry), dry, 1e-3f));
  }
}

// namStageOn follows kNamEnabled (params.h; false since 2026-12-19): with NAM unavailable the stage never runs, whatever NAM
// Bypass says; with NAM available it runs when NAM Bypass is under 0.5. Holds for both values of the constant.
void test_nam_stage_follows_the_availability() {
  ASSERT_TRUE(!namStageOn(kDefaultNamBypass));   // the default is IN off either way
  ASSERT_TRUE(!namStageOn(1.0));
  ASSERT_TRUE(namStageOn(0.0) == kNamEnabled);
  ASSERT_TRUE(namStageOn(0.49) == kNamEnabled);
}

void test_chain_gains_and_bypass() {
  double p[kNumParams];
  fillDefaultParams(p);
  p[kMix] = 0.0;       // dry only: what is left is input gain and output gain
  p[kInput] = 1.0;     // +12 dB
  p[kOutput] = 0.25;   // -6 dB
  const auto in = pinkNoise(-24.0, 0.5);
  Chain c;
  const auto out = run(prepared(c, p), in);
  ASSERT_NEAR(db(rms(out)) - db(rms(in)), 6.0, 0.01);
  p[kBypass] = 1.0;
  p[kMix] = 1.0;
  Chain bypass;
  ASSERT_TRUE(sameWithin(run(prepared(bypass, p), in), in, 0.0f));
}

// ---- review fixes: bad input and parameter jumps ----

void test_chain_survives_non_finite_and_absurd_input() {
  double p[kNumParams];
  fillDefaultParams(p);
  p[kSlapAmount] = p[kThumpAmount] = 1.0;
  Chain c;
  prepared(c, p);
  for (float bad : {std::nanf(""), INFINITY, -INFINITY, 1e38f, -1e38f}) {
    std::vector<float> in = sine(200.0, -12.0, 0.1);
    in[5] = bad;
    for (float v : run(c, in)) ASSERT_TRUE(std::isfinite(v) && std::fabs(v) < 16.0f);
  }
  // And it still works afterwards.
  ASSERT_TRUE(rms(run(c, sine(200.0, -12.0, 1.0)), static_cast<std::size_t>(kSr / 2)) > 0.01);
}

// ---- gain reduction readout: must not change the sound ----

/// FNV-1a over the bit patterns of the samples.
/// The signal of the two checks below: noise at -12 dBFS RMS plus clicks, 2 s.
std::vector<float> readoutSignal() {
  auto in = pinkNoise(-12.0, 2.0);
  const auto hits = clicks(-6.0, 2.0);
  for (std::size_t i = 0; i < in.size(); ++i) in[i] += hits[i];
  return in;
}

void fillReadoutParams(double* p) {
  fillDefaultParams(p);
  p[kSlapAmount] = p[kThumpAmount] = 0.8;
}

// Samples of the output, recorded again on 2026-12-21 after two intended changes: Blend at constant amplitude and the
// transformers' corrected top end (shared hardware_emulation). A tolerance, not a hash: compilers and processors (FMA,
// vectorisation) differ in the last bits.
void test_output_matches_recorded_golden() {
  double p[kNumParams];
  fillReadoutParams(p);
  Chain c;
  const auto out = run(prepared(c, p), readoutSignal());
  constexpr float kExpected[] = {
      -0.444413483f, 0.179573908f, 0.239570066f, -0.019134760f, -0.074568659f, -0.079972267f, -0.296804845f,
      0.049657289f, 0.044608921f, 0.194153979f, -0.314905345f, 0.031574212f, 0.089361526f, 0.134871781f,
      0.048489489f, -0.122010216f, -0.175529405f, -0.172971427f, -0.096716039f, 0.179835081f};
  ASSERT_TRUE(out.size() == 96000u);
  for (std::size_t i = 0; i < std::size(kExpected); ++i) ASSERT_TRUE(std::fabs(out[i * 4801 + 100] - kExpected[i]) < 1e-4f);
}

void test_output_unchanged_by_reduction_readout() {
  double p[kNumParams];
  fillReadoutParams(p);
  const auto in = readoutSignal();
  Chain plain, read;
  prepared(plain, p);
  prepared(read, p);
  std::vector<float> a = in, ar = in, b = in, br = in;
  double readSum = 0.0;   // the readout must have something to read, or the test would be vacuous
  for (std::size_t off = 0; off < a.size(); off += kBlock) {
    const int n = static_cast<int>(std::min<std::size_t>(kBlock, a.size() - off));
    plain.process(a.data() + off, ar.data() + off, n);
    read.process(b.data() + off, br.data() + off, n);
    const BranchReduction red = read.takeReductionDb();
    readSum += static_cast<double>(red.slapDb) + static_cast<double>(red.thumpDb);
  }
  ASSERT_TRUE(readSum > 0.0);
  ASSERT_TRUE(std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
  ASSERT_TRUE(std::memcmp(ar.data(), br.data(), ar.size() * sizeof(float)) == 0);
}

double reductionOf(double amount, BranchReduction* out = nullptr) {
  double p[kNumParams];
  fillDefaultParams(p);
  p[kSlapAmount] = p[kThumpAmount] = amount;
  Chain c;
  run(prepared(c, p), pinkNoise(-12.0, 2.0));
  const BranchReduction r = c.takeReductionDb();
  if (out) *out = r;
  return r.slapDb + r.thumpDb;
}

void test_reduction_zero_on_silence() {
  double p[kNumParams];
  fillDefaultParams(p);
  Chain c;
  run(prepared(c, p), std::vector<float>(static_cast<std::size_t>(kSr), 0.0f));
  const BranchReduction r = c.takeReductionDb();
  ASSERT_TRUE(r.slapDb == 0.0f && r.thumpDb == 0.0f);
}

void test_reduction_grows_with_amount() {
  BranchReduction low, high;
  reductionOf(0.2, &low);
  reductionOf(0.8, &high);
  ASSERT_TRUE(low.slapDb >= 0.0f && low.thumpDb >= 0.0f);
  ASSERT_TRUE(high.slapDb > low.slapDb);
  ASSERT_TRUE(high.thumpDb > low.thumpDb);
}

void test_reduction_taken_once() {
  double p[kNumParams];
  fillDefaultParams(p);
  p[kSlapAmount] = p[kThumpAmount] = 0.8;
  Chain c;
  run(prepared(c, p), pinkNoise(-12.0, 1.0));
  const BranchReduction first = c.takeReductionDb();
  ASSERT_TRUE(first.slapDb > 0.0f && first.thumpDb > 0.0f);
  const BranchReduction second = c.takeReductionDb();
  ASSERT_TRUE(second.slapDb == 0.0f && second.thumpDb == 0.0f);
}

void test_reduction_finite_on_nan_input() {
  const std::vector<float> nan(1024, std::nanf(""));
  SlapComp slap;
  slap.prepare(kSr);
  slap.setParams(0.8f, 2, 0.1f, 80.0f);
  ThumpComp thump;
  thump.prepare(kSr);
  thump.setParams(0.8f, 13.0f, 180.0f);
  run(slap, nan);
  run(thump, nan);
  const float s = slap.takeMaxReductionDb(), t = thump.takeMaxReductionDb();
  ASSERT_TRUE(std::isfinite(s) && s >= 0.0f);
  ASSERT_TRUE(std::isfinite(t) && t >= 0.0f);
  double p[kNumParams];
  fillDefaultParams(p);
  Chain c;
  run(prepared(c, p), nan);
  const BranchReduction r = c.takeReductionDb();
  ASSERT_TRUE(std::isfinite(r.slapDb) && r.slapDb >= 0.0f);
  ASSERT_TRUE(std::isfinite(r.thumpDb) && r.thumpDb >= 0.0f);
}

void test_reduction_zero_and_one_sample_blocks() {
  double p[kNumParams];
  fillDefaultParams(p);
  p[kSlapAmount] = p[kThumpAmount] = 1.0;
  Chain c;
  prepared(c, p);
  c.process(nullptr, nullptr, 0);
  BranchReduction r = c.takeReductionDb();
  ASSERT_TRUE(r.slapDb == 0.0f && r.thumpDb == 0.0f);
  for (int i = 0; i < 2000; ++i) {
    float l = 0.5f * static_cast<float>(std::sin(kTwoPi * 100.0 * i / kSr)), rr = l;
    c.process(&l, &rr, 1);
  }
  r = c.takeReductionDb();
  ASSERT_TRUE(std::isfinite(r.slapDb) && r.slapDb >= 0.0f);
  ASSERT_TRUE(std::isfinite(r.thumpDb) && r.thumpDb >= 0.0f);
  ASSERT_TRUE(r.slapDb > 0.0f && r.thumpDb > 0.0f);
}

/// Largest sample-to-sample step when `param` jumps from `from` to `to` in the middle of a 1 kHz tone, relative to the
/// largest step of the two settled signals.
double stepRatio(int param, double from, double to) {
  double p[kNumParams];
  fillDefaultParams(p);
  p[param] = from;
  // Input also changes how much the compressors reduce (they overshoot until the attack catches up): look at its gain alone.
  if (param == kInput) p[kMix] = 0.0;
  Chain c;
  prepared(c, p);
  std::vector<float> l = sine(1000.0, -18.0, 2.0), r = l;
  const std::size_t half = (l.size() / 2 / kBlock) * kBlock + 12;   // away from a zero crossing of the tone
  for (std::size_t off = 0; off < l.size();) {
    if (off == half) { p[param] = to; c.setParams(p); }
    const std::size_t limit = off < half ? half : l.size();
    const int n = static_cast<int>(std::min<std::size_t>(kBlock, limit - off));
    c.process(l.data() + off, r.data() + off, n);
    off += static_cast<std::size_t>(n);
  }
  auto maxStep = [&](std::size_t a, std::size_t b) {
    float m = 0.0f;
    for (std::size_t i = a + 1; i < b; ++i) m = std::max(m, std::fabs(l[i] - l[i - 1]));
    return double(m);
  };
  const std::size_t ms100 = static_cast<std::size_t>(0.1 * kSr);
  const double settled = std::max(maxStep(half - ms100, half), maxStep(l.size() - ms100, l.size()));
  return maxStep(half - 1, half + ms100) / settled;
}

void test_parameter_jumps_do_not_click() {
  struct Jump { int param; double from, to; };
  for (const Jump j : {Jump{kInput, 0.5, 1.0}, Jump{kOutput, 0.5, 1.0}, Jump{kOutput, 1.0, 0.0}, Jump{kMix, 0.0, 1.0},
                       Jump{kBlend, 0.0, 1.0}, Jump{kBypass, 0.0, 1.0}, Jump{kBypass, 1.0, 0.0}}) {
    const double ratio = stepRatio(j.param, j.from, j.to);
    if (!(ratio < 1.3))
      std::fprintf(stderr, "  param %d %.1f -> %.1f: step ratio %.2f\n", j.param, j.from, j.to, ratio);
    ASSERT_TRUE(ratio < 1.3);
  }
}


// --- Display parameters ---------------------------------------------------------------------------------------------

void test_display_ids_after_params() {
  ASSERT_TRUE(kMeterBase == 1000);
  ASSERT_TRUE(kMeterBase > static_cast<Steinberg::Vst::ParamID>(kNumParams));
  ASSERT_TRUE(kMeterInL == kMeterBase && kClearClips + 1 == kNumDisplayIDs);
  ASSERT_TRUE(kReductionSlap == kMeterInL + 4 && kClipIn == kReductionThump + 1 && kClipOut == kClipIn + 1);
  ASSERT_TRUE(kClearClips == kClipOut + 1);
}

void test_meter_norm_roundtrip() {
  ASSERT_NEAR(meterNormFromDb(kMeterMinDb), 0.0, 1e-12);
  ASSERT_NEAR(meterNormFromDb(kMeterMaxDb), 1.0, 1e-12);
  ASSERT_NEAR(meterNormFromDb(-200.0), 0.0, 1e-12);
  ASSERT_NEAR(meterNormFromDb(40.0), 1.0, 1e-12);
  ASSERT_NEAR(meterNormFromDb(std::nan("")), 0.0, 1e-12);
  ASSERT_NEAR(meterDbFromNorm(std::nan("")), kMeterMinDb, 1e-12);
  for (double db = -60.0; db <= 6.0; db += 3.0)
    ASSERT_NEAR(meterDbFromNorm(meterNormFromDb(db)), db, 1e-9);
}

void test_reduction_norm_endpoints() {
  ASSERT_NEAR(reductionNormFromDb(0.0), 0.0, 1e-12);
  ASSERT_NEAR(reductionNormFromDb(24.0), 1.0, 1e-12);
  ASSERT_NEAR(reductionNormFromDb(12.0), 0.5, 1e-12);
  ASSERT_NEAR(reductionNormFromDb(100.0), 1.0, 1e-12);
  ASSERT_NEAR(reductionNormFromDb(-3.0), 0.0, 1e-12);
  ASSERT_NEAR(reductionNormFromDb(std::nan("")), 0.0, 1e-12);
  ASSERT_NEAR(reductionDbFromNorm(1.0), 24.0, 1e-12);
  ASSERT_NEAR(reductionDbFromNorm(0.25), 6.0, 1e-12);
  ASSERT_NEAR(reductionDbFromNorm(std::nan("")), 0.0, 1e-12);
}

void test_rate_limiter_every_16ms() {
  DisplayRateLimiter lim;
  lim.prepare(48000.0);
  int writes = 0, first = -1;
  for (int b = 0; b < 120; ++b)
    if (lim.advance(64)) {
      if (first < 0) first = b;
      ++writes;
    }
  ASSERT_TRUE(first == 0);
  ASSERT_TRUE(writes == 10);   // blocks 0, 12, 24 ... 108
  ASSERT_TRUE(!lim.advance(0));
  ASSERT_TRUE(!lim.advance(-5));
}

void test_accumulator_max_and_clear() {
  DisplayAccumulator acc;
  const DisplayValues idle = acc.take();
  ASSERT_TRUE(idle.inPeakDb[0] <= -100.f && idle.outPeakDb[1] <= -100.f);
  ASSERT_TRUE(idle.slapReductionDb == 0.f && idle.thumpReductionDb == 0.f && !idle.clipIn && !idle.clipOut);

  DisplayValues a{{-20.f, -30.f}, {-10.f, -40.f}, 3.f, 1.f, false, true};
  DisplayValues b{{-25.f, -6.f}, {-12.f, -2.f}, 2.f, 5.f, true, false};
  acc.add(a);
  acc.add(b);
  DisplayValues r = acc.take();
  ASSERT_NEAR(r.inPeakDb[0], -20.f, 1e-6);
  ASSERT_NEAR(r.inPeakDb[1], -6.f, 1e-6);
  ASSERT_NEAR(r.outPeakDb[0], -10.f, 1e-6);
  ASSERT_NEAR(r.outPeakDb[1], -2.f, 1e-6);
  ASSERT_NEAR(r.slapReductionDb, 3.f, 1e-6);
  ASSERT_NEAR(r.thumpReductionDb, 5.f, 1e-6);
  ASSERT_TRUE(r.clipIn && r.clipOut);
  r = acc.take();   // take() starts over for peaks and reductions; the clip flags stay until clearClips()
  ASSERT_TRUE(r.inPeakDb[0] <= -100.f && r.slapReductionDb == 0.f);
  ASSERT_TRUE(r.clipIn && r.clipOut);
  r = acc.take();
  ASSERT_TRUE(r.clipIn && r.clipOut);   // still, however many writes follow
  acc.clearClips();
  r = acc.take();
  ASSERT_TRUE(!r.clipIn && !r.clipOut);
  acc.add(b);   // a clip after the clear shows again
  r = acc.take();
  ASSERT_TRUE(r.clipIn && !r.clipOut);

  acc.clearClips();
  acc.add(a);
  acc.add(b);
  acc.clearClips();
  r = acc.take();
  ASSERT_TRUE(!r.clipIn && !r.clipOut);
  ASSERT_NEAR(r.inPeakDb[0], -20.f, 1e-6);   // peaks and reductions survive a clip clear
  ASSERT_NEAR(r.slapReductionDb, 3.f, 1e-6);
}

void test_accumulator_no_allocation() {
  DisplayAccumulator acc;
  const DisplayValues v{{-20.f, -30.f}, {-10.f, -40.f}, 3.f, 1.f, true, true};
  g_allocs = 0;
  g_countAllocs = true;
  for (int i = 0; i < 100; ++i) {
    acc.add(v);
    acc.take();
    acc.clearClips();
  }
  g_countAllocs = false;
  ASSERT_TRUE(g_allocs == 0);
}

} // namespace

int main() {
  RUN_TEST(test_blendGains_endpoints);
  RUN_TEST(test_blendGains_constant_amplitude);
  RUN_TEST(test_blend_middle_keeps_the_level_of_its_ends);
  RUN_TEST(test_gainDb_range);
  RUN_TEST(test_slap_ratio_steps);
  RUN_TEST(test_time_ranges_boundaries);
  RUN_TEST(test_default_detector_hp_about_80hz);
  RUN_TEST(test_param_enum_count);
  RUN_TEST(test_defaults_in_range);


  RUN_TEST(test_detectorHp_attenuates_below_cutoff);
  RUN_TEST(test_slap_higher_ratio_more_reduction);
  RUN_TEST(test_slap_faster_attack_lower_peak);
  RUN_TEST(test_slap_hard_onset_does_not_overshoot_full_scale);
  RUN_TEST(test_slap_level_compensation);
  RUN_TEST(test_slap_all_mode_is_bounded);
  RUN_TEST(test_slap_all_mode_is_dirtier_than_20);
  RUN_TEST(test_slap_detector_hp_reduces_lf_pumping);
  RUN_TEST(test_slap_silence_stays_silent);
  RUN_TEST(test_slap_zero_and_one_sample_blocks);
  RUN_TEST(test_thump_slow_attack_lets_transient_through);
  RUN_TEST(test_thump_more_amount_more_reduction);
  RUN_TEST(test_thump_level_compensation);
  RUN_TEST(test_thump_adds_harmonics);
  RUN_TEST(test_thump_detector_hp);
  RUN_TEST(test_thump_silence_stays_silent);
  RUN_TEST(test_thump_zero_and_one_sample_blocks);
  RUN_TEST(test_mix_zero_is_dry);
  RUN_TEST(test_blend_zero_equals_slap_alone);
  RUN_TEST(test_blend_one_equals_thump_alone);
  RUN_TEST(test_blocks_longer_than_prepared);
  RUN_TEST(test_slap_peak_lower_than_thump_on_clicks);
  RUN_TEST(test_mono_input_stays_identical_on_both_channels);
  RUN_TEST(test_amounts_zero_wet_close_to_dry);
  RUN_TEST(test_zero_and_one_sample_blocks);
  RUN_TEST(test_no_nan_on_silence_and_full_scale);
  RUN_TEST(test_readModelConfig_valid);
  RUN_TEST(test_readModelConfig_relative_to_the_config);
  RUN_TEST(test_readModelConfig_missing_key);
  RUN_TEST(test_readModelConfig_malformed_json);
  RUN_TEST(test_readModelConfig_missing_file);
  RUN_TEST(test_state_v1_loads_with_default_decor);
  RUN_TEST(test_state_v2_roundtrip);
  RUN_TEST(test_state_rejects_bad_recall_flag);
  RUN_TEST(test_state_rejects_truncated);
  RUN_TEST(test_state_sanitizes_angles_and_texts);
  RUN_TEST(test_ensure_seed_never_zero);
  RUN_TEST(test_decor_message_roundtrip_and_oversize_rejected);
  RUN_TEST(test_load_message_roundtrip_non_ascii_and_oversize_rejected);
  RUN_TEST(test_status_message_roundtrip);
  RUN_TEST(test_apply_recall_on_load_auto_marks_loaded_values);
  RUN_TEST(test_params_to_parallel_params_mapping);
  RUN_TEST(test_chain_nam_bypassed_is_transparent);
  RUN_TEST(test_chain_runs_the_loaded_model_only_when_nam_is_on);
  RUN_TEST(test_nam_stage_follows_the_availability);
  RUN_TEST(test_chain_gains_and_bypass);
  RUN_TEST(test_parameter_jumps_do_not_click);
  RUN_TEST(test_chain_survives_non_finite_and_absurd_input);
  RUN_TEST(test_output_matches_recorded_golden);
  RUN_TEST(test_output_unchanged_by_reduction_readout);
  RUN_TEST(test_reduction_zero_on_silence);
  RUN_TEST(test_reduction_grows_with_amount);
  RUN_TEST(test_reduction_taken_once);
  RUN_TEST(test_reduction_finite_on_nan_input);
  RUN_TEST(test_reduction_zero_and_one_sample_blocks);
  RUN_TEST(test_display_ids_after_params);
  RUN_TEST(test_meter_norm_roundtrip);
  RUN_TEST(test_reduction_norm_endpoints);
  RUN_TEST(test_rate_limiter_every_16ms);
  RUN_TEST(test_accumulator_max_and_clear);
  RUN_TEST(test_accumulator_no_allocation);

  std::printf("%d tests, %d failed\n", g_run, g_failed);
  return g_failed ? 1 : 0;
}
