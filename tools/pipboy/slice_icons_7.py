#!/usr/bin/env python3
"""Нарезка Пип-боя Gemini в PNG, вместо наручных часов с первого листа.

python3 -I tools/pipboy/slice_icons_7.py ПИПБОЙ.jpg files/ce.dat/art/intrface

После slice_icons.py запускать ещё раз. Рисунок один, зелёный на тёмном фоне,
сразу приводится к общему тону (tone_icons.py). Нужны Pillow и numpy.
"""

import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slice_icons
import tone_icons

# Место на картинке шириной 1932 (слева, сверху, справа, снизу).
PIPBOY = (214, 364, 1742, 1584)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    icon = slice_icons.cut_icon(sheet, np.ones(sheet.shape[:2]), PIPBOY, 1.0)
    tone_icons.tone(icon).save(f"{sys.argv[2]}/pip_icon_pipboy.png")
    print("pip_icon_pipboy.png")


if __name__ == "__main__":
    main()
