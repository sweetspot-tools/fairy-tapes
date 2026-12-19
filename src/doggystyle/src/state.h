/**
 * Fairy Tapes · Doggystyle — Versioned plugin state (pure, no SDK).
 *
 * Layout, little endian:
 *   v1: int32 version, kNumParams doubles (normalized values), int32 model path length + UTF-8 bytes (empty = no model).
 *   v2: v1, then the instance decor: uint32 seed, 4 x float32 screw angles (degrees), uint32 text count, then per text
 *       uint32 length + bytes (the writing on the paper tapes), uint32 recall mode (0 = Auto, 1 = Manual), uint32 flag
 *       (1 = the marks exist, 0 = none; anything else refuses the state), kNumParams doubles (the marks, normalised;
 *       written as 0 without marks). The same decor layout as Hotline's v3 (copied, not shared).
 * v1 still loads: the decor gets its defaults (seed 0 = "none yet": the caller generates one with ensureSeed, never on
 * the audio thread, and saves it with the next getState); no stored marks and mode Auto. The marks of a project load
 * are set by applyRecallOnLoad (processor setState and controller setComponentState): Auto marks the values just
 * loaded, Manual keeps them. Since 2026-12-18 the mode is the user's choice in the suite's Common.prefs
 * (fairy_ui/common_prefs.h, commonRecallMode()): the mode stored in v2 is read and replaced by it at a load, and getState
 * writes the common value, so the format and the version do not change and an older version still reads the field.
 * Reading refuses an unknown version, short data (decor included), a model path longer than kMaxModelPathBytes or a
 * recall flag other than 0/1 (the output stays untouched); parameters are clamped to [0,1] and a non-finite one takes
 * its default; non-finite angles become 0 and the others wrap to [0,360); tape texts keep printable ASCII only,
 * trimmed, at most kMaxTapeChars each and kMaxTapeTexts in all; an unknown recall mode is Auto; a mark is clamped to
 * [0,1] and a non-finite one takes the parameter's loaded value (0 in a message). Bytes after the known layout are
 * ignored.
 */

#pragma once

#include "params.h"
#include "fairy_ui/recall_marks.h"
#include "fairy_ui/tape_label.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace FairyTapes::Doggystyle {

constexpr int32_t kStateVersion = 2;
constexpr int32_t kMaxModelPathBytes = 4096;
// Fixed part of v1 (version, parameters, path length); the path follows.
constexpr size_t kStateSizeV1 = sizeof(int32_t) + sizeof(double) * kNumParams + sizeof(int32_t);

constexpr int kNumScrews = 4;
constexpr int kMaxTapeTexts = 6;           // == Ui::kNumTapeSlots (checked in ui/editor.cpp and the tests)
constexpr int kMaxTapeChars = 14;
static_assert(kMaxTapeChars == static_cast<int>(FairyTapes::Ui::kTapeTextMaxChars), "the suite-wide tape text length");
constexpr uint32_t kMaxStoredTexts = 64;   // more announced texts: corrupt state
constexpr uint32_t kMaxStoredTextBytes = 256;
constexpr size_t kRecallBytes = 4 + 4 + sizeof(double) * kNumParams;   // mode, flag, the marks
// Upper bound of a valid v2 blob (readers stop there).
constexpr size_t kMaxStateBytes =
    kStateSizeV1 + kMaxModelPathBytes + 4 + 4 * kNumScrews + 4 + kMaxStoredTexts * (4 + kMaxStoredTextBytes) + kRecallBytes;

// What the state stores of the back panel's BEHAVIOUR column: the recall marks' mode. It is stored only: the user's choice
// lives in Common.prefs (FairyTapes::Ui::commonRecallMode()), written here by getState and replaced at a load.
struct Behaviour {
  uint32_t recallMode = 0;   // RECALL MARKS: 0 = Auto, 1 = Manual (FairyTapes::Ui::RecallMode)
};
inline void sanitizeBehaviour(Behaviour& b) {
  b.recallMode = static_cast<uint32_t>(FairyTapes::Ui::recallModeIndex(FairyTapes::Ui::recallModeFromIndex(b.recallMode)));
}

using RecallMarks = FairyTapes::Ui::RecallMarks<kNumParams>;

// Per-instance data saved with the project that is not a parameter (no automation): the wear seed, the user's screw
// rotations and tape texts, the behaviour settings of the back and the recall marks. One blob, one message (messages.h).
struct Decor {
  uint32_t seed = 0;
  float screwAngles[kNumScrews] = {0.f, 0.f, 0.f, 0.f};
  std::vector<std::string> tapeTexts;
  Behaviour behaviour;
  RecallMarks recall;   // the parameter values at the last project load (Auto) or "Mark now"; none on a fresh instance
};

struct PluginState {
  double params[kNumParams];
  std::string modelPath;   // UTF-8, empty = none
  Decor decor;
};

inline void defaultState(PluginState& s) {
  fillDefaultParams(s.params);
  s.modelPath.clear();
  s.decor = Decor{};
}

namespace detail {
inline void putLE(std::vector<uint8_t>& out, uint64_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
inline uint64_t getLE(const uint8_t* p, int bytes) {
  uint64_t v = 0;
  for (int i = 0; i < bytes; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
  return v;
}

// Bounds-checked little-endian reader.
struct Reader {
  const uint8_t* p;
  size_t size, pos = 0;
  bool take(size_t n, const uint8_t*& at) {
    if (n > size - pos) return false;
    at = p + pos;
    pos += n;
    return true;
  }
  bool u32(uint32_t& v) {
    const uint8_t* at = nullptr;
    if (!take(4, at)) return false;
    v = static_cast<uint32_t>(getLE(at, 4));
    return true;
  }
  bool f64(double& v) {
    const uint8_t* at = nullptr;
    if (!take(8, at)) return false;
    const uint64_t bits = getLE(at, 8);
    std::memcpy(&v, &bits, sizeof v);
    return true;
  }
  bool f32(float& v) {
    uint32_t bits = 0;
    if (!u32(bits)) return false;
    std::memcpy(&v, &bits, sizeof v);
    return true;
  }
};
} // namespace detail

// Printable ASCII only (0x20-0x7E), spaces trimmed at both ends, at most kMaxTapeChars characters (shared rule,
// fairy_ui/tape_label.h: what the tape fonts can draw).
inline std::string sanitizeTapeText(std::string_view in) { return FairyTapes::Ui::sanitizeTapeText(in, kMaxTapeChars); }

// Degrees in [0,360); non-finite -> 0.
inline float sanitizeScrewAngle(float deg) {
  if (!std::isfinite(deg)) return 0.f;
  float a = std::fmod(deg, 360.f);
  if (a < 0.f) a += 360.f;
  if (!(a >= 0.f && a < 360.f)) a = 0.f;   // -1e-8 + 360 rounds to 360
  return a;
}

// `params` (may be null): the parameter values a non-finite mark falls back to (none: 0).
inline void sanitizeDecor(Decor& d, const double* params = nullptr) {
  for (float& a : d.screwAngles) a = sanitizeScrewAngle(a);
  if (d.tapeTexts.size() > static_cast<size_t>(kMaxTapeTexts)) d.tapeTexts.resize(kMaxTapeTexts);
  for (auto& t : d.tapeTexts) t = sanitizeTapeText(t);
  sanitizeBehaviour(d.behaviour);
  d.recall.sanitize(params);
}

// A non-zero seed from the OS entropy source mixed with the clock (std::random_device may be deterministic on some
// platforms). Never on the audio thread.
inline uint32_t newRandomSeed() {
  static std::mt19937 mix = [] {
    std::random_device rd;
    const auto t = static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    std::seed_seq seq{rd(), rd(), static_cast<uint32_t>(t), static_cast<uint32_t>(t >> 32)};
    return std::mt19937(seq);
  }();
  uint32_t s = 0;
  for (int i = 0; i < 8 && s == 0; ++i) s = static_cast<uint32_t>(mix());
  return s ? s : 0x9E3779B9u;
}

// Seed 0 means "none yet": generates one (true). A generator that answers 0 still yields a non-zero seed.
template <class Gen>
bool ensureSeed(Decor& d, Gen gen) {
  if (d.seed != 0) return false;
  d.seed = static_cast<uint32_t>(gen());
  if (d.seed == 0) d.seed = 0x9E3779B9u;
  return true;
}
inline bool ensureSeed(Decor& d) { return ensureSeed(d, newRandomSeed); }

inline void serializeDecor(const Decor& in, std::vector<uint8_t>& out, const double* params = nullptr) {
  Decor d = in;
  sanitizeDecor(d, params);
  detail::putLE(out, d.seed, 4);
  for (float a : d.screwAngles) {
    uint32_t bits;
    std::memcpy(&bits, &a, sizeof bits);
    detail::putLE(out, bits, 4);
  }
  detail::putLE(out, static_cast<uint32_t>(d.tapeTexts.size()), 4);
  for (const auto& t : d.tapeTexts) {
    detail::putLE(out, static_cast<uint32_t>(t.size()), 4);
    out.insert(out.end(), t.begin(), t.end());
  }
  detail::putLE(out, d.behaviour.recallMode, 4);
  detail::putLE(out, d.recall.valid ? 1u : 0u, 4);
  for (double v : d.recall.values) {
    uint64_t bits;
    const double w = d.recall.valid ? v : 0.0;
    std::memcpy(&bits, &w, sizeof bits);
    detail::putLE(out, bits, 8);
  }
}

namespace detail {
// `withRecall`: the recall block follows (state v2, every message); otherwise no marks and mode Auto. `params`: the
// parameter values a non-finite mark falls back to (null in a message: 0).
inline bool readDecor(Reader& r, Decor& out, bool withRecall, const double* params) {
  Decor d;
  if (!r.u32(d.seed)) return false;
  for (float& a : d.screwAngles)
    if (!r.f32(a)) return false;
  uint32_t count = 0;
  if (!r.u32(count) || count > kMaxStoredTexts) return false;
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t len = 0;
    const uint8_t* at = nullptr;
    if (!r.u32(len) || len > kMaxStoredTextBytes || !r.take(len, at)) return false;
    if (d.tapeTexts.size() < static_cast<size_t>(kMaxTapeTexts))
      d.tapeTexts.emplace_back(reinterpret_cast<const char*>(at), len);
  }
  if (withRecall) {
    uint32_t flag = 0;
    if (!r.u32(d.behaviour.recallMode) || !r.u32(flag) || flag > 1) return false;
    d.recall.valid = flag == 1;
    for (double& v : d.recall.values)
      if (!r.f64(v)) return false;
    if (!d.recall.valid) d.recall.values.fill(0.0);
  }
  sanitizeDecor(d, params);
  out = std::move(d);
  return true;
}
} // namespace detail

// The decor alone (the payload of the "Decor" message, messages.h). False leaves `out` untouched.
inline bool deserializeDecor(const uint8_t* data, size_t size, Decor& out) {
  if (!data) return false;
  detail::Reader r{data, size};
  return detail::readDecor(r, out, true, nullptr);
}

inline void serializeState(const PluginState& s, std::vector<uint8_t>& out) {
  out.clear();
  out.reserve(kStateSizeV1 + s.modelPath.size() + 64);
  detail::putLE(out, static_cast<uint32_t>(kStateVersion), 4);
  for (int i = 0; i < static_cast<int>(kNumParams); ++i) {
    uint64_t bits;
    std::memcpy(&bits, &s.params[i], sizeof bits);
    detail::putLE(out, bits, 8);
  }
  // A path that does not fit is not saved (a cut path would point somewhere else).
  const size_t n = s.modelPath.size() > static_cast<size_t>(kMaxModelPathBytes) ? 0 : s.modelPath.size();
  detail::putLE(out, static_cast<uint32_t>(n), 4);
  out.insert(out.end(), s.modelPath.begin(), s.modelPath.begin() + static_cast<std::ptrdiff_t>(n));
  serializeDecor(s.decor, out, s.params);
}

// Reads v1 or v2. Returns false (and leaves `out` untouched) on an unknown version, short or corrupt data.
inline bool deserializeState(const uint8_t* data, size_t size, PluginState& out) {
  if (!data) return false;
  detail::Reader r{data, size};
  uint32_t version = 0;
  if (!r.u32(version) || version < 1 || version > static_cast<uint32_t>(kStateVersion)) return false;
  PluginState tmp;
  defaultState(tmp);
  double defaults[kNumParams];
  fillDefaultParams(defaults);
  for (int i = 0; i < static_cast<int>(kNumParams); ++i) {
    double v = 0.0;
    if (!r.f64(v)) return false;
    tmp.params[i] = std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : defaults[i];
  }
  uint32_t len = 0;
  const uint8_t* at = nullptr;
  if (!r.u32(len) || len > static_cast<uint32_t>(kMaxModelPathBytes) || !r.take(len, at)) return false;
  tmp.modelPath.assign(reinterpret_cast<const char*>(at), len);
  if (version >= 2 && !detail::readDecor(r, tmp.decor, true, tmp.params)) return false;
  out = std::move(tmp);
  return true;
}

// A project load (processor setState, controller setComponentState) with the user's RECALL MARKS mode (Common.prefs,
// FairyTapes::Ui::commonRecallMode()): the mode saved in the state is replaced by it, then Auto marks the parameter values
// just loaded, Manual keeps the marks saved with the project (none if it never had any). The Stripper's rule.
inline void applyRecallOnLoad(PluginState& s, FairyTapes::Ui::RecallMode mode) {
  s.decor.behaviour.recallMode = static_cast<uint32_t>(FairyTapes::Ui::recallModeIndex(mode));
  s.decor.recall.projectLoaded(mode, s.params);
}

} // namespace FairyTapes::Doggystyle
