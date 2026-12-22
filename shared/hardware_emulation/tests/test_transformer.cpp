/** Fairy Tapes · shared hardware_emulation — transformer frequency response (header-only, no JUCE). */

#include "hardware_emulation/HardwareProfiles.h"
#include "hardware_emulation/TransformerEmulation.h"

#include <cmath>
#include <cstdio>

using namespace FairyTapes::Shared::HardwareEmulation;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

// Level (dB) of a -30 dBFS sine at `hz` through one transformer, after it settles.
double responseDb(const TransformerProfile& profile, double sampleRate, double hz) {
  TransformerEmulation t;
  t.setProfile(profile);   // the order the compressors use: profile first, then prepare
  t.setEnabled(true);
  t.prepare(sampleRate, 2);
  const double amp = std::pow(10.0, -30.0 / 20.0);
  const int n = static_cast<int>(sampleRate);
  double s = 0.0, c = 0.0;
  for (int i = 0; i < 2 * n; ++i) {
    const double ph = 2.0 * 3.14159265358979 * hz * i / sampleRate;
    const float y = t.processSample(static_cast<float>(amp * std::sin(ph)), 0);
    if (i >= n) { s += y * std::sin(ph); c += y * std::cos(ph); }
  }
  return 20.0 * std::log10(std::hypot(s, c) * 2.0 / n / amp);
}

// The one-pole of the transformers used w / (w + 1) as its coefficient, right only far below Nyquist: at 48 kHz a "20 kHz"
// pole fell near 8 kHz, and the two transformers of a compressor took 5 dB off at 10 kHz. prepare() also put it back to
// 20 kHz whatever the profile said. Now each transformer follows an analog pole at its profile frequency.
void test_transformers_keep_the_top_end() {
  const auto& la2a = HardwareProfiles::getLA2A();
  const auto& fet = HardwareProfiles::getFET1176();
  const auto& bus = HardwareProfiles::getSSLBus();
  for (const double rate : {44100.0, 48000.0, 96000.0})
    for (const auto* p : {&la2a.inputTransformer, &la2a.outputTransformer, &fet.inputTransformer, &fet.outputTransformer,
                          &bus.inputTransformer, &bus.outputTransformer}) {
      const double ref = responseDb(*p, rate, 1000.0);
      // An analog pole at the profile frequency: the digital one may be a little more open near Nyquist, never darker.
      const double fc = p->highFreqRolloff;
      const auto analog = [fc](double f) { return -10.0 * std::log10(1.0 + (f / fc) * (f / fc)); };
      const double at10k = responseDb(*p, rate, 10000.0) - ref;
      const double at18k = responseDb(*p, rate, 18000.0) - ref;
      if (!(at10k - analog(10000.0) > -0.5 && at10k - analog(10000.0) < 0.75) || !(at18k > analog(18000.0) - 0.5))
        std::fprintf(stderr, "  %g Hz, rolloff %g: 10 kHz %+.2f dB (analog %+.2f), 18 kHz %+.2f dB (analog %+.2f)\n", rate, fc,
                     at10k, analog(10000.0), at18k, analog(18000.0));
      CHECK(at10k - analog(10000.0) > -0.5 && at10k - analog(10000.0) < 0.75);
      CHECK(at18k > analog(18000.0) - 0.5);
    }
}

// The profile's rolloff is the one that acts: the LA-2A output transformer (16 kHz) is darker at the top than the SSL one.
void test_profile_rolloff_is_kept() {
  const double dark = responseDb(HardwareProfiles::getLA2A().outputTransformer, 96000.0, 16000.0);
  const double open = responseDb(HardwareProfiles::getSSLBus().outputTransformer, 96000.0, 16000.0);
  if (!(open - dark > 1.0)) std::fprintf(stderr, "  16 kHz at 96 kHz: LA-2A %+.2f dB, SSL %+.2f dB\n", dark, open);
  CHECK(open - dark > 1.0);
}
}  // namespace

int main() {
  test_transformers_keep_the_top_end();
  test_profile_rolloff_is_kept();
  std::printf(g_failed ? "hardware_emulation tests FAILED\n" : "hardware_emulation tests OK\n");
  return g_failed ? 1 : 0;
}
