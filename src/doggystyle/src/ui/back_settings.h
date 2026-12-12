/**
 * Fairy Tapes · Doggystyle — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs in the
 * order of the spec §7 (SETTINGS, ROUTING, CREDITS), the SETTINGS items, the notes, the routing (ui/routing_diagram.h) and the
 * credits (ui/credits.h). There is no custom tab.
 *
 * SETTINGS: APPEARANCE is saved for the user (ui/prefs.h): WEAR (Off / Light / Heavy, live), NOTES LAYER (Hide / Show: the
 * recall marks), TAPE FONT and VALUES FONT (live) and SIZE (75 / 90 / 100 / 125 %, the editor window of this plug-in,
 * DESIGN_SYSTEM.md). There is no RE-ROLL. BEHAVIOUR: RECALL MARKS AUTO / MANUAL (Behaviour::recallMode, saved with the
 * project) and the MARK NOW button (the recall marks at the current values), then NAM MODELS, a FOLDERS... button that opens
 * the model browser on its folder list; the folders are per user (Prefs::modelFolders), not part of the project, and the
 * editor wires the button to the browser (Task 8): here it is an item without a preference or a behaviour behind it. Labels
 * and hints stay inside the label column (measured in the editor tests). Pure, unit tested (tests/test_back.cpp); the editor adds
 * the callbacks and applies the changes.
 */
#pragma once

#include "state.h"
#include "ui/credits.h"
#include "ui/prefs.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"

#include <string>
#include <vector>

namespace FairyTapes::Doggystyle::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,        // APPEARANCE: OFF / LIGHT / HEAVY              -> Prefs::wear
  kSetTapeFont,        //             Zeyada / Rock Salt / Homemade Apple (stepper) -> Prefs::tapeFont
  kSetValuesFont,      //             STANDARD / TAPE FONT            -> Prefs::handwrittenValues
  kSetSize,            //             75 % / 90 % / 100 % / 125 %     -> Prefs::size
  kSetNotes,           //             HIDE / SHOW                     -> Prefs::notes (the recall marks)
  kSetRecallMode,      // BEHAVIOUR:  AUTO / MANUAL                   -> Behaviour::recallMode
  kSetMarkNow,         //             MARK NOW (button): the recall marks at the current values (the editor)
  kSetModelFolders,    //             FOLDERS... (button): the model browser on the folder list (the editor)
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

// The option shown as selected for `key`.
inline int selectedFor(int key, const Prefs& p, const Behaviour& b = Behaviour{}) {
  switch (key) {
  case kSetWear: return static_cast<int>(p.wear);
  case kSetNotes: return p.notes ? 1 : 0;
  case kSetRecallMode: return FairyTapes::Ui::recallModeIndex(recallModeOf(b));
  case kSetTapeFont: return static_cast<int>(p.tapeFont);
  case kSetValuesFont: return p.handwrittenValues ? 1 : 0;
  case kSetSize: return detail::sizeIndex(p.size);
  default: return 0;
  }
}

// The items saved with the project (Behaviour) rather than in the user's preferences.
inline bool isBehaviourSetting(int key) { return key == kSetRecallMode; }

// The push buttons: they change neither the preferences nor the behaviour, the editor acts on the press.
inline bool isButtonSetting(int key) { return key == kSetMarkNow || key == kSetModelFolders; }

// Applies option `index` of a behaviour `key` to the instance behaviour; false (nothing changed) for another key or an
// index out of range.
inline bool applyBehaviourSetting(int key, int index, Behaviour& b) {
  if (key != kSetRecallMode || index < 0 || index > 1) return false;
  b.recallMode = static_cast<uint32_t>(index);
  return true;
}

// Applies option `index` of `key` to the preferences; false (nothing changed) for an unknown key, a behaviour key, a button
// or an index out of range.
inline bool applySetting(int key, int index, Prefs& p) {
  switch (key) {
  case kSetNotes:
    if (index < 0 || index > 1) return false;
    p.notes = index == 1;
    return true;
  case kSetWear:
    if (index < 0 || index > 2) return false;
    p.wear = static_cast<WearLevel>(index);
    return true;
  case kSetTapeFont:
    if (index < 0 || index > 2) return false;
    p.tapeFont = static_cast<TapeFont>(index);
    return true;
  case kSetValuesFont:
    if (index < 0 || index > 1) return false;
    p.handwrittenValues = index == 1;
    return true;
  case kSetSize:
    if (index < 0 || index >= detail::kNumSizes) return false;
    p.size = detail::kSizes[index];
    return true;
  default: return false;
  }
}

// The whole back for the given preferences and instance behaviour (no callbacks).
inline FairyTapes::Ui::BackContent backContent(const Prefs& p, const Behaviour& b) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "DOGGYSTYLE  \xC2\xB7  PARALLEL COMPRESSOR VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings}, {"ROUTING", BackTabKind::Routing}, {"CREDITS", BackTabKind::Credits}};
  c.routing = doggystyleRouting();
  const auto A = BackColumn::Appearance;
  const auto B = BackColumn::Behaviour;
  c.items.push_back(choiceItem(kSetWear, A, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, selectedFor(kSetWear, p), 84));
  c.items.push_back(toggleItem(kSetNotes, A, "NOTES LAYER", "pen marks on the knobs", "HIDE", "SHOW", p.notes));
  c.items.push_back(stepperItem(kSetTapeFont, A, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                                selectedFor(kSetTapeFont, p), true));
  c.items.push_back(toggleItem(kSetValuesFont, A, "VALUES FONT", "values on the panel", "STANDARD", "TAPE FONT", p.handwrittenValues, 118));
  std::vector<std::string> sizes;
  for (EditorSize s : detail::kSizes) sizes.emplace_back(sizeLabel(s));
  c.items.push_back(choiceItem(kSetSize, A, "SIZE", "editor size of this plugin", std::move(sizes), selectedFor(kSetSize, p), 63));
  c.items.push_back(choiceItem(kSetRecallMode, B, "RECALL MARKS", "auto: set at every load", {"AUTO", "MANUAL"},
                               selectedFor(kSetRecallMode, p, b)));
  BackItem mark = buttonItem(kSetMarkNow, B, "MARK NOW", "MARK NOW", "");
  mark.hint = "marks at the current values";
  c.items.push_back(mark);
  BackItem folders = buttonItem(kSetModelFolders, B, "NAM MODELS", "FOLDERS\xE2\x80\xA6", "");
  folders.hint = "folders, kept for you (every project)";
  c.items.push_back(folders);
  c.notes = {
      "Appearance settings belong to you: they are kept in your preferences and apply to every project and every instance.",
      "Behaviour settings are saved in the project with the parameters; the NAM model folders are kept in your preferences, not in "
      "the project.",
      "The wear layout (scratches, tape, screws) is generated once per instance from a saved seed and never changes by itself.",
      "Double-click on a knob returns it to its default, Alt + double-click to the recalled value (blue mark). Wheel: 2 % a notch, "
      "Shift for fine steps.",
  };
  c.credits = backCredits();
  return c;
}

} // namespace FairyTapes::Doggystyle::Ui
