/**
 * Fairy Tapes · Pillow Talk — tests for the plug-in's own preferences file (ui/prefs.h): only SIZE lives there (the
 * appearance and RECALL MARKS are in the suite's Common.prefs, fairy_ui/common_prefs.h, tested in shared/ui/tests);
 * defaults on a missing, empty or corrupt file, the keys of older versions ignored, round trip, failed writes, the per-OS
 * location. Uses a temporary folder only. Build target: pillow_talk_prefs_tests.
 */
#include "ui/prefs.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <random>
#include <fstream>
#include <string>
#include <system_error>

using namespace FairyTapes::PillowTalk::Ui;
namespace fs = std::filesystem;

namespace {
int g_failed = 0, g_passed = 0;

#define ASSERT_TRUE(expr) do { \
  if (!(expr)) { \
    std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); \
    ++g_failed; return; \
  } \
} while(0)
#define RUN_TEST(fn) do { const int before = g_failed; fn(); if (g_failed == before) ++g_passed; } while(0)

// A new folder of this run under the system temporary folder, created exclusively (create_directory fails on a folder that
// already exists, such as another worktree's run of the same tests) and never emptied before use.
fs::path makeScratchDir(const std::string& prefix) {
  std::error_code ec;
  const fs::path base = fs::temp_directory_path(ec);
  std::random_device rd;
  for (int attempt = 0; attempt < 100; ++attempt) {
    const fs::path dir = base / (prefix + std::to_string(rd()) + "_" + std::to_string(rd()));
    if (fs::create_directory(dir, ec) && !ec) return dir;
  }
  std::fprintf(stderr, "cannot create a scratch folder under %s\n", base.string().c_str());
  std::exit(1);
}
fs::path tempDir() {
  static const fs::path dir = makeScratchDir("pillow_talk_prefs_test_");
  return dir;
}

void writeFile(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

bool isDefault(const Prefs& p) { return p.size == Prefs{}.size; }

void test_defaults() {
  const Prefs p;
  ASSERT_TRUE(p.size == FairyTapes::Ui::EditorSize::S100);   // SIZE 100 %
}

void test_missing_file_gives_defaults() {
  ASSERT_TRUE(isDefault(loadPrefs(tempDir() / "does_not_exist.prefs")));
  ASSERT_TRUE(isDefault(loadPrefs(fs::path())));
  ASSERT_TRUE(isDefault(loadPrefs(tempDir())));   // a folder, not a file
}

void test_empty_file_gives_defaults() {
  const fs::path f = tempDir() / "empty.prefs";
  writeFile(f, "");
  ASSERT_TRUE(isDefault(loadPrefs(f)));
}

void test_corrupt_file_gives_defaults() {
  const fs::path f = tempDir() / "corrupt.prefs";
  writeFile(f, "{\"wear\": \"Heavy\"}\n=Heavy\nwear\n\x01\x02garbage=\n");
  ASSERT_TRUE(isDefault(loadPrefs(f)));
  writeFile(f, std::string("size=90\n\0\0\0binary", 17));   // binary content: the whole file is ignored
  ASSERT_TRUE(isDefault(loadPrefs(f)));
  writeFile(f, std::string(300 * 1024, 'x'));                 // oversized
  ASSERT_TRUE(isDefault(loadPrefs(f)));
}

// The keys that moved to Common.prefs (wear, notes, tapeFont, valuesFont) are ignored when read and never written: the
// file keeps SIZE only.
void test_only_size_is_kept() {
  using FairyTapes::Ui::EditorSize;
  ASSERT_TRUE(parsePrefs("wear=Heavy\nsize=90\n").size == EditorSize::S90);
  ASSERT_TRUE(parsePrefs("wear=Heavy\nnotes=Hide\ntapeFont=RockSalt\nvaluesFont=Standard\n").size == EditorSize::S100);
  Prefs p;
  p.size = EditorSize::S125;
  const std::string text = serializePrefs(p);
  ASSERT_TRUE(text == "# Fairy Tapes - Pillow Talk user preferences (safe to delete: defaults are used)\nsize=125\n");
  for (const char* gone : {"wear=", "notes=", "tapeFont=", "valuesFont=", "recallMarks="})
    ASSERT_TRUE(text.find(gone) == std::string::npos);
}

// size= (SIZE of the editor window, this plug-in only): 75 / 90 / 100 / 125 or the label ("90 %"); anything else is the
// default 100 on its own; every size is written back and read again with the rest unchanged.
void test_size_key() {
  using FairyTapes::Ui::EditorSize;
  ASSERT_TRUE(parsePrefs("size=90\n").size == EditorSize::S90 && parsePrefs("size=125 %\n").size == EditorSize::S125);
  ASSERT_TRUE(parsePrefs("size=75\n").size == EditorSize::S75 && parsePrefs("size=100\n").size == EditorSize::S100);
  for (const char* bad : {"size=80\n", "size=\n", "size=big\n", "size=-90\n", "size=1250\n"})
    ASSERT_TRUE(parsePrefs(bad).size == EditorSize::S100);
  ASSERT_TRUE(parsePrefs("size=huge\nsize=75\n").size == EditorSize::S75);   // a bad line is skipped, the next one counts
  const fs::path f = tempDir() / "size" / "PillowTalk.prefs";
  for (EditorSize z : {EditorSize::S75, EditorSize::S90, EditorSize::S100, EditorSize::S125}) {
    Prefs p;
    p.size = z;
    const std::string text = serializePrefs(p);
    ASSERT_TRUE(text.find(std::string("size=") + FairyTapes::Ui::sizeKey(z) + "\n") != std::string::npos);
    ASSERT_TRUE(savePrefs(f, p));
    const Prefs q = loadPrefs(f);
    ASSERT_TRUE(q.size == z);
  }
  std::error_code ec;
  ASSERT_TRUE(!fs::exists(fs::path(f) += ".tmp", ec));   // no temporary file left behind
}

void test_save_fails_on_unwritable_path() {
  ASSERT_TRUE(!savePrefs(fs::path(), Prefs{}));
  const fs::path blocker = tempDir() / "blocker";
  writeFile(blocker, "a file, not a folder");
  ASSERT_TRUE(!savePrefs(blocker / "PillowTalk.prefs", Prefs{}));   // parent is a file
  const fs::path dirAsFile = tempDir() / "is_a_dir";
  std::error_code ec;
  fs::create_directories(dirAsFile, ec);
  ASSERT_TRUE(!savePrefs(dirAsFile, Prefs{}));                       // target is a folder
}

void test_path_per_os() {
#if defined(_WIN32)
  ASSERT_TRUE(prefsPathFor("C:/Users/u", "", "C:/Users/u/AppData/Roaming") ==
              fs::path("C:/Users/u/AppData/Roaming") / "FairyTapes" / "PillowTalk.prefs");
  ASSERT_TRUE(prefsPathFor("", "", "").empty());
#elif defined(__APPLE__)
  ASSERT_TRUE(prefsPathFor("/Users/u", "", "") ==
              fs::path("/Users/u/Library/Application Support/FairyTapes/PillowTalk.prefs"));
  ASSERT_TRUE(prefsPathFor("", "", "").empty());
#else
  ASSERT_TRUE(prefsPathFor("/home/u", "", "") == fs::path("/home/u/.config/FairyTapes/PillowTalk.prefs"));
  ASSERT_TRUE(prefsPathFor("/home/u", "/xdg", "") == fs::path("/xdg/FairyTapes/PillowTalk.prefs"));
  ASSERT_TRUE(prefsPathFor("/home/u", "relative/xdg", "") == fs::path("/home/u/.config/FairyTapes/PillowTalk.prefs"));
  ASSERT_TRUE(prefsPathFor("", "", "").empty());   // no home: no file (defaults, writes fail)
#endif
  // Own file, never The Stripper's.
  ASSERT_TRUE(prefsPath().empty() || prefsPath().filename() == "PillowTalk.prefs");
}

} // namespace

int main() {
  RUN_TEST(test_defaults);
  RUN_TEST(test_missing_file_gives_defaults);
  RUN_TEST(test_empty_file_gives_defaults);
  RUN_TEST(test_corrupt_file_gives_defaults);
  RUN_TEST(test_only_size_is_kept);
  RUN_TEST(test_size_key);
  RUN_TEST(test_save_fails_on_unwritable_path);
  RUN_TEST(test_path_per_os);
  std::error_code ec;
  fs::remove_all(tempDir(), ec);
  std::printf("pillow_talk_prefs_tests: %d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
