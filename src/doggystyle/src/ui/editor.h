// Doggystyle GUI: the plugin editor (1000 x 470 rack panel, views built in code, no .uidesc), front and back. Structure
// copied from Hotline's editor (src/hotline/src/ui/editor.h); the NAM model strip and browser as The Stripper's; the
// stale displays as Deep Throat's.
// Layers from the bottom (spec §5): panel (PanelView: boxes, titles, fixed texts) / silkscreen (SilkscreenView: scales,
// names, values, engine tags) / recall marks (RecallMarksView) / wear (WearView, lets clicks through) / paper tapes
// (TapeView) / screws (ScrewView) / controls (12 RackKnob, the Slap Ratio RackLitChoice, the BYPASS and NAM IN
// RackToggle), the model strip / meters (MeterBar: LEVEL rows and the two reduction rows) / clip LEDs. Every persistent
// parameter is bound to one control (ui/layout.h); the NAM IN button shows the inverse of NAM Bypass (namInFromParam /
// namParamFromIn) and the Slap Ratio the DSP's step (slapRatioIndexFromNorm). User gestures go to the controller as
// beginEdit / performEdit / endEdit; host-side changes (automation, presets, undo) arrive as Parameter dependents and are
// applied on the 30 ms UI timer, which also reads the processor's display parameters. After kDisplayStaleRuns timer runs
// without a display value from the host (Controller::displayBeat unchanged: processing stopped) the displays show
// neutral values; the first value that arrives again shows at once. The reduction rows are blank under BYPASS.
// Dimming (35 %): BYPASS dims everything but itself, the LEVEL meters and the clip LEDs; NAM IN off dims the NAM box but
// not its IN button (dimmedBy, ui/layout.h).
// The printed value under a knob is panelValueText (ui/layout.h, with units); a click on it opens a text field whose text
// goes through the controller's own parsing (getParamValueByString, the same mappings of params.h; the two printers are
// pinned together by test_panel_value_text_matches_controller). The Slap Ratio's value (4 / 8 / 12 / 20 / All) is printed
// under RATIO at kRatioValueY. The mouse wheel turns the knobs (shared AnalogKnob) and steps the Slap Ratio one face per
// notch (up = the face above, as the preview).
// NAM model: the strip shows the controller's status (no model, loading, the name, the error); a click, or FOLDERS... on
// the back, opens FairyTapes::Ui::ModelBrowser over the window with the model folders of Common.prefs (per user, shared with
// the other plug-ins; modelFolderStore); LOAD calls Controller::requestModelLoad. Wear, tapes (14 characters), screws, recall marks with MARK NOW, the back
// (SETTINGS, ROUTING, CREDITS) with the flip, SIZE (75 / 90 / 100 / 125 % times the host factor; a host that refuses keeps
// the window, the choice stays saved) as Hotline's editor.
// Common preferences (spec 2026-12-18-common-prefs-design.md): WEAR, NOTES LAYER, TAPE FONT, VALUES FONT and RECALL MARKS are
// the user's preferences common to the suite, saved to Common.prefs (fairy_ui/common_prefs.h); SIZE is this plug-in's own, in
// Doggystyle.prefs. Common.prefs is read when the editor is made and opens (loadCommon: loadCommonPrefsMigrated, so the choices
// of older versions, the model folders included, are taken over for each key still absent from Common.prefs) and followed
// while the editor lives: about once a second (kCommonPollTicks timer ticks) a CommonPrefsWatcher looks at the file and what
// another instance or plug-in changed is applied (pollCommon).
// A choice on the back writes only its own key (updateCommonPrefs, so the model folders and the other
// plug-ins' keys stay) and applies to this editor even when the file cannot be written. RECALL MARKS does not go through the
// instance decor: the project is not marked modified by it, and the next project load (processor, controller) uses the new
// mode.
#pragma once

#include "params.h"
#include "state.h"
#include "ui/editor_size.h"
#include "ui/layout.h"
#include "ui/prefs.h"

#include "fairy_ui/common_prefs.h"
#include "fairy_ui/flip_view.h"
#include "fairy_ui/model_browser.h"
#include "fairy_ui/skin.h"
#include "fairy_ui/tape_font.h"
#include "fairy_ui/wear.h"

#include "public.sdk/source/vst/vstguieditor.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/cvstguitimer.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace VSTGUI {
class CViewContainer;
class CTextEdit;
}

namespace FairyTapes::Ui {
class NormalizedControl;
class MeterBar;
class ClipLed;
class SilkscreenView;
class WearView;
class ScrewView;
class BackView;
class TextLink;
class RecallMarksView;
}

namespace FairyTapes::Doggystyle {
class Controller;
}

namespace FairyTapes::Doggystyle::Ui {

class TapeView;
class PanelView;
class ModelStrip;
struct EditorTest;      // editor tests without a window (tests/test_editor.cpp)
struct EditorPreview;   // offscreen render tool (tools/render_editor.cpp)

// The model folders live in the suite's Common.prefs (modelFolders, valid for every instance, project and plug-in): read with
// loadCommonPrefs, saved with updateCommonPrefs over the file as it is now, so nothing else in it is lost.
FairyTapes::Ui::ModelFolderStore modelFolderStore();

class Editor : public Steinberg::Vst::VSTGUIEditor,
               public Steinberg::IPlugViewContentScaleSupport,
               public VSTGUI::IControlListener {
public:
  static constexpr int kWidth = kEditorWidth;
  static constexpr int kHeight = kEditorHeight;
  static constexpr uint32_t kFallbackWearSeed = FairyTapes::Ui::kDefaultWearSeed;
  static constexpr int kNumScrewViews = 4;
  // Timer runs (30 ms each, about 0.5 s) without a display value from the host before the displays go neutral.
  static constexpr int kDisplayStaleRuns = 17;
  // The timer looks at Common.prefs every this many ticks: about once a second at its 30 ms.
  static constexpr int kCommonPollTicks = 33;

  explicit Editor(Steinberg::Vst::EditController* controller);
  ~Editor() override;

  // VSTGUIEditor
  bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
  void PLUGIN_API close() override;
  void beginEdit(int32_t) override {}
  void endEdit(int32_t) override {}

  // IPlugView: fixed logical size, scaled by the content scale factor and SIZE; only that size is accepted.
  Steinberg::tresult PLUGIN_API isPlatformTypeSupported(Steinberg::FIDString type) override;
  Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect* rect) override;

  // IPlugViewContentScaleSupport (Windows/Linux hosts; macOS scales natively, factor stays 1).
  Steinberg::tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) override;

  OBJ_METHODS(Editor, VSTGUIEditor)
  DEFINE_INTERFACES
    DEF_INTERFACE(Steinberg::IPlugViewContentScaleSupport)
  END_DEFINE_INTERFACES(VSTGUIEditor)
  REFCOUNT_METHODS(VSTGUIEditor)

  // IControlListener
  void valueChanged(VSTGUI::CControl* control) override;
  void controlBeginEdit(VSTGUI::CControl* control) override;
  void controlEndEdit(VSTGUI::CControl* control) override;

  // IDependent (Parameter objects): may arrive on any thread, only flags the parameter.
  void PLUGIN_API update(Steinberg::FUnknown* changedUnknown, Steinberg::int32 message) override;

  void setWearLevel(FairyTapes::Ui::WearLevel level);
  FairyTapes::Ui::WearLevel wearLevel() const { return wearLevel_; }
  uint32_t wearSeed() const { return seed_; }
  void setTapeFont(FairyTapes::Ui::TapeFontId font);
  FairyTapes::Ui::TapeFontId tapeFont() const { return tapeFont_; }
  void setHandwrittenValues(bool on);
  bool handwrittenValues() const { return handwrittenValues_; }

private:
  friend struct EditorTest;
  friend struct EditorPreview;

  // open() without the platform window: the frame with both sides (watches the parameters), then the UI timer. The editor
  // tests run these and the real close().
  void buildFrame();
  void startTimer();
  void createSides(VSTGUI::CViewContainer* host);
  void createViews(VSTGUI::CViewContainer* parent);
  void resetViewPointers();
  void watchParameters();
  void unwatchParameters();
  void onTimer();
  void updateDisplays();
  void updateModel();
  void clearClips();
  // Copies the controller value into the control (NAM IN inverted, the Slap Ratio on the DSP's step) and applies the side
  // effects (printed value, recall mark, dimming).
  void syncFromController(Steinberg::Vst::ParamID id);
  void applySideEffects(Steinberg::Vst::ParamID id, double norm);
  void refreshDimming();
  const std::vector<FairyTapes::Ui::WearMark>& wearMarks(uint32_t seed, FairyTapes::Ui::WearLevel level);
  void refreshDecor();
  void applyWear();
  void applyControlWear();
  void rebuildTapes();
  void refreshTapeTexts();
  void editTape(TapeView* tape);
  void commitTapeText(int slot, const std::string& typed);
  void closeTapeEdit(bool confirm);
  // A click on the value under a knob: a text field with the number; Enter or leaving it confirms, Escape cancels.
  void editValue(Steinberg::Vst::ParamID id);
  void commitTypedValue(Steinberg::Vst::ParamID id, const std::string& typed);
  void closeValueEdit(bool confirm);
  void placeScrews();
  void screwTurned(int index, double shownDeg);
  void buildBack(VSTGUI::CViewContainer* host);
  void startFlip(bool toBack);
  // A SETTINGS choice on the back: SIZE is saved to this plug-in's file; every other row is a common preference, applied at once
  // and saved (a failed write is ignored) with only its own key to Common.prefs, over the file as it is now.
  void changeSetting(int key, int index);
  // RECALL MARKS (a common preference) on the back's row; nothing else changes: the marks are set at a project load.
  void applyRecallRow(FairyTapes::Ui::RecallMode mode);
  void markRecallNow();
  void updateRecallMarks();
  void applyNotesLayer();
  double currentNorm(Steinberg::Vst::ParamID id) const;
  void applyBackWear();
  // Reads this plug-in's preferences in `file` (any problem: the defaults); with `withSize` applies SIZE (the window). `file`
  // is also where a SIZE choice on the back is saved (empty: nowhere).
  void loadAppearance(const std::filesystem::path& file, bool withSize = true);
  // The common preferences (Common.prefs at commonPrefsPath(); the per-plug-in files taken over for each key still absent
  // there; any problem: the defaults) read and applied: wear, tape font, values font, notes layer and the rows of the back.
  // The watcher starts in step with the file, so its first poll changes nothing.
  void loadCommon();
  // From the timer (and the tests): when the watcher saw Common.prefs change, what differs from this editor is applied.
  void pollCommon();
  // `c` becomes the editor's common preferences; only what differs is applied (no redraw for an unchanged value).
  void applyCommon(const FairyTapes::Ui::CommonPrefs& c);
  // What open() does with the preferences: the common ones again (another instance or plug-in may have changed them since this
  // editor was made), never SIZE.
  void reloadAppearanceOnOpen();
  bool applyWindowSize(double scale, EditorSize size);
  void setSize(EditorSize size);
  PixelSize windowSize() const { return scaledEditorSize(scale_, size_); }
  // The model browser over the whole window (needs the frame); one at a time. closeBrowser removes it at once.
  void openBrowser();
  void closeBrowser();

  double scale_ = 1.0;
  EditorSize size_ = EditorSize::S100;
  std::filesystem::path prefsFile_;   // Doggystyle.prefs: where a SIZE choice is saved (empty: nowhere)
  // The common preferences, as loaded, followed and changed on the back; commonFile_ is Common.prefs (empty when the folder is
  // not known: the choices apply to this editor only).
  std::filesystem::path commonFile_;
  FairyTapes::Ui::CommonPrefs common_;
  FairyTapes::Ui::CommonPrefsWatcher commonWatcher_{std::filesystem::path()};   // follows commonFile_ (made by loadCommon)
  int commonTicks_ = 0;               // timer ticks since the last look at commonFile_
  FairyTapes::Ui::Skin skin_;
  std::array<FairyTapes::Ui::NormalizedControl*, kNumParams> controls_{};  // views are owned by the frame
  PanelView* panel_ = nullptr;
  FairyTapes::Ui::SilkscreenView* silk_ = nullptr;
  FairyTapes::Ui::WearView* wear_ = nullptr;
  FairyTapes::Ui::RecallMarksView* recallView_ = nullptr;
  RecallMarks recall_;
  VSTGUI::CViewContainer* root_ = nullptr;   // the container the views were created in (the front)
  VSTGUI::CViewContainer* front_ = nullptr;
  FairyTapes::Ui::BackView* back_ = nullptr;
  FairyTapes::Ui::TextLink* backLink_ = nullptr;
  FairyTapes::Ui::PanelFlip flip_;
  int backTab_ = 0;
  std::array<FairyTapes::Ui::ScrewView*, kNumScrewViews> backScrews_{};
  std::vector<TapeView*> tapes_;
  std::array<FairyTapes::Ui::ScrewView*, kNumScrewViews> screws_{};
  VSTGUI::CTextEdit* tapeEdit_ = nullptr;
  int tapeEditSlot_ = -1;
  VSTGUI::CTextEdit* valueEdit_ = nullptr;
  Steinberg::Vst::ParamID valueEditId_ = kNumParams;
  std::array<FairyTapes::Ui::MeterBar*, kMeterRowCount> bars_{};
  std::array<FairyTapes::Ui::MeterBar*, kGrRowCount> grBars_{};
  std::array<FairyTapes::Ui::ClipLed*, kClipCount> clips_{};
  ModelStrip* strip_ = nullptr;                          // owned by the front
  FairyTapes::Ui::ModelBrowser* browser_ = nullptr;      // owned by the frame while the popup is open
  bool browserClosing_ = false;                          // asked from inside its own mouse handler: removed on the timer
  int modelState_ = -1;                                  // the controller's model status, as last shown
  std::string modelName_, modelError_;
  bool bypass_ = false;   // kBypass, as last applied
  bool namOn_ = false;    // NAM IN (kNamBypass = 0), as last applied

  uint32_t displayBeat_ = 0;                // Controller::displayBeat at the last timer run
  int displayIdleRuns_ = kDisplayStaleRuns; // runs since it last changed (stops at kDisplayStaleRuns): starts stale

  Prefs prefs_;   // this plug-in's preferences as last read or chosen (SIZE)
  FairyTapes::Ui::TapeFontId tapeFont_ = FairyTapes::Ui::TapeFontId::Zeyada;
  bool handwrittenValues_ = true;
  std::vector<FairyTapes::Ui::WearMark> marks_;
  uint32_t marksSeed_ = 0;
  FairyTapes::Ui::WearLevel marksLevel_ = FairyTapes::Ui::WearLevel::Off;
  bool marksValid_ = false;

  Controller* owner_ = nullptr;   // the same object as getController(), when it is Doggystyle's controller
  uint32_t seed_ = kFallbackWearSeed;
  FairyTapes::Ui::WearLevel wearLevel_ = FairyTapes::Ui::WearLevel::Light;
  uint32_t decorRevision_ = 0;
  std::vector<std::string> tapeTexts_;
  std::array<float, kNumScrewViews> screwAngles_{};
  bool decorKnown_ = false;

  std::array<Steinberg::IPtr<Steinberg::Vst::Parameter>, kNumParams> watched_{};
  std::atomic<uint32_t> pending_{0};  // one bit per ParamID changed by the host
  VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace FairyTapes::Doggystyle::Ui
