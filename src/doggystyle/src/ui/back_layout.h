/**
 * Fairy Tapes · Doggystyle — the geometry of the back of the panel for the shared template (fairy_ui/back_panel.h).
 * Every plug-in has its own panel size, the back too: Doggystyle is 1000 x 470, the short template (Back::kShort) with the
 * changes of Hotline's back (a row every 36 px from y 138, two columns 254 px tall, the NOTES box 14 px lower) and these of
 * its own: APPEARANCE has six rows (WEAR, NOTES LAYER, TAPE FONT, VALUES FONT, RECALL MARKS, NAM MODELS), the right column
 * three (MARK NOW, the THIS PLUGIN title, SIZE; since 2026-12-19) and CREDITS lists nine components (the NAM stage and its two dependencies, the transformer and tube
 * stages): the plug-in box is 68 px tall, COMPONENTS AND LICENSES 184 with rows every 17.5 px from baseline 212 and the author
 * column at x 520 (the longest name is 49 characters), NOTICES 74. ROUTING is kShort's with a legend of 86 px (two note lines). The numbers are those of the preview
 * (docs/mockups/doggystyle_rack.html, back). Pure data (no VSTGUI), unit tested (tests/test_back.cpp).
 */
#pragma once

#include "ui/editor_size.h"

#include "fairy_ui/back_panel.h"

namespace FairyTapes::Doggystyle::Ui {

inline constexpr FairyTapes::Ui::BackLayout kBackLayout = [] {
  FairyTapes::Ui::BackLayout L = FairyTapes::Ui::Back::kShort;
  L.height = kEditorHeight;
  L.width = kEditorWidth;
  // SETTINGS
  L.appearance = {24, 102, 462, 254};
  L.behaviour = {514, 102, 462, 254};
  L.notes = {24, 364, 952, 88};
  L.firstRowY = 138;
  L.rowStep = 36;
  L.maxRows = 6;
  L.notesFirstBaseline = 390;
  L.notesStep = 18;
  // ROUTING: SIGNAL FLOW as kShort's; the LEGEND box is 4 px taller so that its two note lines stay inside it
  L.legend = {24, 366, 952, 86};
  L.legendSymbolY = 392;
  L.legendNoteBaseline = 422;
  // CREDITS
  L.creditsTitle = {24, 102, 952, 68};
  L.versionBaseline = 128;
  L.licenseFirstBaseline = 144;
  L.licenseStep = 15;
  L.components = {24, 182, 952, 184};
  L.creditFirstBaseline = 212;
  L.creditMaxStep = 17.5;
  L.creditLastBaseline = 352;
  L.creditAuthorX = 520;
  L.notices = {24, 378, 952, 74};
  L.noticesFirstBaseline = 404;
  L.noticesStep = 17;
  return L;
}();

} // namespace FairyTapes::Doggystyle::Ui
