#!/usr/bin/env python3
"""Нарезка листа Gemini (детали на пурпурном фоне) в PNG для интерфейса.

python3 tools/pipboy/slice_ui.py ЛИСТ.jpg ЛИСТ_ЭКРАНА.jpg files/ce.dat/art/intrface

С первого листа берутся кнопки и панель, со второго экран и табличка (выбор
владельца 28.12.2026; можно указать один и тот же лист дважды). На листе два ряда по 4 кнопки, под ними панель, экран и табличка. Порядок
кнопок - как в промпте из PAMYATKA.md. Нужны Pillow и numpy.

Детали растягиваются по 9 частям (углы целы, середина повторяется), поэтому пятна
света в середине ламп и экрана вырезаются отдельно (pip_key_glow, pip_screen_glow)
и рисуются поверх, растянутые целиком: так они не превращаются в крест.
"""

import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

BUTTONS = ["cream", "cream_down", "cream_lit", "cream_off", "dark", "dark_down", "dark_amber", "dark_red"]
LAMPS = ["cream_lit", "dark_amber", "dark_red"]

# Край детали, испорченный фоном и сжатием JPG: столько пикселей срезается.
EDGE = 4
# Тёмное гнездо вокруг клавиши, доли ширины и высоты кнопки с рамкой.
SOCKET = (0.088, 0.166, 0.908, 0.852)
SOCKET_RADIUS = 0.075
# Нерастягиваемые концы клавиши, панели и экрана, как в src/mui_metal.h.
KEY_END = 75
PANEL_END = 110
SCREEN_END = 130
PLATE_END = 85
# Стекло на детали с экраном (пиксели) и его цвет без света.
GLASS = (48, 50, 736, 512)
GLASS_COLOR = (9, 25, 15)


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


def smooth(values, across, down):
    """Размытие по Гауссу отдельно по ширине и высоте, края повторяются."""
    for axis, sigma in ((1, across), (0, down)):
        if sigma <= 0:
            continue
        reach = int(sigma * 3)
        kernel = np.exp(-0.5 * (np.arange(-reach, reach + 1) / sigma) ** 2)
        kernel /= kernel.sum()
        pad = [(0, 0)] * values.ndim
        pad[axis] = (reach, reach)
        values = np.apply_along_axis(np.convolve, axis, np.pad(values, pad, mode="edge"), kernel, mode="valid")
    return values


def step(value, start, end):
    t = np.clip((value - start) / (end - start), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def edge_distance(height, width, corner=0.0):
    """Сколько пикселей до ближнего края, corner - насколько скруглить углы."""
    x = np.minimum(np.arange(width), np.arange(width)[::-1]).astype(float)[None, :]
    y = np.minimum(np.arange(height), np.arange(height)[::-1]).astype(float)[:, None]
    if corner == 0.0:
        return np.minimum(x, y)
    return -corner * np.log(np.exp(-x / corner) + np.exp(-y / corner))


def even_light(image):
    """Лампа без пятна света в середине: яркость зависит только от расстояния
    до края и не меняется там, где клавиша растягивается."""
    left, top, right, bottom = socket_box(image)
    pixels = np.asarray(image).astype(float)
    face = pixels[top:bottom, left:right, :3]
    level = smooth(face, 16, 16) + 1.0
    distance = np.clip(edge_distance(*face.shape[:2], 14.0), 0, KEY_END - 5).astype(int)
    rings = np.array([level[distance == ring].mean(axis=0) for ring in range(KEY_END - 4)])
    rings = smooth(np.maximum.accumulate(rings, axis=0)[:, None], 0, 7)[:, 0]
    even = rings[distance]
    pixels[top:bottom, left:right, :3] = np.clip(face / level * even, 0, 255)
    return Image.fromarray(pixels.astype("uint8"))


def level(image, end, reach):
    """Ровная яркость вдоль растягиваемой середины. Царапины и ржавчина
    остаются: середина повторяется зеркально, и только плавные пятна света
    при повторе дали бы волны. reach - какие пятна уже считать светом."""
    pixels = np.asarray(image).astype(float)
    for axis, size in ((1, image.width), (0, image.height)):
        part = [slice(None), slice(None), slice(0, 3)]
        part[axis] = slice(end, size - end)
        inner = pixels[tuple(part)]
        count = inner.shape[axis]
        place = np.minimum(np.arange(count), np.arange(count)[::-1])
        shape = [1, 1, 1]
        shape[axis] = count
        # У самых углов без изменений, чтобы не было шва.
        amount = step(place, 0, count / 4).reshape(shape)
        sigma = min(reach, count / 4)
        fix = inner.mean(axis=axis, keepdims=True) - smooth(inner, *((sigma, 0) if axis == 1 else (0, sigma)))
        pixels[tuple(part)] = inner + smooth(fix, *((0, 12) if axis == 1 else (12, 0))) * amount
    return Image.fromarray(np.clip(pixels, 0, 255).astype("uint8"))


def quiet(image, end):
    """Убирает заметные царапины с середины клавиши: на широкой кнопке она
    повторяется зеркально, и из царапин складывается узор."""
    pixels = np.asarray(image).astype(float)
    count = image.width - 2 * end
    x = np.minimum(np.arange(image.width), np.arange(image.width)[::-1])
    amount = step(x, end + count * 0.05, end + count * 0.25)[None, :]
    y = np.minimum(np.arange(image.height), np.arange(image.height)[::-1])
    amount = (amount * step(y, 34, 46)[:, None])[..., None]
    pixels[..., :3] += (smooth(pixels[..., :3], 14, 14) - pixels[..., :3]) * amount * 0.8
    return Image.fromarray(np.clip(pixels, 0, 255).astype("uint8"))


def key_glow():
    """Свет лампы за стеклом, белый: цвет задаёт игра."""
    y, x = np.mgrid[-1:1:128j, -1:1:256j]
    alpha = step(1.0 - np.sqrt(x * x + y * y), 0.0, 1.0)
    pixels = np.full((128, 256, 4), 255, dtype="uint8")
    pixels[..., 3] = (alpha * 255).round()
    return Image.fromarray(pixels)


def split_screen(image):
    """Экран отдельно, свет и блик на его стекле отдельно. Полоски рисует игра:
    растянутые, они были бы разной толщины."""
    left, top, right, bottom = GLASS
    pixels = np.asarray(image).astype(float)
    glass = pixels[top:bottom, left:right, :3]
    # Полоски тянутся по ширине: размытие вдоль них оставляет только их.
    along = smooth(glass, 25, 0)
    clean = smooth(glass - (along - smooth(along, 0, 6)), 3, 6)
    # Тонкие царапины: светлее всего вокруг, но не полоски.
    detail = smooth(glass - along, 0.7, 0.7).mean(axis=2)
    scratches = np.clip(detail - smooth(detail[..., None], 6, 6)[..., 0] - 3.0, 0, 30)[..., None] * 1.5
    inside = step(edge_distance(*glass.shape[:2]), 30, 60)[..., None]
    dark = np.array(GLASS_COLOR, dtype=float)
    base = clean * (1.0 - inside) + (dark + scratches * np.array([0.8, 1.0, 0.85])) * inside
    pixels[top:bottom, left:right, :3] = np.clip(base, 0, 255)

    # Свет слабее, чем на рисунке, и блик зеленее: поверх идёт мелкий текст.
    # К краям он сходит на нет, иначе на большом экране виден его угол.
    light = np.clip(clean - dark, 0, None) * step(edge_distance(*glass.shape[:2], 20.0), 25, 125)[..., None]
    light = light * 0.4 + light.mean(axis=2, keepdims=True) * np.array([0.12, 0.36, 0.18])
    alpha = np.clip(light.max(axis=2) / 160.0, 0.0, 1.0)
    color = light / np.maximum(alpha, 0.004)[..., None]
    glow = np.dstack([np.clip(color, 0, 255), alpha * 255]).round().astype("uint8")
    size = (glow.shape[1] // 2, glow.shape[0] // 2)
    return Image.fromarray(pixels.astype("uint8")), Image.fromarray(glow).resize(size, Image.LANCZOS)


def key_only(image):
    """Клавиша в тонком тёмном гнезде, без рамки с винтами."""
    box = socket_box(image)
    key = image.crop(box)
    key.putalpha(rounded_mask(key.size, (0, 0, key.width - 1, key.height - 1), image.width * SOCKET_RADIUS))
    return key


def save(image, folder, name):
    image.save(f"{folder}/pip_{name}.png")
    print(f"pip_{name}.png {image.width}x{image.height}")


def read_sheet(path):
    """Все детали листа по порядку."""
    pixels = np.asarray(Image.open(path).convert("RGB"))
    parts, body = find_parts(pixels)
    if len(parts) != len(BUTTONS) + 3:
        sys.exit(f"{path}: деталей {len(parts)}, а нужно {len(BUTTONS) + 3}")
    return [cut(pixels, body, box) for box in parts]


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    folder = sys.argv[3]

    *buttons, panel, _, _ = read_sheet(sys.argv[1])
    *_, screen, plate = read_sheet(sys.argv[2])

    for name, image in zip(BUTTONS, buttons):
        if name in LAMPS:
            image = even_light(image)
        elif name.endswith("_down"):
            image = press(image)
        save(image, folder, f"frame_{name}")
        key = level(key_only(image), KEY_END, 40)
        # У ламп там ровная сетка стекла, она узора не даёт.
        save(key if name in LAMPS else quiet(key, KEY_END), folder, f"key_{name}")
    save(key_glow(), folder, "key_glow")

    screen, glow = split_screen(screen)
    save(level(panel, PANEL_END, 70), folder, "panel")
    save(level(screen, SCREEN_END, 70), folder, "screen")
    save(glow, folder, "screen_glow")
    save(level(plate, PLATE_END, 70), folder, "plate")


if __name__ == "__main__":
    main()
