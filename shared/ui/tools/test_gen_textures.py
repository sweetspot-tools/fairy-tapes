"""Checks of the committed textures of the suite (no Chrome needed): they must match the filters of the previews."""
import io
import re
from pathlib import Path

import numpy as np
from PIL import Image

UI = Path(__file__).resolve().parent.parent


def rgba(source):
    return np.array(Image.open(source).convert("RGBA"))


def embedded(name):
    text = (UI / "include/fairy_ui/control_grain.h").read_text()
    body = re.search(name + r"\[\] = \{(.*?)\};", text, re.S).group(1)
    return rgba(io.BytesIO(bytes(int(v) for v in body.replace("\n", "").split(",") if v)))


def test_panel_grain_is_as_faint_as_the_preview():
    # 'tfine' filter: alpha = 0.07 * (diffuse - 0.5), so at most 0.035 of white
    tile = rgba(UI / "assets/panel_grain.png")
    assert tile.shape == (256, 256, 4)
    assert 0 < tile[..., 3].max() <= 10


def test_control_grains_are_embedded():
    for name in ("kCapGrainPng", "kFaceGrainPng"):
        tile = embedded(name)
        assert tile.shape == (256, 256, 4)
        assert tile[..., 3].max() > 0
    assert embedded("kFaceGrainPng")[..., 3].mean() > embedded("kCapGrainPng")[..., 3].mean()
