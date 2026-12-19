/**
 * Fairy Tapes · Happy Ending — the plug-in's own user preferences: a small text file in the user's preferences folder,
 * valid for every project and instance, never part of the plug-in state. Pure C++ (no SDK, no VSTGUI), unit tested
 * (tests/test_ui.cpp).
 *
 * Only what belongs to Happy Ending alone lives here: the SIZE of the editor window. The appearance (wear, notes layer,
 * tape font, values font) and the RECALL MARKS mode are common to the whole suite, in Common.prefs
 * (fairy_ui/common_prefs.h, spec 2026-12-18-common-prefs-design.md).
 *   <preferences folder>/FairyTapes/HappyEnding.prefs
 *   Linux:   $XDG_CONFIG_HOME (if absolute) or ~/.config
 *   macOS:   ~/Library/Application Support
 *   Windows: %APPDATA%
 * UTF-8 lines "key=value"; '#' starts a comment; unknown keys and bad lines are ignored; a missing, unreadable,
 * oversized or binary file means defaults. Key (stable, never renamed): size=75|90|100|125 (default 100). The keys older
 * versions wrote here (wear, notes, tapeFont, valuesFont) are ignored when read and no longer written; Common.prefs takes
 * them over once (loadCommonPrefsMigrated). Writes are atomic (temporary file, then rename); a failed write is reported,
 * never fatal.
 */

#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/tape_font.h"
#include "fairy_ui/wear.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace FairyTapes::HappyEnding::Ui {

using FairyTapes::Ui::WearLevel;

// The tape fonts are the suite's (same order as before: Zeyada, Rock Salt, Homemade Apple).
using TapeFont = FairyTapes::Ui::TapeFontId;

constexpr std::uintmax_t kMaxPrefsBytes = 64 * 1024;

struct Prefs {
  EditorSize size = EditorSize::S100;   // SIZE of the editor window (this plug-in only), key size=75|90|100|125
};

// FairyTapes::Ui::sizeKey / parseSizeLabel (fairy_ui/editor_size.h) give the stored text of size.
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
// Shortcuts on the real file.
Prefs loadPrefs();
bool savePrefs(const Prefs& p);

} // namespace FairyTapes::HappyEnding::Ui
