// Doggystyle GUI: the paper-tape strip with the NAM model name. Tape colours, tilt and text room from the approved preview
// (docs/mockups/doggystyle_rack.html, ui/layout.h); torn ends and the writing as The Stripper's strip.
#include "ui/model_strip.h"

#include "messages.h"
#include "ui/layout.h"

#include "fairy_ui/tape_draw.h"

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cgraphicstransform.h"

namespace FairyTapes::Doggystyle::Ui {

using namespace VSTGUI;

namespace {

constexpr CColor kTape(0xd9, 0xcf, 0xa6, 0xe6);
constexpr CColor kTapeShadow(0, 0, 0, 120);
constexpr CColor kInk(0x2b, 0x26, 0x20);
constexpr CColor kErrorInk(0x9c, 0x24, 0x18);
constexpr float kDimmedAlpha = 0.35f;

// Slightly irregular torn ends: fixed offsets at 0, 7, 14, 21, 28 px of a 28 px tape (scaled to the height).
constexpr CPoint kEdgeJitterLeft[] = {{1.2, 0}, {-1.5, 7}, {1.6, 14}, {-1.0, 21}, {1.4, 28}};
constexpr CPoint kEdgeJitterRight[] = {{-1.4, 0}, {1.7, 7}, {-1.1, 14}, {1.5, 21}, {-1.6, 28}};

} // namespace

ModelStrip::ModelStrip(const CRect& size) : CView(size) {}

void ModelStrip::setModel(Kind kind, std::string text, std::string kept) {
  if (kind == Kind::NoModel || kind == Kind::Loading) text.clear();
  if (kind != Kind::Error) kept.clear();
  if (kind_ == kind && text_ == text && kept_ == kept) return;
  kind_ = kind;
  text_ = std::move(text);
  kept_ = std::move(kept);
  invalid();
}

std::string ModelStrip::shownText() const {
  switch (kind_) {
  case Kind::NoModel: return "No model";
  case Kind::Loading: return "Loading...";
  case Kind::Error: break;
  default: return text_;
  }
  if (kept_.empty()) return text_;
  // "<error> - <name> kept", the name cut by the measured width. The strip is narrow (98 px: "Path too long" alone takes
  // 84), so for a path that is too long a shorter wording follows when the name does not fit: "Too long - <name> kept",
  // then "<name> kept" (still in the error ink).
  const double em = FairyTapes::Ui::normalizedFontSize(font_, 13.0);
  const auto measure = [&](const std::string& s) { return FairyTapes::Ui::textWidth(font_, s, em); };
  const std::string wordings[] = {text_ + " - ", std::string("Too long - "), std::string()};
  for (std::size_t w = 0; w < (text_ == kPathTooLongError ? 3u : 1u); ++w) {
    const std::string head = wordings[w];
    const auto fits = [&](const std::string& name) { return measure(head + name + " kept"); };
    const std::string whole = head + kept_ + " kept";
    if (measure(whole) <= kModelStripMaxTextWidth) return whole;
    const std::string name = FairyTapes::Ui::truncateToWidth(
        kept_, kModelStripMaxTextWidth, [&](const std::string& n) { return fits(n); });
    if (name.size() > 3) return head + name + " kept";   // more than the bare ellipsis
  }
  return text_;
}

void ModelStrip::setFont(FairyTapes::Ui::TapeFontId font) {
  if (font_ == font) return;
  font_ = font;
  invalid();
}

void ModelStrip::setDimmed(bool dimmed) {
  if (dimmed_ == dimmed) return;
  dimmed_ = dimmed;
  invalid();
}

void ModelStrip::draw(CDrawContext* ctx) {
  const CRect r = getViewSize();
  const CCoord h = r.getHeight();
  ctx->saveGlobalState();
  ctx->setDrawMode(kAntiAliasing | kNonIntegralMode);
  if (dimmed_) ctx->setGlobalAlpha(kDimmedAlpha);

  // The tape and its text are drawn tilted together around the centre.
  CGraphicsTransform tilt;
  tilt.rotate(kModelStripAngleDeg, r.getCenter());
  CDrawContext::Transform transform(*ctx, tilt);

  if (auto tape = owned(ctx->createGraphicsPath())) {
    tape->beginSubpath(CPoint(r.left + kEdgeJitterLeft[0].x, r.top));
    tape->addLine(CPoint(r.right + kEdgeJitterRight[0].x, r.top));
    for (const CPoint& j : kEdgeJitterRight) tape->addLine(CPoint(r.right + j.x, r.top + j.y * h / 28));
    tape->addLine(CPoint(r.right, r.bottom));
    tape->addLine(CPoint(r.left, r.bottom));
    for (int i = 4; i >= 0; --i) tape->addLine(CPoint(r.left + kEdgeJitterLeft[i].x, r.top + kEdgeJitterLeft[i].y * h / 28));
    tape->closeSubpath();
    CGraphicsTransform shadowShift;
    shadowShift.translate(0.8, 1.8);
    ctx->setFillColor(kTapeShadow);
    ctx->drawGraphicsPath(tape, CDrawContext::kPathFilled, &shadowShift);
    ctx->setFillColor(kTape);
    ctx->drawGraphicsPath(tape, CDrawContext::kPathFilled);
  }

  // The writing: the tape font sized as the standard text, cut by its measured width (never by character count).
  const double em = FairyTapes::Ui::normalizedFontSize(font_, 13.0);
  const std::string text = FairyTapes::Ui::fitTapeText(font_, shownText(), em, kModelStripMaxTextWidth);
  FairyTapes::Ui::drawTapeText(ctx, font_, text, CPoint(r.left + kModelStripTextInset, r.top + h * 0.68), em,
                               kind_ == Kind::Error ? kErrorInk : kInk, 0x5eed, 1.0);
  ctx->restoreGlobalState();
  setDirty(false);
}

CMouseEventResult ModelStrip::onMouseDown(CPoint&, const CButtonState& buttons) {
  if (!buttons.isLeftButton() || !getMouseEnabled() || !onClick) return kMouseEventNotHandled;   // inert: NAM unavailable
  onClick();
  return kMouseEventHandled;
}

} // namespace FairyTapes::Doggystyle::Ui
