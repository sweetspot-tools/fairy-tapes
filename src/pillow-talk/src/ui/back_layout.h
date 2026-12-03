/**
 * Fairy Tapes · Pillow Talk — the geometry of the back of the panel for the shared template (fairy_ui/back_panel.h).
 * Every plug-in has its own panel size, the back too: Pillow Talk is 1000 x 470, the short template (Back::kShort) with one
 * change in SETTINGS: APPEARANCE has six rows since SIZE was added (WEAR, NOTES LAYER, TAPE FONT, VALUES FONT, LOOK, SIZE),
 * kShort has room for five. The two columns are 248 px tall (kShort: 234), a row every 34 px from y 140 (kShort: 40), the
 * NOTES box 12 px lower (y 362, 88 tall, notes from baseline 388). CREDITS and ROUTING are kShort's. The numbers are the
 * SETTINGS section of the preview (docs/mockups/pillow_rack.html). Pure data (no VSTGUI), unit tested
 * (tests/test_back_settings.cpp: test_back_layout_fits_six_rows).
 */
#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/back_panel.h"

namespace FairyTapes::PillowTalk::Ui {

inline constexpr FairyTapes::Ui::BackLayout kBackLayout = [] {
  FairyTapes::Ui::BackLayout L = FairyTapes::Ui::Back::kShort;
  L.height = kEditorHeight;
  L.width = kEditorWidth;
  L.appearance = {24, 102, 462, 248};
  L.behaviour = {514, 102, 462, 248};
  L.notes = {24, 362, 952, 88};
  L.rowStep = 34;
  L.maxRows = 6;
  L.notesFirstBaseline = 388;
  return L;
}();

} // namespace FairyTapes::PillowTalk::Ui
