/**
 * Fairy Tapes · Doggystyle — VSTGUI-side geometry tests without a window: the big BLEND knob (shared RackKnob with a centre
 * offset, R 30) and the Slap Ratio stack (shared RackLitChoice with 14 px faces at a 16 px pitch). Model: Hotline's
 * tests/test_ui.cpp.
 */
#include "ui/layout.h"

#include "fairy_ui/rack_controls.h"

#include "vstgui/lib/cframe.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace FairyTapes::Doggystyle;
using namespace VSTGUI;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%d]: %s\n", __LINE__, #expr); ++g_failed; } } while (0)

CRect toCRect(const Ui::Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }

FairyTapes::Ui::RackKnob* blendKnob() {
  const Ui::ControlSpec& spec = *Ui::controlOf(kBlend);
  auto* k = new FairyTapes::Ui::RackKnob(toCRect(Ui::viewRect(spec)), nullptr, kBlend, spec.capRadius, nullptr);
  k->setCenterOffsetY(Ui::knobCentreOffsetY(spec.capRadius));   // the same call as the editor's
  return k;
}

void test_blend_knob() {
  const Ui::ControlSpec& spec = *Ui::controlOf(kBlend);
  CHECK(Ui::isBigKnob(spec.capRadius) && spec.capRadius == Ui::kBlendRadius);
  auto* knob = blendKnob();
  const CRect view = knob->getViewSize();
  // center() and the cap centre of the layout (and of the silkscreen) are the same point: preview (440, 337)
  const CPoint c = knob->center();
  CHECK(std::fabs(c.x - 440.0) < 1e-6 && std::fabs(c.y - 337.0) < 1e-6);
  CHECK(std::fabs(c.y - view.top - Ui::knobCentreOffsetY(spec.capRadius)) < 1e-6);
  CHECK(std::fabs(c.y - Ui::knobCentreY(spec)) < 1e-6);
  CHECK(std::fabs(knob->centerOffsetY() - FairyTapes::Ui::AnalogKnob::kCenterOffsetY - Ui::kBigKnobExtra) < 1e-6);
  // the value area is printed under the name at the silkscreen's baseline for this centre
  const CRect va = knob->valueArea();
  const double baseline = FairyTapes::Ui::Rack::valueBaseline(c.y, spec.capRadius);
  CHECK(va.top < baseline && baseline < va.bottom);
  CHECK(va.pointInside(CPoint(c.x, baseline - 5)));
  CHECK(!va.pointInside(CPoint(c.x, c.y)));
  // clicks: a hit on the value area calls onValueClick; one at the cap centre does not
  int clicks = 0;
  knob->onValueClick = [&] { ++clicks; };
  CPoint onValue(c.x, baseline - 5), onCap(c.x, c.y);
  knob->onMouseDown(onValue, CButtonState(kLButton));
  CHECK(clicks == 1);
  CPoint oldArea(c.x, baseline - Ui::kBigKnobExtra - 11.9);   // in the unshifted base area, outside the true one
  CHECK(!va.pointInside(oldArea));
  knob->onMouseDown(oldArea, CButtonState(kLButton));
  CHECK(clicks == 1);
  knob->onMouseDown(onCap, CButtonState(kLButton));
  CHECK(clicks == 1);
  knob->forget();
}

// The five faces of the Slap Ratio: 44 x 14, centred on x 149 at y 296 + 16 i, the names on them.
void test_ratio_stack() {
  const Ui::ControlSpec& spec = *Ui::controlOf(kSlapRatio);
  CHECK(spec.kind == Ui::Kind::LitChoice && spec.choiceCount == kNumSlapRatios);
  std::vector<std::string> names(spec.choices, spec.choices + spec.choiceCount);
  auto* r = new FairyTapes::Ui::RackLitChoice(toCRect(Ui::viewRect(spec)), nullptr, kSlapRatio, names, spec.columns, spec.faceWidth,
                                              nullptr, spec.faceHeight);
  for (int i = 0; i < kNumSlapRatios; ++i) {
    const CRect f = r->faceRect(i);
    CHECK(std::fabs(f.getWidth() - 44) < 1e-9 && std::fabs(f.getHeight() - 14) < 1e-9);
    CHECK(std::fabs(f.getCenter().x - 149) < 1e-9 && std::fabs(f.getCenter().y - (296 + 16 * i)) < 1e-9);
  }
  // faces 2 px apart: a click between two faces still picks the cell it is in
  CPoint gap(149, r->faceRect(1).bottom + 0.5);
  r->onMouseDown(gap, CButtonState(kLButton));
  CHECK(r->selectedIndex() == 1);
  r->forget();
}
} // namespace

int main() {
  test_blend_knob();
  test_ratio_stack();
  std::printf(g_failed ? "doggystyle_ui_tests FAILED\n" : "doggystyle_ui_tests passed\n");
  return g_failed ? 1 : 0;
}
