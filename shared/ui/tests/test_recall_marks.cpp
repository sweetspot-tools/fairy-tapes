/** Fairy Tapes · shared UI — recall marks (pen marks on the knob scales): when they show, where they are drawn, how they are
 * taken at a project load or with "Mark now", what Alt/Ctrl + double click returns to (no VSTGUI). */

#include "fairy_ui/recall_marks.h"

#include <cmath>
#include <cstdio>

using namespace FairyTapes::Ui;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

void test_a_mark_shows_only_where_the_value_moved() {
  CHECK(kRecallThreshold == 0.02);                                 // 2 % of the travel, as The Stripper (spec 2026-10-15)
  CHECK(!recallMarkVisible(0.50, 0.50, true));                    // unchanged
  CHECK(!recallMarkVisible(0.50, 0.505, true));                   // a hair away: not worth a mark
  CHECK(recallMarkVisible(0.50, 0.60, true) && recallMarkVisible(0.60, 0.50, true));   // moved: both directions
  CHECK(recallMarkVisible(0.0, 1.0, true));
  CHECK(!recallMarkVisible(0.20, 0.90, false));                   // no marks yet (nothing was loaded or marked)
  CHECK(!recallMarkVisible(std::nan(""), 0.5, true) && !recallMarkVisible(0.5, std::nan(""), true));
  CHECK(recallMarkVisible(0.5, 0.5 + kRecallThreshold * 1.01, true));
  CHECK(!recallMarkVisible(0.5, 0.5 + kRecallThreshold * 0.99, true));
}

void test_the_mark_sits_on_the_scale_at_the_recalled_value() {
  for (double R : {19.0, 22.0}) {
    const double cx = 100, cy = 200;
    for (double v : {0.0, 0.25, 0.5, 0.75, 1.0}) {
      const auto pts = recallMarkStroke(cx, cy, R, v, 4242);
      CHECK(pts.size() >= 3);
      // the stroke crosses the ring of scale dots: it starts inside it and ends outside, along the radius of the value
      const double a = (225.0 - 270.0 * v) * 3.14159265358979323846 / 180.0, dx = std::cos(a), dy = -std::sin(a);
      double rMin = 1e9, rMax = 0;
      for (const auto& p : pts) {
        const double r = std::hypot(p.x - cx, p.y - cy);
        rMin = std::min(rMin, r);
        rMax = std::max(rMax, r);
        CHECK(std::isfinite(p.x) && std::isfinite(p.y));
        const double along = (p.x - cx) * dx + (p.y - cy) * dy, across = std::fabs((p.x - cx) * dy - (p.y - cy) * dx);
        CHECK(along > 0 && across < 3.5);   // close to the radius line (a pen is not a ruler)
      }
      CHECK(rMin < R + 9 && rMax > R + 9);   // crosses the dots at R + 9
      CHECK(rMax < R + 20);
    }
  }
}

void test_marks_are_hand_made_but_stable() {
  const auto a = recallMarkStroke(100, 200, 19, 0.3, 1), b = recallMarkStroke(100, 200, 19, 0.3, 1), c = recallMarkStroke(100, 200, 19, 0.3, 2);
  bool same = a.size() == b.size(), differs = false;
  for (std::size_t i = 0; same && i < a.size(); ++i) same = a[i].x == b[i].x && a[i].y == b[i].y;
  for (std::size_t i = 0; i < a.size() && i < c.size(); ++i) differs |= a[i].x != c[i].x || a[i].y != c[i].y;
  CHECK(same && differs);
  // one seed per knob, from the instance seed and the parameter id (The Stripper's formula)
  CHECK(recallMarkSeed(7, 3) == (7u ^ static_cast<std::uint32_t>(3u * 2654435761u)));
  CHECK(recallMarkSeed(7, 3) != recallMarkSeed(7, 4));
}

void test_mode_index_is_sanitised() {
  CHECK(recallModeFromIndex(0) == RecallMode::Auto && recallModeFromIndex(1) == RecallMode::Manual);
  CHECK(recallModeFromIndex(2) == RecallMode::Auto && recallModeFromIndex(-1) == RecallMode::Auto);   // unknown: Auto
  CHECK(recallModeIndex(RecallMode::Manual) == 1 && recallModeIndex(RecallMode::Auto) == 0);
}

void test_values_are_sanitised() {
  CHECK(sanitizeRecallValue(0.25, 0.5) == 0.25);
  CHECK(sanitizeRecallValue(-3.0, 0.5) == 0.0 && sanitizeRecallValue(7.0, 0.5) == 1.0);
  CHECK(sanitizeRecallValue(std::nan(""), 0.5) == 0.5 && sanitizeRecallValue(INFINITY, 0.4) == 0.4);
  CHECK(sanitizeRecallValue(std::nan(""), std::nan("")) == 0.0);   // even a bad fallback gives a value in 0..1
  RecallMarks<4> m;
  m.valid = true;
  m.values = {std::nan(""), -1.0, 2.0, 0.3};
  const double loaded[4] = {0.6, 0.6, 0.6, 0.6};
  m.sanitize(loaded);
  CHECK(m.values[0] == 0.6 && m.values[1] == 0.0 && m.values[2] == 1.0 && m.values[3] == 0.3);
}

void test_a_fresh_instance_has_no_marks() {
  RecallMarks<3> m;
  CHECK(!m.valid);
  double out = -1;
  CHECK(!m.visible(0, 0.9) && !m.target(0, 0.9, out) && out == -1);
  CHECK(m.value(0) == 0.0 && m.value(99) == 0.0);
}

void test_project_load_auto_takes_the_loaded_values() {
  RecallMarks<3> m;   // whatever was saved...
  m.valid = true;
  m.values = {0.1, 0.1, 0.1};
  const double loaded[3] = {0.2, 0.5, 0.9};
  m.projectLoaded(RecallMode::Auto, loaded);   // ...Auto: the marks are the values just loaded
  CHECK(m.valid && m.values[0] == 0.2 && m.values[1] == 0.5 && m.values[2] == 0.9);
  CHECK(!m.visible(1, 0.5));                   // nothing moved yet: no mark shows
  CHECK(m.visible(1, 0.7));
  RecallMarks<3> none;                         // an older state without marks: Auto marks the loaded values all the same
  none.projectLoaded(RecallMode::Auto, loaded);
  CHECK(none.valid && none.values[2] == 0.9);
}

void test_project_load_manual_keeps_the_saved_marks() {
  const double loaded[3] = {0.2, 0.5, 0.9};
  RecallMarks<3> m;
  m.valid = true;
  m.values = {0.1, std::nan(""), 4.0};
  m.projectLoaded(RecallMode::Manual, loaded);
  CHECK(m.valid && m.values[0] == 0.1 && m.values[1] == 0.5 && m.values[2] == 1.0);   // sanitised, a bad one = loaded value
  RecallMarks<3> none;                         // Manual and never marked: no marks
  none.projectLoaded(RecallMode::Manual, loaded);
  CHECK(!none.valid);
}

void test_mark_now_takes_the_current_values() {
  RecallMarks<3> m;
  const double cur[3] = {0.3, std::nan(""), 0.7};
  m.markNow(cur);
  CHECK(m.valid && m.values[0] == 0.3 && m.values[1] == 0.0 && m.values[2] == 0.7);
}

void test_alt_double_click_target() {
  RecallMarks<2> m;
  const double cur[2] = {0.4, 0.4};
  m.markNow(cur);
  double out = -1;
  CHECK(!m.target(0, 0.41, out) && out == -1);   // no mark showing: the plain default (the knob's own behaviour)
  CHECK(m.target(0, 0.8, out) && out == 0.4);    // back to the mark
  CHECK(!m.target(5, 0.8, out));                 // not a stored parameter
}
} // namespace

int main() {
  test_a_mark_shows_only_where_the_value_moved();
  test_the_mark_sits_on_the_scale_at_the_recalled_value();
  test_marks_are_hand_made_but_stable();
  test_mode_index_is_sanitised();
  test_values_are_sanitised();
  test_a_fresh_instance_has_no_marks();
  test_project_load_auto_takes_the_loaded_values();
  test_project_load_manual_keeps_the_saved_marks();
  test_mark_now_takes_the_current_values();
  test_alt_double_click_target();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("test_recall_marks: ok");
  return 0;
}
