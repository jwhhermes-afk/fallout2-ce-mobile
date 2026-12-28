#ifndef FALLOUT_MUI_NINE_PATCH_H_
#define FALLOUT_MUI_NINE_PATCH_H_

#include <vector>

namespace fallout {

// Stretching of the mobile UI's pictures by nine parts, without the drawing
// itself (`muiDrawNinePatch` in mui_draw.h).

// One axis of a picture cut in three: where the cuts are on the screen
// (pixels) and in the picture (0-1).
struct MuiNineAxis {
    float position[4];
    float texture[4];
};

// Output pixels per picture pixel the ends are drawn at: [scale], less when
// they don't fit [width] x [height] (all the four alike, so that corners keep
// their shape).
float muiNineScale(float width, float height, float left, float top, float right, float bottom, float scale);

// [size] of the picture with ends [first] and [last] over [length] from
// [start]; the cuts are on whole pixels, so the parts meet without seams.
MuiNineAxis muiNineAxis(float start, float length, int size, float first, float last, float scale);

// How many times the middle, [size] picture pixels long, is repeated over
// [length] output pixels so that it isn't stretched more than twice. Every
// other copy is mirrored, and the number is odd: the copies meet each other
// and both ends without seams.
int muiNineRepeats(float length, float size, float scale);

// RGBA image, bytes R, G, B, A.
struct MuiImage {
    int width = 0;
    int height = 0;
    std::vector<unsigned char> pixels;
};

// Half the size (rounded up), transparent pixels don't tint the edges.
MuiImage muiHalveImage(const MuiImage& image);

// Gives fully transparent pixels next to visible ones their color: smooth
// scaling mixes them in at the edges.
void muiBleedImage(MuiImage& image);

// Which halving (0 - the picture itself) of [count] to draw at [scale]
// output pixels per picture pixel: never more than twice too large.
int muiMipLevel(float scale, int count);

} // namespace fallout

#endif /* FALLOUT_MUI_NINE_PATCH_H_ */
