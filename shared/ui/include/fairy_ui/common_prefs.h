/**
 * Fairy Tapes shared UI — the preferences common to every plug-in of the suite (spec 2026-12-18-common-prefs-design.md):
 * one small text file, <preferences folder>/FairyTapes/Common.prefs, valid for every plug-in, every instance and every
 * instance to come. It holds the look (wear, notes layer, tape font, values font), the recall marks mode and the model
 * folders. Everything that belongs to one plug-in only (editor size, meter behaviour, last back tab) stays in that
 * plug-in's own file. Header-only and free of VSTGUI and of the SDK, so it is unit tested
 * (tests/test_common_prefs.cpp).
 *
 * Format: UTF-8 lines "key=value"; '#' starts a comment; unknown keys and bad lines are ignored; a missing, unreadable,
 * binary or oversized (kMaxCommonPrefsBytes) file means defaults, and each invalid value falls back on its own. The keys
 * are stable names: never rename one.
 *
 *   wear=Off|Light|Heavy   notes=Show|Hide   tapeFont=Zeyada|RockSalt|HomemadeApple   valuesFont=Tape|Standard
 *   recallMarks=Auto|Manual   modelFolders=set + modelFolder=<path> lines (at most kMaxModelFolders)
 *
 * Reading never throws. Writing (updateCommonPrefs) reads the file again right before it writes, changes only the keys
 * the caller changed, keeps the keys it does not know (a newer plug-in's) and replaces the file atomically, so two
 * plug-ins changing different keys at about the same time do not undo each other. A failed write is reported, never fatal.
 * Nothing here is meant for the audio thread.
 */

#pragma once

#include "fairy_ui/recall_marks.h"
#include "fairy_ui/tape_font.h"
#include "fairy_ui/wear.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace FairyTapes::Ui {

constexpr std::uintmax_t kMaxCommonPrefsBytes = 256 * 1024;
constexpr std::size_t kMaxModelFolders = 64;
constexpr std::size_t kMaxFolderBytes = 4096;

struct CommonPrefs {
  WearLevel wear = WearLevel::Light;
  bool notesShown = true;                      // the notes layer (tapes, marks) is shown
  TapeFontId tapeFont = TapeFontId::Zeyada;
  bool handwrittenValues = true;               // values written in the tape font (false = standard font)
  RecallMode recallMarks = RecallMode::Auto;   // how the recall marks are set when a project is loaded
  // false = the user never touched the folder list (the editor proposes its defaults); true = `modelFolders` is the
  // user's list, even when empty.
  bool modelFoldersConfigured = false;
  std::vector<std::string> modelFolders;

  bool operator==(const CommonPrefs&) const = default;
};

/// The keys of the file, as bits of `CommonPrefsRead::present` and of the `present` argument of serializeCommonPrefs.
enum CommonKey : uint32_t {
  kCkWear = 1,
  kCkNotes = 2,
  kCkTapeFont = 4,
  kCkValuesFont = 8,
  kCkRecall = 16,
  kCkFolders = 32,   // the lines "modelFolders=set" and "modelFolder=..."
};

struct CommonPrefsRead {
  CommonPrefs prefs;
  uint32_t present = 0;   // the keys found with a valid value
};

/// Called after every successful write of the file and when the test path changes, so a process-wide cache of the file
/// (added with the file watcher) is read again.
inline void invalidateCommonPrefsCache() {}

namespace common_prefs_detail {

inline std::string trim(const std::string& s) {
  std::size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}

inline const char* name(WearLevel v) { return v == WearLevel::Off ? "Off" : v == WearLevel::Heavy ? "Heavy" : "Light"; }
inline const char* name(TapeFontId v) {
  return v == TapeFontId::RockSalt ? "RockSalt" : v == TapeFontId::HomemadeApple ? "HomemadeApple" : "Zeyada";
}

inline bool usableFolder(const std::string& f) {
  return !f.empty() && f.size() <= kMaxFolderBytes && f.find_first_of(std::string("\n\r\0", 3)) == std::string::npos;
}

/// The CommonKey bit of a key of this version, 0 for a key it does not know.
inline uint32_t keyBit(const std::string& key) {
  if (key == "wear") return kCkWear;
  if (key == "notes") return kCkNotes;
  if (key == "tapeFont") return kCkTapeFont;
  if (key == "valuesFont") return kCkValuesFont;
  if (key == "recallMarks") return kCkRecall;
  if (key == "modelFolders" || key == "modelFolder") return kCkFolders;
  return 0;
}

/// The text of the file, or false when it is missing, not a regular file, unreadable, over the limit or binary.
inline bool readText(const std::filesystem::path& file, std::string& text) {
  namespace fs = std::filesystem;
  text.clear();
  try {
    if (file.empty()) return false;
    std::error_code ec;
    if (!fs::is_regular_file(file, ec) || ec) return false;
    const auto size = fs::file_size(file, ec);
    if (ec || size > kMaxCommonPrefsBytes) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::string t((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (t.size() > kMaxCommonPrefsBytes || t.find('\0') != std::string::npos) return false;   // grew meanwhile, or binary
    text = std::move(t);
    return true;
  } catch (...) {
    text.clear();
    return false;
  }
}

} // namespace common_prefs_detail

inline CommonPrefsRead parseCommonPrefsEx(const std::string& text) {
  using namespace common_prefs_detail;
  CommonPrefsRead r;
  CommonPrefs& p = r.prefs;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#') continue;
    const auto eq = line.find('=');
    if (eq == std::string::npos || eq == 0) continue;
    const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
    if (key == "wear") {
      if (value == "Off") { p.wear = WearLevel::Off; r.present |= kCkWear; }
      else if (value == "Light") { p.wear = WearLevel::Light; r.present |= kCkWear; }
      else if (value == "Heavy") { p.wear = WearLevel::Heavy; r.present |= kCkWear; }
    } else if (key == "notes") {
      if (value == "Show") { p.notesShown = true; r.present |= kCkNotes; }
      else if (value == "Hide") { p.notesShown = false; r.present |= kCkNotes; }
    } else if (key == "tapeFont") {
      if (value == "Zeyada") { p.tapeFont = TapeFontId::Zeyada; r.present |= kCkTapeFont; }
      else if (value == "RockSalt") { p.tapeFont = TapeFontId::RockSalt; r.present |= kCkTapeFont; }
      else if (value == "HomemadeApple") { p.tapeFont = TapeFontId::HomemadeApple; r.present |= kCkTapeFont; }
    } else if (key == "valuesFont") {
      if (value == "Tape") { p.handwrittenValues = true; r.present |= kCkValuesFont; }
      else if (value == "Standard") { p.handwrittenValues = false; r.present |= kCkValuesFont; }
    } else if (key == "recallMarks") {
      if (value == "Auto") { p.recallMarks = RecallMode::Auto; r.present |= kCkRecall; }
      else if (value == "Manual") { p.recallMarks = RecallMode::Manual; r.present |= kCkRecall; }
    } else if (key == "modelFolders") {
      if (value == "set") { p.modelFoldersConfigured = true; r.present |= kCkFolders; }
    } else if (key == "modelFolder") {
      if (usableFolder(value) && p.modelFolders.size() < kMaxModelFolders &&
          std::find(p.modelFolders.begin(), p.modelFolders.end(), value) == p.modelFolders.end()) {
        p.modelFolders.push_back(value);
        r.present |= kCkFolders;
      }
    }
  }
  return r;
}

inline CommonPrefs parseCommonPrefs(const std::string& text) { return parseCommonPrefsEx(text).prefs; }

/// Only the keys in `present` are written; the folder list only when it is configured.
inline std::string serializeCommonPrefs(const CommonPrefs& p, uint32_t present = 0xFFFFFFFF) {
  using namespace common_prefs_detail;
  std::ostringstream out;
  out << "# Fairy Tapes - preferences common to all plug-ins (safe to delete: defaults are used)\n";
  if (present & kCkWear) out << "wear=" << name(p.wear) << "\n";
  if (present & kCkNotes) out << "notes=" << (p.notesShown ? "Show" : "Hide") << "\n";
  if (present & kCkTapeFont) out << "tapeFont=" << name(p.tapeFont) << "\n";
  if (present & kCkValuesFont) out << "valuesFont=" << (p.handwrittenValues ? "Tape" : "Standard") << "\n";
  if (present & kCkRecall) out << "recallMarks=" << (p.recallMarks == RecallMode::Manual ? "Manual" : "Auto") << "\n";
  if ((present & kCkFolders) && p.modelFoldersConfigured) {
    out << "modelFolders=set\n";
    std::size_t n = 0;
    for (const auto& f : p.modelFolders)
      if (usableFolder(f) && n < kMaxModelFolders) {
        out << "modelFolder=" << f << "\n";
        ++n;
      }
  }
  return out.str();
}

/// Reads the file; defaults on any problem. Never throws.
inline CommonPrefs loadCommonPrefs(const std::filesystem::path& file) {
  std::string text;
  if (!common_prefs_detail::readText(file, text)) return {};
  try {
    return parseCommonPrefs(text);
  } catch (...) {
    return {};
  }
}

/**
 * Reads the file again, applies `mutate`, and writes the file: the keys already in it plus the ones `mutate` changed;
 * lines with a key this version does not know are kept. A missing, binary or oversized file counts as empty (so the
 * write repairs it). Atomic (temporary file in the same folder, then rename); the folders are created. False when
 * nothing was written; never throws (except what `mutate` throws).
 */
inline bool updateCommonPrefs(const std::filesystem::path& file, const std::function<void(CommonPrefs&)>& mutate) {
  namespace fs = std::filesystem;
  using namespace common_prefs_detail;
  if (file.empty()) return false;
  try {
    std::string text;
    readText(file, text);   // empty on any problem
    const CommonPrefsRead before = parseCommonPrefsEx(text);
    CommonPrefs after = before.prefs;
    if (mutate) mutate(after);

    uint32_t changed = 0;
    if (after.wear != before.prefs.wear) changed |= kCkWear;
    if (after.notesShown != before.prefs.notesShown) changed |= kCkNotes;
    if (after.tapeFont != before.prefs.tapeFont) changed |= kCkTapeFont;
    if (after.handwrittenValues != before.prefs.handwrittenValues) changed |= kCkValuesFont;
    if (after.recallMarks != before.prefs.recallMarks) changed |= kCkRecall;
    if (after.modelFoldersConfigured != before.prefs.modelFoldersConfigured || after.modelFolders != before.prefs.modelFolders)
      changed |= kCkFolders;

    const uint32_t emit = before.present | changed;
    std::string out = serializeCommonPrefs(after, emit);
    const bool wroteFolders = (emit & kCkFolders) && after.modelFoldersConfigured;
    // The other lines of the old file come along unless this write already says the same thing: lines of keys this
    // version does not know, and lines of known keys with a value it cannot use (a newer plug-in's, or damaged) while
    // that key is not being written.
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
      line = trim(line);
      if (line.empty() || line[0] == '#') continue;
      const auto eq = line.find('=');
      if (eq == std::string::npos || eq == 0) continue;
      const std::string key = trim(line.substr(0, eq));
      const uint32_t bit = keyBit(key);
      bool keep = true;
      if (key == "modelFolders") keep = trim(line.substr(eq + 1)) != "set" && !wroteFolders;   // "set" is rewritten (or dropped)
      else if (key == "modelFolder")                      // usable lines are rewritten, unusable ones stay
        keep = !usableFolder(trim(line.substr(eq + 1))) || !(wroteFolders || (changed & kCkFolders));
      else if (bit) keep = !(emit & bit);
      if (keep) out += line + "\n";
    }

    std::error_code ec;
    if (fs::is_directory(file, ec)) return false;
    if (file.has_parent_path()) {
      fs::create_directories(file.parent_path(), ec);
      if (ec) return false;
    }
    // A temporary name of its own, so two processes writing at the same time do not share one.
    static std::atomic<unsigned> counter{0};
    fs::path tmp = file;
    tmp += "." + std::to_string(std::random_device{}()) + "." + std::to_string(counter.fetch_add(1)) + ".tmp";
    {
      std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
      if (!o) return false;
      o << out;
      o.flush();
      if (!o) {
        o.close();
        fs::remove(tmp, ec);
        return false;
      }
    }
    fs::rename(tmp, file, ec);
    if (ec) {
      fs::remove(tmp, ec);
      return false;
    }
    invalidateCommonPrefsCache();
    return true;
  } catch (...) {
    return false;
  }
}

/**
 * One-time migration from the per-plug-in files (spec §6.4). For every key group that is absent in `commonFile`, looks in the
 * other "*.prefs" files of the same folder (not the temporary "*.tmp" ones; at most kMaxMigrationFiles files actually read,
 * taken in the order of their names, each within kMaxCommonPrefsBytes and not binary) for a value different from the default;
 * a configured folder list, even an empty one, counts as a choice. When several files offer a group the one modified last wins
 * (a tie: the first name). The groups found are added with updateCommonPrefs, so the lines already in `commonFile` stay and
 * nothing else is written; with nothing to migrate the file is not created. The plug-in files are never touched. Returns what
 * loadCommonPrefs gives afterwards; defaults when the folder is not known. Never throws.
 */
constexpr std::size_t kMaxMigrationFiles = 32;

inline CommonPrefs loadCommonPrefsMigrated(const std::filesystem::path& commonFile) {
  namespace fs = std::filesystem;
  using namespace common_prefs_detail;
  if (commonFile.empty() || !commonFile.has_parent_path()) return {};
  try {
    std::string text;
    readText(commonFile, text);   // empty on any problem: then every key counts as absent
    const uint32_t missing = (kCkWear | kCkNotes | kCkTapeFont | kCkValuesFont | kCkRecall | kCkFolders) & ~parseCommonPrefsEx(text).present;

    if (missing != 0) {
      const fs::path dir = commonFile.parent_path();
      std::error_code ec;
      std::vector<fs::path> candidates;
      for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& f = it->path();
        std::error_code e2;
        if (f.extension() != ".prefs" || f.filename() == commonFile.filename() || !it->is_regular_file(e2) || e2) continue;
        candidates.push_back(f);
      }
      std::sort(candidates.begin(), candidates.end(), [](const fs::path& a, const fs::path& b) { return a.filename().native() < b.filename().native(); });

      // Per key group: the best offer so far (strictly newer replaces; the sorted order makes a tie go to the first name).
      struct Offer {
        bool found = false;
        fs::file_time_type when{};
        CommonPrefs prefs;
      };
      constexpr CommonKey kGroups[] = {kCkWear, kCkNotes, kCkTapeFont, kCkValuesFont, kCkRecall, kCkFolders};
      Offer offers[6];
      const CommonPrefs defaults;
      std::size_t read = 0;
      for (const fs::path& f : candidates) {
        if (read >= kMaxMigrationFiles) break;
        std::string t;
        if (!readText(f, t)) continue;
        ++read;
        const CommonPrefs p = parseCommonPrefs(t);
        const CommonPrefsRead r = parseCommonPrefsEx(t);
        std::error_code e3;
        fs::file_time_type when = fs::last_write_time(f, e3);
        if (e3) when = fs::file_time_type::min();
        const bool differs[6] = {p.wear != defaults.wear, p.notesShown != defaults.notesShown, p.tapeFont != defaults.tapeFont,
                                 p.handwrittenValues != defaults.handwrittenValues, p.recallMarks != defaults.recallMarks,
                                 p.modelFoldersConfigured};
        for (int g = 0; g < 6; ++g) {
          if (!(missing & kGroups[g]) || !(r.present & kGroups[g]) || !differs[g]) continue;
          if (!offers[g].found || when > offers[g].when) offers[g] = Offer{true, when, p};
        }
      }

      if (std::any_of(std::begin(offers), std::end(offers), [](const Offer& o) { return o.found; })) {
        updateCommonPrefs(commonFile, [&](CommonPrefs& c) {
          if (offers[0].found) c.wear = offers[0].prefs.wear;
          if (offers[1].found) c.notesShown = offers[1].prefs.notesShown;
          if (offers[2].found) c.tapeFont = offers[2].prefs.tapeFont;
          if (offers[3].found) c.handwrittenValues = offers[3].prefs.handwrittenValues;
          if (offers[4].found) c.recallMarks = offers[4].prefs.recallMarks;
          if (offers[5].found) {
            c.modelFoldersConfigured = offers[5].prefs.modelFoldersConfigured;
            c.modelFolders = offers[5].prefs.modelFolders;
          }
        });
      }
    }
  } catch (...) {
    // a failed migration leaves the file as it was; what is in it is read below
  }
  return loadCommonPrefs(commonFile);
}

/// <preferences folder>/FairyTapes/Common.prefs, from the user's home folder, the Linux config folder ($XDG_CONFIG_HOME) and
/// %APPDATA%: parameters, so tests do not touch the real ones. Empty when the folder is not known.
inline std::filesystem::path commonPrefsPathFor(const std::string& home, const std::string& configHome, const std::string& appData) {
  namespace fs = std::filesystem;
  fs::path base;
#if defined(_WIN32)
  (void)home;
  (void)configHome;
  if (appData.empty()) return {};
  base = fs::path(appData);
#elif defined(__APPLE__)
  (void)configHome;
  (void)appData;
  if (home.empty()) return {};
  base = fs::path(home) / "Library" / "Application Support";
#else
  (void)appData;
  // XDG: a relative $XDG_CONFIG_HOME is invalid and ignored.
  if (!configHome.empty() && fs::path(configHome).is_absolute()) base = fs::path(configHome);
  else if (!home.empty()) base = fs::path(home) / ".config";
  else return {};
#endif
  return base / "FairyTapes" / "Common.prefs";
}

namespace common_prefs_detail {
struct PathOverride {
  std::mutex mutex;
  std::filesystem::path path;
};
inline PathOverride& pathOverride() {
  static PathOverride o;
  return o;
}
} // namespace common_prefs_detail

/// Test hook: makes commonPrefsPath() return `file`; an empty path removes the override.
inline void setCommonPrefsPathOverride(const std::filesystem::path& file) {
  {
    auto& o = common_prefs_detail::pathOverride();
    std::lock_guard<std::mutex> lock(o.mutex);
    o.path = file;
  }
  invalidateCommonPrefsCache();
}

/// The real path for this user, from the environment (or the test override). Empty when the folder is not known.
inline std::filesystem::path commonPrefsPath() {
  namespace fs = std::filesystem;
  {
    auto& o = common_prefs_detail::pathOverride();
    std::lock_guard<std::mutex> lock(o.mutex);
    if (!o.path.empty()) return o.path;
  }
  try {
#if defined(_WIN32)
    // %APPDATA% may hold non-ASCII characters: read it as UTF-16.
    const wchar_t* appData = _wgetenv(L"APPDATA");
    if (!appData || !*appData) return {};
    return fs::path(appData) / "FairyTapes" / "Common.prefs";
#else
    const auto env = [](const char* key) {
      const char* v = std::getenv(key);
      return v ? std::string(v) : std::string();
    };
    return commonPrefsPathFor(env("HOME"), env("XDG_CONFIG_HOME"), env("APPDATA"));
#endif
  } catch (...) {
    return {};
  }
}

} // namespace FairyTapes::Ui
