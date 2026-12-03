/** Fairy Tapes · shared UI — the recall marks view without a window: which knobs show a mark, click-through (no drawing). */
#include "fairy_ui/recall_marks_view.h"

#include "vstgui/lib/crect.h"

#include <cmath>
#include <cstdio>

using namespace FairyTapes::Ui;
using namespace VSTGUI;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

std::vector<RecallKnob> knobs() { return {{2, 84, 352, 19}, {8, 891, 176, 22}}; }

void test_lets_clicks_through_and_knows_its_knobs() {
  auto* v = new RecallMarksView(CRect(0, 0, 1000, 470), knobs(), 7);
  CHECK(!v->getMouseEnabled());
  CHECK(v->knobs().size() == 2 && v->knobs()[1].capRadius == 22);
  CHECK(!v->markShown(2) && !v->markShown(8) && !v->markShown(99));   // nothing until marks exist and a knob moves
  v->forget();
}

void test_a_mark_shows_where_a_knob_moved_away() {
  auto* v = new RecallMarksView(CRect(0, 0, 1000, 470), knobs(), 7);
  v->setValues(2, 0.8, 0.3);
  CHECK(!v->markShown(2));          // no marks yet (nothing loaded or marked)
  v->setMarksExist(true);
  CHECK(v->markShown(2) && !v->markShown(8));
  v->setValues(2, 0.305, 0.3);      // back within 2 %
  CHECK(!v->markShown(2));
  v->setValues(8, 0.0, 1.0);
  CHECK(v->markShown(8));
  v->setValues(99, 0.0, 1.0);       // not a knob of the view: ignored
  CHECK(!v->markShown(99));
  v->setValues(8, std::nan(""), 1.0);   // a bad value draws nothing
  CHECK(!v->markShown(8));
  v->forget();
}

void test_a_hidden_knob_has_no_mark() {
  auto* v = new RecallMarksView(CRect(0, 0, 1000, 470), knobs(), 7);
  v->setMarksExist(true);
  v->setValues(2, 0.9, 0.1);
  v->setKnobShown(2, false);        // e.g. TIME while SYNC shows the note values
  CHECK(!v->markShown(2));
  v->setKnobShown(2, true);
  CHECK(v->markShown(2));
  v->setSeed(9);                    // a new seed changes the wobble, not what shows
  CHECK(v->markShown(2));
  v->forget();
}
} // namespace

int main() {
  test_lets_clicks_through_and_knows_its_knobs();
  test_a_mark_shows_where_a_knob_moved_away();
  test_a_hidden_knob_has_no_mark();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("test_recall_marks_view: ok");
  return 0;
}
