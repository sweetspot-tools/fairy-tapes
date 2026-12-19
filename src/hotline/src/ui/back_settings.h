/**
 * Fairy Tapes · Hotline — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs in the order
 * of the spec (SETTINGS, DEVICES, ROUTING, CREDITS), the SETTINGS items, the notes, the routing (ui/routing_diagram.h) and the
 * credits (ui/credits.h). The DEVICES tab is a custom tab drawn from the device table (ui/devices_tab.h).
 *
 * SETTINGS: two stores, both the user's own. WEAR (Off / Light / Heavy, live), NOTES LAYER (Hide / Show: the recall marks,
 * since 2026-12-04), TAPE FONT and VALUES FONT (live) and RECALL MARKS (AUTO / MANUAL, how the marks are set at a project
 * load, since 2026-12-18) are the preferences common to the whole suite (FairyTapes::Ui::CommonPrefs, Common.prefs, spec
 * 2026-12-18-common-prefs-design.md); SIZE (75 / 90 / 100 / 125 %, the editor window of this plug-in, DESIGN_SYSTEM.md) is
 * this plug-in's own preference (ui/prefs.h). Nothing on SETTINGS is stored in the project any more: the button MARK NOW
 * (the recall marks at the current values, which the project does keep) is the only BEHAVIOUR item. Since 2026-12-19
 * RECALL MARKS ends APPEARANCE and SIZE sits under MARK NOW in THIS PLUGIN. There is no RE-ROLL (not requested for this
 * plug-in). Five APPEARANCE rows: the back has its own geometry (ui/back_layout.h). Labels
 * and hints stay inside the label column (measured in tests/test_editor.cpp). Pure, unit tested (tests/test_back.cpp); the
 * editor adds the callbacks, writes the stores and applies the changes.
 */
#pragma once

#include "state.h"
#include "ui/credits.h"
#include "ui/prefs.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"
#include "fairy_ui/common_prefs.h"

#include <string>
#include <vector>

namespace FairyTapes::Hotline::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,        // APPEARANCE: OFF / LIGHT / HEAVY              -> CommonPrefs::wear
  kSetTapeFont,        //             Zeyada / Rock Salt / Homemade Apple (stepper) -> CommonPrefs::tapeFont
  kSetValuesFont,      //             STANDARD / TAPE FONT            -> CommonPrefs::handwrittenValues
  kSetSize,            // THIS PLUGIN: 75 % / 90 % / 100 % / 125 %    -> Prefs::size
  kSetNotes,           // APPEARANCE: HIDE / SHOW                     -> CommonPrefs::notesShown (the recall marks)
  kSetRecallMode,      // APPEARANCE: AUTO / MANUAL                   -> CommonPrefs::recallMarks
  kSetMarkNow,         // BEHAVIOUR:  MARK NOW (button): the recall marks at the current values (the editor)
};

// Index of the DEVICES tab in backContent().tabs (the custom drawer is registered for it).
constexpr int kDevicesTab = 1;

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

// Applies option `index` of `key` to the one field of its row, in the common preferences (wear, notes layer, tape font,
// values font, RECALL MARKS) or in this plug-in's own (SIZE); false (nothing changed) for an unknown key, a button or an
// index out of range.
inline bool applySetting(int key, int index, FairyTapes::Ui::CommonPrefs& c, Prefs& p) {
  switch (key) {
  case kSetNotes:
    if (index < 0 || index > 1) return false;
    c.notesShown = index == 1;
    return true;
  case kSetWear:
    if (index < 0 || index > 2) return false;
    c.wear = static_cast<FairyTapes::Ui::WearLevel>(index);
    return true;
  case kSetTapeFont:
    if (index < 0 || index >= static_cast<int>(FairyTapes::Ui::kTapeFontCount)) return false;
    c.tapeFont = static_cast<FairyTapes::Ui::TapeFontId>(index);
    return true;
  case kSetValuesFont:
    if (index < 0 || index > 1) return false;
    c.handwrittenValues = index == 1;
    return true;
  case kSetRecallMode:
    if (index < 0 || index > 1) return false;
    c.recallMarks = FairyTapes::Ui::recallModeFromIndex(index);
    return true;
  case kSetSize:
    if (index < 0 || index >= detail::kNumSizes) return false;
    p.size = detail::kSizes[index];
    return true;
  default: return false;
  }
}

// The whole back for the given preferences (no callbacks).
inline FairyTapes::Ui::BackContent backContent(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "HOTLINE  \xC2\xB7  LINE DEVICES VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings},
            {"DEVICES", BackTabKind::Custom},
            {"ROUTING", BackTabKind::Routing},
            {"CREDITS", BackTabKind::Credits}};
  c.routing = hotlineRouting();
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
      "Double-click on a knob returns it to its default; Alt + double-click returns it to the recalled value (the blue mark).",
  };
  c.credits = backCredits();
  return c;
}

} // namespace FairyTapes::Hotline::Ui
