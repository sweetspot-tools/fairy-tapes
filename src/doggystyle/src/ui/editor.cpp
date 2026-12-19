// Doggystyle GUI: the plugin editor. Layout from the approved rack preview (docs/mockups/doggystyle_rack.html, ui/layout.h).
#include "ui/editor.h"

#include "messages.h"

#include "controller.h"
#include "state.h"
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/decor.h"
#include "ui/model_strip.h"
#include "ui/panel_view.h"
#include "ui/prefs.h"
#include "ui/screw_angles.h"
#include "ui/tape_view.h"
#include "ui/tapes.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/draw_util.h"
#include "fairy_ui/knob_math.h"
#include "fairy_ui/limited_text_edit.h"
#include "fairy_ui/meters.h"
#include "fairy_ui/model_source.h"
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
#include "vstgui/lib/events.h"

#if SMTG_OS_LINUX
#include "public.sdk/source/vst/vstgui_linux_runloop_support.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/platform/platform_x11.h"
#include "vstgui/lib/platform/platformfactory.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace FairyTapes::Doggystyle::Ui {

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
constexpr uint32_t kBackWearSalt = 0x77u;   // the back's wear: another pattern from the same seed (as the other plug-ins)
constexpr int32_t kTapeEditTag = 9000;      // + slot; outside the parameter ids
constexpr int32_t kValueEditTag = 9100;
constexpr CCoord kTapeEditMinWidth = 120, kTapeEditHeight = 24;
constexpr std::size_t kNoCharLimit = std::numeric_limits<std::size_t>::max();

constexpr uint32_t bit(ParamID id) { return 1u << id; }

CRect toCRect(const Rect& r) { return CRect(r.x, r.y, r.x + r.w, r.y + r.h); }

double controllerNorm(Steinberg::Vst::EditController* ctl, ParamID id, double fallback) {
  return FairyTapes::Ui::sanitizeNorm(ctl->getParamNormalized(id), fallback);
}

bool sameRecall(const RecallMarks& a, const RecallMarks& b) { return a.valid == b.valid && a.values == b.values; }

std::vector<RecallKnob> recallKnobViews() {
  std::vector<RecallKnob> out;
  for (const RecallKnobSpec& k : recallKnobs()) out.push_back({k.id, k.cx, k.cy, k.capRadius});
  return out;
}

// The user's preferences file; empty when the folder is unknown or the environment cannot be read.
std::filesystem::path userPrefsFile() {
  try {
    return prefsPath();
  } catch (...) {
    return {};
  }
}

// The suite's common preferences file (Common.prefs); empty when the folder is unknown or the environment cannot be read.
std::filesystem::path userCommonFile() {
  try {
    return FairyTapes::Ui::commonPrefsPath();
  } catch (...) {
    return {};
  }
}

// The back's rows that show a common preference (RECALL MARKS apart: applyRecallRow).
constexpr int kCommonKeys[] = {kSetWear, kSetNotes, kSetTapeFont, kSetValuesFont};

// The value of a parameter as its control shows it: NAM IN is the inverse of NAM Bypass, the Slap Ratio sits on the step
// the DSP plays (slapRatioIndexFromNorm), the others as they are.
double controlValueOf(ParamID id, double norm) {
  if (id == kNamBypass) return namStageOn(norm) ? 1.0 : 0.0;   // lit only when the stage runs: never while NAM is unavailable
  if (id == kSlapRatio) return FairyTapes::Ui::normFromChoiceIndex(slapRatioIndexFromNorm(norm), kNumSlapRatios);
  return norm;
}
// A parameter the user cannot change from the panel: NAM Bypass while NAM is unavailable (kNamEnabled, params.h).
constexpr bool lockedParam(int32_t tag) { return !kNamEnabled && tag == static_cast<int32_t>(kNamBypass); }
double paramValueOf(ParamID id, double controlValue) {
  return id == kNamBypass ? namParamFromIn(controlValue >= 0.5) : controlValue;
}

// The text a value field opens with: the printed number without its unit ("+6.0 dB" -> "+6.0", "80 Hz" -> "80").
std::string editFieldText(ParamID id, double norm) {
  const std::string s = panelValueText(id, norm);
  return s.substr(0, s.find(' '));
}

void toString128(const std::string& in, Steinberg::Vst::String128 out) {
  std::size_t i = 0;
  for (; i < 127 && i < in.size(); ++i) out[i] = static_cast<Steinberg::Vst::TChar>(static_cast<unsigned char>(in[i]));
  out[i] = 0;
}

// The Slap Ratio: the shared lit choice, plus the mouse wheel (one face per notch, fractional notches adding up; up = the
// face above, as the preview). Every step is one complete edit gesture; at an end nothing is sent.
class RatioChoice : public RackLitChoice {
public:
  using RackLitChoice::RackLitChoice;

  void onMouseWheelEvent(MouseWheelEvent& event) override {
    if (!isVisible() || !getMouseEnabled()) return;
    if (const CFrame* f = getFrame(); f && dynamic_cast<CTextEdit*>(f->getFocusView())) return;
    double notches = event.deltaY;
    if (notches == 0 && event.modifiers.has(ModifierKey::Shift)) notches = event.deltaX;
    if (notches == 0 || !std::isfinite(notches)) return;
    event.consumed = true;
    if (notches_ * notches < 0) notches_ = 0;   // turning back: what added up the other way is dropped
    notches_ += notches;
    const double whole = std::trunc(notches_);
    if (whole == 0) return;
    notches_ -= whole;
    const int n = count();
    const int to = std::clamp(selectedIndex() - static_cast<int>(whole), 0, n - 1);
    if (to == selectedIndex()) return;
    editTo(static_cast<float>(FairyTapes::Ui::normFromChoiceIndex(to, n)));
  }

private:
  double notches_ = 0;
};

} // namespace

FairyTapes::Ui::ModelFolderStore modelFolderStore() {
  FairyTapes::Ui::ModelFolderStore store;
  store.load = []() -> std::optional<std::vector<std::string>> {
    const auto file = userCommonFile();
    if (file.empty()) return std::nullopt;
    try {
      const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(file);
      if (!c.modelFoldersConfigured) return std::nullopt;
      return c.modelFolders;
    } catch (...) {
      return std::nullopt;
    }
  };
  store.save = [](const std::vector<std::string>& folders) {
    const auto file = userCommonFile();
    if (file.empty()) return;
    try {
      // Only the folder list changes, over the file as it is now: the other keys (another plug-in's choices) stay.
      FairyTapes::Ui::updateCommonPrefs(file, [&](FairyTapes::Ui::CommonPrefs& c) {
        c.modelFoldersConfigured = true;
        c.modelFolders = folders;
      });
    } catch (...) {
    }
  };
  return store;
}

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
  setRect(r);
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
  return true;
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
  setTapeFont(c.tapeFont);
  setHandwrittenValues(c.handwrittenValues);
  applyNotesLayer();
  if (back_)
    for (int key : kCommonKeys) back_->setSelected(key, selectedFor(key, common_, prefs_));
  applyRecallRow(c.recallMarks);
}

// The preferences again when the view opens: the common ones may have changed in another instance or plug-in since this
// editor was made. SIZE is not read again: the window size was fixed at construction (the host has been told about it) and
// changes only from the back.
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

  reloadAppearanceOnOpen();
  refreshDecor();
  buildFrame();
  if (!frame->open(parent, platformType, config)) {
    close();
    return false;
  }
  startTimer();
  return true;
}

void Editor::buildFrame() {
  frame = new CFrame(CRect(0, 0, kWidth, kHeight), this);
  frame->setBackgroundColor(kFrameBackground);
  createSides(frame);   // the parameters are watched from here on
  const double zoom = FairyTapes::Ui::frameZoom(scale_, size_);
  if (zoom != 1.0) frame->setZoom(zoom);
}

void Editor::startTimer() { timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { onTimer(); }, kTimerMs, true); }

void PLUGIN_API Editor::close() {
  // Timer first: nothing may touch the views once they start going away.
  if (timer_) {
    timer_->stop();
    timer_ = nullptr;
  }
  unwatchParameters();
  closeValueEdit(true);   // what was typed is kept, as when the field loses the focus
  closeTapeEdit(true);
  closeBrowser();
  flip_.reset();
  if (frame) {
    frame->removeAll(true);   // closes any open knob gesture (controlEndEdit -> endEdit)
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
  grBars_.fill(nullptr);
  clips_.fill(nullptr);
  panel_ = nullptr;
  silk_ = nullptr;
  wear_ = nullptr;
  recallView_ = nullptr;
  root_ = nullptr;
  tapes_.clear();
  screws_.fill(nullptr);
  backScrews_.fill(nullptr);
  tapeEdit_ = nullptr;
  tapeEditSlot_ = -1;
  valueEdit_ = nullptr;
  valueEditId_ = kNumParams;
  strip_ = nullptr;
  browser_ = nullptr;
  browserClosing_ = false;
  front_ = nullptr;
  back_ = nullptr;
  backLink_ = nullptr;
}

// ---- Decor: wear, paper tapes, screws ---------------------------------------------------------------------------------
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
    applyWear();
  } else if (textsChanged) {
    refreshTapeTexts();
  }
  placeScrews();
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
  if (recallView_) recallView_->setSeed(seed_);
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
  if (font == tapeFont_) return;   // the tapes and the strip are made with the font in use
  tapeFont_ = font;
  for (TapeView* t : tapes_) t->setFont(font);
  if (strip_) strip_->setFont(font);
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

// A click on a tape: a text field over it with what is written (at most 14 characters); Enter or leaving it confirms,
// Escape cancels.
void Editor::editTape(TapeView* tape) {
  if (!root_ || !tape || tapeEdit_ || valueEdit_) return;
  CRect box = tape->tapeRect();
  const CPoint c = box.getCenter();
  const CCoord w = std::max(box.getWidth() + 8, kTapeEditMinWidth);
  box = CRect(c.x - w / 2, c.y - kTapeEditHeight / 2, c.x + w / 2, c.y + kTapeEditHeight / 2);
  if (box.left < 0) box.offset(-box.left, 0);   // stays in the window
  if (box.right > kWidth) box.offset(kWidth - box.right, 0);
  auto* edit = new LimitedTextEdit(box, this, kTapeEditTag + tape->slot(), tape->text().c_str(), FairyTapes::Ui::kTapeTextMaxChars);
  edit->setFont(makeOwned<CFontDesc>("Arial", 13, kBoldFace));
  edit->setFontColor(CColor(0x2b, 0x26, 0x20));
  edit->setBackColor(CColor(0xd9, 0xcf, 0xa6));
  edit->setFrameColor(CColor(0x8f, 0x85, 0x60));
  edit->setHoriAlign(kCenterText);
  tapeEdit_ = edit;
  tapeEditSlot_ = tape->slot();
  root_->addView(edit);
  if (frame) frame->setFocusView(edit);   // starts the editing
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
  CTextEdit* edit = tapeEdit_;
  if (!confirm) static_cast<LimitedTextEdit*>(edit)->cancel();
  if (frame && frame->getFocusView() == edit) frame->setFocusView(nullptr);   // the field reports unless cancelled
  tapeEdit_ = nullptr;
  tapeEditSlot_ = -1;
  if (root_ && root_->isChild(edit)) root_->removeView(edit, true);
}

void Editor::placeScrews() {
  if (!root_) return;
  const auto specs = screwSpecs(seed_);
  CView* firstControl = controls_[kControls[0].id];
  auto place = [&](std::array<ScrewView*, kNumScrewViews>& views, CViewContainer* host, bool front) {
    for (int i = 0; i < kNumScrewViews; ++i) {
      const auto k = static_cast<std::size_t>(i);
      const double shown = shownScrewAngle(specs[k].initialAngle, screwAngles_[k]);
      if (ScrewView* v = views[k]) {
        if (v->spec().cross != specs[k].cross || v->spec().missing != specs[k].missing || v->spec().initialAngle != specs[k].initialAngle)
          v->setScrew(specs[k], shown);   // another seed: another screw
        else
          v->setAngle(shown);
        continue;
      }
      auto* view = new ScrewView(specs[k], shown);
      view->onTurned = [this, i](double angle) { screwTurned(i, angle); };
      if (front && firstControl) host->addView(view, firstControl);   // over the wear and the tapes, below the controls
      else host->addView(view);
      views[k] = view;
    }
  };
  place(screws_, root_, true);
  if (back_) place(backScrews_, back_, false);   // the same four screws on the back
}

void Editor::screwTurned(int index, double shownDeg) {
  if (!owner_ || index < 0 || index >= kNumScrews || !screws_[static_cast<std::size_t>(index)]) return;
  const float user = userScrewAngle(shownDeg, screws_[static_cast<std::size_t>(index)]->spec().initialAngle);
  const Decor d = withScrewAngle(owner_->decor(), index, user);
  screwAngles_[static_cast<std::size_t>(index)] = d.screwAngles[index];
  owner_->editDecor(d);
  decorRevision_ = owner_->decorRevision();
  placeScrews();
}

// ---- The front ------------------------------------------------------------------------------------------------------
void Editor::createViews(CViewContainer* parent) {
  auto* ctl = getController();
  const CRect all(0, 0, kWidth, kHeight);

  root_ = parent;
  panel_ = new PanelView(all, &skin_);
  parent->addView(panel_);
  // The silkscreen: the layout's items, plus the value of the Slap Ratio printed under RATIO at kRatioValueY (a Cycle item
  // without a name: only its value, as under a knob).
  std::vector<FairyTapes::Ui::PrintedItem> items = silkscreenItems();
  {
    FairyTapes::Ui::PrintedItem ratioValue;
    ratioValue.id = static_cast<int>(kSlapRatio);
    ratioValue.kind = FairyTapes::Ui::PrintKind::Cycle;
    ratioValue.cx = kRatioCx;
    ratioValue.cy = kRatioValueY - FairyTapes::Ui::Rack::kCycleValueOffsetY;
    items.push_back(ratioValue);
  }
  silk_ = new SilkscreenView(all, std::move(items), silkscreenTags());
  for (const TagSpec& t : kTags) silk_->setTag(t.slot.key, t.text);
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
  recallView_ = new RecallMarksView(all, recallKnobViews(), seed_);   // the pen marks: below the wear, tapes and controls
  parent->addView(recallView_);
  wear_ = new WearView(all, wearMarks(seed_, wearLevel_));
  parent->addView(wear_);
  applyNotesLayer();
  placeScrews();    // appended: the controls come after
  rebuildTapes();   // inserted before the screws

  for (const ControlSpec& spec : kControls) {
    const CRect rect = toCRect(viewRect(spec));
    const auto tag = static_cast<int32_t>(spec.id);
    const ParamID id = spec.id;
    NormalizedControl* control = nullptr;
    switch (spec.kind) {
    case Kind::Knob: {
      auto* knob = new RackKnob(rect, this, tag, spec.capRadius, &skin_);
      knob->setCenterOffsetY(knobCentreOffsetY(spec.capRadius));   // the big cap's view is taller above its centre
      knob->altDoubleClickTarget = [this, id](float& value) {   // Alt/Ctrl + double click: back to the mark, if it shows
        double target = 0.0;
        if (!recall_.target(id, currentNorm(id), target)) return false;
        value = static_cast<float>(target);
        return true;
      };
      knob->onValueClick = [this, id] { editValue(id); };
      control = knob;
      break;
    }
    case Kind::Toggle:
      control = new RackToggle(rect, this, tag, RackLed::Red, false, &skin_);
      if (spec.id == kNamBypass && !kNamEnabled) control->setMouseEnabled(false);   // NAM unavailable (params.h)
      break;
    case Kind::LitChoice: {
      std::vector<std::string> names(spec.choices, spec.choices + spec.choiceCount);
      control = new RatioChoice(rect, this, tag, std::move(names), spec.columns, spec.faceWidth, &skin_, spec.faceHeight);
      break;
    }
    }
    if (auto* p = ctl->getParameterObject(spec.id))
      control->setDefaultValue(static_cast<float>(controlValueOf(spec.id, p->getInfo().defaultNormalizedValue)));
    parent->addView(control);
    controls_[spec.id] = control;
  }

  // The model strip of the NAM box: a click opens the model browser.
  strip_ = new ModelStrip(toCRect(kModelStrip));
  strip_->setFont(tapeFont_);
  if constexpr (kNamEnabled) strip_->onClick = [this] { openBrowser(); };
  else strip_->setMouseEnabled(false);   // NAM unavailable (params.h): the strip shows the status, a click opens nothing
  parent->addView(strip_);
  modelState_ = -1;   // shown at the first updateModel
  updateModel();

  for (int i = 0; i < kMeterRowCount; ++i) {
    bars_[i] = new MeterBar(toCRect(meterBarRect(kMeterRows[i])), MeterKind::Level, kMeterLeds,
                            FairyTapes::Ui::MeterScale{kMeterMinDb, kMeterMaxDb});
    parent->addView(bars_[i]);
  }
  // The reduction rows: kGrLeds LEDs centred on grLedX (one cell of `step` each), amber with the last quarter red as every
  // gain-reduction bar of the suite (DESIGN_SYSTEM.md).
  for (int g = 0; g < kGrRowCount; ++g) {
    const GrRow& row = kGrRows[g];
    const CCoord left = row.x0 - row.step / 2;
    const CRect r(left, kGrRowY - kGrLedRadius - 0.5, left + row.step * kGrLeds, kGrRowY + kGrLedRadius + 0.5);
    grBars_[static_cast<std::size_t>(g)] = new MeterBar(r, MeterKind::GainReduction, kGrLeds);
    parent->addView(grBars_[static_cast<std::size_t>(g)]);
  }
  for (int i = 0; i < kClipCount; ++i) {
    clips_[i] = new ClipLed(toCRect(clipRect(kClips[i])), kClips[i].label);
    clips_[i]->onClick = [this] { clearClips(); };
    parent->addView(clips_[i]);
  }

  applyControlWear();

  const FairyTapes::Ui::BackBox link = FairyTapes::Ui::frontBackLinkBox();
  backLink_ = new TextLink(CRect(link.x, link.y, link.x + link.w, link.y + link.h), "BACK  \xE2\x86\x92");
  backLink_->onClick = [this] { startFlip(true); };
  parent->addView(backLink_);

  // Displays start stale: only a display value written from now on (processing running) shows; no flash of old ones.
  if (owner_) displayBeat_ = owner_->displayBeat();
  displayIdleRuns_ = owner_ ? kDisplayStaleRuns : 0;   // no beat to watch without Doggystyle's controller
  watchParameters();   // every control, value, text and dimming from the controller
  refreshDimming();
  updateRecallMarks();
}

// ---- The back of the panel ------------------------------------------------------------------------------------------
void Editor::createSides(CViewContainer* host) {
  front_ = new CViewContainer(CRect(0, 0, kWidth, kHeight));
  front_->setBackgroundColor(kFrameBackground);
  createViews(front_);
  host->addView(front_);
  buildBack(host);
  flip_ = FairyTapes::Ui::PanelFlip(host, front_, back_, FairyTapes::Ui::frameZoom(scale_, size_));
}

void Editor::buildBack(CViewContainer* host) {
  if (!host) return;
  BackContent content = backContent(common_, prefs_);
  for (auto& item : content.items) {
    if (item.kind == FairyTapes::Ui::BackItemKind::Button) {
      if (item.key == kSetMarkNow) item.onPress = [this] { markRecallNow(); };
      else if (item.key == kSetModelFolders && kNamEnabled) item.onPress = [this] { openBrowser(); };
      continue;
    }
    const int key = item.key;
    item.onChange = [this, key](int index) { changeSetting(key, index); };
  }
  BackView::Callbacks cb;
  cb.back = [this] { startFlip(false); };
  cb.tabChanged = [this](int tab) { backTab_ = tab; };
  back_ = new BackView(CRect(0, 0, kWidth, kHeight), &skin_, std::move(content), std::move(cb), backTab_, kBackLayout);
  back_->setVisible(false);
  host->addView(back_);
  applyBackWear();
  placeScrews();
}

void Editor::startFlip(bool toBack) {
  closeTapeEdit(true);
  closeValueEdit(true);
  if (browser_) browserClosing_ = true;
  flip_.start(toBack);
}

void Editor::changeSetting(int key, int index) {
  FairyTapes::Ui::CommonPrefs c = common_;
  Prefs p = prefs_;
  const SettingTarget target = applySetting(key, index, c, p);
  if (target == SettingTarget::None) return;
  if (target == SettingTarget::Prefs) {   // SIZE: this plug-in's own file
    if (!prefsFile_.empty()) {
      try {
        savePrefs(prefsFile_, p);   // a failed write is ignored: the choice still applies to this editor
      } catch (...) {
      }
    }
    prefs_ = p;
    setSize(p.size);
    return;
  }
  // A common preference: only the key of this row is written, over the file as it is now, so what another plug-in changed
  // since the last poll stays (and the model folders the browser saved). A failed write is ignored: the choice still applies
  // to this editor. The instance decor is not touched (the project is not marked modified).
  bool written = false;
  try {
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

void Editor::applyRecallRow(FairyTapes::Ui::RecallMode mode) {
  if (back_) back_->setSelected(kSetRecallMode, FairyTapes::Ui::recallModeIndex(mode));
}

// ---- Recall marks ---------------------------------------------------------------------------------------------------
double Editor::currentNorm(ParamID id) const {
  auto* ctl = getController();
  const auto* p = ctl->getParameterObject(id);
  return controllerNorm(ctl, id, p ? p->getInfo().defaultNormalizedValue : 0.0);
}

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

void Editor::updateRecallMarks() {
  if (!recallView_) return;
  recallView_->setMarksExist(recall_.valid);
  for (const RecallKnob& k : recallView_->knobs()) {
    const auto id = static_cast<ParamID>(k.id);
    recallView_->setValues(k.id, currentNorm(id), recall_.value(id));
  }
}

void Editor::applyNotesLayer() {
  if (recallView_ && recallView_->isVisible() != common_.notesShown) recallView_->setVisible(common_.notesShown);
}

// ---- NAM model ------------------------------------------------------------------------------------------------------
void Editor::openBrowser() {
  if (!frame || browser_ || !owner_) return;
  browser_ = new FairyTapes::Ui::ModelBrowser(CRect(0, 0, kWidth, kHeight), owner_->modelPath(), modelFolderStore());
  browser_->onLoad = [this](const std::string& path) {
    if (owner_) owner_->requestModelLoad(path);
  };
  browser_->onClose = [this] { browserClosing_ = true; };
  frame->addView(browser_);
}

void Editor::closeBrowser() {
  browserClosing_ = false;
  if (!browser_) return;
  if (frame && frame->isChild(browser_)) frame->removeView(browser_, true);
  browser_ = nullptr;
}

// The strip follows the controller's status: loading, the model's name, the error (the processor's or the controller's
// own, e.g. a path too long to send: the previous model then still plays), or no model.
void Editor::updateModel() {
  if (!owner_ || !strip_) return;
  const int state = owner_->modelState();
  const std::string name = owner_->modelName(), error = owner_->modelError();
  if (state == modelState_ && name == modelName_ && error == modelError_) return;
  modelState_ = state;
  modelName_ = name;
  modelError_ = error;
  if (state == 1) strip_->setModel(ModelStrip::Kind::Loading, {});
  else if (state == 2 && !name.empty()) strip_->setModel(ModelStrip::Kind::Loaded, FairyTapes::Ui::displayName(name));
  else if (state == 3) {
    // The controller refuses an overlong path itself and clears the name, but the processor keeps the model it had: when
    // one was loaded the controller remembers its name (keptModelName), so an editor opened later says so too.
    const std::string kept = error == kPathTooLongError ? FairyTapes::Ui::displayName(owner_->keptModelName()) : std::string();
    strip_->setModel(ModelStrip::Kind::Error, error.empty() ? "Could not load model" : error, kept);
  } else
    strip_->setModel(ModelStrip::Kind::NoModel, {});
}

// ---- Parameters -----------------------------------------------------------------------------------------------------
// One click clears both clip LEDs: the hidden writable trigger goes to the processor, which clears the flags and answers 0.
void Editor::clearClips() {
  auto* ctl = getController();
  ctl->setParamNormalized(kClearClips, 1.0);
  ctl->beginEdit(kClearClips);
  ctl->performEdit(kClearClips, 1.0);
  ctl->endEdit(kClearClips);
}

void Editor::watchParameters() {
  unwatchParameters();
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
  if (browserClosing_) closeBrowser();   // asked from inside its own mouse handler: removed now
  const uint32_t changed = pending_.exchange(0);
  for (ParamID id = 0; id < kNumParams; ++id)
    if (changed & bit(id)) syncFromController(id);
  // The field reported what was typed when it lost the focus (Enter, a click elsewhere): it is done.
  if (valueEdit_ && frame && frame->getFocusView() != valueEdit_) closeValueEdit(false);
  if (tapeEdit_ && frame && frame->getFocusView() != tapeEdit_) closeTapeEdit(false);
  refreshDecor();
  if (++commonTicks_ >= kCommonPollTicks) {   // about once a second: another instance or plug-in may have changed it
    commonTicks_ = 0;
    pollCommon();
  }
  updateDisplays();
  updateModel();
  if (browser_) browser_->poll();
}

// Display values (neutral until the host forwards the processor's output, and again when processing stops): LEVEL rows,
// reduction rows (blank under BYPASS) and clip LEDs.
void Editor::updateDisplays() {
  auto* ctl = getController();
  if (owner_) {
    const uint32_t beat = owner_->displayBeat();
    if (beat != displayBeat_) {
      displayBeat_ = beat;
      displayIdleRuns_ = 0;
    } else if (displayIdleRuns_ < kDisplayStaleRuns) {
      ++displayIdleRuns_;
    }
  }
  const bool live = displayIdleRuns_ < kDisplayStaleRuns;
  for (int i = 0; i < kMeterRowCount; ++i)
    if (bars_[i]) bars_[i]->setLevel(live ? controllerNorm(ctl, kMeterRows[i].id, 0.0) : 0.0, kTimerSeconds);
  for (int g = 0; g < kGrRowCount; ++g)
    if (MeterBar* bar = grBars_[static_cast<std::size_t>(g)])
      bar->setLevel(live && !bypass_ ? controllerNorm(ctl, kGrRows[g].id, 0.0) : 0.0, kTimerSeconds);
  for (int i = 0; i < kClipCount; ++i)
    if (clips_[i]) clips_[i]->setLit(live && controllerNorm(ctl, kClips[i].id, 0.0) >= 0.5);
}

void Editor::syncFromController(ParamID id) {
  auto* ctl = getController();
  const auto* p = ctl->getParameterObject(id);
  const double v = controllerNorm(ctl, id, p ? p->getInfo().defaultNormalizedValue : 0.0);
  if (auto* control = controls_[id]) {
    control->setValueNormalized(static_cast<float>(controlValueOf(id, v)));
    control->invalid();
  }
  applySideEffects(id, v);
}

// `norm` is the parameter's value (not the control's).
void Editor::applySideEffects(ParamID id, double norm) {
  const ControlSpec* spec = controlOf(id);
  if (silk_ && spec && spec->kind != Kind::Toggle) silk_->setValueText(static_cast<int>(id), panelValueText(id, norm));
  if (recallView_ && spec && spec->kind == Kind::Knob) recallView_->setValues(static_cast<int>(id), norm, recall_.value(id));
  if (id == kBypass || id == kNamBypass) {
    if (id == kBypass) bypass_ = norm >= 0.5;
    else namOn_ = namStageOn(norm);
    refreshDimming();
  }
}

void Editor::refreshDimming() {
  for (const ControlSpec& c : kControls) {
    const bool dimmed = controlDimmed(c, bypass_, namOn_);
    if (auto* control = controls_[c.id]) control->setDimmed(dimmed);
    if (silk_) silk_->setDimmed(static_cast<int>(c.id), dimmed);
  }
  if (silk_)
    for (const TagSpec& t : kTags) silk_->setTagDimmed(t.slot.key, moduleDimmed(t.module, bypass_, namOn_));
  if (panel_)
    for (const BoxSpec& b : kBoxes) panel_->setModuleDimmed(b.module, moduleDimmed(b.module, bypass_, namOn_));
  if (strip_) strip_->setDimmed(moduleDimmed(Module::Nam, bypass_, namOn_));
  for (int i = 0; i < kMeterRowCount; ++i)
    if (bars_[i]) bars_[i]->setDimmed(dimmedBy(kMeterRows[i].id, bypass_, namOn_));
  for (int g = 0; g < kGrRowCount; ++g)
    if (MeterBar* bar = grBars_[static_cast<std::size_t>(g)]) bar->setDimmed(dimmedBy(kGrRows[g].id, bypass_, namOn_));
  for (int i = 0; i < kClipCount; ++i)
    if (clips_[i]) clips_[i]->setDimmed(dimmedBy(kClips[i].id, bypass_, namOn_));
}

// ---- Typed values ---------------------------------------------------------------------------------------------------
void Editor::editValue(ParamID id) {
  if (!root_ || valueEdit_ || tapeEdit_ || id >= kNumParams) return;
  auto* knob = dynamic_cast<RackKnob*>(controls_[id]);
  if (!knob) return;
  CRect area = knob->valueArea();
  area.inset(-4, -2);
  auto* edit = new LimitedTextEdit(area, this, kValueEditTag, editFieldText(id, currentNorm(id)).c_str(), kNoCharLimit);
  edit->setFont(makeOwned<CFontDesc>("Arial", 12, kBoldFace));
  edit->setFontColor(FairyTapes::Ui::kAmber);
  edit->setBackColor(CColor(0x05, 0x05, 0x05));
  edit->setFrameColor(FairyTapes::Ui::kAmber);
  edit->setHoriAlign(kCenterText);
  valueEdit_ = edit;
  valueEditId_ = id;
  root_->addView(edit);
  if (frame) frame->setFocusView(edit);   // starts the editing
}

void Editor::closeValueEdit(bool confirm) {
  if (!valueEdit_) return;
  CTextEdit* edit = valueEdit_;
  if (!confirm) static_cast<LimitedTextEdit*>(edit)->cancel();
  if (frame && frame->getFocusView() == edit) frame->setFocusView(nullptr);   // the field reports unless cancelled
  valueEdit_ = nullptr;
  valueEditId_ = kNumParams;
  if (root_ && root_->isChild(edit)) root_->removeView(edit, true);
}

// A value typed in goes the way of a turn of the knob: begin, perform, end (one undoable edit), then the views follow. The
// controller reads it (getParamValueByString: the parameter's own unit); what it cannot read is ignored.
void Editor::commitTypedValue(ParamID id, const std::string& typed) {
  if (id >= kNumParams) return;
  auto* ctl = getController();
  Steinberg::Vst::String128 s{};
  toString128(typed, s);
  Steinberg::Vst::ParamValue n = 0;
  if (ctl->getParamValueByString(id, s, n) != Steinberg::kResultOk) return;
  const auto* p = ctl->getParameterObject(id);
  const double v = FairyTapes::Ui::sanitizeNorm(n, p ? p->getInfo().defaultNormalizedValue : 0.0);
  ctl->beginEdit(id);
  ctl->setParamNormalized(id, v);
  ctl->performEdit(id, v);
  ctl->endEdit(id);
  syncFromController(id);
}

// ---- IControlListener -----------------------------------------------------------------------------------------------
void Editor::valueChanged(CControl* control) {
  if (!control) return;
  if (control == valueEdit_) {   // a typed value: read unless Escape was pressed
    if (!static_cast<LimitedTextEdit*>(valueEdit_)->cancelled()) commitTypedValue(valueEditId_, valueEdit_->getText().getString());
    return;
  }
  if (control == tapeEdit_) {   // the writing on a tape: confirmed unless Escape was pressed
    if (!static_cast<LimitedTextEdit*>(tapeEdit_)->cancelled()) commitTapeText(tapeEditSlot_, tapeEdit_->getText().getString());
    return;
  }
  const auto tag = control->getTag();
  if (tag < 0 || tag >= kNumParams) return;
  const auto id = static_cast<ParamID>(tag);
  auto* ctl = getController();
  if (lockedParam(tag)) {   // NAM IN while NAM is unavailable: nothing goes to the host, the button goes back to off
    control->setValueNormalized(static_cast<float>(controlValueOf(id, ctl->getParamNormalized(id))));
    control->invalid();
    return;
  }
  const double v = paramValueOf(id, FairyTapes::Ui::sanitizeNorm(control->getValueNormalized(), control->getDefaultValue()));
  ctl->setParamNormalized(id, v);   // the dependent flag this raises only re-applies the same value: no echo
  ctl->performEdit(id, v);
  applySideEffects(id, v);
}

void Editor::controlBeginEdit(CControl* control) {
  const auto tag = control ? control->getTag() : -1;
  if (tag >= 0 && tag < kNumParams && !lockedParam(tag)) getController()->beginEdit(static_cast<ParamID>(tag));
}

void Editor::controlEndEdit(CControl* control) {
  const auto tag = control ? control->getTag() : -1;
  if (tag >= 0 && tag < kNumParams && !lockedParam(tag)) getController()->endEdit(static_cast<ParamID>(tag));
}

} // namespace FairyTapes::Doggystyle::Ui
