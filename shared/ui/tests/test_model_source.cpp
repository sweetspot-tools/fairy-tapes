/**
 * Fairy Tapes · shared UI — local model source: folder scan, filtering, name display (header-only, no VSTGUI).
 */

#include "fairy_ui/model_scan.h"
#include "fairy_ui/model_source.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <system_error>
#include <string>
#include <thread>

using namespace FairyTapes::Ui;
namespace fs = std::filesystem;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

void touch(const fs::path& p, const std::string& content = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << content;
}

struct TempDir {
  fs::path root;
  TempDir() {
    root = fs::temp_directory_path() / ("fairy_ui_models_" + std::to_string(std::random_device{}()));
    fs::create_directories(root);
  }
  ~TempDir() { std::error_code ec; fs::remove_all(root, ec); }
};

void test_scan_finds_nam_files_recursively() {
  TempDir t;
  touch(t.root / "a" / "Crunch.nam", "1234");
  touch(t.root / "a" / "deep" / "er" / "Combo.NAM");
  touch(t.root / "a" / "notes.txt");
  touch(t.root / "a" / "model.nam.bak");
  touch(t.root / "b" / "Fuzz.nam");
  const auto found = scanFolders({(t.root / "a").string(), (t.root / "b").string()});
  CHECK(found.size() == 3);
  bool crunch = false, combo = false, fuzz = false;
  for (const auto& e : found) {
    if (e.name == "Crunch.nam") { crunch = true; CHECK(e.bytes == 4); CHECK(e.folder == (t.root / "a").string()); }
    if (e.name == "Combo.NAM") combo = true;
    if (e.name == "Fuzz.nam") fuzz = true;
    CHECK(fs::path(e.path).is_absolute());
  }
  CHECK(crunch && combo && fuzz);
}

void test_scan_is_sorted_by_name_ignoring_case() {
  TempDir t;
  touch(t.root / "zeta.nam");
  touch(t.root / "Alpha.nam");
  touch(t.root / "beta.nam");
  const auto found = scanFolders({t.root.string()});
  CHECK(found.size() == 3);
  CHECK(found[0].name == "Alpha.nam" && found[1].name == "beta.nam" && found[2].name == "zeta.nam");
}

void test_scan_tolerates_missing_and_duplicate_folders() {
  TempDir t;
  touch(t.root / "x.nam");
  const auto found = scanFolders({t.root.string(), t.root.string(), (t.root / "nope").string(), ""});
  CHECK(found.size() == 1);   // the same file is not listed twice
}

void test_scan_respects_limits() {
  TempDir t;
  for (int i = 0; i < 20; ++i) touch(t.root / ("m" + std::to_string(i) + ".nam"));
  CHECK(scanFolders({t.root.string()}, /*maxEntries*/ 5).size() == 5);
  touch(t.root / "l1" / "l2" / "l3" / "deep.nam");
  CHECK(scanFolders({t.root.string()}, 100, /*maxDepth*/ 1).size() == 20);   // depth 1 = root plus one level
}

void test_scan_does_not_follow_directory_symlinks() {
  TempDir t;
  touch(t.root / "real" / "a.nam");
  std::error_code ec;
  fs::create_directory_symlink(t.root, t.root / "real" / "loop", ec);
  if (ec) return;   // platform without symlinks
  const auto found = scanFolders({t.root.string()});
  CHECK(found.size() == 1);
}

void test_scan_stops_at_limits() {
  TempDir t;
  // more files than maxEntries, spread over several folders and sub-folders: the scan stops at the limit
  for (int i = 0; i < 12; ++i) touch(t.root / "a" / ("a" + std::to_string(i) + ".nam"));
  for (int i = 0; i < 12; ++i) touch(t.root / "b" / "sub" / ("b" + std::to_string(i) + ".nam"));
  const auto limited = scanFolders({(t.root / "a").string(), (t.root / "b").string()}, /*maxEntries*/ 10);
  CHECK(limited.size() == 10);
  CHECK(scanFolders({(t.root / "b").string()}, 3).size() == 3);
  CHECK(scanFolders({t.root.string()}, 0).empty());

  // a chain deeper than maxDepth: nothing below the limit is listed, default limit is 8 levels
  fs::path chain = t.root / "chain";
  for (int level = 0; level <= 12; ++level) {
    touch(chain / ("level" + std::to_string(level) + ".nam"));
    chain /= "d" + std::to_string(level);
  }
  const auto shallow = scanFolders({(t.root / "chain").string()}, 100, /*maxDepth*/ 2);
  CHECK(shallow.size() == 3);   // levels 0, 1, 2
  const auto deflt = scanFolders({(t.root / "chain").string()});
  CHECK(deflt.size() == 9);     // levels 0..8
  for (const auto& e : deflt) CHECK(e.name != "level9.nam" && e.name != "level12.nam");
}

void test_scan_survives_symlink_loop() {
  TempDir t;
  touch(t.root / "a" / "x.nam");
  touch(t.root / "b" / "y.nam");
  std::error_code ec;
  fs::create_directory_symlink(t.root / "b", t.root / "a" / "to_b", ec);
  if (ec) return;   // platform without symlinks
  fs::create_directory_symlink(t.root / "a", t.root / "b" / "to_a", ec);
  fs::create_directory_symlink(t.root / "a", t.root / "a" / "self", ec);
  fs::create_symlink(t.root / "a" / "nowhere", t.root / "a" / "dangling.nam", ec);   // broken link named like a model
  const auto found = scanFolders({t.root.string()});   // terminates; each real file once
  CHECK(found.size() == 2);
  CHECK(scanFolders({(t.root / "a").string(), (t.root / "b").string()}).size() == 2);
}

// A tree with many plain files (and a few models) in many folders: a scan of it takes a while.
void bigTree(const fs::path& root, int dirs, int filesPerDir) {
  for (int d = 0; d < dirs; ++d) {
    const fs::path dir = root / ("d" + std::to_string(d));
    fs::create_directories(dir);
    for (int f = 0; f < filesPerDir; ++f) std::ofstream(dir / ("f" + std::to_string(f) + (f % 50 == 0 ? ".nam" : ".txt")));
  }
}

// The scan asks whether it was cancelled at every directory entry: it stops at once and returns nothing.
void test_scan_checks_cancel_per_entry() {
  TempDir t;
  bigTree(t.root, 20, 30);   // 620 entries, 20 models
  int asked = 0;
  const auto stopped = scanFolders({t.root.string()}, 5000, 8, [&] { return ++asked > 10; });
  CHECK(stopped.empty());
  CHECK(asked >= 11 && asked <= 12);   // stopped at the first "yes"
  asked = 0;
  const auto whole = scanFolders({t.root.string()}, 5000, 8, [&] { ++asked; return false; });
  CHECK(whole.size() == 20);
  CHECK(asked >= 620);   // once per entry at least
  CHECK(scanFolders({t.root.string()}, 5000, 8, [] { return true; }).empty());
}

// A scan that finishes hands its result over once.
void test_model_scan_result() {
  TempDir t;
  touch(t.root / "a.nam");
  touch(t.root / "sub" / "b.nam");
  {
    ModelScan scan;
    CHECK(!scan.take());
    scan.start({t.root.string()});
    std::optional<std::vector<ModelEntry>> got;
    for (int i = 0; i < 500 && !got; ++i) {
      got = scan.take();
      if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(got && got->size() == 2);
    CHECK(!scan.take());   // once
  }
  CHECK(ModelScan::liveThreads() == 0);
}

// Destroyed in the middle of a long scan (the editor or the browser closed, the host about to unload the module): the
// destructor waits for the worker, which stops at the next entry, so it returns quickly and no scan thread is left running
// module code. A new scan started over a running one replaces it the same way: never two at once.
void test_model_scan_destroyed_mid_scan_leaves_no_thread() {
  TempDir t;
  bigTree(t.root, 200, 200);   // 40 000 files
  using Clock = std::chrono::steady_clock;
  for (int round = 0; round < 5; ++round) {
    auto scan = std::make_unique<ModelScan>();
    scan->start({t.root.string()});
    CHECK(ModelScan::liveThreads() == 1);
    const auto t0 = Clock::now();
    scan.reset();
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    CHECK(ModelScan::liveThreads() == 0);
    CHECK(ms < 250.0);
  }
  {
    ModelScan scan;
    for (int i = 0; i < 5; ++i) {
      scan.start({t.root.string()});
      CHECK(ModelScan::liveThreads() == 1);
    }
  }
  CHECK(ModelScan::liveThreads() == 0);
}

// A scan that throws (a path the conversions refuse, no memory) ends as an empty result instead of std::terminate; a thread
// that cannot be started (resources exhausted) is an empty scan too, never an exception out of start().
void test_model_scan_failures_are_empty_scans() {
  {
    ModelScan scan([](const std::vector<std::string>&, const std::function<bool()>&) -> std::vector<ModelEntry> {
      throw std::runtime_error("bad path");
    });
    scan.start({"/anything"});
    std::optional<std::vector<ModelEntry>> got;
    for (int i = 0; i < 500 && !got; ++i) {
      got = scan.take();
      if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(got && got->empty());
  }
  CHECK(ModelScan::liveThreads() == 0);
  {
    ModelScan scan({}, [](std::function<void()>) -> std::thread {
      throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
    });
    bool threw = false;
    try {
      scan.start({"/anything"});
    } catch (...) {
      threw = true;
    }
    CHECK(!threw);
    CHECK(ModelScan::liveThreads() == 0);
    const auto got = scan.take();
    CHECK(got && got->empty());
  }
  CHECK(ModelScan::liveThreads() == 0);
}

void test_filter() {
  std::vector<ModelEntry> all = {{"Amp_clean.nam", "/m/Amp_clean.nam", "/m", 1}, {"Crunch_amp.nam", "/m/Crunch_amp.nam", "/m", 1},
                                 {"Boost_drive.nam", "/p/Boost_drive.nam", "/p", 1}};
  CHECK(filterModels(all, "").size() == 3);
  CHECK(filterModels(all, "crunch").size() == 1);   // case-insensitive
  CHECK(filterModels(all, "  CRUNCH ").size() == 1);   // trimmed
  CHECK(filterModels(all, "zzz").empty());
  CHECK(filterModels(all, "", "/p").size() == 1);   // folder restriction
  CHECK(filterModels(all, "drive", "/m").empty());
}

void test_display_name() {
  CHECK(displayName("Amp_clean_v2.nam") == "Amp_clean_v2");
  CHECK(displayName("Combo.NAM") == "Combo");
  CHECK(displayName("/home/u/Amps/Crunch amp.nam") == "Crunch amp");
  CHECK(displayName("noextension") == "noextension");
  CHECK(displayName("") == "");
  CHECK(displayName(".nam") == ".nam");   // a name must remain
}

// Fake metrics: every character is 10 px wide, the ellipsis counts as one character.
void test_truncate_by_measured_width() {
  auto measure = [](const std::string& s) { return 10.0 * static_cast<double>(utf8Length(s)); };
  CHECK(truncateToWidth("abc", 100, measure) == "abc");
  CHECK(truncateToWidth("abcdefghij", 100, measure) == "abcdefghij");   // exactly fits
  CHECK(truncateToWidth("abcdefghijk", 100, measure) == "abcdefghi\xE2\x80\xA6");   // 9 chars + ellipsis
  CHECK(truncateToWidth("abc def_____", 70, measure) == "abc de\xE2\x80\xA6");
  CHECK(truncateToWidth("abc _____x", 50, measure) == "abc\xE2\x80\xA6");   // trailing separators dropped before the ellipsis
  CHECK(truncateToWidth("abc", 5, measure) == "\xE2\x80\xA6" || truncateToWidth("abc", 5, measure).empty());   // nothing fits: never loops
  CHECK(truncateToWidth("", 100, measure).empty());
  // multi-byte characters are not cut in half
  const std::string out = truncateToWidth("\xC3\xA8\xC3\xA8\xC3\xA8\xC3\xA8", 30, measure);
  CHECK(out == "\xC3\xA8\xC3\xA8\xE2\x80\xA6");
}

void test_strip_tooltip() {
  // NAM on: the full file name (extension and all) once a model is loaded, the error text when it failed
  CHECK(stripTooltip(2, "Amp clean v2.nam", "") == "Amp clean v2.nam");
  CHECK(stripTooltip(3, "", "File not found") == "File not found");
  CHECK(stripTooltip(1, "", "") == "Loading the model");
  CHECK(stripTooltip(0, "", "") == "Click to choose a NAM model");
  CHECK(stripTooltip(2, "", "") == "Click to choose a NAM model");   // loaded but nameless: nothing to show
  CHECK(stripTooltip(3, "", "") == "Could not load the model");
}
} // namespace

int main() {
  test_scan_finds_nam_files_recursively();
  test_scan_is_sorted_by_name_ignoring_case();
  test_scan_tolerates_missing_and_duplicate_folders();
  test_scan_respects_limits();
  test_scan_does_not_follow_directory_symlinks();
  test_scan_stops_at_limits();
  test_scan_survives_symlink_loop();
  test_scan_checks_cancel_per_entry();
  test_model_scan_result();
  test_model_scan_destroyed_mid_scan_leaves_no_thread();
  test_model_scan_failures_are_empty_scans();
  test_filter();
  test_display_name();
  test_truncate_by_measured_width();
  test_strip_tooltip();
  if (g_failed) { std::fprintf(stderr, "%d check(s) failed\n", g_failed); return 1; }
  std::puts("test_model_source: ok");
  return 0;
}
