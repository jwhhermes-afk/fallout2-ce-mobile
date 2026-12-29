#!/usr/bin/env python3
"""Нарезка двух листов Gemini для вида «Классика» в PNG.

python3 tools/pipboy/slice_classic.py ЛИСТ_1.jpg ЛИСТ_2.jpg files/ce.dat/art/intrface

Листы: gemini-classic-1.jpg и gemini-classic-2.jpg.

Готовые картинки начинаются с classic_, места и концы деталей на листе - ниже,
концы для растягивания должны совпадать с src/mui_classic.cc. Нужны Pillow и numpy.

Что сделано не так, как на листе:
- экраны взяты с широкого: у квадратного и у экрана в трубах стекло выпуклое,
  при растягивании его край пошёл бы волной. Стекло закрашено ровным цветом;
- просвет между трубами и стеклом закрыт тёмным;
- табличка под имя собрана из пластины с красной кнопкой: правая половина и
  её отражение, без винтов;
- горящая клавиша перекрашена в охру активной вкладки, у стеклянных клавиш
  убрано пятно света в середине: при повторе оно стало бы узором;
- тумблеры положены набок, рычаг вправо - включено: места в строке по высоте
  мало;
- у дискеты закрашены сквозное отверстие и выдавленная стрелка.
"""

import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from slice_ui import cut, edge_distance, level, rounded_mask, smooth, step

# Места на листе (2304x1728).
PANEL = (10, 10, 760, 742)
SCREEN = (1546, 396, 2294, 742)
PIPES = (10, 758, 760, 1366)
NAMEPLATE = (786, 770, 1518, 1016)
TAB = (1546, 786, 1914, 1000)
TAB_OFF = (1926, 786, 2294, 1000)
PAPER = (780, 1048, 1524, 1716)
BUTTON = (1550, 1050, 1910, 1218)
COUNTER = (38, 1414, 422, 1690)
CONNECTOR = (1730, 1426, 2106, 1554)

# Второй лист (2304x1728), высота готовой картинки (0 - как на листе).
PARTS_2 = [
    ("switch_on", (64, 64, 250, 368), 0), ("switch_off", (284, 64, 470, 368), 0),
    ("slider_groove", (540, 132, 1242, 292), 0), ("slider_knob", (804, 320, 976, 412), 0),
    ("knob", (1304, 116, 1510, 322), 160),
    ("key", (1600, 132, 1906, 314), 0), ("key_down", (1934, 132, 2242, 314), 0),
    ("glass", (64, 484, 294, 712), 0), ("glass_down", (324, 484, 558, 712), 0),
    ("tray", (648, 478, 892, 716), 0), ("tray_lit", (916, 478, 1158, 716), 0),
    ("lamp_green", (1252, 540, 1370, 656), 96), ("lamp_amber", (1388, 540, 1506, 656), 96),
    ("lamp_red", (1524, 540, 1640, 656), 96), ("lamp_off", (1660, 540, 1774, 656), 96),
    ("push", (1860, 512, 2036, 684), 0), ("push_down", (2064, 512, 2238, 684), 0),
    ("gauge", (456, 812, 870, 1228), 320), ("needle", (950, 884, 1016, 1150), 200),
    ("tube", (1144, 812, 2240, 1000), 0), ("tube_lit", (1144, 1036, 2240, 1228), 0),
    ("speaker", (468, 1304, 854, 1690), 280), ("disk", (916, 1308, 1282, 1688), 256),
]
SAME_SIZE = [("switch_on", "switch_off"), ("key", "key_down"), ("glass", "glass_down"), ("tray", "tray_lit"),
             ("lamp_green", "lamp_amber", "lamp_red", "lamp_off"), ("push", "push_down"), ("tube", "tube_lit")]
# Стекло стеклянной клавиши и дно ячейки: отступ от края детали.
GLASS_KEY_RIM = 28
# Где кончаются оправы трубки, доля ширины.
TUBE_END = 0.122

GLASS_COLOR = np.array([5.0, 15.0, 8.0])


def part(pixels, body, box):
    left, top, right, bottom = box
    inside = body[top:bottom, left:right]
    rows = np.flatnonzero(inside.sum(axis=1) > 6)
    columns = np.flatnonzero(inside.sum(axis=0) > 6)
    return cut(pixels, body, (left + columns[0], top + rows[0], left + columns[-1] + 1, top + rows[-1] + 1))


def save(image, folder, name):
    image.save(f"{folder}/classic_{name}.png", optimize=True)
    print(f"classic_{name}.png {image.width}x{image.height}")


def flat_glass(image, inset, radius, fade):
    """Ровное стекло внутри рамки, темнее у края."""
    box = (inset[0], inset[1], image.width - inset[2], image.height - inset[3])
    mask = np.asarray(rounded_mask(image.size, box, radius)).astype(float)[..., None] / 255.0
    pixels = np.asarray(image).astype(float)
    distance = np.zeros((image.height, image.width))
    distance[box[1]:box[3], box[0]:box[2]] = edge_distance(box[3] - box[1], box[2] - box[0], 8.0)
    glass = GLASS_COLOR * (0.35 + 0.65 * step(distance, 0, fade))[..., None]
    pixels[..., :3] = pixels[..., :3] * (1.0 - mask) + glass * mask
    return Image.fromarray(np.clip(pixels, 0, 255).astype("uint8"))


def plain_key(plate):
    """Пластина без красной кнопки и винтов."""
    half = plate.crop((plate.width - plate.width // 2 + 6, 0, plate.width, plate.height))
    pixels = np.asarray(half).astype(float)
    # Винты закрываются кусками соседнего металла с мягким краем.
    size = 23
    y, x = np.mgrid[-size:size + 1, -size:size + 1]
    soft = 1.0 - step(np.sqrt(x * x + y * y), size * 0.72, size)[..., None]
    for middle_y, source_y in ((27, 62), (half.height - 28, half.height - 63)):
        middle_x = half.width - 29
        source_x = half.width - 62
        source = pixels[source_y - size:source_y + size + 1, source_x - size:source_x + size + 1, :3].copy()
        target = pixels[middle_y - size:middle_y + size + 1, middle_x - size:middle_x + size + 1, :3]
        shape = target.shape
        # У самой кромки пластины фаска остаётся своей.
        rows = np.minimum(np.arange(middle_y - size, middle_y + size + 1), half.height - 1 - np.arange(middle_y - size, middle_y + size + 1))
        columns = half.width - 1 - np.arange(middle_x - size, middle_x + size + 1)
        keep = step(np.minimum(rows[:, None], columns[None, :]), 9, 14)[..., None]
        amount = soft[:shape[0], :shape[1]] * keep
        target[:] = target * (1.0 - amount) + source * amount
    half = Image.fromarray(np.clip(pixels, 0, 255).astype("uint8"))
    whole = Image.new("RGBA", (half.width * 2, half.height))
    whole.paste(half.transpose(Image.FLIP_LEFT_RIGHT), (0, 0))
    whole.paste(half, (half.width, 0))
    return whole


def quiet(image, end, amount):
    """Мельче пятна в середине: под надписью и при повторе."""
    pixels = np.asarray(image).astype(float)
    inside = step(edge_distance(image.height, image.width), end * 0.5, end)[..., None] * amount
    pixels[..., :3] += (smooth(pixels[..., :3], 12, 12) - pixels[..., :3]) * inside
    return Image.fromarray(np.clip(pixels, 0, 255).astype("uint8"))


def shade(image, factor):
    pixels = np.asarray(image).astype(float)
    pixels[..., :3] = np.clip(pixels[..., :3] * factor, 0, 255)
    return Image.fromarray(pixels.astype("uint8"))


def mean_color(image):
    pixels = np.asarray(image).astype(float)
    y, x = image.height // 4, image.width // 4
    return pixels[y:-y, x:-x, :3].mean(axis=(0, 1))


def round_part(image, center, radius):
    box = [round(value) for value in (center[0] - radius, center[1] - radius, center[0] + radius, center[1] + radius)]
    core = image.crop(box).convert("RGBA")
    mask = Image.new("L", (core.width * 4, core.height * 4), 0)
    ImageDraw.Draw(mask).ellipse((4, 4, mask.width - 5, mask.height - 5), fill=255)
    core.putalpha(mask.resize(core.size, Image.LANCZOS))
    return core


def even_rings(image, rim, factor):
    """Стекло без пятна света: яркость зависит только от расстояния до края."""
    pixels = np.asarray(image).astype(float)
    face = pixels[rim:-rim, rim:-rim, :3]
    distance = np.clip(edge_distance(*face.shape[:2], 6.0), 0, 30).astype(int)
    rings = np.array([face[distance == ring].mean(axis=0) for ring in range(31)])
    pixels[rim:-rim, rim:-rim, :3] = np.clip(smooth(rings[:, None], 0, 2)[:, 0][distance] * factor, 0, 255)
    return Image.fromarray(pixels.astype("uint8"))


def counter(image, folder):
    """Окошко счётчика кусками, как в slice_parts.py: край с первым барабаном,
    средний барабан, край с последним."""
    window = image.crop((52, 34, image.width - 52, image.height - 34))
    middle = window.width // 2
    save(window.crop((0, 0, middle, window.height)), folder, "counter_left")
    save(window.crop((middle, 0, window.width, window.height)), folder, "counter_right")
    save(window.crop((middle - 3, 0, middle + 3, window.height)), folder, "counter_gap")
    # Средний: правый барабан от перегородки и отражение его половины, чтобы
    # с обеих сторон была перегородка.
    half = window.crop((middle, 0, middle + 57, window.height))
    drum = Image.new("RGBA", (half.width * 2, window.height))
    drum.paste(half, (0, 0))
    drum.paste(half.transpose(Image.FLIP_LEFT_RIGHT), (half.width, 0))
    save(drum, folder, "counter_drum")


def fix_disk(image):
    """Без сквозного отверстия и стрелки."""
    pixels = np.asarray(image).copy()
    width, height = image.size
    alpha = pixels[..., 3]
    hole = (slice(round(height * 0.85), round(height * 0.95)), slice(round(width * 0.89), round(width * 0.98)))
    pixels[hole] = (22, 22, 20, 255)
    # Стрелка закрывается пластиком под ней.
    top, bottom = round(height * 0.05), round(height * 0.17)
    left, right = round(width * 0.015), round(width * 0.095)
    pixels[top:bottom, left:right, :3] = pixels[bottom + 4:bottom * 2 - top + 4, left:right, :3]
    alpha[top:bottom, left + 4:right] = 255
    return Image.fromarray(pixels)


def second_sheet(path, folder, ochre_color):
    pixels = np.asarray(Image.open(path).convert("RGB"))
    values = pixels.astype(int)
    body = np.minimum(values[..., 0], values[..., 2]) - values[..., 1] < 60
    images = {name: part(pixels, body, box) for name, box, _ in PARTS_2}
    for first, *others in SAME_SIZE:
        for name in others:
            images[name] = images[name].resize(images[first].size, Image.LANCZOS)

    for name in ("switch_on", "switch_off"):
        images[name] = images[name].transpose(Image.ROTATE_270)
    for name in ("key", "key_down"):
        images[name] = quiet(images[name], 56, 0.6)
    images["key_down"] = shade(images["key_down"], 0.85)
    # Горит только сама клавиша, гнездо остаётся тёмным.
    lit = shade(images["key"], ochre_color / mean_color(images["key"]) * 1.35)
    mask = rounded_mask(lit.size, (24, 23, lit.width - 25, lit.height - 24), 14)
    images["key_lit"] = Image.composite(lit, images["key"], mask)
    glass = images["glass"]
    images["glass_lit"] = even_rings(glass, GLASS_KEY_RIM, np.array([0.75, 1.15, 0.8]))
    images["glass"] = even_rings(glass, GLASS_KEY_RIM, 0.62)
    images["glass_down"] = even_rings(images["glass_down"], GLASS_KEY_RIM, 0.55)
    tube_lit = images["tube_lit"]
    end = round(tube_lit.width * TUBE_END)
    images["tube_lit"] = tube_lit.crop((end, 0, tube_lit.width - end, tube_lit.height))
    images["disk"] = fix_disk(images["disk"])
    for name in ("lamp_green", "lamp_amber", "lamp_red", "lamp_off"):
        lamp = images[name]
        images[name] = round_part(lamp, (lamp.width / 2, lamp.height / 2), min(lamp.size) / 2 * 0.86)

    heights = {name: height for name, _, height in PARTS_2}
    for name, image in images.items():
        height = heights.get(name, 0)
        if name == "gauge":
            save(round_part(image, (image.width / 2, image.height / 2), image.width / 2 * 0.86).resize((128, 128), Image.LANCZOS), folder, "gauge_small")
        if height:
            image = image.resize((round(image.width * height / image.height), height), Image.LANCZOS)
        save(image, folder, name)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    folder = sys.argv[3]
    sheet = Image.open(sys.argv[1]).convert("RGB")
    pixels = np.asarray(sheet)
    values = pixels.astype(int)
    body = np.minimum(values[..., 0], values[..., 2]) - values[..., 1] < 100

    save(level(part(pixels, body, PANEL), 90, 60), folder, "panel")
    save(level(part(pixels, body, NAMEPLATE), 95, 60), folder, "nameplate")
    paper = part(pixels, body, PAPER)
    save(level(quiet(paper, 120, 0.35), 100, 50), folder, "paper")

    # Экран с винтами и тот же без внешней рамки.
    screen = part(pixels, body, SCREEN)
    screen = flat_glass(screen, (71, 66, 70, 62), 12, 24)
    save(level(screen, 110, 60), folder, "screen")
    thin = screen.crop((36, 30, screen.width - 36, screen.height - 28))
    thin.putalpha(rounded_mask(thin.size, (0, 0, thin.width - 1, thin.height - 1), 26))
    save(level(thin, 74, 40), folder, "screen_thin")

    # Трубы: стекло и тёмный просвет подложены под них.
    pipes = part(pixels, body, PIPES)
    metal = pipes.copy()
    inside = Image.new("L", pipes.size, 0)
    ImageDraw.Draw(inside).rectangle((44, 44, pipes.width - 45, pipes.height - 45), fill=255)
    # Угольники заходят внутрь: в углах граница по самому листу.
    alpha = np.asarray(pipes.getchannel("A")).copy()
    luma = np.asarray(pipes.convert("L"))
    hole = np.asarray(inside) > 0
    ends = 102
    y, x = np.mgrid[0:pipes.height, 0:pipes.width]
    corner = (np.minimum(x, x[:, ::-1]) < ends) & (np.minimum(y, y[::-1]) < ends)
    elbow = corner & (np.minimum(np.minimum(x, x[:, ::-1]), np.minimum(y, y[::-1])) < 62)
    glass = hole & ~elbow
    glass |= hole & elbow & (alpha < 250)
    alpha[glass] = 0
    metal.putalpha(Image.fromarray(alpha))
    under = Image.new("RGBA", pipes.size, (0, 0, 0, 255))
    under = flat_glass(under, (30, 30, 30, 30), 20, 46)
    under.putalpha(rounded_mask(pipes.size, (22, 22, pipes.width - 23, pipes.height - 23), 34))
    under.alpha_composite(metal)
    save(level(under, 112, 50), folder, "screen_pipes")

    # Табличка под имя.
    label = shade(quiet(plain_key(part(pixels, body, BUTTON)), 34, 0.55), 0.85)
    save(label, folder, "label")

    # Вкладки: верх со скошенными боками, без нижней части папки.
    for name, box in (("tab_lit", TAB), ("tab", TAB_OFF)):
        tab = part(pixels, body, box)
        tab = quiet(tab.crop((16, 0, tab.width - 16, 72)), 20, 0.4)
        # Активная светлее, чем на листе: надпись на ней тёмная.
        save(shade(tab, 1.5) if name == "tab_lit" else tab, folder, name)

    counter(part(pixels, body, COUNTER), folder)
    save(part(pixels, body, CONNECTOR), folder, "connector")

    second_sheet(sys.argv[2], folder, mean_color(part(pixels, body, TAB)))


if __name__ == "__main__":
    main()
