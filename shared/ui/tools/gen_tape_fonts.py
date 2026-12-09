#!/usr/bin/env python3
"""Convert the three tape fonts into vector glyph data files for the editors of the suite (shared/ui).

No plug-in ever loads a font: the glyph outlines of the printable ASCII set plus the ellipsis are written to one data file
per font (shared/ui/assets/fonts/tape_<font>.glyphs). The files are not compiled into the plug-ins: each build copies
them, with the licence texts, into the bundle's Contents/Resources, and the editors read them at run time
(fairy_ui/tape_glyph_file.h). Each file holds one font only and starts with a readable header that names the font, its
copyright and its licence, so the converted outlines stay separate data under their own licence (SIL OFL 1.1 for Zeyada,
Apache 2.0 for the others), next to the GPL-3.0 binary rather than inside it.

Fonts (all open, downloaded from https://github.com/google/fonts; sources, SHA-256 and licences in shared/ui/assets/fonts/):
  Zeyada          SIL Open Font License 1.1   ofl/zeyada/Zeyada.ttf
  Rock Salt       Apache License 2.0          apache/rocksalt/RockSalt-Regular.ttf
  Homemade Apple  Apache License 2.0          apache/homemadeapple/HomemadeApple-Regular.ttf

Dependencies: fontTools (pip install fonttools). Usage:
  gen_tape_fonts.py --zeyada Zeyada.ttf --rocksalt RockSalt-Regular.ttf --homemade HomemadeApple-Regular.ttf \
    --out-dir shared/ui/assets/fonts

File format (version 1, little endian):
  readable header   UTF-8 lines, the first "FAIRY TAPES GLYPHS 1", then "Key: value" lines (Font, Copyright, License,
                    License-File, Source, Notice), ended by one NUL byte
  body              "GLYF", u32 units per em, i32 digit height and i32 cap height (thousandths of a unit),
                    u32 glyph count, u32 stream length (int16 values),
                    per glyph: u32 code point, i16 advance, u16 0, u32 stream length of the glyph (in order: the offsets
                    follow), then the int16 stream, then u32 FNV-1a 32 of the body before it

Stream format of a glyph (int16 values, font units scaled to 1000 per em, y up): a sequence of
  0 x y            move to
  1 x y            line to
  2 cx cy x y      quadratic curve to
  3                close the contour
"""
import argparse
import struct
import sys
from collections import namedtuple
from decimal import Decimal
from pathlib import Path

from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont

EM = 1000
CODEPOINTS = list(range(32, 127)) + [0x2026]   # printable ASCII and the ellipsis (used by the truncated names)

FontMeta = namedtuple("FontMeta", "key display arg license file_name license_file source")

FONTS = [
    FontMeta("Zeyada", "Zeyada", "zeyada", "SIL Open Font License 1.1", "tape_zeyada.glyphs", "LICENSE-Zeyada-OFL.txt",
             "https://github.com/google/fonts/blob/main/ofl/zeyada/Zeyada.ttf"),
    FontMeta("RockSalt", "Rock Salt", "rocksalt", "Apache License 2.0", "tape_rocksalt.glyphs",
             "LICENSE-RockSalt-Apache-2.0.txt", "https://github.com/google/fonts/blob/main/apache/rocksalt/RockSalt-Regular.ttf"),
    FontMeta("HomemadeApple", "Homemade Apple", "homemade", "Apache License 2.0", "tape_homemade.glyphs",
             "LICENSE-HomemadeApple-Apache-2.0.txt",
             "https://github.com/google/fonts/blob/main/apache/homemadeapple/HomemadeApple-Regular.ttf"),
]

MAGIC_LINE = "FAIRY TAPES GLYPHS 1\n"
BODY_MAGIC = b"GLYF"

OP_MOVE, OP_LINE, OP_QUAD, OP_CLOSE = 0, 1, 2, 3


class StreamPen(BasePen):
    """Collects a glyph as the int16 op stream, scaled to EM units per em."""

    def __init__(self, glyph_set, scale):
        super().__init__(glyph_set)
        self.scale = scale
        self.stream = []

    def _pt(self, p):
        return [int(round(p[0] * self.scale)), int(round(p[1] * self.scale))]

    def _moveTo(self, pt):
        self.stream += [OP_MOVE] + self._pt(pt)

    def _lineTo(self, pt):
        self.stream += [OP_LINE] + self._pt(pt)

    def _qCurveToOne(self, pt1, pt2):
        self.stream += [OP_QUAD] + self._pt(pt1) + self._pt(pt2)

    def _curveToOne(self, pt1, pt2, pt3):   # cubic outlines (not in these fonts): approximate with a quadratic
        mid = ((pt1[0] + pt2[0]) / 2, (pt1[1] + pt2[1]) / 2)
        self.stream += [OP_QUAD] + self._pt(mid) + self._pt(pt3)

    def _closePath(self):
        self.stream += [OP_CLOSE]

    def _endPath(self):
        self.stream += [OP_CLOSE]


def convert_font(font):
    """-> dict with glyphs [(codepoint, advance, stream)], digit height and cap height (EM units)."""
    scale = EM / font["head"].unitsPerEm
    cmap = font.getBestCmap()
    glyph_set = font.getGlyphSet()
    glyphs = []
    for cp in CODEPOINTS:
        name = cmap.get(cp)
        if name is None:
            continue
        pen = StreamPen(glyph_set, scale)
        glyph_set[name].draw(pen)
        advance = int(round(font["hmtx"][name][0] * scale))
        glyphs.append((cp, advance, pen.stream))
    return {"glyphs": glyphs, "digit_height": digit_height(font, scale), "cap_height": measure(font, "H", scale)}


def measure(font, ch, scale):
    from fontTools.pens.boundsPen import BoundsPen
    glyph_set = font.getGlyphSet()
    name = font.getBestCmap()[ord(ch)]
    pen = BoundsPen(glyph_set)
    glyph_set[name].draw(pen)
    return 0 if pen.bounds is None else pen.bounds[3] * scale


def digit_height(font, scale):
    """Height of the digits above the baseline: the mean of the tops of 0-9 (what the editor normalises on)."""
    tops = [measure(font, d, scale) for d in "0123456789"]
    return sum(tops) / len(tops)


def milli(value):
    """Thousandths of a unit, rounded as the old generated header printed them (%.3f)."""
    return int(Decimal(f"{value:.3f}").scaleb(3))


def fnv1a32(data):
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def notice(meta):
    text = (f"These glyph outlines are a modified version of the font {meta.display} (converted to vector paths by "
            f"shared/ui/tools/gen_tape_fonts.py of Fairy Tapes). They are separate data shipped next to the plug-ins and "
            f"remain under the {meta.license}, not under the GPL-3.0 of the plug-ins; the licence text is in "
            f"{meta.license_file}.")
    if meta.key == "Zeyada":
        text += " Zeyada declares no Reserved Font Name."
    return text


def render_glyph_file(meta, data, copyright_):
    """-> bytes of the data file of one font (see the module docstring)."""
    lines = [MAGIC_LINE.rstrip("\n"), f"Font: {meta.display}", f"Copyright: {' '.join(copyright_.split())}",
             f"License: {meta.license}", f"License-File: {meta.license_file}", f"Source: {meta.source}",
             f"Notice: {notice(meta)}"]
    head = ("\n".join(lines) + "\n").encode("utf-8") + b"\0"
    glyphs = data["glyphs"]
    stream = [v for _cp, _a, st in glyphs for v in st]
    body = BODY_MAGIC + struct.pack("<IiiII", EM, milli(data["digit_height"]), milli(data["cap_height"]), len(glyphs),
                                    len(stream))
    for cp, advance, st in glyphs:
        body += struct.pack("<IhHI", cp, advance, 0, len(st))
    body += struct.pack(f"<{len(stream)}h", *stream)
    return head + body + struct.pack("<I", fnv1a32(body))


def read_glyph_file(blob):
    """Parse a data file (for the tests and for checking a file by hand); ValueError when malformed."""
    if not blob.startswith(MAGIC_LINE.encode()) or b"\0" not in blob:
        raise ValueError("not a Fairy Tapes glyph file")
    nul = blob.index(b"\0")
    fields = dict(line.split(": ", 1) for line in blob[:nul].decode("utf-8").splitlines()[1:])
    body = blob[nul + 1:]
    if len(body) < 28 or body[:4] != BODY_MAGIC:
        raise ValueError("no glyph body")
    units, digit, cap, n_glyphs, n_stream = struct.unpack_from("<IiiII", body, 4)
    if len(body) != 24 + 12 * n_glyphs + 2 * n_stream + 4:
        raise ValueError("wrong size")
    if struct.unpack_from("<I", body, len(body) - 4)[0] != fnv1a32(body[:-4]):
        raise ValueError("checksum mismatch")
    stream = list(struct.unpack_from(f"<{n_stream}h", body, 24 + 12 * n_glyphs))
    glyphs, offset = [], 0
    for i in range(n_glyphs):
        cp, advance, _zero, count = struct.unpack_from("<IhHI", body, 24 + 12 * i)
        glyphs.append((cp, advance, stream[offset:offset + count]))
        offset += count
    if offset != n_stream:
        raise ValueError("glyph lengths do not add up to the stream")
    return {"font": fields.get("Font"), "license": fields.get("License"), "copyright": fields.get("Copyright"),
            "units_per_em": units, "digit_height_milli": digit, "cap_height_milli": cap, "glyphs": glyphs}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    for meta in FONTS:
        ap.add_argument(f"--{meta.arg}", required=True, help=f"path of the {meta.display} .ttf")
    ap.add_argument("--out-dir", required=True, help="folder of the .glyphs files (shared/ui/assets/fonts)")
    args = ap.parse_args(argv)
    out = Path(args.out_dir)
    for meta in FONTS:
        font = TTFont(getattr(args, meta.arg))
        copyright_ = font["name"].getDebugName(0) or ""
        (out / meta.file_name).write_bytes(render_glyph_file(meta, convert_font(font), copyright_))
    return 0


if __name__ == "__main__":
    sys.exit(main())
