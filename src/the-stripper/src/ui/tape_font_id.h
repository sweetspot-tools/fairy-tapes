// The Stripper GUI: the common tape kit without drawing (shared/ui: fonts, text rules, paper) under the editor's own names.
// The font setting is the common preference's own id (TapeFont is FairyTapes::Ui::TapeFontId since the common preferences,
// 2026-12-18): tapeFontIdOf stays for the callers and the tests. Free of VSTGUI (unit tested).
#pragma once

#include "preferences.h"

#include "fairy_ui/tape_font.h"
#include "fairy_ui/tape_label.h"
#include "fairy_ui/tape_paper.h"

namespace FairyTapes::TheStripper::Ui {

using FairyTapes::Ui::fitTapeLine;
using FairyTapes::Ui::fitTapeText;
using FairyTapes::Ui::normalizedFontSize;
using FairyTapes::Ui::TapeFontId;
using FairyTapes::Ui::textWidth;
using FairyTapes::Ui::truncateToWidth;

inline TapeFontId tapeFontIdOf(TapeFont f) { return f; }

} // namespace FairyTapes::TheStripper::Ui
