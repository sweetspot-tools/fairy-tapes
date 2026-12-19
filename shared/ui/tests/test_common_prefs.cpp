/** Fairy Tapes · shared UI — common preferences file (Common.prefs): parsing, limits, atomic update, path (no VSTGUI). */

#include "fairy_ui/common_prefs.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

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
  write(s / "binary.prefs", "wear=Off\n" + std::string(3, '\0') + "binary");
  CHECK(loadCommonPrefs(s / "binary.prefs") == CommonPrefs{});
  write(s / "big.prefs", std::string(kMaxCommonPrefsBytes + 1, 'x'));
  CHECK(loadCommonPrefs(s / "big.prefs") == CommonPrefs{});
  write(s / "bigvalid.prefs", "wear=Off\n" + std::string(kMaxCommonPrefsBytes, '#'));
  CHECK(loadCommonPrefs(s / "bigvalid.prefs") == CommonPrefs{});
}

// A file just under the cap is read, one byte over is not (the cap is 512 KiB: the largest list the writer accepts must load).
void test_size_cap_edges() {
  Scratch s;
  const std::string head = "wear=Heavy\n";
  write(s / "exact.prefs", head + std::string(kMaxCommonPrefsBytes - head.size() - 1, '#') + "\n");
  CHECK(fs::file_size(s / "exact.prefs") == kMaxCommonPrefsBytes);
  CHECK(loadCommonPrefs(s / "exact.prefs").wear == WearLevel::Heavy);
  write(s / "over.prefs", head + std::string(kMaxCommonPrefsBytes - head.size() + 1, '#'));
  CHECK(fs::file_size(s / "over.prefs") == kMaxCommonPrefsBytes + 1);
  CHECK(loadCommonPrefs(s / "over.prefs") == CommonPrefs{});
  CHECK(kMaxCommonPrefsBytes >= kMaxModelFolders * (std::string("modelFolder=\n").size() + kMaxFolderBytes));
}

// A UTF-8 byte order mark at the start of the file must not hide the first key.
void test_bom_keeps_the_first_key() {
  const std::string bom = "\xEF\xBB\xBF";
  const CommonPrefs p = parseCommonPrefs(bom + "wear=Heavy\nnotes=Hide\n");
  CHECK(p.wear == WearLevel::Heavy && !p.notesShown);
  const CommonPrefs q = parseCommonPrefs(bom + "modelFolders=set\nmodelFolder=/a\n");
  CHECK(q.modelFoldersConfigured && q.modelFolders == std::vector<std::string>{"/a"});

  Scratch s;
  write(s / "Common.prefs", bom + "tapeFont=RockSalt\nwear=Off\n");
  CHECK(loadCommonPrefs(s / "Common.prefs").tapeFont == TapeFontId::RockSalt);
  // A write through updateCommonPrefs neither loses the first key nor repeats it.
  CHECK(updateCommonPrefs(s / "Common.prefs", [](CommonPrefs& c) { c.notesShown = false; }));
  const std::string text = read(s / "Common.prefs");
  CHECK(contains(text, "tapeFont=RockSalt") && contains(text, "wear=Off") && contains(text, "notes=Hide"));
  CHECK(!contains(text, "\xEF\xBB\xBF"));
  CHECK(text.find("tapeFont=") == text.rfind("tapeFont="));
}

void test_bom_in_a_migrated_file() {
  const std::string bom = "\xEF\xBB\xBF";
  Scratch s;
  write(s / "Old.prefs", bom + "modelFolders=set\nmodelFolder=/a\nmodelFolder=/b\nwear=Heavy\n");
  const CommonPrefs r = loadCommonPrefsMigrated(s / "Common.prefs");
  CHECK(r.modelFoldersConfigured && (r.modelFolders == std::vector<std::string>{"/a", "/b"}));
  CHECK(r.wear == WearLevel::Heavy);
  Scratch t;   // the first key of the old file is the one that used to be lost
  write(t / "Old.prefs", bom + "wear=Heavy\n");
  CHECK(loadCommonPrefsMigrated(t / "Common.prefs").wear == WearLevel::Heavy);
}

// Folders are written once each, in the order of the first occurrence, and the cap counts the ones written.
void test_folders_are_deduplicated_on_write() {
  CommonPrefs c;
  c.modelFoldersConfigured = true;
  c.modelFolders = {"/a", "/b", "/a", "/c", "/b"};
  const std::string text = serializeCommonPrefs(c);
  CHECK(text.find("modelFolder=/a\n") == text.rfind("modelFolder=/a\n"));
  CHECK(text.find("modelFolder=/b\n") == text.rfind("modelFolder=/b\n"));
  CHECK((parseCommonPrefs(text).modelFolders == std::vector<std::string>{"/a", "/b", "/c"}));

  Scratch s;
  CHECK(updateCommonPrefs(s / "Common.prefs", [&](CommonPrefs& x) { x = c; }));
  const std::string file = read(s / "Common.prefs");
  CHECK(file.find("modelFolder=/a\n") == file.rfind("modelFolder=/a\n"));
  CHECK((loadCommonPrefs(s / "Common.prefs").modelFolders == std::vector<std::string>{"/a", "/b", "/c"}));

  // Duplicates do not use up the 64 places.
  CHECK(updateCommonPrefs(s / "Common.prefs", [](CommonPrefs& x) {
    x.modelFoldersConfigured = true;
    x.modelFolders.clear();
    for (int i = 0; i < 70; ++i) {
      x.modelFolders.push_back("/d" + std::to_string(i));
      x.modelFolders.push_back("/d" + std::to_string(i));
    }
  }));
  const CommonPrefs r = loadCommonPrefs(s / "Common.prefs");
  CHECK(r.modelFolders.size() == kMaxModelFolders);
  CHECK(r.modelFolders.front() == "/d0" && r.modelFolders.back() == "/d63");
}

// Unusable folder entries never reach the file: a newline or a carriage return would inject a line of its own (here a
// "wear=Heavy"), a NUL would cut the path, an empty or oversized path is not a folder. Only the usable ones are written, and
// reading the file back gives the same list with the other keys untouched.
void test_hostile_folder_entries_never_reach_the_file() {
  const std::string tooLong = "/" + std::string(kMaxFolderBytes, 'x');   // kMaxFolderBytes + 1 bytes
  const std::vector<std::string> hostile = {"/ok",
                                            "/bad\nwear=Heavy",
                                            std::string("/n") + '\0' + "b",
                                            "/cr\rwear=Heavy",
                                            "",
                                            tooLong,
                                            "/also ok"};
  const std::vector<std::string> usable = {"/ok", "/also ok"};

  // serializeCommonPrefs
  CommonPrefs c;
  c.modelFoldersConfigured = true;
  c.modelFolders = hostile;
  const std::string text = serializeCommonPrefs(c);   // all keys: "wear=Light" is the default, never "wear=Heavy"
  CHECK(!contains(text, "wear=Heavy"));
  CHECK(parseCommonPrefsEx(text).prefs.wear == WearLevel::Light);
  CHECK(text.find('\0') == std::string::npos);
  CHECK(!contains(text, "\r"));
  CHECK(!contains(text, "xxxx"));
  CHECK(parseCommonPrefsEx(text).prefs.modelFolders == usable);

  // updateCommonPrefs, and the file read back
  Scratch s;
  CHECK(updateCommonPrefs(s / "Common.prefs", [&](CommonPrefs& x) {
    x.modelFoldersConfigured = true;
    x.modelFolders = hostile;
  }));
  const std::string file = read(s / "Common.prefs");
  CHECK(!contains(file, "wear="));   // only the changed key (the folders) is written
  CHECK(file.find('\0') == std::string::npos);
  CHECK(!contains(file, "\r"));
  CHECK(!contains(file, "xxxx"));
  const CommonPrefsRead r = parseCommonPrefsEx(file);
  CHECK(r.prefs.modelFoldersConfigured);
  CHECK(r.prefs.modelFolders == usable);
  CHECK(!(r.present & kCkWear));
  const CommonPrefs loaded = loadCommonPrefs(s / "Common.prefs");
  CHECK(loaded.modelFolders == usable);
  CHECK(loaded.wear == WearLevel::Light);   // the default: nothing was injected

  // A list that is only hostile still counts as configured (the user's choice), with no folder lines.
  Scratch t;
  CHECK(updateCommonPrefs(t / "Common.prefs", [&](CommonPrefs& x) {
    x.modelFoldersConfigured = true;
    x.modelFolders = {"/bad\nwear=Heavy", "", std::string(1, '\0')};
  }));
  const std::string only = read(t / "Common.prefs");
  CHECK(!contains(only, "wear=") && !contains(only, "modelFolder="));
  CHECK(loadCommonPrefs(t / "Common.prefs").modelFoldersConfigured);
  CHECK(loadCommonPrefs(t / "Common.prefs").modelFolders.empty());
  CHECK(loadCommonPrefs(t / "Common.prefs").wear == WearLevel::Light);
}

// The largest list the writer accepts (64 folders of 4096 bytes) is far past the old 256 KiB and must read back whole.
void test_largest_folder_list_round_trips() {
  Scratch s;
  std::vector<std::string> folders;
  for (std::size_t i = 0; i < kMaxModelFolders; ++i) {
    std::string f = "/" + std::to_string(1000 + i) + "_";
    f.resize(kMaxFolderBytes, 'x');
    folders.push_back(f);
  }
  CHECK(updateCommonPrefs(s / "Common.prefs", [&](CommonPrefs& c) {
    c.modelFoldersConfigured = true;
    c.modelFolders = folders;
  }));
  CHECK(fs::file_size(s / "Common.prefs") > 256 * 1024);
  CHECK(fs::file_size(s / "Common.prefs") <= kMaxCommonPrefsBytes);
  const CommonPrefs r = loadCommonPrefs(s / "Common.prefs");
  CHECK(r.modelFoldersConfigured && r.modelFolders == folders);
  // and it survives another write of a different key
  CHECK(updateCommonPrefs(s / "Common.prefs", [](CommonPrefs& c) { c.wear = WearLevel::Heavy; }));
  CHECK(loadCommonPrefs(s / "Common.prefs").modelFolders == folders);

  // An old per-plug-in file of that size (up to 288 KiB with its other lines) still migrates.
  Scratch t;
  write(t / "Old.prefs", "wear=Heavy\n" + read(s / "Common.prefs") + std::string(8 * 1024, '#'));
  const CommonPrefs m = loadCommonPrefsMigrated(t / "Common.prefs");
  CHECK(m.modelFolders == folders && m.wear == WearLevel::Heavy);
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
  // The first plug-in changes another key: mutate must see the file as it is now, not the stale copy.
  WearLevel seen = WearLevel::Heavy;
  CHECK(updateCommonPrefs(f, [&](CommonPrefs& p) {
    seen = p.wear;
    p.notesShown = false;
  }));
  CHECK(seen == WearLevel::Off);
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
  write(f, "wear=Off\n" + std::string(2, '\0') + "binary\xff\xfe");
  CHECK(loadCommonPrefs(f) == CommonPrefs{});
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Heavy; }));
  CHECK(loadCommonPrefs(f).wear == WearLevel::Heavy);
  CHECK(read(f).find('\0') == std::string::npos);
  // Too big: valid lines, one byte over the limit. Without the size check the old content would be read and carried over.
  std::string big;
  while (big.size() <= kMaxCommonPrefsBytes) big += "wear=Heavy\n";
  write(f, big);
  CHECK(fs::file_size(f) > kMaxCommonPrefsBytes);
  CHECK(loadCommonPrefs(f) == CommonPrefs{});
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.notesShown = false; }));
  const CommonPrefs repaired = loadCommonPrefs(f);
  CHECK(!repaired.notesShown);
  CHECK(repaired.wear == CommonPrefs{}.wear);   // the old oversized content did not come along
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
// ---- migration from the per-plug-in files (loadCommonPrefsMigrated) ----

void setAge(const fs::path& f, int secondsAgo) {
  std::error_code ec;
  fs::last_write_time(f, fs::file_time_type::clock::now() - std::chrono::seconds(secondsAgo), ec);
}

void test_migrate_copies_a_non_default() {
  Scratch s;
  const std::string pillow = "wear=Light\nnotes=Show\ntapeFont=Zeyada\nvaluesFont=Tape\nsize=90\n";
  const std::string hotline = "wear=Heavy\nnotes=Show\ntapeFont=Zeyada\nvaluesFont=Tape\nsize=100\n";
  write(s / "PillowTalk.prefs", pillow);
  write(s / "Hotline.prefs", hotline);
  const fs::path common = s / "Common.prefs";
  const CommonPrefs r = loadCommonPrefsMigrated(common);
  CHECK(fs::exists(common));
  CHECK(r.wear == WearLevel::Heavy);
  CHECK(r.notesShown && r.tapeFont == TapeFontId::Zeyada && r.handwrittenValues);
  CHECK(r.recallMarks == RecallMode::Auto && !r.modelFoldersConfigured && r.modelFolders.empty());
  const std::string text = read(common);
  CHECK(contains(text, "wear=Heavy\n"));
  CHECK(!contains(text, "notes=") && !contains(text, "tapeFont=") && !contains(text, "valuesFont="));
  CHECK(!contains(text, "recallMarks=") && !contains(text, "modelFolder") && !contains(text, "size="));
  CHECK(read(s / "PillowTalk.prefs") == pillow);   // the plug-in files are left as they were
  CHECK(read(s / "Hotline.prefs") == hotline);
  CHECK(loadCommonPrefs(common) == r);
}

void test_migrate_creates_nothing_when_all_default() {
  Scratch s;
  write(s / "PillowTalk.prefs", "wear=Light\nnotes=Show\ntapeFont=Zeyada\nvaluesFont=Tape\nsize=90\n");
  write(s / "Hotline.prefs", "wear=Light\nrecallMarks=Auto\n");
  write(s / "Empty.prefs", "");
  const fs::path common = s / "Common.prefs";
  CHECK(loadCommonPrefsMigrated(common) == CommonPrefs{});
  CHECK(!fs::exists(common));
  CHECK(loadCommonPrefsMigrated(s.dir / "NoSuchFolder" / "Common.prefs") == CommonPrefs{});
  CHECK(!fs::exists(s.dir / "NoSuchFolder"));
}

void test_migrate_newest_wins() {
  Scratch s;
  write(s / "A.prefs", "tapeFont=RockSalt\n");
  write(s / "B.prefs", "tapeFont=HomemadeApple\n");
  setAge(s / "A.prefs", 3600);
  setAge(s / "B.prefs", 60);   // B is the newer one
  CHECK(loadCommonPrefsMigrated(s / "Common.prefs").tapeFont == TapeFontId::HomemadeApple);

  Scratch t;   // the other way round: the name does not decide
  write(t / "A.prefs", "tapeFont=RockSalt\n");
  write(t / "B.prefs", "tapeFont=HomemadeApple\n");
  setAge(t / "A.prefs", 60);
  setAge(t / "B.prefs", 3600);
  CHECK(loadCommonPrefsMigrated(t / "Common.prefs").tapeFont == TapeFontId::RockSalt);

  Scratch u;   // same time: the first name in alphabetical order wins
  write(u / "B.prefs", "tapeFont=HomemadeApple\n");
  write(u / "A.prefs", "tapeFont=RockSalt\n");
  const auto when = fs::file_time_type::clock::now() - std::chrono::seconds(600);
  std::error_code ec;
  fs::last_write_time(u / "A.prefs", when, ec);
  fs::last_write_time(u / "B.prefs", when, ec);
  CHECK(loadCommonPrefsMigrated(u / "Common.prefs").tapeFont == TapeFontId::RockSalt);

  Scratch v;   // each key group is decided on its own: the newest file offering that group wins
  write(v / "A.prefs", "wear=Heavy\ntapeFont=RockSalt\n");
  write(v / "B.prefs", "wear=Light\ntapeFont=HomemadeApple\n");   // B offers no wear (Light is the default)
  setAge(v / "A.prefs", 3600);
  setAge(v / "B.prefs", 60);
  const CommonPrefs r = loadCommonPrefsMigrated(v / "Common.prefs");
  CHECK(r.wear == WearLevel::Heavy);
  CHECK(r.tapeFont == TapeFontId::HomemadeApple);
}

void test_migrate_keeps_what_common_already_has() {
  Scratch s;
  const fs::path common = s / "Common.prefs";
  write(common, "futureKey=7\nwear=Off\n");
  write(s / "Hotline.prefs", "wear=Heavy\nnotes=Hide\n");
  const CommonPrefs r = loadCommonPrefsMigrated(common);
  CHECK(r.wear == WearLevel::Off);
  CHECK(!r.notesShown);
  const std::string text = read(common);
  CHECK(contains(text, "wear=Off") && !contains(text, "wear=Heavy"));
  CHECK(contains(text, "notes=Hide"));
  CHECK(contains(text, "futureKey=7"));   // the lines already there stay
  CHECK(!contains(text, "tapeFont=") && !contains(text, "valuesFont=") && !contains(text, "recallMarks="));
  // A key that is in Common.prefs with its default value is decided too: it is not migrated over.
  Scratch t;
  write(t / "Common.prefs", "wear=Light\n");
  write(t / "Hotline.prefs", "wear=Heavy\n");
  CHECK(loadCommonPrefsMigrated(t / "Common.prefs").wear == WearLevel::Light);
  CHECK(read(t / "Common.prefs") == "wear=Light\n");   // nothing to migrate: not even rewritten
}

void test_migrate_model_folders_as_a_block() {
  Scratch s;
  write(s / "A.prefs", "modelFolders=set\nmodelFolder=/a1\nmodelFolder=/a2\n");
  write(s / "B.prefs", "modelFolders=set\nmodelFolder=/b1\n");
  setAge(s / "A.prefs", 3600);
  setAge(s / "B.prefs", 60);
  CommonPrefs r = loadCommonPrefsMigrated(s / "Common.prefs");
  CHECK(r.modelFoldersConfigured);
  CHECK((r.modelFolders == std::vector<std::string>{"/b1"}));   // not merged with A's
  const std::string text = read(s / "Common.prefs");
  CHECK(contains(text, "modelFolders=set") && contains(text, "modelFolder=/b1") && !contains(text, "/a1"));
  CHECK(!contains(text, "wear=") && !contains(text, "notes="));

  Scratch t;   // a configured but empty list is a choice, and the newest one
  write(t / "A.prefs", "modelFolders=set\nmodelFolder=/a1\n");
  write(t / "B.prefs", "modelFolders=set\n");
  setAge(t / "A.prefs", 3600);
  setAge(t / "B.prefs", 60);
  r = loadCommonPrefsMigrated(t / "Common.prefs");
  CHECK(r.modelFoldersConfigured && r.modelFolders.empty());
  CHECK(contains(read(t / "Common.prefs"), "modelFolders=set"));

  Scratch u;   // an empty configured list alone is migrated too
  write(u / "A.prefs", "modelFolders=set\n");
  r = loadCommonPrefsMigrated(u / "Common.prefs");
  CHECK(fs::exists(u / "Common.prefs") && r.modelFoldersConfigured && r.modelFolders.empty());
}

void test_migrate_ignores_tmp_and_garbage() {
  Scratch s;
  write(s / "X.prefs.tmp", "wear=Heavy\n");
  write(s / "X.prefs.123.456.tmp", "wear=Heavy\n");
  write(s / "notes.txt", "wear=Heavy\n");
  write(s / "Bin.prefs", "wear=Heavy\n" + std::string(2, '\0') + "binary");
  write(s / "Big.prefs", "wear=Heavy\n" + std::string(kMaxCommonPrefsBytes, '#'));
  fs::create_directories(s / "Dir.prefs");
  const fs::path common = s / "Common.prefs";
  CHECK(loadCommonPrefsMigrated(common) == CommonPrefs{});
  CHECK(!fs::exists(common));

  // At most 32 files are read; the ones that cannot be read do not count.
  Scratch t;
  for (int i = 0; i < 5; ++i) write(t.dir / ("a" + std::to_string(i) + ".prefs"), "wear=Heavy\n" + std::string(1, '\0'));   // binary
  for (int i = 0; i < 31; ++i) {
    char name[32];
    std::snprintf(name, sizeof name, "f%02d.prefs", i);
    write(t.dir / name, "wear=Light\n");   // read, offers nothing
  }
  write(t / "f31.prefs", "wear=Heavy\n");        // the 32nd file read
  write(t / "f32.prefs", "tapeFont=RockSalt\n");   // the 33rd: not read
  const CommonPrefs r = loadCommonPrefsMigrated(t / "Common.prefs");
  CHECK(r.wear == WearLevel::Heavy);
  CHECK(r.tapeFont == TapeFontId::Zeyada);
  CHECK(!contains(read(t / "Common.prefs"), "tapeFont"));
}

void test_migrate_is_idempotent() {
  Scratch s;
  write(s / "Hotline.prefs", "wear=Heavy\nmodelFolders=set\nmodelFolder=/a\n");
  const fs::path common = s / "Common.prefs";
  const CommonPrefs first = loadCommonPrefsMigrated(common);
  CHECK(first.wear == WearLevel::Heavy && first.modelFoldersConfigured);
  setAge(common, 7200);   // so a rewrite would show in the modification time
  const auto stamp = fs::last_write_time(common);
  const std::string text = read(common);
  const CommonPrefs second = loadCommonPrefsMigrated(common);
  CHECK(second == first);
  CHECK(fs::last_write_time(common) == stamp);
  CHECK(read(common) == text);
  // and a plug-in file edited afterwards does not override a key that is now decided
  write(s / "Hotline.prefs", "wear=Off\n");
  CHECK(loadCommonPrefsMigrated(common).wear == WearLevel::Heavy);
  CHECK(fs::last_write_time(common) == stamp);
}

void test_migrate_unknown_folder() {
  CHECK(loadCommonPrefsMigrated(fs::path{}) == CommonPrefs{});
  const bool existed = fs::exists("Common.prefs");
  CHECK(loadCommonPrefsMigrated(fs::path("Common.prefs")) == CommonPrefs{});   // no parent folder
  CHECK(fs::exists("Common.prefs") == existed);
}

// ---- CommonPrefsWatcher -------------------------------------------------------------------------------------------

void test_watcher_sees_a_change() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "wear=Heavy\n");
  CommonPrefsWatcher w(f);
  CHECK(w.prefs() == CommonPrefs{});   // the constructor does not read the file
  CHECK(w.poll());
  CHECK(w.prefs().wear == WearLevel::Heavy);
  CHECK(!w.poll());                    // nothing changed
  CHECK(!w.poll());

  // a change of size is seen even when the modification time is old and the same as before
  setAge(f, 60);
  CHECK(!w.poll());                    // only the date moved: the content is the same
  write(f, "wear=Heavy\nnotes=Hide\n");
  setAge(f, 30);
  CHECK(w.poll());
  CHECK(w.prefs().wear == WearLevel::Heavy && !w.prefs().notesShown);
  CHECK(!w.poll());

  // a new date with the same values is not a change for the caller
  write(f, "# a comment\nwear=Heavy\nnotes=Hide\n");
  CHECK(!w.poll());

  w.reset();                           // forgets the values too: the next poll sees everything as new
  CHECK(w.prefs() == CommonPrefs{});
  CHECK(w.poll());
  CHECK(w.prefs().wear == WearLevel::Heavy);
}

void test_watcher_same_size_same_second() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  const auto now = fs::file_time_type::clock::now();
  std::error_code ec;

  // Same size, same modification time, and the time is within kRecentlyModifiedWindow of `now`: read again.
  write(f, "notes=Show\n");
  CommonPrefsWatcher w(f);
  w.poll(now);
  const auto when = fs::last_write_time(f, ec);
  write(f, "notes=Hide\n");
  fs::last_write_time(f, when, ec);
  CHECK(!ec && fs::last_write_time(f, ec) == when);
  CHECK(w.poll(now));
  CHECK(!w.prefs().notesShown);

  // The time is more than kRecentlyModifiedWindow before `now`, date and size as before: the file is not read again.
  const fs::path g = s / "Other.prefs";
  write(g, "notes=Hide\n");
  setAge(g, 60);
  CommonPrefsWatcher v(g);
  CHECK(v.poll(now));
  CHECK(!v.prefs().notesShown);
  const auto old = fs::last_write_time(g, ec);
  write(g, "notes=Show\n");            // same size
  fs::last_write_time(g, old, ec);     // same date
  CHECK(!v.poll(now));
  CHECK(!v.prefs().notesShown);        // still the old content: it was not read
  CHECK(v.poll(old + std::chrono::seconds(1)));   // the same file, seen as recent: now it is read
  CHECK(v.prefs().notesShown);
}

void test_watcher_file_removed_and_back() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  CommonPrefsWatcher none(f);
  CHECK(!none.poll());                 // no file and defaults before: no change
  CHECK(!none.poll());

  write(f, "wear=Heavy\n");
  CommonPrefsWatcher w(f);
  CHECK(w.poll());
  CHECK(w.prefs().wear == WearLevel::Heavy);
  std::error_code ec;
  fs::remove(f, ec);
  CHECK(w.poll());                     // the user deleted it: back to the defaults
  CHECK(w.prefs() == CommonPrefs{});
  CHECK(!w.poll());
  write(f, "wear=Heavy\n");
  CHECK(w.poll());
  CHECK(w.prefs().wear == WearLevel::Heavy);

  fs::remove(f, ec);                   // a folder where the file should be counts as no file
  fs::create_directories(f, ec);
  CHECK(w.poll());
  CHECK(w.prefs() == CommonPrefs{});
}

void test_watcher_corrupt_file() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "wear=Heavy\n" + std::string(2, '\0') + "binary");
  CommonPrefsWatcher w(f);
  bool threw = false;
  bool changed = true;
  try {
    changed = w.poll();
  } catch (...) {
    threw = true;
  }
  CHECK(!threw);
  CHECK(!changed);                     // defaults before and defaults now
  CHECK(w.prefs() == CommonPrefs{});

  write(f, "wear=Heavy\n");
  CHECK(w.poll());
  write(f, std::string(kMaxCommonPrefsBytes + 1, 'x'));   // oversized
  threw = false;
  try {
    changed = w.poll();
  } catch (...) {
    threw = true;
  }
  CHECK(!threw);
  CHECK(changed);
  CHECK(w.prefs() == CommonPrefs{});

  CommonPrefsWatcher empty{fs::path{}};   // no path at all
  CHECK(!empty.poll());
  CHECK(empty.prefs() == CommonPrefs{});
}

// ---- Process-wide cache -------------------------------------------------------------------------------------------

void test_cache_follows_the_file() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  setCommonPrefsPathOverride(f);
  CHECK(commonRecallMode() == RecallMode::Auto);
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.recallMarks = RecallMode::Manual; }));
  CHECK(commonRecallMode() == RecallMode::Manual);   // the write invalidated the cache
  CHECK(commonPrefsCached().recallMarks == RecallMode::Manual);
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.recallMarks = RecallMode::Auto; }));
  CHECK(commonRecallMode() == RecallMode::Auto);
  setCommonPrefsPathOverride({});
}

void test_cache_external_change() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  setCommonPrefsPathOverride(f);
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.recallMarks = RecallMode::Manual; }));
  CHECK(commonRecallMode() == RecallMode::Manual);
  write(f, "recallMarks=Auto\n");      // not through updateCommonPrefs: within a second the cache may still say Manual
  setCommonPrefsPathOverride(f);       // resetting the override empties the cache
  CHECK(commonRecallMode() == RecallMode::Auto);

  // With the re-check interval at zero the cache looks at the file on every call, as it does once a second.
  common_prefs_detail::cacheRecheckMillis() = 0;
  write(f, "recallMarks=Manual\n");
  CHECK(commonRecallMode() == RecallMode::Manual);   // size changed
  write(f, "recallMarks=Auto\n\n\n");
  CHECK(commonRecallMode() == RecallMode::Auto);
  const fs::path g = s / "Other.prefs";   // same size and same date, but recent: the content is still read again
  write(g, "recallMarks=Auto\n\n\n");
  setCommonPrefsPathOverride(g);
  CHECK(commonRecallMode() == RecallMode::Auto);
  std::error_code ec;
  const auto when = fs::last_write_time(g, ec);
  write(g, "recallMarks=Manual\n");
  fs::last_write_time(g, when, ec);
  CHECK(commonRecallMode() == RecallMode::Manual);
  common_prefs_detail::cacheRecheckMillis() = 1000;
  setCommonPrefsPathOverride({});
}

void test_cache_never_throws() {
  Scratch s;
  bool threw = false;
  const auto probe = [&](const fs::path& file) {
    setCommonPrefsPathOverride(file);
    try {
      CHECK(commonRecallMode() == RecallMode::Auto);
      CHECK(commonPrefsCached() == CommonPrefs{});
    } catch (...) {
      threw = true;
    }
  };
  fs::create_directories(s / "folder.prefs");
  probe(s / "folder.prefs");           // a folder where the file should be
  write(s / "Binary.prefs", "recallMarks=Manual\n" + std::string(2, '\0') + "binary");
  probe(s / "Binary.prefs");
  write(s / "Big.prefs", "recallMarks=Manual\n" + std::string(kMaxCommonPrefsBytes, '#'));
  probe(s / "Big.prefs");
  probe(s / "missing" / "Common.prefs");   // a folder that does not exist
  CHECK(!fs::exists(s / "missing"));       // reading does not create it
#ifndef _WIN32
  // No override and no home folder: the path is empty.
  const char* home = std::getenv("HOME");
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  const std::string oldHome = home ? home : "", oldXdg = xdg ? xdg : "";
  setenv("HOME", "", 1);
  unsetenv("XDG_CONFIG_HOME");
  probe(fs::path{});
  CHECK(commonPrefsPath().empty());
  if (home) setenv("HOME", oldHome.c_str(), 1); else unsetenv("HOME");
  if (xdg) setenv("XDG_CONFIG_HOME", oldXdg.c_str(), 1);
#endif
  CHECK(!threw);
  setCommonPrefsPathOverride({});
}

void test_cache_migrates_once() {
  Scratch s;
  write(s / "Pillow.prefs", "wear=Heavy\nsize=90\n");
  const fs::path common = s / "Common.prefs";
  setCommonPrefsPathOverride(common);
  CHECK(commonPrefsCached().wear == WearLevel::Heavy);
  CHECK(fs::exists(common));
  CHECK(read(common).find("wear=Heavy") != std::string::npos);

  // Later reads of the same file do not look at the plug-in files again.
  write(s / "Pillow.prefs", "wear=Heavy\ntapeFont=RockSalt\n");
  CHECK(updateCommonPrefs(common, [](CommonPrefs& p) { p.notesShown = false; }));
  const CommonPrefs c = commonPrefsCached();
  CHECK(c.wear == WearLevel::Heavy && !c.notesShown);
  CHECK(c.tapeFont == TapeFontId::Zeyada);
  CHECK(read(common).find("tapeFont") == std::string::npos);
  setCommonPrefsPathOverride({});
}

void test_cache_threads() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  setCommonPrefsPathOverride(f);
  std::atomic<bool> stop{false};
  std::atomic<int> bad{0};
  std::atomic<long> reads{0};
  // Only recallMarks is ever written: every value a reader sees is the defaults, or the defaults with Manual marks.
  CommonPrefs manual;
  manual.recallMarks = RecallMode::Manual;
  const CommonPrefs legal[] = {CommonPrefs{}, manual};
  std::vector<std::thread> readers;
  for (int i = 0; i < 4; ++i)
    readers.emplace_back([&] {
      while (!stop) {
        const CommonPrefs p = commonPrefsCached();
        if (!(p == legal[0]) && !(p == legal[1])) ++bad;
        const RecallMode m = commonRecallMode();
        if (m != RecallMode::Auto && m != RecallMode::Manual) ++bad;
        ++reads;
      }
    });
  for (int i = 0; i < 100; ++i)
    updateCommonPrefs(f, [i](CommonPrefs& p) { p.recallMarks = i % 2 ? RecallMode::Manual : RecallMode::Auto; });
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.recallMarks = RecallMode::Manual; }));
  stop = true;
  for (auto& t : readers) t.join();
  CHECK(bad == 0);
  CHECK(reads > 0);
  CHECK(commonRecallMode() == RecallMode::Manual);
  setCommonPrefsPathOverride({});
}

// The cache looks at the file at most once per cacheRecheckMillis (1000 ms), and an old file whose date and size did not
// change is not read again even when it is looked at.
void test_cache_throttles_and_skips_an_unchanged_old_file() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "recallMarks=Auto\n");
  setAge(f, 60);
  CHECK(common_prefs_detail::cacheRecheckMillis() == 1000);
  setCommonPrefsPathOverride(f);
  CHECK(commonRecallMode() == RecallMode::Auto);
  write(f, "recallMarks=Manual\n");   // another size, written behind the cache's back
  setAge(f, 30);
  CHECK(commonRecallMode() == RecallMode::Auto);   // within the second: not even looked at
  common_prefs_detail::cacheRecheckMillis() = 0;
  CHECK(commonRecallMode() == RecallMode::Manual);   // looked at: the size changed
  std::error_code ec;
  const auto old = fs::last_write_time(f, ec);
  write(f, "recallMarks=Auto\n\n\n");   // same size as "recallMarks=Manual\n", and the same old date
  fs::last_write_time(f, old, ec);
  CHECK(!ec && fs::file_size(f) == std::string("recallMarks=Manual\n").size());
  CHECK(commonRecallMode() == RecallMode::Manual);   // looked at, but date and size say unchanged: not read
  setAge(f, 10);
  CHECK(commonRecallMode() == RecallMode::Auto);     // the date moved: read
  common_prefs_detail::cacheRecheckMillis() = 1000;
  setCommonPrefsPathOverride({});
}

// When the migration cannot write Common.prefs, the cache keeps the migrated choices at every later look (it migrates
// again instead of reading the missing file as defaults), and writes them once the write can succeed.
void test_cache_keeps_migrating_while_the_write_fails() {
  Scratch s;
  write(s / "Old.prefs", "wear=Heavy\nsize=90\n");
  const fs::path common = s / "Common.prefs";
  fs::create_directories(common / "blocker");   // a folder where the file should be: every write fails
  setCommonPrefsPathOverride(common);
  common_prefs_detail::cacheRecheckMillis() = 0;
  CHECK(commonPrefsCached().wear == WearLevel::Heavy);
  CHECK(commonPrefsCached().wear == WearLevel::Heavy);
  CHECK(commonPrefsCached().wear == WearLevel::Heavy);
  std::error_code ec;
  fs::remove_all(common, ec);                     // the obstacle is gone: the next look writes the file
  CHECK(commonPrefsCached().wear == WearLevel::Heavy);
  CHECK(fs::is_regular_file(common) && contains(read(common), "wear=Heavy"));
  // Settled: a plug-in file edited afterwards is not migrated again.
  write(s / "Old.prefs", "wear=Heavy\ntapeFont=RockSalt\n");
  CHECK(updateCommonPrefs(common, [](CommonPrefs& p) { p.notesShown = false; }));
  CHECK(commonPrefsCached().tapeFont == TapeFontId::Zeyada);
  common_prefs_detail::cacheRecheckMillis() = 1000;
  setCommonPrefsPathOverride({});
}

// A file full of lines this version does not know, plus the largest folder list: carrying the foreign lines along would
// push the file past the read limit (and it would read as defaults), so they are dropped and the known keys are written.
void test_update_never_writes_past_the_limit() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  std::string text = "wear=Heavy\n";
  for (int i = 0; text.size() < kMaxCommonPrefsBytes - 64; ++i) text += "futureKey" + std::to_string(i) + "=" + std::string(40, 'v') + "\n";
  write(f, text);
  CHECK(fs::file_size(f) <= kMaxCommonPrefsBytes);
  CHECK(loadCommonPrefs(f).wear == WearLevel::Heavy);
  std::vector<std::string> folders;
  for (std::size_t i = 0; i < kMaxModelFolders; ++i) {
    std::string d = "/" + std::to_string(1000 + i) + "_";
    d.resize(kMaxFolderBytes, 'x');
    folders.push_back(d);
  }
  CHECK(updateCommonPrefs(f, [&](CommonPrefs& p) {
    p.modelFoldersConfigured = true;
    p.modelFolders = folders;
  }));
  CHECK(fs::file_size(f) <= kMaxCommonPrefsBytes);
  const CommonPrefs r = loadCommonPrefs(f);
  CHECK(r.wear == WearLevel::Heavy);   // the known key stays
  CHECK(r.modelFoldersConfigured && r.modelFolders == folders);
  CHECK(!contains(read(f), "futureKey"));
  // A small write keeps the foreign lines as before.
  write(f, "futureKey=7\n");
  CHECK(updateCommonPrefs(f, [](CommonPrefs& p) { p.wear = WearLevel::Off; }));
  CHECK(contains(read(f), "futureKey=7"));
}

// A binary (damaged) Common.prefs counts as empty for the migration: the old choices are migrated into a repaired file.
void test_migrate_repairs_a_binary_common_file() {
  Scratch s;
  const fs::path common = s / "Common.prefs";
  write(common, "recallMarks=Manual\n" + std::string(2, '\0') + "binary");
  write(s / "Old.prefs", "wear=Heavy\n");
  const CommonPrefs r = loadCommonPrefsMigrated(common);
  CHECK(r.wear == WearLevel::Heavy);
  CHECK(r.recallMarks == RecallMode::Auto);   // nothing of the damaged file is read
  const std::string text = read(common);
  CHECK(text.find('\0') == std::string::npos && contains(text, "wear=Heavy"));
  CHECK(loadCommonPrefs(common) == r);
}

// "modelFolder=" lines without "modelFolders=set": they are read as a list that is not configured, a plug-in file with only
// such lines offers nothing to the migration, and in Common.prefs they count as the folder key being present.
void test_folder_lines_without_set() {
  const CommonPrefsRead r = parseCommonPrefsEx("modelFolder=/x\nmodelFolder=/y\n");
  CHECK(!r.prefs.modelFoldersConfigured);
  CHECK((r.prefs.modelFolders == std::vector<std::string>{"/x", "/y"}));
  CHECK(r.present == kCkFolders);

  Scratch s;
  write(s / "Old.prefs", "modelFolder=/x\n");
  CHECK(loadCommonPrefsMigrated(s / "Common.prefs") == CommonPrefs{});
  CHECK(!fs::exists(s / "Common.prefs"));

  Scratch t;
  write(t / "Common.prefs", "modelFolder=/x\n");
  write(t / "Old.prefs", "modelFolders=set\nmodelFolder=/old\n");
  const CommonPrefs m = loadCommonPrefsMigrated(t / "Common.prefs");
  CHECK(!m.modelFoldersConfigured);
  CHECK((m.modelFolders == std::vector<std::string>{"/x"}));
  CHECK(read(t / "Common.prefs") == "modelFolder=/x\n");   // not migrated, not rewritten
}
} // namespace

// The migration found old choices but cannot write Common.prefs (here the path is a folder): the choices are still
// returned, and nothing is created or touched.
void test_migrate_returns_the_choices_when_the_write_fails() {
  Scratch s;
  write(s / "Old.prefs", "wear=Heavy\nsize=90\n");
  const fs::path common = s / "Common.prefs";
  fs::create_directories(common);   // unwritable as a file
  const CommonPrefs r = loadCommonPrefsMigrated(common);
  CHECK(r.wear == WearLevel::Heavy);
  CHECK(r.notesShown && r.tapeFont == TapeFontId::Zeyada && r.handwrittenValues && r.recallMarks == RecallMode::Auto);
  CHECK(fs::is_directory(common) && fs::is_empty(common));
  CHECK(read(s / "Old.prefs") == "wear=Heavy\nsize=90\n");
  std::size_t files = 0;
  for (const auto& e : fs::directory_iterator(s.dir)) { (void)e; ++files; }
  CHECK(files == 2);   // Old.prefs and the Common.prefs folder: no temporary file left
}

// The temporary file of a write carries the process id (two hosts of one user never share a name) and keeps the ".tmp"
// suffix, so the migration never reads one.
void test_temporary_name_has_the_process_id() {
  Scratch s;
  const fs::path common = s / "Common.prefs";
  const fs::path a = common_prefs_detail::temporaryFileFor(common);
  const fs::path b = common_prefs_detail::temporaryFileFor(common);
  CHECK(a != b);
  CHECK(a.parent_path() == common.parent_path());
  CHECK(a.extension() == ".tmp");
  const std::string name = a.filename().string();
  CHECK(name.rfind("Common.prefs.", 0) == 0);
  CHECK(contains(name, "." + std::to_string(common_prefs_detail::processId()) + "."));
  write(a, "wear=Heavy\n");
  CHECK(loadCommonPrefsMigrated(common) == CommonPrefs{});
  CHECK(!fs::exists(common));
}

// The window in which a file counts as recently modified is 4 seconds: a write 3 seconds ago with the same date and size
// as before is still read again, one 5 seconds ago is not.
void test_watcher_recent_window_is_four_seconds() {
  CHECK(common_prefs_detail::kRecentlyModifiedWindow == std::chrono::seconds(4));
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "notes=Hide\n");
  setAge(f, 60);
  std::error_code ec;
  const auto when = fs::last_write_time(f, ec);
  CommonPrefsWatcher w(f);
  CHECK(w.poll(when + std::chrono::seconds(60)));
  CHECK(!w.prefs().notesShown);
  write(f, "notes=Show\n");           // same size
  fs::last_write_time(f, when, ec);    // same date
  CHECK(!w.poll(when + std::chrono::seconds(5)));   // 5 s after the write: not read again
  CHECK(!w.prefs().notesShown);
  CHECK(w.poll(when + std::chrono::seconds(3)));    // 3 s after the write: read again
  CHECK(w.prefs().notesShown);
}

// The replace of Common.prefs retries a failed rename a bounded number of times (Windows refuses it while another process
// has the file open), then gives up: here the target is a folder, so every attempt fails on any system.
void test_rename_retry_is_bounded() {
  using namespace common_prefs_detail;
  CHECK(kRenameAttempts >= 1);
  CHECK(kRenamePause == std::chrono::milliseconds(20));
#if defined(_WIN32)
  CHECK(kRenameAttempts == 5);
#endif
  Scratch s;
  const fs::path target = s / "Common.prefs";
  fs::create_directories(target / "inside");   // a non-empty folder: no rename can replace it
  const fs::path tmp = temporaryFileFor(target);
  write(tmp, "wear=Heavy\n");
  int attempts = 0;
  const auto start = std::chrono::steady_clock::now();
  CHECK(!renameWithRetry(tmp, target, 5, std::chrono::milliseconds(20), &attempts));
  const auto took = std::chrono::steady_clock::now() - start;
  CHECK(attempts == 5);
  CHECK(took >= std::chrono::milliseconds(80));   // four pauses between five attempts
  CHECK(took < std::chrono::seconds(2));
  CHECK(fs::exists(tmp));                          // the caller removes it
  CHECK(fs::is_directory(target));

  // A rename that works stops at the first attempt and takes no pause.
  const fs::path ok = s / "Ok.prefs";
  attempts = 0;
  CHECK(renameWithRetry(tmp, ok, 5, std::chrono::milliseconds(20), &attempts));
  CHECK(attempts == 1);
  CHECK(!fs::exists(tmp) && read(ok) == "wear=Heavy\n");
}

// A write the watcher cannot see by its stamp (same size, same date, a date that does not look recent: coarse timestamps,
// a lagging clock on a share) is missed by poll() and read after reset() + poll(): what an editor does after its own write.
void test_watcher_reset_reads_an_unchanged_stamp() {
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "notes=Show\n");
  setAge(f, 60);
  std::error_code ec;
  const auto when = fs::last_write_time(f, ec);
  const auto now = when + std::chrono::seconds(60);
  CommonPrefsWatcher w(f);
  w.poll(now);                         // Show is the default: no change reported, but the stamp is taken
  CHECK(w.prefs().notesShown);
  write(f, "notes=Hide\n");           // same size
  fs::last_write_time(f, when, ec);    // same date, not recent
  CHECK(!w.poll(now));
  CHECK(w.prefs().notesShown);         // missed
  w.reset();
  w.poll(now);
  CHECK(!w.prefs().notesShown);        // read
}

// The stamp seam for editor tests: while set, readStamp() returns what it says; cleared, the file again.
void test_stamp_override_for_tests() {
  using namespace common_prefs_detail;
  Scratch s;
  const fs::path f = s / "Common.prefs";
  write(f, "wear=Heavy\n");
  FileStamp fixed;
  fixed.exists = true;
  fixed.size = 7;
  fixed.time = fs::file_time_type::clock::now() - std::chrono::hours(1);
  setStampOverrideForTests([fixed](const fs::path&) { return fixed; });
  const FileStamp a = readStamp(f);
  CHECK(a.exists && a.size == 7 && a.time == fixed.time);
  setStampOverrideForTests({});
  const FileStamp b = readStamp(f);
  CHECK(b.exists && b.size == 11 && b.time != fixed.time);
}

int main() {
  test_defaults();
  test_parse_every_key();
  test_bad_values_fall_back_one_by_one();
  test_unknown_keys_and_comments_and_spaces();
  test_folder_limits();
  test_load_problems_give_defaults();
  test_size_cap_edges();
  test_bom_keeps_the_first_key();
  test_bom_in_a_migrated_file();
  test_folders_are_deduplicated_on_write();
  test_hostile_folder_entries_never_reach_the_file();
  test_largest_folder_list_round_trips();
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
  test_migrate_copies_a_non_default();
  test_migrate_creates_nothing_when_all_default();
  test_migrate_newest_wins();
  test_migrate_keeps_what_common_already_has();
  test_migrate_model_folders_as_a_block();
  test_migrate_ignores_tmp_and_garbage();
  test_migrate_is_idempotent();
  test_migrate_unknown_folder();
  test_migrate_returns_the_choices_when_the_write_fails();
  test_temporary_name_has_the_process_id();
  test_watcher_sees_a_change();
  test_watcher_same_size_same_second();
  test_watcher_file_removed_and_back();
  test_watcher_corrupt_file();
  test_cache_follows_the_file();
  test_cache_external_change();
  test_cache_never_throws();
  test_cache_migrates_once();
  test_cache_threads();
  test_cache_throttles_and_skips_an_unchanged_old_file();
  test_cache_keeps_migrating_while_the_write_fails();
  test_update_never_writes_past_the_limit();
  test_migrate_repairs_a_binary_common_file();
  test_folder_lines_without_set();
  test_watcher_recent_window_is_four_seconds();
  test_rename_retry_is_bounded();
  test_watcher_reset_reads_an_unchanged_stamp();
  test_stamp_override_for_tests();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("fairy_ui_common_prefs_tests: ok");
  return 0;
}
