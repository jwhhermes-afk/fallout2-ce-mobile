#include "card_art_ink.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace fallout {

bool cardArtInkFromPicture(const unsigned char* rgba, int width, int height, int maxWidth, int maxHeight, CardArtInk* ink)
{
    if (rgba == nullptr || width <= 0 || height <= 0 || maxWidth <= 0 || maxHeight <= 0) {
        return false;
    }

    // Tones over white: transparent is empty paper.
    std::vector<unsigned char> tones(static_cast<size_t>(width) * height);
    for (size_t index = 0; index < tones.size(); index++) {
        const unsigned char* pixel = rgba + index * 4;
        int tone = (pixel[0] * 77 + pixel[1] * 150 + pixel[2] * 29) >> 8;
        tones[index] = static_cast<unsigned char>(255 - (255 - tone) * pixel[3] / 255);
    }

    // The paper is the usual tone of the picture's edge.
    size_t counts[256] = {};
    size_t total = 0;
    auto count = [&](int x, int y) {
        counts[tones[static_cast<size_t>(y) * width + x]]++;
        total++;
    };
    for (int x = 0; x < width; x++) {
        count(x, 0);
        count(x, height - 1);
    }
    for (int y = 0; y < height; y++) {
        count(0, y);
        count(width - 1, y);
    }
    int paper = 0;
    for (size_t sum = counts[0]; sum * 2 < total; sum += counts[paper]) {
        paper++;
    }

    // From faint (the paper's grain, traces of compression) to solid ink.
    constexpr float kFaint = 0.25f;
    constexpr float kSolid = 0.7f;
    float range = paper >= 128 ? static_cast<float>(-paper) : static_cast<float>(255 - paper);
    std::array<unsigned char, 256> opacity;
    for (int tone = 0; tone < 256; tone++) {
        float share = ((tone - paper) / range - kFaint) / (kSolid - kFaint);
        opacity[tone] = static_cast<unsigned char>(std::clamp(share, 0.0f, 1.0f) * 255.0f + 0.5f);
    }

    int left = width;
    int top = height;
    int right = 0;
    int bottom = 0;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            unsigned char& value = tones[static_cast<size_t>(y) * width + x];
            value = opacity[value];
            if (value >= 128) {
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x + 1);
                bottom = std::max(bottom, y + 1);
            }
        }
    }
    if (left >= right) {
        return false;
    }

    // A little room around the lines.
    int margin = std::max(right - left, bottom - top) / 50 + 1;
    left = std::max(left - margin, 0);
    top = std::max(top - margin, 0);
    right = std::min(right + margin, width);
    bottom = std::min(bottom + margin, height);
    int partWidth = right - left;
    int partHeight = bottom - top;

    double scale = std::min({ 1.0, static_cast<double>(maxWidth) / partWidth, static_cast<double>(maxHeight) / partHeight });
    ink->width = std::clamp(static_cast<int>(std::lround(partWidth * scale)), 1, maxWidth);
    ink->height = std::clamp(static_cast<int>(std::lround(partHeight * scale)), 1, maxHeight);

    // Every pixel is the average of the area it covers: columns, then rows.
    auto reduce = [](int from, int to, int index, auto add) {
        double start = static_cast<double>(index) * from / to;
        double end = static_cast<double>(index + 1) * from / to;
        for (int position = static_cast<int>(start); position < from && position < end; position++) {
            double share = std::min(end, position + 1.0) - std::max(start, static_cast<double>(position));
            add(position, static_cast<float>(share * to / from));
        }
    };
    std::vector<float> rows(static_cast<size_t>(ink->width) * partHeight, 0.0f);
    for (int x = 0; x < ink->width; x++) {
        reduce(partWidth, ink->width, x, [&](int position, float share) {
            for (int y = 0; y < partHeight; y++) {
                rows[static_cast<size_t>(y) * ink->width + x] += tones[static_cast<size_t>(top + y) * width + left + position] * share;
            }
        });
    }
    ink->alpha.resize(static_cast<size_t>(ink->width) * ink->height);
    std::vector<float> line(ink->width);
    for (int y = 0; y < ink->height; y++) {
        std::fill(line.begin(), line.end(), 0.0f);
        reduce(partHeight, ink->height, y, [&](int position, float share) {
            for (int x = 0; x < ink->width; x++) {
                line[x] += rows[static_cast<size_t>(position) * ink->width + x] * share;
            }
        });
        for (int x = 0; x < ink->width; x++) {
            ink->alpha[static_cast<size_t>(y) * ink->width + x] = static_cast<unsigned char>(std::clamp(line[x] + 0.5f, 0.0f, 255.0f));
        }
    }
    return true;
}

std::vector<unsigned char> cardArtEnlarge(const std::vector<unsigned char>& rgba, int width, int height, int scale)
{
    if (width <= 0 || height <= 0 || scale <= 0 || rgba.size() != static_cast<size_t>(width) * height * 4) {
        return {};
    }

    // Catmull-Rom between the pixels' centers.
    auto weightsOf = [scale](int index, int* start, float* weights) {
        float position = (index + 0.5f) / scale - 0.5f;
        float whole = std::floor(position);
        float t = position - whole;
        *start = static_cast<int>(whole) - 1;
        weights[0] = 0.5f * (-t + 2.0f * t * t - t * t * t);
        weights[1] = 0.5f * (2.0f - 5.0f * t * t + 3.0f * t * t * t);
        weights[2] = 0.5f * (t + 4.0f * t * t - 3.0f * t * t * t);
        weights[3] = 0.5f * (-t * t + t * t * t);
    };

    int newWidth = width * scale;
    int newHeight = height * scale;
    int start;
    float weights[4];
    std::vector<float> rows(static_cast<size_t>(newWidth) * height * 4, 0.0f);
    for (int x = 0; x < newWidth; x++) {
        weightsOf(x, &start, weights);
        for (int index = 0; index < 4; index++) {
            int from = std::clamp(start + index, 0, width - 1);
            for (int y = 0; y < height; y++) {
                for (int channel = 0; channel < 4; channel++) {
                    rows[(static_cast<size_t>(y) * newWidth + x) * 4 + channel] += rgba[(static_cast<size_t>(y) * width + from) * 4 + channel] * weights[index];
                }
            }
        }
    }

    std::vector<unsigned char> result(static_cast<size_t>(newWidth) * newHeight * 4);
    std::vector<float> line(static_cast<size_t>(newWidth) * 4);
    for (int y = 0; y < newHeight; y++) {
        weightsOf(y, &start, weights);
        std::fill(line.begin(), line.end(), 0.0f);
        for (int index = 0; index < 4; index++) {
            const float* row = &rows[static_cast<size_t>(std::clamp(start + index, 0, height - 1)) * newWidth * 4];
            for (size_t position = 0; position < line.size(); position++) {
                line[position] += row[position] * weights[index];
            }
        }
        unsigned char* target = &result[static_cast<size_t>(y) * newWidth * 4];
        for (size_t position = 0; position < line.size(); position++) {
            target[position] = static_cast<unsigned char>(std::clamp(line[position] + 0.5f, 0.0f, 255.0f));
        }
    }
    return result;
}

} // namespace fallout
