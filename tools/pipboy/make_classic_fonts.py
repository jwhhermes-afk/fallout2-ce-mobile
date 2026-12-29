# Fonts of the classic look from Oswald (SIL OFL 1.1): OUT_DIR gets
# ClassicEngraved.ttf (heavy, narrow, capitals only: small letters look the same) and
# ClassicTitle.ttf (narrower, both cases).
# usage: make_classic_fonts.py Oswald[wght].ttf OUT_DIR
import sys
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools.subset import Subsetter, Options
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.recordingPen import DecomposingRecordingPen

RANGES = [(0x20, 0x7F), (0xA0, 0x180), (0x400, 0x460), (0x490, 0x492), (0x2010, 0x2028), (0x2030, 0x203B), (0x20AC, 0x20AD), (0x2116, 0x2117), (0x2122, 0x2123), (0x2212, 0x2213)]

def make(source, out, name, weight, width, capitals):
    font = instantiateVariableFont(TTFont(source), {"wght": weight})
    options = Options()
    options.layout_features = []
    options.name_IDs = ["*"]
    options.hinting = False
    subsetter = Subsetter(options)
    subsetter.populate(unicodes=[c for a, b in RANGES for c in range(a, b)])
    subsetter.subset(font)
    glyphs = font.getGlyphSet()
    drawn = {}
    for glyph in font.getGlyphOrder():
        record = DecomposingRecordingPen(glyphs)
        glyphs[glyph].draw(record)
        pen = TTGlyphPen(None)
        record.replay(TransformPen(pen, (width, 0, 0, 1, 0, 0)))
        drawn[glyph] = pen.glyph()
    for glyph, shape in drawn.items():
        font["glyf"][glyph] = shape
        advance, bearing = font["hmtx"][glyph]
        font["hmtx"][glyph] = (round(advance * width), round(bearing * width))
    if capitals:
        for table in font["cmap"].tables:
            for code in list(table.cmap):
                upper = chr(code).upper()
                if len(upper) == 1 and ord(upper) in table.cmap:
                    table.cmap[code] = table.cmap[ord(upper)]
    for table in ("GSUB", "GPOS", "GDEF", "STAT", "DSIG"):
        if table in font:
            del font[table]
    for record in font["name"].names:
        if record.nameID in (1, 3, 4, 6, 16):
            record.string = name
    font.save(out)

if __name__ == "__main__":
    make(sys.argv[1], sys.argv[2] + "/ClassicEngraved.ttf", "ClassicEngraved", 700, 0.80, True)
    make(sys.argv[1], sys.argv[2] + "/ClassicTitle.ttf", "ClassicTitle", 500, 0.66, False)
