#include "mui_nine_patch.h"

#include <algorithm>
#include <cmath>

namespace fallout {

float muiNineScale(float width, float height, float left, float top, float right, float bottom, float scale)
{
    if (left + right > 0.0f) {
        scale = std::min(scale, width / (left + right));
    }
    if (top + bottom > 0.0f) {
        scale = std::min(scale, height / (top + bottom));
    }
    return std::max(scale, 0.0f);
}

MuiNineAxis muiNineAxis(float start, float length, int size, float first, float last, float scale)
{
    MuiNineAxis axis;
    axis.position[0] = std::round(start);
    axis.position[3] = std::max(std::round(start + length), axis.position[0]);
    axis.position[1] = std::min(axis.position[0] + std::round(first * scale), axis.position[3]);
    axis.position[2] = std::max(axis.position[3] - std::round(last * scale), axis.position[1]);

    axis.texture[0] = 0.0f;
    axis.texture[1] = first / size;
    axis.texture[2] = 1.0f - last / size;
    axis.texture[3] = 1.0f;
    return axis;
}

int muiNineRepeats(float length, float size, float scale)
{
    float own = size * scale;
    if (own < 1.0f || length <= own * 2.0f) {
        return 1;
    }
    int count = static_cast<int>(std::ceil(length / (own * 2.0f)));
    return count % 2 != 0 ? count : count + 1;
}

MuiImage muiHalveImage(const MuiImage& image)
{
    MuiImage result;
    result.width = (image.width + 1) / 2;
    result.height = (image.height + 1) / 2;
    result.pixels.resize(static_cast<size_t>(result.width) * result.height * 4);

    for (int y = 0; y < result.height; y++) {
        for (int x = 0; x < result.width; x++) {
            int color[3] = { 0, 0, 0 };
            int alpha = 0;
            for (int part = 0; part < 4; part++) {
                int sourceX = std::min(x * 2 + part % 2, image.width - 1);
                int sourceY = std::min(y * 2 + part / 2, image.height - 1);
                const unsigned char* source = &image.pixels[(static_cast<size_t>(sourceY) * image.width + sourceX) * 4];
                for (int channel = 0; channel < 3; channel++) {
                    color[channel] += source[channel] * source[3];
                }
                alpha += source[3];
            }

            unsigned char* pixel = &result.pixels[(static_cast<size_t>(y) * result.width + x) * 4];
            for (int channel = 0; channel < 3; channel++) {
                pixel[channel] = static_cast<unsigned char>(alpha != 0 ? (color[channel] + alpha / 2) / alpha : 0);
            }
            pixel[3] = static_cast<unsigned char>((alpha + 2) / 4);
        }
    }
    return result;
}

void muiBleedImage(MuiImage& image)
{
    // Only colors of transparent pixels change, and only visible ones are
    // read: in place.
    for (int y = 0; y < image.height; y++) {
        for (int x = 0; x < image.width; x++) {
            unsigned char* pixel = &image.pixels[(static_cast<size_t>(y) * image.width + x) * 4];
            if (pixel[3] != 0) {
                continue;
            }

            int color[3] = { 0, 0, 0 };
            int alpha = 0;
            for (int nearY = std::max(y - 1, 0); nearY <= std::min(y + 1, image.height - 1); nearY++) {
                for (int nearX = std::max(x - 1, 0); nearX <= std::min(x + 1, image.width - 1); nearX++) {
                    const unsigned char* source = &image.pixels[(static_cast<size_t>(nearY) * image.width + nearX) * 4];
                    for (int channel = 0; channel < 3; channel++) {
                        color[channel] += source[channel] * source[3];
                    }
                    alpha += source[3];
                }
            }
            for (int channel = 0; channel < 3; channel++) {
                pixel[channel] = static_cast<unsigned char>(alpha != 0 ? color[channel] / alpha : 0);
            }
        }
    }
}

int muiMipLevel(float scale, int count)
{
    int level = 0;
    while (level + 1 < count && scale * 2.0f <= 1.0f) {
        scale *= 2.0f;
        level++;
    }
    return level;
}

} // namespace fallout
