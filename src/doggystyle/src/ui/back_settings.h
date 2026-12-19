/**
 * Fairy Tapes · Doggystyle — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs in the
 * order of the spec §7 (SETTINGS, ROUTING, CREDITS), the SETTINGS items, the notes, the routing (ui/routing_diagram.h) and the
 * credits (ui/credits.h). There is no custom tab.
 *
 * SETTINGS keeps its choices in two stores (SettingTarget), and nothing in the project. WEAR (Off / Light / Heavy, live), NOTES
 * LAYER (Hide / Show: the recall marks), TAPE FONT and VALUES FONT (live) and RECALL MARKS (AUTO / MANUAL, since 2026-12-18) are
 * the user's preferences common to the whole suite (FairyTapes::Ui::CommonPrefs, Common.prefs, spec
 * 2026-12-18-common-prefs-design.md); SIZE (75 / 90 / 100 / 125 %, the editor window of this plug-in, DESIGN_SYSTEM.md) is this
 * plug-in's own preference (ui/prefs.h). There is no RE-ROLL. APPEARANCE ends with RECALL MARKS and NAM MODELS, a FOLDERS...
 * button that opens the model browser on its folder list; the folders are per user, in Common.prefs (CommonPrefs::modelFolders,
 * written by the browser, not by a row): here it is an item without a preference behind it, and the editor wires the button to
 * the browser. BEHAVIOUR holds only the MARK NOW button (the recall marks at the current values, which the project keeps; the
 * state still carries the RECALL MARKS mode, written with the common value); under it THIS PLUGIN holds SIZE. (Layout of
 * 2026-12-19: before, RECALL MARKS and NAM MODELS were in BEHAVIOUR and SIZE in APPEARANCE.) Labels and hints stay inside the label column (measured in the editor tests). Pure,
 * unit tested (tests/test_back.cpp); the editor adds the callbacks, writes the stores and applies the changes.
 */
#pragma once

#include "params.h"
#include "ui/credits.h"
#include "ui/prefs.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"
#include "fairy_ui/common_prefs.h"

#include <string>
#include <vector>

namespace FairyTapes::Doggystyle::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,        // APPEARANCE: OFF / LIGHT / HEAVY              -> CommonPrefs::wear
  kSetTapeFont,        //             Zeyada / Rock Salt / Homemade Apple (stepper) -> CommonPrefs::tapeFont
  kSetValuesFont,      //             STANDARD / TAPE FONT            -> CommonPrefs::handwrittenValues
  kSetSize,            // THIS PLUGIN: 75 % / 90 % / 100 % / 125 %    -> Prefs::size
  kSetNotes,           // APPEARANCE: HIDE / SHOW                     -> CommonPrefs::notesShown (the recall marks)
  kSetRecallMode,      // APPEARANCE: AUTO / MANUAL                   -> CommonPrefs::recallMarks
  kSetMarkNow,         // BEHAVIOUR:  MARK NOW (button): the recall marks at the current values (the editor)
  kSetModelFolders,    // APPEARANCE: FOLDERS... (button): the model browser on the folder list (the editor)
};

namespace detail {
constexpr EditorSize kSizes[] = {EditorSize::S75, EditorSize::S90, EditorSize::S100, EditorSize::S125};
constexpr int kNumSizes = static_cast<int>(sizeof(kSizes) / sizeof(kSizes[0]));
inline int sizeIndex(EditorSize s) {
  for (int i = 0; i < kNumSizes; ++i)
    if (kSizes[i] == s) return i;
  return 2;
}
} // namespace detail

// The option shown as selected for `key` (0 for a button or an unknown key).
inline int selectedFor(int key, const FairyTapes::Ui::CommonPrefs& c, const Prefs& p) {
  switch (key) {
  case kSetWear: return static_cast<int>(c.wear);
  case kSetNotes: return c.notesShown ? 1 : 0;
  case kSetRecallMode: return FairyTapes::Ui::recallModeIndex(c.recallMarks);
  case kSetTapeFont: return static_cast<int>(c.tapeFont);
  case kSetValuesFont: return c.handwrittenValues ? 1 : 0;
  case kSetSize: return detail::sizeIndex(p.size);
  default: return 0;
  }
}

// The push buttons: they change no preference, the editor acts on the press.
inline bool isButtonSetting(int key) { return key == kSetMarkNow || key == kSetModelFolders; }

// Where a choice is kept: the suite's common preferences (Common.prefs) or this plug-in's preferences (Doggystyle.prefs).
enum class SettingTarget { None, Prefs, Common };

// Applies option `index` of `key` to the one field of its row; says which store changed (None: an unknown key, a button or an
// index out of range, and then nothing changed). The editor writes only that field to Common.prefs (updateCommonPrefs on the
// file as it is now), so another plug-in's choice, or the model folders, are never overwritten.
inline SettingTarget applySetting(int key, int index, FairyTapes::Ui::CommonPrefs& c, Prefs& p) {
  auto in = [index](int n) { return index >= 0 && index < n; };
  switch (key) {
  case kSetNotes:
    if (!in(2)) return SettingTarget::None;
    c.notesShown = index == 1;
    return SettingTarget::Common;
  case kSetWear:
    if (!in(3)) return SettingTarget::None;
    c.wear = static_cast<WearLevel>(index);
    return SettingTarget::Common;
  case kSetTapeFont:
    if (!in(static_cast<int>(FairyTapes::Ui::kTapeFontCount))) return SettingTarget::None;
    c.tapeFont = static_cast<TapeFont>(index);
    return SettingTarget::Common;
  case kSetValuesFont:
    if (!in(2)) return SettingTarget::None;
    c.handwrittenValues = index == 1;
    return SettingTarget::Common;
  case kSetRecallMode:
    if (!in(2)) return SettingTarget::None;
    c.recallMarks = FairyTapes::Ui::recallModeFromIndex(index);
    return SettingTarget::Common;
  case kSetSize:
    if (!in(detail::kNumSizes)) return SettingTarget::None;
    p.size = detail::kSizes[index];
    return SettingTarget::Prefs;
  default: return SettingTarget::None;
  }
}

// The whole back for the given common preferences and plug-in preferences (no callbacks).
inline FairyTapes::Ui::BackContent backContent(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "DOGGYSTYLE  \xC2\xB7  PARALLEL COMPRESSOR VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings}, {"ROUTING", BackTabKind::Routing}, {"CREDITS", BackTabKind::Credits}};
  c.routing = doggystyleRouting();
  const auto A = BackColumn::Appearance;
  const auto B = BackColumn::Behaviour;
  const auto P = BackColumn::ThisPlugin;
  c.items.push_back(choiceItem(kSetWear, A, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, selectedFor(kSetWear, cp, p), 84));
  c.items.push_back(toggleItem(kSetNotes, A, "NOTES LAYER", "pen marks on the knobs", "HIDE", "SHOW", cp.notesShown));
  c.items.push_back(stepperItem(kSetTapeFont, A, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                                selectedFor(kSetTapeFont, cp, p), true));
  c.items.push_back(toggleItem(kSetValuesFont, A, "VALUES FONT", "values on the panel", "STANDARD", "TAPE FONT", cp.handwrittenValues, 118));
  c.items.push_back(choiceItem(kSetRecallMode, A, "RECALL MARKS", "same for all projects", {"AUTO", "MANUAL"},
                               selectedFor(kSetRecallMode, cp, p)));
  BackItem folders = buttonItem(kSetModelFolders, A, "NAM MODELS", "FOLDERS\xE2\x80\xA6", "");
  folders.hint = kNamEnabled ? "folders for every project" : "NAM is disabled for now";
  folders.enabled = kNamEnabled;   // NAM unavailable (params.h): the browser does not open; the folders stay in Common.prefs
  c.items.push_back(folders);
  BackItem mark = buttonItem(kSetMarkNow, B, "MARK NOW", "MARK NOW", "");
  mark.hint = "marks at the current values";
  c.items.push_back(mark);
  std::vector<std::string> sizes;
  for (EditorSize s : detail::kSizes) sizes.emplace_back(sizeLabel(s));
  c.items.push_back(choiceItem(kSetSize, P, "SIZE", "editor size of this plugin", std::move(sizes), selectedFor(kSetSize, cp, p), 63));
  c.notes = {
      Back::kOwnershipNote,
      projectNote("the tape writing and MARK NOW"),
      "The wear layout (scratches, tape, screws) is generated once per instance from a saved seed and never changes by itself.",
      "Double-click on a knob returns it to its default, Alt + double-click to the recalled value (blue mark). Wheel: 2 % a notch, "
      "Shift for fine steps.",
  };
  c.credits = backCredits();
  return c;
}

} // namespace FairyTapes::Doggystyle::Ui
