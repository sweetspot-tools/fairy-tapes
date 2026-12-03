/**
 * Fairy Tapes · Hotline — user preferences: a small text file in the user's preferences folder, valid for every
 * project and instance, never part of the plug-in state. Pure C++ (no SDK, no VSTGUI), unit tested
 * (tests/test_decor.cpp).
 *
 * Same format and rules as The Stripper's and Pillow Talk's preferences (copied from src/pillow-talk/src/ui/prefs.h), in
 * its own file (never another plug-in's):
 *   <preferences folder>/FairyTapes/Hotline.prefs
 *   Linux:   $XDG_CONFIG_HOME (if absolute) or ~/.config
 *   macOS:   ~/Library/Application Support
 *   Windows: %APPDATA%
 * UTF-8 lines "key=value"; '#' starts a comment; unknown keys and bad lines are ignored; a missing, unreadable,
 * oversized or binary file means defaults (each invalid value falls back on its own). Keys (stable, never renamed;
 * the same names as The Stripper's): wear=Off|Light|Heavy, notes=Show|Hide, tapeFont=Zeyada|RockSalt|HomemadeApple,
 * valuesFont=Tape|Standard, size=75|90|100|125 (the SIZE of the editor window, this plug-in only: not shared with the
 * other plug-ins). Writes are atomic (temporary file, then rename); a failed write is reported, never fatal.
 * The editor applies Wear (panel and control wear, tapes) and the tape font when it opens and live through
 * Editor::setWearLevel / setTapeFont; The SETTINGS tab (ui/back_settings.h) offers Wear and the tape font; NOTES LAYER and VALUES FONT are stored in the file but Hotline has no such layers, so they are not offered.
 */

#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/wear.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace FairyTapes::Hotline::Ui {

using FairyTapes::Ui::WearLevel;

enum class TapeFont { Zeyada, RockSalt, HomemadeApple };

constexpr std::uintmax_t kMaxPrefsBytes = 64 * 1024;

struct Prefs {
  WearLevel wear = WearLevel::Light;
  bool notes = true;               // NOTES LAYER (tape and pen marks on the values): stored, nothing drawn yet
  TapeFont tapeFont = TapeFont::Zeyada;
  bool handwrittenValues = true;   // yellow values in the tape font (valuesFont=Tape) or plain (Standard)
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

} // namespace FairyTapes::Hotline::Ui
