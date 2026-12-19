/**
 * Fairy Tapes · Deep Throat — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs
 * in the order of the spec (SETTINGS, MODES, ROUTING, CREDITS), the SETTINGS items and the notes. Model: Pillow Talk's
 * ui/back_settings.h. Pure (no VSTGUI), unit tested (tests/test_ui.cpp); the editor adds the callbacks and applies the
 * changes.
 *
 * SETTINGS keeps its choices in three stores: WEAR (Off / Light / Heavy), NOTES LAYER (Hide / Show: the recall marks; back
 * since 2026-12-04, the first preview's row changed nothing and had been removed), TAPE FONT (Zeyada / Rock Salt / Homemade
 * Apple), VALUES FONT (Standard / Tape font) and RECALL MARKS (AUTO / MANUAL, since 2026-12-18) are the user's preferences
 * common to the whole suite (FairyTapes::Ui::CommonPrefs, Common.prefs, spec 2026-12-18-common-prefs-design.md); SIZE
 * (75 / 90 / 100 / 125 %, the editor window of this plug-in, DESIGN_SYSTEM.md) is this plug-in's own preference
 * (ui/prefs.h); LOOK > RE-ROLL (a new seed for the instance) and BEHAVIOUR > LATENCY: MIX / LIVE (spec 9b, state v3) stay
 * in the instance decor (state.h Behaviour, saved with the project). The recall marks items (2026-12-04, mandatory for
 * every plug-in, state v4) are RECALL MARKS and the MARK NOW button; the state still carries the mode, written with the
 * common value. Since 2026-12-19 RECALL MARKS ends APPEARANCE (a common preference), BEHAVIOUR holds only what is saved in
 * the project (LATENCY, MARK NOW) and SIZE sits under it in THIS PLUGIN. Six rows on the left, four on the right (two
 * BEHAVIOUR rows, the THIS PLUGIN title, SIZE) fit the kTall template (seven rows a column). The notes go in the template's
 * NOTES box (at most four lines).
 * ROUTING (ui/routing_diagram.h) and CREDITS (ui/credits.h) are filled here; MODES is a custom tab the editor draws from
 * ui/back_modes.h.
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

namespace FairyTapes::DeepThroat::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,    // APPEARANCE: OFF / LIGHT / HEAVY                          -> CommonPrefs::wear
  kSetTapeFont,    //             Zeyada / Rock Salt / Homemade Apple (stepper) -> CommonPrefs::tapeFont
  kSetValuesFont,  //             STANDARD / TAPE FONT                       -> CommonPrefs::handwrittenValues
  kSetLook,        //             RE-ROLL (button): new seed, screws and tapes cleared (instance decor, not Prefs)
  kSetSize,        // THIS PLUGIN: 75 % / 90 % / 100 % / 125 %               -> Prefs::size
  kSetLatency,     // BEHAVIOUR:  MIX / LIVE                                  -> Behaviour::latency (instance decor)
  kSetNotes,       // APPEARANCE: HIDE / SHOW                                 -> CommonPrefs::notesShown (the recall marks)
  kSetRecallMode,  // APPEARANCE: AUTO / MANUAL                               -> CommonPrefs::recallMarks (the user's, not the decor)
  kSetMarkNow,     // BEHAVIOUR:  MARK NOW (button): the recall marks at the current values (the editor)
};

// Indices of the tabs in backContent().tabs.
enum BackTabIndex : int { kTabSettings = 0, kTabModes, kTabRouting, kTabCredits };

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
inline int selectedFor(int key, const FairyTapes::Ui::CommonPrefs& c, const Prefs& p, const Behaviour& b = {}) {
  switch (key) {
  case kSetWear: return static_cast<int>(c.wear);
  case kSetTapeFont: return static_cast<int>(c.tapeFont);
  case kSetValuesFont: return c.handwrittenValues ? 1 : 0;
  case kSetSize: return detail::sizeIndex(p.size);
  case kSetLatency: return b.latency == LatencyMode::Live ? 1 : 0;
  case kSetNotes: return c.notesShown ? 1 : 0;
  case kSetRecallMode: return FairyTapes::Ui::recallModeIndex(c.recallMarks);
  default: return 0;
  }
}

// Applies option `index` of `key` to the one field of its row: the common preferences (wear, notes layer, tape font,
// values font, RECALL MARKS) or this plug-in's preferences (SIZE); false (nothing changed) for an unknown key, a
// BEHAVIOUR key (applyBehaviourSetting), the RE-ROLL button or an index out of range. The editor writes only that field
// to Common.prefs (updateCommonPrefs on the file as it is now), so another plug-in's choice is never overwritten.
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

// Applies option `index` of a BEHAVIOUR `key` to the instance's behaviour (LATENCY: the only instance setting left; RECALL
// MARKS is a common preference); false (nothing changed) for any other key or an index out of range. The editor sends the
// result to the controller (Controller::editDecor).
inline bool applyBehaviourSetting(int key, int index, Behaviour& b) {
  if (key != kSetLatency || index < 0 || index >= kLatencyModeCount) return false;
  b.latency = static_cast<LatencyMode>(index);
  return true;
}

// The SETTINGS items for the given preferences and behaviour, in row order (no callbacks). Labels, hints, options and
// widths from the preview (deep_throat_rack.html).
inline std::vector<FairyTapes::Ui::BackItem> settingsItems(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p,
                                                           const Behaviour& b = {}) {
  using namespace FairyTapes::Ui;
  const auto A = BackColumn::Appearance, B = BackColumn::Behaviour, P = BackColumn::ThisPlugin;
  std::vector<BackItem> items;
  items.push_back(choiceItem(kSetWear, A, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, selectedFor(kSetWear, cp, p), 84));
  items.push_back(toggleItem(kSetNotes, A, "NOTES LAYER", "pen marks on the knobs", "HIDE", "SHOW", cp.notesShown));
  items.push_back(stepperItem(kSetTapeFont, A, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                              selectedFor(kSetTapeFont, cp, p), true));
  items.push_back(toggleItem(kSetValuesFont, A, "VALUES FONT", "values on the knobs", "STANDARD", "TAPE FONT", cp.handwrittenValues, 118));
  items.push_back(buttonItem(kSetLook, A, "LOOK", "RE-ROLL", "new wear, dirt and screws"));
  items.push_back(choiceItem(kSetRecallMode, A, "RECALL MARKS", "same for all projects", {"AUTO", "MANUAL"},
                             selectedFor(kSetRecallMode, cp, p, b)));
  items.push_back(choiceItem(kSetLatency, B, "LATENCY", "LIVE: no delay, breaths late", {"MIX", "LIVE"},
                             selectedFor(kSetLatency, cp, p, b)));
  BackItem mark = buttonItem(kSetMarkNow, B, "MARK NOW", "MARK NOW", "");
  mark.hint = "marks at the current values";
  items.push_back(mark);
  std::vector<std::string> sizes;
  for (EditorSize s : detail::kSizes) sizes.emplace_back(FairyTapes::Ui::sizeLabel(s));
  items.push_back(choiceItem(kSetSize, P, "SIZE", "editor size of this plugin", std::move(sizes), selectedFor(kSetSize, cp, p), 63));
  return items;
}

// The NOTES box of SETTINGS (the preview's notes, one line each).
inline std::vector<std::string> settingsNotes() {
  return {
      FairyTapes::Ui::Back::kOwnershipNote,
      FairyTapes::Ui::projectNote("LATENCY, RE-ROLL, the tape writing and MARK NOW"),
      "The wear layout (scratches, tape, screws) is generated once per instance from a saved seed: RE-ROLL gives a new one.",
      "Double-click a knob for its default, Alt + double-click for the recalled value (the blue mark); click a clip LED to clear it.",
  };
}

// The whole back for the given preferences and behaviour (no callbacks).
inline FairyTapes::Ui::BackContent backContent(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p, const Behaviour& b = {}) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "DEEP THROAT  \xC2\xB7  VOCAL CHANNEL STRIP VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings},
            {"MODES", BackTabKind::Custom},
            {"ROUTING", BackTabKind::Routing},
            {"CREDITS", BackTabKind::Credits}};
  c.items = settingsItems(cp, p, b);
  c.notes = settingsNotes();
  c.credits = backCredits();
  c.routing = deepThroatRouting();
  return c;
}

} // namespace FairyTapes::DeepThroat::Ui
