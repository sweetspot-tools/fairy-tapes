/**
 * Fairy Tapes · Pillow Talk — editor behaviour without a window (build target: pillow_talk_editor_tests), for now the
 * SIZE of the window (DESIGN_SYSTEM.md, "each plug-in its own size"): 1000 x 470 times the host's content scale factor
 * times the SIZE of this plug-in's preferences (size= in PillowTalk.prefs), the SIZE row on the back, the request to the
 * host (IPlugFrame::resizeView) and what happens when the host refuses it. A real Controller is the host; EditorTest (a
 * friend of Editor) builds both sides of the panel in a container instead of a frame. The preferences live in a scratch
 * $XDG_CONFIG_HOME, never the user's. Model: Deep Throat's tests/test_editor.cpp.
 * Also the recall marks (shared fairy_ui/recall_marks.h, mandatory for every plug-in since 2026-12-04): the pen marks on
 * the knobs, MARK NOW and RECALL MARKS on the back, NOTES LAYER, Alt/Ctrl + double click, the load rule of the controller;
 * and that the SETTINGS labels and hints fit the label column (measured with the back's font).
 */
#include "controller.h"
#include "params.h"
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/editor.h"
#include "ui/editor_size.h"
#include "ui/prefs.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/flip_view.h"
#include "fairy_ui/knob_math.h"
#include "fairy_ui/rack_controls.h"
#include "fairy_ui/recall_marks_view.h"
#include "state.h"

#include "public.sdk/source/common/memorystream.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/coffscreencontext.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"
#if SMTG_OS_LINUX
#include "vstgui/lib/platform/linux/linuxfactory.h"
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// The SDK's VSTGUI init hook asks the module for its factory; there is none in this test.
extern "C" Steinberg::IPluginFactory* GetPluginFactory() { return nullptr; }
void* moduleHandle = nullptr;   // normally set by the platform module entry point

namespace FairyTapes::PillowTalk::Ui {

// What the tests may reach inside the editor.
struct EditorTest {
  // Both sides of the panel in a container, as open() does in the frame.
  static VSTGUI::SharedPointer<VSTGUI::CViewContainer> buildSides(Editor& ed) {
    auto root = VSTGUI::makeOwned<VSTGUI::CViewContainer>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    ed.refreshDecor();
    ed.createSides(root);
    return root;
  }
  // Removes the views, as close() does.
  static void destroy(Editor& ed, VSTGUI::CViewContainer* root) {
    ed.unwatchParameters();
    ed.closeTapeEdit(false);
    ed.flip_.reset();
    root->removeAll(true);
    ed.resetViewPointers();
  }
  static FairyTapes::Ui::BackView* back(const Editor& ed) { return ed.back_; }
  static const Prefs& prefs(const Editor& ed) { return ed.prefs_; }
  static void tick(Editor& ed) { ed.onTimer(); }
  static void loadAppearance(Editor& ed, const std::filesystem::path& file) { ed.loadAppearance(file); }
  // What open() does with the preferences (Wear and the fonts again, never SIZE).
  static void reloadAppearanceOnOpen(Editor& ed) { ed.reloadAppearanceOnOpen(); }
  // The size the window has now (the preference may be ahead of it when the host refused).
  static EditorSize appliedSize(const Editor& ed) { return ed.size_; }
  // A frame that was never opened (no window): the editor zooms it as it zooms the real one.
  static void setFrame(Editor& ed, VSTGUI::CFrame* frame) { ed.frame = frame; }
  // Gives the editor the host's IPlugFrame (nullptr takes it away), as the host does through IPlugView::setFrame.
  static Steinberg::tresult setPlugFrame(Editor& ed, Steinberg::IPlugFrame* frame) {
    return static_cast<Steinberg::IPlugView&>(ed).setFrame(frame);
  }
  static FairyTapes::Ui::RecallMarksView* recallView(const Editor& ed) { return ed.recallView_; }
  static FairyTapes::Ui::NormalizedControl* control(const Editor& ed, Steinberg::Vst::ParamID id) { return ed.controls_[id]; }
  // Every parameter from the controller, as the timer does for the host's changes.
  static void syncAll(Editor& ed) {
    for (Steinberg::Vst::ParamID id = 0; id < kNumParams; ++id) ed.syncFromController(id);
  }
};

} // namespace FairyTapes::PillowTalk::Ui

using namespace FairyTapes::PillowTalk;
using namespace FairyTapes::PillowTalk::Ui;

namespace {
int g_failed = 0, g_passed = 0;
Controller* g_ctl = nullptr;
std::filesystem::path g_prefsHome;   // the scratch $XDG_CONFIG_HOME: an editor made here never reads the user's file

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)
#define RUN_TEST(fn) do { const int before = g_failed; fn(); if (g_failed == before) ++g_passed; } while(0)

// The decor of the controller with no recall marks, Auto (a fresh instance); the parameters at their defaults.
void resetRecall() {
  Decor d = g_ctl->decor();
  d.recall = {};
  d.behaviour.recallMode = 0;
  g_ctl->editDecor(d);
  double p[kNumParams];
  loadDefaults(p);
  for (int i = 0; i < (int)kNumParams; ++i) g_ctl->setParamNormalized(static_cast<Steinberg::Vst::ParamID>(i), p[i]);
}

// The plug-in's preferences file in the scratch folder.
std::filesystem::path userPrefsFile() { return g_prefsHome / "FairyTapes" / "PillowTalk.prefs"; }
void writePrefs(const std::filesystem::path& file, const std::string& text) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}
std::string fileText(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
// The window size the editor reports to the host.
Steinberg::ViewRect windowOf(Editor& ed) {
  Steinberg::ViewRect r{};
  ed.getSize(&r);
  return r;
}

VSTGUI::CRect boxRect(const FairyTapes::Ui::BackBox& b) { return VSTGUI::CRect(b.x, b.y, b.x + b.w, b.y + b.h); }

// The child of `c` of type T whose rectangle is `r` (nullptr when there is none).
template <class T>
T* childAt(VSTGUI::CViewContainer* c, const VSTGUI::CRect& r) {
  T* found = nullptr;
  c->forEachChild([&](VSTGUI::CView* v) {
    if (auto* t = dynamic_cast<T*>(v); t && !found && v->getViewSize() == r) found = t;
  });
  return found;
}

bool leftClick(VSTGUI::CView* v, VSTGUI::CPoint p) {
  return v && v->onMouseDown(p, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventHandled;
}

// The segmented row of SETTINGS item `key` on the back (nullptr when there is none), where the back's layout puts it.
FairyTapes::Ui::SegmentRow* settingRow(FairyTapes::Ui::BackView* back, int key) {
  const auto& items = back->content().items;
  const int i = FairyTapes::Ui::findItem(back->content(), key);
  if (i < 0) return nullptr;
  const auto box = FairyTapes::Ui::itemControlBox(items[static_cast<std::size_t>(i)],
                                                  FairyTapes::Ui::itemRow(items, static_cast<std::size_t>(i)), back->layout());
  return childAt<FairyTapes::Ui::SegmentRow>(back, boxRect(box));
}

// A click on option `index` of a SETTINGS choice row.
bool chooseOption(FairyTapes::Ui::BackView* back, int key, int index) {
  auto* row = settingRow(back, key);
  if (!row) return false;
  const VSTGUI::CRect r = row->getViewSize();
  const int n = static_cast<int>(back->content().items[static_cast<std::size_t>(FairyTapes::Ui::findItem(back->content(), key))].options.size());
  return leftClick(row, VSTGUI::CPoint(r.left + r.getWidth() * (index + 0.5) / n, r.getCenter().y));
}

// The host's side of the view: records every resize request and accepts or refuses it.
class FakePlugFrame : public Steinberg::IPlugFrame {
public:
  bool accept = true;
  std::vector<Steinberg::ViewRect> requests;
  int refs = 0;
  Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView*, Steinberg::ViewRect* r) override {
    if (r) requests.push_back(*r);
    return accept ? Steinberg::kResultTrue : Steinberg::kResultFalse;
  }
  Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
    QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::IPlugFrame)
    QUERY_INTERFACE(iid, obj, Steinberg::IPlugFrame::iid, Steinberg::IPlugFrame)
    *obj = nullptr;
    return Steinberg::kNoInterface;
  }
  Steinberg::uint32 PLUGIN_API addRef() override { return static_cast<Steinberg::uint32>(++refs); }
  Steinberg::uint32 PLUGIN_API release() override { return static_cast<Steinberg::uint32>(--refs); }
};

// SIZE 90 gives 900 x 423, times a host factor of 2 gives 1800 x 846; the size constraint answers only that size. A
// missing file gives SIZE 100.
void test_window_size_from_prefs_and_host_factor() {
  const auto file = g_prefsHome / "size90" / "PillowTalk.prefs";
  writePrefs(file, "size=90\n");
  Editor ed(g_ctl);
  EditorTest::loadAppearance(ed, file);
  ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S90);
  ASSERT_TRUE(windowOf(ed).getWidth() == 900 && windowOf(ed).getHeight() == 423);
  ASSERT_TRUE(ed.setContentScaleFactor(2.0f) == Steinberg::kResultTrue);
  ASSERT_TRUE(windowOf(ed).getWidth() == 1800 && windowOf(ed).getHeight() == 846);
  Steinberg::ViewRect asked(0, 0, 1000, 470);
  ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue);
  ASSERT_TRUE(asked.getWidth() == 1800 && asked.getHeight() == 846);
  EditorTest::loadAppearance(ed, g_prefsHome / "missing" / "PillowTalk.prefs");
  ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S100);
  ASSERT_TRUE(windowOf(ed).getWidth() == 2000 && windowOf(ed).getHeight() == 940);
}

// The editor made through the controller reads the SIZE of the user's preferences file (here the scratch one), so the
// host's first getSize is the window it will open.
void test_created_view_reads_size() {
  writePrefs(userPrefsFile(), "size=125\n");
  Steinberg::IPlugView* view = g_ctl->createView(Steinberg::Vst::ViewType::kEditor);
  std::filesystem::remove(userPrefsFile());
  ASSERT_TRUE(view != nullptr);
  Steinberg::ViewRect r{};
  const bool ok = view->getSize(&r) == Steinberg::kResultOk;
  const int refs = static_cast<int>(view->release());
  ASSERT_TRUE(ok && r.getWidth() == 1250 && r.getHeight() == 588);   // 470 x 1.25 = 587.5, rounded
  ASSERT_TRUE(refs == 0);
}

// The back is built with Pillow Talk's own geometry (six APPEARANCE rows) and shows the SIZE row with the saved choice.
void test_back_has_size_row_on_own_layout() {
  const auto file = g_prefsHome / "pt_layout" / "PillowTalk.prefs";
  writePrefs(file, "size=75\n");
  Editor ed(g_ctl);
  EditorTest::loadAppearance(ed, file);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  ASSERT_TRUE(back->layout().rowStep == kBackLayout.rowStep && back->layout().appearance.h == kBackLayout.appearance.h);
  ASSERT_TRUE(settingRow(back, kSetSize) != nullptr && back->selected(kSetSize) == 0);
  ASSERT_TRUE(settingRow(back, kSetWear) != nullptr);
  EditorTest::destroy(ed, root);
}

// SIZE on the back reaches the window at once: the host is asked (IPlugFrame::resizeView) for the new size, the frame's
// zoom follows, size= is written to the plug-in's own file; the host factor multiplies; the same choice asks nothing.
void test_size_change_resizes_window() {
  namespace fs = std::filesystem;
  const fs::path dir = g_prefsHome / "pt_size_ok";
  const fs::path file = dir / "FairyTapes" / "PillowTalk.prefs";
  fs::remove_all(dir);
  FakePlugFrame host;
  {
    Editor ed(g_ctl);
    EditorTest::loadAppearance(ed, file);   // no file: 100 %
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, &host) == Steinberg::kResultTrue);
    auto root = EditorTest::buildSides(ed);
    auto* frame = new VSTGUI::CFrame(VSTGUI::CRect(0, 0, 1000, 470), &ed);
    EditorTest::setFrame(ed, frame);
    FairyTapes::Ui::BackView* back = EditorTest::back(ed);
    ASSERT_TRUE(back != nullptr && back->selected(kSetSize) == 2 && windowOf(ed).getWidth() == 1000);
    ASSERT_TRUE(chooseOption(back, kSetSize, 1));   // 90 %
    ASSERT_TRUE(host.requests.size() == 1 && host.requests[0].getWidth() == 900 && host.requests[0].getHeight() == 423);
    ASSERT_TRUE(windowOf(ed).getWidth() == 900 && windowOf(ed).getHeight() == 423);
    Steinberg::ViewRect asked{};
    ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue && asked.getWidth() == 900 && asked.getHeight() == 423);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 0.9) < 1e-9 && std::fabs(frame->getWidth() - 900) < 1e-6);
    ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S90 && back->selected(kSetSize) == 1);
    ASSERT_TRUE(loadPrefs(file).size == EditorSize::S90 && fileText(file).find("size=90") != std::string::npos);
    ASSERT_TRUE(ed.setContentScaleFactor(1.5f) == Steinberg::kResultTrue);   // the host factor and SIZE multiply
    ASSERT_TRUE(host.requests.size() == 2 && host.requests[1].getWidth() == 1350 && host.requests[1].getHeight() == 635);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3));   // 125 %
    ASSERT_TRUE(host.requests.size() == 3 && host.requests[2].getWidth() == 1875 && host.requests[2].getHeight() == 881);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 1.875) < 1e-9 && fileText(file).find("size=125") != std::string::npos);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3) && host.requests.size() == 3);   // the same choice again asks nothing
    EditorTest::destroy(ed, root);
    EditorTest::setFrame(ed, nullptr);
    frame->forget();
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, nullptr) == Steinberg::kResultTrue);
  }
  ASSERT_TRUE(host.refs == 0);
  std::error_code ec;
  fs::remove_all(dir, ec);
}

// The host refuses the new size: the window keeps its size and its frame zoom, the choice is still saved (the next editor
// opens with it), another setting does not ask again, and a later request the host accepts goes through.
void test_size_change_refused_by_host() {
  namespace fs = std::filesystem;
  const fs::path dir = g_prefsHome / "pt_size_refused";
  const fs::path file = dir / "FairyTapes" / "PillowTalk.prefs";
  fs::remove_all(dir);
  FakePlugFrame host;
  host.accept = false;
  {
    Editor ed(g_ctl);
    EditorTest::loadAppearance(ed, file);
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, &host) == Steinberg::kResultTrue);
    auto root = EditorTest::buildSides(ed);
    auto* frame = new VSTGUI::CFrame(VSTGUI::CRect(0, 0, 1000, 470), &ed);
    EditorTest::setFrame(ed, frame);
    FairyTapes::Ui::BackView* back = EditorTest::back(ed);
    ASSERT_TRUE(back != nullptr);
    ASSERT_TRUE(chooseOption(back, kSetSize, 3));   // 125 %: the host says no
    ASSERT_TRUE(host.requests.size() == 1 && host.requests[0].getWidth() == 1250 && host.requests[0].getHeight() == 588);
    ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && windowOf(ed).getHeight() == 470);
    Steinberg::ViewRect asked{};
    ASSERT_TRUE(ed.checkSizeConstraint(&asked) == Steinberg::kResultTrue && asked.getWidth() == 1000 && asked.getHeight() == 470);
    ASSERT_TRUE(std::fabs(frame->getTransform().m11 - 1.0) < 1e-9 && std::fabs(frame->getWidth() - 1000) < 1e-6);
    ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S100);
    ASSERT_TRUE(EditorTest::prefs(ed).size == EditorSize::S125 && back->selected(kSetSize) == 3);   // the choice stands
    ASSERT_TRUE(loadPrefs(file).size == EditorSize::S125);
    EditorTest::tick(ed);
    ASSERT_TRUE(chooseOption(back, kSetWear, back->selected(kSetWear) == 0 ? 1 : 0));   // another setting: not asked again
    ASSERT_TRUE(chooseOption(back, kSetDisplayWindow, 0));                              // a behaviour setting neither
    ASSERT_TRUE(host.requests.size() == 1 && loadPrefs(file).size == EditorSize::S125);
    ASSERT_TRUE(ed.setContentScaleFactor(2.0f) == Steinberg::kResultTrue);   // a refused host factor: the window stays
    ASSERT_TRUE(host.requests.size() == 2 && windowOf(ed).getWidth() == 1000 && std::fabs(frame->getTransform().m11 - 1.0) < 1e-9);
    Editor next(g_ctl);   // the next editor opens with the saved size
    EditorTest::loadAppearance(next, file);
    ASSERT_TRUE(windowOf(next).getWidth() == 1250 && EditorTest::appliedSize(next) == EditorSize::S125);
    host.accept = true;
    ASSERT_TRUE(chooseOption(back, kSetSize, 1));   // 90 %, accepted
    ASSERT_TRUE(host.requests.size() == 3 && host.requests[2].getWidth() == 900);
    ASSERT_TRUE(windowOf(ed).getWidth() == 900 && std::fabs(frame->getTransform().m11 - 0.9) < 1e-9 && loadPrefs(file).size == EditorSize::S90);
    EditorTest::destroy(ed, root);
    EditorTest::setFrame(ed, nullptr);
    frame->forget();
    ASSERT_TRUE(EditorTest::setPlugFrame(ed, nullptr) == Steinberg::kResultTrue);
  }
  ASSERT_TRUE(host.refs == 0);
  std::error_code ec;
  fs::remove_all(dir, ec);
}

// open() reads Wear and the fonts again but never SIZE: the window was fixed when the editor was made (the host knows it).
void test_open_does_not_reread_size() {
  std::filesystem::remove(userPrefsFile());
  Editor ed(g_ctl);
  ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && EditorTest::appliedSize(ed) == EditorSize::S100);
  writePrefs(userPrefsFile(), "size=125\nwear=Heavy\n");
  EditorTest::reloadAppearanceOnOpen(ed);
  std::filesystem::remove(userPrefsFile());
  ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && windowOf(ed).getHeight() == 470);
  ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S100 && EditorTest::prefs(ed).size == EditorSize::S100);
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy);   // the rest is read again
}

// The pen marks on the front: none on a fresh instance; MARK NOW (back, BEHAVIOUR) marks the current values; a knob moved
// away shows its mark (2 % of the travel); knobs only; a knob hidden by SYNC shows none; NOTES LAYER HIDE hides them all.
void test_recall_marks_on_the_front() {
  std::filesystem::remove(userPrefsFile());
  resetRecall();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::syncAll(ed);
  FairyTapes::Ui::RecallMarksView* marks = EditorTest::recallView(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(marks != nullptr && back != nullptr && marks->isVisible());   // NOTES LAYER: SHOW by default
  int knobs = 0;
  for (const ControlSpec& c : kControls) {
    bool listed = false;
    for (const auto& k : marks->knobs()) {
      if (k.id != static_cast<int>(c.id)) continue;
      listed = true;
      ASSERT_TRUE(k.cx == knobCentreX(c) && k.cy == knobCentreY(c) && k.capRadius == c.capRadius);   // on the cap's scale
    }
    ASSERT_TRUE(listed == (c.kind == Kind::Knob));   // knobs only
    if (c.kind == Kind::Knob) ++knobs;
  }
  ASSERT_TRUE(static_cast<int>(marks->knobs().size()) == knobs);

  g_ctl->setParamNormalized(kFeedback, 0.3);
  EditorTest::syncAll(ed);
  ASSERT_TRUE(!marks->markShown(kFeedback));   // a fresh instance has no marks
  const int mark = FairyTapes::Ui::findItem(back->content(), kSetMarkNow);
  ASSERT_TRUE(mark >= 0 && back->content().items[static_cast<std::size_t>(mark)].onPress);
  back->content().items[static_cast<std::size_t>(mark)].onPress();   // MARK NOW
  ASSERT_TRUE(g_ctl->decor().recall.valid && g_ctl->decor().recall.values[kFeedback] == 0.3);
  ASSERT_TRUE(!marks->markShown(kFeedback));
  g_ctl->setParamNormalized(kFeedback, 0.31);   // under 2 %
  EditorTest::syncAll(ed);
  ASSERT_TRUE(!marks->markShown(kFeedback));
  g_ctl->setParamNormalized(kFeedback, 0.6);
  g_ctl->setParamNormalized(kBypass, 1.0);      // a button: never a mark
  EditorTest::syncAll(ed);
  ASSERT_TRUE(marks->markShown(kFeedback) && !marks->markShown(kBypass));

  // Alt/Ctrl + double click: back to the mark while it shows, else the plain double click
  auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kFeedback));
  ASSERT_TRUE(knob != nullptr && knob->altDoubleClickTarget);
  float v = -1.f;
  ASSERT_TRUE(knob->altDoubleClickTarget(v) && std::fabs(v - 0.3f) < 1e-6f);
  auto* still = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kTone));
  ASSERT_TRUE(still != nullptr && still->altDoubleClickTarget && !still->altDoubleClickTarget(v));

  // a moved user edit through the knob (valueChanged) updates the mark at once
  knob->setValueNormalized(0.3f);
  ed.valueChanged(knob);
  ASSERT_TRUE(!marks->markShown(kFeedback));

  // SYNC hides TIME: its mark goes with it
  g_ctl->setParamNormalized(kTimeMs, 0.9);
  EditorTest::syncAll(ed);
  ASSERT_TRUE(marks->markShown(kTimeMs));
  g_ctl->setParamNormalized(kTimeSync, 1.0);
  EditorTest::syncAll(ed);
  ASSERT_TRUE(!marks->markShown(kTimeMs));
  g_ctl->setParamNormalized(kTimeSync, 0.0);
  EditorTest::syncAll(ed);
  ASSERT_TRUE(marks->markShown(kTimeMs));

  // NOTES LAYER: HIDE hides the marks, SHOW brings them back (a preference, saved in the user's file)
  ASSERT_TRUE(chooseOption(back, kSetNotes, 0));
  ASSERT_TRUE(!marks->isVisible() && !EditorTest::prefs(ed).notes);
  ASSERT_TRUE(chooseOption(back, kSetNotes, 1));
  ASSERT_TRUE(marks->isVisible());
  EditorTest::destroy(ed, root);
  std::filesystem::remove(userPrefsFile());
  resetRecall();
}

// RECALL MARKS on the back goes to the instance (saved with the project); marks changed elsewhere (a state, the processor)
// reach the front on the timer.
void test_recall_mode_and_marks_from_the_controller() {
  resetRecall();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::syncAll(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  FairyTapes::Ui::RecallMarksView* marks = EditorTest::recallView(ed);
  ASSERT_TRUE(back != nullptr && marks != nullptr && back->selected(kSetRecallMode) == 0);
  ASSERT_TRUE(chooseOption(back, kSetRecallMode, 1));
  ASSERT_TRUE(g_ctl->decor().behaviour.recallMode == 1 && back->selected(kSetRecallMode) == 1);
  Decor d = g_ctl->decor();
  d.recall.valid = true;
  d.recall.values.fill(0.0);
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(marks->markShown(kMix));   // MIX at its default (not 0) now sits away from its mark
  d.behaviour.recallMode = 0;            // undo / a state: the back follows
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0);
  EditorTest::destroy(ed, root);
  resetRecall();
}

// The controller's load rule (setComponentState): Auto marks the values just loaded, Manual keeps the saved marks.
void test_controller_marks_at_project_load() {
  Controller ctl;
  ctl.initialize(nullptr);
  PluginState s;
  defaultState(s);
  s.decor.seed = 5;
  s.params[kMix] = 0.2;
  s.decor.recall.valid = true;
  s.decor.recall.values.fill(0.7);
  for (uint32_t mode : {0u, 1u}) {
    s.decor.behaviour.recallMode = mode;
    std::vector<uint8_t> bytes;
    serializeState(s, bytes);
    auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    ASSERT_TRUE(ctl.setComponentState(stream) == Steinberg::kResultOk);
    stream->release();
    const Decor d = ctl.decor();
    ASSERT_TRUE(d.recall.valid && d.behaviour.recallMode == mode);
    ASSERT_TRUE(d.recall.values[kMix] == (mode == 0 ? 0.2 : 0.7));
  }
  ctl.terminate();
}

// SETTINGS: every label (13 px) and hint (10 px, bold Arial as BackView draws them) ends before its row's control, so a
// hint never runs under the controls of its row or the next one.
void test_settings_text_fits_the_label_column() {
  const auto content = backContent(Prefs{}, Behaviour{});
  auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(100, 100), 1.0);
  ASSERT_TRUE(ctx != nullptr);
  ctx->beginDraw();
  bool fits = true;
  for (std::size_t i = 0; i < content.items.size(); ++i) {
    const auto& it = content.items[i];
    const double x0 = FairyTapes::Ui::labelX(it.column, kBackLayout);
    const auto box = FairyTapes::Ui::itemControlBox(it, FairyTapes::Ui::itemRow(content.items, i), kBackLayout);
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 13, VSTGUI::kBoldFace));
    const double label = ctx->getStringWidth(it.label.c_str());
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 10, VSTGUI::kBoldFace));
    const double hint = it.hint.empty() ? 0.0 : ctx->getStringWidth(it.hint.c_str());
    if (x0 + std::max(label, hint) + 6 > box.x) {
      std::fprintf(stderr, "  %s: label %.0f px, hint \"%s\" %.0f px, room %.0f px\n", it.label.c_str(), label, it.hint.c_str(),
                   hint, box.x - x0 - 6);
      fits = false;
    }
  }
  ctx->endDraw();
  ASSERT_TRUE(fits);
}

} // namespace

// Counts the edits the editor sends to the host through the controller.
struct EditCounter : Steinberg::Vst::IComponentHandler {
  int begins = 0, performs = 0, ends = 0;
  Steinberg::Vst::ParamID lastId = 0xffffffffu;
  void reset() { begins = performs = ends = 0; lastId = 0xffffffffu; }
  Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID) override { ++begins; return Steinberg::kResultOk; }
  Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue) override {
    ++performs;
    lastId = id;
    return Steinberg::kResultOk;
  }
  Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID) override { ++ends; return Steinberg::kResultOk; }
  Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32) override { return Steinberg::kResultOk; }
  Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
    QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::Vst::IComponentHandler)
    QUERY_INTERFACE(iid, obj, Steinberg::Vst::IComponentHandler::iid, Steinberg::Vst::IComponentHandler)
    *obj = nullptr;
    return Steinberg::kNoInterface;
  }
  Steinberg::uint32 PLUGIN_API addRef() override { return 1000; }
  Steinberg::uint32 PLUGIN_API release() override { return 1000; }
};

// The mouse wheel over a knob, sent through both sides of the panel as the frame sends it (nothing above the knobs takes
// it): every knob moves kWheelStep per notch, Shift a tenth of it, each notch one host edit (begin, perform, end); dimmed
// by BYPASS the knobs stay operable, as by the drag.
void test_wheel_turns_every_knob() {
  std::filesystem::remove(userPrefsFile());
  resetRecall();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::syncAll(ed);
  EditCounter host;
  g_ctl->setComponentHandler(&host);
  auto wheelAt = [&](FairyTapes::Ui::RackKnob* knob, double notches, bool shift) {
    VSTGUI::MouseWheelEvent e;
    e.mousePosition = knob->center();   // the front sits at the origin of the root
    e.deltaY = notches;
    if (shift) e.modifiers.add(VSTGUI::ModifierKey::Shift);
    root->dispatchEvent(e);
    return e.consumed;
  };
  int knobs = 0;
  for (const bool bypass : {false, true}) {
    g_ctl->setParamNormalized(kBypass, bypass ? 1.0 : 0.0);
    for (const ControlSpec& c : kControls) {
      if (c.kind != Kind::Knob) continue;
      auto* knob = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, c.id));
      ASSERT_TRUE(knob != nullptr);
      g_ctl->setParamNormalized(c.id, 0.5);
      EditorTest::syncAll(ed);
      if (!knob->isVisible()) continue;
      ASSERT_TRUE(knob->isDimmed() == bypass);
      if (!bypass) ++knobs;
      host.reset();
      if (!wheelAt(knob, 1, false)) std::fprintf(stderr, "  knob %u: the wheel did not reach it\n", (unsigned)c.id);
      ASSERT_TRUE(host.begins == 1 && host.performs == 1 && host.ends == 1 && host.lastId == c.id);
      ASSERT_TRUE(std::fabs(g_ctl->getParamNormalized(c.id) - (0.5 + FairyTapes::Ui::kWheelStep)) < 1e-6);
      ASSERT_TRUE(wheelAt(knob, -1, true));   // Shift: fine
      ASSERT_TRUE(host.begins == 2 && host.performs == 2 && host.ends == 2);
      ASSERT_TRUE(std::fabs(g_ctl->getParamNormalized(c.id) -
                            (0.5 + FairyTapes::Ui::kWheelStep * (1.0 - FairyTapes::Ui::kFineDragFactor))) < 1e-6);
    }
  }
  ASSERT_TRUE(knobs >= 5);

  // SYNC hides TIME (the note values take its place): the wheel there does not reach the hidden knob
  auto* time = dynamic_cast<FairyTapes::Ui::RackKnob*>(EditorTest::control(ed, kTimeMs));
  ASSERT_TRUE(time != nullptr);
  g_ctl->setParamNormalized(kTimeMs, 0.5);
  g_ctl->setParamNormalized(kTimeSync, 1.0);
  EditorTest::syncAll(ed);
  ASSERT_TRUE(!time->isVisible());
  host.reset();
  wheelAt(time, 1, false);
  ASSERT_TRUE(host.performs == 0 && std::fabs(g_ctl->getParamNormalized(kTimeMs) - 0.5) < 1e-9);
  g_ctl->setParamNormalized(kTimeSync, 0.0);
  g_ctl->setComponentHandler(nullptr);
  EditorTest::destroy(ed, root);
  resetRecall();
}

int main() {
  // The editor reads its SIZE (and the rest of the preferences) when it is made: a scratch folder, never the user's.
  char scratch[] = "/tmp/pillow_talk_editor_XXXXXX";
  if (!mkdtemp(scratch)) {
    std::fprintf(stderr, "mkdtemp failed\n");
    return 1;
  }
  g_prefsHome = scratch;
  setenv("XDG_CONFIG_HOME", scratch, 1);
  VSTGUI::init(nullptr);
#if SMTG_OS_LINUX
  if (auto* lf = VSTGUI::getPlatformFactory().asLinuxFactory()) lf->setResourcePath("/nonexistent/");   // no grain tile
#endif
  Controller ctl;
  ctl.initialize(nullptr);
  {
    Decor d;
    d.seed = 0x51u;   // a fixed instance seed
    ctl.editDecor(d);
  }
  g_ctl = &ctl;
  RUN_TEST(test_window_size_from_prefs_and_host_factor);
  RUN_TEST(test_created_view_reads_size);
  RUN_TEST(test_back_has_size_row_on_own_layout);
  RUN_TEST(test_size_change_resizes_window);
  RUN_TEST(test_size_change_refused_by_host);
  RUN_TEST(test_open_does_not_reread_size);
  RUN_TEST(test_recall_marks_on_the_front);
  RUN_TEST(test_recall_mode_and_marks_from_the_controller);
  RUN_TEST(test_controller_marks_at_project_load);
  RUN_TEST(test_settings_text_fits_the_label_column);
  RUN_TEST(test_wheel_turns_every_knob);
  ctl.terminate();
  g_ctl = nullptr;
  VSTGUI::exit();
  std::error_code ec;
  std::filesystem::remove_all(g_prefsHome, ec);
  std::printf("pillow_talk_editor_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
