# Tape fonts: sources and licenses (shared by the suite)

The editors draw the handwriting of the tape (tape pieces, model names, optional values) from **vector glyph paths**:
the outlines of the printable ASCII characters and the ellipsis, converted from the three fonts by
`shared/ui/tools/gen_tape_fonts.py`. No font is installed or registered on any platform.

The outlines are **not compiled into the plug-ins**. Each font is a separate data file in this folder, holding that font
only:

| File | Font | License |
|---|---|---|
| `tape_zeyada.glyphs` | Zeyada | SIL Open Font License 1.1 |
| `tape_rocksalt.glyphs` | Rock Salt | Apache License 2.0 |
| `tape_homemade.glyphs` | Homemade Apple | Apache License 2.0 |

Each file starts with a readable header (font name, the copyright notice of the font, its license, the name of the
license text, the source and a note that the outlines are a modified version of the font, converted to vector paths),
followed by the glyph data (format in the generator's docstring and in `fairy_ui/tape_glyph_file.h`). Every build copies
the three files and the three license texts below into the bundle's `Contents/Resources`
(`shared/ui/cmake/FairyUiTapeFonts.cmake`), and the release zips refuse a bundle without them
(`tools/release/release.py`). The editor reads the files when it opens; if one is missing or damaged, that font's text is
written with the plain system font instead. CTests check, for every plug-in, that the bundle holds the files and that the
module holds none of the outlines.

The intent is that the converted outlines stay data distributed next to the GPL-3.0 plug-ins, each under its own
license (for Zeyada: a Modified Version of the Font Software under the OFL 1.1, with its copyright notice and license
text), rather than code merged into the GPL-3.0 binary. This is our reading of the license texts, not legal advice; it
has not been checked with a lawyer.

First prepared for The Stripper (2026-10-14); the outlines in the data files are identical, glyph by glyph, to those of the
former generated header `shared/ui/include/fairy_ui/tape_glyphs.h` (checked when the header was removed, 2026-12-10).

| Font | License | Source | License text |
|---|---|---|---|
| Zeyada (Kimberly Geswein) | SIL Open Font License 1.1 | https://github.com/google/fonts/blob/main/ofl/zeyada/Zeyada.ttf | `LICENSE-Zeyada-OFL.txt` |
| Rock Salt (Font Diner / Sideshow) | Apache License 2.0 | https://github.com/google/fonts/blob/main/apache/rocksalt/RockSalt-Regular.ttf | `LICENSE-RockSalt-Apache-2.0.txt` |
| Homemade Apple (Font Diner) | Apache License 2.0 | https://github.com/google/fonts/blob/main/apache/homemadeapple/HomemadeApple-Regular.ttf | `LICENSE-HomemadeApple-Apache-2.0.txt` |

Downloaded again on 2026-10-21 and on 2026-12-10 (raw URLs `https://github.com/google/fonts/raw/main/...`); SHA-256 of
the source files, identical to the ones used for The Stripper on 2026-10-14:

```
09f23d0d78b6e166ddb8480793bb550ab4c2aaf6602eda47a394fee93d2a9667  Zeyada.ttf
c5421d1ced1949488f29d11b75b7ef967abe2d870f816246bf18fdc0f3e29c96  RockSalt-Regular.ttf
dd1baaca3cde1b1f8415aed3b0aea6808655c9d9ca5a99c7282d9accc16c1a58  HomemadeApple-Regular.ttf
```

Regenerate (fontTools needed; the output is deterministic, byte for byte):

```bash
python3 shared/ui/tools/gen_tape_fonts.py --zeyada Zeyada.ttf --rocksalt RockSalt-Regular.ttf \
  --homemade HomemadeApple-Regular.ttf --out-dir shared/ui/assets/fonts
python3 -m pytest shared/ui/tools/test_gen_tape_fonts.py
```

`fairy_ui_tape_glyph_file_tests` keeps a fingerprint of each font's outlines: a regeneration that changes the letters
fails it on purpose.

The fonts must also be named in each plug-in's Credits (back panel), and the copyright notices kept (they are in the
data files and in the license texts shipped beside them). Recheck these terms before each release, together with the
other components.
