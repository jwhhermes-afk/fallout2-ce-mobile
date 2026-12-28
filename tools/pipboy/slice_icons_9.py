#!/usr/bin/env python3
"""Нарезка трёх значков Gemini для широких кнопок боя в PNG.

python3 -I tools/pipboy/slice_icons_9.py ЛИСТ.jpg files/ce.dat/art/intrface

Слева направо: «Тактический вид», «Конец хода», «Конец боя». Сразу приводятся
к общему тону (tone_icons.py). Нужны Pillow и numpy.
"""

import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slice_icons
import tone_icons

# Места на листе шириной 1932 (слева, сверху, справа, снизу).
ICONS = {
    "tactical_view": (62, 76, 586, 570),
    "end_turn": (801, 60, 1132, 582),
    "end_combat": (1356, 75, 1868, 570),
}


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    for name, box in ICONS.items():
        icon = slice_icons.cut_icon(sheet, np.ones(sheet.shape[:2]), box, 1.0)
        tone_icons.tone(icon).save(f"{sys.argv[2]}/pip_icon_{name}.png")
        print(f"pip_icon_{name}.png")


if __name__ == "__main__":
    main()
