// Pillow Talk GUI: the plugin editor (1000 x 470 rack panel, views built in code, no .uidesc).
// Layers from the bottom (docs/DESIGN_SYSTEM.md): panel (PanelView) / silkscreen (SilkscreenView) / wear (WearView) /
// controls, scope, meters and clip LEDs. Every persistent parameter is bound to one control (ui/layout.h). User gestures
// go to the controller as beginEdit / performEdit / endEdit; host-side changes (automation, presets, undo) arrive as
// Parameter dependents and are applied on the UI timer, which also reads the processor's display parameters.
// Wear: the seed comes from the instance decor (Controller::decor, saved in the state), the level from the user
// preferences common to the suite (Common.prefs, fairy_ui/common_prefs.h, read when the editor is made and opens; any
// problem -> defaults). The marks are regenerated only when one of the two changes (the timer polls
// Controller::decorRevision).
// Common preferences (spec 2026-12-18-common-prefs-design.md): wear, notes layer, tape font, values font and RECALL MARKS
// are read from Common.prefs (loadCommon: loadCommonPrefsMigrated, so the choices of older versions are taken over for
// each key still absent from Common.prefs) and followed while the editor lives: about once a second (kCommonPollTicks
// timer ticks) a CommonPrefsWatcher looks at the file and what another instance or plug-in changed is applied (pollCommon).
// A choice on the back writes only its own
// key (updateCommonPrefs) and applies to this editor even when the file cannot be written.
// Paper tapes (TapeView, between the wear and the controls): placed by layoutFromSeed (ui/decor.h) for the seed and the
// Wear level, written in the tape font of the preferences; a click opens a text field (at most 14 characters, Enter or
// leaving the field confirms, Escape cancels) and the text goes to the instance decor (Controller::editDecor).
// Corner screws (FairyTapes::Ui::ScrewView, over the wear and the tapes, below the controls): look from the seed
// (ui/screw_angles.h, the same as The Stripper's), the missing one shows only its hole; dragging turns a screw and the
// end of the drag stores the user's rotation in the instance decor (Controller::editDecor, project marked dirty once).
// Back of the panel (shared FairyTapes::Ui::BackView, contents from ui/back_settings.h): "BACK ->" at the right of the
// header turns the panel (FairyTapes::Ui::PanelFlip, about 0.8 s), "<- BACK" turns it again; a text field open on a
// tape is confirmed first. Appearance settings are saved in the common preferences (a failed write is ignored) and applied
// at once: Wear (setWearLevel), tape font (setTapeFont), values font (handwritten values under the knobs, drawn through
// SilkscreenView::setValueDrawer); NOTES LAYER shows or hides the recall marks. RE-ROLL gives the instance a new seed with the screws
// and tapes cleared. Behaviour settings go to the instance decor (state v3): display window (DuckScope points), display
// peaks (peak hold of the LEVEL meters), tempo fallback (used by the processor); RECALL MARKS is a common preference
// (the mode the processor and the controller use at the next project load).
// Recall marks (shared FairyTapes::Ui::RecallMarksView, over the wear and below the tapes, screws and controls; mandatory
// for every plug-in, DESIGN_SYSTEM.md 2026-12-04): a blue pen mark on the scale of every knob that moved by 2 % or more
// from the value it had at the project load (RECALL MARKS AUTO) or at the last MARK NOW (back, BEHAVIOUR); the marks live in
// the instance decor (Controller::decor, state v4), MARK NOW stores the current values there (Controller::editDecor). Knobs
// only; a knob hidden by SYNC shows none. Alt/Ctrl + double click on a knob returns it to its mark while the mark shows
// (AnalogKnob::altDoubleClickTarget), else the plain double click gives the default. Model: The Stripper's editor.
// Window: 1000 x 470 logical px times the host's content scale factor (IPlugViewContentScaleSupport) times the SIZE of
// this plug-in's preferences (ui/prefs.h, PillowTalk.prefs, key size=75|90|100|125), read when the view is made; the frame
// is zoomed by the same factor, so the views keep their logical coordinates. checkSizeConstraint accepts only that size.
// A new host factor, or a new SIZE chosen on the back, while the views are shown asks the host for the new window
// (IPlugFrame::resizeView); if the host refuses, the window keeps its size and zoom (SIZE: the choice is still saved and
// applies the next time the editor is made). open() reads the common preferences again, never SIZE. Model: Deep Throat's
// and Happy Ending's editors.
#pragma once

#include "params.h"
#include "state.h"
#include "ui/editor_size.h"
#include "ui/layout.h"
#include "ui/prefs.h"

#include "fairy_ui/common_prefs.h"
#include "fairy_ui/flip_view.h"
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

namespace FairyTapes::PillowTalk {
class Controller;
}

namespace FairyTapes::PillowTalk::Ui {

class DuckScope;
class TapeView;
struct EditorPreview;   // offscreen render tool (tools/render_editor.cpp)
struct EditorTest;      // editor tests without a window (tests/test_editor.cpp)

class Editor : public Steinberg::Vst::VSTGUIEditor,
               public Steinberg::IPlugViewContentScaleSupport,
               public VSTGUI::IControlListener {
public:
  // Logical size; the window is this times the host's content scale factor times the SIZE of the preferences.
  static constexpr int kWidth = kEditorWidth;
  static constexpr int kHeight = kEditorHeight;

  // Wear used when the controller is not Pillow Talk's (cannot happen in the plug-in) or before open().
  static constexpr uint32_t kFallbackWearSeed = FairyTapes::Ui::kDefaultWearSeed;
  static constexpr int kNumScrewViews = 4;   // one per kScrewPos (checked against the state in editor.cpp)
  // The timer looks at Common.prefs every this many ticks: about once a second at its 30 ms.
  static constexpr int kCommonPollTicks = 33;

  explicit Editor(Steinberg::Vst::EditController* controller);
  ~Editor() override;

  // VSTGUIEditor
  bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) override;
  void PLUGIN_API close() override;
  // Edits are reported by the control listener below, not through the frame.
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

  // Wear level (Settings on the back, Task 8): the background changes without rebuilding the window.
  void setWearLevel(FairyTapes::Ui::WearLevel level);
  FairyTapes::Ui::WearLevel wearLevel() const { return wearLevel_; }
  uint32_t wearSeed() const { return seed_; }
  // Tape font (Settings on the back): the writing on the tapes (and the handwritten values) changes in place.
  void setTapeFont(FairyTapes::Ui::TapeFontId font);
  FairyTapes::Ui::TapeFontId tapeFont() const { return tapeFont_; }
  // Values font (Settings on the back): the values under the knobs in the tape font (true) or in plain text.
  void setHandwrittenValues(bool on);
  bool handwrittenValues() const { return handwrittenValues_; }
  // Behaviour settings of the instance (Settings on the back): display window and display peaks in the views.
  void applyBehaviour(const Behaviour& b);

private:
  friend struct EditorPreview;
  friend struct EditorTest;

  // Both sides of the panel in `host` (the frame; the tests pass a container): the front with the views, the hidden back
  // and the turn between them, its snapshots at the window's zoom.
  void createSides(VSTGUI::CViewContainer* host);
  void createViews(VSTGUI::CViewContainer* parent);
  void watchParameters();
  void unwatchParameters();
  void onTimer();
  void updateDisplays();
  void clearClips();
  // Copies the controller value into the control and applies the side effects (value text, dimming, scope).
  void syncFromController(Steinberg::Vst::ParamID id);
  void applySideEffects(Steinberg::Vst::ParamID id, double norm);
  void refreshDimming();
  // Marks for a seed and level, regenerated only when one of them changes.
  const std::vector<FairyTapes::Ui::WearMark>& wearMarks(uint32_t seed, FairyTapes::Ui::WearLevel level);
  void resetViewPointers();
  // Seed from the controller's decor; regenerates the wear marks when it changed.
  void refreshDecor();
  void applyWear();
  void applyControlWear();
  // Tape views for the current seed and Wear level (removed and created again), texts from decor_.
  void rebuildTapes();
  void refreshTapeTexts();
  void editTape(TapeView* tape);
  void commitTapeText(int slot, const std::string& typed);
  // Removes the text field; `confirm` first takes what was typed (unless Escape was pressed).
  void closeTapeEdit(bool confirm);
  // Screw views for the current seed and the decor's rotations (created once, then updated in place).
  void placeScrews();
  void screwTurned(int index, double shownDeg);
  // The back of the panel, hidden, in `host` (the frame; the render tool passes its own container).
  void buildBack(VSTGUI::CViewContainer* host);
  void startFlip(bool toBack);
  // A choice on the back: stored (preferences or instance decor) and applied.
  void changeSetting(int key, int index);
  void reroll();
  void applyBackWear();
  // Recall marks: MARK NOW (the current values into the instance decor), the pen marks of every knob, NOTES LAYER.
  void markRecallNow();
  void updateRecallMarks();
  void applyNotesLayer();
  double currentNorm(Steinberg::Vst::ParamID id) const;
  // Reads this plug-in's preferences in `file` (any problem: the defaults); with `withSize` applies SIZE (the window).
  // The constructor passes prefsPath() with SIZE; open() reads it again without (reloadAppearanceOnOpen). SIZE chosen on
  // the back is written to `file`.
  void loadAppearance(const std::filesystem::path& file, bool withSize = true);
  // The common preferences (Common.prefs at commonPrefsPath(); the per-plug-in files taken over for each key still absent
  // there; any problem: the defaults) read and applied: wear, tape font, values font, notes layer and the rows of the back.
  // The watcher starts in step with the file, so its first poll changes nothing.
  void loadCommon();
  // From the timer (and the tests): when the watcher saw Common.prefs change, what differs from this editor is applied.
  void pollCommon();
  // `c` becomes the editor's common preferences; only what differs is applied (no redraw for an unchanged value).
  void applyCommon(const FairyTapes::Ui::CommonPrefs& c);
  // The preferences again when the view opens: the common ones may have changed since this editor was made; SIZE is not
  // read again (the host was told the window size, it changes only from the back).
  void reloadAppearanceOnOpen();
  // The window for a host factor and a SIZE: the reported size (setRect), the frame's zoom and, while the views are
  // shown, a request to the host (IPlugFrame::resizeView). The host may refuse: then everything stays as it was and false
  // is returned (scale_ and size_ are only changed when it returns true).
  bool applyWindowSize(double scale, EditorSize size);
  // SIZE chosen on the back: shown as selected, the window asked for when it differs from the one the editor has (a
  // refused one stays in the preferences and applies the next time the editor is made).
  void setSize(EditorSize size);
  PixelSize windowSize() const { return scaledEditorSize(scale_, size_); }

  double scale_ = 1.0;  // sanitized content scale factor
  EditorSize size_ = EditorSize::S100;   // the SIZE the window has (prefs_.size may be ahead of it when the host refused)
  std::filesystem::path prefsFile_;      // where the preferences were read and the back's choices are written
  FairyTapes::Ui::Skin skin_;
  std::array<FairyTapes::Ui::NormalizedControl*, kNumParams> controls_{};  // views are owned by the frame
  DuckScope* scope_ = nullptr;
  FairyTapes::Ui::SilkscreenView* silk_ = nullptr;
  FairyTapes::Ui::WearView* wear_ = nullptr;
  FairyTapes::Ui::RecallMarksView* recallView_ = nullptr;   // the pen marks, owned by the front
  RecallMarks recall_;                                       // the decor's recall marks, as last seen
  VSTGUI::CViewContainer* root_ = nullptr;   // the container the views were created in
  std::vector<TapeView*> tapes_;
  std::array<FairyTapes::Ui::ScrewView*, kNumScrewViews> screws_{};
  VSTGUI::CViewContainer* front_ = nullptr;          // the front side, when the editor turns (open())
  FairyTapes::Ui::BackView* back_ = nullptr;         // the back side, owned by the frame
  FairyTapes::Ui::TextLink* backLink_ = nullptr;     // "BACK ->" in the header
  FairyTapes::Ui::PanelFlip flip_;
  int backTab_ = 0;                                  // the back's tab, kept while the editor lives
  Prefs prefs_;                                      // this plug-in's preferences (SIZE), as loaded and changed on the back
  std::filesystem::path commonFile_;                 // Common.prefs (empty when the folder is not known)
  FairyTapes::Ui::CommonPrefs common_;               // the common preferences, as loaded, followed and changed on the back
  FairyTapes::Ui::CommonPrefsWatcher commonWatcher_{std::filesystem::path()};   // follows commonFile_ (made by loadCommon)
  int commonTicks_ = 0;                              // timer ticks since the last look at commonFile_
  bool handwrittenValues_ = true;
  Behaviour behaviour_;                              // the decor's behaviour settings, as last seen
  VSTGUI::CTextEdit* tapeEdit_ = nullptr;
  int tapeEditSlot_ = -1;
  FairyTapes::Ui::TapeFontId tapeFont_ = FairyTapes::Ui::TapeFontId::Zeyada;
  std::array<FairyTapes::Ui::MeterBar*, kMeterRowCount> bars_{};
  std::array<FairyTapes::Ui::ClipLed*, kClipCount> clips_{};
  DimState dim_{};

  std::vector<FairyTapes::Ui::WearMark> marks_;
  uint32_t marksSeed_ = 0;
  FairyTapes::Ui::WearLevel marksLevel_ = FairyTapes::Ui::WearLevel::Off;
  bool marksValid_ = false;

  Controller* owner_ = nullptr;   // the same object as getController(), when it is Pillow Talk's controller
  uint32_t seed_ = kFallbackWearSeed;
  FairyTapes::Ui::WearLevel wearLevel_ = FairyTapes::Ui::WearLevel::Light;
  uint32_t decorRevision_ = 0;
  std::vector<std::string> tapeTexts_;   // the decor's tape texts, as last seen
  std::array<float, kNumScrewViews> screwAngles_{};   // the decor's screw rotations, as last seen
  bool decorKnown_ = false;

  std::array<Steinberg::IPtr<Steinberg::Vst::Parameter>, kNumParams> watched_{};
  std::atomic<uint32_t> pending_{0};  // one bit per ParamID changed by the host
  VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace FairyTapes::PillowTalk::Ui
