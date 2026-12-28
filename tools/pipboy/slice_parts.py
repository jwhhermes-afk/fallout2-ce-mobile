#!/usr/bin/env python3
"""Нарезка листа Gemini с деталями прибора (gemini-device-parts-1.jpg) в PNG.

python3 tools/pipboy/slice_parts.py ЛИСТ.jpg files/ce.dat/art/intrface

Кнопки, лампочки, счётчик, тумблеры, ползунок, решётка, кабель, уголок. Порядок
деталей - как в PARTS (ряды сверху вниз, слева направо). Парные детали
(обычная и нажатая кнопка, четыре лампочки, два тумблера) выходят одного
размера. Нужны Pillow и numpy.

Окошко счётчика собирается в игре из кусков: край с первым барабаном, средние
барабаны, край с последним (pip_counter_left, _drum, _right), поэтому барабанов
может быть сколько угодно, от двух. pip_counter_gap - ось между ними, она
растягивается под точку в дате и двоеточие во времени.
"""

import sys

import numpy as np
from PIL import Image, ImageDraw

from slice_ui import cut, find_parts, save

# Имя и высота готовой картинки (в игре деталь не крупнее).
PARTS = [
    ("push", 192), ("push_down", 192), ("counter", 232), ("counter_two", 0),
    ("lamp_green", 96), ("lamp_amber", 96), ("lamp_red", 96), ("lamp_off", 96),
    ("switch_off", 160), ("switch_on", 160), ("slider_groove", 150), ("slider_knob", 90),
    ("speaker", 280), ("cable", 90), ("corner", 200),
]
SAME_SIZE = [("push", "push_down"), ("lamp_green", "lamp_amber", "lamp_red", "lamp_off"), ("switch_off", "switch_on")]
# Лампочки в игре мелкие: от кольца с винтами остаётся внутренний ободок, такая
# доля радиуса.
LAMP_RIM = 0.71
# Счётчик на листе: ширина детали и середины двух промежутков между барабанами,
# пиксели. По ним и режется: в игре средний барабан повторяется.
COUNTER_WIDTH = 559
COUNTER_CUTS = (213.25, 345.75)

def round_core(image, part):
    """Середина круглой детали: круг радиусом part от её радиуса."""
    radius = min(image.size) / 2 * part
    middle = (image.width / 2, image.height / 2)
    box = [round(value) for value in (middle[0] - radius, middle[1] - radius, middle[0] + radius, middle[1] + radius)]
    core = image.crop(box)
    mask = Image.new("L", (core.width * 4, core.height * 4), 0)
    ImageDraw.Draw(mask).ellipse((4, 4, mask.width - 5, mask.height - 5), fill=255)
    core.putalpha(mask.resize(core.size, Image.LANCZOS))
    return core


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    folder = sys.argv[2]
    pixels = np.asarray(Image.open(sys.argv[1]).convert("RGB"))
    boxes, body = find_parts(pixels)
    if len(boxes) != len(PARTS):
        sys.exit(f"деталей {len(boxes)}, а нужно {len(PARTS)}: {boxes}")

    images = {name: cut(pixels, body, box) for (name, _), box in zip(PARTS, boxes)}
    for names in SAME_SIZE:
        size = images[names[0]].size
        for name in names[1:]:
            images[name] = images[name].resize(size, Image.LANCZOS)

    for name, height in PARTS:
        image = images[name]
        if height == 0:
            continue
        if name.startswith("lamp"):
            image = round_core(image, LAMP_RIM)
        image = image.resize((round(image.width * height / image.height), height), Image.LANCZOS)
        if name == "corner":
            # Остальные углы - отражения: на тонкой накладке в игре видно
            # форму и винты, а не то, с какой стороны свет.
            save(image, folder, name)
            save(image.transpose(Image.FLIP_LEFT_RIGHT), folder, "corner_right")
            save(image.transpose(Image.FLIP_TOP_BOTTOM), folder, "corner_bottom")
            save(image.transpose(Image.ROTATE_180), folder, "corner_bottom_right")
            continue
        if name != "counter":
            save(image, folder, name)
            continue
        first, second = [round(image.width * place / COUNTER_WIDTH) for place in COUNTER_CUTS]
        save(image.crop((0, 0, first, height)), folder, "counter_left")
        save(image.crop((first, 0, second, height)), folder, "counter_drum")
        save(image.crop((first - 3, 0, first + 3, height)), folder, "counter_gap")
        save(image.crop((second, 0, image.width, height)), folder, "counter_right")


if __name__ == "__main__":
    main()
