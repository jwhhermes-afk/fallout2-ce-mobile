#!/usr/bin/env python3
"""Нарезка значков Gemini для кругового меню действий в PNG.

python3 -I tools/pipboy/slice_icons_5.py ГЛАЗ.jpg files/ce.dat/art/intrface

Каждый рисунок на отдельной картинке, зелёный на тёмном фоне. Вырезает так же,
как slice_icons.py. Нужны Pillow и numpy.
"""

import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slice_icons

# Место на картинке шириной 1932 (слева, сверху, справа, снизу).
LOOK = (238, 522, 1696, 1436)
# Средние тона светлее: веки на листе тусклее остальных значков.
GAMMA = 0.7
# Серое уводится в зелёный остальных значков.
GREEN = np.array([0.78, 1.0, 0.72])


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    icon = slice_icons.cut_icon(sheet, np.ones(sheet.shape[:2]), LOOK, 1.0)
    pixels = np.asarray(icon).astype(float)
    light = pixels[..., :3].max(axis=2) / 255
    pixels[..., :3] = (light ** GAMMA * 255)[..., None] * GREEN
    Image.fromarray(pixels.astype("uint8")).save(f"{sys.argv[2]}/pip_icon_look.png")
    print("pip_icon_look.png")


if __name__ == "__main__":
    main()
