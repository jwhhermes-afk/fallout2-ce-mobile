# Перекодирует русский текст и шрифты Fallout 2 из CP866 в Windows-1251
# для fallout2-ce-mobile. Исходные master.dat и patch000.dat не меняются:
# результат пишется в отдельный patchNNN.dat (удали его, чтобы отменить).
import os, re, struct, sys, time, zlib

MARK = "text\\rus1251.txt"
UP = lambda c: bytes([c]).decode("cp866")

# Байт CP866 -> байт CP1251, только русские буквы и знак номера.
TO = {c: UP(c).encode("cp1251")[0]
      for c in list(range(0x80, 0xB0)) + list(range(0xE0, 0xF8)) + [0xFC]}
TABLE = bytes(TO.get(i, i) for i in range(256))
# Знаки, которых в шрифте CP866 нет: рисуем похожими.
SUBST = {0x95: "*", 0x96: "-", 0x97: "-", 0xAB: '"', 0xBB: '"', 0x84: '"',
         0x93: '"', 0x94: '"', 0x91: "'", 0x92: "'", 0x85: ".", 0xA0: " "}
PAIRS = [(a, b) for a, b in zip("АВЕКМНОРСТХаеорсх", "ABEKMHOPCTXaeopcx")]


def read_dat(path):
    f = open(path, "rb")
    size = os.path.getsize(path)
    f.seek(size - 8)
    tree, total = struct.unpack("<II", f.read(8))
    if total > size or tree > size:
        raise ValueError("не похож на архив Fallout 2")
    f.seek(size - 8 - tree)
    t = f.read(tree)
    n, p, items = struct.unpack_from("<I", t)[0], 4, []
    for _ in range(n):
        k = struct.unpack_from("<I", t, p)[0]
        name = t[p + 4:p + 4 + k].decode("latin1")
        p += 4 + k
        c, real, packed, off = struct.unpack_from("<BIII", t, p)
        p += 13
        items.append((name, c, real, packed, size - total + off))

    def get(it):
        f.seek(it[4])
        d = f.read(it[3])
        return zlib.decompress(d) if it[1] == 1 else d
    return items, get


def write_dat(path, files):
    # Игра ищет файлы двоичным поиском без учёта регистра.
    out, tree = bytearray(), bytearray(struct.pack("<I", len(files)))
    for name in sorted(files, key=lambda s: s.lower()):
        d = files[name]
        z = zlib.compress(d, 9)
        c = 1 if len(z) < len(d) else 0
        b = z if c else d
        n = name.encode("latin1")
        tree += struct.pack("<I", len(n)) + n
        tree += struct.pack("<BIII", c, len(d), len(b), len(out))
        out += b
    total = len(out) + len(tree) + 8
    with open(path, "wb") as f:
        f.write(out + tree + struct.pack("<II", len(tree), total))


def votes(d):
    a = sum(0x80 <= c <= 0xAF for c in d)
    b = sum(0xC0 <= c <= 0xDF or 0xF2 <= c for c in d)
    return a, b


def kind(name):
    n = name.lower()
    if re.search(r"(^|\\)font\d+\.(aaf|fon)$", n):
        return "font"
    if n.startswith("text\\") and n.endswith((".msg", ".txt", ".sve")):
        return "text"
    if n.startswith("premade\\") and n.endswith(".bio"):
        return "text"
    if n.startswith("premade\\") and n.endswith(".gcd"):
        return "gcd"


def load_font(name, d):
    if name.lower().endswith(".aaf"):
        if d[:4] != b"AAFF":
            return None
        g = []
        for i in range(256):
            w, h, o = struct.unpack_from(">hhi", d, 12 + i * 8)
            g.append((w, h, d[2060 + o:2060 + o + w * h]))
        return g
    n, h = struct.unpack_from("<ii", d)
    if not 0 < n <= 256:
        return None
    g = []
    for i in range(n):
        w, o = struct.unpack_from("<ii", d, 20 + i * 8)
        o += 20 + n * 8
        g.append((w, h, d[o:o + (w + 7) // 8 * h]))
    return g


def save_font(name, d, g):
    info, data = bytearray(), bytearray()
    aaf = name.lower().endswith(".aaf")
    for w, h, px in g:
        info += struct.pack(">hhi", w, h, len(data)) if aaf else struct.pack("<ii", w, len(data))
        data += px
    if aaf:
        return d[:12] + bytes(info) + bytes(data)
    return struct.pack("<i", len(g)) + d[4:20] + bytes(info) + bytes(data)


def looks(g, enc):
    same = known = 0
    for r, l in PAIRS:
        i = r.encode(enc)[0]
        if i < len(g) and g[i][0] > 0 and any(g[i][2]):
            known += 1
            same += g[i] == g[ord(l)]
    return same, known


def fix_font(g):
    g = list(g) + [(0, g[0][1], b"")] * (256 - len(g))
    new = list(g)
    for i in range(0x80, 0x100):
        new[i] = g[ord(SUBST[i])] if i in SUBST else g[ord("?")]
    for a, b in TO.items():
        new[b] = g[a]
    return new


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    if not os.path.isfile(os.path.join(root, "master.dat")):
        root = os.path.join(root, "Fallout2")
    if not os.path.isfile(os.path.join(root, "master.dat")):
        sys.exit("Не нашёл master.dat. Положи этот файл в папку Fallout2, рядом с master.dat.")
    print("Папка игры:", root)

    sources, target = ["master.dat", "critter.dat"], None
    for i in range(1000):
        p = "patch%03d.dat" % i
        if not os.path.isfile(os.path.join(root, p)):
            target = p
            break
        if any(it[0] == MARK for it in read_dat(os.path.join(root, p))[0]):
            target = p  # прошлый результат этого же скрипта
            break
        sources.append(p)

    found = {}
    for s in sources:
        path = os.path.join(root, s)
        if not os.path.isfile(path):
            continue
        items, get = read_dat(path)
        n = 0
        for it in items:
            if kind(it[0]):
                found[it[0].lower()] = (it[0], get(it))
                n += 1
        print("  %s: файлов %d, из них текста и шрифтов %d" % (s, len(items), n))

    # Файлы россыпью в data игра читает раньше архивов.
    loose = {}
    base = os.path.join(root, "data")
    for d, _, names in os.walk(base):
        for f in names:
            p = os.path.join(d, f)
            name = os.path.relpath(p, base).replace("/", "\\")
            if kind(name):
                loose[p] = (name, open(p, "rb").read())
    if loose:
        print("  россыпью в data: %d" % len(loose))

    everything = list(found.values()) + list(loose.values())
    a = b = 0
    for name, d in everything:
        if kind(name) == "text":
            x, y = votes(d)
            a, b = a + x, b + y
    print("Русских букв в CP866: %d, в CP1251: %d" % (a, b))
    if a < 500 or a <= b:
        sys.exit("Текст не в CP866, перекодировать нечего. Пришли этот вывод в чат.")

    stat = {"text": 0, "font": 0, "gcd": 0}

    def convert(name, d):
        k = kind(name)
        if k == "text":
            x, y = votes(d)
            if y > x:
                return d
            stat[k] += any(c > 127 for c in d)
            return d.translate(TABLE)
        if k == "gcd":
            if len(d) != 432:
                return d
            stat[k] += 1
            return d[:372] + d[372:404].translate(TABLE) + d[404:]
        g = load_font(name, d)
        if g is None:
            return d
        old, new = looks(g, "cp866"), looks(g, "cp1251")
        ready = new[0] >= 6 and new[0] > old[0]
        print("  %s: символов %d, похоже на CP866 %d/%d, на CP1251 %d/%d%s"
              % ((name, len(g)) + old + new + (" - уже готов" if ready else "",)))
        if ready or len(g) <= 128:
            return d
        stat[k] += 1
        return save_font(name, d, fix_font(g))

    out = {}
    for name, d in found.values():
        out[name] = convert(name, d)
    # В настройках будет language=russian: кладём текст и под этим именем.
    have = {n.lower() for n in out}
    for name in list(out):
        if name.lower().startswith("text\\english\\"):
            rus = "text\\russian\\" + name[13:]
            if rus.lower() not in have:
                out[rus] = out[name]
    out[MARK] = b"cp866 -> cp1251"

    backup = os.path.join(os.path.dirname(os.path.abspath(root)), "Fallout2-backup")

    def keep(path, d):
        p = os.path.join(backup, os.path.relpath(path, root))
        if not os.path.exists(p):
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "wb").write(d)

    for p, (name, d) in loose.items():
        new = convert(name, d)
        if new != d:
            keep(p, d)
            open(p, "wb").write(new)

    write_dat(os.path.join(root, target), out)

    cfg = os.path.join(root, "fallout2.cfg")
    raw = open(cfg, "rb").read() if os.path.isfile(cfg) else b"[system]\n"
    text = raw.decode("latin1").replace("\r\n", "\n")
    text = re.sub(r"(?mi)^[ \t]*language[ \t]*=.*\n?", "", text)
    if not re.search(r"(?mi)^\[system\]", text):
        text += "\n[system]\n"
    text = re.sub(r"(?mi)^(\[system\][ \t]*)$", r"\1\nlanguage=russian", text, count=1)
    keep(cfg, raw)
    open(cfg, "wb").write(text.encode("latin1"))

    print("Готово: текстов %d, шрифтов %d, персонажей %d" % (stat["text"], stat["font"], stat["gcd"]))
    print("Создан %s, в fallout2.cfg записано language=russian" % target)


main()
