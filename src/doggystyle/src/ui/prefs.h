/**
 * Fairy Tapes · Doggystyle — user preferences: a small text file in the user's preferences folder, valid for every
 * project and instance, never part of the plug-in state. Pure C++ (no SDK, no VSTGUI), unit tested
 * (tests/test_decor.cpp).
 *
 * Same format and rules as The Stripper's and Hotline's preferences (copied from src/hotline/src/ui/prefs.h), in
 * its own file (never another plug-in's):
 *   <preferences folder>/FairyTapes/Doggystyle.prefs
 *   Linux:   $XDG_CONFIG_HOME (if absolute) or ~/.config
 *   macOS:   ~/Library/Application Support
 *   Windows: %APPDATA%
 * UTF-8 lines "key=value"; '#' starts a comment; unknown keys and bad lines are ignored; a missing, unreadable,
 * oversized or binary file means defaults (each invalid value falls back on its own). Keys (stable, never renamed;
 * the same names as The Stripper's): wear=Off|Light|Heavy, notes=Show|Hide, tapeFont=Zeyada|RockSalt|HomemadeApple,
 * valuesFont=Tape|Standard, size=75|90|100|125 (the SIZE of the editor window, this plug-in only: not shared with the
 * other plug-ins), and the NAM model folders as The Stripper's file has them: `modelFolders=set` (the user touched the list,
 * even when it is empty) and one `modelFolder=<path>` line per folder (at most kMaxModelFolders, each at most kMaxFolderBytes
 * bytes, no line break or byte 0; a folder listed twice counts once, in the order of its first line). The folders are per
 * user, not part of the project state. A UTF-8 byte order mark at the start of the file is skipped. Writes are atomic (a
 * temporary file of that save only, "<file>.<process>.<count>.<random>.tmp", then rename); a failed write is reported,
 * never fatal.
 * The editor applies Wear (panel and control wear, tapes) and the tape font when it opens and live through
 * Editor::setWearLevel / setTapeFont; the SETTINGS tab (ui/back_settings.h) offers all five: Wear, NOTES LAYER (the recall
 * marks, since 2026-12-04), the tape font, VALUES FONT and SIZE.
 */

#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/wear.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace FairyTapes::Doggystyle::Ui {

using FairyTapes::Ui::WearLevel;

enum class TapeFont { Zeyada, RockSalt, HomemadeApple };

constexpr std::size_t kMaxModelFolders = 64;
constexpr std::size_t kMaxFolderBytes = 4096;
// 64 folders of 4096 bytes and the other keys fit.
constexpr std::uintmax_t kMaxPrefsBytes = 288 * 1024;

struct Prefs {
  WearLevel wear = WearLevel::Light;
  bool notes = true;               // NOTES LAYER: shows (true) or hides the recall marks
  TapeFont tapeFont = TapeFont::Zeyada;
  bool handwrittenValues = true;   // yellow values in the tape font (valuesFont=Tape) or plain (Standard)
  EditorSize size = EditorSize::S100;   // SIZE of the editor window (this plug-in only), key size=75|90|100|125
  // false = the user never touched the folder list (the model browser proposes its defaults); true = `modelFolders` is the
  // user's list, even when empty.
  bool modelFoldersConfigured = false;
  std::vector<std::string> modelFolders;
};

Prefs parsePrefs(const std::string& text);
std::string serializePrefs(const Prefs& p);

// Defaults on any problem.
Prefs loadPrefs(const std::filesystem::path& file);
// Creates the folders; false on failure (nothing else happens).
bool savePrefs(const std::filesystem::path& file, const Prefs& p);

// The file for the given folders (parameters so tests do not touch the real ones): `home` = the user's home,
// `configHome` = $XDG_CONFIG_HOME (Linux), `appData` = %APPDATA% (Windows). Empty when the base folder is unknown.
std::filesystem::path prefsPathFor(const std::string& home, const std::string& configHome, const std::string& appData);
// The real file for this user, from the environment.
std::filesystem::path prefsPath();

} // namespace FairyTapes::Doggystyle::Ui
