import struct
import sys
from pathlib import Path

import pytest
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import gen_tape_fonts as g  # noqa: E402


def tiny_font(upem=2048):
    """A font with .notdef, space and the characters 0-9 and H, each a square plus (for H) a quadratic bump."""
    names = [".notdef", "space"] + [f"uni{ord(c):04X}" for c in "0123456789H"]
    fb = FontBuilder(upem, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({32: "space", **{ord(c): f"uni{ord(c):04X}" for c in "0123456789H"}})
    glyphs = {}
    for n in names:
        pen = TTGlyphPen(None)
        if n not in (".notdef", "space"):
            top = 1400 if n != "uni0048" else 1500
            pen.moveTo((0, 0))
            pen.lineTo((0, top))
            pen.qCurveTo((500, top + 200), (1000, top))
            pen.lineTo((1000, 0))
            pen.closePath()
        glyphs[n] = pen.glyph()
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (1100 if n != "space" else 600, 0) for n in names})
    fb.setupHorizontalHeader(ascent=1600, descent=-400)
    fb.setupNameTable({"familyName": "Tiny", "styleName": "Regular"})
    fb.setupOS2()
    fb.setupPost()
    return fb.font


def test_stream_encoding_and_scaling():
    data = g.convert_font(tiny_font())
    by_cp = {cp: (adv, stream) for cp, adv, stream in data["glyphs"]}
    adv, stream = by_cp[ord("0")]
    assert adv == round(1100 * 1000 / 2048)                    # advance scaled to 1000 units per em
    assert stream[:3] == [g.OP_MOVE, 0, 0]                    # move to the origin
    assert g.OP_LINE in stream and g.OP_QUAD in stream
    assert stream[-1] == g.OP_CLOSE
    q = stream.index(g.OP_QUAD)
    assert len(stream[q:q + 5]) == 5                          # a quadratic has op + 4 coordinates
    assert max(stream[1::1]) < 32767                          # fits int16


def test_metrics_in_em_units():
    data = g.convert_font(tiny_font())
    # the bump of the quadratic (control at top + 200) peaks at top + 100
    assert data["digit_height"] == pytest.approx(1500 * 1000 / 2048, abs=1.0)
    assert data["cap_height"] == pytest.approx(1600 * 1000 / 2048, abs=1.0)


def test_missing_codepoints_are_skipped():
    data = g.convert_font(tiny_font())
    cps = {cp for cp, _a, _s in data["glyphs"]}
    assert ord("0") in cps and ord(" ") in cps
    assert ord("A") not in cps                                # not in the tiny font: skipped, no crash


def meta(key):
    return next(m for m in g.FONTS if m.key == key)


def converted_tiny():
    return g.convert_font(tiny_font())


def test_glyph_file_is_deterministic_and_round_trips():
    data = converted_tiny()
    for m in g.FONTS:
        a = g.render_glyph_file(m, data, "Copyright (c) 2010 Somebody")
        assert a == g.render_glyph_file(m, data, "Copyright (c) 2010 Somebody")   # byte for byte
        back = g.read_glyph_file(a)
        assert back["font"] == m.display and back["license"] == m.license
        assert back["units_per_em"] == g.EM
        assert back["digit_height_milli"] == int(round(data["digit_height"] * 1000))
        assert back["cap_height_milli"] == int(round(data["cap_height"] * 1000))
        assert back["glyphs"] == data["glyphs"]                                  # every advance and stream value


def test_glyph_file_layout():
    data = converted_tiny()
    blob = g.render_glyph_file(meta("Zeyada"), data, "Copyright (c) 2010 Somebody")
    assert blob.startswith(g.MAGIC_LINE.encode())
    nul = blob.index(b"\0")
    body = blob[nul + 1:]
    assert body[:4] == g.BODY_MAGIC
    units, digit, cap, n_glyphs, n_stream = struct.unpack_from("<IiiII", body, 4)
    assert units == g.EM and n_glyphs == len(data["glyphs"])
    assert n_stream == sum(len(s) for _cp, _a, s in data["glyphs"])
    assert len(body) == 4 + 20 + 12 * n_glyphs + 2 * n_stream + 4               # nothing else after the checksum
    assert struct.unpack_from("<I", body, len(body) - 4)[0] == g.fnv1a32(body[:-4])


def test_corrupt_glyph_files_are_refused():
    blob = g.render_glyph_file(meta("Zeyada"), converted_tiny(), "Copyright (c) 2010 Somebody")
    with pytest.raises(ValueError):
        g.read_glyph_file(blob[:-1])                                             # truncated
    flipped = bytearray(blob)
    flipped[-10] ^= 0x40
    with pytest.raises(ValueError):
        g.read_glyph_file(bytes(flipped))                                        # checksum
    with pytest.raises(ValueError):
        g.read_glyph_file(b"not a glyph file")


def preamble(blob):
    return blob[:blob.index(b"\0")].decode("utf-8")


def test_each_file_carries_one_font_with_its_copyright_and_licence():
    data = converted_tiny()
    for m in g.FONTS:
        text = preamble(g.render_glyph_file(m, data, "Copyright (c) 2010 Somebody"))
        assert f"Font: {m.display}\n" in text
        assert "Copyright: Copyright (c) 2010 Somebody\n" in text
        assert f"License: {m.license}\n" in text and f"License-File: {m.license_file}\n" in text
        assert "GPL" in text and "modified version" in text                    # a converted font, not relicensed
        others = [o.display for o in g.FONTS if o.key != m.key]
        assert not any(o in text for o in others)                                # one font per file
    zeyada = preamble(g.render_glyph_file(meta("Zeyada"), data, "c"))
    assert "SIL Open Font License 1.1" in zeyada and "declares no Reserved Font Name" in zeyada


def test_file_names_and_licence_files():
    assert [m.file_name for m in g.FONTS] == ["tape_zeyada.glyphs", "tape_rocksalt.glyphs", "tape_homemade.glyphs"]
    for m in g.FONTS:
        assert (TOOLS.parent / "assets" / "fonts" / m.license_file).is_file()


def test_main_writes_the_three_files(tmp_path, monkeypatch):
    ttf = tmp_path / "tiny.ttf"
    tiny_font().save(str(ttf))
    assert g.main(["--zeyada", str(ttf), "--rocksalt", str(ttf), "--homemade", str(ttf), "--out-dir", str(tmp_path)]) == 0
    for m in g.FONTS:
        blob = (tmp_path / m.file_name).read_bytes()
        assert g.read_glyph_file(blob)["font"] == m.display


def test_committed_files_are_valid():
    # the files shipped in the bundles: well formed, the full character set, one font each
    for m in g.FONTS:
        back = g.read_glyph_file((TOOLS.parent / "assets" / "fonts" / m.file_name).read_bytes())
        assert back["font"] == m.display
        assert [cp for cp, _a, _s in back["glyphs"]] == g.CODEPOINTS


def test_every_printable_ascii_glyph_is_converted():
    # a font with every printable ASCII character: all of them end up in the table, in order
    names = [".notdef"] + [f"uni{cp:04X}" for cp in range(32, 127)]
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({cp: f"uni{cp:04X}" for cp in range(32, 127)})
    glyphs = {}
    for n in names:
        pen = TTGlyphPen(None)
        if n not in (".notdef", "uni0020"):
            pen.moveTo((0, 0))
            pen.lineTo((0, 700))
            pen.lineTo((500, 700))
            pen.closePath()
        glyphs[n] = pen.glyph()
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (600, 0) for n in names})
    fb.setupHorizontalHeader(ascent=800, descent=-200)
    fb.setupNameTable({"familyName": "Full", "styleName": "Regular"})
    fb.setupOS2()
    fb.setupPost()
    data = g.convert_font(fb.font)
    assert [cp for cp, _a, _s in data["glyphs"]] == list(range(32, 127))


def test_cubic_outlines_are_approximated():
    from fontTools.pens.recordingPen import RecordingPen  # noqa: F401  (only to be sure fontTools is complete)
    pen = g.StreamPen(None, 1.0)
    pen._moveTo((0, 0))
    pen._curveToOne((0, 10), (10, 10), (10, 0))
    pen._closePath()
    assert pen.stream[3] == g.OP_QUAD and pen.stream[-1] == g.OP_CLOSE
