/**
 * Fairy Tapes · The Stripper — the preferences of the editor, without a window (build target: the_stripper_editor_tests). A
 * real Controller is the host; EditorTest (a friend of Editor) builds the front and the back of the panel in a container
 * instead of a frame, as the render tool does. The preferences (The Stripper's own TheStripper.prefs and the suite's
 * Common.prefs) live in a scratch $XDG_CONFIG_HOME, never the user's.
 *
 * Covered (spec 2026-12-18-common-prefs-design.md): wear, notes layer, tape font, values font, RECALL MARKS and the NAM model
 * folders are read from Common.prefs when an editor is made (the old TheStripper.prefs taken over for each key still absent),
 * followed about once a second, written one key at a time (a stale editor never overwrites another plug-in's choice), never
 * written to TheStripper.prefs, which keeps the meter times and the back tab; RECALL MARKS never touches the controller, and
 * the mode of a project load (Controller::setState) comes from Common.prefs, the state's own field ignored and written with
 * the common value by getState.
 */
#include "controller.h"
#include "params.h"
#include "preferences.h"
#include "state.h"
#include "ui/back_content.h"
#include "ui/back_panel.h"
#include "ui/editor.h"
#include "ui/recall_marks_view.h"

#include "fairy_ui/back_view.h"
#include "fairy_ui/common_prefs.h"
#include "fairy_ui/model_browser.h"
#include "fairy_ui/controls.h"
#include "ui/model_strip.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"
#if SMTG_OS_LINUX
#include "vstgui/lib/platform/linux/linuxfactory.h"
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

// The SDK's VSTGUI init hook asks the module for its factory; there is none in this test.
extern "C" Steinberg::IPluginFactory* GetPluginFactory() { return nullptr; }
void* moduleHandle = nullptr;   // normally set by the platform module entry point

using namespace Steinberg;
using FairyTapes::Ui::CommonPrefs;
using FairyTapes::Ui::RecallMode;
using FairyTapes::Ui::TapeFontId;
using FairyTapes::Ui::WearLevel;

namespace FairyTapes::TheStripper::Ui {

// What the tests may reach inside the editor.
struct EditorTest {
  // What open() does without the platform window: the front in its own container and the back beside it, in `root`.
  static VSTGUI::SharedPointer<VSTGUI::CViewContainer> buildSides(Editor& ed) {
    auto root = VSTGUI::makeOwned<VSTGUI::CViewContainer>(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    auto* front = new VSTGUI::CViewContainer(VSTGUI::CRect(0, 0, Editor::kWidth, Editor::kHeight));
    ed.createViews(front);
    root->addView(front);
    ed.createBack(root);
    return root;
  }
  static void destroy(Editor& ed, VSTGUI::SharedPointer<VSTGUI::CViewContainer>& root) {
    if (root) root->removeAll(true);
    root = nullptr;
    ed.forgetViews();
  }
  static const CommonPrefs& common(const Editor& ed) { return ed.common_; }
  static const Preferences& prefs(const Editor& ed) { return ed.prefs_; }
  static void pollCommon(Editor& ed) { ed.pollCommon(); }
  static void tick(Editor& ed) { ed.onTimer(); }
  static FairyTapes::Ui::BackView* back(const Editor& ed) { return ed.backView_; }
  static RecallMarksView* marks(const Editor& ed) { return ed.marks_; }
  static TapeFontId valuesFont(const Editor& ed) { return ed.valuesFont_; }
  static bool tapeValues(const Editor& ed) { return ed.tapeValues_; }
  static FairyTapes::Ui::NormalizedControl* control(const Editor& ed, Steinberg::Vst::ParamID id) {
    return id < kNumParams ? ed.controls_[id] : nullptr;
  }
  static ModelStrip* strip(const Editor& ed) { return ed.strip_; }
  static void refresh(Editor& ed) { ed.syncFromController(true); }   // what the timer does when a parameter moved
  // A choice on the back, as its row reports it: through the back view's own rows when it is built, else through the content
  // the editor would give it (an editor that never opened).
  static bool setRow(Editor& ed, int key, int index) {
    if (ed.backView_) {
      const auto& c = ed.backView_->content();
      const int i = FairyTapes::Ui::findItem(c, key);
      if (i < 0 || !c.items[static_cast<std::size_t>(i)].onChange) return false;
      c.items[static_cast<std::size_t>(i)].onChange(index);
      return true;
    }
    const auto c = makeBackContent(ed.common_, ed.prefs_, ed.backActions());
    const int i = FairyTapes::Ui::findItem(c, key);
    if (i < 0 || !c.items[static_cast<std::size_t>(i)].onChange) return false;
    c.items[static_cast<std::size_t>(i)].onChange(index);
    return true;
  }
};

} // namespace FairyTapes::TheStripper::Ui

using namespace FairyTapes::TheStripper;
using namespace FairyTapes::TheStripper::Ui;

namespace {
int g_failed = 0, g_passed = 0;
std::filesystem::path g_prefsHome;   // the scratch $XDG_CONFIG_HOME: an editor made here never reads the user's files

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)

std::filesystem::path commonFile() { return g_prefsHome / "FairyTapes" / "Common.prefs"; }
std::filesystem::path ownFile() { return g_prefsHome / "FairyTapes" / "TheStripper.prefs"; }

std::string fileText(const std::filesystem::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
void writeFile(const std::filesystem::path& f, const std::string& text) {
  std::filesystem::create_directories(f.parent_path());
  std::ofstream(f, std::ios::binary | std::ios::trunc) << text;
}
// No preferences files at all (the defaults; nothing for the migration to take over), and the process cache told so.
void resetCommon() {
  std::error_code ec;
  std::filesystem::remove(commonFile(), ec);
  std::filesystem::remove(ownFile(), ec);
  FairyTapes::Ui::invalidateCommonPrefsCache();
}
// The common preferences file holding `text` only (the cache told so).
void writeCommon(const std::string& text) {
  writeFile(commonFile(), text);
  FairyTapes::Ui::invalidateCommonPrefsCache();
}
// Makes commonPrefsPath() return `file` for the life of the guard (then no override): a failed ASSERT leaves nothing behind.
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

// Every test starts with no preferences files (the defaults): what an earlier test chose never leaks into the next one.
#define RUN_TEST(fn) do { resetCommon(); const int before = g_failed; fn(); if (g_failed == before) ++g_passed; else std::fprintf(stderr, "  in %s\n", #fn); } while(0)

// ---- the controller's state through an IBStream ------------------------------------------------------------------
struct MemStream : IBStream {
  std::vector<char> data;
  size_t pos = 0;
  tresult PLUGIN_API queryInterface(const TUID, void** o) override { *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1; }
  uint32 PLUGIN_API release() override { return 1; }
  tresult PLUGIN_API read(void* b, int32 n, int32* r) override {
    const size_t k = n <= 0 ? 0 : std::min<size_t>(static_cast<size_t>(n), data.size() - pos);
    if (k) std::memcpy(b, data.data() + pos, k);
    pos += k;
    if (r) *r = static_cast<int32>(k);
    return kResultOk;
  }
  tresult PLUGIN_API write(void* b, int32 n, int32* w) override {
    data.insert(data.end(), static_cast<char*>(b), static_cast<char*>(b) + n);
    if (w) *w = n;
    return kResultOk;
  }
  tresult PLUGIN_API seek(int64 p, int32 mode, int64* r) override {
    pos = mode == kIBSeekSet ? static_cast<size_t>(p) : mode == kIBSeekCur ? pos + static_cast<size_t>(p) : data.size() + static_cast<size_t>(p);
    if (r) *r = static_cast<int64>(pos);
    return kResultOk;
  }
  tresult PLUGIN_API tell(int64* p) override { if (p) *p = static_cast<int64>(pos); return kResultOk; }
};
// writeState / readState over a byte vector (little-endian, as on this platform).
struct Writer {
  std::vector<char>& d;
  bool writeInt32(std::int32_t v) { d.insert(d.end(), reinterpret_cast<char*>(&v), reinterpret_cast<char*>(&v) + 4); return true; }
  bool writeDouble(double v) { d.insert(d.end(), reinterpret_cast<char*>(&v), reinterpret_cast<char*>(&v) + 8); return true; }
  long long writeRaw(const void* b, std::int32_t n) { d.insert(d.end(), static_cast<const char*>(b), static_cast<const char*>(b) + n); return n; }
};
struct Reader {
  const std::vector<char>& d;
  size_t p = 0;
  bool readInt32(std::int32_t& v) { if (p + 4 > d.size()) return false; std::memcpy(&v, d.data() + p, 4); p += 4; return true; }
  bool readDouble(double& v) { if (p + 8 > d.size()) return false; std::memcpy(&v, d.data() + p, 8); p += 8; return true; }
  long long readRaw(void* b, std::int32_t n) { if (p + static_cast<size_t>(n) > d.size()) return 0; std::memcpy(b, d.data() + p, static_cast<size_t>(n)); p += static_cast<size_t>(n); return n; }
};
bool loadState(Controller& c, const PluginState& st) {
  MemStream m;
  Writer w{m.data};
  return writeState(w, st) && c.setState(&m) == kResultOk;
}
bool readBack(Controller& c, PluginState& st) {
  MemStream m;
  if (c.getState(&m) != kResultOk) return false;
  Reader r{m.data};
  return readState(r, st);
}
// A project with marks at 0.1 and the INPUT gain at 0.8, saved with RECALL MARKS `savedMode`.
PluginState projectWithMarks(int savedMode) {
  PluginState st;
  fillDefaultParams(st.params);
  st.params[kInputGain] = 0.8;
  st.recallValid = true;
  for (int i = 0; i < kNumParams; ++i) st.recall[i] = 0.1;
  st.recallMode = savedMode;
  return st;
}

// ---- RECALL MARKS at a project load ------------------------------------------------------------------------------

// A project load takes the mode from Common.prefs, never from the state: the user's MANUAL keeps the saved marks of a project
// saved in AUTO, the user's AUTO marks the values just loaded of a project saved in MANUAL; no file: AUTO.
void test_load_uses_common_recall_mode() {
  Controller c;
  ASSERT_TRUE(c.initialize(nullptr) == kResultOk);
  writeCommon("recallMarks=Manual\n");
  ASSERT_TRUE(loadState(c, projectWithMarks(0)));
  ASSERT_TRUE(c.recallValid() && c.recallValue(kInputGain) == 0.1 && c.recallMode() == 1);
  writeCommon("recallMarks=Auto\n");
  ASSERT_TRUE(loadState(c, projectWithMarks(1)));
  ASSERT_TRUE(c.recallValid() && c.recallValue(kInputGain) == 0.8 && c.recallMode() == 0);
  resetCommon();
  ASSERT_TRUE(loadState(c, projectWithMarks(1)));
  ASSERT_TRUE(c.recallValue(kInputGain) == 0.8 && c.recallMode() == 0);
  c.terminate();
}

// getState writes the user's mode in the state's field (the format and the version do not change), whatever the project said.
void test_get_state_writes_common_recall_mode() {
  Controller c;
  ASSERT_TRUE(c.initialize(nullptr) == kResultOk);
  ASSERT_TRUE(loadState(c, projectWithMarks(1)));   // saved in MANUAL, no Common.prefs: AUTO
  PluginState st;
  ASSERT_TRUE(readBack(c, st) && st.recallMode == 0);
  writeCommon("recallMarks=Manual\n");                // the user chooses MANUAL in any plug-in
  ASSERT_TRUE(readBack(c, st) && st.recallMode == 1 && st.recallValid);
  c.terminate();
}

// A Common.prefs that cannot be used (a folder in its place, binary content) means AUTO at a load, without an exception.
void test_unreadable_common_means_auto() {
  Controller c;
  ASSERT_TRUE(c.initialize(nullptr) == kResultOk);
  std::filesystem::create_directories(commonFile());   // a folder where the file should be
  FairyTapes::Ui::invalidateCommonPrefsCache();
  ASSERT_TRUE(loadState(c, projectWithMarks(1)));
  ASSERT_TRUE(c.recallValue(kInputGain) == 0.8 && c.recallMode() == 0);
  std::filesystem::remove_all(commonFile());
  writeCommon(std::string("recallMarks=Manual\n\0\0binary", 27));
  ASSERT_TRUE(loadState(c, projectWithMarks(1)));
  ASSERT_TRUE(c.recallValue(kInputGain) == 0.8 && c.recallMode() == 0);
  c.terminate();
}

// ---- The editor and Common.prefs -------------------------------------------------------------------------------------

// An editor opens with the common values: the front (notes layer, values font) and the rows of the back show them; a choice
// writes its key and keeps the lines the editor does not know.
void test_editor_opens_with_common_values() {
  writeCommon("wear=Heavy\nnotes=Hide\ntapeFont=RockSalt\nvaluesFont=Standard\nrecallMarks=Manual\nsomeday=kept\n");
  Controller ctl;
  ctl.initialize(nullptr);
  Editor ed(&ctl);
  auto root = EditorTest::buildSides(ed);
  const CommonPrefs& c = EditorTest::common(ed);
  ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown && c.tapeFont == TapeFontId::RockSalt && !c.handwrittenValues &&
              c.recallMarks == RecallMode::Manual);
  ASSERT_TRUE(EditorTest::marks(ed) && !EditorTest::marks(ed)->isVisible());
  ASSERT_TRUE(!EditorTest::tapeValues(ed) && EditorTest::valuesFont(ed) == TapeFontId::RockSalt);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back && back->selected(kKeyWear) == 2 && back->selected(kKeyNotes) == 0 && back->selected(kKeyTapeFont) == 1 &&
              back->selected(kKeyValuesFont) == 0 && back->selected(kKeyRecall) == 1);
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyWear, 0));
  const std::string text = fileText(commonFile());
  ASSERT_TRUE(text.find("wear=Off") != std::string::npos && text.find("someday=kept") != std::string::npos);
  ASSERT_TRUE(back->selected(kKeyWear) == 0);
  EditorTest::destroy(ed, root);
  ctl.terminate();
}

// The appearance rows and RECALL MARKS write Common.prefs, never TheStripper.prefs; METER HOLD, METER RELEASE and the back
// tab write TheStripper.prefs only.
void test_rows_write_the_right_file() {
  Controller ctl;
  ctl.initialize(nullptr);
  Editor ed(&ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyWear, 2));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyNotes, 0));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyTapeFont, 2));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyValuesFont, 0));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyRecall, 1));
  const CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown && c.tapeFont == TapeFontId::HomemadeApple && !c.handwrittenValues &&
              c.recallMarks == RecallMode::Manual);
  ASSERT_TRUE(!std::filesystem::exists(ownFile()));   // nothing of these in the plug-in's own file
  ASSERT_TRUE(!EditorTest::marks(ed)->isVisible() && EditorTest::valuesFont(ed) == TapeFontId::HomemadeApple);
  const std::string commonBefore = fileText(commonFile());
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyHold, 2));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyRelease, 2));
  const Preferences own = loadPreferences(ownFile());
  ASSERT_TRUE(own.meterHoldSeconds == holdSecondsForIndex(2) && own.meterReleaseDbPerSec == releaseForIndex(2));
  const std::string ownText = fileText(ownFile());
  for (const char* gone : {"wear=", "notes=", "tapeFont=", "valuesFont=", "recallMarks=", "modelFolder"})
    ASSERT_TRUE(ownText.find(gone) == std::string::npos);
  ASSERT_TRUE(fileText(commonFile()) == commonBefore);   // the meters never touch Common.prefs
  ASSERT_TRUE(EditorTest::back(ed)->selected(kKeyHold) == 2 && EditorTest::back(ed)->selected(kKeyWear) == 2);
  EditorTest::destroy(ed, root);
  ctl.terminate();
}

// An older TheStripper.prefs (appearance and folders in it) is taken over into Common.prefs, for each key still absent
// there, when an editor is made; the meter times stay in the plug-in's own file.
void test_old_stripper_prefs_are_taken_over() {
  writeFile(ownFile(), "wear=Heavy\nnotes=Hide\nmeterHoldSeconds=3\nmeterReleaseDbPerSec=40\ntapeFont=HomemadeApple\n"
                       "valuesFont=Standard\nbackTab=Routing\nmodelFolders=set\nmodelFolder=/old/models\n");
  Controller ctl;
  ctl.initialize(nullptr);
  Editor ed(&ctl);
  const CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown && c.tapeFont == TapeFontId::HomemadeApple && !c.handwrittenValues);
  ASSERT_TRUE(c.modelFoldersConfigured && c.modelFolders == std::vector<std::string>{"/old/models"});
  ASSERT_TRUE(EditorTest::common(ed) == c);
  const Preferences& p = EditorTest::prefs(ed);
  ASSERT_TRUE(p.meterHoldSeconds == 3.0 && p.meterReleaseDbPerSec == 40.0 && p.backTab == BackTab::Routing);
  ctl.terminate();
}

// Two editors (two instances, or two plug-ins): a choice in one reaches the other at its next poll, and the timer polls about
// once a second (Editor::kCommonPollTicks ticks).
void test_editor_follows_the_file() {
  Controller ctl;
  ctl.initialize(nullptr);
  Editor first(&ctl), second(&ctl);
  auto rootA = EditorTest::buildSides(first);
  auto rootB = EditorTest::buildSides(second);
  EditorTest::pollCommon(second);   // nothing changed yet: nothing happens
  ASSERT_TRUE(EditorTest::common(second).wear == WearLevel::Light);
  ASSERT_TRUE(EditorTest::setRow(first, kKeyWear, 2));
  EditorTest::pollCommon(second);
  ASSERT_TRUE(EditorTest::common(second).wear == WearLevel::Heavy && EditorTest::back(second)->selected(kKeyWear) == 2);
  ASSERT_TRUE(EditorTest::setRow(second, kKeyNotes, 0));
  EditorTest::pollCommon(first);
  ASSERT_TRUE(!EditorTest::common(first).notesShown && EditorTest::back(first)->selected(kKeyNotes) == 0 &&
              !EditorTest::marks(first)->isVisible());
  ASSERT_TRUE(EditorTest::setRow(first, kKeyValuesFont, 0));   // the timer: a poll every kCommonPollTicks ticks
  for (int i = 0; i < 2 * Editor::kCommonPollTicks && EditorTest::tapeValues(second); ++i) EditorTest::tick(second);
  ASSERT_TRUE(!EditorTest::tapeValues(second) && Editor::kCommonPollTicks == 33);
  EditorTest::destroy(first, rootA);
  EditorTest::destroy(second, rootB);
  ctl.terminate();
}

// Two plug-ins change different keys almost together: B writes, A has not polled since (its view of the file is stale) and
// writes another key. A's write changes only its own key, so B's choice stays in the file, and A shows it as soon as it has
// written. Two variants, each run on its own (a failure in the first does not hide the second): wear and notes layer, then
// the tape font and the RECALL MARKS mode.
void staleWearAndNotes(Controller& ctl) {
  Editor a(&ctl), b(&ctl);
  ASSERT_TRUE(EditorTest::setRow(b, kKeyWear, 2));    // B: HEAVY
  ASSERT_TRUE(EditorTest::setRow(a, kKeyNotes, 0));   // A, not polled since B wrote
  ASSERT_TRUE(EditorTest::common(a).wear == FairyTapes::Ui::WearLevel::Heavy);   // shown at once: the file as written
  const CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown);
  EditorTest::pollCommon(a);
  ASSERT_TRUE(EditorTest::common(a).wear == WearLevel::Heavy && !EditorTest::common(a).notesShown);
}
void staleTapeFontAndRecall(Controller& ctl) {
  Editor a(&ctl), b(&ctl);
  ASSERT_TRUE(EditorTest::setRow(b, kKeyTapeFont, 1));   // B: Rock Salt
  ASSERT_TRUE(EditorTest::setRow(a, kKeyRecall, 1));     // A, not polled since B wrote
  ASSERT_TRUE(EditorTest::common(a).tapeFont == FairyTapes::Ui::TapeFontId::RockSalt);   // shown at once
  const CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.tapeFont == TapeFontId::RockSalt && c.recallMarks == RecallMode::Manual);
  EditorTest::pollCommon(a);
  ASSERT_TRUE(EditorTest::common(a).tapeFont == TapeFontId::RockSalt && EditorTest::common(a).recallMarks == RecallMode::Manual);
}
void test_stale_editor_does_not_overwrite_another_plugin_change() {
  Controller ctl;
  ctl.initialize(nullptr);
  staleWearAndNotes(ctl);
  resetCommon();
  staleTapeFontAndRecall(ctl);
  ctl.terminate();
}

// The user deletes Common.prefs while an editor is open: the next poll gives the defaults.
void test_poll_applies_removal() {
  writeCommon("wear=Heavy\nnotes=Hide\n");
  Controller ctl;
  ctl.initialize(nullptr);
  Editor ed(&ctl);
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(EditorTest::common(ed).wear == WearLevel::Heavy && !EditorTest::marks(ed)->isVisible());
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(EditorTest::common(ed).wear == WearLevel::Light && EditorTest::back(ed)->selected(kKeyWear) == 1);
  ASSERT_TRUE(EditorTest::marks(ed)->isVisible());
  EditorTest::destroy(ed, root);
  ctl.terminate();
}

// RECALL MARKS on the back reads and writes Common.prefs: the controller is not touched (its state is the same before and
// after, so the project is not changed) and the next load uses the new mode.
void test_recall_row_reads_common() {
  writeCommon("recallMarks=Manual\n");
  Controller ctl;
  ctl.initialize(nullptr);
  ASSERT_TRUE(loadState(ctl, projectWithMarks(1)));
  Editor ed(&ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  ASSERT_TRUE(back != nullptr && back->selected(kKeyRecall) == 1);
  resetCommon();
  EditorTest::pollCommon(ed);
  ASSERT_TRUE(back->selected(kKeyRecall) == 0);
  const double markBefore = ctl.recallValue(kInputGain);
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyRecall, 1));
  ASSERT_TRUE(fileText(commonFile()).find("recallMarks=Manual") != std::string::npos && back->selected(kKeyRecall) == 1);
  ASSERT_TRUE(ctl.recallValue(kInputGain) == markBefore && ctl.recallValid());   // the marks are not touched
  ASSERT_TRUE(FairyTapes::Ui::commonRecallMode() == RecallMode::Manual && ctl.recallMode() == 1);
  ASSERT_TRUE(loadState(ctl, projectWithMarks(0)));   // the next load: MANUAL keeps the saved marks
  ASSERT_TRUE(ctl.recallValue(kInputGain) == 0.1);
  EditorTest::destroy(ed, root);
  ctl.terminate();
}

// The preferences folder is not usable (here its parent is a file, so nothing can be written): the choice still applies to
// this editor, without an exception, and a poll does not take it back; the model folders read nothing and write nothing.
void test_unknown_folder_still_applies() {
  const auto blocker = g_prefsHome / "blocker";
  const RemoveOnExit cleanup(blocker);
  writeFile(blocker, "a file, not a folder");
  {
    const CommonPathOverride guard(blocker / "FairyTapes" / "Common.prefs");
    Controller ctl;
    ctl.initialize(nullptr);
    {
      Editor ed(&ctl);
      auto root = EditorTest::buildSides(ed);
      ASSERT_TRUE(EditorTest::setRow(ed, kKeyWear, 2));
      ASSERT_TRUE(EditorTest::common(ed).wear == WearLevel::Heavy && EditorTest::back(ed)->selected(kKeyWear) == 2);
      EditorTest::pollCommon(ed);
      ASSERT_TRUE(EditorTest::common(ed).wear == WearLevel::Heavy);
      ASSERT_TRUE(EditorTest::setRow(ed, kKeyRecall, 1));
      ASSERT_TRUE(EditorTest::back(ed)->selected(kKeyRecall) == 1);
      EditorTest::destroy(ed, root);
    }
    const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
    ASSERT_TRUE(!store.load().has_value());
    store.save({"/models"});
    ASSERT_TRUE(!store.load().has_value());
    ctl.terminate();
  }
}

// ---- NAM model folders ---------------------------------------------------------------------------------------------

// The NAM model folders live in Common.prefs, shared with the other plug-ins: saving them from the browser writes
// modelFolders=set and one modelFolder= line per folder there (never in TheStripper.prefs), load gives them back, and without
// folders configured load says so (the browser proposes its defaults). A configured empty list is a choice too.
void test_folders_live_in_common() {
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  ASSERT_TRUE(store.load && store.save);
  ASSERT_TRUE(!store.load().has_value());   // no file: not configured
  writeCommon("wear=Heavy\nsomeday=kept\n");
  ASSERT_TRUE(!store.load().has_value());   // a file without the folders: not configured either
  store.save({"/home/user/Models \xC3\xA8", "/second folder"});
  const std::string text = fileText(commonFile());
  ASSERT_TRUE(text.find("modelFolders=set\n") != std::string::npos);
  ASSERT_TRUE(text.find("modelFolder=/home/user/Models \xC3\xA8\n") != std::string::npos && text.find("modelFolder=/second folder\n") != std::string::npos);
  ASSERT_TRUE(text.find("wear=Heavy") != std::string::npos && text.find("someday=kept") != std::string::npos);   // the other lines stay
  const auto loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && loaded->size() == 2 && (*loaded)[0] == "/home/user/Models \xC3\xA8" && (*loaded)[1] == "/second folder");
  ASSERT_TRUE(!std::filesystem::exists(ownFile()));   // the plug-in's own file was never written
  store.save({});   // the user removed every folder
  const auto none = store.load();
  ASSERT_TRUE(none.has_value() && none->empty());
  ASSERT_TRUE(fileText(commonFile()).find("modelFolders=set\n") != std::string::npos && fileText(commonFile()).find("modelFolder=/") == std::string::npos);
}

// The store the browser saves through keeps each folder once (the first occurrence) and at most 64, and the largest list it
// accepts (64 folders of 4096 bytes) is read back whole; the rules are the shared library's, this goes through the store.
void test_model_folder_store_applies_cap_and_dedupe() {
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  store.save({"/a", "/b", "/a", "/c", "/b"});
  auto loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && *loaded == (std::vector<std::string>{"/a", "/b", "/c"}));
  const std::string text = fileText(commonFile());
  ASSERT_TRUE(text.find("modelFolder=/a\n") == text.rfind("modelFolder=/a\n"));   // written once, not only deduplicated on read
  std::vector<std::string> many;
  for (int i = 0; i < 70; ++i) {
    many.push_back("/m" + std::to_string(i));
    many.push_back("/m" + std::to_string(i));   // every folder twice: duplicates must not use up the 64 places
  }
  store.save(many);
  loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && loaded->size() == FairyTapes::Ui::kMaxModelFolders);
  ASSERT_TRUE(loaded->front() == "/m0" && loaded->back() == "/m63");
  std::vector<std::string> biggest;   // 64 folders of exactly 4096 bytes: about 257 KiB
  for (std::size_t i = 0; i < FairyTapes::Ui::kMaxModelFolders; ++i) {
    std::string f = "/" + std::to_string(1000 + i) + "_";
    f.resize(FairyTapes::Ui::kMaxFolderBytes, 'x');
    biggest.push_back(f);
  }
  store.save(biggest);
  loaded = store.load();
  ASSERT_TRUE(loaded.has_value() && *loaded == biggest);
  Controller ctl;
  ctl.initialize(nullptr);
  {
    Editor ed(&ctl);
    ASSERT_TRUE(EditorTest::setRow(ed, kKeyWear, 2));   // and another key written later keeps the whole list
  }
  ASSERT_TRUE(store.load().value_or(std::vector<std::string>{}) == biggest);
  ctl.terminate();
}

// A change of the back (WEAR, then the other rows) never loses the model folders, whether the editor read them or the browser
// saved them after: the write changes only the key of its row, over the file as it is now.
void test_changing_a_setting_keeps_the_folders() {
  const FairyTapes::Ui::ModelFolderStore store = modelFolderStore();
  store.save({"/a", "/b"});
  Controller ctl;
  ctl.initialize(nullptr);
  Editor ed(&ctl);   // made with the folders already in the file
  auto root = EditorTest::buildSides(ed);
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyWear, 2));
  CommonPrefs c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.wear == WearLevel::Heavy && c.modelFoldersConfigured && c.modelFolders == (std::vector<std::string>{"/a", "/b"}));
  store.save({"/c"});   // the browser, open from this editor, changes the list; the editor has not polled yet
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyNotes, 0));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyTapeFont, 1));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyRecall, 1));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyValuesFont, 0));
  ASSERT_TRUE(EditorTest::setRow(ed, kKeyHold, 0));   // and the plug-in's own rows
  c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.modelFoldersConfigured && c.modelFolders == (std::vector<std::string>{"/c"}));   // the browser's list, not the old one
  ASSERT_TRUE(c.wear == WearLevel::Heavy && !c.notesShown && c.tapeFont == TapeFontId::RockSalt && c.recallMarks == RecallMode::Manual &&
              !c.handwrittenValues);
  store.save({"/c", "/d"});   // and the other way round: a folder saved after the settings keeps them
  c = FairyTapes::Ui::loadCommonPrefs(commonFile());
  ASSERT_TRUE(c.modelFolders.size() == 2 && c.wear == WearLevel::Heavy && !c.notesShown);
  EditorTest::destroy(ed, root);
  ctl.terminate();
}

// The texts of the back stay in their boxes, measured with the fonts the common back view draws them with: the RECALL MARKS
// label and hint in the label column (before its control), each note inside the NOTES box (the notes do not wrap). The
// other hints are older and are drawn under their row (NOTES LAYER and METER HOLD are wider than the column).
void test_back_text_fits() {
  const auto content = makeBackContent(CommonPrefs{}, Preferences{}, BackActions{});
  const FairyTapes::Ui::BackLayout& layout = FairyTapes::Ui::backLayoutFor(Editor::kHeight);
  auto ctx = VSTGUI::COffscreenContext::create(VSTGUI::CPoint(100, 100), 1.0);
  ASSERT_TRUE(ctx != nullptr);
  ctx->beginDraw();
  bool fits = true;
  for (std::size_t i = 0; i < content.items.size(); ++i) {
    const auto& it = content.items[i];
    const double x0 = FairyTapes::Ui::labelX(it.column, layout);
    const auto box = FairyTapes::Ui::itemControlBox(it, FairyTapes::Ui::itemRow(content.items, i), layout);
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 13, VSTGUI::kBoldFace));
    const double label = ctx->getStringWidth(it.label.c_str());
    ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 10, VSTGUI::kBoldFace));
    const double hint = it.hint.empty() ? 0.0 : ctx->getStringWidth(it.hint.c_str());
    if (it.key == kKeyRecall && x0 + std::max(label, hint) + 6 > box.x) {
      std::fprintf(stderr, "  %s: label %.0f px, hint \"%s\" %.0f px, room %.0f px\n", it.label.c_str(), label, it.hint.c_str(), hint,
                   box.x - x0 - 6);
      fits = false;
    }
  }
  ctx->setFont(VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 12, VSTGUI::kBoldFace));
  const double room = layout.notes.w - 2 * FairyTapes::Ui::Back::kLabelInset;
  for (const auto& n : content.notes) {
    const double w = ctx->getStringWidth(n.c_str());
    if (w > room) {
      std::fprintf(stderr, "  note %.0f px, room %.0f px: \"%s\"\n", w, room, n.c_str());
      fits = false;
    }
  }
  ctx->endDraw();
  ASSERT_TRUE(fits);
}

// NAM unavailable for now (kNamEnabled false, params.h; 2026-12-19): the Drive's NAM switch is drawn off and dimmed whatever
// Drive NAM says (its default is on), takes no mouse, and a click that still reaches it leaves the parameter alone; the model
// strip takes no click and MODEL FOLDERS > MANAGE... is disabled, so the browser never opens.
void test_nam_switch_and_strip_are_inert() {
  if constexpr (kNamEnabled) {
    std::printf("  SKIP test_nam_switch_and_strip_are_inert: only with NAM unavailable (kNamEnabled true)\n");
    return;
  }
  Controller ctl;
  ctl.initialize(nullptr);
  Editor ed(&ctl);
  auto root = EditorTest::buildSides(ed);
  FairyTapes::Ui::NormalizedControl* nam = EditorTest::control(ed, kDriveNamOn);
  ModelStrip* strip = EditorTest::strip(ed);
  ASSERT_TRUE(nam != nullptr && strip != nullptr);
  EditorTest::refresh(ed);
  ASSERT_TRUE(ctl.getParamNormalized(kDriveNamOn) == kDefaultDriveNamOn);   // the parameter keeps its default (on)
  ASSERT_TRUE(nam->getValueNormalized() == 0.f && !nam->getMouseEnabled() && nam->isDimmed());
  ASSERT_TRUE(EditorTest::control(ed, kDriveAmount)->isDimmed());           // its knob dims with it
  ctl.setParamNormalized(kDriveNamOn, 0.0);
  EditorTest::refresh(ed);
  const VSTGUI::CRect r = nam->getViewSize();
  VSTGUI::CPoint at = r.getCenter();
  nam->onMouseDown(at, VSTGUI::CButtonState(VSTGUI::kLButton));
  EditorTest::refresh(ed);
  ASSERT_TRUE(ctl.getParamNormalized(kDriveNamOn) == 0.0 && nam->getValueNormalized() == 0.f && !nam->getMouseEnabled());
  ctl.setParamNormalized(kDriveNamOn, 1.0);   // a project saved with NAM on
  EditorTest::refresh(ed);
  ASSERT_TRUE(nam->getValueNormalized() == 0.f && nam->isDimmed() && strip->dimmed());
  ASSERT_TRUE(!strip->getMouseEnabled() && !strip->onClick);
  VSTGUI::CPoint s = strip->getViewSize().getCenter();
  ASSERT_TRUE(strip->onMouseDown(s, VSTGUI::CButtonState(VSTGUI::kLButton)) == VSTGUI::kMouseEventNotHandled);
  FairyTapes::Ui::BackView* back = EditorTest::back(ed);
  const int folders = FairyTapes::Ui::findItem(back->content(), kKeyFolders);
  ASSERT_TRUE(folders >= 0);
  const auto& item = back->content().items[static_cast<std::size_t>(folders)];
  ASSERT_TRUE(!item.enabled && !item.onPress);
  EditorTest::destroy(ed, root);
  ctl.terminate();
}

} // namespace

int main() {
  char scratch[] = "/tmp/the_stripper_editor_XXXXXX";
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
  RUN_TEST(test_load_uses_common_recall_mode);
  RUN_TEST(test_get_state_writes_common_recall_mode);
  RUN_TEST(test_unreadable_common_means_auto);
  RUN_TEST(test_editor_opens_with_common_values);
  RUN_TEST(test_rows_write_the_right_file);
  RUN_TEST(test_old_stripper_prefs_are_taken_over);
  RUN_TEST(test_editor_follows_the_file);
  RUN_TEST(test_stale_editor_does_not_overwrite_another_plugin_change);
  RUN_TEST(test_poll_applies_removal);
  RUN_TEST(test_recall_row_reads_common);
  RUN_TEST(test_unknown_folder_still_applies);
  RUN_TEST(test_folders_live_in_common);
  RUN_TEST(test_model_folder_store_applies_cap_and_dedupe);
  RUN_TEST(test_changing_a_setting_keeps_the_folders);
  RUN_TEST(test_back_text_fits);
  RUN_TEST(test_nam_switch_and_strip_are_inert);
  VSTGUI::exit();
  std::error_code ec;
  std::filesystem::remove_all(g_prefsHome, ec);
  std::printf("the_stripper_editor_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
