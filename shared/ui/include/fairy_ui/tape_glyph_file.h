/**
 * Fairy Tapes shared UI — the data files of the tape fonts (tape_<font>.glyphs, written by shared/ui/tools/gen_tape_fonts.py).
 * Header-only and free of VSTGUI so it is unit tested (tests/test_tape_glyph_file.cpp).
 *
 * The glyph outlines are not compiled into the plug-ins: each font is a separate data file, under its own licence (SIL
 * OFL 1.1 for Zeyada, Apache 2.0 for Rock Salt and Homemade Apple), copied with the licence texts into the bundle's
 * Contents/Resources and read when the editor opens (fairy_ui/tape_font.h keeps them, fairy_ui/tape_draw.h finds them).
 *
 * Format (version 1, little endian): a readable UTF-8 header ("FAIRY TAPES GLYPHS 1", then "Key: value" lines with the
 * font, its copyright and licence) ended by a NUL byte; then "GLYF", u32 units per em, i32 digit and cap height in
 * thousandths of a unit, u32 glyph count, u32 stream length; per glyph u32 code point, i16 advance, u16 0, u32 stream
 * length; the int16 stream; u32 FNV-1a 32 of the body. Parsing is bounded: a missing, truncated or corrupt file gives
 * nothing (never a crash, never a large allocation), and every glyph stream is checked so drawing cannot run past it.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace FairyTapes::Ui {

struct TapeGlyph {
  std::uint32_t codepoint;
  std::int16_t advance;
  std::uint32_t offset;   // into the font's stream
  std::uint32_t count;    // number of int16 values
};

// A font as the drawing code sees it (pointers into a TapeGlyphFont, or into the built-in fallback metrics).
struct TapeFontData {
  const char* name;
  const char* license;
  int unitsPerEm;
  double digitHeight;   // mean height of the digits 0-9 above the baseline, in units
  double capHeight;
  const TapeGlyph* glyphs;
  std::size_t glyphCount;
  const std::int16_t* stream;
  bool outlines = true;   // false: metrics only (the file was not found), drawn with a plain system font
};

// One font read from its data file; owns its storage.
struct TapeGlyphFont {
  std::string name, license, copyright;
  int unitsPerEm = 0;
  double digitHeight = 0, capHeight = 0;
  std::vector<TapeGlyph> glyphs;
  std::vector<std::int16_t> stream;

  TapeFontData view() const {
    return {name.c_str(), license.c_str(), unitsPerEm, digitHeight, capHeight, glyphs.data(), glyphs.size(), stream.data(), true};
  }
};

inline constexpr std::size_t kMaxTapeGlyphFileBytes = std::size_t{4} << 20;   // the real files are about 60-150 KiB
inline constexpr std::size_t kMaxTapeGlyphHeaderBytes = 8192;
inline constexpr std::uint32_t kMaxTapeGlyphs = 4096;
inline constexpr std::string_view kTapeGlyphMagicLine = "FAIRY TAPES GLYPHS 1\n";

// In the order of TapeFontId (Zeyada, Rock Salt, Homemade Apple).
inline constexpr std::array<const char*, 3> kTapeGlyphFileNames = {"tape_zeyada.glyphs", "tape_rocksalt.glyphs",
                                                                     "tape_homemade.glyphs"};

inline std::uint32_t tapeGlyphChecksum(const unsigned char* data, std::size_t size) {
  std::uint32_t h = 0x811C9DC5u;   // FNV-1a 32
  for (std::size_t i = 0; i < size; ++i) h = (h ^ data[i]) * 0x01000193u;
  return h;
}

namespace detail {
inline std::uint32_t le32(const unsigned char* p) {
  return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 | static_cast<std::uint32_t>(p[2]) << 16 |
         static_cast<std::uint32_t>(p[3]) << 24;
}
inline std::int16_t le16s(const unsigned char* p) {
  return static_cast<std::int16_t>(static_cast<std::uint16_t>(p[0] | p[1] << 8));
}

// The value of "Key: value" in the readable header, empty when absent.
inline std::string headerField(std::string_view header, std::string_view key) {
  std::size_t pos = 0;
  while (pos < header.size()) {
    std::size_t end = header.find('\n', pos);
    if (end == std::string_view::npos) end = header.size();
    const std::string_view line = header.substr(pos, end - pos);
    if (line.size() > key.size() + 2 && line.substr(0, key.size()) == key && line.substr(key.size(), 2) == ": ")
      return std::string(line.substr(key.size() + 2));
    pos = end + 1;
  }
  return {};
}

// A glyph stream as drawTapeText reads it: known ops with their arguments, contours opened by a move and closed.
inline bool streamIsWellFormed(const std::int16_t* s, std::size_t count) {
  std::size_t i = 0;
  bool open = false;
  while (i < count) {
    const int op = s[i++];
    const std::size_t args = op == 0 || op == 1 ? 2 : op == 2 ? 4 : op == 3 ? 0 : 99;
    if (args == 99 || count - i < args) return false;
    if ((op == 1 || op == 2 || op == 3) && !open) return false;
    open = op != 3;
    i += args;
  }
  return !open;
}
} // namespace detail

inline std::optional<TapeGlyphFont> parseTapeGlyphFile(const unsigned char* data, std::size_t size) {
  using detail::le32;
  if (data == nullptr || size > kMaxTapeGlyphFileBytes || size < kTapeGlyphMagicLine.size() ||
      std::memcmp(data, kTapeGlyphMagicLine.data(), kTapeGlyphMagicLine.size()) != 0)
    return std::nullopt;
  const void* nulPos = std::memchr(data, 0, size < kMaxTapeGlyphHeaderBytes ? size : kMaxTapeGlyphHeaderBytes);
  if (nulPos == nullptr) return std::nullopt;
  const std::size_t headerSize = static_cast<std::size_t>(static_cast<const unsigned char*>(nulPos) - data);
  const unsigned char* body = data + headerSize + 1;
  const std::size_t bodySize = size - headerSize - 1;
  constexpr std::size_t kFixed = 24, kPerGlyph = 12, kChecksum = 4;
  if (bodySize < kFixed + kChecksum || std::memcmp(body, "GLYF", 4) != 0) return std::nullopt;
  const std::uint32_t units = le32(body + 4), glyphCount = le32(body + 16), streamCount = le32(body + 20);
  const auto digitMilli = static_cast<std::int32_t>(le32(body + 8)), capMilli = static_cast<std::int32_t>(le32(body + 12));
  // the counts are checked against the size before anything is allocated (64-bit arithmetic: no overflow)
  if (glyphCount == 0 || glyphCount > kMaxTapeGlyphs ||
      static_cast<std::uint64_t>(bodySize) != kFixed + std::uint64_t{kPerGlyph} * glyphCount + std::uint64_t{2} * streamCount + kChecksum)
    return std::nullopt;
  if (le32(body + bodySize - kChecksum) != tapeGlyphChecksum(body, bodySize - kChecksum)) return std::nullopt;
  if (units < 16 || units > 16384 || digitMilli <= 0 || capMilli <= 0) return std::nullopt;

  TapeGlyphFont font;
  const std::string_view header(reinterpret_cast<const char*>(data), headerSize);
  font.name = detail::headerField(header, "Font");
  font.license = detail::headerField(header, "License");
  font.copyright = detail::headerField(header, "Copyright");
  if (font.name.empty() || font.license.empty()) return std::nullopt;
  font.unitsPerEm = static_cast<int>(units);
  font.digitHeight = digitMilli / 1000.0;
  font.capHeight = capMilli / 1000.0;
  const unsigned char* table = body + kFixed;
  const unsigned char* values = table + std::size_t{kPerGlyph} * glyphCount;
  font.stream.resize(streamCount);
  for (std::uint32_t i = 0; i < streamCount; ++i) font.stream[i] = detail::le16s(values + 2 * std::size_t{i});
  font.glyphs.reserve(glyphCount);
  std::uint64_t offset = 0;
  for (std::uint32_t g = 0; g < glyphCount; ++g) {
    const unsigned char* r = table + std::size_t{kPerGlyph} * g;
    const std::uint32_t cp = le32(r), count = le32(r + 8);
    const std::int16_t advance = detail::le16s(r + 4);
    if (cp > 0x10FFFF || advance < 0 || offset + count > streamCount) return std::nullopt;
    if (!detail::streamIsWellFormed(font.stream.data() + offset, count)) return std::nullopt;
    font.glyphs.push_back({cp, advance, static_cast<std::uint32_t>(offset), count});
    offset += count;
  }
  if (offset != streamCount) return std::nullopt;
  return font;
}

inline std::optional<TapeGlyphFont> parseTapeGlyphFile(const std::vector<unsigned char>& bytes) {
  return parseTapeGlyphFile(bytes.data(), bytes.size());
}

// The bytes of a file, at most `limit` (nothing when missing, unreadable or larger).
inline std::optional<std::vector<unsigned char>> readBoundedFile(const std::filesystem::path& path,
                                                                 std::size_t limit = kMaxTapeGlyphFileBytes) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::vector<unsigned char> out;
  char buf[16384];
  while (in) {
    in.read(buf, sizeof buf);
    const auto got = static_cast<std::size_t>(in.gcount());
    if (out.size() + got > limit) return std::nullopt;
    out.insert(out.end(), buf, buf + got);
  }
  if (in.bad()) return std::nullopt;
  return out;
}

inline std::optional<TapeGlyphFont> readTapeGlyphFile(const std::filesystem::path& path) {
  const auto bytes = readBoundedFile(path);
  return bytes ? parseTapeGlyphFile(*bytes) : std::nullopt;
}

} // namespace FairyTapes::Ui
