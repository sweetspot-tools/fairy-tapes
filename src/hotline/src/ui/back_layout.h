/**
 * Fairy Tapes · Hotline — the geometry of the back of the panel for the shared template (fairy_ui/back_panel.h).
 * Every plug-in has its own panel size, the back too: Hotline is 1000 x 470, the short template (Back::kShort) with one
 * change in SETTINGS since the recall marks (2026-12-04): APPEARANCE has five rows (WEAR, NOTES LAYER, TAPE FONT, VALUES
 * FONT, RECALL MARKS), the right column three (BEHAVIOUR: MARK NOW; the THIS PLUGIN title and SIZE; since 2026-12-19). A row every 36 px from y 138 (kShort: 40 from 140), so a hint
 * (baseline 32 px under its row) clears the next row's label and control; the two columns are 254 px tall (kShort: 234),
 * the last hint well above the bottom border; the NOTES box 14 px lower (y 364, 88 tall, notes from baseline 390). The same
 * numbers as Pillow Talk's back (the same panel). DEVICES, ROUTING and CREDITS are kShort's. The numbers are the SETTINGS
 * section of the preview (docs/mockups/hotline_rack.html). Pure data (no VSTGUI), unit tested (tests/test_back.cpp:
 * test_back_layout_fits_the_settings; the widths of labels and hints in tests/test_editor.cpp).
 */
#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/back_panel.h"

namespace FairyTapes::Hotline::Ui {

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

} // namespace FairyTapes::Hotline::Ui
