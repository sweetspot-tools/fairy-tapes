/**
 * Fairy Tapes · The Stripper — the plug-in's own preferences file (preferences.h): only the meter times and the last tab of
 * the back live there (the appearance, RECALL MARKS and the model folders are in the suite's Common.prefs,
 * fairy_ui/common_prefs.h, tested in shared/ui/tests); defaults, corrupt input, the keys of older versions ignored, atomic
 * write, round trip. Header-only, no SDK.
 */

#include "preferences.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

using namespace FairyTapes::TheStripper;
namespace fs = std::filesystem;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

struct TempDir {
  fs::path root;
  TempDir() {
    root = fs::temp_directory_path() / ("stripper_prefs_" + std::to_string(std::random_device{}()));
    fs::create_directories(root);
  }
  ~TempDir() { std::error_code ec; fs::remove_all(root, ec); }
};

void write(const fs::path& p, const std::string& content) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << content;
}

bool isDefault(const Preferences& p) {
  const Preferences d;
  return p.meterHoldSeconds == d.meterHoldSeconds && p.meterReleaseDbPerSec == d.meterReleaseDbPerSec && p.backTab == d.backTab;
}

void test_defaults_match_the_spec() {
  const Preferences d;
  CHECK(d.meterHoldSeconds == 1.5);
  CHECK(d.meterReleaseDbPerSec == 20.0);
  CHECK(d.backTab == BackTab::Settings);
}

// The keys that moved to Common.prefs (wear, notes, tapeFont, valuesFont, the model folders) are ignored when read and never
// written: the file keeps the meter times and the last tab of the back only.
void test_only_own_keys_are_kept() {
  const Preferences p = parsePreferences("wear=Heavy\nnotes=Hide\ntapeFont=RockSalt\nvaluesFont=Standard\nmodelFolders=set\n"
                                         "modelFolder=/models\nmeterHoldSeconds=3\nmeterReleaseDbPerSec=40\nbackTab=Credits\n");
  CHECK(p.meterHoldSeconds == 3.0 && p.meterReleaseDbPerSec == 40.0 && p.backTab == BackTab::Credits);
  const std::string text = serializePreferences(p);
  CHECK(text == "# Fairy Tapes - The Stripper user preferences (safe to delete: defaults are used)\n"
                "meterHoldSeconds=3\nmeterReleaseDbPerSec=40\nbackTab=Credits\n");
  for (const char* gone : {"wear=", "notes=", "tapeFont=", "valuesFont=", "recallMarks=", "modelFolders=", "modelFolder="})
    CHECK(text.find(gone) == std::string::npos);
}

void test_missing_file_gives_defaults() {
  TempDir t;
  CHECK(isDefault(loadPreferences(t.root / "nope" / "x.prefs")));
  CHECK(isDefault(loadPreferences("")));
}

void test_corrupt_files_give_defaults_without_crashing() {
  TempDir t;
  std::string garbage;
  for (int i = 0; i < 4096; ++i) garbage.push_back(static_cast<char>((i * 131 + 7) & 0xFF));
  write(t.root / "garbage.prefs", garbage);
  CHECK(isDefault(loadPreferences(t.root / "garbage.prefs")));
  write(t.root / "empty.prefs", "");
  CHECK(isDefault(loadPreferences(t.root / "empty.prefs")));
  write(t.root / "text.prefs", "this is not a preferences file\n=\n====\n\n#\nwear\n");
  CHECK(isDefault(loadPreferences(t.root / "text.prefs")));
  // a directory where the file should be
  fs::create_directories(t.root / "dir.prefs");
  CHECK(isDefault(loadPreferences(t.root / "dir.prefs")));
  // far too large: refused, not read
  write(t.root / "huge.prefs", std::string(2 * 1024 * 1024, 'a'));
  CHECK(isDefault(loadPreferences(t.root / "huge.prefs")));
}

void test_invalid_values_fall_back_per_key() {
  const Preferences p = parsePreferences("backTab=Buttons\nmeterHoldSeconds=abc\nmeterReleaseDbPerSec=nan\n");
  CHECK(p.backTab == BackTab::Buttons);           // the valid one survives
  CHECK(p.meterHoldSeconds == 1.5);               // the invalid ones take their default
  CHECK(p.meterReleaseDbPerSec == 20.0);
}

void test_back_tab() {
  CHECK(Preferences().backTab == BackTab::Settings);                       // default: SETTINGS
  CHECK(parsePreferences("backTab=Credits\n").backTab == BackTab::Credits);
  CHECK(parsePreferences("backTab=Buttons\n").backTab == BackTab::Buttons);
  CHECK(parsePreferences("backTab=Routing\n").backTab == BackTab::Routing);
  CHECK(parsePreferences("backTab=Nonsense\n").backTab == BackTab::Settings);
  Preferences in; in.backTab = BackTab::Buttons;
  CHECK(parsePreferences(serializePreferences(in)).backTab == BackTab::Buttons);   // round trip
}

void test_numbers_are_clamped() {
  Preferences p = parsePreferences("meterHoldSeconds=9999\nmeterReleaseDbPerSec=0.0001\n");
  CHECK(p.meterHoldSeconds == kMaxMeterHoldSeconds);
  CHECK(p.meterReleaseDbPerSec == kMinMeterReleaseDbPerSec);
  p = parsePreferences("meterHoldSeconds=-3\nmeterReleaseDbPerSec=99999\n");
  CHECK(p.meterHoldSeconds == 0.0);
  CHECK(p.meterReleaseDbPerSec == kMaxMeterReleaseDbPerSec);
}

void test_unknown_keys_and_comments_are_ignored() {
  const Preferences p = parsePreferences("# comment\nfutureKey=1\n\n  backTab = Routing  \r\nrandom\n");
  CHECK(p.backTab == BackTab::Routing);   // spaces and CRLF tolerated
}

void test_round_trip() {
  TempDir t;
  Preferences in;
  in.meterHoldSeconds = 3.25;
  in.meterReleaseDbPerSec = 40.5;
  in.backTab = BackTab::Routing;
  const fs::path file = t.root / "sub" / "dir" / "the-stripper.prefs";   // parent folders are created
  CHECK(savePreferences(file, in));
  const Preferences out = loadPreferences(file);
  CHECK(out.meterHoldSeconds == in.meterHoldSeconds && out.meterReleaseDbPerSec == in.meterReleaseDbPerSec);
  CHECK(out.backTab == in.backTab);
}

void test_save_is_atomic_and_leaves_no_temp_files() {
  TempDir t;
  const fs::path file = t.root / "p.prefs";
  write(file, "backTab=Credits\n");
  Preferences in; in.backTab = BackTab::Buttons;
  CHECK(savePreferences(file, in));
  CHECK(loadPreferences(file).backTab == BackTab::Buttons);   // replaced, not appended
  int files = 0;
  for (const auto& e : fs::directory_iterator(t.root)) { (void)e; ++files; }
  CHECK(files == 1);   // no temporary file left behind
}

void test_save_fails_cleanly_when_the_folder_is_not_writable() {
  TempDir t;
  write(t.root / "blocker", "x");   // a file where a folder is needed
  Preferences in;
  CHECK(!savePreferences(t.root / "blocker" / "sub" / "p.prefs", in));   // reports failure, no crash
  CHECK(!savePreferences("", in));
}

void test_default_path_is_per_platform_and_per_plugin() {
  const fs::path p = preferencesPath("TheStripper", "/home/u", "/home/u/.config");
  CHECK(p.filename() == "TheStripper.prefs");
  CHECK(p.parent_path().filename() == "FairyTapes");
}

// The default model folders hang off the user's home: $HOME, or on Windows (where HOME is normally unset) %USERPROFILE%,
// then %HOMEDRIVE%%HOMEPATH%; empty when none is set.
void test_user_home_falls_back_to_the_windows_variables() {
  CHECK(userHomeFrom("/home/u", "C:\\Users\\u", nullptr, nullptr) == "/home/u");
  CHECK(userHomeFrom(nullptr, "C:\\Users\\u", "D:", "\\x") == "C:\\Users\\u");
  CHECK(userHomeFrom("", "C:\\Users\\u", nullptr, nullptr) == "C:\\Users\\u");
  CHECK(userHomeFrom(nullptr, nullptr, "D:", "\\Users\\u") == "D:\\Users\\u");
  CHECK(userHomeFrom(nullptr, nullptr, "D:", nullptr).empty());
  CHECK(userHomeFrom(nullptr, nullptr, nullptr, nullptr).empty());
}
} // namespace

int main() {
  test_defaults_match_the_spec();
  test_missing_file_gives_defaults();
  test_corrupt_files_give_defaults_without_crashing();
  test_invalid_values_fall_back_per_key();
  test_back_tab();
  test_numbers_are_clamped();
  test_unknown_keys_and_comments_are_ignored();
  test_only_own_keys_are_kept();
  test_round_trip();
  test_save_is_atomic_and_leaves_no_temp_files();
  test_save_fails_cleanly_when_the_folder_is_not_writable();
  test_default_path_is_per_platform_and_per_plugin();
  test_user_home_falls_back_to_the_windows_variables();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("test_preferences: ok");
  return 0;
}
