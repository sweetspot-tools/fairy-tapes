// Fairy Tapes shared UI: for tests and render tools, which run without a bundle. Linked as an object library
// (fairy_ui_tape_fonts_preload), it reads the tape font data files from the repo (shared/ui/assets/fonts) before main,
// as the editor reads them from the bundle's Contents/Resources (loadBundledTapeFonts).
#include "fairy_ui/tape_font.h"

#include <cstdio>

namespace {
const int kPreloaded = [] {
  const int n = FairyTapes::Ui::loadTapeFontsFromDirectory(FAIRY_UI_FONTS_DIR);
  if (n != static_cast<int>(FairyTapes::Ui::kTapeFontCount))
    std::fprintf(stderr, "tape fonts: only %d of 3 data files read from %s\n", n, FAIRY_UI_FONTS_DIR);
  return n;
}();
} // namespace
