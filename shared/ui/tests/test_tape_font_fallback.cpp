/** Fairy Tapes · shared UI — the tape fonts without their data files (fairy_ui/tape_font.h): plain fallback metrics, so
 * measuring, layout and fitting keep working and the writing stays readable. Build target: fairy_ui_tape_font_fallback_tests
 * (its own process: the fonts are read once per process, and here they never are). */

#include "fairy_ui/tape_font.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace FairyTapes::Ui;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

const TapeFontId kFonts[] = {TapeFontId::Zeyada, TapeFontId::RockSalt, TapeFontId::HomemadeApple};

void test_before_loading_the_fallback_answers() {
  for (TapeFontId f : kFonts) {
    CHECK(!tapeFontLoaded(f));
    CHECK(!tapeFontData(f).outlines && tapeFontData(f).unitsPerEm == 1000);
  }
}

void test_missing_files_load_nothing_once() {
  // several editor threads at once, a folder without the files: no crash, nothing loaded, the same answer for all
  std::vector<std::thread> threads;
  std::vector<int> got(8, -1);
  for (int t = 0; t < 8; ++t) threads.emplace_back([t, &got] { got[static_cast<std::size_t>(t)] = loadTapeFontsFromDirectory("/nonexistent/fairy-tapes"); });
  for (auto& t : threads) t.join();
  for (int n : got) CHECK(n == 0);
  // the first call decided: a later reader that would succeed changes nothing (once per process)
  CHECK(loadTapeFonts([](const char*) { return std::optional<std::vector<unsigned char>>(std::vector<unsigned char>(10, 0)); }) == 0);
  for (TapeFontId f : kFonts) CHECK(!tapeFontLoaded(f));
}

void test_fallback_measures_and_fits() {
  for (TapeFontId f : kFonts) {
    const TapeFontData& d = tapeFontData(f);
    CHECK(d.glyphCount == 96 && std::fabs(d.digitHeight - 716.0) < 1e-9);
    for (char32_t cp = 32; cp < 127; ++cp) {
      const TapeGlyph* g = findGlyph(f, cp);
      CHECK(g != nullptr && g->count == 0 && g->advance > 0);
    }
    CHECK(findGlyph(f, U'…') != nullptr);
    // the digit height normalisation still holds
    const double em = normalizedFontSize(f, 10.0);
    CHECK(std::fabs(d.digitHeight / 1000.0 * em - 0.716 * 10.0 * 1.3) < 1e-9);
    const double w = textWidth(f, "TAKE 3", em);
    CHECK(w > 0);
    const FittedTapeText fit = fitTapeLine(f, "A rather long tape label", em, w);
    CHECK(!fit.text.empty() && textWidth(f, fit.text, fit.emPx) <= w + 1e-9);
    const auto placed = layoutText(f, "Vox 2", em, 7, 1.0);
    CHECK(placed.size() == 5);
  }
}
} // namespace

int main() {
  test_before_loading_the_fallback_answers();
  test_missing_files_load_nothing_once();
  test_fallback_measures_and_fits();
  if (g_failed) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failed);
    return 1;
  }
  std::printf("tape font fallback tests passed\n");
  return 0;
}
