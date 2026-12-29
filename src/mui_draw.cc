#include "mui_draw.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <tuple>

#include <string.h>

#include <lodepng.h>

#include "art.h"
#include "card_art.h"
#include "color.h"
#include "db.h"
#include "debug.h"
#include "font_manager.h"
#include "game_charset.h"
#include "mui_classic.h"
#include "mui_icons.h"
#include "mui_nine_patch.h"
#include "settings.h"
#include "svga.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

namespace fallout {

static bool readPng(const char* path, MuiImage& image);

namespace {

    // Fonts shipped in ce.dat: the classic one (Fallout Classic Dialog, the
    // game's dialog font redrawn, MIT, fonts/FalloutClassicDialog-LICENSE.txt)
    // and the modern one (PT Mono, OFL, fonts/OFL.txt). Characters the
    // classic one lacks come from the modern one. The classic look's letters
    // on metal and paper: Oswald made narrower (OFL, fonts/Oswald-OFL.txt,
    // tools/pipboy/make_classic_fonts.py).
    constexpr const char* kFontPaths[] = {
        "fonts\\FalloutClassicDialog.ttf",
        "fonts\\PTM55FT.ttf",
        "fonts\\ClassicEngraved.ttf",
        "fonts\\ClassicTitle.ttf",
    };
    constexpr int kFontCount = sizeof(kFontPaths) / sizeof(kFontPaths[0]);
    constexpr int kModernFont = 1;
    constexpr int kEngravedFont = 2;
    constexpr int kTitleFont = 3;

    // The classic font's glyphs at this much of a size in a Cyrillic game:
    // its Russian texts run 8% wider than PT Mono's (the UI's 11%), Latin
    // ones as wide (English, German, French, Polish: 0-2%), so it takes
    // about the same room (a bit less, chosen on the phone). The line stays
    // the size's.
    constexpr float kClassicCyrillicScale = 0.9f;

    // Glyph ranges packed into atlases: ASCII, Latin-1, Latin Extended-A,
    // Cyrillic, general punctuation, currency and letterlike symbols.
    struct GlyphRange {
        int first;
        int count;
    };

    constexpr GlyphRange kGlyphRanges[] = {
        { 0x20, 0x7F - 0x20 },
        { 0xA0, 0x180 - 0xA0 },
        { 0x400, 0x460 - 0x400 },
        { 0x490, 2 },
        { 0x2010, 0x2027 - 0x2010 + 1 },
        { 0x2030, 0x203A - 0x2030 + 1 },
        { 0x20AC, 1 },
        { 0x2116, 1 },
        { 0x2122, 1 },
        { 0x2212, 1 },
    };

    constexpr int kRangeCount = sizeof(kGlyphRanges) / sizeof(kGlyphRanges[0]);

    struct FontAtlas {
        SDL_Texture* texture = nullptr;
        int width = 0;
        int height = 0;
        std::vector<stbtt_packedchar> chars[kRangeCount];
        float ascent = 0.0f;
        float lineHeight = 0.0f;
    };

    SDL_Renderer* gRenderer = nullptr;

    struct Font {
        std::vector<unsigned char> data;
        stbtt_fontinfo info;
        bool loaded = false;
        bool failed = false;
    };

    Font gFonts[kFontCount];

    // `[touch] font` the atlases are made with, the classic font's scale.
    int gFontChoice = 0;
    float gClassicScale = 1.0f;

    // Letters on metal are this much larger than the text's size: they are
    // narrow, and their line has room.
    constexpr float kEngravedScale = 1.5f;

    MuiFace gFace = MuiFace::Screen;

    // By face (or `kDots`) and pixel size.
    constexpr int kDots = 100;
    std::map<std::pair<int, int>, std::unique_ptr<FontAtlas>> gAtlases;

    std::vector<SDL_Rect> gClipStack;

    struct ArtTexture {
        SDL_Texture* texture = nullptr;
        int width = 0;
        int height = 0;
        unsigned int paletteVersion = 0;
        // Art textures: `artCacheGeneration` when made.
        unsigned int artGeneration = 0;
        // The art isn't there (not looked up again).
        bool missing = false;
    };

    // By fid and frame.
    std::map<std::pair<int, int>, ArtTexture> gArtTextures;

    // Painted pictures by fid.
    // Named FRMs all have the same empty FID. Own the path in the key and
    // include its object type (relative interface path vs full asset path).
    std::map<std::tuple<int, int, std::string>, ArtTexture> gPictureTextures;

    // Line drawings (skilldex pictures) by fid.
    std::map<int, ArtTexture> gLineArtTextures;
    // `cardArtVersion` they were made at.
    unsigned int gLineArtVersion = 0;

    struct IndexedTexture {
        ArtTexture base;
        unsigned int version = 0;
    };
    std::map<std::string, IndexedTexture> gIndexedTextures;

    // PNG by path: the picture and its halvings, for drawing it much smaller
    // than it is. Empty - it can't be read (not tried again).
    struct PngTexture {
        std::vector<SDL_Texture*> levels;
        int width = 0;
        int height = 0;
    };
    std::map<std::string, PngTexture> gPngTextures;

    unsigned char gPalette[768];
    unsigned int gPaletteVersion = 0;
    unsigned int gPaletteCheckFrame = 0;
    unsigned int gFrame = 0;

    std::vector<SDL_Vertex> gVertices;

    float gLayerAlpha = 1.0f;

    // The scene fade (`muiSceneFadeBegin`).
    constexpr unsigned int kSceneFadeInMs = 250;
    float gSceneAlpha = 1.0f;
    float gSceneFrom = 1.0f;
    float gSceneTo = 1.0f;
    unsigned int gSceneStart = 0;
    unsigned int gSceneDuration = 0;
    // Black after a fade, waiting for something to fade in.
    bool gSceneWaiting = false;
    bool gSceneReleased = false;

    Uint8 layered(Uint8 alpha)
    {
        return static_cast<Uint8>(alpha * gLayerAlpha * gSceneAlpha);
    }

    Font* loadFont(int index)
    {
        Font& font = gFonts[index];
        if (font.loaded) {
            return &font;
        }

        if (font.failed) {
            return nullptr;
        }

        const char* path = kFontPaths[index];
        File* stream = fileOpen(path, "rb");
        if (stream == nullptr) {
            debugPrint("MUI: can't open font %s\n", path);
            font.failed = true;
            return nullptr;
        }

        int size = fileGetSize(stream);
        font.data.resize(size);
        size_t read = fileRead(font.data.data(), 1, size, stream);
        fileClose(stream);

        if (static_cast<int>(read) != size || !stbtt_InitFont(&font.info, font.data.data(), stbtt_GetFontOffsetForIndex(font.data.data(), 0))) {
            debugPrint("MUI: can't read font %s\n", path);
            font.failed = true;
            return nullptr;
        }

        font.loaded = true;
        return &font;
    }

    // The chosen font, the modern one when the classic one can't be read.
    Font* mainFont()
    {
        Font* font = loadFont(gFontChoice == 1 ? kModernFont : 0);
        return font != nullptr ? font : loadFont(kModernFont);
    }

    // The classic dialog font is drawn on the 1998 font's grid: 10 dots an em
    // high, 20 half dots an em wide. Its smooth glyphs in the atlas become
    // those dots, at whatever size.
    void makeDots(const Font& font, const stbtt_packedchar& glyph, int codepoint, float glyphSize, std::vector<unsigned char>& pixels, int dimension)
    {
        int unitsPerEm = font.data[font.info.head + 18] * 256 + font.data[font.info.head + 19];
        float scaleX = 20.0f / unitsPerEm;
        float scaleY = 10.0f / unitsPerEm;
        int width;
        int height;
        int left;
        int top;
        unsigned char* dots = stbtt_GetCodepointBitmap(&font.info, scaleX, scaleY, codepoint, &width, &height, &left, &top);
        if (dots == nullptr) {
            return;
        }

        float em = stbtt_ScaleForPixelHeight(&font.info, glyphSize) * unitsPerEm;
        // Half dots a texel (they are half a pixel wide), dots a pixel.
        float stepX = 20.0f / em * 0.5f;
        float stepY = 10.0f / em;
        auto on = [&](int x, int y) {
            return x >= 0 && x < width && y >= 0 && y < height && dots[y * width + x] >= 110;
        };
        for (int y = glyph.y0; y < glyph.y1; y++) {
            float from = (glyph.yoff + (y - glyph.y0)) * stepY - top;
            int row = static_cast<int>(std::floor(from));
            float lower = std::clamp((from + stepY - (row + 1)) / stepY, 0.0f, 1.0f);
            for (int x = glyph.x0; x < glyph.x1; x++) {
                float fromX = (glyph.xoff * 2.0f + (x - glyph.x0)) * stepX - left;
                int column = static_cast<int>(std::floor(fromX));
                float further = std::clamp((fromX + stepX - (column + 1)) / stepX, 0.0f, 1.0f);
                float cover = (on(column, row) * (1.0f - further) + on(column + 1, row) * further) * (1.0f - lower)
                    + (on(column, row + 1) * (1.0f - further) + on(column + 1, row + 1) * further) * lower;
                pixels[static_cast<size_t>(y) * dimension + x] = static_cast<unsigned char>(cover * 255.0f);
            }
        }
        stbtt_FreeBitmap(dots, nullptr);
    }

    // Old paint for the letters on metal (`classic_paint.png`).
    MuiImage gPaint;
    bool gPaintLoaded = false;

    // The game's own font of the yellow labels (`font3.aaf`, 103 for the
    // game), read on the device: capitals of 1998 made as large as [size]'s
    // letters of the font that stands in for the ones it lacks.
    struct LabelFont {
        // Row under the letters, from the line's top; letters' rows.
        int baseline = 0;
        int rows = 0;
        int maxHeight = 0;
        int letterSpacing = 0;
        int wordSpacing = 0;
        // Letter it is measured by.
        unsigned char sample = 0;
        bool found = false;
    };
    constexpr int kLabelFont = 3;

    LabelFont labelFont()
    {
        LabelFont font;
        int width;
        int height;
        const unsigned char* dots;
        if (!interfaceFontGetSpacing(kLabelFont, &font.maxHeight, &font.letterSpacing, &font.wordSpacing)) {
            return font;
        }
        // A translation may have no Latin letters.
        font.sample = 'H';
        if (!interfaceFontGetGlyph(kLabelFont, font.sample, &width, &height, &dots)) {
            font.sample = gameCharsetEncode(0x41D);
            if (font.sample == 0 || !interfaceFontGetGlyph(kLabelFont, font.sample, &width, &height, &dots)) {
                return font;
            }
        }
        int first = -1;
        int last = -1;
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                if (dots[y * width + x] > 1) {
                    first = first == -1 ? y : first;
                    last = y;
                }
            }
        }
        if (first == -1 || last - first < 6) {
            return font;
        }
        font.baseline = font.maxHeight - height + last + 1;
        font.rows = last - first + 1;
        font.found = true;
        return font;
    }

    int capitalOf(int codepoint)
    {
        if ((codepoint >= 'a' && codepoint <= 'z') || (codepoint >= 0xE0 && codepoint <= 0xFE && codepoint != 0xF7) || (codepoint >= 0x430 && codepoint <= 0x44F)) {
            return codepoint - 0x20;
        }
        if (codepoint >= 0x450 && codepoint <= 0x45F) {
            return codepoint - 0x50;
        }
        if ((codepoint >= 0x100 && codepoint <= 0x137) || (codepoint >= 0x14A && codepoint <= 0x177) || codepoint == 0x491) {
            return codepoint & ~1;
        }
        if ((codepoint >= 0x139 && codepoint <= 0x148) || (codepoint >= 0x179 && codepoint <= 0x17E)) {
            return (codepoint & 1) == 0 ? codepoint - 1 : codepoint;
        }
        return codepoint;
    }

    // Smooth contours of a small picture, its worn dots a little paler.
    float labelCover(const unsigned char* dots, int width, int height, float strongest, float x, float y)
    {
        auto at = [&](int column, int row) {
            return column >= 0 && column < width && row >= 0 && row < height ? std::min(dots[row * width + column] / strongest, 1.0f) : 0.0f;
        };
        // Cubic B-spline: soft, without steps.
        x -= 0.5f;
        y -= 0.5f;
        int column = static_cast<int>(std::floor(x));
        int row = static_cast<int>(std::floor(y));
        auto weights = [](float t, float* w) {
            w[0] = (1.0f - t) * (1.0f - t) * (1.0f - t) / 6.0f;
            w[1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
            w[2] = (-3.0f * t * t * t + 3.0f * t * t + 3.0f * t + 1.0f) / 6.0f;
            w[3] = t * t * t / 6.0f;
        };
        float across[4];
        float down[4];
        weights(x - column, across);
        weights(y - row, down);
        float shape = 0.0f;
        float paint = 0.0f;
        for (int j = 0; j < 4; j++) {
            for (int i = 0; i < 4; i++) {
                float dot = at(column + i - 1, row + j - 1);
                float weight = across[i] * down[j];
                shape += std::min(dot * 1.8f, 1.0f) * weight;
                paint += dot * weight;
            }
        }
        float edge = std::clamp((shape - 0.36f) / 0.22f, 0.0f, 1.0f);
        return edge * edge * (3.0f - 2.0f * edge) * std::clamp(0.5f + paint * 0.7f, 0.0f, 1.0f);
    }

    // The game's labels' letters in a texture of their own instead of the
    // stand-in's; false - the game has none.
    bool packLabelFont(FontAtlas& atlas, float capitalHeight, std::vector<unsigned char>& pixels)
    {
        LabelFont font = labelFont();
        if (!font.found) {
            return false;
        }

        float strongest = 1.0f;
        int width;
        int height;
        const unsigned char* dots;
        if (interfaceFontGetGlyph(kLabelFont, font.sample, &width, &height, &dots)) {
            strongest = std::max<float>(*std::max_element(dots, dots + width * height), 1.0f);
        }

        float scale = capitalHeight / font.rows;
        int dimension = atlas.width;
        // Under the letters already there: the room is asked for by the caller.
        int penX = 1;
        int penY = 1;
        int rowHeight = 0;
        std::vector<unsigned char> own(pixels.size(), 0);
        std::vector<stbtt_packedchar> made[kRangeCount];
        for (int index = 0; index < kRangeCount; index++) {
            made[index] = atlas.chars[index];
        }

        auto place = [&](int w, int h, int* x, int* y) {
            if (penX + w + 1 > dimension) {
                penX = 1;
                penY += rowHeight + 1;
                rowHeight = 0;
            }
            if (penY + h + 1 > dimension) {
                return false;
            }
            *x = penX;
            *y = penY;
            penX += w + 1;
            rowHeight = std::max(rowHeight, h);
            return true;
        };

        // Small letters are the capitals', drawn once.
        std::map<unsigned char, stbtt_packedchar> drawn;
        for (int index = 0; index < kRangeCount; index++) {
            for (int at = 0; at < kGlyphRanges[index].count; at++) {
                stbtt_packedchar& glyph = made[index][at];
                int codepoint = capitalOf(kGlyphRanges[index].first + at);
                if (codepoint == ' ') {
                    glyph.xadvance = (font.wordSpacing + font.letterSpacing) * scale;
                    continue;
                }

                unsigned char ch = codepoint < 0x80 ? static_cast<unsigned char>(codepoint) : gameCharsetEncode(codepoint);
                int x;
                int y;
                auto same = drawn.find(ch);
                if (ch != 0 && same != drawn.end()) {
                    glyph = same->second;
                    continue;
                }
                if (ch != 0 && interfaceFontGetGlyph(kLabelFont, ch, &width, &height, &dots)) {
                    int w = static_cast<int>(std::ceil((width + 2) * scale)) * 2;
                    int h = static_cast<int>(std::ceil((height + 2) * scale));
                    if (!place(w, h, &x, &y)) {
                        return false;
                    }
                    for (int j = 0; j < h; j++) {
                        for (int i = 0; i < w; i++) {
                            float cover = labelCover(dots, width, height, strongest, (i + 0.5f) * 0.5f / scale - 1.0f, (j + 0.5f) / scale - 1.0f);
                            own[static_cast<size_t>(y + j) * dimension + x + i] = static_cast<unsigned char>(cover * 255.0f);
                        }
                    }
                    glyph.xoff = -scale;
                    glyph.yoff = (font.maxHeight - height - 1 - font.baseline) * scale;
                    glyph.xadvance = (width + font.letterSpacing) * scale;
                } else {
                    // The stand-in's.
                    int w = glyph.x1 - glyph.x0;
                    int h = glyph.y1 - glyph.y0;
                    if (w <= 0 || h <= 0) {
                        continue;
                    }
                    if (!place(w, h, &x, &y)) {
                        return false;
                    }
                    for (int j = 0; j < h; j++) {
                        const unsigned char* from = &pixels[static_cast<size_t>(glyph.y0 + j) * dimension + glyph.x0];
                        std::copy(from, from + w, &own[static_cast<size_t>(y + j) * dimension + x]);
                    }
                    glyph.x0 = static_cast<unsigned short>(x);
                    glyph.y0 = static_cast<unsigned short>(y);
                    glyph.x1 = static_cast<unsigned short>(x + w);
                    glyph.y1 = static_cast<unsigned short>(y + h);
                    continue;
                }
                int w = static_cast<int>(std::ceil((width + 2) * scale)) * 2;
                int h = static_cast<int>(std::ceil((height + 2) * scale));
                glyph.x0 = static_cast<unsigned short>(x);
                glyph.y0 = static_cast<unsigned short>(y);
                glyph.x1 = static_cast<unsigned short>(x + w);
                glyph.y1 = static_cast<unsigned short>(y + h);
                glyph.xoff2 = glyph.xoff + w * 0.5f;
                glyph.yoff2 = glyph.yoff + h;
                drawn[ch] = glyph;
            }
        }

        for (int index = 0; index < kRangeCount; index++) {
            atlas.chars[index] = made[index];
        }
        pixels.swap(own);
        return true;
    }

    // The letters' alpha filled with old paint: its color (the vertex color
    // makes it ochre) and bare spots.
    void paintLetters(std::vector<Uint32>& argb, int dimension, float capitals)
    {
        if (!gPaintLoaded) {
            gPaintLoaded = true;
            readPng("art\\intrface\\classic_paint.png", gPaint);
        }
        if (gPaint.width == 0) {
            return;
        }

        // About three letters high.
        float scale = gPaint.height / (capitals * 3.2f);
        for (int y = 0; y < dimension; y++) {
            int row = static_cast<int>(y * scale) % gPaint.height;
            for (int x = 0; x < dimension; x++) {
                Uint32& pixel = argb[static_cast<size_t>(y) * dimension + x];
                Uint32 alpha = pixel >> 24;
                if (alpha == 0) {
                    continue;
                }
                // Texels are half a pixel wide.
                int column = static_cast<int>(x * 0.5f * scale) % gPaint.width;
                const unsigned char* paint = &gPaint.pixels[(static_cast<size_t>(row) * gPaint.width + column) * 4];
                float light = paint[0] / 160.0f;
                float bare = std::clamp(1.0f - (paint[0] - paint[2] - 30) / 70.0f, 0.0f, 1.0f);
                Uint32 shade = static_cast<Uint32>(std::clamp(light * light * 245.0f, 130.0f, 255.0f));
                alpha = static_cast<Uint32>(alpha * (1.0f - bare * 0.45f));
                pixel = (alpha << 24) | (shade << 16) | (shade << 8) | shade;
            }
        }
    }

    // [face]'s own, without a font in the classic look the screens'.
    FontAtlas* atlasForSize(float size, MuiFace face = gFace)
    {
        // The font setting or the game's alphabet (known once its fonts
        // are) changed: the text is made again.
        float classicScale = gameCharsetIsCyrillic() ? kClassicCyrillicScale : 1.0f;
        if (settings.touch.font != gFontChoice || classicScale != gClassicScale) {
            for (auto& entry : gAtlases) {
                if (entry.second->texture != nullptr) {
                    SDL_DestroyTexture(entry.second->texture);
                }
            }
            gAtlases.clear();
            gFontChoice = settings.touch.font;
            gClassicScale = classicScale;
        }

        int pixelSize = std::max(static_cast<int>(std::lround(size)), 6);
        bool classic = muiIsClassic();
        if (!classic) {
            face = MuiFace::Screen;
        }
        bool dots = classic && face == MuiFace::Screen && gFontChoice != 1;
        std::pair<int, int> key = { dots ? kDots : static_cast<int>(face), pixelSize };
        auto it = gAtlases.find(key);
        if (it != gAtlases.end()) {
            return it->second.get();
        }

        Font* main = face == MuiFace::Screen ? mainFont() : loadFont(face == MuiFace::Title ? kTitleFont : kEngravedFont);
        if (main == nullptr) {
            main = mainFont();
        }
        if (gRenderer == nullptr || main == nullptr) {
            return nullptr;
        }
        Font* fallback = main != &gFonts[kModernFont] ? loadFont(kModernFont) : nullptr;
        float glyphSize = main == &gFonts[0] ? pixelSize * gClassicScale : static_cast<float>(pixelSize);

        auto atlas = std::make_unique<FontAtlas>();

        // Grow atlas until all glyphs fit.
        std::vector<unsigned char> pixels;
        for (int dimension = 512; dimension <= 4096; dimension *= 2) {
            pixels.assign(static_cast<size_t>(dimension) * dimension, 0);

            stbtt_pack_context context;
            if (!stbtt_PackBegin(&context, pixels.data(), dimension, dimension, 0, 1, nullptr)) {
                return nullptr;
            }

            stbtt_PackSetOversampling(&context, 2, 1);

            // Each range's characters from the main font, the ones it
            // lacks from the fallback (when that has them), each part of a
            // range its own call: stb_truetype (v1.26) gives a character
            // the font lacks the data of the first one it lacked, by that
            // one's index - an index into the range it was in, read from
            // the current range's array (past its end when that's shorter:
            // 0x2010.. then 0x2030..). In one call that index stays in
            // its range.
            bool packed = true;
            for (int index = 0; index < kRangeCount && packed; index++) {
                const GlyphRange& range = kGlyphRanges[index];
                atlas->chars[index].assign(range.count, stbtt_packedchar {});

                std::vector<int> own;
                std::vector<int> borrowed;
                for (int codepoint = range.first; codepoint < range.first + range.count; codepoint++) {
                    bool lacks = stbtt_FindGlyphIndex(&main->info, codepoint) == 0;
                    if (lacks && fallback != nullptr && stbtt_FindGlyphIndex(&fallback->info, codepoint) != 0) {
                        borrowed.push_back(codepoint);
                    } else {
                        own.push_back(codepoint);
                    }
                }

                for (int part = 0; part < 2 && packed; part++) {
                    std::vector<int>& codepoints = part == 0 ? own : borrowed;
                    Font* font = part == 0 ? main : fallback;
                    if (codepoints.empty()) {
                        continue;
                    }

                    std::vector<stbtt_packedchar> chars(codepoints.size());
                    stbtt_pack_range pack {};
                    pack.font_size = glyphSize;
                    pack.array_of_unicode_codepoints = codepoints.data();
                    pack.num_chars = static_cast<int>(codepoints.size());
                    pack.chardata_for_range = chars.data();
                    packed = stbtt_PackFontRanges(&context, font->data.data(), 0, &pack, 1) != 0;
                    for (size_t at = 0; at < codepoints.size(); at++) {
                        atlas->chars[index][codepoints[at] - range.first] = chars[at];
                        if (packed && dots && font == &gFonts[0]) {
                            makeDots(*font, chars[at], codepoints[at], glyphSize, pixels, dimension);
                        }
                    }
                }
            }
            stbtt_PackEnd(&context);

            if (packed) {
                atlas->width = dimension;
                atlas->height = dimension;
                break;
            }
        }

        if (atlas->width == 0) {
            return nullptr;
        }

        float capitals = 0.0f;
        if (face == MuiFace::Engraved || face == MuiFace::Drum) {
            // Heights of the letters: to stand the game's ones on the line.
            int left;
            int top;
            int right;
            int bottom;
            stbtt_GetCodepointBox(&main->info, 'H', &left, &bottom, &right, &top);
            capitals = top * stbtt_ScaleForPixelHeight(&main->info, glyphSize);
        }
        if (face == MuiFace::Engraved) {
            packLabelFont(*atlas, capitals, pixels);
        }

        // White glyphs with coverage in alpha, colored by vertex color.
        std::vector<Uint32> argb(pixels.size());
        for (size_t index = 0; index < pixels.size(); index++) {
            argb[index] = (static_cast<Uint32>(pixels[index]) << 24) | 0x00FFFFFF;
        }
        if (face == MuiFace::Engraved) {
            paintLetters(argb, atlas->width, std::max(capitals, 1.0f));
        }

        atlas->texture = SDL_CreateTexture(gRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, atlas->width, atlas->height);
        if (atlas->texture == nullptr) {
            return nullptr;
        }

        SDL_UpdateTexture(atlas->texture, nullptr, argb.data(), atlas->width * 4);
        SDL_SetTextureBlendMode(atlas->texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(atlas->texture, SDL_ScaleModeLinear);

        // A line is the main font's ascent and descent at the size, without
        // its line gap: both fonts sit in a line the same way (the same cap
        // and x heights at a size), the screens' layouts fit either. Smaller
        // glyphs are centered in it.
        float scale = stbtt_ScaleForPixelHeight(&main->info, static_cast<float>(pixelSize));
        float glyphScale = stbtt_ScaleForPixelHeight(&main->info, glyphSize);
        int ascent;
        int descent;
        int lineGap;
        stbtt_GetFontVMetrics(&main->info, &ascent, &descent, &lineGap);
        atlas->lineHeight = (ascent - descent) * scale;
        atlas->ascent = ascent * glyphScale + (atlas->lineHeight - (ascent - descent) * glyphScale) / 2.0f;

        FontAtlas* result = atlas.get();
        gAtlases[key] = std::move(atlas);
        return result;
    }

    const stbtt_packedchar* findGlyph(FontAtlas* atlas, char32_t codepoint, int* rangeIndex, int* charIndex)
    {
        for (int index = 0; index < kRangeCount; index++) {
            int offset = static_cast<int>(codepoint) - kGlyphRanges[index].first;
            if (offset >= 0 && offset < kGlyphRanges[index].count) {
                *rangeIndex = index;
                *charIndex = offset;
                return &(atlas->chars[index][offset]);
            }
        }
        return nullptr;
    }

    SDL_Vertex vertex(float x, float y, MuiColor color, float u = 0.0f, float v = 0.0f)
    {
        SDL_Vertex result;
        result.position.x = x;
        result.position.y = y;
        result.color = { color.r, color.g, color.b, layered(color.a) };
        result.tex_coord.x = u;
        result.tex_coord.y = v;
        return result;
    }

    // Outline of a rounded rect, clockwise.
    int roundRectSegments(float radius)
    {
        return std::clamp(static_cast<int>(radius / 2.0f), 3, 12);
    }

    // The left corners' radius [left], the right ones' [right].
    void roundRectOutline(const MuiRect& rect, float left, float right, std::vector<SDL_FPoint>& points, int segments)
    {
        float limit = std::min(rect.w, rect.h) / 2.0f;
        left = std::max(std::min(left, limit), 0.0f);
        right = std::max(std::min(right, limit), 0.0f);

        struct Corner {
            float cx;
            float cy;
            float radius;
            float start;
        };

        const float pi = 3.14159265f;
        Corner corners[4] = {
            { rect.x + rect.w - right, rect.y + right, right, -pi / 2.0f },
            { rect.x + rect.w - right, rect.y + rect.h - right, right, 0.0f },
            { rect.x + left, rect.y + rect.h - left, left, pi / 2.0f },
            { rect.x + left, rect.y + left, left, pi },
        };

        points.clear();
        for (const Corner& corner : corners) {
            for (int step = 0; step <= segments; step++) {
                float angle = corner.start + (pi / 2.0f) * step / segments;
                points.push_back({ corner.cx + std::cos(angle) * corner.radius, corner.cy + std::sin(angle) * corner.radius });
            }
        }
    }

    void roundRectOutline(const MuiRect& rect, float radius, std::vector<SDL_FPoint>& points, int segments)
    {
        roundRectOutline(rect, radius, radius, points, segments);
    }

    void fillPolygon(const std::vector<SDL_FPoint>& points, float centerX, float centerY, MuiColor color)
    {
        gVertices.clear();
        size_t count = points.size();
        for (size_t index = 0; index < count; index++) {
            const SDL_FPoint& a = points[index];
            const SDL_FPoint& b = points[(index + 1) % count];
            gVertices.push_back(vertex(centerX, centerY, color));
            gVertices.push_back(vertex(a.x, a.y, color));
            gVertices.push_back(vertex(b.x, b.y, color));
        }
        SDL_RenderGeometry(gRenderer, nullptr, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
    }

    void strokePolygons(const std::vector<SDL_FPoint>& outer, const std::vector<SDL_FPoint>& inner, MuiColor color)
    {
        gVertices.clear();
        size_t count = std::min(outer.size(), inner.size());
        for (size_t index = 0; index < count; index++) {
            size_t next = (index + 1) % count;
            gVertices.push_back(vertex(outer[index].x, outer[index].y, color));
            gVertices.push_back(vertex(outer[next].x, outer[next].y, color));
            gVertices.push_back(vertex(inner[index].x, inner[index].y, color));
            gVertices.push_back(vertex(inner[index].x, inner[index].y, color));
            gVertices.push_back(vertex(outer[next].x, outer[next].y, color));
            gVertices.push_back(vertex(inner[next].x, inner[next].y, color));
        }
        SDL_RenderGeometry(gRenderer, nullptr, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
    }

    void circleOutline(float centerX, float centerY, float radius, std::vector<SDL_FPoint>& points)
    {
        int segments = std::clamp(static_cast<int>(radius), 16, 96);
        points.clear();
        for (int step = 0; step < segments; step++) {
            float angle = 2.0f * 3.14159265f * step / segments;
            points.push_back({ centerX + std::cos(angle) * radius, centerY + std::sin(angle) * radius });
        }
    }

} // namespace

unsigned int muiFrameNumber()
{
    return gFrame;
}

void muiDrawBegin(SDL_Renderer* renderer)
{
    gRenderer = renderer;
    gClipStack.clear();
    gFrame++;
    SDL_SetRenderDrawBlendMode(gRenderer, SDL_BLENDMODE_BLEND);
}

void muiDrawEnd()
{
    if (gRenderer != nullptr) {
        SDL_RenderSetClipRect(gRenderer, nullptr);
    }
    gClipStack.clear();
}

static unsigned int gDrawGeneration = 1;

unsigned int muiDrawGeneration()
{
    return gDrawGeneration;
}

SDL_BlendMode muiPremultipliedBlendMode()
{
    return SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
        SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
}

static void resetLineArtTextures()
{
    for (auto& entry : gLineArtTextures) {
        if (entry.second.texture != nullptr) {
            SDL_DestroyTexture(entry.second.texture);
        }
    }
    gLineArtTextures.clear();
}

void muiDrawReset()
{
    gDrawGeneration++;

    for (auto& entry : gIndexedTextures) {
        if (entry.second.base.texture != nullptr) {
            SDL_DestroyTexture(entry.second.base.texture);
        }
    }
    gIndexedTextures.clear();

    for (auto& entry : gPngTextures) {
        for (SDL_Texture* texture : entry.second.levels) {
            SDL_DestroyTexture(texture);
        }
    }
    gPngTextures.clear();

    for (auto& entry : gArtTextures) {
        if (entry.second.texture != nullptr) {
            SDL_DestroyTexture(entry.second.texture);
        }
    }
    gArtTextures.clear();

    for (auto& entry : gPictureTextures) {
        if (entry.second.texture != nullptr) {
            SDL_DestroyTexture(entry.second.texture);
        }
    }
    gPictureTextures.clear();

    resetLineArtTextures();

    for (auto& entry : gAtlases) {
        if (entry.second->texture != nullptr) {
            SDL_DestroyTexture(entry.second->texture);
        }
    }
    gAtlases.clear();
    muiIconsReset();
    gRenderer = nullptr;
}

SDL_Renderer* muiDrawGetRenderer()
{
    return gRenderer;
}

void muiFillRect(const MuiRect& rect, MuiColor color)
{
    SDL_FRect frect = { rect.x, rect.y, rect.w, rect.h };
    SDL_SetRenderDrawColor(gRenderer, color.r, color.g, color.b, layered(color.a));
    SDL_RenderFillRectF(gRenderer, &frect);
}

void muiFillRoundRect(const MuiRect& rect, float radius, MuiColor color)
{
    if (radius < 1.0f) {
        muiFillRect(rect, color);
        return;
    }

    std::vector<SDL_FPoint> points;
    roundRectOutline(rect, radius, points, roundRectSegments(radius));
    fillPolygon(points, rect.centerX(), rect.centerY(), color);
}

void muiFillRoundRectVertical(const MuiRect& rect, float radius, MuiColor top, MuiColor bottom)
{
    if (rect.w <= 0.0f || rect.h <= 0.0f) {
        return;
    }

    auto at = [&](float x, float y) {
        float t = std::clamp((y - rect.y) / rect.h, 0.0f, 1.0f);
        auto mix = [t](Uint8 a, Uint8 b) { return static_cast<Uint8>(a + (b - a) * t); };
        return vertex(x, y, { mix(top.r, bottom.r), mix(top.g, bottom.g), mix(top.b, bottom.b), mix(top.a, bottom.a) });
    };

    std::vector<SDL_FPoint> points;
    roundRectOutline(rect, radius, points, roundRectSegments(radius));
    gVertices.clear();
    for (size_t index = 0; index < points.size(); index++) {
        const SDL_FPoint& a = points[index];
        const SDL_FPoint& b = points[(index + 1) % points.size()];
        gVertices.push_back(at(rect.centerX(), rect.centerY()));
        gVertices.push_back(at(a.x, a.y));
        gVertices.push_back(at(b.x, b.y));
    }
    SDL_RenderGeometry(gRenderer, nullptr, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
}

void muiFillRoundRect(const MuiRect& rect, float left, float right, MuiColor color)
{
    std::vector<SDL_FPoint> points;
    roundRectOutline(rect, left, right, points, roundRectSegments(std::max(left, right)));
    fillPolygon(points, rect.centerX(), rect.centerY(), color);
}

void muiStrokeRoundRect(const MuiRect& rect, float left, float right, float thickness, MuiColor color)
{
    int segments = roundRectSegments(std::max(left, right));
    std::vector<SDL_FPoint> outer;
    std::vector<SDL_FPoint> inner;
    roundRectOutline(rect, left, right, outer, segments);
    roundRectOutline(rect.inset(thickness), std::max(left - thickness, 0.0f), std::max(right - thickness, 0.0f), inner, segments);
    strokePolygons(outer, inner, color);
}

void muiStrokeRoundRect(const MuiRect& rect, float radius, float thickness, MuiColor color)
{
    // Same segment count, so outlines have the same point count.
    int segments = roundRectSegments(radius);
    std::vector<SDL_FPoint> outer;
    std::vector<SDL_FPoint> inner;
    roundRectOutline(rect, radius, outer, segments);
    roundRectOutline(rect.inset(thickness), std::max(radius - thickness, 0.0f), inner, segments);
    strokePolygons(outer, inner, color);
}

void muiFillCircle(float centerX, float centerY, float radius, MuiColor color)
{
    std::vector<SDL_FPoint> points;
    circleOutline(centerX, centerY, radius, points);
    fillPolygon(points, centerX, centerY, color);
}

void muiStrokeCircle(float centerX, float centerY, float radius, float thickness, MuiColor color)
{
    std::vector<SDL_FPoint> outer;
    std::vector<SDL_FPoint> inner;
    circleOutline(centerX, centerY, radius, outer);
    circleOutline(centerX, centerY, radius, inner);
    for (size_t index = 0; index < inner.size(); index++) {
        inner[index].x = centerX + (inner[index].x - centerX) * (radius - thickness) / radius;
        inner[index].y = centerY + (inner[index].y - centerY) * (radius - thickness) / radius;
    }
    strokePolygons(outer, inner, color);
}

void muiFillHorizontalGradient(const MuiRect& rect, MuiColor left, MuiColor right)
{
    muiFillGradient(rect, left, right, right, left);
}

void muiFillGradient(const MuiRect& rect, MuiColor topLeft, MuiColor topRight, MuiColor bottomRight, MuiColor bottomLeft)
{
    if (rect.w <= 0.0f || rect.h <= 0.0f) {
        return;
    }

    gVertices.clear();
    gVertices.push_back(vertex(rect.x, rect.y, topLeft));
    gVertices.push_back(vertex(rect.right(), rect.y, topRight));
    gVertices.push_back(vertex(rect.right(), rect.bottom(), bottomRight));
    gVertices.push_back(vertex(rect.x, rect.y, topLeft));
    gVertices.push_back(vertex(rect.right(), rect.bottom(), bottomRight));
    gVertices.push_back(vertex(rect.x, rect.bottom(), bottomLeft));
    SDL_RenderGeometry(gRenderer, nullptr, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
}

void muiDrawLine(float x1, float y1, float x2, float y2, float thickness, MuiColor color)
{
    float dx = x2 - x1;
    float dy = y2 - y1;
    float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0f) {
        return;
    }

    // Quad around the segment.
    float nx = -dy / length * thickness / 2.0f;
    float ny = dx / length * thickness / 2.0f;
    gVertices.clear();
    gVertices.push_back(vertex(x1 + nx, y1 + ny, color));
    gVertices.push_back(vertex(x2 + nx, y2 + ny, color));
    gVertices.push_back(vertex(x2 - nx, y2 - ny, color));
    gVertices.push_back(vertex(x1 + nx, y1 + ny, color));
    gVertices.push_back(vertex(x2 - nx, y2 - ny, color));
    gVertices.push_back(vertex(x1 - nx, y1 - ny, color));
    SDL_RenderGeometry(gRenderer, nullptr, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
}

void muiFillConvex(const std::vector<SDL_FPoint>& points, MuiColor color)
{
    if (points.size() < 3) {
        return;
    }

    float centerX = 0.0f;
    float centerY = 0.0f;
    for (const SDL_FPoint& point : points) {
        centerX += point.x;
        centerY += point.y;
    }
    fillPolygon(points, centerX / points.size(), centerY / points.size(), color);
}

void muiDrawPolyline(const std::vector<SDL_FPoint>& points, float thickness, MuiColor color, bool closed)
{
    size_t count = points.size();
    size_t segments = closed ? count : count - 1;
    for (size_t index = 0; count > 1 && index < segments; index++) {
        const SDL_FPoint& a = points[index];
        const SDL_FPoint& b = points[(index + 1) % count];
        muiDrawLine(a.x, a.y, b.x, b.y, thickness, color);
    }

    for (const SDL_FPoint& point : points) {
        muiFillCircle(point.x, point.y, thickness / 2.0f, color);
    }
}

std::vector<unsigned char> muiRasterizeContours(const std::vector<std::vector<SDL_FPoint>>& contours, int width, int height)
{
    std::vector<unsigned char> coverage(static_cast<size_t>(std::max(width, 0)) * std::max(height, 0), 0);
    if (width <= 0 || height <= 0) {
        return coverage;
    }

    // stb_truetype's glyph rasterizer: short coordinates, so in 1/16 px.
    constexpr float kSubpixels = 16.0f;
    std::vector<stbtt_vertex> vertices;
    for (const std::vector<SDL_FPoint>& contour : contours) {
        if (contour.size() < 3) {
            continue;
        }
        for (size_t index = 0; index < contour.size(); index++) {
            stbtt_vertex vertex = {};
            vertex.type = index == 0 ? STBTT_vmove : STBTT_vline;
            vertex.x = static_cast<stbtt_vertex_type>(std::lround(contour[index].x * kSubpixels));
            vertex.y = static_cast<stbtt_vertex_type>(std::lround(contour[index].y * kSubpixels));
            vertices.push_back(vertex);
        }
    }

    if (!vertices.empty()) {
        stbtt__bitmap bitmap = { width, height, width, coverage.data() };
        stbtt_Rasterize(&bitmap, 0.35f, vertices.data(), static_cast<int>(vertices.size()), 1.0f / kSubpixels, 1.0f / kSubpixels, 0.0f, 0.0f, 0, 0, 0, nullptr);
    }
    return coverage;
}

void muiSetLayerAlpha(float alpha)
{
    gLayerAlpha = std::clamp(alpha, 0.0f, 1.0f);
}

float muiLayerAlpha()
{
    return gLayerAlpha * gSceneAlpha;
}

void muiSceneFadeBegin(float from, float to, unsigned int durationMs)
{
    gSceneWaiting = false;
    gSceneReleased = false;
    // Already partly back (the next screen fading in by itself) or gone:
    // from there.
    gSceneFrom = to > from ? std::max(from, gSceneAlpha) : std::min(from, gSceneAlpha);
    gSceneTo = to;
    gSceneStart = SDL_GetTicks();
    gSceneDuration = std::max(durationMs, 1u);
    gSceneAlpha = gSceneFrom;
}

void muiSceneFadeHide()
{
    gSceneAlpha = 0.0f;
    gSceneDuration = 0;
    gSceneWaiting = true;
    gSceneReleased = false;
}

void muiSceneFadeEnd()
{
    gSceneAlpha = gSceneTo;
    gSceneDuration = 0;
    gSceneWaiting = gSceneTo == 0.0f;
}

void muiSceneFadeRelease()
{
    if (gSceneWaiting) {
        gSceneReleased = true;
    }
}

void muiSceneFadeUpdate(unsigned int now, bool reduceMotion, bool covered)
{
    if (gSceneWaiting && (covered || gSceneReleased)) {
        gSceneWaiting = false;
        gSceneReleased = false;
        if (reduceMotion) {
            gSceneAlpha = 1.0f;
            return;
        }
        gSceneFrom = 0.0f;
        gSceneTo = 1.0f;
        gSceneStart = now;
        gSceneDuration = kSceneFadeInMs;
    }

    if (gSceneDuration != 0) {
        float progress = std::min(static_cast<float>(now - gSceneStart) / gSceneDuration, 1.0f);
        gSceneAlpha = gSceneFrom + (gSceneTo - gSceneFrom) * progress;
        if (progress >= 1.0f) {
            gSceneDuration = 0;
        }
    }
}

void muiPushClip(const MuiRect& rect)
{
    SDL_Rect clip = {
        static_cast<int>(std::floor(rect.x)),
        static_cast<int>(std::floor(rect.y)),
        static_cast<int>(std::ceil(rect.w)),
        static_cast<int>(std::ceil(rect.h)),
    };

    if (!gClipStack.empty()) {
        SDL_Rect intersection;
        if (!SDL_IntersectRect(&clip, &gClipStack.back(), &intersection)) {
            intersection = { clip.x, clip.y, 0, 0 };
        }
        clip = intersection;
    }

    gClipStack.push_back(clip);
    SDL_RenderSetClipRect(gRenderer, &clip);
}

void muiPopClip()
{
    if (!gClipStack.empty()) {
        gClipStack.pop_back();
    }

    SDL_RenderSetClipRect(gRenderer, gClipStack.empty() ? nullptr : &gClipStack.back());
}

std::u32string muiDecodeGameText(const char* text)
{
    std::u32string result;
    if (text == nullptr) {
        return result;
    }

    for (const unsigned char* ch = reinterpret_cast<const unsigned char*>(text); *ch != '\0'; ch++) {
        result.push_back(gameCharsetDecode(*ch));
    }
    return result;
}

float muiFitTextSize(const std::u32string& text, float width, float size, float minSize)
{
    while (size > minSize) {
        float taken = muiTextWidth(text, size);
        if (taken <= width) {
            break;
        }
        // Every size tried makes its own set of letters, and the classic ones
        // are slow to paint: go straight to the size that should fit.
        float next = size - 0.5f;
        if (muiIsClassic() && width > 0.0f) {
            next = std::min(next, std::floor(size * width / taken));
        }
        size = muiIsClassic() ? std::max(next, minSize) : next;
    }
    return size;
}

std::string muiEncodeGameText(const std::u32string& text)
{
    std::string result;
    for (char32_t codepoint : text) {
        // Not in the game's charset: left out.
        unsigned char ch = gameCharsetEncode(codepoint);
        if (ch != 0) {
            result.push_back(static_cast<char>(ch));
        }
    }
    return result;
}

std::u32string muiDecodeUtf8(const char* text)
{
    std::u32string result;
    if (text == nullptr) {
        return result;
    }

    const unsigned char* ch = reinterpret_cast<const unsigned char*>(text);
    while (*ch != '\0') {
        char32_t codepoint;
        int extra;
        if (*ch < 0x80) {
            codepoint = *ch;
            extra = 0;
        } else if ((*ch & 0xE0) == 0xC0) {
            codepoint = *ch & 0x1F;
            extra = 1;
        } else if ((*ch & 0xF0) == 0xE0) {
            codepoint = *ch & 0x0F;
            extra = 2;
        } else {
            codepoint = *ch & 0x07;
            extra = 3;
        }
        ch++;
        for (int index = 0; index < extra && *ch != '\0'; index++, ch++) {
            codepoint = (codepoint << 6) | (*ch & 0x3F);
        }
        result.push_back(codepoint);
    }
    return result;
}

void muiSetFace(MuiFace face)
{
    gFace = face;
}

float muiLineHeight(float size)
{
    FontAtlas* atlas = atlasForSize(size);
    return atlas != nullptr ? atlas->lineHeight : size * 1.2f;
}

float muiTextWidth(const std::u32string& text, float size)
{
    FontAtlas* atlas = atlasForSize(size);
    if (atlas == nullptr) {
        return 0.0f;
    }

    float width = 0.0f;
    for (char32_t codepoint : text) {
        int rangeIndex;
        int charIndex;
        const stbtt_packedchar* glyph = findGlyph(atlas, codepoint, &rangeIndex, &charIndex);
        if (glyph == nullptr) {
            glyph = findGlyph(atlas, U'?', &rangeIndex, &charIndex);
        }
        if (glyph != nullptr) {
            width += glyph->xadvance;
        }
    }
    return width;
}

static void drawGlyphs(FontAtlas* atlas, const std::u32string& text, float penX, float penY, MuiColor color, float height, float pivotY);

void muiDrawText(const std::u32string& text, float x, float y, float size, MuiColor color)
{
    FontAtlas* atlas = atlasForSize(size);
    if (atlas == nullptr || text.empty()) {
        return;
    }

    if (color.r == kMuiEngraved.r && color.g == kMuiEngraved.g && color.b == kMuiEngraved.b) {
        // The dark edge of letters engraved in metal.
        float edge = std::max(std::round(size * 0.035f), 1.0f);
        muiDrawText(text, x - edge, y - edge, size, muiRgb(0x0C0903, static_cast<Uint8>(color.a * 0.85f)));
        muiDrawText(text, x + edge, y + edge, size, muiRgb(0x0C0903, static_cast<Uint8>(color.a * 0.4f)));
    }

    // Snap baseline to pixels for crisp text.
    drawGlyphs(atlas, text, std::round(x), std::round(y + atlas->ascent), color, 1.0f, 0.0f);
}

void muiDrawTextSqueezed(const std::u32string& text, float x, float y, float size, MuiColor color, float height, float pivotY)
{
    FontAtlas* atlas = atlasForSize(size);
    if (atlas == nullptr || text.empty()) {
        return;
    }

    drawGlyphs(atlas, text, std::round(x), y + atlas->ascent, color, height, pivotY);
}

static void drawGlyphs(FontAtlas* atlas, const std::u32string& text, float penX, float penY, MuiColor color, float height, float pivotY)
{
    gVertices.clear();

    for (char32_t codepoint : text) {
        int rangeIndex;
        int charIndex;
        const stbtt_packedchar* glyph = findGlyph(atlas, codepoint, &rangeIndex, &charIndex);
        if (glyph == nullptr) {
            glyph = findGlyph(atlas, U'?', &rangeIndex, &charIndex);
            if (glyph == nullptr) {
                continue;
            }
        }

        stbtt_aligned_quad quad;
        stbtt_GetPackedQuad(atlas->chars[rangeIndex].data(), atlas->width, atlas->height, charIndex, &penX, &penY, &quad, 0);
        if (height != 1.0f) {
            quad.y0 = pivotY + (quad.y0 - pivotY) * height;
            quad.y1 = pivotY + (quad.y1 - pivotY) * height;
        }

        gVertices.push_back(vertex(quad.x0, quad.y0, color, quad.s0, quad.t0));
        gVertices.push_back(vertex(quad.x1, quad.y0, color, quad.s1, quad.t0));
        gVertices.push_back(vertex(quad.x1, quad.y1, color, quad.s1, quad.t1));
        gVertices.push_back(vertex(quad.x0, quad.y0, color, quad.s0, quad.t0));
        gVertices.push_back(vertex(quad.x1, quad.y1, color, quad.s1, quad.t1));
        gVertices.push_back(vertex(quad.x0, quad.y1, color, quad.s0, quad.t1));
    }

    SDL_RenderGeometry(gRenderer, atlas->texture, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
}

static bool isMetalInk(MuiColor color)
{
    for (MuiColor ink : { kMuiEngraved, kMuiEngravedDim, kMuiEngravedDark, kMuiEngravedDanger }) {
        if (color.r == ink.r && color.g == ink.g && color.b == ink.b) {
            return true;
        }
    }
    return false;
}

void muiDrawTextAligned(const std::u32string& text, const MuiRect& rect, float size, MuiColor color, MuiAlign horizontal, MuiAlign vertical)
{
    float width = muiTextWidth(text, size);

    // Letters of the metal's colors: as large as the measured width lets.
    MuiFace before = gFace;
    if (gFace == MuiFace::Screen && muiIsClassic() && isMetalInk(color)) {
        gFace = MuiFace::Engraved;
        float larger = size * kEngravedScale;
        float engravedWidth = muiTextWidth(text, larger);
        if (engravedWidth > width && width > 0.0f) {
            larger = std::floor(larger * width / engravedWidth);
            engravedWidth = muiTextWidth(text, larger);
        }
        size = larger;
        width = engravedWidth;
    }
    float height = muiLineHeight(size);

    float x = rect.x;
    if (horizontal == MuiAlign::Center) {
        x = rect.x + (rect.w - width) / 2.0f;
    } else if (horizontal == MuiAlign::End) {
        x = rect.right() - width;
    }

    float y = rect.y;
    if (vertical == MuiAlign::Center) {
        y = rect.y + (rect.h - height) / 2.0f;
    } else if (vertical == MuiAlign::End) {
        y = rect.bottom() - height;
    }

    muiDrawText(text, x, y, size, color);
    gFace = before;
}

// Palette changes (fades, other palettes), textures follow it.
static void checkPalette()
{
    if (gPaletteCheckFrame != gFrame) {
        gPaletteCheckFrame = gFrame;
        unsigned char* palette = directDrawGetPalette();
        if (memcmp(palette, gPalette, sizeof(gPalette)) != 0) {
            memcpy(gPalette, palette, sizeof(gPalette));
            gPaletteVersion++;
        }
    }
}

// Converts 8-bit image to texture [entry] (created or reused).
static bool uploadIndexed(ArtTexture& entry, const unsigned char* data, int width, int height)
{
    std::vector<Uint32> pixels(static_cast<size_t>(width) * height);
    for (size_t index = 0; index < pixels.size(); index++) {
        unsigned char color = data[index];
        if (color == 0) {
            pixels[index] = 0;
        } else {
            // Palette is 6 bits per channel.
            Uint32 r = gPalette[color * 3] << 2;
            Uint32 g = gPalette[color * 3 + 1] << 2;
            Uint32 b = gPalette[color * 3 + 2] << 2;
            pixels[index] = 0xFF000000 | (r << 16) | (g << 8) | b;
        }
    }

    if (entry.texture != nullptr && (entry.width != width || entry.height != height)) {
        SDL_DestroyTexture(entry.texture);
        entry.texture = nullptr;
    }

    if (entry.texture == nullptr) {
        entry.texture = SDL_CreateTexture(gRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
        if (entry.texture == nullptr) {
            return false;
        }
        SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(entry.texture, SDL_ScaleModeNearest);
    }

    SDL_UpdateTexture(entry.texture, nullptr, pixels.data(), width * 4);
    entry.width = width;
    entry.height = height;
    entry.paletteVersion = gPaletteVersion;
    return true;
}

SDL_Texture* muiIndexedTexture(const std::string& key, const unsigned char* data, int width, int height, unsigned int version)
{
    if (gRenderer == nullptr || data == nullptr || width <= 0 || height <= 0) {
        return nullptr;
    }

    checkPalette();

    IndexedTexture& entry = gIndexedTextures[key];
    if (entry.base.texture != nullptr && entry.version == version && entry.base.paletteVersion == gPaletteVersion
        && entry.base.width == width && entry.base.height == height) {
        return entry.base.texture;
    }

    if (!uploadIndexed(entry.base, data, width, height)) {
        return nullptr;
    }
    entry.version = version;
    return entry.base.texture;
}

SDL_Texture* muiRgbaTexture(const std::string& key, const unsigned char* data, int width, int height, unsigned int version)
{
    if (gRenderer == nullptr || data == nullptr || width <= 0 || height <= 0) {
        return nullptr;
    }

    IndexedTexture& entry = gIndexedTextures["rgba." + key];
    if (entry.base.texture != nullptr && entry.version == version && entry.base.width == width && entry.base.height == height) {
        return entry.base.texture;
    }

    if (entry.base.texture != nullptr && (entry.base.width != width || entry.base.height != height)) {
        SDL_DestroyTexture(entry.base.texture);
        entry.base.texture = nullptr;
    }

    if (entry.base.texture == nullptr) {
        entry.base.texture = SDL_CreateTexture(gRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, width, height);
        if (entry.base.texture == nullptr) {
            return nullptr;
        }
        SDL_SetTextureBlendMode(entry.base.texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(entry.base.texture, SDL_ScaleModeNearest);
    }

    SDL_UpdateTexture(entry.base.texture, nullptr, data, width * 4);
    entry.base.width = width;
    entry.base.height = height;
    entry.version = version;
    return entry.base.texture;
}

SDL_Texture* muiArtTexture(const FrmId& frmId, int frame, int* width, int* height, int rotation)
{
    if (gRenderer == nullptr) {
        return nullptr;
    }

    checkPalette();

    auto key = std::make_pair(frmId.fid(), frame * 8 + rotation);
    ArtTexture& entry = gArtTextures[key];
    if (entry.texture != nullptr && entry.paletteVersion == gPaletteVersion && entry.artGeneration == artCacheGeneration()) {
        *width = entry.width;
        *height = entry.height;
        return entry.texture;
    }

    CacheEntry* handle;
    Art* art = artLock(frmId, &handle);
    if (art == nullptr) {
        return nullptr;
    }

    Rotation artRotation = static_cast<Rotation>(rotation);
    int artWidth = artGetWidth(art, frame, artRotation);
    int artHeight = artGetHeight(art, frame, artRotation);
    unsigned char* data = artGetFrameData(art, frame, artRotation);
    if (data == nullptr || artWidth <= 0 || artHeight <= 0) {
        artUnlock(handle);
        return nullptr;
    }

    bool uploaded = uploadIndexed(entry, data, artWidth, artHeight);
    artUnlock(handle);
    if (!uploaded) {
        return nullptr;
    }
    entry.artGeneration = artCacheGeneration();

    *width = artWidth;
    *height = artHeight;
    return entry.texture;
}

SDL_Texture* muiPictureTexture(const FrmId& frmId, int* width, int* height)
{
    *width = 0;
    *height = 0;
    if (gRenderer == nullptr) {
        return nullptr;
    }
    const char* path = frmId.hasFid() ? nullptr : frmId.filePath();
    if (!frmId.hasFid() && path == nullptr) {
        return nullptr;
    }

    checkPalette();

    auto key = std::make_tuple(frmId.fid(), static_cast<int>(frmId.objectType()),
        path != nullptr ? std::string(path) : std::string());
    ArtTexture& entry = gPictureTextures[key];
    if (entry.missing) {
        return nullptr;
    }
    if (entry.texture != nullptr && entry.paletteVersion == gPaletteVersion) {
        *width = entry.width;
        *height = entry.height;
        return entry.texture;
    }

    // Path based art too (high resolution pictures of f2_res.dat).
    FrmImage image;
    if (!image.lock(frmId)) {
        // Asked every frame (a fallback follows): the files aren't searched
        // again.
        entry.missing = true;
        return nullptr;
    }

    int artWidth = image.getWidth();
    int artHeight = image.getHeight();
    unsigned char* data = image.getData();
    bool uploaded = data != nullptr && artWidth > 0 && artHeight > 0 && uploadIndexed(entry, data, artWidth, artHeight);
    if (!uploaded) {
        return nullptr;
    }

    SDL_SetTextureScaleMode(entry.texture, SDL_ScaleModeLinear);
    *width = artWidth;
    *height = artHeight;
    return entry.texture;
}

bool muiPictureRgba(const FrmId& frmId, std::vector<unsigned char>& rgba, int* width, int* height)
{
    *width = 0;
    *height = 0;

    FrmImage image;
    if (!image.lock(frmId)) {
        return false;
    }
    int artWidth = image.getWidth();
    int artHeight = image.getHeight();
    unsigned char* data = image.getData();
    if (data == nullptr || artWidth <= 0 || artHeight <= 0) {
        return false;
    }

    // The game's palette as loaded (the screen's may be faded out: the
    // menu fades in). Opaque: the transparent color is the black around it.
    rgba.resize(static_cast<size_t>(artWidth) * artHeight * 4);
    for (size_t index = 0; index < static_cast<size_t>(artWidth) * artHeight; index++) {
        unsigned char color = data[index];
        rgba[index * 4] = color != 0 ? static_cast<unsigned char>(_cmap[color * 3] << 2) : 0;
        rgba[index * 4 + 1] = color != 0 ? static_cast<unsigned char>(_cmap[color * 3 + 1] << 2) : 0;
        rgba[index * 4 + 2] = color != 0 ? static_cast<unsigned char>(_cmap[color * 3 + 2] << 2) : 0;
        rgba[index * 4 + 3] = 255;
    }
    *width = artWidth;
    *height = artHeight;
    return true;
}

static SDL_Texture* uploadLineArt(ArtTexture& entry, const std::vector<Uint32>& pixels, int width, int height)
{
    entry.texture = SDL_CreateTexture(gRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
    if (entry.texture == nullptr) {
        return nullptr;
    }
    SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(entry.texture, SDL_ScaleModeLinear);
    SDL_UpdateTexture(entry.texture, nullptr, pixels.data(), width * 4);
    entry.width = width;
    entry.height = height;
    return entry.texture;
}

SDL_Texture* muiLineArtTexture(const FrmId& frmId, int* width, int* height)
{
    if (gRenderer == nullptr) {
        return nullptr;
    }

    // The player's pictures are large: only the recent ones are kept.
    constexpr size_t kKeptPictures = 16;
    if (gLineArtVersion != cardArtVersion()
        || (gLineArtTextures.size() >= kKeptPictures && gLineArtTextures.count(frmId.fid()) == 0)) {
        gLineArtVersion = cardArtVersion();
        resetLineArtTextures();
    }

    ArtTexture& entry = gLineArtTextures[frmId.fid()];
    if (entry.texture != nullptr) {
        *width = entry.width;
        *height = entry.height;
        return entry.texture;
    }

    // The player's own picture first.
    std::vector<unsigned char> alpha;
    if (cardArtLoad(frmId, alpha, width, height)) {
        std::vector<Uint32> pixels(alpha.size());
        for (size_t index = 0; index < pixels.size(); index++) {
            pixels[index] = (static_cast<Uint32>(alpha[index]) << 24) | 0x00FFFFFF;
        }
        return uploadLineArt(entry, pixels, *width, *height);
    }

    CacheEntry* handle;
    Art* art = artLock(frmId, &handle);
    if (art == nullptr) {
        return nullptr;
    }

    int artWidth = artGetWidth(art, 0, ROTATION_NE);
    int artHeight = artGetHeight(art, 0, ROTATION_NE);
    unsigned char* data = artGetFrameData(art, 0, ROTATION_NE);
    if (data == nullptr || artWidth <= 0 || artHeight <= 0) {
        artUnlock(handle);
        return nullptr;
    }

    // Ink is what is much darker than the paper (the game's color table, so
    // fades don't matter): opaque below the paper's darkest tones, fading
    // out towards them.
    constexpr float kInk = 27.0f;
    constexpr float kPaper = 72.0f;
    Uint32 colors[256];
    colors[0] = 0;
    for (int index = 1; index < 256; index++) {
        float r = _cmap[index * 3] * 4.0f;
        float g = _cmap[index * 3 + 1] * 4.0f;
        float b = _cmap[index * 3 + 2] * 4.0f;
        float luminance = 0.299f * r + 0.587f * g + 0.114f * b;
        float alpha = std::clamp((kPaper - luminance) / (kPaper - kInk), 0.0f, 1.0f);
        colors[index] = (static_cast<Uint32>(alpha * 255.0f + 0.5f) << 24) | 0x00FFFFFF;
    }

    std::vector<Uint32> pixels(static_cast<size_t>(artWidth) * artHeight);
    for (size_t index = 0; index < pixels.size(); index++) {
        pixels[index] = colors[data[index]];
    }
    artUnlock(handle);

    *width = artWidth;
    *height = artHeight;
    return uploadLineArt(entry, pixels, artWidth, artHeight);
}

void muiDrawTexture(SDL_Texture* texture, const MuiRect& rect, MuiColor tint)
{
    if (texture == nullptr) {
        return;
    }

    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(texture, layered(tint.a));
    SDL_FRect dest = { rect.x, rect.y, rect.w, rect.h };
    SDL_RenderCopyF(gRenderer, texture, nullptr, &dest);
}

void muiDrawTexturePart(SDL_Texture* texture, const SDL_Rect& source, const MuiRect& rect, MuiColor tint)
{
    if (texture == nullptr || source.w <= 0 || source.h <= 0) {
        return;
    }

    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(texture, layered(tint.a));
    SDL_FRect dest = { rect.x, rect.y, rect.w, rect.h };
    SDL_RenderCopyF(gRenderer, texture, &source, &dest);
}

void muiDrawTextureCover(SDL_Texture* texture, const MuiRect& rect, MuiColor tint)
{
    if (texture == nullptr || rect.w <= 0.0f || rect.h <= 0.0f) {
        return;
    }

    int width;
    int height;
    if (SDL_QueryTexture(texture, nullptr, nullptr, &width, &height) != 0 || width <= 0 || height <= 0) {
        return;
    }

    float sourceAspect = static_cast<float>(width) / height;
    float targetAspect = rect.w / rect.h;
    SDL_Rect source = { 0, 0, width, height };
    if (sourceAspect > targetAspect) {
        source.w = std::max(1, static_cast<int>(std::round(height * targetAspect)));
        source.x = (width - source.w) / 2;
    } else if (sourceAspect < targetAspect) {
        source.h = std::max(1, static_cast<int>(std::round(width / targetAspect)));
        source.y = (height - source.h) / 2;
    }

    SDL_SetTextureColorMod(texture, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(texture, layered(tint.a));
    SDL_FRect dest = { rect.x, rect.y, rect.w, rect.h };
    SDL_RenderCopyF(gRenderer, texture, &source, &dest);
}

// Pixels of the PNG at [path].
static bool readPng(const char* path, MuiImage& image)
{
    // Side of a picture, more is a mistake (or a broken file).
    constexpr unsigned kMaxSide = 8192;

    File* stream = fileOpen(path, "rb");
    if (stream == nullptr) {
        debugPrint("MUI: can't open picture %s\n", path);
        return false;
    }

    int size = fileGetSize(stream);
    std::vector<unsigned char> encoded(std::max(size, 0));
    size_t read = fileRead(encoded.data(), 1, encoded.size(), stream);
    fileClose(stream);
    if (encoded.empty() || read != encoded.size()) {
        debugPrint("MUI: can't read picture %s\n", path);
        return false;
    }

    unsigned width = 0;
    unsigned height = 0;
    lodepng::State state;
    unsigned error = lodepng_inspect(&width, &height, &state, encoded.data(), encoded.size());
    if (error == 0 && (width > kMaxSide || height > kMaxSide)) {
        debugPrint("MUI: picture %s is too large: %ux%u\n", path, width, height);
        return false;
    }
    if (error == 0) {
        error = lodepng::decode(image.pixels, width, height, encoded);
    }
    if (error != 0) {
        debugPrint("MUI: can't decode picture %s: %s\n", path, lodepng_error_text(error));
        return false;
    }

    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    return true;
}

static const PngTexture& pngTexture(const char* path)
{
    auto it = gPngTextures.find(path);
    if (it != gPngTextures.end()) {
        return it->second;
    }

    PngTexture& entry = gPngTextures[path];
    MuiImage image;
    // "*": the picture in the metal letters' paint.
    bool painted = path[0] == '*';
    if (!readPng(painted ? path + 1 : path, image)) {
        return entry;
    }
    if (painted) {
        for (size_t at = 0; at + 3 < image.pixels.size(); at += 4) {
            unsigned char* pixel = &image.pixels[at];
            float light = std::min(std::max({ pixel[0], pixel[1], pixel[2] }) / 235.0f, 1.0f);
            pixel[0] = static_cast<unsigned char>(18.0f + light * 176.0f);
            pixel[1] = static_cast<unsigned char>(14.0f + light * 137.0f);
            pixel[2] = static_cast<unsigned char>(8.0f + light * 58.0f);
        }
    }
    entry.width = image.width;
    entry.height = image.height;

    // Larger than the device can hold: halved until it fits.
    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(gRenderer, &info) == 0 && info.max_texture_width > 0 && info.max_texture_height > 0) {
        while (image.width > info.max_texture_width || image.height > info.max_texture_height) {
            image = muiHalveImage(image);
        }
    }

    // Down to 1/16 of the size, enough for any screen.
    constexpr size_t kMaxLevels = 5;
    while (true) {
        muiBleedImage(image);
        SDL_Texture* texture = SDL_CreateTexture(gRenderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, image.width, image.height);
        if (texture == nullptr) {
            break;
        }
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
        SDL_UpdateTexture(texture, nullptr, image.pixels.data(), image.width * 4);
        entry.levels.push_back(texture);

        if (entry.levels.size() == kMaxLevels || std::min(image.width, image.height) < 8) {
            break;
        }
        image = muiHalveImage(image);
    }
    return entry;
}

// One piece of a picture along an axis: from / to on the screen and in it.
struct NineStrip {
    float from;
    float to;
    float textureFrom;
    float textureTo;
};

static void nineStrips(const MuiNineAxis& axis, float ends, int size, float scale, std::vector<NineStrip>& strips)
{
    auto add = [&strips](float from, float to, float textureFrom, float textureTo) {
        if (to > from) {
            strips.push_back({ from, to, textureFrom, textureTo });
        }
    };

    add(axis.position[0], axis.position[1], axis.texture[0], axis.texture[1]);

    float from = axis.position[1];
    float to = axis.position[2];
    float textureFrom = axis.texture[1];
    float textureTo = axis.texture[2];
    float middle = size - ends;
    if (ends > 0.0f && muiNineRepeats(to - from, middle, scale) > 1) {
        // The wear next to the corners is there once, the calm half between
        // is what repeats.
        float side = std::round(middle * 0.25f * scale);
        float textureSide = (textureTo - textureFrom) * 0.25f;
        add(from, from + side, textureFrom, textureFrom + textureSide);
        from += side;
        to -= side;
        textureFrom += textureSide;
        textureTo -= textureSide;
        float length = to - from;
        int count = muiNineRepeats(length, middle * 0.5f, scale);
        for (int index = 0; index < count; index++) {
            bool mirrored = index % 2 != 0;
            add(from + std::round(length * index / count), from + std::round(length * (index + 1) / count),
                mirrored ? textureTo : textureFrom, mirrored ? textureFrom : textureTo);
        }
        add(to, to + side, textureTo, textureTo + textureSide);
    } else {
        add(from, to, textureFrom, textureTo);
    }

    add(axis.position[2], axis.position[3], axis.texture[2], axis.texture[3]);
}

bool muiDrawNinePatch(const MuiNinePatch& patch, const MuiRect& rect, float scale, MuiColor tint)
{
    if (gRenderer == nullptr) {
        return false;
    }

    const PngTexture& png = pngTexture(patch.path);
    if (png.levels.empty()) {
        return false;
    }
    if (rect.w <= 0.0f || rect.h <= 0.0f) {
        return true;
    }

    scale = muiNineScale(rect.w, rect.h, patch.left, patch.top, patch.right, patch.bottom, scale);
    MuiNineAxis across = muiNineAxis(rect.x, rect.w, png.width, patch.left, patch.right, scale);
    MuiNineAxis down = muiNineAxis(rect.y, rect.h, png.height, patch.top, patch.bottom, scale);

    std::vector<NineStrip> columns;
    std::vector<NineStrip> rows;
    nineStrips(across, patch.left + patch.right, png.width, scale, columns);
    nineStrips(down, patch.top + patch.bottom, png.height, scale, rows);

    gVertices.clear();
    for (const NineStrip& row : rows) {
        for (const NineStrip& column : columns) {
            gVertices.push_back(vertex(column.from, row.from, tint, column.textureFrom, row.textureFrom));
            gVertices.push_back(vertex(column.to, row.from, tint, column.textureTo, row.textureFrom));
            gVertices.push_back(vertex(column.to, row.to, tint, column.textureTo, row.textureTo));
            gVertices.push_back(vertex(column.from, row.from, tint, column.textureFrom, row.textureFrom));
            gVertices.push_back(vertex(column.to, row.to, tint, column.textureTo, row.textureTo));
            gVertices.push_back(vertex(column.from, row.to, tint, column.textureFrom, row.textureTo));
        }
    }

    SDL_Texture* texture = png.levels[muiMipLevel(scale, static_cast<int>(png.levels.size()))];
    SDL_RenderGeometry(gRenderer, texture, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
    return true;
}

bool muiDrawPictureTurned(const char* path, const MuiRect& rect, float degrees, float pivotX, float pivotY)
{
    if (gRenderer == nullptr) {
        return false;
    }

    const PngTexture& png = pngTexture(path);
    if (png.levels.empty()) {
        return false;
    }

    float angle = degrees * 3.14159265f / 180.0f;
    float sine = std::sin(angle);
    float cosine = std::cos(angle);
    MuiColor tint = { 255, 255, 255, 255 };
    auto corner = [&](float u, float v) {
        float x = (u - pivotX) * rect.w;
        float y = (v - pivotY) * rect.h;
        return vertex(rect.x + pivotX * rect.w + x * cosine - y * sine, rect.y + pivotY * rect.h + x * sine + y * cosine, tint, u, v);
    };

    gVertices.clear();
    gVertices.push_back(corner(0.0f, 0.0f));
    gVertices.push_back(corner(1.0f, 0.0f));
    gVertices.push_back(corner(1.0f, 1.0f));
    gVertices.push_back(corner(0.0f, 0.0f));
    gVertices.push_back(corner(1.0f, 1.0f));
    gVertices.push_back(corner(0.0f, 1.0f));
    SDL_Texture* texture = png.levels[muiMipLevel(rect.h / png.height, static_cast<int>(png.levels.size()))];
    SDL_RenderGeometry(gRenderer, texture, gVertices.data(), static_cast<int>(gVertices.size()), nullptr, 0);
    return true;
}

MuiRect muiFitRect(const MuiRect& rect, float width, float height)
{
    if (width <= 0.0f || height <= 0.0f) {
        return rect;
    }

    float scale = std::min(rect.w / width, rect.h / height);
    float w = width * scale;
    float h = height * scale;
    return { rect.x + (rect.w - w) / 2.0f, rect.y + (rect.h - h) / 2.0f, w, h };
}

std::vector<std::u32string> muiWrapText(const std::u32string& text, float width, float size)
{
    std::vector<std::u32string> lines;

    // Explicit line breaks first.
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find(U'\n', start);
        std::u32string paragraph = text.substr(start, end == std::u32string::npos ? std::u32string::npos : end - start);

        std::u32string line;
        size_t position = 0;
        while (position < paragraph.size()) {
            size_t space = paragraph.find(U' ', position);
            std::u32string word = paragraph.substr(position, space == std::u32string::npos ? std::u32string::npos : space - position);
            position = space == std::u32string::npos ? paragraph.size() : space + 1;

            std::u32string candidate = line.empty() ? word : line + U" " + word;
            if (!line.empty() && muiTextWidth(candidate, size) > width) {
                lines.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
        }
        lines.push_back(line);

        if (end == std::u32string::npos) {
            break;
        }
        start = end + 1;
    }

    return lines;
}

} // namespace fallout
