#!/usr/bin/env python3
"""Нарезка третьего листа значков Gemini (диалоги, спутник) в PNG.

python3 -I tools/pipboy/slice_icons_3.py ЗНАЧКИ-3.jpg files/ce.dat/art/intrface

Лист 4 x 2 с зелёными рисунками на тёмном экране. Места рисунков записаны
ниже. Вырезает так же, как slice_icons.py. Нужны Pillow и numpy.
"""

import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slice_icons

# Имя: место на листе шириной 2000 (слева, сверху, справа, снизу), яркость.
SHEET_WIDTH = 2000
ICONS = {
    "talk": ((112, 206, 460, 486), 1.0),
    "barter": ((594, 202, 932, 500), 1.15),
    "review": ((1080, 180, 1400, 514), 1.0),
    "party": ((1530, 214, 1898, 480), 1.55),
    "burst": ((106, 664, 464, 906), 1.4),
    "distance": ((582, 696, 942, 874), 1.35),
    "target": ((1080, 624, 1400, 944), 1.15),
    "stimpak": ((1556, 622, 1876, 948), 1.3),
}
# Кремовый лист блокнота уводится в зелёный остальных значков.
GREEN = np.array([0.72, 1.0, 0.68])


def greener(icon):
    pixels = np.asarray(icon).astype(float)
    light = pixels[..., :3] @ np.array([0.3, 0.59, 0.11])
    pixels[..., :3] = light[..., None] * GREEN
    return Image.fromarray(pixels.astype("uint8"))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    # Места заданы для своей ширины листа, а не первого.
    slice_icons.SHEET_WIDTH = SHEET_WIDTH
    keep = np.ones(sheet.shape[:2])

    icons = {name: slice_icons.cut_icon(sheet, keep, box, brightness) for name, (box, brightness) in ICONS.items()}
    icons["review"] = greener(icons["review"])
    for name, icon in icons.items():
        icon.save(f"{sys.argv[2]}/pip_icon_{name}.png")
        print(f"pip_icon_{name}.png")


if __name__ == "__main__":
    main()
