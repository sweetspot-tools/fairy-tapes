// Pillow Talk GUI: the plugin editor. Layout from the approved rack preview (docs/mockups/pillow_rack.html, ui/layout.h).
#include "ui/editor.h"

#include "controller.h"
#include "state.h"
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/duck_scope.h"
#include "ui/panel_view.h"
#include "ui/prefs.h"
#include "ui/screw_angles.h"
#include "ui/tape_view.h"
#include "ui/tapes.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/controls.h"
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
#include "public.sdk/source/vst/utility/stringconvert.h"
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

namespace FairyTapes::PillowTalk::Ui {

using namespace VSTGUI;
using FairyTapes::Ui::BackContent;
using FairyTapes::Ui::BackItemKind;
using FairyTapes::Ui::BackView;
using FairyTapes::Ui::ClipLed;
using FairyTapes::Ui::LimitedTextEdit;
using FairyTapes::Ui::MeterBar;
using FairyTapes::Ui::MeterKind;
using FairyTapes::Ui::NormalizedControl;
using FairyTapes::Ui::RackLitChoice;
using FairyTapes::Ui::RackKnob;
using FairyTapes::Ui::RackLed;
using FairyTapes::Ui::RackToggle;
using FairyTapes::Ui::RecallKnob;
using FairyTapes::Ui::RecallMarksView;
using FairyTapes::Ui::ScrewView;
using FairyTapes::Ui::SilkscreenView;
using FairyTapes::Ui::TapeAlign;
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
constexpr float kDimmedAlpha = 0.35f;   // DESIGN_SYSTEM.md: dimmed parts at 35 %
constexpr int32_t kTapeEditTag = 9000;   // + slot; outside the parameter ids
constexpr CCoord kTapeEditMinWidth = 120, kTapeEditHeight = 24;
constexpr uint32_t kBackWearSalt = 0x77u;   // the back's wear: another pattern from the same seed (as The Stripper)
constexpr double kPeakFallDbPerSecond = 20.0;   // fall of the held peak in dB/s of kMeterScale (MeterBar default)

// The behaviour the editor shows (RECALL MARKS is a common preference, not compared).
bool sameBehaviour(const Behaviour& a, const Behaviour& b) {
  return a.displayWindow == b.displayWindow && a.displayPeaks == b.displayPeaks && a.tempoFallbackBpm == b.tempoFallbackBpm;
}

bool sameRecall(const RecallMarks& a, const RecallMarks& b) { return a.valid == b.valid && a.values == b.values; }

// The knobs of the layout, where their scales are: the recall marks view draws on them.
std::vector<RecallKnob> recallKnobs() {
  std::vector<RecallKnob> out;
  for (const ControlSpec& c : kControls)
    if (c.kind == Kind::Knob) out.push_back({static_cast<int>(c.id), knobCentreX(c), knobCentreY(c), c.capRadius});
  return out;
}

CRect toCRect(const Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }

constexpr uint32_t bit(ParamID id) { return 1u << id; }

std::string paramString(Steinberg::Vst::EditController* ctl, ParamID id, double norm) {
  Steinberg::Vst::String128 s{};
  if (ctl->getParamStringByValue(id, norm, s) != Steinberg::kResultOk) return {};
  return Steinberg::Vst::StringConvert::convert(s);
}

double controllerNorm(Steinberg::Vst::EditController* ctl, ParamID id, double fallback) {
  return FairyTapes::Ui::sanitizeNorm(ctl->getParamNormalized(id), fallback);
}

// The user's preferences file; empty when the folder is unknown or the environment cannot be read.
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
  if (back_) back_->setSelected(kSetSize, selectedFor(kSetSize, common_, prefs_, behaviour_));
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
  if (back_) back_->setSelected(kSetSize, selectedFor(kSetSize, common_, prefs_, behaviour_));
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
    for (int key : kCommonKeys) back_->setSelected(key, selectedFor(key, common_, prefs_, behaviour_));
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

  // Appearance from the user preferences again (missing or bad file: defaults; SIZE stays as made), seed and behaviour
  // from the instance decor.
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
  scope_ = nullptr;
  silk_ = nullptr;
  wear_ = nullptr;
  recallView_ = nullptr;
  root_ = nullptr;
  tapes_.clear();
  screws_.fill(nullptr);
  tapeEdit_ = nullptr;
  tapeEditSlot_ = -1;
  front_ = nullptr;
  back_ = nullptr;
  backLink_ = nullptr;
}

const std::vector<WearMark>& Editor::wearMarks(uint32_t seed, WearLevel level) {
  if (!marksValid_ || seed != marksSeed_ || level != marksLevel_) {
    marks_ = FairyTapes::Ui::generateWear(seed, level, kWidth, kHeight);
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
  if (!sameBehaviour(d.behaviour, behaviour_)) applyBehaviour(d.behaviour);   // state recall, undo
  if (!sameRecall(d.recall, recall_)) {   // a project load, MARK NOW, undo
    recall_ = d.recall;
    updateRecallMarks();
  }
  for (int i = 0; i < kNumScrewViews; ++i) screwAngles_[static_cast<std::size_t>(i)] = d.screwAngles[i];
  if (d.seed != 0 && d.seed != seed_) {
    seed_ = d.seed;
    applyWear();   // new tapes, with the new texts
  } else if (textsChanged) {
    refreshTapeTexts();
  }
  placeScrews();   // new seed or rotations (state recall, undo, re-roll)
}

void Editor::setWearLevel(WearLevel level) {
  if (level == wearLevel_) return;
  wearLevel_ = level;
  applyWear();
}

// Wear of the controls (caps and faces), from a per-control seed; same level as the panel (as The Stripper).
void Editor::applyControlWear() {
  const double amount = FairyTapes::Ui::wearAmount(wearLevel_);
  for (std::size_t id = 0; id < controls_.size(); ++id) {
    NormalizedControl* control = controls_[id];
    if (!control) continue;
    const std::uint32_t seed = seed_ ^ static_cast<std::uint32_t>(id * 2654435761u);
    if (auto* k = dynamic_cast<RackKnob*>(control)) k->setWear(seed, amount);
    else if (auto* t = dynamic_cast<RackToggle*>(control)) t->setWear(seed, amount);
    else if (auto* c = dynamic_cast<RackLitChoice*>(control)) c->setWear(seed, amount);
  }
}

void Editor::applyWear() {
  applyControlWear();
  if (recallView_) recallView_->setSeed(seed_);   // the wobble of the pen follows the instance
  if (wear_) wear_->setMarks(wearMarks(seed_, wearLevel_));
  applyBackWear();
  rebuildTapes();
  if (silk_ && handwrittenValues_) silk_->invalid();   // the handwriting varies with the seed
}

void Editor::applyBackWear() {
  if (back_) back_->setWear(FairyTapes::Ui::generateWear(seed_ ^ kBackWearSalt, wearLevel_, kWidth, kHeight));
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

void Editor::applyBehaviour(const Behaviour& in) {
  Behaviour b = in;
  sanitizeBehaviour(b);
  behaviour_ = b;
  if (scope_) scope_->setPoints(scopePointsFor(displayWindowSeconds(b.displayWindow), kTimerSeconds));
  for (MeterBar* bar : bars_)
    if (bar) bar->setHoldSettings(displayPeakHoldSeconds(b.displayPeaks), kPeakFallDbPerSecond);
  if (back_) {
    for (int key : {kSetDisplayWindow, kSetDisplayPeaks, kSetTempoFallback})
      back_->setSelected(key, selectedFor(key, common_, prefs_, b));
  }
}

// ---- The back of the panel ------------------------------------------------------------------------------------------
void Editor::createSides(CViewContainer* host) {
  // The two sides of the panel: the front (controls) and the back (settings, routing, credits), turned by flip_.
  front_ = new CViewContainer(CRect(0, 0, kWidth, kHeight));
  front_->setBackgroundColor(kFrameBackground);
  createViews(front_);
  host->addView(front_);
  buildBack(host);
  flip_ = FairyTapes::Ui::PanelFlip(host, front_, back_, FairyTapes::Ui::frameZoom(scale_, size_));   // snapshots at the window's zoom
}

void Editor::buildBack(CViewContainer* host) {
  if (!host) return;
  BackContent content = backContent(common_, prefs_, behaviour_);
  for (auto& item : content.items) {
    if (item.kind == BackItemKind::Button) {
      if (item.key == kSetMarkNow) item.onPress = [this] { markRecallNow(); };
      else item.onPress = [this] { reroll(); };
    } else {
      const int key = item.key;
      item.onChange = [this, key](int index) { changeSetting(key, index); };
    }
  }
  BackView::Callbacks cb;
  cb.back = [this] { startFlip(false); };
  cb.tabChanged = [this](int tab) { backTab_ = tab; };
  back_ = new BackView(CRect(0, 0, kWidth, kHeight), &skin_, std::move(content), std::move(cb), backTab_, kBackLayout);
  back_->setVisible(false);
  host->addView(back_);
  applyBackWear();
}

// Turns the panel. A text field open on a tape is closed first, keeping what was typed (Review Focus).
void Editor::startFlip(bool toBack) {
  closeTapeEdit(true);
  flip_.start(toBack);
}

void Editor::changeSetting(int key, int index) {
  FairyTapes::Ui::CommonPrefs c = common_;
  Prefs p = prefs_;
  Behaviour b = behaviour_;
  switch (applySetting(key, index, c, p, b)) {
  case SettingTarget::Common: {
    bool written = false;
    try {
      // Only the key of this row is written, over the file as it is now: what another plug-in changed since the last poll
      // stays. A failed write is ignored: the setting still applies to this editor.
      written = FairyTapes::Ui::updateCommonPrefs(commonFile_, [key, index](FairyTapes::Ui::CommonPrefs& x) {
        Prefs ownPrefs;
        Behaviour ownBehaviour;
        applySetting(key, index, x, ownPrefs, ownBehaviour);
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
    break;
  }
  case SettingTarget::Prefs:
    prefs_ = p;
    try {
      savePrefs(prefsFile_, prefs_);   // a failed write is ignored: the setting still applies to this editor
    } catch (...) {
    }
    if (key == kSetSize) setSize(p.size);   // only the SIZE choice asks the host for a window (a refused one is not asked again)
    break;
  case SettingTarget::Behaviour:
    if (owner_) {   // saved with the project and sent to the processor (tempo fallback)
      Decor d = owner_->decor();
      d.behaviour = b;
      owner_->editDecor(d);
      decorRevision_ = owner_->decorRevision();
    }
    applyBehaviour(b);
    break;
  case SettingTarget::None: break;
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

// NOTES LAYER (a common preference): the recall marks are the notes layer of Pillow Talk.
void Editor::applyNotesLayer() {
  if (recallView_ && recallView_->isVisible() != common_.notesShown) recallView_->setVisible(common_.notesShown);
}

// LOOK > RE-ROLL: a new seed (new wear, tapes and screws), the screws' rotations back to 0 and the tapes blank.
void Editor::reroll() {
  if (!owner_) return;
  closeTapeEdit(true);
  owner_->editDecor(rerolledDecor(owner_->decor(), newRandomSeed()));
  refreshDecor();   // the new revision: new wear, tapes and screws
}

void Editor::rebuildTapes() {
  if (!root_) return;
  closeTapeEdit(true);
  for (TapeView* t : tapes_) root_->removeView(t, true);
  tapes_.clear();
  const WearLayout layout = layoutFromSeed(seed_, wearLevel_, Rect{0.f, 0.f, static_cast<float>(kWidth), static_cast<float>(kHeight)});
  for (const TapePlacement& p : layout.tapes) {
    auto* view = new TapeView(p, tapeFont_, seed_);
    view->setText(p.slot < static_cast<int>(tapeTexts_.size()) ? tapeTexts_[static_cast<std::size_t>(p.slot)] : std::string());
    view->onClick = [this](TapeView* t) { editTape(t); };
    // above the wear, below the screws, the scope and the controls
    if (CView* above = screws_[0] ? static_cast<CView*>(screws_[0]) : static_cast<CView*>(scope_)) root_->addView(view, above);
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
    if (scope_) root_->addView(view, scope_);   // over the wear and the tapes, below the scope and the controls
    else root_->addView(view);
    screws_[k] = view;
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
}

void Editor::createViews(CViewContainer* parent) {
  auto* ctl = getController();
  const CRect all(0, 0, kWidth, kHeight);

  // 1-2: panel, grain, boxes and fixed texts. 3: silkscreen. 4: wear and paper tapes. 5: screws. Then the controls and
  // displays.
  root_ = parent;
  parent->addView(new PanelView(all, &skin_));
  silk_ = new SilkscreenView(all, silkscreenItems());
  // VALUES FONT on the back: the yellow values in the tape font, with a small seeded variation per control.
  silk_->setValueDrawer([this](CDrawContext* ctx, const FairyTapes::Ui::PrintText& t, const CPoint& origin, std::size_t item) {
    if (!handwrittenValues_ || !silk_) return false;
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

  scope_ = new DuckScope(toCRect(kScopeRect));
  parent->addView(scope_);
  placeScrews();    // inserted before the scope
  rebuildTapes();   // inserted before the screws

  for (const ControlSpec& spec : kControls) {
    const CRect rect = toCRect(viewRect(spec));
    const auto tag = static_cast<int32_t>(spec.id);
    NormalizedControl* control = nullptr;
    switch (spec.kind) {
    case Kind::Knob: {
      auto* knob = new RackKnob(rect, this, tag, spec.capRadius, &skin_);
      const ParamID id = spec.id;
      knob->altDoubleClickTarget = [this, id](float& value) {   // Alt/Ctrl + double click: back to the mark, if it shows
        double target = 0.0;
        if (!recall_.target(id, currentNorm(id), target)) return false;   // no mark showing: the plain double click
        value = static_cast<float>(target);
        return true;
      };
      control = knob;
      break;
    }
    case Kind::Toggle: control = new RackToggle(rect, this, tag, RackLed::Red, false, &skin_); break;
    case Kind::Choice: {
      std::vector<std::string> names(spec.choices, spec.choices + spec.choiceCount);
      control = new RackLitChoice(rect, this, tag, std::move(names), kNoteColumns, kNoteFaceWidth, &skin_);
      break;
    }
    }
    if (auto* p = ctl->getParameterObject(spec.id))
      control->setDefaultValue(static_cast<float>(p->getInfo().defaultNormalizedValue));
    parent->addView(control);
    controls_[spec.id] = control;
  }

  applyControlWear();

  for (int i = 0; i < kMeterRowCount; ++i) {
    const MeterRow& row = kMeterRows[i];
    bars_[i] = new MeterBar(toCRect(meterBarRect(row)), row.gainReduction ? MeterKind::GainReduction : MeterKind::Level,
                            kMeterLeds, kMeterScale);
    parent->addView(bars_[i]);
  }
  for (int i = 0; i < kClipCount; ++i) {
    clips_[i] = new ClipLed(toCRect(clipRect(kClips[i])), kClips[i].label);
    clips_[i]->onClick = [this] { clearClips(); };
    parent->addView(clips_[i]);
  }

  // The way to the back of the panel: a small text at the right of the header (DESIGN_SYSTEM.md, one link only).
  const FairyTapes::Ui::BackBox link = FairyTapes::Ui::frontBackLinkBox();
  backLink_ = new TextLink(CRect(link.x, link.y, link.x + link.w, link.y + link.h), "BACK  \xE2\x86\x92");
  backLink_->onClick = [this] { startFlip(true); };
  parent->addView(backLink_);

  applyBehaviour(behaviour_);   // display window and peak hold of the instance
  updateRecallMarks();
}

// One click clears both clip LEDs: the hidden writable parameter goes to the processor, which clears the flags and
// answers with 0 (Task 1).
void Editor::clearClips() {
  auto* ctl = getController();
  ctl->setParamNormalized(kClearClips, 1.0);
  ctl->beginEdit(kClearClips);
  ctl->performEdit(kClearClips, 1.0);
  ctl->endEdit(kClearClips);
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

// Display values (neutral until the host forwards the processor's output): scope, LEVEL rows, clip LEDs.
void Editor::updateDisplays() {
  auto* ctl = getController();
  if (scope_)
    scope_->push(static_cast<float>(ctl->getParamNormalized(kDispVoice)),
                 static_cast<float>(ctl->getParamNormalized(kDispSend)),
                 static_cast<float>(ctl->getParamNormalized(kDispEcho)));
  for (int i = 0; i < kMeterRowCount; ++i) {
    if (!bars_[i]) continue;
    const MeterRow& row = kMeterRows[i];
    const double v = row.gainReduction ? duckMeterNorm(ctl->getParamNormalized(row.id))
                                       : controllerNorm(ctl, row.id, 0.0);
    bars_[i]->setLevel(v, kTimerSeconds);
  }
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
  if (silk_ && spec && spec->kind == Kind::Knob) silk_->setValueText(static_cast<int>(id), paramString(getController(), id, norm));
  if (recallView_ && spec && spec->kind == Kind::Knob) recallView_->setValues(static_cast<int>(id), norm, recall_.value(id));
  const bool on = norm >= 0.5;
  if (id == kBypass || id == kTimeSync || id == kHoldSync) {
    if (id == kBypass) dim_.bypass = on;
    else if (id == kTimeSync) dim_.timeSync = on;
    else dim_.holdSync = on;
    refreshDimming();
  }
  if (id == kThreshold && scope_) scope_->setThreshold(static_cast<float>(norm));
}

void Editor::refreshDimming() {
  for (const ControlSpec& c : kControls) {
    const bool dimmed = controlDimmed(c.id, dim_), hidden = controlHidden(c.id, dim_);
    if (auto* control = controls_[c.id]) {
      control->setDimmed(dimmed);
      if (control->isVisible() == hidden) control->setVisible(!hidden);   // SYNC: the knob or the note values
    }
    if (recallView_ && c.kind == Kind::Knob) recallView_->setKnobShown(static_cast<int>(c.id), !hidden);   // its mark too
    if (silk_) {
      silk_->setDimmed(static_cast<int>(c.id), dimmed);
      silk_->setHidden(static_cast<int>(c.id), hidden);
      if (c.id == kTimeMs || c.id == kHoldMs) silk_->setDimmed(placeLabelKey(c.id), dimmed);   // TIME / HOLD stays printed
    }
  }
  if (scope_) scope_->setAlphaValue(dim_.bypass ? kDimmedAlpha : 1.f);
  for (int i = 0; i < kMeterRowCount; ++i)
    if (bars_[i]) bars_[i]->setDimmed(dim_.bypass && !kMeterRows[i].alwaysLit);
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

} // namespace FairyTapes::PillowTalk::Ui
