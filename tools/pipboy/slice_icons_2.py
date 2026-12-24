#!/usr/bin/env python3
"""Нарезка второго листа значков Gemini (инвентарь) в PNG.

python3 -I tools/pipboy/slice_icons_2.py ЗНАЧКИ-2.jpg files/ce.dat/art/intrface

Лист 5 x 2 с зелёными рисунками на тёмном экране. Места рисунков записаны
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
    "all": ((102, 212, 372, 482), 1.15),
    "weapons": ((466, 208, 772, 488), 1.3),
    "armor": ((1254, 202, 1510, 494), 1.6),
    "medkit": ((1620, 216, 1902, 482), 1.2),
    "ammo": ((120, 644, 354, 922), 1.25),
    "misc": ((468, 646, 768, 920), 1.4),
    "back": ((866, 668, 1136, 898), 1.3),
    "hand": ((1260, 636, 1490, 930), 1.15),
    "weight": ((1636, 642, 1888, 924), 1.75),
}
# Пистолет с патроном: патрон крупнее, чем на листе, иначе на маленькой
# клавише значок не отличить от пистолета.
GUN = (466, 208, 772, 488)
ROUND = (1060, 312, 1130, 490)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    sheet = np.asarray(Image.open(sys.argv[1]).convert("RGB")).astype(float)
    # Места заданы для своей ширины листа, а не первого.
    slice_icons.SHEET_WIDTH = SHEET_WIDTH
    keep = np.ones(sheet.shape[:2])

    icons = {name: slice_icons.cut_icon(sheet, keep, box, brightness) for name, (box, brightness) in ICONS.items()}
    size = slice_icons.SIZE
    both = Image.new("RGBA", (size, size))
    gun = slice_icons.cut_icon(sheet, keep, GUN, 1.3).resize((round(size * 0.74),) * 2, Image.LANCZOS)
    both.alpha_composite(gun, (0, round(size * 0.13)))
    cartridge = slice_icons.cut_icon(sheet, keep, ROUND, 1.4).resize((round(size * 0.9),) * 2, Image.LANCZOS)
    both.alpha_composite(cartridge, (size - round(size * 0.63), round(size * 0.05)))
    icons["weapons_ammo"] = both

    for name, icon in icons.items():
        icon.save(f"{sys.argv[2]}/pip_icon_{name}.png")
        print(f"pip_icon_{name}.png")


if __name__ == "__main__":
    main()
