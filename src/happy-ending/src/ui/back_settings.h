/**
 * Fairy Tapes · Happy Ending — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs in
 * the order of the spec (SETTINGS, BUTTONS, ROUTING, CREDITS), the SETTINGS items and the notes. Model: Deep Throat's
 * ui/back_settings.h. Pure (no VSTGUI), unit tested (tests/test_ui.cpp); the editor adds the callbacks and applies the
 * changes.
 *
 * SETTINGS keeps its choices in three stores. WEAR (Off / Light / Heavy), NOTES LAYER (Hide / Show: the recall marks, since
 * 2026-12-04), TAPE FONT (Zeyada / Rock Salt / Homemade Apple), VALUES FONT (Standard / Tape font) and RECALL MARKS (AUTO /
 * MANUAL, since 2026-12-18) are the user's preferences common to the whole suite (FairyTapes::Ui::CommonPrefs, Common.prefs,
 * spec 2026-12-18-common-prefs-design.md); SIZE (75 / 90 / 100 / 125 %, the editor of this plug-in only) is this plug-in's own
 * preference (ui/prefs.h); LOOK > RE-ROLL (a new seed for the instance) and OVERSAMPLING (OFF / 2x / 4x: the stored parameter
 * kOversampling, the controller messages the processor and asks the host to read the latency again; its note is under it, two
 * text lines, so it keeps the row under it free: BackItem::extraRows) stay in the project. The preview's METER HOLD and
 * METER RELEASE rows change nothing there: they are not offered. The Stripper's recall marks items (mandatory for every
 * plug-in): RECALL MARKS, last in APPEARANCE since 2026-12-19 (a common preference), and the MARK NOW button, first in
 * BEHAVIOUR (the marks at the current values, which the project keeps; the state still carries the mode, written with the
 * common value). Under BEHAVIOUR, THIS PLUGIN holds SIZE (2026-12-19). BUTTONS is a custom tab (ui/buttons_text.h, drawn by the editor); ROUTING
 * (ui/routing_diagram.h) and CREDITS (ui/credits.h) are filled here.
 */
#pragma once

#include "params.h"
#include "ui/back_layout.h"
#include "ui/credits.h"
#include "ui/prefs.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"
#include "fairy_ui/common_prefs.h"

#include <string>
#include <vector>

namespace FairyTapes::HappyEnding::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,      // APPEARANCE: OFF / LIGHT / HEAVY                          -> CommonPrefs::wear
  kSetTapeFont,      //             Zeyada / Rock Salt / Homemade Apple (stepper) -> CommonPrefs::tapeFont
  kSetValuesFont,    //             STANDARD / TAPE FONT                       -> CommonPrefs::handwrittenValues
  kSetLook,          //             RE-ROLL (button): new seed, screws and tapes cleared (instance decor, not a preference)
  kSetSize,          // THIS PLUGIN: 75 % / 90 % / 100 % / 125 %               -> Prefs::size
  kSetOversampling,  // BEHAVIOUR:  OFF / 2x / 4x                              -> the stored parameter kOversampling
  kSetNotes,         // APPEARANCE: HIDE / SHOW                                 -> CommonPrefs::notesShown (the recall marks)
  kSetRecallMode,    // APPEARANCE: AUTO / MANUAL                               -> CommonPrefs::recallMarks (the user's, not the decor)
  kSetMarkNow,       // BEHAVIOUR:  MARK NOW (button): the recall marks at the current values (the editor)
};

// Indices of the tabs in backContent().tabs.
enum BackTabIndex : int { kTabSettings = 0, kTabButtons, kTabRouting, kTabCredits };

namespace detail {
constexpr EditorSize kSizes[] = {EditorSize::S75, EditorSize::S90, EditorSize::S100, EditorSize::S125};
constexpr int kNumSizes = static_cast<int>(sizeof(kSizes) / sizeof(kSizes[0]));
inline int sizeIndex(EditorSize s) {
  for (int i = 0; i < kNumSizes; ++i)
    if (kSizes[i] == s) return i;
  return 2;
}
inline int oversamplingSteps() { return kParams[kOversampling].steps; }
inline int limitedStep(int step) { return step < 0 ? 0 : (step >= oversamplingSteps() ? oversamplingSteps() - 1 : step); }
} // namespace detail

// The option shown as selected for `key` (0 for a button or an unknown key). `oversamplingIndex` is the step of kOversampling.
inline int selectedFor(int key, const FairyTapes::Ui::CommonPrefs& c, const Prefs& p, int oversamplingIndex) {
  switch (key) {
  case kSetWear: return static_cast<int>(c.wear);
  case kSetNotes: return c.notesShown ? 1 : 0;
  case kSetRecallMode: return FairyTapes::Ui::recallModeIndex(c.recallMarks);
  case kSetTapeFont: return static_cast<int>(c.tapeFont);
  case kSetValuesFont: return c.handwrittenValues ? 1 : 0;
  case kSetSize: return detail::sizeIndex(p.size);
  case kSetOversampling: return detail::limitedStep(oversamplingIndex);
  default: return 0;
  }
}

// Applies option `index` of `key` to the one field of its row: the common preferences (wear, notes layer, tape font, values
// font, RECALL MARKS) or this plug-in's preferences (SIZE); false (nothing changed) for an unknown key, the RE-ROLL and MARK
// NOW buttons, OVERSAMPLING (a stored parameter, not a preference) or an index out of range. The editor writes only that
// field to Common.prefs (updateCommonPrefs on the file as it is now), so another plug-in's choice is never overwritten.
inline bool applySetting(int key, int index, FairyTapes::Ui::CommonPrefs& c, Prefs& p) {
  auto in = [index](int n) { return index >= 0 && index < n; };
  switch (key) {
  case kSetWear:
    if (!in(3)) return false;
    c.wear = static_cast<WearLevel>(index);
    return true;
  case kSetTapeFont:
    if (!in(static_cast<int>(FairyTapes::Ui::kTapeFontCount))) return false;
    c.tapeFont = static_cast<TapeFont>(index);
    return true;
  case kSetValuesFont:
    if (!in(2)) return false;
    c.handwrittenValues = index == 1;
    return true;
  case kSetNotes:
    if (!in(2)) return false;
    c.notesShown = index == 1;
    return true;
  case kSetRecallMode:
    if (!in(2)) return false;
    c.recallMarks = FairyTapes::Ui::recallModeFromIndex(index);
    return true;
  case kSetSize:
    if (!in(detail::kNumSizes)) return false;
    p.size = detail::kSizes[index];
    return true;
  default: return false;
  }
}

// The step of kOversampling for option `index` of the OVERSAMPLING row; false (`step` unchanged) for any other key or an
// index the parameter has no step for. The editor writes it as one edit of the parameter.
inline bool oversamplingStepFor(int key, int index, int& step) {
  if (key != kSetOversampling || index < 0 || index >= detail::oversamplingSteps()) return false;
  step = index;
  return true;
}

// The SETTINGS items for the given preferences and OVERSAMPLING step, in row order (no callbacks). Labels, hints, options and
// widths from the preview (happy_ending_rack.html).
inline std::vector<FairyTapes::Ui::BackItem> settingsItems(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p, int oversamplingIndex) {
  using namespace FairyTapes::Ui;
  const auto A = BackColumn::Appearance, B = BackColumn::Behaviour, P = BackColumn::ThisPlugin;
  std::vector<BackItem> items;
  items.push_back(choiceItem(kSetWear, A, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, selectedFor(kSetWear, cp, p, 0), 84));
  items.push_back(toggleItem(kSetNotes, A, "NOTES LAYER", "pen marks on the knobs", "HIDE", "SHOW", cp.notesShown));
  items.push_back(stepperItem(kSetTapeFont, A, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                              selectedFor(kSetTapeFont, cp, p, 0), true));
  items.push_back(toggleItem(kSetValuesFont, A, "VALUES FONT", "values on the knobs", "STANDARD", "TAPE FONT", cp.handwrittenValues, 118));
  items.push_back(buttonItem(kSetLook, A, "LOOK", "RE-ROLL", "new wear, dirt and screws"));
  items.push_back(choiceItem(kSetRecallMode, A, "RECALL MARKS", "same for all projects", {"AUTO", "MANUAL"},
                             selectedFor(kSetRecallMode, cp, p, oversamplingIndex)));
  BackItem mark = buttonItem(kSetMarkNow, B, "MARK NOW", "MARK NOW", "");
  mark.hint = "marks at the current values";
  items.push_back(mark);
  BackItem oversampling = choiceItem(kSetOversampling, B, "OVERSAMPLING", "CLIP, TUBE, FINAL, METALHEAD", {"OFF", "2\xC3\x97", "4\xC3\x97"},
                                     selectedFor(kSetOversampling, cp, p, oversamplingIndex), 63);
  oversampling.extraRows = 1;   // its note (oversamplingNote) is drawn in the row under it
  items.push_back(oversampling);
  std::vector<std::string> sizes;
  for (EditorSize s : detail::kSizes) sizes.emplace_back(sizeLabel(s));
  items.push_back(choiceItem(kSetSize, P, "SIZE", "editor size of this plugin", std::move(sizes), selectedFor(kSetSize, cp, p, 0), 63));
  return items;
}

// The line under the OVERSAMPLING row (the preview's, drawn by the editor in the BEHAVIOUR box at kOversamplingNoteBaseline).
inline const char* oversamplingNote() {
  return "linear phase; the latency is reported to the host and changes only with this setting";
}
// OVERSAMPLING is the second BEHAVIOUR row (after MARK NOW; the third until RECALL MARKS moved to APPEARANCE on 2026-12-19):
// its note 50 px under the row top, under the hint (32 px), as the preview had it under the first row (196 = 146 + 50).
constexpr int kOversamplingRow = 1;
constexpr double kOversamplingNoteBaseline = kBackLayout.firstRowY + kBackLayout.rowStep * kOversamplingRow + 50;

// The NOTES box of SETTINGS (the preview's notes, one line each).
inline std::vector<std::string> settingsNotes() {
  return {
      FairyTapes::Ui::Back::kOwnershipNote,
      FairyTapes::Ui::projectNote("OVERSAMPLING, RE-ROLL, the tape writing and MARK NOW"),
      "The wear layout (scratches, tape, screws) is generated once per instance from a saved seed and never changes by itself.",
      "Double-click on a knob returns it to its default; Alt + double-click returns it to the recalled value (the blue mark).",
  };
}

// The whole back for the given preferences and OVERSAMPLING step (no callbacks). BUTTONS is a custom tab the editor draws.
inline FairyTapes::Ui::BackContent backContent(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p, int oversamplingIndex) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "HAPPY ENDING  \xC2\xB7  MASTERING VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings},
            {"BUTTONS", BackTabKind::Custom},
            {"ROUTING", BackTabKind::Routing},
            {"CREDITS", BackTabKind::Credits}};
  c.items = settingsItems(cp, p, oversamplingIndex);
  c.notes = settingsNotes();
  c.credits = backCredits();
  c.routing.flow = happyEndingRouting();
  c.routing.legend = happyEndingLegend();
  return c;
}

} // namespace FairyTapes::HappyEnding::Ui
