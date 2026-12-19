/**
 * Fairy Tapes · The Stripper — what the back of the panel says and does, as the common BackContent (shared/ui, fairy_ui/back_panel.h):
 * the tabs, the settings rows with their current values and callbacks, the notes and the credits. Pure (no VSTGUI), so a test
 * can check the content and call its callbacks. The BUTTONS tab is drawn by the editor (buttons_tab.h). WEAR, NOTES LAYER,
 * TAPE FONT, VALUES FONT and RECALL MARKS are the suite's common preferences (Common.prefs): each change goes through
 * `changeCommon` with a mutation that sets only the field of its row. METER HOLD, METER RELEASE (and the tab, from the editor)
 * are The Stripper's own preferences and go through `changePreference`. The editor saves, applies and refreshes the rows.
 * Groups (2026-12-19): APPEARANCE holds the common preferences, RECALL MARKS and MODEL FOLDERS (all in Common.prefs), then
 * LOOK; BEHAVIOUR NAM INFERENCE (dimmed) and MARK NOW; THIS PLUGIN, under BEHAVIOUR, METER HOLD and METER RELEASE.
 */

#pragma once

#include "ui/back_panel.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"

#include <functional>
#include <string>

namespace FairyTapes::TheStripper::Ui {

// The keys of the rows (BackItem::key), used to refresh a row from outside.
enum BackKey : int {
  kKeyWear = 1, kKeyNotes, kKeyTapeFont, kKeyValuesFont, kKeyHold, kKeyRelease, kKeyReroll,   // APPEARANCE (HOLD, RELEASE: THIS PLUGIN)
  kKeyInference, kKeyRecall, kKeyMarkNow, kKeyFolders,                       // BEHAVIOUR (RECALL, FOLDERS: APPEARANCE)
};

// What the editor wires to the rows.
struct BackActions {
  std::function<void(const std::function<void(Preferences&)>& mutate)> changePreference;   // The Stripper's file: saves, applies, refreshes
  // Common.prefs: `mutate` is applied to the file as it is now (only its field changes), then to the editor; refreshes the rows
  std::function<void(const std::function<void(FairyTapes::Ui::CommonPrefs&)>& mutate)> changeCommon;
  std::function<void()> reroll, manageFolders, markNow;
};

inline FairyTapes::Ui::BackContent makeBackContent(const FairyTapes::Ui::CommonPrefs& common, const Preferences& prefs,
                                                   const BackActions& act) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "THE STRIPPER  \xC2\xB7  CHANNEL STRIP VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings}, {"BUTTONS", BackTabKind::Custom}, {"ROUTING", BackTabKind::Routing},
            {"CREDITS", BackTabKind::Credits}};
  c.routing = stripperRouting();

  auto prefChange = [act](void (*set)(Preferences&, int)) {
    return [act, set](int i) {
      if (act.changePreference) act.changePreference([set, i](Preferences& p) { set(p, i); });
    };
  };
  // Only the field of the row: the mutation may run on a copy of Common.prefs that holds another plug-in's newer choices.
  auto commonChange = [act](void (*set)(CommonPrefs&, int)) {
    return [act, set](int i) {
      if (act.changeCommon) act.changeCommon([set, i](CommonPrefs& c) { set(c, i); });
    };
  };

  // APPEARANCE (kept for the user, valid in every project and every Fairy Tapes plug-in)
  BackItem wear = choiceItem(kKeyWear, BackColumn::Appearance, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, wearIndex(common));
  wear.onChange = commonChange(setWearIndex);
  BackItem notes = choiceItem(kKeyNotes, BackColumn::Appearance, "NOTES LAYER", "tape and pen marks on the values", {"HIDE", "SHOW"}, notesIndex(common));
  notes.onChange = commonChange(setNotesIndex);
  BackItem tape = stepperItem(kKeyTapeFont, BackColumn::Appearance, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                              tapeFontIndex(common), /*tapeFontOptions*/ true);
  tape.onChange = commonChange(setTapeFontIndex);
  BackItem values = choiceItem(kKeyValuesFont, BackColumn::Appearance, "VALUES FONT", "values under the knobs", {"STANDARD", "TAPE FONT"},
                               valuesFontIndex(common), 118);
  values.onChange = commonChange(setValuesFontIndex);
  // THIS PLUGIN (The Stripper's own file)
  BackItem hold = choiceItem(kKeyHold, BackColumn::ThisPlugin, "METER HOLD", "peak marker of the level meters", {"OFF", "1.5 S", "3 S", "INF"},
                             holdIndex(prefs), 63);
  hold.onChange = prefChange(setHoldIndex);
  BackItem release = choiceItem(kKeyRelease, BackColumn::ThisPlugin, "METER RELEASE", "fall of the peak marker", {"SLOW", "NORMAL", "FAST"},
                                releaseIndex(prefs));
  release.onChange = prefChange(setReleaseIndex);
  BackItem look = buttonItem(kKeyReroll, BackColumn::Appearance, "LOOK", "RE-ROLL", "new wear, dirt and writing");
  look.onPress = act.reroll;

  // BEHAVIOUR: NAM INFERENCE and the rest of what is not available yet are dimmed; MARK NOW acts on this instance (saved
  // with the project). RECALL MARKS and MODEL FOLDERS are common preferences (the same for all projects and plug-ins): APPEARANCE.
  BackItem inference = choiceItem(kKeyInference, BackColumn::Behaviour, "NAM INFERENCE", "needs the GPU build", {"AUTO", "GPU", "CPU"}, 0);
  inference.enabled = false;
  BackItem recall = choiceItem(kKeyRecall, BackColumn::Appearance, "RECALL MARKS", "same for all projects", {"AUTO", "MANUAL"}, recallIndex(common));
  recall.onChange = commonChange(setRecallIndex);
  BackItem mark = buttonItem(kKeyMarkNow, BackColumn::Behaviour, "MARK NOW", "MARK NOW", "");
  mark.hint = "set the marks to the current values";
  mark.onPress = act.markNow;
  BackItem folders = buttonItem(kKeyFolders, BackColumn::Appearance, "MODEL FOLDERS", "MANAGE...", "");
  folders.hint = kNamEnabled ? "where the picker looks for models" : "NAM is disabled for now";
  folders.enabled = kNamEnabled;   // NAM unavailable (params.h): the browser does not open; the folders stay in Common.prefs
  if (kNamEnabled) folders.onPress = act.manageFolders;

  // LOOK last on the left: it has no hint, and the seventh row of the box has no room under it for one
  c.items = {wear, notes, tape, values, recall, folders, look, inference, mark, hold, release};
  c.notes = {Back::kOwnershipNote, projectNote("RE-ROLL, the tape writing and MARK NOW"),
             "The wear (scratches, tape, screws) is made once per instance from a saved seed and never changes by itself.",
             "Double-click on a knob returns it to its default; Alt + double-click returns it to the recalled value (the blue mark)."};

  c.credits.title = "THE STRIPPER";
  c.credits.versionLine = std::string("Version ") + kPluginVersion + "  \xC2\xB7  Fairy Tapes  \xC2\xB7  github.com/sweetspot-tools";
  c.credits.licenseLines = {kLicenseLine, kLicenseLine2, kLicenseLine3};
  for (const auto& e : kCredits) c.credits.entries.push_back({e.component, e.author, e.license});
  for (const char* n : kNotices) c.credits.notices.push_back(n);
  return c;
}

// The values of the preference-backed rows, to refresh them after a change (key -> index).
struct BackRowValue {
  int key, index;
};
inline std::vector<BackRowValue> backRowValues(const FairyTapes::Ui::CommonPrefs& c, const Preferences& p) {
  return {{kKeyWear, wearIndex(c)},           {kKeyNotes, notesIndex(c)}, {kKeyTapeFont, tapeFontIndex(c)},
          {kKeyValuesFont, valuesFontIndex(c)}, {kKeyHold, holdIndex(p)},   {kKeyRelease, releaseIndex(p)},
          {kKeyRecall, recallIndex(c)}};
}

} // namespace FairyTapes::TheStripper::Ui
