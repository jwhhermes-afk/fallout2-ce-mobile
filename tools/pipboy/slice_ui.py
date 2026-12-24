#!/usr/bin/env python3
"""Нарезка листов Gemini (детали на пурпурном фоне) в PNG для интерфейса.

python3 tools/pipboy/slice_ui.py КНОПКИ.jpg ПАНЕЛИ.jpg files/ce.dat/art/intrface

Порядок деталей на листах - как в промптах из PAMYATKA.md. Нужны Pillow и numpy.
"""

import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

BUTTONS = ["cream", "cream_down", "cream_lit", "cream_off", "dark", "dark_down", "dark_amber", "dark_red"]
PANELS = ["panel", "screen", "plate"]

# Край детали, испорченный фоном и сжатием JPG: столько пикселей срезается.
EDGE = 4
# Тёмное гнездо вокруг клавиши, доли ширины и высоты кнопки с рамкой.
SOCKET = (0.093, 0.148, 0.907, 0.866)
SOCKET_RADIUS = 0.075


def runs(line, threshold):
    """Отрезки, где line больше threshold, длиннее 20 пикселей."""
    found = []
    start = None
    for index, value in enumerate([*line, 0]):
        if value > threshold:
            if start is None:
                start = index
        elif start is not None:
            if index - start > 20:
                found.append((start, index))
            start = None
    return found


def find_parts(pixels):
    values = pixels.astype(int)
    body = np.minimum(values[..., 0], values[..., 2]) - values[..., 1] < 128
    parts = []
    for top, bottom in runs(body.sum(axis=1), 20):
        for left, right in runs(body[top:bottom].sum(axis=0), 10):
            rows = runs(body[top:bottom, left:right].sum(axis=1), 10)
            parts.append((left, top + rows[0][0], right, top + rows[-1][1]))
    return parts, body


def cut(pixels, body, box):
    """Деталь с прозрачным фоном: край чуть внутрь, без пурпурной каймы."""
    left, top, right, bottom = box
    mask = Image.fromarray((body[top:bottom, left:right] * 255).astype("uint8"))
    # Поле вокруг, чтобы и прямые края срезались так же, как углы.
    padded = Image.new("L", (mask.width + 2 * EDGE, mask.height + 2 * EDGE), 0)
    padded.paste(mask, (EDGE, EDGE))
    # Точки внутри детали, принятые за фон, закрываются.
    padded = padded.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.MinFilter(5))
    padded = padded.filter(ImageFilter.MinFilter(2 * EDGE + 1)).filter(ImageFilter.GaussianBlur(0.8))
    mask = padded.crop((EDGE, EDGE, EDGE + mask.width, EDGE + mask.height))

    color = pixels[top:bottom, left:right].astype(int)
    # Остаток пурпурного у края: красный и синий вместе выше зелёного.
    spill = np.clip(np.minimum(color[..., 0], color[..., 2]) - color[..., 1], 0, None)
    color[..., 0] -= spill
    color[..., 2] -= spill
    image = Image.fromarray(color.astype("uint8")).convert("RGBA")
    image.putalpha(mask)
    return image.crop((EDGE, EDGE, image.width - EDGE, image.height - EDGE))


def socket_box(image):
    return (round(image.width * SOCKET[0]), round(image.height * SOCKET[1]),
            round(image.width * SOCKET[2]), round(image.height * SOCKET[3]))


def rounded_mask(size, box, radius):
    """Скруглённый прямоугольник со сглаженным краем."""
    big = Image.new("L", (size[0] * 4, size[1] * 4), 0)
    ImageDraw.Draw(big).rounded_rectangle([value * 4 for value in box], radius * 4, fill=255)
    return big.resize(size, Image.LANCZOS)


def press(image):
    """Нажатая клавиша темнее обычной, сверху на неё падает тень гнезда."""
    box = socket_box(image)
    inside = np.asarray(rounded_mask(image.size, box, image.width * SOCKET_RADIUS)) / 255.0
    depth = (np.arange(image.height) - box[1]) / (box[3] - box[1])
    light = 0.76 - 0.34 * np.clip(1.0 - depth / 0.30, 0.0, 1.0)
    factor = 1.0 - inside * (1.0 - light[:, None])
    pixels = np.asarray(image).astype(float)
    pixels[..., :3] *= factor[..., None]
    return Image.fromarray(pixels.astype("uint8"))


def light(image, cream):
    """Включённая клавиша светится ровно: пятно света в середине, как на
    рисунке, на маленьких кнопках превращается в крест. Клавиша берётся от
    обычной и красится в зелёный, отсвет на рамке остаётся от рисунка."""
    cream = cream.resize(image.size, Image.LANCZOS)
    inside = np.asarray(rounded_mask(image.size, socket_box(image), image.width * SOCKET_RADIUS)) / 255.0
    base = np.asarray(cream).astype(float)[..., :3]
    green = np.clip(base.mean(axis=2, keepdims=True) * np.array([0.68, 1.27, 0.72]), 0, 255)
    pixels = np.asarray(image).astype(float)
    pixels[..., :3] = pixels[..., :3] * (1.0 - inside[..., None]) + green * inside[..., None]
    return Image.fromarray(pixels.astype("uint8"))


def key_only(image):
    """Клавиша в тонком тёмном гнезде, без рамки с винтами."""
    box = socket_box(image)
    key = image.crop(box)
    key.putalpha(rounded_mask(key.size, (0, 0, key.width - 1, key.height - 1), image.width * SOCKET_RADIUS))
    return key


def save(image, folder, name):
    image.save(f"{folder}/pip_{name}.png")
    print(f"pip_{name}.png {image.width}x{image.height}")


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    folder = sys.argv[3]

    for path, names in ((sys.argv[1], BUTTONS), (sys.argv[2], PANELS)):
        pixels = np.asarray(Image.open(path).convert("RGB"))
        parts, body = find_parts(pixels)
        if len(parts) != len(names):
            sys.exit(f"{path}: деталей {len(parts)}, а нужно {len(names)}")
        for name, box in zip(names, parts):
            image = cut(pixels, body, box)
            if names is PANELS:
                save(image, folder, name)
                continue
            if name == "cream":
                cream = image
            elif name == "cream_lit":
                image = light(image, cream)
            elif name.endswith("_down"):
                image = press(image)
            save(image, folder, f"frame_{name}")
            save(key_only(image), folder, f"key_{name}")


if __name__ == "__main__":
    main()
