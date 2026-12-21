/**
 * Fairy Tapes · The Stripper — state and frozen parameter table tests.
 * Header-only (state.h) and independent of the VST3 SDK: an in-memory stream stands in for IBStreamer.
 */

#include "state.h"
#include "param_table_golden.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace FairyTapes::TheStripper;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

/// Minimal little-endian stream with the interface state.h needs.
struct MemStream {
  std::vector<unsigned char> buf;
  std::size_t pos = 0;
  bool writeInt32(std::int32_t v) { put(&v, sizeof v); return true; }
  bool writeDouble(double v) { put(&v, sizeof v); return true; }
  long long writeRaw(const void* p, std::int32_t n) { put(p, static_cast<std::size_t>(n)); return n; }
  bool readInt32(std::int32_t& v) { return take(&v, sizeof v); }
  bool readDouble(double& v) { return take(&v, sizeof v); }
  long long readRaw(void* p, std::int32_t n) { return take(p, static_cast<std::size_t>(n)) ? n : 0; }
  void put(const void* p, std::size_t n) { const auto* c = static_cast<const unsigned char*>(p); buf.insert(buf.end(), c, c + n); }
  bool take(void* p, std::size_t n) { if (pos + n > buf.size()) return false; std::memcpy(p, buf.data() + pos, n); pos += n; return true; }
};

// ---- the parameter ids never move -------------------------------------------------------
#define X(name, id, def) static_assert(static_cast<int>(name) == (id), "parameter id changed: " #name);
GOLDEN_PARAMS(X)
#undef X

void test_new_params_appended_at_end() {
  CHECK(kLimiterPound == 33);
  CHECK(kGateThreshold == 34);
  CHECK(kDriveNamOn == 35);
  CHECK(kDriveTapeOn == 36);
  CHECK(kDriveTapeAmount == 37);
  CHECK(kNumParams == 39);
  CHECK(kNumParamsV11 == kDriveNamOn + 1);
  CHECK(kNumParamsV8 == kGateThreshold + 1);
  CHECK(kDriveAmount == 32);
  CHECK(kNumParamsV7 == kDriveAmount + 1);
}

void test_param_table_matches_golden() {
  double d[kNumParams];
  fillDefaultParams(d);
  int rows = 0;
#define X(name, id, def) \
  ++rows; \
  if (std::fabs(d[(id)] - (def)) > 1e-12) { std::fprintf(stderr, "  default of " #name " changed: %.17g vs %.17g\n", d[(id)], (double)(def)); ++g_failed; }
  GOLDEN_PARAMS(X)
#undef X
  CHECK(rows == kNumParams);   // a parameter added without extending the golden table fails here
}

void test_hpf_default_is_20_hz() {
  CHECK(std::fabs(kDefaultEqHPFFreq - 0.0) < 1e-12);
  CHECK(std::fabs(eqNormToHPFFreq(kDefaultEqHPFFreq) - 20.0f) < 1e-4f);
  CHECK(std::fabs(eqNormToLPFFreq(kDefaultEqLPFFreq) - 20000.0f) < 1e-2f);
}

// ---- state v8 ---------------------------------------------------------------------------
void test_state_v8_roundtrip() {
  PluginState in;
  for (int i = 0; i < kNumParams; ++i) in.params[i] = (i + 1) / 40.0;
  in.modelPath = "/home/utente/Modelli/Chitarra \xC3\xA8 \xE2\x82\xAC/amp.nam";   // non-ASCII UTF-8
  MemStream s;
  CHECK(writeState(s, in));
  PluginState out;
  CHECK(readState(s, out));
  for (int i = 0; i < kNumParams; ++i) CHECK(out.params[i] == in.params[i]);
  CHECK(out.modelPath == in.modelPath);
  CHECK(s.pos == s.buf.size());   // everything consumed
}

void test_state_v8_empty_path() {
  PluginState in; fillDefaultParams(in.params);
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.modelPath.empty());
}

// ---- state v9: the NAM / Saturate switch ------------------------------------------------
void test_state_v8_loads_with_nam_on() {
  MemStream s;
  s.writeInt32(8);
  for (int i = 0; i < kNumParamsV8; ++i) s.writeDouble(0.01 * (i + 1));
  s.writeInt32(0);   // empty model path
  PluginState out; CHECK(readState(s, out));
  for (int i = 0; i < kNumParamsV8; ++i) CHECK(i == kEqHPFFreq || out.params[i] == 0.01 * (i + 1));
  CHECK(out.params[kDriveNamOn] == 1.0);   // NAM on, as before the switch existed
  CHECK(s.pos == s.buf.size());
}

void test_state_v9_keeps_the_switch() {
  PluginState in; fillDefaultParams(in.params);
  in.params[kDriveNamOn] = 0.0;
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.params[kDriveNamOn] == 0.0);
}

// ---- state v10: wear seed and the writing on the tape pieces ---------------------------------
void test_state_v10_roundtrip_with_seed_and_tape() {
  PluginState in; fillDefaultParams(in.params);
  in.modelPath = "/m/amp.nam";
  in.wearSeed = 0xDEADBEEFu;
  in.tapeTexts = {{true, "TAKE 3"}, {false, ""}, {true, ""}, {true, "keep! \xC3\xA8"}};
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.modelPath == in.modelPath);
  CHECK(out.wearSeed == 0xDEADBEEFu);
  CHECK(out.tapeTexts.size() == 4);
  CHECK(out.tapeTexts[0].set && out.tapeTexts[0].text == "TAKE 3");
  CHECK(!out.tapeTexts[1].set);              // never written: the default text is shown
  CHECK(out.tapeTexts[2].set && out.tapeTexts[2].text.empty());   // erased on purpose: stays empty, not the default
  CHECK(out.tapeTexts[3].set && out.tapeTexts[3].text == "keep! \xC3\xA8");
  CHECK(s.pos == s.buf.size());
}

void test_state_v9_loads_without_seed_or_tape() {
  MemStream s;
  s.writeInt32(9);
  for (int i = 0; i < kNumParamsV11; ++i) s.writeDouble(0.25);
  s.writeInt32(0);
  PluginState out; CHECK(readState(s, out));
  CHECK(out.wearSeed == 0 && out.tapeTexts.empty());   // 0 = "none yet": the controller makes one
  CHECK(s.pos == s.buf.size());
}

void test_state_v10_limits_and_corruption() {
  PluginState in; fillDefaultParams(in.params);
  in.tapeTexts.assign(20, {true, "x"});                                   // too many pieces: only the first kMaxTapePieces are kept
  in.tapeTexts[0].text = std::string(500, 'a');                           // too long: cut when writing
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.tapeTexts.size() == static_cast<std::size_t>(kMaxTapePieces));
  CHECK(out.tapeTexts[0].text.size() <= static_cast<std::size_t>(kMaxTapeTextBytes));
  // a stream that claims more than the limit is rejected
  { MemStream b; b.writeInt32(10); for (int i = 0; i < kNumParamsV11; ++i) b.writeDouble(0.5); b.writeInt32(0); b.writeInt32(7); b.writeInt32(1000); PluginState o; CHECK(!readState(b, o)); }
  { MemStream b; b.writeInt32(10); for (int i = 0; i < kNumParamsV11; ++i) b.writeDouble(0.5); b.writeInt32(0); b.writeInt32(7); b.writeInt32(1); b.writeInt32(9999); PluginState o; CHECK(!readState(b, o)); }
  { MemStream b; b.writeInt32(10); for (int i = 0; i < kNumParamsV11; ++i) b.writeDouble(0.5); b.writeInt32(0); b.writeInt32(7); b.writeInt32(-3); PluginState o; CHECK(!readState(b, o)); }
  { MemStream b; b.writeInt32(10); for (int i = 0; i < kNumParamsV11; ++i) b.writeDouble(0.5); b.writeInt32(0); PluginState o; CHECK(!readState(b, o)); }   // v10 must have the seed
}

// ---- state v11: screw angles, recall marks, recall mode ---------------------------------------
void test_state_v11_roundtrip() {
  PluginState in; fillDefaultParams(in.params);
  in.hasScrewAngles = true;
  for (int i = 0; i < 4; ++i) in.screwAngles[i] = 10.5 + 100 * i;
  in.recallValid = true;
  for (int i = 0; i < kNumParams; ++i) in.recall[i] = (i % 7) / 7.0;
  in.recallMode = 1;
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.hasScrewAngles);
  for (int i = 0; i < 4; ++i) CHECK(out.screwAngles[i] == 10.5 + 100 * i);
  CHECK(out.recallValid && out.recallMode == 1);
  for (int i = 0; i < kNumParams; ++i) CHECK(out.recall[i] == (i % 7) / 7.0);
  CHECK(s.pos == s.buf.size());
}

void test_state_v11_defaults_and_old_states() {
  PluginState in; fillDefaultParams(in.params);   // nothing set
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(!out.hasScrewAngles && !out.recallValid && out.recallMode == 0);   // Auto is the default
  // a v10 state (seed and tape, nothing after) loads with the new fields at their defaults
  MemStream t; t.writeInt32(10); for (int i = 0; i < kNumParamsV11; ++i) t.writeDouble(0.5); t.writeInt32(0); t.writeInt32(77); t.writeInt32(0);
  PluginState old; CHECK(readState(t, old));
  CHECK(old.wearSeed == 77 && !old.hasScrewAngles && !old.recallValid && old.recallMode == 0);
  CHECK(t.pos == t.buf.size());
}

void test_state_v11_rejects_corruption_and_clamps() {
  auto head = [](MemStream& b) { b.writeInt32(11); for (int i = 0; i < kNumParamsV11; ++i) b.writeDouble(0.5); b.writeInt32(0); b.writeInt32(1); b.writeInt32(0); };
  { MemStream b; head(b); b.writeInt32(3); PluginState o; CHECK(!readState(b, o)); }            // 3 screws: neither 0 nor 4
  { MemStream b; head(b); b.writeInt32(4); b.writeDouble(1); PluginState o; CHECK(!readState(b, o)); }   // truncated
  { MemStream b; head(b); b.writeInt32(0); b.writeInt32(2); PluginState o; CHECK(!readState(b, o)); }    // recall flag must be 0 or 1
  { MemStream b; head(b); b.writeInt32(0); b.writeInt32(0); b.writeInt32(5); PluginState o; CHECK(!readState(b, o)); }   // unknown recall mode
  { MemStream b; head(b); PluginState o; CHECK(!readState(b, o)); }                               // v11 needs its tail
  // non-finite angles are replaced, recall values are clamped to 0..1
  MemStream b; head(b); b.writeInt32(4);
  b.writeDouble(std::nan("")); b.writeDouble(400.0); b.writeDouble(-20.0); b.writeDouble(1e300);
  b.writeInt32(1); for (int i = 0; i < kNumParamsV11; ++i) b.writeDouble(i == 0 ? 7.0 : i == 1 ? -3.0 : i == 2 ? std::nan("") : 0.25);
  b.writeInt32(0);
  PluginState o; CHECK(readState(b, o));
  CHECK(o.hasScrewAngles);
  for (int i = 0; i < 4; ++i) CHECK(std::isfinite(o.screwAngles[i]) && o.screwAngles[i] >= 0.0 && o.screwAngles[i] < 360.0);
  CHECK(o.recallValid && o.recall[0] == 1.0 && o.recall[1] == 0.0 && o.recall[2] == 0.0 && o.recall[3] == 0.25);
}

// ---- state v12: the TAPE engine of the Drive (switch + amount) ------------------------------------
void test_state_v12_keeps_the_tape_params() {
  MemStream s;
  s.writeInt32(12);
  for (int i = 0; i < 38; ++i) s.writeDouble(i == kDriveTapeAmount ? 0.65 : 0.25);
  s.writeInt32(3); s.writeRaw("amp", 3);
  s.writeInt32(5); s.writeInt32(0); s.writeInt32(0);
  s.writeInt32(1);
  for (int i = 0; i < 38; ++i) s.writeDouble(0.5);
  s.writeInt32(1);
  PluginState out; CHECK(readState(s, out));
  CHECK(out.params[kDriveTapeOn] == 0.25);
  CHECK(out.params[kDriveTapeAmount] == 0.65);
  CHECK(out.modelPath == "amp" && out.recallValid && out.recallMode == 1);
  CHECK(out.recall[kDriveTapeAmount] == 0.5);
  CHECK(out.params[kCompressTransient] == 0.0 && out.recall[kCompressTransient] == 0.0);
  CHECK(s.pos == s.buf.size());
}

void test_state_v11_loads_with_tape_off() {
  // a v11 stream: 36 parameters, empty path, seed, no tape pieces, no screws, recall marks for the 36, Auto
  MemStream s;
  s.writeInt32(11);
  for (int i = 0; i < kNumParamsV11; ++i) s.writeDouble(0.01 * (i + 1));
  s.writeInt32(0); s.writeInt32(5); s.writeInt32(0); s.writeInt32(0);
  s.writeInt32(1); for (int i = 0; i < kNumParamsV11; ++i) s.writeDouble(0.5);
  s.writeInt32(0);
  PluginState out; CHECK(readState(s, out));
  CHECK(s.pos == s.buf.size());
  for (int i = 0; i < kNumParamsV11; ++i) CHECK(i == kEqHPFFreq || out.params[i] == 0.01 * (i + 1));
  CHECK(out.params[kDriveTapeOn] == 0.0);                       // a project saved before TAPE keeps its sound
  CHECK(out.params[kDriveTapeAmount] == kDefaultDriveTapeAmount);
  CHECK(out.recallValid);
  for (int i = 0; i < kNumParamsV11; ++i) CHECK(i == kEqHPFFreq || out.recall[i] == 0.5);
  CHECK(out.recall[kDriveTapeAmount] == out.params[kDriveTapeAmount]);   // no mark away from the loaded value
}

// ---- older states keep loading ----------------------------------------------------------
// ---- state v14: HIGH PASS on a logarithmic taper ------------------------------------------------
// A project saved before v14 stored the HIGH PASS on the linear 20..500 Hz taper: it loads at the same frequency.
void test_state_v13_hpf_keeps_its_frequency() {
  MemStream s;
  s.writeInt32(13);
  for (int i = 0; i < kNumParams; ++i) s.writeDouble(i == kEqHPFFreq ? 0.25 : 0.5);   // 0.25 linear = 140 Hz
  s.writeInt32(0); s.writeInt32(5); s.writeInt32(0); s.writeInt32(0);
  s.writeInt32(1); for (int i = 0; i < kNumParams; ++i) s.writeDouble(i == kEqHPFFreq ? 0.5 : 0.25);   // 0.5 = 260 Hz
  s.writeInt32(0);
  PluginState out; CHECK(readState(s, out));
  CHECK(s.pos == s.buf.size());
  CHECK(std::fabs(eqNormToHPFFreq(out.params[kEqHPFFreq]) - 140.0f) < 0.05f);
  CHECK(std::fabs(eqNormToHPFFreq(out.recall[kEqHPFFreq]) - 260.0f) < 0.05f);
  CHECK(out.params[kEqLMFreq] == 0.5 && out.recall[kEqLMFreq] == 0.25);   // nothing else is touched
}

void test_state_v14_roundtrip_keeps_the_hpf() {
  PluginState in; fillDefaultParams(in.params);
  in.params[kEqHPFFreq] = 0.3;
  MemStream s; CHECK(writeState(s, in));
  std::int32_t v = 0; std::memcpy(&v, s.buf.data(), sizeof v);
  CHECK(v == 14);
  PluginState out; CHECK(readState(s, out));
  CHECK(out.params[kEqHPFFreq] == 0.3);
}

// The limiter of a new instance does nothing (POUND 0, 2026-12-21); a state from before POUND existed keeps the 0.5 the
// processor used to hard-code, so it keeps its sound.
void test_limiter_default_is_zero() {
  CHECK(kDefaultLimiterPound == 0.0);
  double p[kNumParams]; fillDefaultParams(p);
  CHECK(p[kLimiterPound] == 0.0);
}

void test_state_v7_loads_with_defaults() {
  MemStream s;
  s.writeInt32(7);
  for (int i = 0; i < kNumParamsV7; ++i) s.writeDouble(0.01 * (i + 1));
  PluginState out; CHECK(readState(s, out));
  for (int i = 0; i < kNumParamsV7; ++i) CHECK(i == kEqHPFFreq || out.params[i] == 0.01 * (i + 1));
  CHECK(std::fabs(eqNormToHPFFreq(out.params[kEqHPFFreq]) - (20.0f + 0.01f * (kEqHPFFreq + 1) * 480.0f)) < 0.05f);
  CHECK(out.params[kLimiterPound] == 0.5);     // the pound the processor used before it was a parameter
  CHECK(out.params[kGateThreshold] == kDefaultGateThreshold);
  CHECK(out.modelPath.empty());
  CHECK(s.pos == s.buf.size());
}

void test_state_v6_skips_drive_output_and_mix() {
  MemStream s;
  s.writeInt32(6);
  for (int i = 0; i < 35; ++i) s.writeDouble(0.01 * (i + 1));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.params[kDriveAmount] == 0.01 * (kDriveAmount + 1));    // slot 32 survives
  CHECK(out.params[kLimiterPound] == 0.5);
}

void test_state_v5_gets_default_drive() {
  MemStream s;
  s.writeInt32(5);
  for (int i = 0; i < 32; ++i) s.writeDouble(0.02 * (i + 1));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.params[0] == 0.02);
  CHECK(out.params[kDriveAmount] == kDefaultDriveAmount);
}

void test_state_v4_drops_old_eq_type() {
  MemStream s;
  s.writeInt32(4);
  for (int i = 0; i < 33; ++i) s.writeDouble(0.01 * (i + 1));
  PluginState out; CHECK(readState(s, out));
  CHECK(out.params[30] == 0.01 * 31);       // slot 31 (old kEqType) is skipped
  CHECK(out.params[31] == 0.01 * 33);
}

void test_state_unknown_or_truncated_rejected() {
  { MemStream s; s.writeInt32(99); PluginState o; CHECK(!readState(s, o)); }
  { MemStream s; s.writeInt32(0);  PluginState o; CHECK(!readState(s, o)); }
  { MemStream s; s.writeInt32(8); s.writeDouble(0.5); PluginState o; CHECK(!readState(s, o)); }                 // truncated params
  { MemStream s; s.writeInt32(9); for (int i = 0; i < kNumParamsV11; ++i) s.writeDouble(0.5); s.writeInt32(100); PluginState o; CHECK(!readState(s, o)); }   // path length beyond the data
  { MemStream s; s.writeInt32(9); for (int i = 0; i < kNumParamsV11; ++i) s.writeDouble(0.5); s.writeInt32(-5); PluginState o; CHECK(!readState(s, o)); }
  { MemStream s; PluginState o; CHECK(!readState(s, o)); }                                                       // empty stream
}

void test_model_path_is_capped_when_written() {
  PluginState in; fillDefaultParams(in.params);
  in.modelPath.assign(kMaxModelPathBytes + 500, 'a');
  MemStream s; CHECK(writeState(s, in));
  PluginState out; CHECK(readState(s, out));
  CHECK(static_cast<int>(out.modelPath.size()) == kMaxModelPathBytes);
}
// A project load with the user's RECALL MARKS mode (Common.prefs, given here): the mode saved in the state is read and replaced
// by it; Auto marks the parameter values just loaded, Manual keeps the marks saved with the project (none if it never had
// any). The format does not change: the state still writes the field, with the mode it now holds.
void test_load_uses_common_recall_mode() {
  using FairyTapes::Ui::RecallMode;
  PluginState saved;
  fillDefaultParams(saved.params);
  saved.params[kInputGain] = 0.8;
  saved.recallValid = true;
  for (int i = 0; i < kNumParams; ++i) saved.recall[i] = 0.1;
  for (int stored = 0; stored < 2; ++stored) {
    PluginState a = saved;
    a.recallMode = stored;
    applyRecallOnLoad(a, RecallMode::Auto);   // the user's AUTO, whatever the state says
    CHECK(a.recallMode == 0 && a.recallValid && a.recall[kInputGain] == 0.8);
    PluginState m = saved;
    m.recallMode = stored;
    applyRecallOnLoad(m, RecallMode::Manual);   // the user's MANUAL: the saved marks stay
    CHECK(m.recallMode == 1 && m.recallValid && m.recall[kInputGain] == 0.1);
  }
  PluginState none;
  fillDefaultParams(none.params);
  applyRecallOnLoad(none, RecallMode::Manual);   // a project that never had marks, in MANUAL: still none
  CHECK(!none.recallValid && none.recallMode == 1);
  MemStream s;                                     // the field is written with the mode the load used
  CHECK(writeState(s, none));
  PluginState back;
  CHECK(readState(s, back) && back.recallMode == 1 && !back.recallValid);
}
} // namespace

int main() {
  std::printf("The Stripper state tests\n");
  test_load_uses_common_recall_mode();
  test_new_params_appended_at_end();
  test_param_table_matches_golden();
  test_hpf_default_is_20_hz();
  test_state_v8_roundtrip();
  test_state_v8_empty_path();
  test_state_v11_roundtrip();
  test_state_v11_defaults_and_old_states();
  test_state_v11_rejects_corruption_and_clamps();
  test_state_v10_roundtrip_with_seed_and_tape();
  test_state_v9_loads_without_seed_or_tape();
  test_state_v10_limits_and_corruption();
  test_state_v8_loads_with_nam_on();
  test_state_v9_keeps_the_switch();
  test_state_v12_keeps_the_tape_params();
  test_state_v11_loads_with_tape_off();
  test_state_v13_hpf_keeps_its_frequency();
  test_state_v14_roundtrip_keeps_the_hpf();
  test_limiter_default_is_zero();
  test_state_v7_loads_with_defaults();
  test_state_v6_skips_drive_output_and_mix();
  test_state_v5_gets_default_drive();
  test_state_v4_drops_old_eq_type();
  test_state_unknown_or_truncated_rejected();
  test_model_path_is_capped_when_written();
  std::printf(g_failed ? "FAILED (%d)\n" : "All state tests passed\n", g_failed);
  return g_failed ? 1 : 0;
}
