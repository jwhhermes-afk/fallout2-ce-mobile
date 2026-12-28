#!/usr/bin/env python3
"""Нарезка второго листа Gemini с деталями прибора (gemini-device-parts-2.jpg).

python3 tools/pipboy/slice_parts_2.py ЛИСТ.jpg files/ce.dat/art/intrface

Берутся только детали, которые стоят в игре. На листе ещё есть колёсико
прокрутки, гнездо кабеля и защёлка: понадобятся, дописать их сюда же.
Нужны Pillow и numpy.
"""

import sys

import numpy as np
from PIL import Image

from slice_parts import round_core
from slice_ui import cut, save

# Имя, место на листе с запасом (лист 2688x1512), высота готовой картинки.
PARTS = [
    ("gauge", (150, 70, 590, 500), 256),
    ("needle", (960, 110, 1070, 450), 160),
    ("knob", (1490, 115, 1840, 460), 128),
    ("tube", (90, 575, 770, 740), 100),
    ("tube_lit", (840, 575, 1545, 740), 100),
    ("tray", (1640, 570, 2080, 1005), 256),
    ("tray_lit", (2160, 570, 2600, 1005), 256),
    ("disk", (190, 810, 650, 1130), 128),
    ("valve_off", (870, 790, 1130, 1145), 200),
    ("valve_on", (1230, 790, 1485, 1145), 200),
    ("paper", (110, 1190, 730, 1410), 130),
    ("tape", (885, 1230, 1490, 1365), 100),
]
SAME_SIZE = [("tray", "tray_lit"), ("valve_off", "valve_on")]
# Прибор без внешнего кольца с винтами, доля радиуса: для узких строк.
GAUGE_RIM = 0.765
# Стекло трубки между оправами, доли ширины светящейся трубки.
TUBE_GLASS = (0.24, 0.76)
# Бумага и лента на листе чуть наклонены: насколько правый край выше левого.
SLOPE = {"paper": 9, "tape": 12}


# Стекло и скотч на листе просвечивают розовым фоном: красный и синий не выше
# зелёного во столько раз.
UNTINT = {"tube": (1.05, 1.0), "tube_lit": (1.0, 0.95), "valve_off": (1.08, 1.0), "paper": (1.14, 0.84), "tape": (1.02, 1.02)}


def untint(image, red, blue):
    pixels = np.asarray(image).astype(float)
    pixels[..., 0] = np.minimum(pixels[..., 0], pixels[..., 1] * red)
    pixels[..., 2] = np.minimum(pixels[..., 2], pixels[..., 1] * blue)
    return Image.fromarray(pixels.astype("uint8"))


def level(image, rise):
    """Выпрямляет наклон: столбцы сдвигаются, края остаются отвесными."""
    out = Image.new("RGBA", (image.width, image.height + rise), (0, 0, 0, 0))
    out.paste(image, (0, 0))
    out = out.transform(out.size, Image.AFFINE, (1, 0, 0, -rise / image.width, 1, 0), Image.BICUBIC)
    return out.crop(out.getchannel("A").getbbox())


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    folder = sys.argv[2]
    pixels = np.asarray(Image.open(sys.argv[1]).convert("RGB"))
    values = pixels.astype(int)
    body = np.minimum(values[..., 0], values[..., 2]) - values[..., 1] < 128

    images = {}
    for name, (left, top, right, bottom), _ in PARTS:
        inside = body[top:bottom, left:right]
        rows = np.flatnonzero(inside.sum(axis=1) > 3)
        columns = np.flatnonzero(inside.sum(axis=0) > 3)
        images[name] = cut(pixels, body, (left + columns[0], top + rows[0], left + columns[-1] + 1, top + rows[-1] + 1))
    for name, (red, blue) in UNTINT.items():
        images[name] = untint(images[name], red, blue)
    for name, rise in SLOPE.items():
        images[name] = level(images[name], rise)
    for first, second in SAME_SIZE:
        images[second] = images[second].resize(images[first].size, Image.LANCZOS)

    for name, _, height in PARTS:
        image = images[name]
        if name == "gauge":
            save(round_core(image, GAUGE_RIM).resize((128, 128), Image.LANCZOS), folder, "gauge_small")
        image = image.resize((round(image.width * height / image.height), height), Image.LANCZOS)
        if name == "tube_lit":
            image = image.crop((round(image.width * TUBE_GLASS[0]), 0, round(image.width * TUBE_GLASS[1]), height))
        save(image, folder, name)


if __name__ == "__main__":
    main()
