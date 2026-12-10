/**
 * Fairy Tapes · Doggystyle — unit tests for params, DSP, state and model config.
 * Run via CTest; build target: doggystyle_tests.
 */

#include "params.h"
#include <cmath>
#include <cstdio>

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

// ---- params ----

void test_blendGains_endpoints() {
  const BlendGains a = blendGains(0.0f);
  ASSERT_NEAR(a.slap, 1.0, 1e-6);
  ASSERT_NEAR(a.thump, 0.0, 1e-6);
  const BlendGains b = blendGains(1.0f);
  ASSERT_NEAR(b.slap, 0.0, 1e-6);
  ASSERT_NEAR(b.thump, 1.0, 1e-6);
}

void test_blendGains_constant_power() {
  for (float x : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
    const BlendGains g = blendGains(x);
    ASSERT_NEAR(g.slap * g.slap + g.thump * g.thump, 1.0, 0.012);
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

} // namespace

int main() {
  RUN_TEST(test_blendGains_endpoints);
  RUN_TEST(test_blendGains_constant_power);
  RUN_TEST(test_gainDb_range);
  RUN_TEST(test_slap_ratio_steps);
  RUN_TEST(test_time_ranges_boundaries);
  RUN_TEST(test_default_detector_hp_about_80hz);
  RUN_TEST(test_param_enum_count);
  RUN_TEST(test_defaults_in_range);

  std::printf("%d tests, %d failed\n", g_run, g_failed);
  return g_failed ? 1 : 0;
}
