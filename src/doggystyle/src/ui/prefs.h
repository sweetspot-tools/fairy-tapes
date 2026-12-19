/**
 * Fairy Tapes · Doggystyle — the plug-in's own user preferences: a small text file in the user's preferences folder, valid
 * for every project and instance, never part of the plug-in state. Pure C++ (no SDK, no VSTGUI), unit tested
 * (tests/test_decor.cpp).
 *
 * Only what belongs to Doggystyle alone lives here: the SIZE of the editor window. The appearance (wear, notes layer, tape
 * font, values font), the RECALL MARKS mode and the NAM model folders are common to the whole suite, in Common.prefs
 * (fairy_ui/common_prefs.h, spec 2026-12-18-common-prefs-design.md).
 *   <preferences folder>/FairyTapes/Doggystyle.prefs
 *   Linux:   $XDG_CONFIG_HOME (if absolute) or ~/.config
 *   macOS:   ~/Library/Application Support
 *   Windows: %APPDATA%
 * UTF-8 lines "key=value"; '#' starts a comment; unknown keys and bad lines are ignored; a missing, unreadable,
 * oversized or binary file means defaults. Key (stable, never renamed): size=75|90|100|125 (the SIZE of the editor window,
 * this plug-in only: not shared with the other plug-ins; default 100). The keys older versions wrote here (wear, notes,
 * tapeFont, valuesFont and the model folders modelFolders / modelFolder) are ignored when read and no longer written;
 * Common.prefs takes them over once (loadCommonPrefsMigrated). A UTF-8 byte order mark at the start of the file is skipped.
 * Writes are atomic (a temporary file of that save only, "<file>.<process>.<count>.<random>.tmp", then rename); a failed
 * write is reported, never fatal.
 * The SETTINGS tab (ui/back_settings.h) offers SIZE here and the other settings in Common.prefs.
 */

#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/tape_font.h"
#include "fairy_ui/wear.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace FairyTapes::Doggystyle::Ui {

using FairyTapes::Ui::WearLevel;

// The tape fonts are the suite's (same order as before: Zeyada, Rock Salt, Homemade Apple).
using TapeFont = FairyTapes::Ui::TapeFontId;

// Enough because the file now holds only SIZE (the model folders moved to Common.prefs); an old file longer than this (a
// long folder list) reads as the default SIZE, while its folders still migrate under kMaxCommonPrefsBytes.
constexpr std::uintmax_t kMaxPrefsBytes = 64 * 1024;

struct Prefs {
  EditorSize size = EditorSize::S100;   // SIZE of the editor window (this plug-in only), key size=75|90|100|125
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
