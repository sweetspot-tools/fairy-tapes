// Hotline GUI: the plugin editor (1000 x 470 rack panel, views built in code, no .uidesc), front side.
// Layers from the bottom (docs/DESIGN_SYSTEM.md): panel (PanelView) / silkscreen (SilkscreenView) / wear (WearView,
// lets clicks through) and paper tapes (TapeView) / screws (FairyTapes::Ui::ScrewView) / controls, level meters and clip
// LEDs. Every persistent parameter is bound to one control (ui/layout.h). User gestures go to the controller as
// beginEdit / performEdit / endEdit; host-side changes (automation, presets, undo) arrive as Parameter dependents and are
// applied on the UI timer, which also reads the processor's display parameters (peaks, clip flags).
// Wear: the seed comes from the instance decor (Controller::decor, saved in the state), the level from the user
// preferences common to the suite (Common.prefs, fairy_ui/common_prefs.h, read when the editor is made and opens; any
// problem -> defaults). The panel marks and the control wear (caps and faces, fairy_ui/control_wear.h) are regenerated only
// when one of the two changes (the timer polls Controller::decorRevision); setWearLevel changes the level live.
// Common preferences (spec 2026-12-18-common-prefs-design.md): wear, notes layer, tape font, values font and RECALL MARKS
// are read from Common.prefs (loadCommon: loadCommonPrefsMigrated, so the choices of older versions are taken over for
// each key still absent from Common.prefs) and followed while the editor lives: about once a second (kCommonPollTicks
// timer ticks) a CommonPrefsWatcher looks at the file and what another instance or plug-in changed is applied (pollCommon).
// A choice on the back writes only its own
// key (updateCommonPrefs) and applies to this editor even when the file cannot be written.
// Paper tapes (between the wear and the screws): placed by layoutFromSeed (ui/decor.h) for the seed and the Wear level,
// written in the tape font of the common preferences; a click opens a text field (at most 14 characters, Enter or leaving the
// field confirms, Escape cancels) and the text goes to the instance decor (Controller::editDecor).
// Corner screws (over the wear and the tapes, below the controls): look from the seed (ui/screw_angles.h, the same as the
// other plug-ins'), the missing one shows only its hole; dragging turns a screw and the end of the drag stores the
// user's rotation in the instance decor (Controller::editDecor, project marked dirty once).
// The back of the panel (SETTINGS, DEVICES, ROUTING, CREDITS; shared FairyTapes::Ui::BackView, contents from ui/back_settings.h)
// sits beside the front in the frame. "BACK ->" at the right of the header turns the panel (FairyTapes::Ui::PanelFlip, about
// 0.8 s), "<- BACK" turns it again; only the side that is shown takes clicks. The back has its own wear (the seed with another
// salt, the same level) and the four corner screws (turning one turns it on both sides). The appearance rows of SETTINGS and
// RECALL MARKS are stored in the common preferences and applied live, SIZE in this plug-in's own (ui/prefs.h); the last tab
// is remembered while the editor is open.
// Recall marks (shared FairyTapes::Ui::RecallMarksView, over the wear and below the tapes, screws and controls; mandatory
// for every plug-in, DESIGN_SYSTEM.md 2026-12-04; model: Pillow Talk's editor): a blue pen mark on the scale of every knob
// that moved by 2 % or more from the value it had at the project load (RECALL MARKS AUTO) or at the last MARK NOW (back,
// BEHAVIOUR); the marks live in the instance decor (Controller::decor, state v3), MARK NOW stores the current values there
// (Controller::editDecor). Knobs only. NOTES LAYER (APPEARANCE, a common preference) shows or hides them; RECALL MARKS is a
// common preference too (the mode the processor and the controller use at the next project load, never the instance's). Alt/Ctrl + double click
// on a knob returns it to its mark while the mark shows (AnalogKnob::altDoubleClickTarget), else the plain double click
// gives the default.
// Window: 1000 x 470 logical px times the host's content scale factor (IPlugViewContentScaleSupport) times the SIZE of
// this plug-in's preferences (ui/prefs.h, Hotline.prefs, key size=75|90|100|125; the SIZE row of SETTINGS), read when the
// view is made; the frame is zoomed by the same factor, so the views keep their logical coordinates. checkSizeConstraint
// accepts only that size. A new host factor, or a new SIZE chosen on the back, while the views are shown asks the host for
// the new window (IPlugFrame::resizeView); if the host refuses, the window keeps its size and zoom (SIZE: the choice is
// still saved and applies the next time the editor is made). open() reads the common preferences again, never SIZE.
// Model: Deep Throat's and Happy Ending's editors.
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

namespace FairyTapes::Hotline {
class Controller;
}

namespace FairyTapes::Hotline::Ui {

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

  // Wear used when the controller is not Hotline's (cannot happen in the plug-in) or before open().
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

  // Wear level (SETTINGS on the back, Task 8b): panel marks, control wear and tapes change without rebuilding the window.
  void setWearLevel(FairyTapes::Ui::WearLevel level);
  FairyTapes::Ui::WearLevel wearLevel() const { return wearLevel_; }
  uint32_t wearSeed() const { return seed_; }
  // Tape font (SETTINGS on the back): the writing on the tapes changes in place.
  void setTapeFont(FairyTapes::Ui::TapeFontId font);
  FairyTapes::Ui::TapeFontId tapeFont() const { return tapeFont_; }
  // Values font (SETTINGS on the back): the yellow values under the knobs, handwritten or plain.
  void setHandwrittenValues(bool on);
  bool handwrittenValues() const { return handwrittenValues_; }

private:
  friend struct EditorPreview;
  friend struct EditorTest;

  // Both sides of the panel in `host` (the frame; the tests pass a container): the front with the views, the hidden back
  // and the turn between them, its snapshots at the window's zoom.
  void createSides(VSTGUI::CViewContainer* host);
  void createViews(VSTGUI::CViewContainer* parent);
  void resetViewPointers();
  void watchParameters();
  void unwatchParameters();
  void onTimer();
  void updateDisplays();
  void clearClips();
  // Copies the controller value into the control and applies the side effects (value text, dimming).
  void syncFromController(Steinberg::Vst::ParamID id);
  void applySideEffects(Steinberg::Vst::ParamID id, double norm);
  void refreshDimming();
  // Marks for a seed and level, regenerated only when one of them changes.
  const std::vector<FairyTapes::Ui::WearMark>& wearMarks(uint32_t seed, FairyTapes::Ui::WearLevel level);
  // Seed, screw rotations and tape texts from the controller's decor; regenerates the wear when the seed changed.
  void refreshDecor();
  void applyWear();
  void applyControlWear();
  // Tape views for the current seed and Wear level (removed and created again), texts from tapeTexts_.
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
  // A choice on the back: stored in the common preferences (wear, notes layer, fonts, RECALL MARKS: only the key of its row)
  // or in this plug-in's own (SIZE), and applied.
  void changeSetting(int key, int index);
  // Recall marks: MARK NOW (the current values into the instance decor), the pen marks of every knob, NOTES LAYER.
  void markRecallNow();
  void updateRecallMarks();
  void applyNotesLayer();
  double currentNorm(Steinberg::Vst::ParamID id) const;
  void applyBackWear();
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
  std::filesystem::path prefsFile_;      // where this plug-in's preferences were read and SIZE is written
  std::filesystem::path commonFile_;     // Common.prefs (empty when the folder is not known)
  FairyTapes::Ui::CommonPrefs common_;   // the common preferences, as loaded, followed and changed on the back
  FairyTapes::Ui::CommonPrefsWatcher commonWatcher_{std::filesystem::path()};   // follows commonFile_ (made by loadCommon)
  int commonTicks_ = 0;                  // timer ticks since the last look at commonFile_
  FairyTapes::Ui::Skin skin_;
  std::array<FairyTapes::Ui::NormalizedControl*, kNumParams> controls_{};  // views are owned by the frame
  FairyTapes::Ui::SilkscreenView* silk_ = nullptr;
  FairyTapes::Ui::WearView* wear_ = nullptr;
  FairyTapes::Ui::RecallMarksView* recallView_ = nullptr;   // the pen marks, owned by the front
  RecallMarks recall_;                                       // the decor's recall marks, as last seen
  VSTGUI::CViewContainer* root_ = nullptr;   // the container the views were created in (the front)
  VSTGUI::CViewContainer* front_ = nullptr;  // the front side, owned by the frame
  FairyTapes::Ui::BackView* back_ = nullptr; // the back side, owned by the frame (hidden until the panel is turned)
  FairyTapes::Ui::TextLink* backLink_ = nullptr;   // "BACK ->" in the header
  FairyTapes::Ui::PanelFlip flip_;
  int backTab_ = 0;                                // the back's tab, kept while the editor is open
  std::array<FairyTapes::Ui::ScrewView*, kNumScrewViews> backScrews_{};   // the same screws on the back
  std::vector<TapeView*> tapes_;
  std::array<FairyTapes::Ui::ScrewView*, kNumScrewViews> screws_{};
  VSTGUI::CTextEdit* tapeEdit_ = nullptr;
  int tapeEditSlot_ = -1;
  std::array<FairyTapes::Ui::MeterBar*, kMeterRowCount> bars_{};
  std::array<FairyTapes::Ui::ClipLed*, kClipCount> clips_{};
  ModuleState state_{};

  Prefs prefs_;   // this plug-in's preferences (SIZE), as loaded and changed on the back
  FairyTapes::Ui::TapeFontId tapeFont_ = FairyTapes::Ui::TapeFontId::Zeyada;
  bool handwrittenValues_ = true;
  std::vector<FairyTapes::Ui::WearMark> marks_;
  uint32_t marksSeed_ = 0;
  FairyTapes::Ui::WearLevel marksLevel_ = FairyTapes::Ui::WearLevel::Off;
  bool marksValid_ = false;

  Controller* owner_ = nullptr;   // the same object as getController(), when it is Hotline's controller
  uint32_t seed_ = kFallbackWearSeed;
  FairyTapes::Ui::WearLevel wearLevel_ = FairyTapes::Ui::WearLevel::Light;
  uint32_t decorRevision_ = 0;
  std::vector<std::string> tapeTexts_;               // the decor's tape texts, as last seen
  std::array<float, kNumScrewViews> screwAngles_{};  // the decor's screw rotations, as last seen
  bool decorKnown_ = false;

  std::array<Steinberg::IPtr<Steinberg::Vst::Parameter>, kNumParams> watched_{};
  std::atomic<uint32_t> pending_{0};  // one bit per ParamID changed by the host
  VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace FairyTapes::Hotline::Ui
