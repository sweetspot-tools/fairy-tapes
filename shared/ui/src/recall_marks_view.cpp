// Fairy Tapes shared UI: the recall marks. A blue ballpoint pen across the ring of scale dots (The Stripper's look).
#include "fairy_ui/recall_marks_view.h"

#include "fairy_ui/recall_marks.h"

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"

namespace FairyTapes::Ui {

using namespace VSTGUI;

RecallMarksView::RecallMarksView(const CRect& size, std::vector<RecallKnob> knobs, std::uint32_t seed)
: CView(size), knobs_(std::move(knobs)), state_(knobs_.size()), seed_(seed) {
  setMouseEnabled(false);   // clicks go through
}

int RecallMarksView::indexOf(int id) const {
  for (std::size_t i = 0; i < knobs_.size(); ++i)
    if (knobs_[i].id == id) return static_cast<int>(i);
  return -1;
}

void RecallMarksView::setSeed(std::uint32_t seed) {
  if (seed_ == seed) return;
  seed_ = seed;
  invalid();
}

void RecallMarksView::setMarksExist(bool exist) {
  if (exist_ == exist) return;
  exist_ = exist;
  invalid();
}

void RecallMarksView::setValues(int id, double current, double recalled) {
  const int i = indexOf(id);
  if (i < 0) return;
  KnobState& s = state_[static_cast<std::size_t>(i)];
  if (s.current == current && s.recalled == recalled) return;
  s.current = current;
  s.recalled = recalled;
  invalid();
}

void RecallMarksView::setKnobShown(int id, bool shown) {
  const int i = indexOf(id);
  if (i < 0 || state_[static_cast<std::size_t>(i)].shown == shown) return;
  state_[static_cast<std::size_t>(i)].shown = shown;
  invalid();
}

bool RecallMarksView::markShown(int id) const {
  const int i = indexOf(id);
  if (i < 0) return false;
  const KnobState& s = state_[static_cast<std::size_t>(i)];
  return s.shown && recallMarkVisible(s.current, s.recalled, exist_);
}

void RecallMarksView::draw(CDrawContext* ctx) {
  ctx->saveGlobalState();
  ctx->setDrawMode(kAntiAliasing | kNonIntegralMode);
  const CPoint o = getViewSize().getTopLeft();
  ctx->setFrameColor(CColor(0x2a, 0x4f, 0xa8, 215));   // ballpoint blue
  ctx->setLineWidth(1.4);
  ctx->setLineStyle(CLineStyle(CLineStyle::kLineCapRound, CLineStyle::kLineJoinRound));
  for (std::size_t i = 0; i < knobs_.size(); ++i) {
    const RecallKnob& k = knobs_[i];
    if (!markShown(k.id)) continue;
    const auto pts = recallMarkStroke(o.x + k.cx, o.y + k.cy, k.capRadius, state_[i].recalled, recallMarkSeed(seed_, k.id));
    if (auto path = owned(ctx->createGraphicsPath())) {
      path->beginSubpath(CPoint(pts[0].x, pts[0].y));
      for (std::size_t p = 1; p < pts.size(); ++p) path->addLine(CPoint(pts[p].x, pts[p].y));
      ctx->drawGraphicsPath(path, CDrawContext::kPathStroked);
    }
  }
  ctx->restoreGlobalState();
  setDirty(false);
}

} // namespace FairyTapes::Ui
