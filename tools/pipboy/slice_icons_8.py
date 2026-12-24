#!/usr/bin/env python3
"""Нарезка значка Gemini «Разрядить» (круговое меню на оружии) в PNG.

python3 -I tools/pipboy/slice_icons_8.py МАГАЗИН.jpg files/ce.dat/art/intrface

Значок показывают мелко, поэтому чёрточки у патронов убраны, патроны придвинуты
к магазину, а стрелка крупнее и ближе. Сразу приводится к общему тону (tone_icons.py). Нужны Pillow и numpy.
"""

import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import slice_icons
import tone_icons

# Места на картинке шириной 1932 (слева, сверху, справа, снизу).
UNLOAD = (340, 160, 1600, 1816)
DASHES = [(745, 355, 872, 508), (888, 472, 950, 562), (1058, 508, 1164, 598), (1202, 598, 1330, 708)]
# Что переставить: откуда, куда (слева, сверху), во сколько раз крупнее.
MOVES = [((905, 120, 1560, 578), (845, 165), 1.0), ((1168, 806, 1590, 1480), (1085, 750), 1.2)]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    scale = sheet.shape[1] / slice_icons.SHEET_WIDTH

    def place(box):
        left, top, right, bottom = (round(value * scale) for value in box)
        return slice(top, bottom), slice(left, right)

    for box in DASHES:
        sheet[place(box)] = slice_icons.SCREEN
    parts = [sheet[place(box)].copy() for box, _, _ in MOVES]
    for box, _, _ in MOVES:
        sheet[place(box)] = slice_icons.SCREEN
    for part, (_, (left, top), size) in zip(parts, MOVES):
        image = Image.fromarray(part.astype("uint8"))
        part = np.asarray(image.resize((round(image.width * size), round(image.height * size)), Image.LANCZOS))
        left, top = round(left * scale), round(top * scale)
        target = sheet[top:top + part.shape[0], left:left + part.shape[1]]
        # Тёмное вокруг части не закрывает магазин.
        np.maximum(target, part, out=target)

    icon = slice_icons.cut_icon(sheet, np.ones(sheet.shape[:2]), UNLOAD, 1.0)
    tone_icons.tone(icon).save(f"{sys.argv[2]}/pip_icon_unload.png")
    print("pip_icon_unload.png")


if __name__ == "__main__":
    main()
