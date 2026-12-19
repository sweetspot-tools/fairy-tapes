/**
 * Fairy Tapes · Pillow Talk — editor behaviour without a window (build target: pillow_talk_editor_tests), for now the
 * SIZE of the window (DESIGN_SYSTEM.md, "each plug-in its own size"): 1000 x 470 times the host's content scale factor
 * times the SIZE of this plug-in's preferences (size= in PillowTalk.prefs), the SIZE row on the back, the request to the
 * host (IPlugFrame::resizeView) and what happens when the host refuses it. A real Controller is the host; EditorTest (a
 * friend of Editor) builds both sides of the panel in a container instead of a frame. The preferences live in a scratch
 * $XDG_CONFIG_HOME, never the user's. Model: Deep Throat's tests/test_editor.cpp.
 * Also the recall marks (shared fairy_ui/recall_marks.h, mandatory for every plug-in since 2026-12-04): the pen marks on
 * the knobs, MARK NOW and RECALL MARKS on the back, NOTES LAYER, Alt/Ctrl + double click, the load rule of the controller
 * and of the processor; and that the SETTINGS labels and hints fit the label column (measured with the back's font).
 * Also the preferences common to the suite (fairy_ui/common_prefs.h, Common.prefs in the same scratch folder): the back's
 * appearance rows and RECALL MARKS write that file and not PillowTalk.prefs, an editor opens with it and follows it while
 * it is open (EditorTest::pollCommon stands for the timer), a deleted file means the defaults, an unknown folder still
 * applies the choice to the editor, and a project load takes the RECALL MARKS mode from it (processor and controller).
 */
#include "controller.h"
#include "params.h"
#include "processor.h"
#include "ui/back_layout.h"
#include "ui/back_settings.h"
#include "ui/editor.h"
#include "ui/editor_size.h"
#include "ui/prefs.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/back_widgets.h"
#include "fairy_ui/common_prefs.h"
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

#include <chrono>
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
  static const FairyTapes::Ui::CommonPrefs& common(const Editor& ed) { return ed.common_; }
  // What the timer does about once a second: the common preferences file again, what changed applied.
  static void pollCommon(Editor& ed) { ed.pollCommon(); }
  // A choice on the back, as its row reports it (also for the TAPE FONT stepper).
  static void changeSetting(Editor& ed, int key, int index) { ed.changeSetting(key, index); }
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
// The suite's common preferences file in the scratch folder (what commonPrefsPath() gives with the scratch
// $XDG_CONFIG_HOME).
std::filesystem::path commonFile() { return g_prefsHome / "FairyTapes" / "Common.prefs"; }
// No common preferences file (the defaults), and the process cache told so.
void resetCommon() {
  std::error_code ec;
  std::filesystem::remove(commonFile(), ec);
  FairyTapes::Ui::invalidateCommonPrefsCache();
}
// The common preferences file holding `text` only (the cache told so).
void writeCommon(const std::string& text) {
  std::filesystem::create_directories(commonFile().parent_path());
  std::ofstream(commonFile(), std::ios::binary | std::ios::trunc) << text;
  FairyTapes::Ui::invalidateCommonPrefsCache();
}
// Makes commonPrefsPath() return `file` for the life of the guard (an empty path removes the override): a failed ASSERT
// leaves nothing behind.
struct CommonPathOverride {
  explicit CommonPathOverride(const std::filesystem::path& file) { FairyTapes::Ui::setCommonPrefsPathOverride(file); }
  ~CommonPathOverride() { FairyTapes::Ui::setCommonPrefsPathOverride({}); }
  CommonPathOverride(const CommonPathOverride&) = delete;
  CommonPathOverride& operator=(const CommonPathOverride&) = delete;
};
// Removes `path` (a file or a folder with what it holds) when the guard goes, also after a failed ASSERT.
struct RemoveOnExit {
  std::filesystem::path path;
  explicit RemoveOnExit(std::filesystem::path p) : path(std::move(p)) {}
  ~RemoveOnExit() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
  RemoveOnExit(const RemoveOnExit&) = delete;
  RemoveOnExit& operator=(const RemoveOnExit&) = delete;
};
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
  resetCommon();
  Editor ed(g_ctl);
  ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && EditorTest::appliedSize(ed) == EditorSize::S100);
  writePrefs(userPrefsFile(), "size=125\n");
  writeCommon("wear=Heavy\n");
  EditorTest::reloadAppearanceOnOpen(ed);
  std::filesystem::remove(userPrefsFile());
  resetCommon();
  ASSERT_TRUE(windowOf(ed).getWidth() == 1000 && windowOf(ed).getHeight() == 470);
  ASSERT_TRUE(EditorTest::appliedSize(ed) == EditorSize::S100 && EditorTest::prefs(ed).size == EditorSize::S100);
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy);   // the common preferences are read again
}

// The pen marks on the front: none on a fresh instance; MARK NOW (back, BEHAVIOUR) marks the current values; a knob moved
// away shows its mark (2 % of the travel); knobs only; a knob hidden by SYNC shows none; NOTES LAYER HIDE hides them all.
void test_recall_marks_on_the_front() {
  std::filesystem::remove(userPrefsFile());
  resetCommon();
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

  // NOTES LAYER: HIDE hides the marks, SHOW brings them back (a preference, saved in the common file)
  ASSERT_TRUE(chooseOption(back, kSetNotes, 0));
  ASSERT_TRUE(!marks->isVisible() && !EditorTest::common(ed).notesShown);
  ASSERT_TRUE(chooseOption(back, kSetNotes, 1));
  ASSERT_TRUE(marks->isVisible());
  EditorTest::destroy(ed, root);
  std::filesystem::remove(userPrefsFile());
  resetCommon();
  resetRecall();
}

// Marks changed elsewhere (a state, the processor) reach the front on the timer; the mode stored in the instance decor
// (a state, an undo) does not move the RECALL MARKS row, which shows the common preference.
void test_recall_mode_and_marks_from_the_controller() {
  resetCommon();
  resetRecall();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::syncAll(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  FairyTapes::Ui::RecallMarksView* marks = EditorTest::recallView(ed);
  ASSERT_TRUE(back != nullptr && marks != nullptr && back->selected(kSetRecallMode) == 0);
  Decor d = g_ctl->decor();
  d.recall.valid = true;
  d.recall.values.fill(0.0);
  d.behaviour.recallMode = 1;   // a state saved in MANUAL: not the user's choice any more
  g_ctl->editDecor(d);
  EditorTest::tick(ed);
  ASSERT_TRUE(marks->markShown(kMix));   // MIX at its default (not 0) now sits away from its mark
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0);
  EditorTest::destroy(ed, root);
  resetRecall();
}

// The controller's load rule (setComponentState): the RECALL MARKS mode of Common.prefs decides, the mode saved in the
// state is ignored (and replaced by the common one): Auto marks the values just loaded, Manual keeps the saved marks.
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
    writeCommon(mode == 1 ? "recallMarks=Manual\n" : "recallMarks=Auto\n");
    s.decor.behaviour.recallMode = 1u - mode;   // the state says the other mode
    std::vector<uint8_t> bytes;
    serializeState(s, bytes);
    auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    ASSERT_TRUE(ctl.setComponentState(stream) == Steinberg::kResultOk);
    stream->release();
    const Decor d = ctl.decor();
    ASSERT_TRUE(d.recall.valid && d.behaviour.recallMode == mode);
    ASSERT_TRUE(d.recall.values[kMix] == (mode == 0 ? 0.2 : 0.7));
  }
  resetCommon();   // no file: Auto
  s.decor.behaviour.recallMode = 1;
  std::vector<uint8_t> bytes;
  serializeState(s, bytes);
  auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
  ASSERT_TRUE(ctl.setComponentState(stream) == Steinberg::kResultOk);
  stream->release();
  ASSERT_TRUE(ctl.decor().recall.values[kMix] == 0.2 && ctl.decor().behaviour.recallMode == 0);
  ctl.terminate();
}

// The state a processor writes (getState), read back.
bool processorState(Processor& proc, PluginState& out) {
  auto* stream = new Steinberg::MemoryStream();
  const bool ok = proc.getState(stream) == Steinberg::kResultOk;
  defaultState(out);
  const bool read = ok && deserializeState(reinterpret_cast<const uint8_t*>(stream->getData()),
                                           static_cast<size_t>(stream->getSize()), out);
  stream->release();
  return read;
}
// Loads `s` into the processor (setState).
bool loadProcessor(Processor& proc, const PluginState& s) {
  std::vector<uint8_t> bytes;
  serializeState(s, bytes);
  auto* stream = new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
  const bool ok = proc.setState(stream) == Steinberg::kResultOk;
  stream->release();
  return ok;
}

// The processor's load rule (setState) is the controller's: the mode of Common.prefs, not the one in the state. Manual
// keeps the saved marks; Auto, and a missing file, mark the values just loaded.
void test_load_uses_common_recall_mode() {
  PluginState s;
  defaultState(s);
  s.decor.seed = 9;
  s.params[kMix] = 0.2;
  s.decor.recall.valid = true;
  s.decor.recall.values.fill(0.7);
  s.decor.behaviour.recallMode = 0;   // saved in AUTO
  {
    writeCommon("recallMarks=Manual\n");
    Processor proc;
    ASSERT_TRUE(loadProcessor(proc, s));
    PluginState out;
    ASSERT_TRUE(processorState(proc, out));
    ASSERT_TRUE(out.decor.recall.valid && out.decor.recall.values[kMix] == 0.7 && out.params[kMix] == 0.2);   // kept
  }
  s.decor.behaviour.recallMode = 1;   // saved in MANUAL
  for (const char* text : {"recallMarks=Auto\n", static_cast<const char*>(nullptr)}) {
    if (text) writeCommon(text);
    else resetCommon();   // no file: Auto
    Processor proc;
    ASSERT_TRUE(loadProcessor(proc, s));
    PluginState out;
    ASSERT_TRUE(processorState(proc, out));
    ASSERT_TRUE(out.decor.recall.valid && out.decor.recall.values[kMix] == 0.2);   // the values just loaded
  }
  resetCommon();
}

// getState writes the common mode into the saved state (the format is unchanged, an older version reads it), whatever
// the instance had: here the instance was loaded in Auto and the user then chose MANUAL in another plug-in.
void test_get_state_writes_common_recall_mode() {
  resetCommon();
  PluginState s;
  defaultState(s);
  s.decor.seed = 9;
  Processor proc;
  ASSERT_TRUE(loadProcessor(proc, s));
  PluginState out;
  ASSERT_TRUE(processorState(proc, out) && out.decor.behaviour.recallMode == 0);
  ASSERT_TRUE(FairyTapes::Ui::updateCommonPrefs(commonFile(), [](FairyTapes::Ui::CommonPrefs& c) {
    c.recallMarks = FairyTapes::Ui::RecallMode::Manual;
  }));
  ASSERT_TRUE(processorState(proc, out) && out.decor.behaviour.recallMode == 1);
  resetCommon();
  ASSERT_TRUE(processorState(proc, out) && out.decor.behaviour.recallMode == 0);
}

// WEAR on the back writes Common.prefs (only its own key) and never PillowTalk.prefs; the other appearance rows too.
void test_wear_change_writes_common_file() {
  std::filesystem::remove(userPrefsFile());
  resetCommon();
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr);
  ASSERT_TRUE(chooseOption(back, kSetWear, 2));
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && back->selected(kSetWear) == 2);
  ASSERT_TRUE(FairyTapes::Ui::loadCommonPrefs(commonFile()).wear == FairyTapes::Ui::WearLevel::Heavy);
  ASSERT_TRUE(fileText(commonFile()).find("notes=") == std::string::npos);   // the keys never chosen are not written
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));   // the plug-in's own file is not written
  EditorTest::changeSetting(ed, kSetTapeFont, 2);
  ASSERT_TRUE(chooseOption(back, kSetValuesFont, 0) && chooseOption(back, kSetNotes, 0));
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.tapeFont == FairyTapes::Ui::TapeFontId::HomemadeApple && !c.handwrittenValues && !c.notesShown);
  ASSERT_TRUE(ed.tapeFont() == FairyTapes::Ui::TapeFontId::HomemadeApple && !ed.handwrittenValues());
  ASSERT_TRUE(!std::filesystem::exists(userPrefsFile()));
  EditorTest::destroy(ed, root);
  resetCommon();
}

// An editor opens with what Common.prefs says (written by another plug-in): the tape font is used and its row selected.
void test_editor_opens_with_common_values() {
  resetCommon();
  Editor ed(g_ctl);
  ASSERT_TRUE(ed.tapeFont() == FairyTapes::Ui::TapeFontId::Zeyada);
  writeCommon("tapeFont=RockSalt\nsomeday=kept\n");
  EditorTest::reloadAppearanceOnOpen(ed);
  ASSERT_TRUE(ed.tapeFont() == FairyTapes::Ui::TapeFontId::RockSalt);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(EditorTest::back(ed) != nullptr && EditorTest::back(ed)->selected(kSetTapeFont) == 1);
  EditorTest::changeSetting(ed, kSetWear, 0);   // a later choice keeps the line of a newer version
  ASSERT_TRUE(fileText(commonFile()).find("someday=kept") != std::string::npos);
  EditorTest::destroy(ed, root);
  resetCommon();
}

// Two editors (two instances, or two plug-ins): a choice in one reaches the other at its next poll, the timer polls about
// once a second (Editor::kCommonPollTicks ticks), and two choices of different rows made without a poll in between both
// stay in the file.
void test_editor_follows_the_file() {
  resetCommon();
  Editor first(g_ctl), second(g_ctl);
  auto rootA = EditorTest::buildSides(first);
  auto rootB = EditorTest::buildSides(second);
  EditorTest::pollCommon(second);   // nothing changed yet: nothing happens
  ASSERT_TRUE(second.wearLevel() == FairyTapes::Ui::WearLevel::Light);
  EditorTest::changeSetting(first, kSetWear, 2);
  EditorTest::pollCommon(second);
  ASSERT_TRUE(second.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && EditorTest::back(second)->selected(kSetWear) == 2);
  EditorTest::changeSetting(second, kSetNotes, 0);   // the second writes another row before the first has polled
  const FairyTapes::Ui::CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == FairyTapes::Ui::WearLevel::Heavy && !c.notesShown);
  EditorTest::pollCommon(first);
  ASSERT_TRUE(!EditorTest::common(first).notesShown && EditorTest::back(first)->selected(kSetNotes) == 0);
  ASSERT_TRUE(EditorTest::recallView(first) != nullptr && !EditorTest::recallView(first)->isVisible());
  EditorTest::changeSetting(first, kSetValuesFont, 0);   // the timer: a poll every kCommonPollTicks ticks
  for (int i = 0; i < 2 * Editor::kCommonPollTicks && second.handwrittenValues(); ++i) EditorTest::tick(second);
  ASSERT_TRUE(!second.handwrittenValues() && Editor::kCommonPollTicks == 33);
  EditorTest::destroy(first, rootA);
  EditorTest::destroy(second, rootB);
  resetCommon();
}

// Two plug-ins change different keys almost together: B writes, A has not polled since (its view of the file is stale)
// and writes another key. A's write changes only its own key, so B's choice stays in the file, and A shows it as soon as it
// has written. Two variants: two appearance keys, then the tape font and the RECALL MARKS mode.
void test_stale_editor_does_not_overwrite_another_plugin_change() {
  using FairyTapes::Ui::loadCommonPrefs;
  resetCommon();
  {
    Editor a(g_ctl), b(g_ctl);
    EditorTest::changeSetting(b, kSetWear, 2);    // B: HEAVY
    EditorTest::changeSetting(a, kSetNotes, 0);   // A, not polled since B wrote
    ASSERT_TRUE(EditorTest::common(a).wear == FairyTapes::Ui::WearLevel::Heavy);   // shown at once: the file as written
    const FairyTapes::Ui::CommonPrefs c = loadCommonPrefs(commonFile());
    ASSERT_TRUE(c.wear == FairyTapes::Ui::WearLevel::Heavy && !c.notesShown);
    EditorTest::pollCommon(a);
    ASSERT_TRUE(a.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && !EditorTest::common(a).notesShown);
  }
  resetCommon();
  {
    Editor a(g_ctl), b(g_ctl);
    EditorTest::changeSetting(b, kSetTapeFont, 1);     // B: Rock Salt
    EditorTest::changeSetting(a, kSetRecallMode, 1);   // A, not polled since B wrote
    ASSERT_TRUE(EditorTest::common(a).tapeFont == FairyTapes::Ui::TapeFontId::RockSalt);   // shown at once
    const FairyTapes::Ui::CommonPrefs c = loadCommonPrefs(commonFile());
    ASSERT_TRUE(c.tapeFont == FairyTapes::Ui::TapeFontId::RockSalt && c.recallMarks == FairyTapes::Ui::RecallMode::Manual);
    EditorTest::pollCommon(a);
    ASSERT_TRUE(a.tapeFont() == FairyTapes::Ui::TapeFontId::RockSalt &&
                EditorTest::common(a).recallMarks == FairyTapes::Ui::RecallMode::Manual);
  }
  resetCommon();
}

// A file system whose timestamps do not move (coarse timestamps, a lagging clock on a share): after the editor's own write
// the file has the same size and the same old date as before. The editor still shows the user's choice: it reads the file
// it wrote whatever the stamp says.
void test_choice_stays_when_the_stamp_does_not_move() {
  namespace Fu = FairyTapes::Ui;
  struct ClearStamp {
    ~ClearStamp() { Fu::common_prefs_detail::setStampOverrideForTests({}); }
  } clear;
  writeCommon("notes=Show\n");
  Fu::common_prefs_detail::FileStamp frozen;
  frozen.exists = true;
  frozen.size = 11;
  frozen.time = std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
  Fu::common_prefs_detail::setStampOverrideForTests([frozen](const std::filesystem::path&) { return frozen; });
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(EditorTest::common(ed).notesShown);
  EditorTest::changeSetting(ed, kSetNotes, 0);   // writes notes=Hide: same size, and the stamp stays frozen
  ASSERT_TRUE(!Fu::loadCommonPrefs(commonFile()).notesShown);
  ASSERT_TRUE(!EditorTest::common(ed).notesShown && EditorTest::back(ed)->selected(kSetNotes) == 0);
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(!EditorTest::common(ed).notesShown);
  EditorTest::destroy(ed, root);
  resetCommon();
}

// The user deletes Common.prefs while an editor is open: the next poll gives the defaults.
void test_poll_applies_removal() {
  writeCommon("wear=Heavy\nnotes=Hide\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && !EditorTest::recallView(ed)->isVisible());
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Light && EditorTest::back(ed)->selected(kSetWear) == 1);
  ASSERT_TRUE(EditorTest::recallView(ed)->isVisible());
  EditorTest::destroy(ed, root);
}

// RECALL MARKS on the back reads and writes Common.prefs: the instance decor is not touched (no project change) and the
// processor's next load uses the new mode.
void test_recall_row_reads_common() {
  resetRecall();
  writeCommon("recallMarks=Manual\n");
  Editor ed(g_ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && back->selected(kSetRecallMode) == 1);
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(back->selected(kSetRecallMode) == 0);
  const uint32_t revision = g_ctl->decorRevision();
  ASSERT_TRUE(chooseOption(back, kSetRecallMode, 1));
  ASSERT_TRUE(fileText(commonFile()).find("recallMarks=Manual") != std::string::npos && back->selected(kSetRecallMode) == 1);
  ASSERT_TRUE(g_ctl->decorRevision() == revision && g_ctl->decor().behaviour.recallMode == 0);
  ASSERT_TRUE(FairyTapes::Ui::commonRecallMode() == FairyTapes::Ui::RecallMode::Manual);
  EditorTest::destroy(ed, root);
  resetCommon();
  resetRecall();
}

// The preferences folder is not usable (here its parent is a file, so nothing can be written): the choice still applies
// to this editor, without an exception, and a poll does not take it back.
void test_unknown_folder_still_applies() {
  const auto blocker = g_prefsHome / "blocker";
  const RemoveOnExit cleanup(blocker);
  writePrefs(blocker, "a file, not a folder");
  const CommonPathOverride unwritable(blocker / "FairyTapes" / "Common.prefs");
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    EditorTest::changeSetting(ed, kSetWear, 2);
    ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && EditorTest::back(ed)->selected(kSetWear) == 2);
    EditorTest::pollCommon(ed);
    ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy);
    EditorTest::changeSetting(ed, kSetRecallMode, 1);
    ASSERT_TRUE(EditorTest::back(ed)->selected(kSetRecallMode) == 1);
    EditorTest::destroy(ed, root);
  }
}

// An editor that opens and migrates old choices shows what Common.prefs holds afterwards, and its next polls keep it so
// (the watcher looks at the file before the migrated read, so a change in between is never taken in without being shown).
void test_open_migrates_and_stays_in_step() {
  resetCommon();
  const auto legacy = g_prefsHome / "FairyTapes" / "Legacy.prefs";
  const RemoveOnExit cleanup(legacy);
  writePrefs(legacy, "wear=Heavy\nnotes=Hide\n");
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    const FairyTapes::Ui::CommonPrefs file = FairyTapes::Ui::loadCommonPrefs(commonFile());
    ASSERT_TRUE(file.wear == FairyTapes::Ui::WearLevel::Heavy && !file.notesShown);
    ASSERT_TRUE(EditorTest::common(ed) == file && ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy);
    for (int i = 0; i < 3; ++i) EditorTest::pollCommon(ed);
    ASSERT_TRUE(EditorTest::common(ed) == FairyTapes::Ui::loadCommonPrefs(commonFile()));
    ASSERT_TRUE(EditorTest::back(ed)->selected(kSetWear) == 2 && EditorTest::back(ed)->selected(kSetNotes) == 0);
    EditorTest::destroy(ed, root);
  }
  resetCommon();
}

// Common.prefs cannot be written (here the name is taken by a folder) while an old plug-in file holds a choice: the editor
// shows the old choice, and its polls (which read the missing file as the defaults) do not take it back.
void test_open_keeps_old_choice_when_common_is_unwritable() {
  const auto dir = g_prefsHome / "ro_common";
  const RemoveOnExit cleanup(dir);
  std::error_code ec;
  std::filesystem::create_directories(dir / "Common.prefs", ec);
  writePrefs(dir / "Legacy.prefs", "wear=Heavy\n");
  const CommonPathOverride unwritable(dir / "Common.prefs");
  {
    Editor ed(g_ctl);
    auto root = EditorTest::buildSides(ed);
    ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy);
    for (int i = 0; i < 3; ++i) EditorTest::pollCommon(ed);
    ASSERT_TRUE(ed.wearLevel() == FairyTapes::Ui::WearLevel::Heavy && EditorTest::back(ed)->selected(kSetWear) == 2);
    EditorTest::destroy(ed, root);
  }
}

// SETTINGS: every label (13 px) and hint (10 px, bold Arial as BackView draws them) ends before its row's control, so a
// hint never runs under the controls of its row or the next one.
void test_settings_text_fits_the_label_column() {
  const auto content = backContent(FairyTapes::Ui::CommonPrefs{}, Prefs{}, Behaviour{});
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
  // every NOTES line (12 px bold) inside the NOTES box, with the label inset on both sides
  ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 12, VSTGUI::kBoldFace));
  for (const std::string& note : content.notes) {
    const double w = ctx->getStringWidth(note.c_str());
    if (w > kBackLayout.notes.w - 2 * FairyTapes::Ui::Back::kLabelInset) {
      std::fprintf(stderr, "  note %.0f px, room %.0f px: %s\n", w, kBackLayout.notes.w - 2 * FairyTapes::Ui::Back::kLabelInset,
                   note.c_str());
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
  resetCommon();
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
  RUN_TEST(test_load_uses_common_recall_mode);
  RUN_TEST(test_get_state_writes_common_recall_mode);
  RUN_TEST(test_wear_change_writes_common_file);
  RUN_TEST(test_editor_opens_with_common_values);
  RUN_TEST(test_editor_follows_the_file);
  RUN_TEST(test_stale_editor_does_not_overwrite_another_plugin_change);
  RUN_TEST(test_choice_stays_when_the_stamp_does_not_move);
  RUN_TEST(test_poll_applies_removal);
  RUN_TEST(test_recall_row_reads_common);
  RUN_TEST(test_unknown_folder_still_applies);
  RUN_TEST(test_open_migrates_and_stays_in_step);
  RUN_TEST(test_open_keeps_old_choice_when_common_is_unwritable);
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
