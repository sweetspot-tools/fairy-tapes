/**
 * Fairy Tapes shared UI — the preferences common to every plug-in of the suite (spec 2026-12-18-common-prefs-design.md):
 * one small text file, <preferences folder>/FairyTapes/Common.prefs, valid for every plug-in, every instance and every
 * instance to come. It holds the look (wear, notes layer, tape font, values font), the recall marks mode and the model
 * folders. Everything that belongs to one plug-in only (editor size, meter behaviour, last back tab) stays in that
 * plug-in's own file. Header-only and free of VSTGUI and of the SDK, so it is unit tested
 * (tests/test_common_prefs.cpp).
 *
 * Format: UTF-8 lines "key=value" (a leading byte order mark is skipped); '#' starts a comment; unknown keys and bad lines
 * are ignored; a missing, unreadable, binary or oversized (kMaxCommonPrefsBytes) file means defaults, and each invalid
 * value falls back on its own. The keys are stable names: never rename one.
 *
 *   wear=Off|Light|Heavy   notes=Show|Hide   tapeFont=Zeyada|RockSalt|HomemadeApple   valuesFont=Tape|Standard
 *   recallMarks=Auto|Manual   modelFolders=set + modelFolder=<path> lines (at most kMaxModelFolders, each once)
 *
 * Reading never throws. Writing (updateCommonPrefs) reads the file again right before it writes, changes only the keys
 * the caller changed, keeps the keys it does not know (a newer plug-in's) and replaces the file atomically, so two
 * plug-ins changing different keys at about the same time do not undo each other. A failed write is reported, never fatal.
 * A crash between the write of the temporary file and the rename can leave a stale "<file>.<...>.tmp" next to the file:
 * nothing reads it (the migration looks only at "*.prefs") and the next write uses a new name.
 * CommonPrefsWatcher follows the file for an open editor; commonPrefsCached() / commonRecallMode() give this plug-in
 * binary's view for code with no editor (a project being loaded). The statics below (the cache, its generation, the test
 * path, the temporary-name counter) exist once per plug-in binary: the modules are built with hidden visibility, so on
 * Linux they are not merged (STB_GNU_UNIQUE) with those of another Fairy Tapes plug-in in the same host, whatever version
 * of this header that plug-in was built with. Nothing here is meant for the audio thread.
 */

#pragma once

#include "fairy_ui/recall_marks.h"
#include "fairy_ui/tape_font.h"
#include "fairy_ui/wear.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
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
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <process.h>   // _getpid
#else
#include <unistd.h>    // getpid
#endif

namespace FairyTapes::Ui {

// Large enough for the largest list the writer accepts (kMaxModelFolders folders of kMaxFolderBytes, about 257 KiB) with the
// other keys, and for an old per-plug-in file of up to 288 KiB that is read for the migration.
constexpr std::uintmax_t kMaxCommonPrefsBytes = 512 * 1024;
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

namespace common_prefs_detail {
/// Bumped by invalidateCommonPrefsCache(); the cache (one per plug-in binary) remembers the value it was loaded under. An atomic, not
/// a lock, because the cache itself calls updateCommonPrefs (the migration) while it holds its own mutex.
inline std::atomic<unsigned>& cacheGeneration() {
  static std::atomic<unsigned> generation{0};
  return generation;
}
} // namespace common_prefs_detail

/// Called after every successful write of the file and when the test path changes: the next commonPrefsCached() reads the
/// file again. Cheap and lock-free.
inline void invalidateCommonPrefsCache() { common_prefs_detail::cacheGeneration().fetch_add(1); }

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

/// Drops a UTF-8 byte order mark at the start of the text (an editor may add one), so the first key is not lost.
inline void skipBom(std::string& text) {
  if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
      static_cast<unsigned char>(text[2]) == 0xBF)
    text.erase(0, 3);
}

/// The text of the file (without a byte order mark), or false when it is missing, not a regular file, unreadable, over the limit or binary.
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
    skipBom(t);
    text = std::move(t);
    return true;
  } catch (...) {
    text.clear();
    return false;
  }
}

inline unsigned long long processId() {
#if defined(_WIN32)
  return static_cast<unsigned long long>(_getpid());
#else
  return static_cast<unsigned long long>(::getpid());
#endif
}

/// The temporary file of one write, next to `file`: "<file>.<process id>.<random>.<count>.tmp", so two writes (two editors,
/// two hosts of the same user) never share one. The ".tmp" suffix keeps it out of the migration.
inline std::filesystem::path temporaryFileFor(const std::filesystem::path& file) {
  static std::atomic<unsigned> counter{0};
  std::filesystem::path tmp = file;
  tmp += "." + std::to_string(processId()) + "." + std::to_string(std::random_device{}()) + "." +
         std::to_string(counter.fetch_add(1)) + ".tmp";
  return tmp;
}

/// How many times the replace of a preferences file tries the rename, and the pause between two tries. On Windows the
/// rename fails while another process (another Fairy Tapes plug-in reading the file) has the target open; the reader
/// closes it within milliseconds, so a few short tries are enough. Elsewhere a failed rename does not go away by waiting.
#if defined(_WIN32)
inline constexpr int kRenameAttempts = 5;
#else
inline constexpr int kRenameAttempts = 1;
#endif
inline constexpr std::chrono::milliseconds kRenamePause{20};

/// Renames `from` to `to` (replacing it), trying up to `attempts` times with `pause` between two tries. True on success.
/// On failure `from` is left where it is (the caller removes it). `tried`, when given, receives the number of tries.
/// Never throws. Compiled on every system so the bounded loop is tested where Windows is not available.
inline bool renameWithRetry(const std::filesystem::path& from, const std::filesystem::path& to, int attempts = kRenameAttempts,
                            std::chrono::milliseconds pause = kRenamePause, int* tried = nullptr) {
  if (attempts < 1) attempts = 1;
  for (int i = 1; i <= attempts; ++i) {
    if (tried) *tried = i;
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    if (!ec) return true;
    if (i < attempts) std::this_thread::sleep_for(pause);
  }
  return false;
}

} // namespace common_prefs_detail

inline CommonPrefsRead parseCommonPrefsEx(const std::string& text) {
  using namespace common_prefs_detail;
  CommonPrefsRead r;
  CommonPrefs& p = r.prefs;
  std::string body = text;
  skipBom(body);
  std::istringstream in(body);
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

/// Only the keys in `present` are written; the folder list only when it is configured, without repeated folders.
inline std::string serializeCommonPrefs(const CommonPrefs& p, uint32_t present = 0xFFFFFFFF) {
  using namespace common_prefs_detail;
  std::ostringstream out;
  out << "# Fairy Tapes - preferences common to all plug-ins (safe to delete: the choices left in the plug-ins' own files, "
         "or else the defaults, come back)\n";
  if (present & kCkWear) out << "wear=" << name(p.wear) << "\n";
  if (present & kCkNotes) out << "notes=" << (p.notesShown ? "Show" : "Hide") << "\n";
  if (present & kCkTapeFont) out << "tapeFont=" << name(p.tapeFont) << "\n";
  if (present & kCkValuesFont) out << "valuesFont=" << (p.handwrittenValues ? "Tape" : "Standard") << "\n";
  if (present & kCkRecall) out << "recallMarks=" << (p.recallMarks == RecallMode::Manual ? "Manual" : "Auto") << "\n";
  if ((present & kCkFolders) && p.modelFoldersConfigured) {
    out << "modelFolders=set\n";
    std::vector<std::string> written;   // each folder once, the first occurrence stays
    for (const auto& f : p.modelFolders)
      if (usableFolder(f) && written.size() < kMaxModelFolders && std::find(written.begin(), written.end(), f) == written.end()) {
        out << "modelFolder=" << f << "\n";
        written.push_back(f);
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
 * lines with a key this version does not know are kept, unless keeping them would make the file larger than
 * kMaxCommonPrefsBytes (it would then read as defaults): in that case only the known keys are written. A missing, binary
 * or oversized file counts as empty (so the write repairs it). Atomic (temporary file in the same folder, then rename);
 * the folders are created. False when nothing was written, including when `mutate` throws (the exception is caught and
 * the file is left as it was). Never throws.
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
    std::string kept;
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
      if (keep) kept += line + "\n";
    }
    // A file over the read limit would read as defaults: the known keys win over the lines carried along.
    if (out.size() + kept.size() <= kMaxCommonPrefsBytes) out += kept;

    std::error_code ec;
    if (fs::is_directory(file, ec)) return false;
    if (file.has_parent_path()) {
      fs::create_directories(file.parent_path(), ec);
      if (ec) return false;
    }
    const fs::path tmp = temporaryFileFor(file);   // a name of its own, so two processes writing at once do not share one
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
    if (!renameWithRetry(tmp, file)) {   // bounded retry: Windows refuses the rename while a reader has the file open
      fs::remove(tmp, ec);
      return false;
    }
    invalidateCommonPrefsCache();
    return true;
  } catch (...) {
    return false;
  }
}

/// The most "*.prefs" files the migration reads (see loadCommonPrefsMigrated).
constexpr std::size_t kMaxMigrationFiles = 32;

namespace common_prefs_detail {

/// One key group of the migration: its key, whether a value differs from the default (a configured folder list, even an
/// empty one, counts as a choice), how it is copied, and the best offer found so far.
struct MigrationGroup {
  CommonKey key;
  bool (*differs)(const CommonPrefs&);
  void (*apply)(CommonPrefs& to, const CommonPrefs& from);
  bool found = false;
  std::filesystem::file_time_type when{};
  CommonPrefs offered;
};

/// loadCommonPrefsMigrated, telling the caller whether migrated choices are still waiting to be written (`pending`: they
/// were found but Common.prefs could not be written, so the result holds them and the next call should look again).
inline CommonPrefs loadCommonPrefsMigrated(const std::filesystem::path& commonFile, bool& pending) {
  namespace fs = std::filesystem;
  pending = false;
  if (commonFile.empty() || !commonFile.has_parent_path()) return {};
  try {
    std::string text;
    readText(commonFile, text);   // empty on any problem: then every key counts as absent
    const CommonPrefsRead current = parseCommonPrefsEx(text);
    const uint32_t missing = (kCkWear | kCkNotes | kCkTapeFont | kCkValuesFont | kCkRecall | kCkFolders) & ~current.present;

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

      MigrationGroup groups[] = {
          {kCkWear, [](const CommonPrefs& p) { return p.wear != CommonPrefs{}.wear; },
           [](CommonPrefs& to, const CommonPrefs& from) { to.wear = from.wear; }},
          {kCkNotes, [](const CommonPrefs& p) { return p.notesShown != CommonPrefs{}.notesShown; },
           [](CommonPrefs& to, const CommonPrefs& from) { to.notesShown = from.notesShown; }},
          {kCkTapeFont, [](const CommonPrefs& p) { return p.tapeFont != CommonPrefs{}.tapeFont; },
           [](CommonPrefs& to, const CommonPrefs& from) { to.tapeFont = from.tapeFont; }},
          {kCkValuesFont, [](const CommonPrefs& p) { return p.handwrittenValues != CommonPrefs{}.handwrittenValues; },
           [](CommonPrefs& to, const CommonPrefs& from) { to.handwrittenValues = from.handwrittenValues; }},
          {kCkRecall, [](const CommonPrefs& p) { return p.recallMarks != CommonPrefs{}.recallMarks; },
           [](CommonPrefs& to, const CommonPrefs& from) { to.recallMarks = from.recallMarks; }},
          {kCkFolders, [](const CommonPrefs& p) { return p.modelFoldersConfigured; },
           [](CommonPrefs& to, const CommonPrefs& from) {
             to.modelFoldersConfigured = from.modelFoldersConfigured;
             to.modelFolders = from.modelFolders;
           }},
      };

      // Per key group: the best offer so far (strictly newer replaces; the sorted order makes a tie go to the first name).
      std::size_t read = 0;
      for (const fs::path& f : candidates) {
        if (read >= kMaxMigrationFiles) break;
        std::string t;
        if (!readText(f, t)) continue;
        ++read;
        const CommonPrefsRead r = parseCommonPrefsEx(t);   // parsed once
        std::error_code e3;
        fs::file_time_type when = fs::last_write_time(f, e3);
        if (e3) when = fs::file_time_type::min();
        for (MigrationGroup& g : groups) {
          if (!(missing & g.key) || !(r.present & g.key) || !g.differs(r.prefs)) continue;
          if (!g.found || when > g.when) {
            g.found = true;
            g.when = when;
            g.offered = r.prefs;
          }
        }
      }

      if (std::any_of(std::begin(groups), std::end(groups), [](const MigrationGroup& g) { return g.found; })) {
        // `c` is the file as read again right before the write: a group someone else has set meanwhile (not the default
        // any more) is left as it is.
        const auto merge = [&](CommonPrefs& c) {
          for (const MigrationGroup& g : groups)
            if (g.found && !g.differs(c)) g.apply(c, g.offered);
        };
        if (!updateCommonPrefs(commonFile, merge)) {
          // Common.prefs cannot be written (a read-only folder, say): the old choices still hold for this read.
          CommonPrefs merged = current.prefs;
          merge(merged);
          pending = true;
          return merged;
        }
      }
    }
  } catch (...) {
    // a failed migration leaves the file as it was; what is in it is read below
  }
  return loadCommonPrefs(commonFile);
}

} // namespace common_prefs_detail

/**
 * Migration from the per-plug-in files (spec §6.4). For every key group that is absent in `commonFile`, looks in the
 * other "*.prefs" files of the same folder (not the temporary "*.tmp" ones; at most kMaxMigrationFiles files actually read,
 * taken in the order of their names, each within kMaxCommonPrefsBytes and not binary) for a value different from the default;
 * a configured folder list, even an empty one, counts as a choice. When several files offer a group the one modified last wins
 * (a tie: the first name). The groups found are added with updateCommonPrefs, so the lines already in `commonFile` stay and
 * nothing else is written; a group that another writer set to a value other than the default between the look and the
 * write is left as that writer set it. With nothing to migrate the file is not created. The plug-in files are never
 * touched. Returns what loadCommonPrefs gives afterwards; when Common.prefs cannot be written, what it holds with the
 * migrated choices added (they are looked for again at the next call); defaults when the folder is not known. Never throws.
 */
inline CommonPrefs loadCommonPrefsMigrated(const std::filesystem::path& commonFile) {
  bool pending = false;
  return common_prefs_detail::loadCommonPrefsMigrated(commonFile, pending);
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

namespace common_prefs_detail {

/// What one stat of the file says. `exists` is false for a missing file, a folder, or anything that cannot be stat'ed.
struct FileStamp {
  bool exists = false;
  std::filesystem::file_time_type time{};
  std::uintmax_t size = 0;
};

/// Tests only: while set, readStamp() returns what this function gives instead of looking at the file, so an editor test can
/// play a file system whose timestamps do not move (coarse timestamps, a lagging clock on a share). Cleared with {}.
struct StampOverride {
  std::mutex mutex;
  std::function<FileStamp(const std::filesystem::path&)> fn;
};
inline StampOverride& stampOverride() {
  static StampOverride o;
  return o;
}
inline void setStampOverrideForTests(std::function<FileStamp(const std::filesystem::path&)> fn) {
  StampOverride& o = stampOverride();
  std::lock_guard<std::mutex> lock(o.mutex);
  o.fn = std::move(fn);
}

inline FileStamp readStamp(const std::filesystem::path& file) {
  namespace fs = std::filesystem;
  FileStamp s;
  try {
    {
      StampOverride& o = stampOverride();
      std::lock_guard<std::mutex> lock(o.mutex);
      if (o.fn) return o.fn(file);
    }
    if (file.empty()) return s;
    std::error_code ec;
    if (!fs::is_regular_file(file, ec) || ec) return s;
    const auto size = fs::file_size(file, ec);
    if (ec) return s;
    const auto time = fs::last_write_time(file, ec);
    if (ec) return s;
    s.exists = true;
    s.time = time;
    s.size = size;
  } catch (...) {
    s = FileStamp{};
  }
  return s;
}

/// How long after its last modification a file is read again at every look whatever its date and size say. File systems
/// with coarse timestamps (HFS+ 1 s, SMB shares, FAT 2 s) can give two writes of the same size, such as Show and Hide, the
/// same date; 4 seconds leaves room for the coarsest of them plus the editor's one-second timer.
inline constexpr std::chrono::seconds kRecentlyModifiedWindow{4};

/// A file modified less than kRecentlyModifiedWindow before `now` may still change without its date or size showing it
/// (coarse timestamps, two writes of the same size such as Show and Hide): its content is read again each time.
inline bool recentlyModified(const FileStamp& s, std::filesystem::file_time_type now) {
  try {
    return s.time > now - kRecentlyModifiedWindow;
  } catch (...) {
    return true;
  }
}

/// True when the content has to be read: the file is new to the caller, or its date or size changed, or its date is recent.
inline bool contentMayHaveChanged(bool seenBefore, const FileStamp& before, const FileStamp& now, std::filesystem::file_time_type clockNow) {
  return !seenBefore || !before.exists || now.time != before.time || now.size != before.size || recentlyModified(now, clockNow);
}

} // namespace common_prefs_detail

/**
 * Follows the file for an open editor, from the editor's own timer (about once a second; no thread, no operating system
 * watcher). poll() does one stat and reads the content only when the date or size changed or the date is recent (see
 * common_prefs_detail::recentlyModified); it returns true only when the preferences read differ from prefs() as they were.
 * A missing, unreadable, binary or oversized file reads as the defaults, so a file the user deletes is a change when the
 * values were not the defaults. The constructor reads nothing: prefs() starts as the defaults and the first poll compares
 * the file with them. Never throws.
 */
class CommonPrefsWatcher {
public:
  explicit CommonPrefsWatcher(std::filesystem::path file) : file_(std::move(file)) {}

  bool poll(std::filesystem::file_time_type now = std::filesystem::file_time_type::clock::now()) {
    using namespace common_prefs_detail;
    try {
      const FileStamp stamp = readStamp(file_);
      if (!stamp.exists) {
        stamp_ = stamp;
        seen_ = true;
        return assign(CommonPrefs{});
      }
      if (!contentMayHaveChanged(seen_, stamp_, stamp, now)) return false;
      stamp_ = stamp;
      seen_ = true;
      return assign(loadCommonPrefs(file_));
    } catch (...) {
      return false;
    }
  }

  const CommonPrefs& prefs() const { return prefs_; }

  /// Forgets the date, the size and the values: the next poll reads the file as if it had never been seen.
  void reset() {
    stamp_ = common_prefs_detail::FileStamp{};
    seen_ = false;
    prefs_ = CommonPrefs{};
  }

private:
  bool assign(CommonPrefs fresh) {
    const bool changed = !(fresh == prefs_);
    prefs_ = std::move(fresh);
    return changed;
  }

  std::filesystem::path file_;
  common_prefs_detail::FileStamp stamp_;
  bool seen_ = false;
  CommonPrefs prefs_;
};

namespace common_prefs_detail {

/// How often commonPrefsCached() looks at the file (milliseconds). A variable only so a test can make the look happen on every call.
inline std::atomic<long long>& cacheRecheckMillis() {
  static std::atomic<long long> millis{1000};
  return millis;
}

struct CacheState {
  std::mutex mutex;
  bool loaded = false;
  unsigned generation = 0;                  // the value of cacheGeneration() the content was read under
  std::filesystem::path path;               // the file the content comes from
  std::filesystem::path migratedFor;        // the file the plug-in files were last looked at for
  FileStamp stamp;
  std::chrono::steady_clock::time_point checked{};
  CommonPrefs value;
};

inline CacheState& cacheState() {
  static CacheState state;
  return state;
}

} // namespace common_prefs_detail

/**
 * The preferences as this plug-in binary last saw them (one cache per binary, see the top of this file), for code that has
 * no editor to poll from (a project being loaded in the processor or the controller). The mutex makes it safe from any
 * thread but the audio one: it may read the disk. The first call for a file, and the first one after the test path
 * changes to another file, reads it with loadCommonPrefsMigrated; the following ones look at the file again (a stat) at
 * most once a second and read it only when it changed, and a write made here through updateCommonPrefs is seen at once.
 * When the migration found old choices but could not write them, they are kept and every later read of the file (a
 * missing file is read at each look) migrates again, until a write succeeds or nothing is left to migrate. On any error:
 * the defaults. Never throws.
 */
inline CommonPrefs commonPrefsCached() noexcept {
  using namespace common_prefs_detail;
  try {
    CacheState& c = cacheState();
    std::lock_guard<std::mutex> lock(c.mutex);
    const auto steadyNow = std::chrono::steady_clock::now();
    const unsigned generation = cacheGeneration().load();
    const bool current = c.loaded && c.generation == generation;
    if (current && steadyNow - c.checked < std::chrono::milliseconds(cacheRecheckMillis().load())) return c.value;

    const std::filesystem::path path = commonPrefsPath();
    const FileStamp stamp = readStamp(path);   // before the read: a change during it is seen at the next look
    // The plug-in files are looked at until the migration is settled for this path: done, or nothing to migrate. While
    // the migrated choices cannot be written (pending), each look at a changed or missing file migrates again.
    const auto read = [&]() {
      if (path == c.migratedFor) return loadCommonPrefs(path);
      bool pending = false;
      CommonPrefs v = loadCommonPrefsMigrated(path, pending);
      if (!pending) c.migratedFor = path;
      return v;
    };
    if (current && path == c.path) {
      c.checked = steadyNow;
      if (contentMayHaveChanged(true, c.stamp, stamp, std::filesystem::file_time_type::clock::now())) {
        c.value = read();
        c.stamp = stamp;
      }
      return c.value;
    }

    c.loaded = false;   // stays false when the read below fails: the next call tries again
    c.value = read();
    c.path = path;
    c.stamp = stamp;
    c.generation = generation;
    c.checked = steadyNow;
    c.loaded = true;
    return c.value;
  } catch (...) {
    return CommonPrefs{};
  }
}

/// How the recall marks are set when a project is loaded: the user's choice in Common.prefs, Auto on any error.
inline RecallMode commonRecallMode() noexcept {
  try {
    return commonPrefsCached().recallMarks;
  } catch (...) {
    return RecallMode::Auto;
  }
}

} // namespace FairyTapes::Ui
