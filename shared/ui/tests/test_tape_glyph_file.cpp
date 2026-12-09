/** Fairy Tapes · shared UI — the tape font data files (fairy_ui/tape_glyph_file.h): the committed files parse and hold the
 * same outlines as before they left the binaries; a missing, truncated or corrupt file is refused without a crash.
 * Build target: fairy_ui_tape_glyph_file_tests (FAIRY_UI_FONTS_DIR = shared/ui/assets/fonts/). */

#include "fairy_ui/tape_glyph_file.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace FairyTapes::Ui;

namespace {
int g_failed = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "  FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #expr); ++g_failed; } } while (0)

std::filesystem::path fontsDir() { return FAIRY_UI_FONTS_DIR; }

std::vector<unsigned char> bytesOf(int font) {
  auto b = readBoundedFile(fontsDir() / kTapeGlyphFileNames[static_cast<std::size_t>(font)]);
  return b ? *b : std::vector<unsigned char>{};
}

// FNV-1a over the glyph table (code point, advance, length) and the stream: the outlines as one number.
std::uint32_t fingerprint(const TapeFontData& d) {
  std::vector<unsigned char> bytes;
  auto put = [&](std::uint32_t v, int n) { for (int k = 0; k < n; ++k) bytes.push_back(static_cast<unsigned char>(v >> (8 * k))); };
  for (std::size_t g = 0; g < d.glyphCount; ++g) {
    put(d.glyphs[g].codepoint, 4);
    put(static_cast<std::uint16_t>(d.glyphs[g].advance), 2);
    put(d.glyphs[g].offset, 4);
    put(d.glyphs[g].count, 4);
  }
  std::size_t total = 0;
  for (std::size_t g = 0; g < d.glyphCount; ++g) total += d.glyphs[g].count;
  for (std::size_t i = 0; i < total; ++i) put(static_cast<std::uint16_t>(d.stream[i]), 2);
  return tapeGlyphChecksum(bytes.data(), bytes.size());
}

// Recorded from the arrays of the generated header fairy_ui/tape_glyphs.h before the outlines moved to the data files
// (the parsed files were compared with those arrays glyph by glyph): the files must keep drawing the same letters.
struct Expected {
  const char* name;
  const char* license;
  double digitHeight, capHeight;
  std::size_t glyphs, stream;
  std::uint32_t fingerprint;
};
const Expected kExpected[3] = {
    {"Zeyada", "SIL Open Font License 1.1", 619.824, 638.672, 96, 30281, 0xef0fe924u},
    {"Rock Salt", "Apache License 2.0", 965.055, 1041.016, 96, 71532, 0x2e0e1c54u},
    {"Homemade Apple", "Apache License 2.0", 675.185, 982.422, 96, 76322, 0xc4010ddbu},
};

void test_committed_files_hold_the_outlines() {
  for (int f = 0; f < 3; ++f) {
    const auto font = parseTapeGlyphFile(bytesOf(f));
    CHECK(font.has_value());
    if (!font) continue;
    const Expected& e = kExpected[f];
    CHECK(font->name == e.name && font->license == e.license);
    CHECK(!font->copyright.empty() && font->copyright.find("Copyright") == 0);
    CHECK(font->unitsPerEm == 1000 && font->digitHeight == e.digitHeight && font->capHeight == e.capHeight);
    CHECK(font->glyphs.size() == e.glyphs && font->stream.size() == e.stream);
    CHECK(fingerprint(font->view()) == e.fingerprint);
    if (fingerprint(font->view()) != e.fingerprint)
      std::fprintf(stderr, "  %s: %zu glyphs, %zu values, fingerprint 0x%08x\n", e.name, font->glyphs.size(), font->stream.size(),
                   fingerprint(font->view()));
  }
}

void test_missing_file_gives_nothing() {
  CHECK(!readTapeGlyphFile(fontsDir() / "no_such_font.glyphs").has_value());
  CHECK(!readBoundedFile(fontsDir() / kTapeGlyphFileNames[0], 100).has_value());   // larger than the limit: not read
  CHECK(!parseTapeGlyphFile(nullptr, 0).has_value());
  CHECK(!parseTapeGlyphFile(std::vector<unsigned char>{}).has_value());
}

void test_truncated_files_are_refused() {
  const auto full = bytesOf(0);
  CHECK(full.size() > 1000);
  for (std::size_t n = 0; n < full.size(); n += (n < 2048 ? 1 : 97)) {   // every cut in the header, a stride after
    const std::vector<unsigned char> cut(full.begin(), full.begin() + static_cast<std::ptrdiff_t>(n));
    CHECK(!parseTapeGlyphFile(cut).has_value());
  }
  std::vector<unsigned char> longer = full;
  longer.push_back(0);
  CHECK(!parseTapeGlyphFile(longer).has_value());
}

void test_corrupt_bytes_are_refused() {
  const auto full = bytesOf(1);
  for (std::size_t i = 0; i < full.size(); i += 61) {
    if (full[i] == '\n') continue;   // a changed header line may still read (it carries no glyph data)
    std::vector<unsigned char> bad = full;
    bad[i] ^= 0x5A;
    const auto font = parseTapeGlyphFile(bad);
    // the body is covered by the checksum; a header byte may only change the readable text, never the outlines
    if (font) CHECK(fingerprint(font->view()) == kExpected[1].fingerprint);
  }
}

std::size_t bodyStart(const std::vector<unsigned char>& b) {
  for (std::size_t i = 0; i < b.size(); ++i)
    if (b[i] == 0) return i + 1;
  return b.size();
}

void put32(std::vector<unsigned char>& b, std::size_t at, std::uint32_t v) {
  for (int k = 0; k < 4; ++k) b[at + static_cast<std::size_t>(k)] = static_cast<unsigned char>(v >> (8 * k));
}

void reseal(std::vector<unsigned char>& b) {   // a valid checksum on purpose: the structural checks must refuse the file
  const std::size_t body = bodyStart(b);
  put32(b, b.size() - 4, tapeGlyphChecksum(b.data() + body, b.size() - 4 - body));
}

void test_forged_counts_and_streams_are_refused() {
  const auto full = bytesOf(2);
  const std::size_t body = bodyStart(full);
  {   // huge glyph count with a matching checksum: refused before any allocation
    auto b = full;
    put32(b, body + 16, 0xFFFFFFFFu);
    reseal(b);
    CHECK(!parseTapeGlyphFile(b).has_value());
  }
  {   // huge stream length
    auto b = full;
    put32(b, body + 20, 0x7FFFFFFFu);
    reseal(b);
    CHECK(!parseTapeGlyphFile(b).has_value());
  }
  {   // a glyph claiming more values than the stream has
    auto b = full;
    put32(b, body + 24 + 8, 0x00FFFFFFu);
    reseal(b);
    CHECK(!parseTapeGlyphFile(b).has_value());
  }
  {   // an unknown drawing op in the first glyph with outlines (the '!')
    auto b = full;
    const std::size_t glyphs = b[body + 16] | b[body + 17] << 8;
    const std::size_t stream = body + 24 + 12 * glyphs;
    b[stream] = 9;
    b[stream + 1] = 0;
    reseal(b);
    CHECK(!parseTapeGlyphFile(b).has_value());
  }
  {   // zero units per em and a negative digit height
    auto b = full;
    put32(b, body + 4, 0);
    reseal(b);
    CHECK(!parseTapeGlyphFile(b).has_value());
    b = full;
    put32(b, body + 8, static_cast<std::uint32_t>(-5));
    reseal(b);
    CHECK(!parseTapeGlyphFile(b).has_value());
  }
  {   // the same data under another magic line
    auto b = full;
    b[0] = 'X';
    CHECK(!parseTapeGlyphFile(b).has_value());
  }
}

void test_stream_check() {
  const std::int16_t ok[] = {0, 1, 2, 1, 3, 4, 2, 5, 6, 7, 8, 3};
  CHECK(detail::streamIsWellFormed(ok, 12));
  CHECK(detail::streamIsWellFormed(ok, 0));
  CHECK(!detail::streamIsWellFormed(ok, 11));                       // not closed
  CHECK(!detail::streamIsWellFormed(ok, 5));                        // a line cut in its arguments
  const std::int16_t lineFirst[] = {1, 0, 0, 3};
  CHECK(!detail::streamIsWellFormed(lineFirst, 4));                 // drawing before a move
  const std::int16_t closeTwice[] = {0, 0, 0, 3, 3};
  CHECK(!detail::streamIsWellFormed(closeTwice, 5));
}
} // namespace

int main() {
  test_committed_files_hold_the_outlines();
  test_missing_file_gives_nothing();
  test_truncated_files_are_refused();
  test_corrupt_bytes_are_refused();
  test_forged_counts_and_streams_are_refused();
  test_stream_check();
  if (g_failed) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failed);
    return 1;
  }
  std::printf("tape glyph file tests passed\n");
  return 0;
}
