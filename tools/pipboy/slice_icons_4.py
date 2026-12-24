#!/usr/bin/env python3
"""Нарезка четвёртого листа значков Gemini (навыки, приказы отряду) в PNG.

python3 -I tools/pipboy/slice_icons_4.py ЗНАЧКИ-4.jpg files/ce.dat/art/intrface

Лист 3 x 3 с зелёными рисунками на тёмном экране. Места рисунков записаны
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
    "lockpick": ((222, 84, 504, 356), 1.35),
    "steal": ((834, 72, 1166, 370), 1.65),
    "traps": ((1498, 86, 1794, 360), 1.45),
    # Без атома рядом: в списке он мельче штриха.
    "science": ((232, 420, 416, 710), 1.2),
    "repair": ((862, 426, 1138, 704), 1.25),
    "holster": ((1498, 420, 1794, 716), 1.7),
    "regroup": ((210, 772, 494, 1056), 1.25),
    "auto_loot": ((856, 762, 1146, 1058), 1.4),
    "reload": ((1520, 774, 1774, 1056), 1.25),
}
# Атом рядом с колбой.
EXTRAS = [(369, 470, 500, 586), (386, 470, 500, 616)]
# Серый металл и дерево уводятся в зелёный остальных значков.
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
    scale = sheet.shape[1] / SHEET_WIDTH
    for left, top, right, bottom in EXTRAS:
        keep[round(top * scale):round(bottom * scale), round(left * scale):round(right * scale)] = 0

    for name, (box, brightness) in ICONS.items():
        greener(slice_icons.cut_icon(sheet, keep, box, brightness)).save(f"{sys.argv[2]}/pip_icon_{name}.png")
        print(f"pip_icon_{name}.png")


if __name__ == "__main__":
    main()
