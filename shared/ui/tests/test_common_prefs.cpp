/** Fairy Tapes · shared UI — common preferences file (Common.prefs): parsing, limits, atomic update, path (no VSTGUI). */

#include "fairy_ui/common_prefs.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <system_error>

using namespace FairyTapes::Ui;
namespace fs = std::filesystem;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

// A scratch folder under the system temporary folder, removed by the destructor.
struct Scratch {
  fs::path dir;
  Scratch() {
    std::error_code ec;
    dir = fs::temp_directory_path(ec) / ("fairy_common_prefs_test_" + std::to_string(std::random_device{}()));
    fs::create_directories(dir, ec);
  }
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(dir, ec);
  }
  fs::path operator/(const char* name) const { return dir / name; }
};

void write(const fs::path& f, const std::string& text) {
  std::error_code ec;
  fs::create_directories(f.parent_path(), ec);
  std::ofstream out(f, std::ios::binary | std::ios::trunc);
  out << text;
}

std::string read(const fs::path& f) {
  std::ifstream in(f, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool contains(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

void test_defaults() {
  const CommonPrefs p;
  CHECK(p.wear == WearLevel::Light);
  CHECK(p.notesShown);
  CHECK(p.tapeFont == TapeFontId::Zeyada);
  CHECK(p.handwrittenValues);
  CHECK(p.recallMarks == RecallMode::Auto);
  CHECK(!p.modelFoldersConfigured);
  CHECK(p.modelFolders.empty());
}

void test_parse_every_key() {
  const std::string text =
      "wear=Heavy\nnotes=Hide\ntapeFont=RockSalt\nvaluesFont=Standard\nrecallMarks=Manual\nmodelFolders=set\n"
      "modelFolder=/a\nmodelFolder=/b\n";
  const CommonPrefs p = parseCommonPrefs(text);
  CHECK(p.wear == WearLevel::Heavy);
  CHECK(!p.notesShown);
  CHECK(p.tapeFont == TapeFontId::RockSalt);
  CHECK(!p.handwrittenValues);
  CHECK(p.recallMarks == RecallMode::Manual);
  CHECK(p.modelFoldersConfigured);
  CHECK((p.modelFolders == std::vector<std::string>{"/a", "/b"}));
  CHECK(parseCommonPrefsEx(text).present == 63);
  CHECK(parseCommonPrefs("tapeFont=HomemadeApple\n").tapeFont == TapeFontId::HomemadeApple);
}

void test_bad_values_fall_back_one_by_one() {
  const CommonPrefsRead r = parseCommonPrefsEx("wear=Rusty\nnotes=Hide\ntapeFont=Comic\nrecallMarks=Sometimes\n");
  CHECK(r.prefs.wear == WearLevel::Light);
  CHECK(!r.prefs.notesShown);
  CHECK(r.prefs.tapeFont == TapeFontId::Zeyada);
  CHECK(r.prefs.recallMarks == RecallMode::Auto);
  CHECK(r.present == kCkNotes);
}

void test_unknown_keys_and_comments_and_spaces() {
  const CommonPrefs p = parseCommonPrefs("# c\n  wear = Heavy  \r\nunknown=1\n=x\nplain\n");
  CHECK(p.wear == WearLevel::Heavy);
  CHECK(p.notesShown && p.tapeFont == TapeFontId::Zeyada);
}

void test_folder_limits() {
  std::string many;
  for (int i = 0; i < 70; ++i) many += "modelFolder=/f" + std::to_string(i) + "\n";
  CHECK(parseCommonPrefs(many).modelFolders.size() == kMaxModelFolders);

  std::string odd = "modelFolder=/" + std::string(kMaxFolderBytes, 'x') + "\n";   // 4097 bytes
  odd += "modelFolder=\n";
  odd += std::string("modelFolder=/a\rb\n");
  odd += "modelFolder=/ok\nmodelFolder=/ok\n";
  const CommonPrefs p = parseCommonPrefs(odd);
  CHECK((p.modelFolders == std::vector<std::string>{"/ok"}));

  const std::string edge = "modelFolder=/" + std::string(kMaxFolderBytes - 1, 'x') + "\n";   // exactly 4096 bytes
  CHECK(parseCommonPrefs(edge).modelFolders.size() == 1);
}

void test_load_problems_give_defaults() {
  Scratch s;
  CHECK(loadCommonPrefs(s / "missing.prefs") == CommonPrefs{});
  CHECK(loadCommonPrefs(fs::path{}) == CommonPrefs{});
  fs::create_directories(s / "isdir.prefs");
  CHECK(loadCommonPrefs(s / "isdir.prefs") == CommonPrefs{});
  write(s / "binary.prefs", std::string("wear=Off\n\0\0\0binary", 18));
  CHECK(loadCommonPrefs(s / "binary.prefs") == CommonPrefs{});
  write(s / "big.prefs", std::string(300 * 1024, 'x'));
  CHECK(loadCommonPrefs(s / "big.prefs") == CommonPrefs{});
  write(s / "bigvalid.prefs", "wear=Off\n" + std::string(kMaxCommonPrefsBytes, '#'));
  CHECK(loadCommonPrefs(s / "bigvalid.prefs") == CommonPrefs{});
}

void test_round_trip() {
  Scratch s;
  const fs::path f = s.dir / "nested" / "FairyTapes" / "Common.prefs";
  for (WearLevel w : {WearLevel::Off, WearLevel::Light, WearLevel::Heavy})
    for (TapeFontId t : {TapeFontId::Zeyada, TapeFontId::RockSalt, TapeFontId::HomemadeApple})
      for (bool notes : {false, true})
        for (bool values : {false, true})
          for (RecallMode r : {RecallMode::Auto, RecallMode::Manual}) {
            CommonPrefs p;
            p.wear = w; p.tapeFont = t; p.notesShown = notes; p.handwrittenValues = values; p.recallMarks = r;
            p.modelFoldersConfigured = true;
            p.modelFolders = {"/x y", "/z"};
            write(f, serializeCommonPrefs(p));
            CHECK(loadCommonPrefs(f) == p);
          }
  // Through the update path: creates the folders, leaves no temporary file.
  fs::remove_all(s.dir / "nested");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Heavy; p.recallMarks = RecallMode::Manual; }));
  CHECK(loadCommonPrefs(f).wear == WearLevel::Heavy);
  CHECK(loadCommonPrefs(f).recallMarks == RecallMode::Manual);
  int leftovers = 0;
  for (const auto& e : fs::directory_iterator(f.parent_path()))
    if (e.path().extension() == ".tmp") ++leftovers;
  CHECK(leftovers == 0);
}

void test_serialize_only_present_keys() {
  CommonPrefs p;
  p.modelFoldersConfigured = true;
  p.modelFolders = {"/a"};
  const std::string text = serializeCommonPrefs(p, kCkWear);
  CHECK(contains(text, "wear=Light\n"));
  CHECK(!contains(text, "notes="));
  CHECK(!contains(text, "modelFolder"));
  CHECK(contains(serializeCommonPrefs(p, kCkFolders), "modelFolders=set\nmodelFolder=/a\n"));
  CommonPrefs q;   // not configured: no folder lines at all
  CHECK(!contains(serializeCommonPrefs(q), "modelFolder"));
  CHECK(contains(serializeCommonPrefs(q), "recallMarks=Auto\n"));
}

void test_update_changes_only_its_key() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "wear=Heavy\ntapeFont=RockSalt\n");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));
  const CommonPrefs p = loadCommonPrefs(f);
  CHECK(p.wear == WearLevel::Heavy);
  CHECK(p.tapeFont == TapeFontId::RockSalt);
  CHECK(!p.notesShown);
  const std::string text = read(f);
  CHECK(contains(text, "notes=Hide"));
  CHECK(!contains(text, "valuesFont"));
  CHECK(!contains(text, "recallMarks"));
  CHECK(!contains(text, "modelFolder"));
}

void test_update_keeps_unknown_lines() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "futureKey=7\nwear=Heavy\n");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Off; }));
  const std::string text = read(f);
  CHECK(contains(text, "futureKey=7"));
  CHECK(contains(text, "wear=Off"));
  CHECK(!contains(text, "wear=Heavy"));
  // and again: the unknown line is not duplicated
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));
  const std::string again = read(f);
  CHECK(again.find("futureKey=7") == again.rfind("futureKey=7"));
}

void test_update_rereads_before_writing() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "wear=Heavy\n");
  const CommonPrefs stale = loadCommonPrefs(f);   // the first "plug-in" read it, then looked away
  CHECK(stale.wear == WearLevel::Heavy);
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Off; }));      // the second plug-in
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));         // the first, another key
  const CommonPrefs p = loadCommonPrefs(f);
  CHECK(p.wear == WearLevel::Off);
  CHECK(!p.notesShown);
  const std::string text = read(f);
  CHECK(contains(text, "wear=Off") && contains(text, "notes=Hide"));
}

size_t count(const std::string& text, const std::string& what) {
  size_t n = 0;
  for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) ++n;
  return n;
}

void test_update_keeps_unusable_known_lines() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  // Values a newer plug-in may have written (or that are damaged), and a folder line without "modelFolders=set".
  write(f, "wear=Rusty\ntapeFont=Future\nrecallMarks=Smart\nmodelFolder=/x\nnotes=Show\n");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));
  std::string text = read(f);
  CHECK(contains(text, "wear=Rusty"));
  CHECK(contains(text, "tapeFont=Future"));
  CHECK(contains(text, "recallMarks=Smart"));
  CHECK(contains(text, "modelFolder=/x"));
  CHECK(count(text, "notes=") == 1 && contains(text, "notes=Hide"));
  CHECK(!loadCommonPrefs(f).notesShown);
  // A second unrelated update leaves them alone and adds nothing twice.
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.handwrittenValues = false; }));
  text = read(f);
  CHECK(count(text, "wear=Rusty") == 1 && count(text, "tapeFont=Future") == 1 && count(text, "modelFolder=/x") == 1);
  CHECK(count(text, "notes=") == 1 && count(text, "valuesFont=") == 1);
  // The key being changed: its unusable old line is replaced by the new value, not repeated.
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Heavy; }));
  text = read(f);
  CHECK(!contains(text, "wear=Rusty") && count(text, "wear=") == 1 && contains(text, "wear=Heavy"));
  CHECK(contains(text, "tapeFont=Future"));
  // An unusable value of a key that is present with a valid one earlier: one line only.
  write(f, "notes=Hide\nnotes=Perhaps\n");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Off; }));
  text = read(f);
  CHECK(count(text, "notes=") == 1 && contains(text, "notes=Hide"));
  // Folder lines over the limit stay; configured lists are written once.
  const std::string longFolder = "modelFolder=/" + std::string(kMaxFolderBytes, 'x');
  write(f, "modelFolders=set\nmodelFolders=Future\nmodelFolder=/a\n" + longFolder + "\n");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));
  text = read(f);
  CHECK(count(text, "modelFolders=") == 1 && count(text, "modelFolder=/a") == 1 && contains(text, longFolder));
  CHECK((loadCommonPrefs(f).modelFolders == std::vector<std::string>{"/a"}));
  // Un-configuring the list removes its lines.
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.modelFoldersConfigured = false; p.modelFolders.clear(); }));
  text = read(f);
  CHECK(!contains(text, "modelFolders=set") && !contains(text, "modelFolder=/a"));
}

void test_update_repairs_a_corrupt_file() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, std::string("wear=Off\n\0\0binary\xff\xfe", 20));
  CHECK(loadCommonPrefs(f) == CommonPrefs{});
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Heavy; }));
  CHECK(loadCommonPrefs(f).wear == WearLevel::Heavy);
  CHECK(read(f).find('\0') == std::string::npos);
  // too big
  write(f, std::string(300 * 1024, 'x'));
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));
  CHECK(!loadCommonPrefs(f).notesShown);
  CHECK(fs::file_size(f) < 1024);
}

void test_update_fails_on_unwritable_path() {
  Scratch s;
  const auto bump = [](CommonPrefs& p) { p.wear = WearLevel::Heavy; };
  CHECK(!updateCommonPrefs(fs::path{}, bump));
  fs::create_directories(s / "isdir.prefs");
  CHECK(!updateCommonPrefs(s / "isdir.prefs", bump));
  write(s / "parentfile", "x");
  CHECK(!updateCommonPrefs(s / "parentfile" / "Common.prefs", bump));
}

void test_path_per_os() {
#if defined(_WIN32)
  CHECK(commonPrefsPathFor("", "", "").empty());
  CHECK(commonPrefsPathFor("", "", "C:\\Users\\a\\AppData\\Roaming") ==
        fs::path("C:\\Users\\a\\AppData\\Roaming") / "FairyTapes" / "Common.prefs");
#elif defined(__APPLE__)
  CHECK(commonPrefsPathFor("", "", "").empty());
  CHECK(commonPrefsPathFor("/Users/a", "", "") == fs::path("/Users/a/Library/Application Support/FairyTapes/Common.prefs"));
#else
  CHECK(commonPrefsPathFor("/home/a", "/cfg", "") == fs::path("/cfg/FairyTapes/Common.prefs"));
  CHECK(commonPrefsPathFor("/home/a", "relative/cfg", "") == fs::path("/home/a/.config/FairyTapes/Common.prefs"));
  CHECK(commonPrefsPathFor("/home/a", "", "") == fs::path("/home/a/.config/FairyTapes/Common.prefs"));
  CHECK(commonPrefsPathFor("", "", "").empty());
  CHECK(commonPrefsPathFor("", "relative/cfg", "").empty());
  CHECK(commonPrefsPathFor("/home/a", "/cfg", "").filename() == "Common.prefs");
  CHECK(commonPrefsPathFor("/home/a", "/cfg", "").parent_path().filename() == "FairyTapes");
#endif
}

void test_override() {
  setCommonPrefsPathOverride({});
  const fs::path env = commonPrefsPath();
  const fs::path x = fs::path("/tmp") / "somewhere" / "Common.prefs";
  setCommonPrefsPathOverride(x);
  CHECK(commonPrefsPath() == x);
  setCommonPrefsPathOverride({});
  CHECK(commonPrefsPath() == env);
}
} // namespace

int main() {
  test_defaults();
  test_parse_every_key();
  test_bad_values_fall_back_one_by_one();
  test_unknown_keys_and_comments_and_spaces();
  test_folder_limits();
  test_load_problems_give_defaults();
  test_round_trip();
  test_serialize_only_present_keys();
  test_update_changes_only_its_key();
  test_update_keeps_unknown_lines();
  test_update_rereads_before_writing();
  test_update_keeps_unusable_known_lines();
  test_update_repairs_a_corrupt_file();
  test_update_fails_on_unwritable_path();
  test_path_per_os();
  test_override();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("fairy_ui_common_prefs_tests: ok");
  return 0;
}
