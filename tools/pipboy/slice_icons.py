#!/usr/bin/env python3
"""Нарезка значков Gemini в PNG для игровой панели.

python3 -I tools/pipboy/slice_icons.py ЗНАЧКИ.jpg ПЕРСОНАЖ.jpg files/ce.dat/art/intrface

ЗНАЧКИ.jpg - лист 4 x 4 с зелёными рисунками на тёмном экране, ПЕРСОНАЖ.jpg -
цветной портрет на зелёном круге (берётся вместо персонажа с листа). Места
рисунков записаны ниже: для нового листа их нужно поправить. Нужны Pillow и
numpy.
"""

import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE = 256

# Имя: место на листе шириной 1932 (слева, сверху, справа, снизу), яркость.
SHEET_WIDTH = 1932
ICONS = {
    "menu": ((94, 108, 390, 382), 1.5),
    "save": ((594, 74, 856, 410), 1.1),
    "load": ((1077, 74, 1338, 410), 1.1),
    "inventory": ((1512, 98, 1868, 388), 1.6),
    "pipboy": ((592, 556, 858, 894), 1.35),
    "map": ((1038, 574, 1376, 874), 1.1),
    "skills": ((1520, 594, 1860, 860), 1.1),
    "highlight": ((120, 1026, 364, 1378), 1.1),
    "sneak": ((554, 1070, 896, 1344), 1.1),
    "log": ((1040, 1068, 1376, 1348), 1.2),
    "aim": ((1522, 1038, 1860, 1376), 1.2),
    "action_points": ((96, 1500, 378, 1862), 1.3),
    "hit_points": ((556, 1540, 892, 1844), 1.2),
    "fist": ((1074, 1522, 1342, 1860), 1.1),
    "kick": ((1520, 1542, 1860, 1838), 1.7),
}
# Уголки, подписи и прочее, что в значок не входит.
EXTRAS = [
    (812, 74, 900, 120), (294, 1280, 420, 1385), (760, 1040, 896, 1110), (554, 1296, 648, 1380),
    (820, 1808, 900, 1862), (1545, 1062, 1597, 1118), (1784, 1062, 1836, 1118), (1545, 1292, 1597, 1352),
    (1784, 1292, 1836, 1352), (90, 1494, 126, 1530),
]
SCREEN = np.array([15.0, 30.0, 24.0])

# Голова и плечи на портрете той же ширины, точки зелёного круга.
PERSON = (505, 335, 1455, 1325)
PERSON_CIRCLE = [(560, 560), (1400, 560)]
# Сам круг: середина и радиус, за ним пусто.
PERSON_DISC = (966, 965, 700)
# Яркость рисунка в зелёные тона листа.
GREENS = ([0, 40, 110, 175, 235, 255], [(6, 18, 11), (14, 52, 27), (44, 128, 62), (104, 208, 100), (170, 250, 145), (205, 255, 185)])


def square(image):
    side = max(image.size)
    result = Image.new("RGBA", (side, side))
    result.paste(image, ((side - image.width) // 2, (side - image.height) // 2))
    # Прозрачное не должно менять цвет краёв при уменьшении.
    return result.convert("RGBa").resize((SIZE, SIZE), Image.LANCZOS).convert("RGBA")


def cut_icon(sheet, keep, box, brightness):
    scale = sheet.shape[1] / SHEET_WIDTH
    left, top, right, bottom = (round(value * scale) for value in box)
    color = sheet[top:bottom, left:right]
    # Рисунок светится на тёмном экране: чем ярче, тем плотнее.
    alpha = np.clip((color.max(axis=2) - 50) / 62, 0, 1) * keep[top:bottom, left:right]
    solid = np.maximum(alpha, 0.05)[..., None]
    color = np.clip((color - SCREEN * (1 - alpha[..., None])) / solid * brightness, 0, 255)
    return square(Image.fromarray(np.dstack([color, alpha * 255]).astype("uint8")))


def cut_person(image):
    scale = image.width / SHEET_WIDTH
    marked = image.filter(ImageFilter.GaussianBlur(1.5))
    for point in PERSON_CIRCLE:
        ImageDraw.floodfill(marked, tuple(round(value * scale) for value in point), (255, 0, 255), thresh=60)
    pixels = np.asarray(marked).astype(int)
    circle = (pixels == (255, 0, 255)).all(axis=2)
    mask = Image.fromarray((~circle * 255).astype("uint8"))
    centre_x, centre_y, radius = (value * scale for value in PERSON_DISC)
    disc = Image.new("L", mask.size, 0)
    ImageDraw.Draw(disc).ellipse((centre_x - radius, centre_y - radius, centre_x + radius, centre_y + radius), fill=255)
    mask = ImageChops.darker(mask, disc)
    mask = mask.filter(ImageFilter.MinFilter(5)).filter(ImageFilter.GaussianBlur(1.5))

    box = tuple(round(value * scale) for value in PERSON)
    mask = mask.crop(box)
    # Плечи снизу закруглены, как у значков на листе.
    width, height = mask.size
    bust = Image.new("L", mask.size, 0)
    ImageDraw.Draw(bust).ellipse((-width * 0.12, -height * 1.6, width * 1.12, height), fill=255)
    alpha = np.minimum(np.asarray(mask), np.asarray(bust))

    light = np.asarray(image.crop(box).convert("L")).astype(float)
    levels, tones = GREENS
    color = np.dstack([np.interp(light, levels, [tone[channel] for tone in tones]) for channel in range(3)])
    return square(Image.fromarray(np.dstack([color, alpha]).astype("uint8")))


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)

    image = Image.open(sys.argv[1]).convert("RGB")
    scale = image.width / SHEET_WIDTH
    keep = Image.new("L", image.size, 255)
    for box in EXTRAS:
        ImageDraw.Draw(keep).rectangle([value * scale for value in box], fill=0)
    keep = np.asarray(keep.filter(ImageFilter.GaussianBlur(3 * scale))) / 255.0
    sheet = np.asarray(image).astype(float)

    icons = {name: cut_icon(sheet, keep, box, brightness) for name, (box, brightness) in ICONS.items()}
    icons["character"] = cut_person(Image.open(sys.argv[2]).convert("RGB"))
    for name, icon in icons.items():
        icon.save(f"{sys.argv[3]}/pip_icon_{name}.png")
        print(f"pip_icon_{name}.png")


if __name__ == "__main__":
    main()
