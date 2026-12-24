#!/usr/bin/env python3
"""Нарезка рюкзака Gemini, значка инвентаря, в PNG.

python3 -I tools/pipboy/slice_icons_6.py РЮКЗАК.jpg files/ce.dat/art/intrface

Заменяет сумку с первого листа: после slice_icons.py запускать этот файл
ещё раз. Рисунок один, зелёный на тёмном фоне. Нужны Pillow и numpy.
"""

import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slice_icons

# Место на картинке шириной 1932 (слева, сверху, справа, снизу).
BACKPACK = (256, 216, 1678, 1712)
# Ткань светлее, ремни и тени остаются тёмными: рисунок тусклее остальных
# значков, а в мелком виде ремни должны читаться.
TONES = ([0.0, 0.28, 0.42, 0.56, 0.75, 1.0], [0.0, 0.26, 0.5, 0.84, 1.0, 1.0])
# Серое уводится в зелёный остальных значков.
GREEN = np.array([0.72, 1.0, 0.66])


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    icon = slice_icons.cut_icon(sheet, np.ones(sheet.shape[:2]), BACKPACK, 1.0)
    pixels = np.asarray(icon).astype(float)
    light = pixels[..., :3].max(axis=2) / 255
    pixels[..., :3] = (np.interp(light, *TONES) * 255)[..., None] * GREEN
    Image.fromarray(pixels.astype("uint8")).save(f"{sys.argv[2]}/pip_icon_inventory.png")
    print("pip_icon_inventory.png")


if __name__ == "__main__":
    main()
