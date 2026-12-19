/**
 * Fairy Tapes · Pillow Talk — the geometry of the back of the panel for the shared template (fairy_ui/back_panel.h).
 * Every plug-in has its own panel size, the back too: Pillow Talk is 1000 x 470, the short template (Back::kShort) with one
 * change in SETTINGS: both columns have six rows (APPEARANCE: WEAR, NOTES LAYER, TAPE FONT, VALUES FONT, LOOK, RECALL
 * MARKS; BEHAVIOUR: DISPLAY WINDOW, DISPLAY PEAKS, TEMPO FALLBACK, MARK NOW, then the THIS PLUGIN title and SIZE), kShort
 * has room for five. A row every
 * 36 px from y 138 (kShort: 40 from 140), so a hint (baseline 32 px under its row) clears the next row's label and control;
 * the two columns are 254 px tall (kShort: 234), the last hint 6 px above the bottom border; the NOTES box 14 px lower
 * (y 364, 88 tall, notes from baseline 390). CREDITS and ROUTING are kShort's. The numbers are the SETTINGS section of the
 * preview (docs/mockups/pillow_rack.html). Pure data (no VSTGUI), unit tested (tests/test_back_settings.cpp:
 * test_back_layout_fits_six_rows; the widths of labels and hints in tests/test_editor.cpp).
 */
#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/back_panel.h"

namespace FairyTapes::PillowTalk::Ui {

inline constexpr FairyTapes::Ui::BackLayout kBackLayout = [] {
  FairyTapes::Ui::BackLayout L = FairyTapes::Ui::Back::kShort;
  L.height = kEditorHeight;
  L.width = kEditorWidth;
  L.appearance = {24, 102, 462, 254};
  L.behaviour = {514, 102, 462, 254};
  L.notes = {24, 364, 952, 88};
  L.firstRowY = 138;
  L.rowStep = 36;
  L.maxRows = 6;
  L.notesFirstBaseline = 390;
  return L;
}();

} // namespace FairyTapes::PillowTalk::Ui
