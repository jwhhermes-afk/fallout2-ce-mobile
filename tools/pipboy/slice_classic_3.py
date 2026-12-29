#!/usr/bin/env python3
"""Нарезка третьего листа Gemini для вида «Классика»: грубый тёмный металл.

python3 tools/pipboy/slice_classic_3.py gemini-classic-3.jpg files/ce.dat/art/intrface

Запускать после slice_classic.py: заменяет его металл, экраны, вкладки,
клавиши, счётчик и пергамент, остальные детали подгоняет по цвету.
Концы для растягивания должны совпадать с src/mui_classic.cc.

Что сделано не так, как на листе:
- стёкла экранов закрашены ровным чёрным с прямыми краями;
- из рамы экрана вырезана середина с заклёпками: они бы растягивались;
- нажатые клавиши сделаны из обычных затемнением;
- длинная клавиша без красной кнопки: её правая половина и отражение, кнопка
  лежит отдельно (push);
- охра на окошке подписи нанесена ровно по всему нижнему и правому краю;
- у металла и краски сведены края, чтобы класть плиткой;
- середина пергамента светлее.
"""

import sys

import numpy as np
from PIL import Image

from slice_classic import part, round_part, save, shade, smooth
from slice_ui import edge_distance, level, rounded_mask, step

# Места на листе (2688x1512).
METAL = (62, 62, 608, 608)
PLATE = (720, 48, 1296, 624)
SCREEN = (1392, 48, 1970, 624)
WINDOW = (2064, 226, 2640, 446)
PIPES = (50, 655, 626, 1150)
COUNTER = (801, 728, 1215, 1074)
BAR = (1392, 668, 1970, 846)
TAB_LIT = (2064, 680, 2350, 834)
TAB = (2354, 680, 2640, 834)
BUTTON = (48, 1190, 624, 1330)
KEY = (720, 1194, 990, 1462)
PAPER = (1392, 896, 1970, 1462)
PAINT = (2082, 906, 2622, 1446)

GLASS = np.array([5.0, 9.0, 4.0])
# С первых листов, под цвет новых.
OLDER = ("slider_groove", "slider_knob", "switch_on", "switch_off", "knob", "tray", "tray_lit", "tube", "tube_lit",
         "speaker", "disk", "connector", "glass", "glass_down", "glass_lit", "push_down")


def as_image(pixels):
    return Image.fromarray(np.clip(pixels, 0, 255).astype("uint8"))


def tile(image, size, seam):
    """Квадрат без видимого шва: край переходит в противоположный."""
    pixels = np.asarray(image.convert("RGB")).astype(float)
    for channel in range(3):
        wide = smooth(pixels[..., channel:channel + 1], 60, 60)[..., 0]
        pixels[..., channel] += (wide.mean() - wide) * 0.8
    for _ in range(2):
        keep = pixels.shape[0] - seam
        amount = np.linspace(0.0, 1.0, seam)[:, None, None]
        pixels[:seam] = pixels[:seam] * amount + pixels[keep:] * (1.0 - amount)
        pixels = pixels[:keep].transpose(1, 0, 2)
    return as_image(pixels).resize((size, size), Image.LANCZOS)


def black_glass(image, box, radius, fade):
    mask = np.asarray(rounded_mask(image.size, box, radius)).astype(float)[..., None] / 255.0
    pixels = np.asarray(image).astype(float)
    distance = np.zeros((image.height, image.width))
    distance[box[1]:box[3], box[0]:box[2]] = edge_distance(box[3] - box[1], box[2] - box[0], 4.0)
    glass = GLASS * (0.25 + 0.75 * step(distance, 0, fade))[..., None]
    pixels[..., :3] = pixels[..., :3] * (1.0 - mask) + glass * mask
    return as_image(pixels)


def without_rows(image, first, last, blend=10):
    """Без строк [first, last), место стыка сведено."""
    pixels = np.asarray(image).astype(float)
    top, bottom = pixels[:first + blend].copy(), pixels[last:].copy()
    amount = np.linspace(0.0, 1.0, blend)[:, None, None]
    bottom[:blend] = top[-blend:] * (1.0 - amount) + bottom[:blend] * amount
    return as_image(np.concatenate([top[:-blend], bottom]))


def flip_whole(half):
    whole = Image.new("RGBA", (half.width * 2, half.height))
    whole.paste(half.transpose(Image.FLIP_LEFT_RIGHT), (0, 0))
    whole.paste(half, (half.width, 0))
    return whole


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    folder = sys.argv[2]
    sheet = Image.open(sys.argv[1]).convert("RGB")
    pixels = np.asarray(sheet)
    values = pixels.astype(int)
    body = np.minimum(values[..., 0], values[..., 2]) - values[..., 1] < 60

    save(tile(sheet.crop(METAL), 384, 90), folder, "metal")
    save(tile(sheet.crop(PAINT), 256, 80), folder, "paint")
    save(level(part(pixels, body, PLATE), 110, 60), folder, "panel")

    screen = part(pixels, body, SCREEN)
    print("screen", screen.size)
    screen = black_glass(screen, (68, 60, screen.width - 68, screen.height - 60), 10, 26)
    screen = without_rows(screen, 128, screen.height - 122)
    save(screen, folder, "screen")
    pipes = part(pixels, body, PIPES)
    print("pipes", pipes.size)
    save(black_glass(pipes, (58, 52, pipes.width - 58, pipes.height - 52), 16, 30), folder, "screen_pipes")

    # Окошко подписи: левая половина и отражение, охра внизу и справа.
    window = part(pixels, body, WINDOW)
    print("window", window.size)
    plain = np.asarray(flip_whole(window.crop((0, 0, window.width // 2, window.height)).transpose(Image.FLIP_LEFT_RIGHT))).astype(float)
    # Капли охры с листа - в цвет металла.
    ochre = step(plain[..., 0] - plain[..., 2], 24, 44)[..., None]
    grey = np.minimum(plain[..., :3].mean(axis=2, keepdims=True), 70) * np.array([1.1, 1.0, 0.9])
    plain[..., :3] += (grey - plain[..., :3]) * ochre
    height, width = plain.shape[:2]
    y, x = np.mgrid[0:height, 0:width]
    left, top, right, bottom = 40, 38, width - 41, height - 41
    save(black_glass(as_image(plain), (left, top, right, bottom), 1, 12), folder, "screen_thin")
    paint = np.asarray(sheet.crop((PAINT[0], PAINT[1] + 60, PAINT[0] + 540, PAINT[1] + 60 + height)).resize((width, height))).astype(float)
    # Скосы: снизу и справа, срезаны под углом.
    under = (y >= bottom) & (y < bottom + 13) & (x - left >= -(y - bottom)) & (right - x >= -(y - bottom))
    beside = (x >= right) & (x < right + 13) & (y - top >= -(x - right)) & (bottom - y >= -(x - right))
    plain[under, :3] = paint[under] * 0.95
    plain[beside, :3] = paint[beside] * 0.62
    window = black_glass(as_image(plain), (left, top, right, bottom), 1, 12)
    save(window, folder, "window")

    bar = part(pixels, body, BAR)
    print("bar", bar.size)
    save(level(bar, 60, 40), folder, "nameplate")

    for name, box, light in (("tab_lit", TAB_LIT, 0.95), ("tab", TAB, 0.95)):
        tab = part(pixels, body, box)
        print(name, tab.size)
        tab = tab.crop((20, 0, tab.width - 20, 66))
        save(shade(tab, light), folder, name)

    button = part(pixels, body, BUTTON)
    print("button", button.size)
    wide = flip_whole(button.crop((button.width // 2, 0, button.width, button.height)))
    save(shade(wide, 1.1), folder, "bar")
    save(shade(wide, 0.7), folder, "bar_down")
    glow = np.asarray(wide).astype(float)
    calm = smooth(glow[..., :3], 14, 14)
    inside = step(edge_distance(*glow.shape[:2]), 6, 20)[..., None]
    glow[..., :3] += (calm - glow[..., :3]) * 0.55 * inside
    glow[..., :3] = glow[..., :3].mean(axis=2, keepdims=True) * np.array([2.15, 1.65, 0.75])
    save(as_image(glow), folder, "bar_lit")
    save(shade(flip_whole(button.crop((button.width - 200, 0, button.width, button.height))), 0.95), folder, "label")
    push = round_part(button, (72, button.height / 2), 41)
    save(push, folder, "push")
    save(shade(push, 0.72), folder, "push_down")

    key = part(pixels, body, KEY)
    print("key", key.size)
    save(shade(key, 1.1), folder, "key")
    save(shade(key, 0.68), folder, "key_down")
    lit = np.asarray(key).astype(float)
    mask = np.asarray(rounded_mask(key.size, (44, 44, key.width - 44, key.height - 44), 12)).astype(float)[..., None] / 255.0
    ochre = lit[..., :3].mean(axis=2, keepdims=True) * np.array([1.95, 1.5, 0.68])
    lit[..., :3] = lit[..., :3] * (1.0 - mask) + ochre * mask
    save(as_image(lit), folder, "key_lit")

    # Счётчик кусками, как в slice_classic.py.
    counter = part(pixels, body, COUNTER)
    print("counter", counter.size)
    middle = counter.width // 2
    save(counter.crop((0, 0, middle, counter.height)), folder, "counter_left")
    save(counter.crop((middle, 0, counter.width, counter.height)), folder, "counter_right")
    save(counter.crop((middle - 3, 0, middle + 3, counter.height)), folder, "counter_gap")
    half = counter.crop((middle, 0, middle + 95, counter.height))
    drum = Image.new("RGBA", (half.width * 2, half.height))
    drum.paste(half, (0, 0))
    drum.paste(half.transpose(Image.FLIP_LEFT_RIGHT), (half.width, 0))
    save(drum, folder, "counter_drum")

    paper = np.asarray(part(pixels, body, PAPER)).astype(float)
    inside = step(edge_distance(*paper.shape[:2]), 14, 90)[..., None]
    calm = smooth(paper[..., :3], 40, 40)
    paper[..., :3] += (calm - paper[..., :3]) * 0.35 * inside
    paper[..., :3] *= 1.0 + 0.42 * inside
    # Просвет фона в надрыве края.
    pink = np.clip(np.minimum(paper[..., 0], paper[..., 2] * 1.6) - paper[..., 1] * 1.32, 0, None)[..., None]
    paper[..., :3] = np.where(pink > 0, paper[..., 1:2] * np.array([1.2, 1.0, 0.7]), paper[..., :3])
    save(as_image(paper), folder, "paper")

    for name in OLDER:
        path = f"{folder}/classic_{name}.png"
        older = np.asarray(Image.open(path).convert("RGBA")).astype(float)
        if name != "push_down":
            older[..., :3] *= np.array([0.86, 0.78, 0.84]) if name != "tube_lit" else 1.0
            save(as_image(older), folder, name)


if __name__ == "__main__":
    main()
