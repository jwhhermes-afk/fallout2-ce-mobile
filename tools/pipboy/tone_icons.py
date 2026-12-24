#!/usr/bin/env python3
"""Приводит все значки-картинки к одному зелёному тону и близкой яркости.

python3 -I tools/pipboy/tone_icons.py files/ce.dat/art/intrface [значок ...]

Меняет файлы pip_icon_*.png на месте. Запускать последним, после любой нарезки
slice_icons*.py, для новых значков (без списка - для всех). Форма и
прозрачность не меняются. Нужны Pillow и numpy.
"""

import glob
import os
import sys

import numpy as np
from PIL import Image

# Общая шкала: яркость рисунка 0..1 и цвет. Блики почти белые, но зелёные.
LEVELS = [0.0, 0.2, 0.42, 0.65, 0.85, 1.0]
GREENS = [(4, 14, 8), (16, 54, 28), (44, 122, 58), (88, 194, 90), (138, 240, 126), (190, 255, 172)]
# Куда попадают середина и самые светлые места каждого рисунка.
MIDDLE = 0.7
LIGHT = 0.95
# Темнее этого контуры и тени, в середину рисунка они не входят.
SHADOW = 0.22


def tone(image):
    pixels = np.asarray(image.convert("RGBA")).astype(float)
    light = pixels[..., :3] @ [0.299, 0.587, 0.114] / 255
    body = light[(pixels[..., 3] > 128) & (light > SHADOW)]
    middle, top = np.percentile(body, [50, 96])
    curve = ([0.0, middle, max(top, middle + 0.05), 1.0], [0.0, MIDDLE, LIGHT, 1.0])
    light = np.interp(light, *curve)
    for channel in range(3):
        pixels[..., channel] = np.interp(light, LEVELS, [green[channel] for green in GREENS])
    return Image.fromarray(pixels.round().astype("uint8"))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)

    names = sys.argv[2:]
    paths = [f"{sys.argv[1]}/pip_icon_{name}.png" for name in names] or sorted(glob.glob(f"{sys.argv[1]}/pip_icon_*.png"))
    for path in paths:
        tone(Image.open(path)).save(path)
        print(os.path.basename(path))


if __name__ == "__main__":
    main()
