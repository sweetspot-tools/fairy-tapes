/**
 * Fairy Tapes shared UI — the tape fonts as vector paths. Header-only and free of VSTGUI so it is unit tested
 * (tests/test_tape_font.cpp); drawTapeText (fairy_ui/tape_draw.h) draws the layout. First written for The Stripper
 * (src/ui/tape_font.h), without its dependencies on the plug-in (preferences, model names): each plug-in maps its own font
 * preference to TapeFontId.
 *
 * The glyph outlines are not part of the binary: they are separate data files under the fonts' own licences
 * (shared/ui/assets/fonts/tape_*.glyphs, fairy_ui/tape_glyph_file.h), copied into the bundle's Contents/Resources. They are
 * read once per process by loadTapeFonts (the editor calls loadBundledTapeFonts, fairy_ui/tape_draw.h, before laying out
 * any writing). Until then, or when a file is missing or corrupt, a font has plain fallback metrics (outlines == false)
 * and drawTapeText writes with a system font, so values and tapes stay readable.
 *
 * Every handwriting font draws its digits at a different size, so each font is normalised: the digit height is brought to
 * the digit height of the standard text (Arial bold, 0.716 em) at the size the standard text would have, times 1.3 for
 * legibility. Each letter gets a small variation of position, slant and size, derived from a seed, so the writing looks
 * hand made and is the same every time.
 */

#pragma once

#include "fairy_ui/tape_glyph_file.h"
#include "fairy_ui/tape_label.h"
#include "fairy_ui/wear_rng.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace FairyTapes::Ui {

enum class TapeFontId { Zeyada, RockSalt, HomemadeApple };
inline constexpr std::size_t kTapeFontCount = 3;

constexpr double kStandardDigitHeight = 0.716;   // digit height of the standard text font, in em
constexpr double kLegibilityFactor = 1.3;

namespace detail {
// Advance (1000 units per em) of a plain bold sans serif, by character class: the fallback layout when a font file is
// missing. Only a measure: the text is then drawn with the system font, squeezed into these widths when wider.
inline std::int16_t fallbackAdvance(char32_t cp) {
  if (cp == U' ') return 278;
  if (cp == U'\u2026') return 1000;
  if (cp >= U'0' && cp <= U'9') return 556;
  if (cp == U'i' || cp == U'j' || cp == U'l' || cp == U'I' || cp == U'!' || cp == U'|' || cp == U'\'' || cp == U'.' || cp == U',' ||
      cp == U':' || cp == U';')
    return 278;
  if (cp == U'm' || cp == U'w') return 889;
  if (cp == U'M' || cp == U'W' || cp == U'@' || cp == U'%') return 889;
  if (cp >= U'A' && cp <= U'Z') return 722;
  if (cp >= U'a' && cp <= U'z') return 611;
  return 333;   // other punctuation
}

struct FallbackTapeFont {
  std::array<TapeGlyph, 96> glyphs{};
  TapeFontData data{};
  FallbackTapeFont() {
    std::size_t n = 0;
    for (char32_t cp = 32; cp < 127; ++cp) glyphs[n++] = {static_cast<std::uint32_t>(cp), fallbackAdvance(cp), 0, 0};
    glyphs[n++] = {0x2026u, fallbackAdvance(U'\u2026'), 0, 0};
    data = {"system font", "", 1000, kStandardDigitHeight * 1000.0, kStandardDigitHeight * 1000.0, glyphs.data(), n, nullptr, false};
  }
};

inline const TapeFontData& fallbackTapeFontData() {
  static const FallbackTapeFont font;
  return font.data;
}

// The fonts read from their files: written once (under the once flag), then only read; never freed before exit.
struct TapeFontStore {
  std::once_flag once;
  std::array<std::unique_ptr<TapeGlyphFont>, kTapeFontCount> fonts;
  std::array<TapeFontData, kTapeFontCount> views{};
  std::array<std::atomic<const TapeFontData*>, kTapeFontCount> ready{};
};

inline TapeFontStore& tapeFontStore() {
  static TapeFontStore store;
  return store;
}
} // namespace detail

// Returns the bytes of a font data file by its name (kTapeGlyphFileNames), nothing when it cannot be read; it must not
// return more than kMaxTapeGlyphFileBytes (larger is refused anyway).
using TapeFontFileReader = std::function<std::optional<std::vector<unsigned char>>(const char* fileName)>;

// Reads the three font files once per process: the first call does the work (other threads wait for it), every later
// call only reports. Each font stands alone: a bad file leaves that font on the fallback. Returns how many fonts have
// their outlines.
inline int loadTapeFonts(const TapeFontFileReader& read) {
  auto& store = detail::tapeFontStore();
  std::call_once(store.once, [&] {
    for (std::size_t i = 0; i < kTapeFontCount; ++i) {
      std::optional<std::vector<unsigned char>> bytes;
      try {
        if (read) bytes = read(kTapeGlyphFileNames[i]);
      } catch (...) {
        bytes.reset();
      }
      if (!bytes) continue;
      auto font = parseTapeGlyphFile(*bytes);
      if (!font) continue;
      store.fonts[i] = std::make_unique<TapeGlyphFont>(std::move(*font));
      store.views[i] = store.fonts[i]->view();
      store.ready[i].store(&store.views[i], std::memory_order_release);
    }
  });
  int n = 0;
  for (const auto& r : store.ready) n += r.load(std::memory_order_acquire) != nullptr;
  return n;
}

// The same from a folder (tests, render tools): `dir`/tape_zeyada.glyphs and so on.
inline int loadTapeFontsFromDirectory(const std::filesystem::path& dir) {
  return loadTapeFonts([dir](const char* name) { return readBoundedFile(dir / name); });
}

// The font's outlines when its file was read, otherwise the fallback metrics (outlines == false).
inline const TapeFontData& tapeFontData(TapeFontId id) {
  const auto i = static_cast<std::size_t>(id);
  if (i < kTapeFontCount)
    if (const TapeFontData* d = detail::tapeFontStore().ready[i].load(std::memory_order_acquire)) return *d;
  return detail::fallbackTapeFontData();
}

inline bool tapeFontLoaded(TapeFontId id) { return tapeFontData(id).outlines; }

inline const TapeGlyph* findGlyph(TapeFontId id, char32_t cp) {
  const TapeFontData& d = tapeFontData(id);
  for (std::size_t i = 0; i < d.glyphCount; ++i)   // 96 glyphs: a linear scan is fine
    if (d.glyphs[i].codepoint == cp) return &d.glyphs[i];
  return nullptr;
}

// UTF-8 to code points; a malformed or truncated sequence gives one replacement character (never reads past the end).
inline std::vector<char32_t> decodeUtf8(const std::string& s) {
  std::vector<char32_t> out;
  for (std::size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    int len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
    if (len == 0 || i + static_cast<std::size_t>(len) > s.size()) {
      out.push_back(U'?');
      ++i;
      continue;
    }
    char32_t cp = len == 1 ? c : static_cast<char32_t>(c & (0xFF >> (len + 1)));
    bool ok = true;
    for (int k = 1; k < len; ++k) {
      const unsigned char cc = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
      if ((cc & 0xC0) != 0x80) { ok = false; break; }
      cp = (cp << 6) | (cc & 0x3F);
    }
    if (!ok) {
      out.push_back(U'?');
      ++i;
      continue;
    }
    out.push_back(cp);
    i += static_cast<std::size_t>(len);
  }
  return out;
}

// Font size (em, px) at which the digits are `digitHeightPx` tall.
inline double fontSizeForDigitHeight(TapeFontId id, double digitHeightPx) { return digitHeightPx * 1000.0 / tapeFontData(id).digitHeight; }

// Font size for text that would be `standardSizePx` in the standard font: same digit height, times 1.3.
inline double normalizedFontSize(TapeFontId id, double standardSizePx) {
  return fontSizeForDigitHeight(id, kStandardDigitHeight * standardSizePx * kLegibilityFactor);
}

inline const TapeGlyph* glyphOrFallback(TapeFontId id, char32_t cp) {
  const TapeGlyph* g = findGlyph(id, cp);
  return g ? g : findGlyph(id, U' ');   // an unknown character leaves a blank
}

inline double textWidth(TapeFontId id, const std::string& utf8, double emPx) {
  double w = 0;
  for (char32_t cp : decodeUtf8(utf8)) w += glyphOrFallback(id, cp)->advance / 1000.0 * emPx;
  return w;
}

struct PlacedGlyph {
  const TapeGlyph* glyph;
  double x;          // pen position, px from the start of the text
  double y;          // offset from the baseline, px (positive = down)
  double angleDeg;   // slant of this letter, degrees (positive = clockwise)
  double scale;      // size factor of this letter
};

// Lays the text out on a baseline. `variation` 0 = a straight line, 1 = the normal hand-made variation.
inline std::vector<PlacedGlyph> layoutText(TapeFontId id, const std::string& utf8, double emPx, std::uint32_t seed, double variation) {
  std::vector<PlacedGlyph> out;
  WearRng R(seed);
  double pen = 0;
  for (char32_t cp : decodeUtf8(utf8)) {
    const TapeGlyph* g = glyphOrFallback(id, cp);
    PlacedGlyph p{g, pen, 0.0, 0.0, 1.0};
    if (variation > 0) {
      p.y = R.range(-0.05, 0.05) * emPx * variation;
      p.angleDeg = R.range(-4.0, 4.0) * variation;
      p.scale = 1.0 + R.range(-0.06, 0.06) * variation;
      pen += R.range(-0.015, 0.015) * emPx * variation;   // a little jitter in the spacing
    }
    p.x = pen;
    out.push_back(p);
    pen += g->advance / 1000.0 * emPx;
  }
  return out;
}

// `text` cut at the end until `measure` says it fits in `maxWidth`, ending with an ellipsis (never in the middle of a
// UTF-8 sequence, no blank or separator before the ellipsis); empty if not even the ellipsis fits. From The Stripper's
// ui/model_source.h.
inline std::string truncateToWidth(const std::string& text, double maxWidth,
                                   const std::function<double(const std::string&)>& measure) {
  if (text.empty() || measure(text) <= maxWidth) return text;
  static const std::string kEllipsis = "\xE2\x80\xA6";
  std::size_t end = text.size();
  while (end > 0) {
    // step back to the start of the previous UTF-8 character
    do {
      --end;
    } while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80);
    std::string head = text.substr(0, end);
    while (!head.empty() && (head.back() == ' ' || head.back() == '_' || head.back() == '-' || head.back() == '.'))
      head.pop_back();
    const std::string candidate = head + kEllipsis;
    if (measure(candidate) <= maxWidth) return candidate;
  }
  return {};
}

// The text cut by its measured width, ending with an ellipsis (never by character count, never in the middle of a UTF-8 sequence).
inline std::string fitTapeText(TapeFontId id, const std::string& utf8, double emPx, double maxWidthPx) {
  return truncateToWidth(utf8, maxWidthPx, [&](const std::string& s) { return textWidth(id, s, emPx); });
}

struct FittedTapeText {
  std::string text;   // what to draw (possibly cut, ending with an ellipsis); empty = nothing
  double emPx = 0;    // the font size to draw it at
};

// One line of writing on a tape `maxWidth` wide: the nominal size `emPx`, shrunk to fit (fitScale, down to `minScale`),
// then cut by its measured width. The result never measures more than `maxWidth` (textWidth at the returned size).
inline FittedTapeText fitTapeLine(TapeFontId id, const std::string& utf8, double emPx, double maxWidth, double minScale = 0.7) {
  if (utf8.empty() || !std::isfinite(emPx) || emPx <= 0.0 || !std::isfinite(maxWidth) || maxWidth <= 0.0) return {};
  const double natural = textWidth(id, utf8, emPx);
  const double scale = std::max(std::clamp(minScale, 0.0, 1.0), fitScale(natural, maxWidth));
  FittedTapeText out;
  out.emPx = emPx * scale;
  out.text = fitTapeText(id, utf8, out.emPx, maxWidth);
  return out;
}

} // namespace FairyTapes::Ui
