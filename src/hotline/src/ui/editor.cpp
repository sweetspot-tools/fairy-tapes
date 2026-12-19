// Hotline GUI: the plugin editor. Layout from the approved rack preview (docs/mockups/hotline_rack.html, ui/layout.h).
#include "ui/editor.h"

#include "controller.h"
#include "state.h"
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/decor.h"
#include "ui/devices_tab.h"
#include "ui/panel_view.h"
#include "ui/prefs.h"
#include "ui/screw_angles.h"
#include "ui/tape_view.h"
#include "ui/tapes.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/common_prefs.h"
#include "fairy_ui/draw_util.h"
#include "fairy_ui/limited_text_edit.h"
#include "fairy_ui/meters.h"
#include "fairy_ui/rack_controls.h"
#include "fairy_ui/recall_marks.h"
#include "fairy_ui/recall_marks_view.h"
#include "fairy_ui/sanitize.h"
#include "fairy_ui/screw_view.h"
#include "fairy_ui/silkscreen_view.h"
#include "fairy_ui/tape_draw.h"
#include "fairy_ui/wear_view.h"

#include "base/source/updatehandler.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cviewcontainer.h"

#if SMTG_OS_LINUX
#include "public.sdk/source/vst/vstgui_linux_runloop_support.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platform_x11.h"
#include "vstgui/lib/platform/platformfactory.h"
#endif

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace FairyTapes::Hotline::Ui {

using namespace VSTGUI;
using FairyTapes::Ui::BackContent;
using FairyTapes::Ui::BackView;
using FairyTapes::Ui::ClipLed;
using FairyTapes::Ui::LimitedTextEdit;
using FairyTapes::Ui::MeterBar;
using FairyTapes::Ui::MeterKind;
using FairyTapes::Ui::NormalizedControl;
using FairyTapes::Ui::RackKnob;
using FairyTapes::Ui::RackLed;
using FairyTapes::Ui::RackLitChoice;
using FairyTapes::Ui::RackToggle;
using FairyTapes::Ui::RecallKnob;
using FairyTapes::Ui::RecallMarksView;
using FairyTapes::Ui::ScrewView;
using FairyTapes::Ui::SilkscreenView;
using FairyTapes::Ui::TextLink;
using FairyTapes::Ui::WearLevel;
using FairyTapes::Ui::WearMark;
using FairyTapes::Ui::WearView;
using Steinberg::Vst::ParamID;

namespace {

static_assert(kNumParams <= 32, "pending_ holds one bit per persistent parameter");
static_assert(kMaxTapeTexts == kNumTapeSlots, "one stored tape text per tape slot");
static_assert(kNumScrews == static_cast<int>(sizeof(kScrewPos) / sizeof(kScrewPos[0])), "one stored angle per screw");
static_assert(Editor::kNumScrewViews == kNumScrews, "one view per stored screw angle");

constexpr uint32_t kTimerMs = 30;
constexpr double kTimerSeconds = kTimerMs / 1000.0;
constexpr CColor kFrameBackground(0x16, 0x16, 0x17);
constexpr uint32_t kBackWearSalt = 0x77u;   // the back's wear: another pattern from the same seed (as The Stripper)
constexpr int32_t kTapeEditTag = 9000;   // + slot; outside the parameter ids
constexpr CCoord kTapeEditMinWidth = 120, kTapeEditHeight = 24;

constexpr uint32_t bit(ParamID id) { return 1u << id; }

CRect toCRect(const Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }

double controllerNorm(Steinberg::Vst::EditController* ctl, ParamID id, double fallback) {
  return FairyTapes::Ui::sanitizeNorm(ctl->getParamNormalized(id), fallback);
}

bool sameRecall(const RecallMarks& a, const RecallMarks& b) { return a.valid == b.valid && a.values == b.values; }

// The knobs of the layout, where their scales are: the recall marks view draws on them.
std::vector<RecallKnob> recallKnobs() {
  std::vector<RecallKnob> out;
  for (const ControlSpec& c : kControls)
    if (c.kind == Kind::Knob) out.push_back({static_cast<int>(c.id), knobCentreX(c), knobCentreY(c), c.capRadius});
  return out;
}

// This plug-in's own preferences file (SIZE); empty when the folder is unknown or the environment cannot be read.
std::filesystem::path userPrefsFile() {
  try {
    return prefsPath();
  } catch (...) {
    return {};
  }
}

// The suite's common preferences file (Common.prefs); empty when the folder is unknown.
std::filesystem::path userCommonFile() {
  try {
    return FairyTapes::Ui::commonPrefsPath();
  } catch (...) {
    return {};
  }
}

// The back's rows that show a common preference.
constexpr int kCommonKeys[] = {kSetWear, kSetNotes, kSetTapeFont, kSetValuesFont, kSetRecallMode};

} // namespace

Editor::Editor(Steinberg::Vst::EditController* controller)
: VSTGUIEditor(controller), owner_(dynamic_cast<Controller*>(controller)) {
  const PixelSize px = windowSize();
  setRect(Steinberg::ViewRect(0, 0, px.width, px.height));
  // Parameter dependents need the global update handler (VST3Editor creates it the same way).
  Steinberg::UpdateHandler::instance();
  // The tape fonts' outlines are data files in the bundle's Resources (not in the binary): read them once, before any
  // writing is laid out; without them the writing falls back to the system font.
  FairyTapes::Ui::loadBundledTapeFonts();
  loadAppearance(userPrefsFile());   // SIZE, so the host's first getSize is the window it will open
  loadCommon();
}

Editor::~Editor() {
  if (frame) close();
  unwatchParameters();
}

Steinberg::tresult PLUGIN_API Editor::isPlatformTypeSupported(Steinberg::FIDString type) {
#if SMTG_OS_LINUX
  // X11 embedding only: a Wayland surface would need host-provided Wayland interfaces.
  if (type && std::strcmp(type, Steinberg::kPlatformTypeWaylandSurfaceID) == 0) return Steinberg::kInvalidArgument;
#endif
  return VSTGUIEditor::isPlatformTypeSupported(type);
}

Steinberg::tresult PLUGIN_API Editor::checkSizeConstraint(Steinberg::ViewRect* rect) {
  if (!rect) return Steinberg::kInvalidArgument;
  const PixelSize px = windowSize();
  rect->right = rect->left + px.width;
  rect->bottom = rect->top + px.height;
  return Steinberg::kResultTrue;
}

Steinberg::tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) {
#if SMTG_OS_MACOS
  (void)factor;  // Cocoa backing scale handles Retina; VST3Editor keeps 1 there as well
  return Steinberg::kResultFalse;
#else
  const double s = sanitizeContentScale(factor);
  if (s == scale_) return Steinberg::kResultTrue;
  applyWindowSize(s, size_);   // a host that refuses leaves the window as it is
  return Steinberg::kResultTrue;
#endif
}

bool Editor::applyWindowSize(double scale, EditorSize size) {
  const double previousScale = scale_, previousZoom = FairyTapes::Ui::frameZoom(scale_, size_);
  const EditorSize previousSize = size_;
  const Steinberg::ViewRect previous = rect;
  scale_ = scale;   // the host may ask for the size (checkSizeConstraint, getSize) while it answers: these are the new ones
  size_ = size;
  const PixelSize px = windowSize();
  Steinberg::ViewRect r(rect.left, rect.top, rect.left + px.width, rect.top + px.height);
  setRect(r);   // getSize reports the scaled size even before the view is attached
  if (frame) frame->setZoom(FairyTapes::Ui::frameZoom(scale_, size_));   // views keep their logical coordinates
  const bool changed = r.right != previous.right || r.bottom != previous.bottom;
  if (changed && root_ && plugFrame && plugFrame->resizeView(this, &r) != Steinberg::kResultOk) {
    // The host keeps its window: so do we (size, zoom and what getSize reports), and the caller keeps its preference.
    scale_ = previousScale;
    size_ = previousSize;
    setRect(previous);
    if (frame) frame->setZoom(previousZoom);
    return false;
  }
  return true;   // shown: the host answers with onSize
}

void Editor::setSize(EditorSize size) {
  prefs_.size = size;
  if (back_) back_->setSelected(kSetSize, selectedFor(kSetSize, common_, prefs_));
  if (size != size_) applyWindowSize(scale_, size);   // refused: the window stays; the preference applies at the next open
}

void Editor::loadAppearance(const std::filesystem::path& file, bool withSize) {
  Prefs p;
  try {
    if (!file.empty()) p = loadPrefs(file);
  } catch (...) {
    p = Prefs{};
  }
  const EditorSize sizeChoice = prefs_.size;
  prefsFile_ = file;
  prefs_ = p;
  if (!withSize) prefs_.size = sizeChoice;   // SIZE stays as this editor has it (a choice the host refused included)
  if (withSize) applyWindowSize(scale_, p.size);
  if (back_) back_->setSelected(kSetSize, selectedFor(kSetSize, common_, prefs_));
}

void Editor::loadCommon() {
  commonFile_ = userCommonFile();
  commonWatcher_ = FairyTapes::Ui::CommonPrefsWatcher(commonFile_);
  // The watcher looks at the file first and the migrated read comes after: a change made by another plug-in in between
  // is in what is shown, and the timer's next poll sees the migration's own write (or any later change) and applies it.
  // Polling after the read would take that in-between change into the watcher without ever showing it.
  commonWatcher_.poll();
  applyCommon(FairyTapes::Ui::loadCommonPrefsMigrated(commonFile_));   // never throws: defaults on any problem
  commonTicks_ = 0;
}

void Editor::pollCommon() {
  if (commonWatcher_.poll()) applyCommon(commonWatcher_.prefs());
}

void Editor::applyCommon(const FairyTapes::Ui::CommonPrefs& c) {
  common_ = c;
  setWearLevel(c.wear);   // each setter does nothing when the value is the one shown
  if (c.tapeFont != tapeFont_) setTapeFont(c.tapeFont);
  setHandwrittenValues(c.handwrittenValues);
  applyNotesLayer();
  if (back_)
    for (int key : kCommonKeys) back_->setSelected(key, selectedFor(key, common_, prefs_));
}

void Editor::reloadAppearanceOnOpen() {
  loadAppearance(userPrefsFile(), false);
  loadCommon();
}

bool PLUGIN_API Editor::open(void* parent, const PlatformType& platformType) {
  if (frame) return false;

  IPlatformFrameConfig* config = nullptr;
#if SMTG_OS_LINUX
  // VSTGUI's X11 frame needs the host run loop (from the factory host context or the plug frame).
  X11::FrameConfig x11Config;
  auto* linuxFactory = getPlatformFactory().asLinuxFactory();
  if (!linuxFactory) return false;
  if (!linuxFactory->getRunLoop()) Steinberg::Linux::setupVSTGUIRunloop(plugFrame);
  x11Config.runLoop = linuxFactory->getRunLoop();
  if (!x11Config.runLoop) return false;
  config = &x11Config;
#endif

  // The common preferences again (missing or bad file: defaults; SIZE stays as made), seed, screws and tape texts from the
  // decor.
  reloadAppearanceOnOpen();
  refreshDecor();

  frame = new CFrame(CRect(0, 0, kWidth, kHeight), this);
  frame->setBackgroundColor(kFrameBackground);
  createSides(frame);
  const double zoom = FairyTapes::Ui::frameZoom(scale_, size_);
  if (zoom != 1.0) frame->setZoom(zoom);  // VSTGUIEditor::attached then reports the scaled size
  if (!frame->open(parent, platformType, config)) {
    close();
    return false;
  }
  watchParameters();
  timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, kTimerMs, true);
  return true;
}

void PLUGIN_API Editor::close() {
  // Timer first: nothing may touch the views once they start going away.
  if (timer_) {
    timer_->stop();
    timer_ = nullptr;
  }
  unwatchParameters();
  closeTapeEdit(true);   // what was typed is kept, as when the field loses the focus
  flip_.reset();         // a running turn: its view goes away with the frame's
  if (frame) {
    // Removing the views closes any open knob gesture (controlEndEdit -> endEdit).
    frame->removeAll(true);
    if (frame->getNbReference() == 1)
      frame->close();
    else
      frame->forget();
    frame = nullptr;
  }
  resetViewPointers();
}

void Editor::resetViewPointers() {
  controls_.fill(nullptr);
  bars_.fill(nullptr);
  clips_.fill(nullptr);
  silk_ = nullptr;
  wear_ = nullptr;
  recallView_ = nullptr;
  root_ = nullptr;
  tapes_.clear();
  screws_.fill(nullptr);
  backScrews_.fill(nullptr);
  tapeEdit_ = nullptr;
  tapeEditSlot_ = -1;
  front_ = nullptr;
  back_ = nullptr;
  backLink_ = nullptr;
}

const std::vector<WearMark>& Editor::wearMarks(uint32_t seed, WearLevel level) {
  if (!marksValid_ || seed != marksSeed_ || level != marksLevel_) {
    marks_ = panelWear(seed, level);
    marksSeed_ = seed;
    marksLevel_ = level;
    marksValid_ = true;
  }
  return marks_;
}

void Editor::refreshDecor() {
  if (!owner_) return;
  const uint32_t rev = owner_->decorRevision();
  if (decorKnown_ && rev == decorRevision_) return;
  const Decor d = owner_->decor();   // generates the seed if the controller has none yet
  decorRevision_ = owner_->decorRevision();
  decorKnown_ = true;
  const bool textsChanged = d.tapeTexts != tapeTexts_;
  tapeTexts_ = d.tapeTexts;
  if (!sameRecall(d.recall, recall_)) {   // a project load, MARK NOW, undo
    recall_ = d.recall;
    updateRecallMarks();
  }
  for (int i = 0; i < kNumScrewViews; ++i) screwAngles_[static_cast<std::size_t>(i)] = d.screwAngles[i];
  if (d.seed != 0 && d.seed != seed_) {
    seed_ = d.seed;
    applyWear();   // new marks, control wear and tapes (with the new texts)
  } else if (textsChanged) {
    refreshTapeTexts();
  }
  placeScrews();   // new seed or rotations (state recall, undo)
}

void Editor::setWearLevel(WearLevel level) {
  if (level == wearLevel_) return;
  wearLevel_ = level;
  applyWear();
}

void Editor::applyWear() {
  if (wear_) wear_->setMarks(wearMarks(seed_, wearLevel_));
  applyBackWear();
  applyControlWear();
  rebuildTapes();
  if (silk_ && handwrittenValues_) silk_->invalid();   // the handwriting varies with the seed
}

void Editor::applyBackWear() {
  if (back_) back_->setWear(FairyTapes::Ui::generateWear(seed_ ^ kBackWearSalt, wearLevel_, kWidth, kHeight));
}

// Caps and button faces: a per-control seed from the instance seed, the same amount as the panel (Off/Light/Heavy).
void Editor::applyControlWear() {
  if (recallView_) recallView_->setSeed(seed_);   // the wobble of the pen follows the instance
  const double amount = FairyTapes::Ui::wearAmount(wearLevel_);
  for (const ControlSpec& spec : kControls) {
    NormalizedControl* control = controls_[spec.id];
    if (!control) continue;
    const uint32_t cseed = controlWearSeed(seed_, spec.id);
    if (auto* k = dynamic_cast<RackKnob*>(control)) k->setWear(cseed, amount);
    else if (auto* t = dynamic_cast<RackToggle*>(control)) t->setWear(cseed, amount);
    else if (auto* c = dynamic_cast<RackLitChoice*>(control)) c->setWear(cseed, amount);
    control->invalid();
  }
}

void Editor::setTapeFont(FairyTapes::Ui::TapeFontId font) {
  tapeFont_ = font;
  for (TapeView* t : tapes_) t->setFont(font);
  if (silk_ && handwrittenValues_) silk_->invalid();
}

void Editor::setHandwrittenValues(bool on) {
  if (on == handwrittenValues_) return;
  handwrittenValues_ = on;
  if (silk_) silk_->invalid();
}

void Editor::rebuildTapes() {
  if (!root_) return;
  closeTapeEdit(true);
  for (TapeView* t : tapes_) root_->removeView(t, true);
  tapes_.clear();
  const WearLayout layout =
      layoutFromSeed(seed_, wearLevel_, Rect{0.f, 0.f, static_cast<float>(kWidth), static_cast<float>(kHeight)});
  CView* firstControl = controls_[kControls[0].id];
  for (const TapePlacement& p : layout.tapes) {
    auto* view = new TapeView(p, tapeFont_, seed_);
    view->setText(p.slot < static_cast<int>(tapeTexts_.size()) ? tapeTexts_[static_cast<std::size_t>(p.slot)] : std::string());
    view->onClick = [this](TapeView* t) { editTape(t); };
    // above the wear, below the screws and the controls
    if (CView* above = screws_[0] ? static_cast<CView*>(screws_[0]) : firstControl) root_->addView(view, above);
    else root_->addView(view);
    tapes_.push_back(view);
  }
}

void Editor::refreshTapeTexts() {
  for (TapeView* t : tapes_) {
    const int slot = t->slot();
    t->setText(slot < static_cast<int>(tapeTexts_.size()) ? tapeTexts_[static_cast<std::size_t>(slot)] : std::string());
  }
}

// A click on a tape: a text field over it with what is written; Enter or leaving it confirms, Escape cancels.
void Editor::editTape(TapeView* tape) {
  if (!frame || !tape || tapeEdit_) return;
  CRect box = tape->tapeRect();
  const CPoint c = box.getCenter();
  const CCoord w = std::max(box.getWidth() + 8, kTapeEditMinWidth);
  box = CRect(c.x - w / 2, c.y - kTapeEditHeight / 2, c.x + w / 2, c.y + kTapeEditHeight / 2);
  if (box.left < 0) box.offset(-box.left, 0);   // stays in the window
  if (box.right > kWidth) box.offset(kWidth - box.right, 0);
  // The field stops at the tape's limit while typing (what is confirmed is sanitised again by withTapeText).
  tapeEdit_ = new LimitedTextEdit(box, this, kTapeEditTag + tape->slot(), tape->text().c_str(),
                                  FairyTapes::Ui::kTapeTextMaxChars);
  tapeEditSlot_ = tape->slot();
  tapeEdit_->setFont(makeOwned<CFontDesc>("Arial", 13, kBoldFace));
  tapeEdit_->setFontColor(CColor(0x2b, 0x26, 0x20));
  tapeEdit_->setBackColor(CColor(0xd9, 0xcf, 0xa6));
  tapeEdit_->setFrameColor(CColor(0x8f, 0x85, 0x60));
  tapeEdit_->setHoriAlign(kCenterText);
  frame->addView(tapeEdit_);
  frame->setFocusView(tapeEdit_);   // starts the editing
}

void Editor::commitTapeText(int slot, const std::string& typed) {
  if (!owner_) return;
  const Decor d = withTapeText(owner_->decor(), slot, typed);
  tapeTexts_ = d.tapeTexts;
  owner_->editDecor(d);
  decorRevision_ = owner_->decorRevision();
  refreshTapeTexts();
}

void Editor::closeTapeEdit(bool confirm) {
  if (!tapeEdit_) return;
  auto* edit = static_cast<LimitedTextEdit*>(tapeEdit_);
  if (frame && frame->getFocusView() == tapeEdit_) {
    if (!confirm) edit->cancel();
    frame->setFocusView(nullptr);   // the field reports what was typed (valueChanged) unless cancelled
  }
  if (frame) frame->removeView(tapeEdit_, true);
  tapeEdit_ = nullptr;
  tapeEditSlot_ = -1;
}

void Editor::placeScrews() {
  if (!root_) return;
  const auto specs = screwSpecs(seed_);
  CView* firstControl = controls_[kControls[0].id];
  for (int i = 0; i < kNumScrewViews; ++i) {
    const auto k = static_cast<std::size_t>(i);
    const double shown = shownScrewAngle(specs[k].initialAngle, screwAngles_[k]);
    if (ScrewView* v = screws_[k]) {
      if (v->spec().cross != specs[k].cross || v->spec().missing != specs[k].missing ||
          v->spec().initialAngle != specs[k].initialAngle)
        v->setScrew(specs[k], shown);   // another seed: another screw
      else
        v->setAngle(shown);   // left alone while the user is turning it
      continue;
    }
    auto* view = new ScrewView(specs[k], shown);
    view->onTurned = [this, i](double angle) { screwTurned(i, angle); };
    if (firstControl) root_->addView(view, firstControl);   // over the wear and the tapes, below the controls
    else root_->addView(view);
    screws_[k] = view;
  }
  // The same four screws on the back (over its wear and contents; the corners are free of text).
  if (!back_) return;
  for (int i = 0; i < kNumScrewViews; ++i) {
    const auto k = static_cast<std::size_t>(i);
    const double shown = shownScrewAngle(specs[k].initialAngle, screwAngles_[k]);
    if (ScrewView* v = backScrews_[k]) {
      if (v->spec().cross != specs[k].cross || v->spec().missing != specs[k].missing ||
          v->spec().initialAngle != specs[k].initialAngle)
        v->setScrew(specs[k], shown);
      else
        v->setAngle(shown);
      continue;
    }
    auto* view = new ScrewView(specs[k], shown);
    view->onTurned = [this, i](double angle) { screwTurned(i, angle); };
    back_->addView(view);
    backScrews_[k] = view;
  }
}

// The end of a drag: the rotation from the seeded angle goes to the instance decor (one edit, one dirty mark).
void Editor::screwTurned(int index, double shownDeg) {
  if (!owner_ || index < 0 || index >= kNumScrews || !screws_[static_cast<std::size_t>(index)]) return;
  const float user = userScrewAngle(shownDeg, screws_[static_cast<std::size_t>(index)]->spec().initialAngle);
  const Decor d = withScrewAngle(owner_->decor(), index, user);
  screwAngles_[static_cast<std::size_t>(index)] = d.screwAngles[index];
  owner_->editDecor(d);
  decorRevision_ = owner_->decorRevision();
  placeScrews();   // the same screw on the other side follows
}

void Editor::createViews(CViewContainer* parent) {
  auto* ctl = getController();
  const CRect all(0, 0, kWidth, kHeight);

  // 1-2: panel, grain, boxes and fixed texts. 3: silkscreen. 4: wear and paper tapes. 5: screws. 6: the controls and
  // displays.
  root_ = parent;
  parent->addView(new PanelView(all, &skin_));
  silk_ = new SilkscreenView(all, silkscreenItems());
  // The yellow values in the tape font (VALUES FONT); false leaves the plain text of the silkscreen.
  silk_->setValueDrawer([this](CDrawContext* ctx, const FairyTapes::Ui::PrintText& t, const CPoint& origin, std::size_t item) {
    if (!handwrittenValues_ || !silk_) return false;
    using FairyTapes::Ui::TapeAlign;
    const int id = silk_->model().item(item).id;
    const TapeAlign align = t.align == FairyTapes::Ui::TextAlign::Left    ? TapeAlign::Left
                            : t.align == FairyTapes::Ui::TextAlign::Right ? TapeAlign::Right
                                                                          : TapeAlign::Center;
    FairyTapes::Ui::drawTapeText(ctx, tapeFont_, t.text, CPoint(origin.x + t.x, origin.y + t.y),
                                 FairyTapes::Ui::normalizedFontSize(tapeFont_, FairyTapes::Ui::kSilkValueSize),
                                 FairyTapes::Ui::kAmber, seed_ + static_cast<uint32_t>(id) * 131u, 0.5, align);
    return true;
  });
  parent->addView(silk_);
  wear_ = new WearView(all, wearMarks(seed_, wearLevel_));
  parent->addView(wear_);
  recallView_ = new RecallMarksView(all, recallKnobs(), seed_);   // the pen marks: over the wear, below tapes and controls
  parent->addView(recallView_);
  applyNotesLayer();
  placeScrews();    // appended: the controls come after
  rebuildTapes();   // inserted before the screws

  for (const ControlSpec& spec : kControls) {
    const CRect rect = toCRect(viewRect(spec));
    const auto tag = static_cast<int32_t>(spec.id);
    NormalizedControl* control = nullptr;
    switch (spec.kind) {
    case Kind::Knob:
      {
        auto* knob = new RackKnob(rect, this, tag, spec.capRadius, &skin_);
        knob->setCenterOffsetY(knobCentreOffsetY(spec.capRadius));   // the big cap's view is taller above its centre
        const ParamID id = spec.id;
        knob->altDoubleClickTarget = [this, id](float& value) {   // Alt/Ctrl + double click: back to the mark, if it shows
          double target = 0.0;
          if (!recall_.target(id, currentNorm(id), target)) return false;   // no mark showing: the plain double click
          value = static_cast<float>(target);
          return true;
        };
        control = knob;
      }
      break;
    case Kind::Toggle:
      control = new RackToggle(rect, this, tag, spec.led == Led::Yellow ? RackLed::Yellow : RackLed::Red, false, &skin_);
      break;
    case Kind::Choice: {
      std::vector<std::string> names(spec.choices, spec.choices + spec.choiceCount);
      control = new RackLitChoice(rect, this, tag, std::move(names), spec.columns, spec.faceWidth, &skin_);
      break;
    }
    }
    if (auto* p = ctl->getParameterObject(spec.id))
      control->setDefaultValue(static_cast<float>(p->getInfo().defaultNormalizedValue));
    parent->addView(control);
    controls_[spec.id] = control;
  }

  for (int i = 0; i < kMeterRowCount; ++i) {
    bars_[i] = new MeterBar(toCRect(meterBarRect(kMeterRows[i])), MeterKind::Level, kMeterLeds,
                            FairyTapes::Ui::MeterScale{kMeterMinDb, kMeterMaxDb});
    parent->addView(bars_[i]);
  }
  for (int i = 0; i < kClipCount; ++i) {
    clips_[i] = new ClipLed(toCRect(clipRect(kClips[i])), kClips[i].label);
    clips_[i]->onClick = [this] { clearClips(); };
    parent->addView(clips_[i]);
  }

  applyControlWear();   // caps and faces of the instance

  // The way to the back of the panel: a small text at the right of the header (DESIGN_SYSTEM.md, one link only).
  const FairyTapes::Ui::BackBox link = FairyTapes::Ui::frontBackLinkBox();
  backLink_ = new TextLink(CRect(link.x, link.y, link.x + link.w, link.y + link.h), "BACK  \xE2\x86\x92");
  backLink_->onClick = [this] { startFlip(true); };
  parent->addView(backLink_);
  updateRecallMarks();
}

// ---- The back of the panel ------------------------------------------------------------------------------------------
void Editor::createSides(CViewContainer* host) {
  // The two sides of the panel: the front (controls) and the back (settings, devices, routing, credits), turned by flip_.
  front_ = new CViewContainer(CRect(0, 0, kWidth, kHeight));
  front_->setBackgroundColor(kFrameBackground);
  createViews(front_);
  host->addView(front_);
  buildBack(host);
  flip_ = FairyTapes::Ui::PanelFlip(host, front_, back_, FairyTapes::Ui::frameZoom(scale_, size_));   // snapshots at the window's zoom
}

void Editor::buildBack(CViewContainer* host) {
  if (!host) return;
  BackContent content = backContent(common_, prefs_);
  for (auto& item : content.items) {
    if (item.kind == FairyTapes::Ui::BackItemKind::Button) {
      if (item.key == kSetMarkNow) item.onPress = [this] { markRecallNow(); };
      continue;
    }
    const int key = item.key;
    item.onChange = [this, key](int index) { changeSetting(key, index); };
  }
  BackView::Callbacks cb;
  cb.back = [this] { startFlip(false); };
  cb.tabChanged = [this](int tab) { backTab_ = tab; };
  back_ = new BackView(CRect(0, 0, kWidth, kHeight), &skin_, std::move(content), std::move(cb), backTab_, kBackLayout);
  back_->setCustomDrawer(kDevicesTab, drawDevicesTab);
  back_->setVisible(false);
  host->addView(back_);
  applyBackWear();
  placeScrews();   // the back's screws
}

// Turns the panel. A text field open on a tape is closed first, keeping what was typed.
void Editor::startFlip(bool toBack) {
  closeTapeEdit(true);
  flip_.start(toBack);
}

// WEAR, NOTES LAYER, TAPE FONT, VALUES FONT and RECALL MARKS: stored in the suite's Common.prefs, SIZE in this plug-in's own
// file. A failed write is ignored: the choice still applies to this editor.
void Editor::changeSetting(int key, int index) {
  FairyTapes::Ui::CommonPrefs c = common_;
  Prefs p = prefs_;
  if (!applySetting(key, index, c, p)) return;
  if (key == kSetSize) {
    prefs_ = p;
    try {
      savePrefs(prefsFile_, prefs_);
    } catch (...) {
    }
    setSize(p.size);   // only the SIZE choice asks the host for a window (a refused one is not asked again)
    return;
  }
  bool written = false;
  try {
    // Only the key of this row is written, over the file as it is now: what another plug-in changed since the last poll
    // stays.
    written = FairyTapes::Ui::updateCommonPrefs(commonFile_, [key, index](FairyTapes::Ui::CommonPrefs& x) {
      Prefs ownPrefs;
      applySetting(key, index, x, ownPrefs);
    });
  } catch (...) {
  }
  if (written) {
    // Shows the file as written, with what another plug-in changed since the last poll, and keeps the watcher in
    // step so the next poll does not apply it again. The read is forced (reset, then poll): a write of the same
    // size whose date does not move (coarse timestamps, a lagging clock on a share) would look unchanged.
    commonWatcher_.reset();
    commonWatcher_.poll();
    applyCommon(commonWatcher_.prefs());
  } else {
    applyCommon(c);
  }
}

// ---- Recall marks (shared fairy_ui/recall_marks.h; The Stripper's rules) --------------------------------------------
double Editor::currentNorm(ParamID id) const {
  auto* ctl = getController();
  const auto* p = ctl->getParameterObject(id);
  return controllerNorm(ctl, id, p ? p->getInfo().defaultNormalizedValue : 0.0);
}

// MARK NOW: the marks are the current values, kept in the instance decor (saved with the project, sent to the processor).
void Editor::markRecallNow() {
  double cur[kNumParams];
  for (ParamID id = 0; id < kNumParams; ++id) cur[id] = currentNorm(id);
  recall_.markNow(cur);
  if (owner_) {
    Decor d = owner_->decor();
    d.recall = recall_;
    owner_->editDecor(d);
    decorRevision_ = owner_->decorRevision();
  }
  updateRecallMarks();
}

// The pen marks: the current value of every knob against its mark.
void Editor::updateRecallMarks() {
  if (!recallView_) return;
  recallView_->setMarksExist(recall_.valid);
  for (const RecallKnob& k : recallView_->knobs()) {
    const auto id = static_cast<ParamID>(k.id);
    recallView_->setValues(k.id, currentNorm(id), recall_.value(id));
  }
}

// NOTES LAYER (a common preference): the recall marks are the notes layer of Hotline.
void Editor::applyNotesLayer() {
  if (recallView_ && recallView_->isVisible() != common_.notesShown) recallView_->setVisible(common_.notesShown);
}

// One click clears the three clip LEDs: the hidden writable parameter goes to the processor, which clears the flags and
// answers with 0.
void Editor::clearClips() {
  auto* ctl = getController();
  ctl->setParamNormalized(kClipClear, 1.0);
  ctl->beginEdit(kClipClear);
  ctl->performEdit(kClipClear, 1.0);
  ctl->endEdit(kClipClear);
}

void Editor::watchParameters() {
  auto* ctl = getController();
  for (ParamID id = 0; id < kNumParams; ++id) {
    if (auto* p = ctl->getParameterObject(id)) {
      watched_[id] = p;  // keeps the Parameter alive until removeDependent
      p->addDependent(this);
    }
  }
  pending_.store(0);
  for (ParamID id = 0; id < kNumParams; ++id) syncFromController(id);
}

void Editor::unwatchParameters() {
  for (auto& p : watched_) {
    if (p) {
      p->removeDependent(this);
      p = nullptr;
    }
  }
  pending_.store(0);
}

void PLUGIN_API Editor::update(Steinberg::FUnknown* changedUnknown, Steinberg::int32 message) {
  if (message != IDependent::kChanged) return;
  if (auto* p = Steinberg::FCast<Steinberg::Vst::Parameter>(changedUnknown)) {
    const ParamID id = p->getInfo().id;
    if (id < kNumParams) pending_.fetch_or(bit(id));
  }
}

void Editor::onTimer() {
  flip_.tick();   // the turn of the panel, if one is running
  const uint32_t changed = pending_.exchange(0);
  for (ParamID id = 0; id < kNumParams; ++id)
    if (changed & bit(id)) syncFromController(id);
  refreshDecor();
  if (++commonTicks_ >= kCommonPollTicks) {   // about once a second: another instance or plug-in may have changed it
    commonTicks_ = 0;
    pollCommon();
  }
  if (tapeEdit_ && frame && frame->getFocusView() != tapeEdit_) closeTapeEdit(false);   // the field is done
  updateDisplays();
}

// Display values (neutral until the host forwards the processor's output): LEVEL rows and clip LEDs.
void Editor::updateDisplays() {
  auto* ctl = getController();
  for (int i = 0; i < kMeterRowCount; ++i)
    if (bars_[i]) bars_[i]->setLevel(controllerNorm(ctl, kMeterRows[i].id, 0.0), kTimerSeconds);
  for (int i = 0; i < kClipCount; ++i)
    if (clips_[i]) clips_[i]->setLit(controllerNorm(ctl, kClips[i].id, 0.0) >= 0.5);
}

void Editor::syncFromController(ParamID id) {
  auto* ctl = getController();
  const auto* p = ctl->getParameterObject(id);
  const double v = controllerNorm(ctl, id, p ? p->getInfo().defaultNormalizedValue : 0.0);
  if (auto* control = controls_[id]) {
    control->setValueNormalized(static_cast<float>(v));
    control->invalid();
  }
  applySideEffects(id, v);
}

void Editor::applySideEffects(ParamID id, double norm) {
  const ControlSpec* spec = controlOf(id);
  if (silk_ && spec && spec->kind == Kind::Knob) silk_->setValueText(static_cast<int>(id), panelValueText(id, norm));
  if (recallView_ && spec && spec->kind == Kind::Knob) recallView_->setValues(static_cast<int>(id), norm, recall_.value(id));
  if (id == kBypass || id == kCharacterIn) {
    if (id == kBypass) state_.bypass = norm >= 0.5;
    else state_.characterIn = norm >= 0.5;
    refreshDimming();
  }
}

void Editor::refreshDimming() {
  for (const ControlSpec& c : kControls) {
    const bool dimmed = controlDimmed(c, state_);
    if (auto* control = controls_[c.id]) control->setDimmed(dimmed);
    if (silk_) silk_->setDimmed(static_cast<int>(c.id), dimmed);
  }
  for (int i = 0; i < kMeterRowCount; ++i)
    if (bars_[i]) bars_[i]->setDimmed(meterDimmed(kMeterRows[i], state_));
  for (int i = 0; i < kClipCount; ++i)
    if (clips_[i]) clips_[i]->setDimmed(clipDimmed(kClips[i], state_));
}

void Editor::valueChanged(CControl* control) {
  if (control == tapeEdit_) {   // the writing on a tape: confirmed unless Escape was pressed
    if (!static_cast<LimitedTextEdit*>(tapeEdit_)->cancelled()) commitTapeText(tapeEditSlot_, tapeEdit_->getText().getString());
    return;
  }
  const auto id = static_cast<ParamID>(control->getTag());
  if (id >= kNumParams) return;
  auto* ctl = getController();
  const double v = FairyTapes::Ui::sanitizeNorm(control->getValueNormalized(), control->getDefaultValue());
  ctl->setParamNormalized(id, v);
  ctl->performEdit(id, v);
  applySideEffects(id, v);
}

void Editor::controlBeginEdit(CControl* control) {
  const auto id = static_cast<ParamID>(control->getTag());
  if (id < kNumParams) getController()->beginEdit(id);
}

void Editor::controlEndEdit(CControl* control) {
  const auto id = static_cast<ParamID>(control->getTag());
  if (id < kNumParams) getController()->endEdit(id);
}

} // namespace FairyTapes::Hotline::Ui
