/**
 * Fairy Tapes · Hotline — the contents of the back panel for the shared template (fairy_ui/back_panel.h): the tabs in the order
 * of the spec (SETTINGS, DEVICES, ROUTING, CREDITS), the SETTINGS items, the notes, the routing (ui/routing_diagram.h) and the
 * credits (ui/credits.h). The DEVICES tab is a custom tab drawn from the device table (ui/devices_tab.h).
 *
 * SETTINGS: APPEARANCE is saved for the user (ui/prefs.h): WEAR (Off / Light / Heavy, live), TAPE FONT and VALUES FONT (live)
 * and SIZE (75 / 90 / 100 / 125 %, the editor window of this plug-in, DESIGN_SYSTEM.md; four rows, the short template).
 * NOTES LAYER of the other plug-ins is not offered: Hotline has no notes layer, and a control that changes nothing would be
 * a lie. There is no RE-ROLL either (not requested for this plug-in). BEHAVIOUR is saved with the
 * project and Hotline has no behaviour setting yet, so the box stays empty and a note says so (it fills in when one is added).
 * Pure, unit tested (tests/test_back.cpp); the editor adds the callbacks and applies the changes.
 */
#pragma once

#include "ui/credits.h"
#include "ui/prefs.h"
#include "ui/routing_diagram.h"

#include "fairy_ui/back_panel.h"

#include <string>
#include <vector>

namespace FairyTapes::Hotline::Ui {

// Keys of the SETTINGS items (BackItem::key).
enum SettingKey : int {
  kSetWear = 1,   // APPEARANCE: OFF / LIGHT / HEAVY              -> Prefs::wear
  kSetTapeFont,   //             Zeyada / Rock Salt / Homemade Apple (stepper) -> Prefs::tapeFont
  kSetValuesFont,      //             STANDARD / TAPE FONT            -> Prefs::handwrittenValues
  kSetSize,            //             75 % / 90 % / 100 % / 125 %     -> Prefs::size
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
inline int selectedFor(int key, const Prefs& p) {
  switch (key) {
  case kSetWear: return static_cast<int>(p.wear);
  case kSetTapeFont: return static_cast<int>(p.tapeFont);
  case kSetValuesFont: return p.handwrittenValues ? 1 : 0;
  case kSetSize: return detail::sizeIndex(p.size);
  default: return 0;
  }
}

// Applies option `index` of `key` to the preferences; false (nothing changed) for an unknown key or an index out of range.
inline bool applySetting(int key, int index, Prefs& p) {
  switch (key) {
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

// The whole back for the given preferences (no callbacks).
inline FairyTapes::Ui::BackContent backContent(const Prefs& p) {
  using namespace FairyTapes::Ui;
  BackContent c;
  c.headerLine = "HOTLINE  \xC2\xB7  LINE DEVICES VST3";
  c.tabs = {{"SETTINGS", BackTabKind::Settings},
            {"DEVICES", BackTabKind::Custom},
            {"ROUTING", BackTabKind::Routing},
            {"CREDITS", BackTabKind::Credits}};
  c.routing = hotlineRouting();
  const auto A = BackColumn::Appearance;
  c.items.push_back(choiceItem(kSetWear, A, "WEAR", "", {"OFF", "LIGHT", "HEAVY"}, selectedFor(kSetWear, p), 84));
  c.items.push_back(stepperItem(kSetTapeFont, A, "TAPE FONT", "handwriting on the tape", {"Zeyada", "Rock Salt", "Homemade Apple"},
                                selectedFor(kSetTapeFont, p), true));
  c.items.push_back(toggleItem(kSetValuesFont, A, "VALUES FONT", "values on the panel", "STANDARD", "TAPE FONT", p.handwrittenValues, 118));
  std::vector<std::string> sizes;
  for (EditorSize s : detail::kSizes) sizes.emplace_back(sizeLabel(s));
  c.items.push_back(choiceItem(kSetSize, A, "SIZE", "editor size of this plugin", std::move(sizes), selectedFor(kSetSize, p), 63));
  c.notes = {
      "Appearance settings belong to you: they are kept in your preferences and apply to every project and every instance.",
      "Hotline has no behaviour settings yet; the ones added later are saved in the project, together with the parameters.",
      "The wear layout (scratches, tape, screws) is generated once per instance from a saved seed and never changes by itself.",
      "Double-click on a knob returns it to its neutral default.",
  };
  c.credits = backCredits();
  return c;
}

} // namespace FairyTapes::Hotline::Ui
