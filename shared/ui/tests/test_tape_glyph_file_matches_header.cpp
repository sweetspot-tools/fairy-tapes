/** Fairy Tapes · shared UI — one-off check while the outlines move out of the binaries: every glyph parsed from the data
 * files equals the arrays of the generated header fairy_ui/tape_glyphs.h (removed with the header). */

#include "fairy_ui/tape_glyph_file.h"
#include "fairy_ui/tape_glyphs.h"

#include <cstdio>

using namespace FairyTapes::Ui;

int main() {
  int failed = 0;
  for (std::size_t f = 0; f < 3; ++f) {
    const auto& h = tape_glyphs::kFonts[f];
    const auto font = readTapeGlyphFile(std::filesystem::path(FAIRY_UI_FONTS_DIR) / kTapeGlyphFileNames[f]);
    if (!font) { std::fprintf(stderr, "%s: file not read\n", h.name); ++failed; continue; }
    bool same = font->name == h.name && font->license == h.license && font->unitsPerEm == h.unitsPerEm &&
                font->digitHeight == h.digitHeight && font->capHeight == h.capHeight && font->glyphs.size() == h.glyphCount;
    std::size_t values = 0;
    for (std::size_t g = 0; same && g < h.glyphCount; ++g) {
      const auto& a = font->glyphs[g];
      const auto& b = h.glyphs[g];
      same = a.codepoint == b.codepoint && a.advance == b.advance && a.offset == b.offset && a.count == b.count;
      for (std::uint32_t i = 0; same && i < b.count; ++i) same = font->stream[a.offset + i] == h.stream[b.offset + i];
      values += b.count;
    }
    same = same && font->stream.size() == values;
    std::printf("%s: %zu glyphs, %zu stream values: %s\n", h.name, h.glyphCount, values, same ? "identical" : "DIFFERENT");
    if (!same) ++failed;
  }
  return failed ? 1 : 0;
}
