/**
 * Fairy Tapes · Pillow Talk — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs,
 * the SETTINGS items exactly as in the preview (pillow_rack.html), the notes and the credits (ui/credits.h). Three stores
 * (SettingTarget): wear, notes layer, tape font, values font and RECALL MARKS are the user's preferences common to the
 * whole suite (FairyTapes::Ui::CommonPrefs, Common.prefs, spec 2026-12-18-common-prefs-design.md); SIZE (75 / 90 / 100 /
 * 125 %, the editor window of this plug-in, DESIGN_SYSTEM.md) is this plug-in's own preference (ui/prefs.h); display
 * window, display peaks and tempo fallback are behaviour settings of the instance (state.h: Behaviour, state v3).
 * APPEARANCE holds the common preferences and ends with RECALL MARKS AUTO / MANUAL (a user preference since 2026-12-18,
 * moved out of BEHAVIOUR on 2026-12-19; the state still carries Behaviour::recallMode, written with the common value): six
 * rows, so the back has its own geometry (ui/back_layout.h). BEHAVIOUR holds only what is saved in the project and ends
 * with the MARK NOW button (2026-12-04, mandatory for every plug-in); under it THIS PLUGIN holds SIZE (2026-12-19).
 * Labels and hints stay inside the label column (checked by measuring in tests/test_editor.cpp). Pure, unit tested
 * (tests/test_back_settings.cpp); the editor adds the callbacks, writes the stores and applies the changes.
 */
#pragma once

#include "state.h"
#include "ui/credits.h"
#include "ui/prefs.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"
#include "fairy_ui/common_prefs.h"

#include <vector>

namespace FairyTapes::PillowTalk::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,        // APPEARANCE: OFF / LIGHT / HEAVY            -> CommonPrefs::wear
  kSetNotes,           //             HIDE / SHOW                     -> CommonPrefs::notesShown
  kSetTapeFont,        //             Zeyada / Rock Salt / Homemade Apple (stepper) -> CommonPrefs::tapeFont
  kSetValuesFont,      //             STANDARD / TAPE FONT            -> CommonPrefs::handwrittenValues
  kSetLook,            //             RE-ROLL (button): new seed, screws and tapes cleared
  kSetDisplayWindow,   // BEHAVIOUR:  3 S / 6 S / 12 S                -> Behaviour::displayWindow
  kSetDisplayPeaks,    //             OFF / 1.5 S / 3 S               -> Behaviour::displayPeaks
  kSetTempoFallback,   //             90 / 100 / 120 / 140 BPM         -> Behaviour::tempoFallbackBpm
  kSetSize,            // THIS PLUGIN: 75 % / 90 % / 100 % / 125 %    -> Prefs::size
  kSetRecallMode,      // APPEARANCE: AUTO / MANUAL (after LOOK)       -> CommonPrefs::recallMarks
  kSetMarkNow,         //             MARK NOW (button): the recall marks at the current values (the editor)
};

// TEMPO FALLBACK offers one value in the preview.
constexpr float kTempoFallbackOptions[] = {90.f, 100.f, 120.f, 140.f};
constexpr int kTempoFallbackCount = static_cast<int>(sizeof(kTempoFallbackOptions) / sizeof(kTempoFallbackOptions[0]));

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
inline int selectedFor(int key, const FairyTapes::Ui::CommonPrefs& c, const Prefs& p, const Behaviour& b) {
  switch (key) {
  case kSetWear: return static_cast<int>(c.wear);
  case kSetNotes: return c.notesShown ? 1 : 0;
  case kSetTapeFont: return static_cast<int>(c.tapeFont);
  case kSetValuesFont: return c.handwrittenValues ? 1 : 0;
  case kSetSize: return detail::sizeIndex(p.size);
  case kSetDisplayWindow: return static_cast<int>(b.displayWindow < (uint32_t)kDisplayWindowCount ? b.displayWindow : Behaviour{}.displayWindow);
  case kSetDisplayPeaks: return static_cast<int>(b.displayPeaks < (uint32_t)kDisplayPeaksCount ? b.displayPeaks : Behaviour{}.displayPeaks);
  case kSetTempoFallback: {
    int best = 0;
    for (int i = 1; i < kTempoFallbackCount; ++i)
      if (std::fabs(kTempoFallbackOptions[i] - b.tempoFallbackBpm) < std::fabs(kTempoFallbackOptions[best] - b.tempoFallbackBpm)) best = i;
    return best;
  }
  case kSetRecallMode: return FairyTapes::Ui::recallModeIndex(c.recallMarks);
  default: return 0;
  }
}

// Where a choice is kept: the suite's common preferences (Common.prefs), this plug-in's preferences (PillowTalk.prefs)
// or the instance behaviour (saved with the project).
enum class SettingTarget { None, Prefs, Common, Behaviour };

// Applies option `index` of `key` to the one field of its row; says which store changed (None: unknown key, a button or
// an index out of range, and then nothing changed).
inline SettingTarget applySetting(int key, int index, FairyTapes::Ui::CommonPrefs& c, Prefs& p, Behaviour& b) {
  auto in = [index](int n) { return index >= 0 && index < n; };
  switch (key) {
  case kSetWear:
    if (!in(3)) return SettingTarget::None;
    c.wear = static_cast<FairyTapes::Ui::WearLevel>(index);
    return SettingTarget::Common;
  case kSetNotes:
    if (!in(2)) return SettingTarget::None;
    c.notesShown = index == 1;
    return SettingTarget::Common;
  case kSetTapeFont:
    if (!in(static_cast<int>(FairyTapes::Ui::kTapeFontCount))) return SettingTarget::None;
    c.tapeFont = static_cast<FairyTapes::Ui::TapeFontId>(index);
    return SettingTarget::Common;
  case kSetValuesFont:
    if (!in(2)) return SettingTarget::None;
    c.handwrittenValues = index == 1;
    return SettingTarget::Common;
  case kSetSize:
    if (!in(detail::kNumSizes)) return SettingTarget::None;
    p.size = detail::kSizes[index];
    return SettingTarget::Prefs;
  case kSetDisplayWindow:
    if (!in(kDisplayWindowCount)) return SettingTarget::None;
    b.displayWindow = static_cast<uint32_t>(index);
    return SettingTarget::Behaviour;
  case kSetDisplayPeaks:
    if (!in(kDisplayPeaksCount)) return SettingTarget::None;
    b.displayPeaks = static_cast<uint32_t>(index);
    return SettingTarget::Behaviour;
  case kSetTempoFallback:
    if (!in(kTempoFallbackCount)) return SettingTarget::None;
    b.tempoFallbackBpm = kTempoFallbackOptions[index];
    return SettingTarget::Behaviour;
  case kSetRecallMode:
    if (!in(2)) return SettingTarget::None;
    c.recallMarks = FairyTapes::Ui::recallModeFromIndex(index);
    return SettingTarget::Common;
  default: return SettingTarget::None;
  }
}

// LOOK > RE-ROLL: the decor with a new seed (new wear, tapes and screws), the user's screw rotations back to 0 and the
// tapes blank; the behaviour settings are kept. A seed of 0 or equal to the current one is replaced by another one.
inline Decor rerolledDecor(Decor d, uint32_t newSeed) {
  if (newSeed == 0 || newSeed == d.seed) newSeed = (d.seed ^ 0x9E3779B9u) * 2654435761u + 0x7F4A7C15u;
  if (newSeed == 0 || newSeed == d.seed) newSeed = d.seed + 1u ? d.seed + 1u : 1u;
  d.seed = newSeed;
  for (float& a : d.screwAngles) a = 0.f;
  d.tapeTexts.clear();
  return d;
}

// The whole back for the given preferences and behaviour (no callbacks).
inline FairyTapes::Ui::BackContent backContent(const FairyTapes::Ui::CommonPrefs& cp, const Prefs& p, const Behaviour& b) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "PILLOW TALK  \xC2\xB7  TAPE ECHO VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings}, {"ROUTING", BackTabKind::Routing}, {"CREDITS", BackTabKind::Credits}};
  c.routing = pillowRouting();
  const auto A = BackColumn::Appearance, B = BackColumn::Behaviour, P = BackColumn::ThisPlugin;
  c.items.push_back(choiceItem(kSetWear, A, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, selectedFor(kSetWear, cp, p, b)));
  c.items.push_back(toggleItem(kSetNotes, A, "NOTES LAYER", "pen marks on the knobs", "HIDE", "SHOW", cp.notesShown));
  c.items.push_back(stepperItem(kSetTapeFont, A, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                                selectedFor(kSetTapeFont, cp, p, b), true));
  c.items.push_back(toggleItem(kSetValuesFont, A, "VALUES FONT", "values on the panel", "STANDARD", "TAPE FONT", cp.handwrittenValues, 118));
  c.items.push_back(buttonItem(kSetLook, A, "LOOK", "RE-ROLL", "new wear, dirt and screws"));
  c.items.push_back(choiceItem(kSetRecallMode, A, "RECALL MARKS", "same for all projects", {"AUTO", "MANUAL"},
                               selectedFor(kSetRecallMode, cp, p, b)));
  c.items.push_back(choiceItem(kSetDisplayWindow, B, "DISPLAY WINDOW", "time on the ducking display", {"3 S", "6 S", "12 S"},
                               selectedFor(kSetDisplayWindow, cp, p, b)));
  c.items.push_back(choiceItem(kSetDisplayPeaks, B, "DISPLAY PEAKS", "hold the highest peak", {"OFF", "1.5 S", "3 S"},
                               selectedFor(kSetDisplayPeaks, cp, p, b)));
  c.items.push_back(choiceItem(kSetTempoFallback, B, "TEMPO FALLBACK", "BPM if the host sends none", {"90", "100", "120", "140"},
                               selectedFor(kSetTempoFallback, cp, p, b), 63));
  BackItem mark = buttonItem(kSetMarkNow, B, "MARK NOW", "MARK NOW", "");
  mark.hint = "marks at the current values";
  c.items.push_back(mark);
  std::vector<std::string> sizes;
  for (EditorSize s : detail::kSizes) sizes.emplace_back(sizeLabel(s));
  c.items.push_back(choiceItem(kSetSize, P, "SIZE", "editor size of this plugin", std::move(sizes), selectedFor(kSetSize, cp, p, b), 63));
  c.notes = {
      Back::kOwnershipNote,
      projectNote("DISPLAY WINDOW, DISPLAY PEAKS, TEMPO FALLBACK, RE-ROLL, the tape writing and MARK NOW"),
      "The wear layout (scratches, tape, screws) is generated once per instance from a saved seed and never changes by itself.",
      "Double-click on a knob returns it to its default; Alt + double-click returns it to the recalled value (the blue mark).",
  };
  c.credits = backCredits();
  return c;
}

} // namespace FairyTapes::PillowTalk::Ui
