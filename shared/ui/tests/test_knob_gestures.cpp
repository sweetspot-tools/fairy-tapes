/** Fairy Tapes · shared UI — knob gestures (double click, mouse wheel) that do not need a window (no drawing). */
#include "fairy_ui/controls.h"
#include "fairy_ui/knob_math.h"
#include "fairy_ui/rack_controls.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/vstguiinit.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"

#ifdef _WIN32
#define NOMINMAX
#include <objbase.h>
// The Windows headers define these as macros; this test uses near() and `small` as names.
#undef near
#undef far
#undef small
#endif

#include <cmath>
#include <cstdio>
#include <string>

using namespace FairyTapes::Ui;
using namespace VSTGUI;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

bool near(float a, float b) { return std::fabs(a - b) < 1e-6f; }

AnalogKnob* makeKnob() {
  auto* k = new AnalogKnob(CRect(0, 0, 64, 88), nullptr, 1, "GAIN");
  k->setDefaultValue(0.5f);
  k->setValueNormalized(0.9f);
  return k;
}

void test_double_click_goes_to_default() {
  auto k = owned(makeKnob());
  CPoint p(32, 30);
  k->onMouseDown(p, CButtonState(kLButton | kDoubleClick));
  CHECK(near(k->getValue(), 0.5f));
}

void test_alt_double_click_goes_to_target() {
  auto k = owned(makeKnob());
  k->altDoubleClickTarget = [](float& v) { v = 0.2f; return true; };
  CPoint p(32, 30);
  k->onMouseDown(p, CButtonState(kLButton | kDoubleClick));   // no modifier: still the default
  CHECK(near(k->getValue(), 0.5f));
  k->setValueNormalized(0.9f);
  k->onMouseDown(p, CButtonState(kLButton | kDoubleClick | kAlt));
  CHECK(near(k->getValue(), 0.2f));
  k->setValueNormalized(0.9f);
  k->onMouseDown(p, CButtonState(kLButton | kDoubleClick | kControl));   // Ctrl/Cmd works too
  CHECK(near(k->getValue(), 0.2f));
}

void test_alt_double_click_without_target_falls_back_to_default() {
  auto k = owned(makeKnob());
  CPoint p(32, 30);
  k->onMouseDown(p, CButtonState(kLButton | kDoubleClick | kAlt));   // hook not set
  CHECK(near(k->getValue(), 0.5f));
  k->setValueNormalized(0.9f);
  k->altDoubleClickTarget = [](float&) { return false; };            // hook declines (nothing recalled)
  k->onMouseDown(p, CButtonState(kLButton | kDoubleClick | kAlt));
  CHECK(near(k->getValue(), 0.5f));
}
// A cycling selector steps to the next value at each click and wraps; its LED is lit away from the default value.
void test_cycle_steps_and_wraps() {
  auto c = owned(new RackCycle(CRect(0, 0, 24, 36), nullptr, 1, 3));
  c->setDefaultValue(static_cast<float>(normFromChoiceIndex(0, 3)));
  c->setValueNormalized(static_cast<float>(normFromChoiceIndex(0, 3)));
  CHECK(c->selectedIndex() == 0 && !c->ledLit());
  CPoint p(12, 11);
  c->onMouseDown(p, CButtonState(kLButton));
  CHECK(c->selectedIndex() == 1 && c->ledLit());
  c->onMouseDown(p, CButtonState(kLButton));
  c->onMouseDown(p, CButtonState(kLButton));
  CHECK(c->selectedIndex() == 0 && !c->ledLit());   // wrapped back to the default
  c->onMouseDown(p, CButtonState(kRButton));          // only the left button steps
  CHECK(c->selectedIndex() == 0);
}

// Centre offset: the default reproduces the old numbers; a custom one moves center(), valueArea() and the click areas.
void test_default_center_offset_is_unchanged() {
  auto k = owned(new RackKnob(CRect(10, 20, 74, 108), nullptr, 1, 28));
  CHECK(k->centerOffsetY() == AnalogKnob::kCenterOffsetY && AnalogKnob::kCenterOffsetY == 30);
  const CPoint c = k->center();
  CHECK(near(static_cast<float>(c.x), 42.f) && near(static_cast<float>(c.y), 50.f));
  const CRect va = k->valueArea();
  const double baseline = Rack::valueBaseline(50.0, 28);
  CHECK(near(static_cast<float>(va.left), 8.f) && near(static_cast<float>(va.right), 76.f));
  CHECK(near(static_cast<float>(va.top), static_cast<float>(baseline - 12)) && near(static_cast<float>(va.bottom), static_cast<float>(baseline + 5)));
}

void test_custom_center_offset_moves_everything() {
  auto k = owned(new RackKnob(CRect(10, 20, 86, 116), nullptr, 1, 34));
  k->setCenterOffsetY(38);
  CHECK(k->centerOffsetY() == 38);
  const CPoint c = k->center();
  CHECK(near(static_cast<float>(c.x), 48.f) && near(static_cast<float>(c.y), 58.f));
  const CRect va = k->valueArea();
  const double baseline = Rack::valueBaseline(58.0, 34);
  CHECK(near(static_cast<float>(va.top), static_cast<float>(baseline - 12)) && near(static_cast<float>(va.bottom), static_cast<float>(baseline + 5)));
  CHECK(va.pointInside(CPoint(c.x, baseline - 5)) && !va.pointInside(CPoint(c.x, c.y)));

  int clicks = 0;
  k->onValueClick = [&] { ++clicks; };
  CPoint onValue(c.x, baseline - 5), onCap(c.x, c.y), oldArea(c.x, Rack::valueBaseline(50.0, 34) - 5);
  k->onMouseDown(onValue, CButtonState(kLButton));
  CHECK(clicks == 1);
  k->onMouseDown(oldArea, CButtonState(kLButton));   // where the value area would be with the default offset
  CHECK(clicks == 1);
  k->onMouseDown(onCap, CButtonState(kLButton));       // the cap centre starts a drag, not a value click
  CHECK(clicks == 1);
  k->onMouseUp(onCap, CButtonState(kLButton));
}

void test_plain_analog_knob_center_offset() {
  auto k = owned(new AnalogKnob(CRect(0, 0, 64, 88), nullptr, 1, "GAIN"));
  CHECK(near(static_cast<float>(k->center().y), 30.f));
  k->setCenterOffsetY(36);
  CHECK(near(static_cast<float>(k->center().y), 36.f) && near(static_cast<float>(k->center().x), 32.f));
}

// Draws the knob into an offscreen bitmap of 120 x 120 and returns it.
SharedPointer<CBitmap> snapKnob(RackKnob* k) {
  auto ctx = COffscreenContext::create(CPoint(120, 120), 1.0);
  if (!ctx) return nullptr;
  ctx->beginDraw();
  ctx->setFillColor(CColor(10, 20, 30, 255));
  ctx->drawRect(CRect(0, 0, 120, 120), kDrawFilled);
  k->draw(ctx);
  ctx->endDraw();
  return SharedPointer<CBitmap>(ctx->getBitmap());
}

// draw() puts the cap at center(): a knob with offset 38 in a view 8 px higher draws the same cap, pixel for pixel, as the
// default-offset knob whose cap centre is at the same absolute point; and the cap really is at that point.
void test_draw_follows_center_offset() {
  auto a = owned(new RackKnob(CRect(10, 10, 86, 106), nullptr, 1, 34));        // centre (48, 40) with the default 30
  auto b = owned(new RackKnob(CRect(10, 2, 86, 98), nullptr, 1, 34));          // centre (48, 40) with 38
  b->setCenterOffsetY(38);
  CHECK(near(static_cast<float>(a->center().y), static_cast<float>(b->center().y)));
  auto ia = snapKnob(a), ib = snapKnob(b);
  CHECK(ia && ib);
  if (!ia || !ib) return;
  auto pa = owned(CBitmapPixelAccess::create(ia)), pb = owned(CBitmapPixelAccess::create(ib));
  CHECK(pa && pb);
  if (!pa || !pb) return;
  int diff = 0, capPixels = 0;
  for (uint32_t y = 0; y < 120; ++y)
    for (uint32_t x = 0; x < 120; ++x) {
      pa->setPosition(x, y); pb->setPosition(x, y);
      CColor ca, cb;
      pa->getColor(ca); pb->getColor(cb);
      if (ca != cb) ++diff;
      if (ca != CColor(10, 20, 30, 255)) ++capPixels;
    }
  CHECK(diff == 0);
  CHECK(capPixels > 3000);   // something was drawn: a cap of radius 34 is about 3600 px
  // the centre pixel is cap, the pixel just outside the skirt (37) above it is background
  CColor c, o;
  pb->setPosition(48, 40); pb->getColor(c);
  pb->setPosition(48, 40 - 40); pb->getColor(o);
  CHECK(c != CColor(10, 20, 30, 255) && o == CColor(10, 20, 30, 255));
}

// ---- Mouse wheel ----------------------------------------------------------------------------------------------------

// Records every gesture call of a control, in order: 'b' beginEdit, 'v' valueChanged, 'e' endEdit.
struct GestureLog : IControlListener {
  std::string calls;
  void valueChanged(CControl*) override { calls += 'v'; }
  void controlBeginEdit(CControl*) override { calls += 'b'; }
  void controlEndEdit(CControl*) override { calls += 'e'; }
};

AnalogKnob* makeWheelKnob(IControlListener* listener, float value) {
  auto* k = new AnalogKnob(CRect(0, 0, 64, 88), listener, 1, "GAIN");
  k->setDefaultValue(0.5f);
  k->setValueNormalized(value);
  return k;
}

MouseWheelEvent wheel(double dy, double dx = 0, Modifiers mods = {}, uint32_t flags = 0) {
  MouseWheelEvent e;
  e.mousePosition = CPoint(32, 30);
  e.deltaY = dy;
  e.deltaX = dx;
  e.modifiers = mods;
  e.flags = flags;
  return e;
}

// One notch up / down moves a continuous knob by kWheelStep, as one complete edit gesture, and consumes the event.
void test_wheel_continuous_step_and_gesture() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 0.5f));
  auto up = wheel(1);
  k->onMouseWheelEvent(up);
  CHECK(up.consumed);
  CHECK(near(k->getValue(), static_cast<float>(0.5 + kWheelStep)));
  CHECK(log.calls == "bve");
  auto down = wheel(-2);
  k->onMouseWheelEvent(down);
  CHECK(down.consumed);
  CHECK(near(k->getValue(), static_cast<float>(0.5 - kWheelStep)));
  CHECK(log.calls == "bvebve");
  CHECK(!k->isEditing());
}

// Shift = fine, as the drag (kFineDragFactor); a trackpad's fractional delta moves by its fraction of a notch.
void test_wheel_fine_and_fractional() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 0.5f));
  Modifiers shift;
  shift.add(ModifierKey::Shift);
  auto fine = wheel(1, 0, shift);
  k->onMouseWheelEvent(fine);
  CHECK(fine.consumed);
  CHECK(near(k->getValue(), static_cast<float>(0.5 + kWheelStep * kFineDragFactor)));
  // macOS turns Shift + wheel into a horizontal scroll: the horizontal delta counts then, with the same sign
  auto macShift = wheel(0, 1, shift);
  k->onMouseWheelEvent(macShift);
  CHECK(macShift.consumed);
  CHECK(near(k->getValue(), static_cast<float>(0.5 + 2 * kWheelStep * kFineDragFactor)));
  k->setValueNormalized(0.5f);
  auto precise = wheel(0.3, 0, {}, MouseWheelEvent::PreciseDeltas);
  k->onMouseWheelEvent(precise);
  CHECK(near(k->getValue(), static_cast<float>(0.5 + 0.3 * kWheelStep)));
}

// A horizontal scroll without Shift is not for the knob (a trackpad swipe sideways): untouched, not consumed.
void test_wheel_horizontal_ignored() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 0.5f));
  auto side = wheel(0, 1);
  k->onMouseWheelEvent(side);
  CHECK(!side.consumed);
  CHECK(near(k->getValue(), 0.5f) && log.calls.empty());
  auto nan = wheel(std::nan(""));
  k->onMouseWheelEvent(nan);
  CHECK(!nan.consumed && near(k->getValue(), 0.5f) && log.calls.empty());
}

// The frame already undoes the "natural scrolling" inversion (the deltas follow the fingers): the knob, as VSTGUI's CKnob,
// does not flip them again.
void test_wheel_inverted_flag_not_flipped_again() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 0.5f));
  auto e = wheel(1, 0, {}, MouseWheelEvent::DirectionInvertedFromDevice | MouseWheelEvent::PreciseDeltas);
  k->onMouseWheelEvent(e);
  CHECK(near(k->getValue(), static_cast<float>(0.5 + kWheelStep)));
}

// At an end of the range the event is still the knob's (the panel does not scroll), but no empty gesture reaches the host.
void test_wheel_at_end_consumed_without_gesture() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 1.f));
  auto up = wheel(1);
  k->onMouseWheelEvent(up);
  CHECK(up.consumed);
  CHECK(near(k->getValue(), 1.f) && log.calls.empty());
  auto down = wheel(-1);
  k->onMouseWheelEvent(down);
  CHECK(near(k->getValue(), static_cast<float>(1.0 - kWheelStep)) && log.calls == "bve");
}

// A stepped knob moves one step per notch, Shift or not; fractional deltas add up to whole steps (no value between steps);
// turning back drops what had added up the other way.
void test_wheel_stepped_one_step_per_notch() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 0.5f));
  k->setStepCount(5);   // 0, .25, .5, .75, 1
  CHECK(k->stepCount() == 5);
  auto up = wheel(1);
  k->onMouseWheelEvent(up);
  CHECK(up.consumed && near(k->getValue(), 0.75f) && log.calls == "bve");
  Modifiers shift;
  shift.add(ModifierKey::Shift);
  auto fine = wheel(-1, 0, shift);
  k->onMouseWheelEvent(fine);
  CHECK(near(k->getValue(), 0.5f));
  log.calls.clear();
  for (int i = 0; i < 2; ++i) {
    auto bit = wheel(0.4, 0, {}, MouseWheelEvent::PreciseDeltas);
    k->onMouseWheelEvent(bit);
    CHECK(bit.consumed);
    CHECK(near(k->getValue(), 0.5f));
  }
  CHECK(log.calls.empty());
  auto third = wheel(0.4, 0, {}, MouseWheelEvent::PreciseDeltas);
  k->onMouseWheelEvent(third);
  CHECK(near(k->getValue(), 0.75f) && log.calls == "bve");
  // .2 left over upwards; turning back starts from zero: -0.6 does not step, a further -0.6 does
  auto back1 = wheel(-0.6, 0, {}, MouseWheelEvent::PreciseDeltas);
  k->onMouseWheelEvent(back1);
  CHECK(near(k->getValue(), 0.75f));
  auto back2 = wheel(-0.6, 0, {}, MouseWheelEvent::PreciseDeltas);
  k->onMouseWheelEvent(back2);
  CHECK(near(k->getValue(), 0.5f));
  // a big flick moves several steps at once and stops at the end
  auto flick = wheel(7);
  k->onMouseWheelEvent(flick);
  CHECK(near(k->getValue(), 1.f));
  // off the grid (an automation ramp): from the step it shows
  k->setValueNormalized(0.55f);
  auto from = wheel(1);
  k->onMouseWheelEvent(from);
  CHECK(near(k->getValue(), 0.75f));
  k->setStepCount(0);   // continuous again
  CHECK(k->stepCount() == 0);
  auto cont = wheel(1);
  k->onMouseWheelEvent(cont);
  CHECK(near(k->getValue(), static_cast<float>(0.75 + kWheelStep)));
}

// Dimmed knobs stay operable (as the drag); hidden or mouse-disabled ones and a knob being dragged ignore the wheel and
// leave the event to others.
void test_wheel_dimmed_hidden_disabled_dragging() {
  GestureLog log;
  auto k = owned(makeWheelKnob(&log, 0.5f));
  k->setDimmed(true);
  auto dimmed = wheel(1);
  k->onMouseWheelEvent(dimmed);
  CHECK(dimmed.consumed && near(k->getValue(), static_cast<float>(0.5 + kWheelStep)));
  k->setDimmed(false);
  k->setValueNormalized(0.5f);
  log.calls.clear();

  k->setVisible(false);
  auto hidden = wheel(1);
  k->onMouseWheelEvent(hidden);
  CHECK(!hidden.consumed && near(k->getValue(), 0.5f));
  k->setVisible(true);

  k->setMouseEnabled(false);
  auto locked = wheel(1);
  k->onMouseWheelEvent(locked);
  CHECK(!locked.consumed && near(k->getValue(), 0.5f));
  k->setMouseEnabled(true);
  CHECK(log.calls.empty());

  CPoint p(32, 30);
  k->onMouseDown(p, CButtonState(kLButton));   // a drag starts: its gesture is open
  CHECK(log.calls == "b");
  auto during = wheel(1);
  k->onMouseWheelEvent(during);
  CHECK(!during.consumed && near(k->getValue(), 0.5f) && log.calls == "b");
  k->onMouseUp(p, CButtonState(kLButton));
  CHECK(log.calls == "be");
}

// Through a container, as the frame sends it: the knob under the pointer gets it; a locked knob lets it go by.
void test_wheel_through_container() {
  GestureLog log;
  auto root = makeOwned<CViewContainer>(CRect(0, 0, 200, 100));
  auto* a = new AnalogKnob(CRect(0, 0, 64, 88), &log, 1, "A");
  auto* b = new AnalogKnob(CRect(100, 0, 164, 88), &log, 2, "B");
  a->setValueNormalized(0.5f);
  b->setValueNormalized(0.5f);
  root->addView(a);
  root->addView(b);
  MouseWheelEvent e = wheel(1);
  e.mousePosition = CPoint(132, 30);
  root->dispatchEvent(e);
  CHECK(e.consumed && near(a->getValue(), 0.5f) && near(b->getValue(), static_cast<float>(0.5 + kWheelStep)));
  b->setMouseEnabled(false);
  MouseWheelEvent f = wheel(1);
  f.mousePosition = CPoint(132, 30);
  root->dispatchEvent(f);
  CHECK(!f.consumed && near(b->getValue(), static_cast<float>(0.5 + kWheelStep)));
}

// While a text field has the focus (a typed value, a tape's writing) the wheel leaves the knobs alone: the field would
// otherwise confirm a value older than the knob's.
// A text field without the platform's edit box (there is no window here): it takes and loses the focus quietly.
struct QuietTextEdit : CTextEdit {
  QuietTextEdit(const CRect& r) : CTextEdit(r, nullptr, 9, "1.0") {}
  void takeFocus() override {}
  void looseFocus() override {}
};

void test_wheel_ignored_while_text_field_has_focus() {
  GestureLog log;
  // A frame that was never opened attaches nothing: the views are attached by hand, as opening the window would.
  auto frame = makeOwned<CFrame>(CRect(0, 0, 200, 100), nullptr);
  auto* holder = new CViewContainer(CRect(0, 0, 200, 100));
  auto* k = new AnalogKnob(CRect(0, 0, 64, 88), &log, 1, "A");
  k->setValueNormalized(0.5f);
  auto* edit = new QuietTextEdit(CRect(100, 0, 180, 20));
  holder->addView(k);
  holder->addView(edit);
  frame->addView(holder);
  holder->attached(frame);
  frame->onActivate(true);
  frame->setFocusView(edit);
  CHECK(k->getFrame() == frame && frame->getFocusView() == edit);
  auto e = wheel(1);
  k->onMouseWheelEvent(e);
  CHECK(!e.consumed && near(k->getValue(), 0.5f) && log.calls.empty());
  frame->setFocusView(nullptr);
  auto f = wheel(1);
  k->onMouseWheelEvent(f);
  CHECK(f.consumed && near(k->getValue(), static_cast<float>(0.5 + kWheelStep)));
  holder->removed(frame);
  frame->removeAll(true);
}

// The buttons and selectors keep ignoring the wheel.
void test_wheel_not_on_buttons() {
  GestureLog log;
  auto t = owned(new ToggleButton(CRect(0, 0, 40, 20), &log, 1, "ON"));
  auto e = wheel(1);
  t->onMouseWheelEvent(e);
  CHECK(!e.consumed && near(t->getValue(), 0.f));
  auto c = owned(new RackCycle(CRect(0, 0, 24, 36), &log, 2, 3));
  auto f = wheel(1);
  f.mousePosition = CPoint(12, 11);
  c->onMouseWheelEvent(f);
  CHECK(!f.consumed && c->selectedIndex() == 0 && log.calls.empty());
}

// The faces of a lit choice: Rack::kLitFaceHeight (20) unless the plug-in asks for another height; the pitch is the view's
// (one cell per row), so a 14 px face centred in a 16 px cell. A bad height keeps the default. Clicks still pick by cell.
void test_lit_choice_face_height() {
  auto def = owned(new RackLitChoice(CRect(10, 0, 54, 80), nullptr, 1, {"A", "B", "C", "D", "E"}, 1, 44));
  CHECK(def->faceRect(0).getHeight() == Rack::kLitFaceHeight && def->faceRect(0).getWidth() == 44);
  CHECK(def->faceRect(1).getCenter().y == 24 && def->faceRect(0).left == 10);
  auto small = owned(new RackLitChoice(CRect(10, 0, 54, 80), nullptr, 1, {"A", "B", "C", "D", "E"}, 1, 44, nullptr, 14));
  for (int i = 0; i < 5; ++i) {
    CHECK(small->faceRect(i).getHeight() == 14 && small->faceRect(i).getWidth() == 44);
    CHECK(small->faceRect(i).getCenter().y == 8 + 16 * i);
  }
  auto bad = owned(new RackLitChoice(CRect(0, 0, 44, 80), nullptr, 1, {"A", "B"}, 1, 44, nullptr, std::nan("")));
  CHECK(bad->faceRect(0).getHeight() == Rack::kLitFaceHeight);
  auto tiny = owned(new RackLitChoice(CRect(0, 0, 44, 80), nullptr, 1, {"A", "B"}, 1, 44, nullptr, 2));
  CHECK(tiny->faceRect(0).getHeight() == Rack::kLitFaceHeight);
  CPoint p(30, 8 + 16 * 3);
  small->onMouseDown(p, CButtonState(kLButton));
  CHECK(small->selectedIndex() == 3);
}

void test_center_offset_ignores_non_finite() {
  auto k = owned(new RackKnob(CRect(0, 0, 76, 96), nullptr, 1, 34));
  k->setCenterOffsetY(38);
  k->setCenterOffsetY(std::nan(""));
  CHECK(k->centerOffsetY() == 38);
  k->setCenterOffsetY(HUGE_VAL);
  CHECK(k->centerOffsetY() == 38);
}
} // namespace

int main() {
#ifdef _WIN32
  CoInitialize(nullptr);   // VSTGUI's bitmaps need COM (WIC): a host has it, a frame would call OleInitialize
#endif
  VSTGUI::init(nullptr);   // platform factory, for the offscreen drawing test
  test_cycle_steps_and_wraps();
  test_lit_choice_face_height();
  test_default_center_offset_is_unchanged();
  test_custom_center_offset_moves_everything();
  test_plain_analog_knob_center_offset();
  test_draw_follows_center_offset();
  test_center_offset_ignores_non_finite();
  std::puts("knob gesture tests");
  test_double_click_goes_to_default();
  test_alt_double_click_goes_to_target();
  test_alt_double_click_without_target_falls_back_to_default();
  test_wheel_continuous_step_and_gesture();
  test_wheel_fine_and_fractional();
  test_wheel_horizontal_ignored();
  test_wheel_inverted_flag_not_flipped_again();
  test_wheel_at_end_consumed_without_gesture();
  test_wheel_stepped_one_step_per_notch();
  test_wheel_dimmed_hidden_disabled_dragging();
  test_wheel_through_container();
  test_wheel_ignored_while_text_field_has_focus();
  test_wheel_not_on_buttons();
  // As a plug-in's module exit does: left to static destructors, Windows releases VSTGUI's bitmap cache after it is gone.
  VSTGUI::exit();
  if (g_failed) { std::fprintf(stderr, "FAILED (%d)\n", g_failed); return 1; }
  std::puts("All knob gesture tests passed");
  return 0;
}
