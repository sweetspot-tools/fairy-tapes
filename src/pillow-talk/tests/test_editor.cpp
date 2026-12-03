/**
 * Fairy Tapes · Pillow Talk — editor behaviour without a window (build target: pillow_talk_editor_tests), for now the
 * SIZE of the window (DESIGN_SYSTEM.md, "each plug-in its own size"): 1000 x 470 times the host's content scale factor
 * times the SIZE of this plug-in's preferences (size= in PillowTalk.prefs), the SIZE row on the back, the request to the
 * host (IPlugFrame::resizeView) and what happens when the host refuses it. A real Controller is the host; EditorTest (a
 * friend of Editor) builds both sides of the panel in a container instead of a frame. The preferences live in a scratch
 * $XDG_CONFIG_HOME, never the user's. Model: Deep Throat's tests/test_editor.cpp.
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

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"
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

} // namespace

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
  ctl.terminate();
  g_ctl = nullptr;
  VSTGUI::exit();
  std::error_code ec;
  std::filesystem::remove_all(g_prefsHome, ec);
  std::printf("pillow_talk_editor_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
