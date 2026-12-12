/**
 * Fairy Tapes shared UI — the recall marks (segni di richiamo), mandatory for every plug-in of the suite (DESIGN_SYSTEM.md,
 * 2026-12-04). Where a knob was when the project was loaded (RECALL MARKS AUTO) or at the last "Mark now" (MANUAL keeps the
 * saved marks) is shown by a blue pen mark across the scale dots, only while the knob has moved away from it by at least
 * kRecallThreshold. Knobs only (buttons and selectors get none). The marks belong to the notes layer (the NOTES LAYER
 * preference hides them). Alt/Ctrl + double click on a knob returns it to its mark while the mark shows
 * (AnalogKnob::altDoubleClickTarget + RecallMarks::target); otherwise it is the plain double click (the default value).
 *
 * Ported from The Stripper (src/the-stripper/src/ui/recall_marks.h, controller.cpp): same threshold, same stroke, same
 * rules. Pure and free of VSTGUI (unit tested, tests/test_recall_marks.cpp); RecallMarksView (recall_marks_view.h) draws.
 */
#pragma once

#include "fairy_ui/rack_geometry.h"
#include "fairy_ui/wear.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace FairyTapes::Ui {

constexpr double kRecallThreshold = 0.02;   // a knob counts as moved after 2 % of its travel

// How the marks are set (a behaviour setting, saved with the project): Auto at every project load, Manual only with
// "Mark now". Stored as an index (0 / 1); anything else reads as Auto.
enum class RecallMode : int { Auto = 0, Manual = 1 };
inline RecallMode recallModeFromIndex(long long index) { return index == 1 ? RecallMode::Manual : RecallMode::Auto; }
inline int recallModeIndex(RecallMode m) { return m == RecallMode::Manual ? 1 : 0; }

inline bool recallMarkVisible(double current, double recall, bool marksExist) {
  return marksExist && std::isfinite(current) && std::isfinite(recall) && std::fabs(current - recall) >= kRecallThreshold;
}

// A stored mark: clamped to 0..1; a non-finite one takes `fallback` (itself clamped, 0 when not finite).
inline double sanitizeRecallValue(double v, double fallback) {
  if (std::isfinite(v)) return std::clamp(v, 0.0, 1.0);
  return std::isfinite(fallback) ? std::clamp(fallback, 0.0, 1.0) : 0.0;
}

// The wobble of each knob's stroke: the instance seed mixed with the parameter id (The Stripper's formula).
inline std::uint32_t recallMarkSeed(std::uint32_t seed, int id) {
  return seed ^ static_cast<std::uint32_t>(static_cast<std::uint32_t>(id) * 2654435761u);
}

// The pen stroke across the scale dots at the angle of the recalled value: from just inside the ring of dots (radius R + 9)
// to just outside it, a little wobbly like a hand drawn line. Points in editor coordinates; `seed` varies the wobble.
inline std::vector<WearPt> recallMarkStroke(double cx, double cy, double capRadius, double recalled, std::uint32_t seed) {
  const double a = Rack::pointerDegrees(recalled) * Rack::kPi / 180.0, dx = std::cos(a), dy = -std::sin(a);
  const double nx = -dy, ny = dx;   // across the stroke
  WearRng R(seed);
  std::vector<WearPt> pts;
  const double r0 = capRadius + 3.5, r1 = capRadius + 14.5;
  constexpr int kSteps = 4;
  for (int i = 0; i <= kSteps; ++i) {
    const double r = r0 + (r1 - r0) * i / kSteps, wobble = (i == 0 || i == kSteps) ? R.range(-0.4, 0.4) : R.range(-0.9, 0.9);
    pts.push_back({cx + dx * r + nx * wobble, cy + dy * r + ny * wobble});
  }
  return pts;
}

// The marks of one instance: one normalised value per stored parameter (index = parameter id) and whether they exist (a
// fresh instance has none until a project is loaded or "Mark now" is pressed). The plug-in keeps it with the instance
// state, next to its RecallMode.
template <std::size_t N>
struct RecallMarks {
  bool valid = false;
  std::array<double, N> values{};

  // Every value in 0..1; a non-finite one takes the value just loaded (`loaded`, may be null: then 0).
  void sanitize(const double* loaded = nullptr) {
    for (std::size_t i = 0; i < N; ++i) values[i] = sanitizeRecallValue(values[i], loaded ? loaded[i] : 0.0);
  }
  // A project was loaded with these parameter values: Auto marks them, Manual keeps the saved marks (sanitised).
  void projectLoaded(RecallMode mode, const double* loaded) {
    if (mode == RecallMode::Auto) {
      valid = true;
      for (std::size_t i = 0; i < N; ++i) values[i] = sanitizeRecallValue(loaded[i], 0.0);
    } else {
      sanitize(loaded);
    }
  }
  // "Mark now": the marks are the current values.
  void markNow(const double* current) {
    valid = true;
    for (std::size_t i = 0; i < N; ++i) values[i] = sanitizeRecallValue(current[i], 0.0);
  }
  double value(std::size_t id) const { return valid && id < N ? values[id] : 0.0; }
  bool visible(std::size_t id, double current) const { return id < N && recallMarkVisible(current, values[id], valid); }
  // Alt/Ctrl + double click: the value to return to, only while the mark shows (false: the plain double click).
  bool target(std::size_t id, double current, double& out) const {
    if (!visible(id, current)) return false;
    out = values[id];
    return true;
  }
};

} // namespace FairyTapes::Ui
