/** Fairy Tapes · shared UI — writing on an offscreen context (fairy_ui/tape_draw.h), one case per process because the
 * fonts are read once per process:
 *   bundled  the files found where VSTGUI looks for bundle resources (as panel_grain.png): the outlines are drawn
 *   missing  no files there: the system font writes the same text, inside the measured width
 * Linux only (the VSTGUI factory's resource path). Build target: fairy_ui_tape_draw_tests. */

#include "fairy_ui/tape_draw.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/platform/platform_linux.h"
#include "vstgui/lib/platform/linux/linuxfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace FairyTapes::Ui;
using namespace VSTGUI;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

struct Ink {
  int pixels = 0, left = 1 << 20, right = -1, top = 1 << 20, bottom = -1;
};

// Writes `text` left aligned at (20, 60) and returns where the ink went.
Ink write(TapeFontId font, const std::string& text, double emPx, double* width) {
  auto ctx = COffscreenContext::create(CPoint(400, 100), 1.0);
  Ink ink;
  if (!ctx) return ink;
  ctx->beginDraw();
  *width = drawTapeText(ctx, font, text, CPoint(20, 60), emPx, CColor(0, 0, 0, 255), 11, 1.0);
  ctx->endDraw();
  auto access = owned(CBitmapPixelAccess::create(ctx->getBitmap(), false));
  if (!access) return ink;
  for (uint32_t y = 0; y < 100; ++y)
    for (uint32_t x = 0; x < 400; ++x) {
      access->setPosition(x, y);
      CColor c;
      access->getColor(c);
      if (c.alpha > 100) {
        ++ink.pixels;
        ink.left = std::min(ink.left, static_cast<int>(x));
        ink.right = std::max(ink.right, static_cast<int>(x));
        ink.top = std::min(ink.top, static_cast<int>(y));
        ink.bottom = std::max(ink.bottom, static_cast<int>(y));
      }
    }
  return ink;
}

void setResourcePath(const char* path) {
  if (auto* lf = getPlatformFactory().asLinuxFactory()) lf->setResourcePath(path);
}

int runBundled() {
  setResourcePath(FAIRY_UI_FONTS_DIR);
  CHECK(loadBundledTapeFonts() == 3);
  CHECK(loadBundledTapeFonts() == 3);   // once: a second call only reports
  for (TapeFontId f : {TapeFontId::Zeyada, TapeFontId::RockSalt, TapeFontId::HomemadeApple}) {
    CHECK(tapeFontLoaded(f));
    double w = 0;
    const Ink ink = write(f, "Vox 3", normalizedFontSize(f, 12.0), &w);
    CHECK(ink.pixels > 30 && w > 10);
    CHECK(ink.left >= 18 && ink.right <= 20 + w + 4);
  }
  return 0;
}

int runMissing() {
  setResourcePath("/nonexistent/fairy-tapes/");
  CHECK(loadBundledTapeFonts() == 0);
  for (TapeFontId f : {TapeFontId::Zeyada, TapeFontId::RockSalt, TapeFontId::HomemadeApple}) {
    CHECK(!tapeFontLoaded(f));
    double w = 0;
    const Ink ink = write(f, "Vox 3 -12.5 dB", normalizedFontSize(f, 12.0), &w);
    CHECK(ink.pixels > 30 && w > 10);                          // still written, with the system font
    CHECK(ink.left >= 18 && ink.right <= 20 + w + 2);          // never wider than the layout measured
    CHECK(ink.bottom <= 64 && ink.top >= 40);                  // on the baseline, about the size asked for
  }
  return 0;
}
} // namespace

int main(int argc, char** argv) {
  VSTGUI::init(nullptr);
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode == "bundled") runBundled();
  else if (mode == "missing") runMissing();
  else {
    std::fprintf(stderr, "usage: %s bundled|missing\n", argv[0]);
    return 2;
  }
  VSTGUI::exit();
  if (g_failed) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failed);
    return 1;
  }
  std::printf("tape draw tests (%s) passed\n", mode.c_str());
  return 0;
}
