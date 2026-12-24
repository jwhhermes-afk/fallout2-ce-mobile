#include "mui_line_art.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace fallout {

namespace {

    // Tones that are ink for certain, and the paper's darkest ones.
    constexpr float kInk = 27.0f;
    constexpr float kPaper = 72.0f;

    // Lighter tones are the ink's soft edge only where they are darker than
    // the paper right around them (stains are wide and grain is faint) and
    // touch the ink: a clear line is followed to its end, faint tones only a
    // few pixels away.
    constexpr int kPaperRadius = 3;
    constexpr float kGrain = 0.18f;
    constexpr float kInkSeed = 0.25f;
    constexpr float kClearLine = 0.3f;
    constexpr int kFaintReach = 5;

    // Smoothing along the lines, in the picture's pixels.
    constexpr float kBlur = 0.5f;
    constexpr float kTensorBlur = 1.3f;
    constexpr float kStep = 0.75f;
    constexpr int kSteps = 4;
    constexpr float kReach = 1.5f;

    // How much ink is where the edge of a line passes: less for a thin line on
    // empty paper, more where lines are dense, so that the gaps between them
    // stay open. And the edge's softness (half, in enlarged pixels).
    constexpr float kDensityBlur = 1.5f;
    constexpr float kThinEdge = 0.2f;
    constexpr float kDenseEdge = 0.55f;
    constexpr float kEdgeSoftness = 0.75f;

    struct Field {
        int width;
        int height;
        std::vector<float> values;

        Field(int width, int height)
            : width(width)
            , height(height)
            , values(static_cast<size_t>(width) * height, 0.0f)
        {
        }

        float& at(int x, int y) { return values[static_cast<size_t>(y) * width + x]; }

        float clamped(int x, int y) const
        {
            x = std::clamp(x, 0, width - 1);
            y = std::clamp(y, 0, height - 1);
            return values[static_cast<size_t>(y) * width + x];
        }

        // Pixel centers are at whole coordinates.
        float sample(float x, float y) const
        {
            x = std::clamp(x, 0.0f, static_cast<float>(width - 1));
            y = std::clamp(y, 0.0f, static_cast<float>(height - 1));
            int left = static_cast<int>(x);
            int top = static_cast<int>(y);
            int right = std::min(left + 1, width - 1);
            int bottom = std::min(top + 1, height - 1);
            float fx = x - left;
            float fy = y - top;
            const float* upper = &values[static_cast<size_t>(top) * width];
            const float* lower = &values[static_cast<size_t>(bottom) * width];
            float a = upper[left] + (upper[right] - upper[left]) * fx;
            float b = lower[left] + (lower[right] - lower[left]) * fx;
            return a + (b - a) * fy;
        }
    };

    // Combines (min or max) the pixels of the square around every pixel.
    template <typename Combine>
    Field window(const Field& source, int radius, Combine combine)
    {
        Field rows(source.width, source.height);
        Field result(source.width, source.height);
        for (int y = 0; y < source.height; y++) {
            for (int x = 0; x < source.width; x++) {
                float value = source.clamped(x, y);
                for (int offset = -radius; offset <= radius; offset++) {
                    value = combine(value, source.clamped(x + offset, y));
                }
                rows.at(x, y) = value;
            }
        }
        for (int y = 0; y < source.height; y++) {
            for (int x = 0; x < source.width; x++) {
                float value = rows.clamped(x, y);
                for (int offset = -radius; offset <= radius; offset++) {
                    value = combine(value, rows.clamped(x, y + offset));
                }
                result.at(x, y) = value;
            }
        }
        return result;
    }

    Field blur(const Field& source, float sigma)
    {
        int radius = static_cast<int>(std::ceil(sigma * 2.5f));
        std::vector<float> weights;
        float total = 0.0f;
        for (int offset = -radius; offset <= radius; offset++) {
            weights.push_back(std::exp(-offset * offset / (2.0f * sigma * sigma)));
            total += weights.back();
        }

        Field rows(source.width, source.height);
        Field result(source.width, source.height);
        for (int y = 0; y < source.height; y++) {
            for (int x = 0; x < source.width; x++) {
                float value = 0.0f;
                for (int offset = -radius; offset <= radius; offset++) {
                    value += source.clamped(x + offset, y) * weights[offset + radius];
                }
                rows.at(x, y) = value / total;
            }
        }
        for (int y = 0; y < source.height; y++) {
            for (int x = 0; x < source.width; x++) {
                float value = 0.0f;
                for (int offset = -radius; offset <= radius; offset++) {
                    value += rows.clamped(x, y + offset) * weights[offset + radius];
                }
                result.at(x, y) = value / total;
            }
        }
        return result;
    }

    // Smooth enlargement (cubic B-spline: no overshoot at the edges).
    Field enlarge(const Field& source, int scale)
    {
        std::vector<std::array<float, 4>> weights(scale);
        std::vector<int> starts(scale);
        for (int phase = 0; phase < scale; phase++) {
            float position = (phase + 0.5f) / scale - 0.5f;
            float start = std::floor(position);
            float t = position - start;
            starts[phase] = static_cast<int>(start) - 1;
            weights[phase] = {
                (1.0f - t) * (1.0f - t) * (1.0f - t) / 6.0f,
                (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f,
                (-3.0f * t * t * t + 3.0f * t * t + 3.0f * t + 1.0f) / 6.0f,
                t * t * t / 6.0f,
            };
        }

        Field rows(source.width * scale, source.height);
        for (int y = 0; y < rows.height; y++) {
            for (int x = 0; x < rows.width; x++) {
                int phase = x % scale;
                float value = 0.0f;
                for (int index = 0; index < 4; index++) {
                    value += source.clamped(x / scale + starts[phase] + index, y) * weights[phase][index];
                }
                rows.at(x, y) = value;
            }
        }
        Field result(rows.width, source.height * scale);
        for (int y = 0; y < result.height; y++) {
            int phase = y % scale;
            for (int x = 0; x < result.width; x++) {
                float value = 0.0f;
                for (int index = 0; index < 4; index++) {
                    value += rows.clamped(x, y / scale + starts[phase] + index) * weights[phase][index];
                }
                result.at(x, y) = value;
            }
        }
        return result;
    }

    // How much of each pixel is ink (0-1).
    Field inkOf(const std::vector<float>& luminance, int width, int height)
    {
        Field tones(width, height);
        float brightest = 0.0f;
        for (float tone : luminance) {
            brightest = std::max(brightest, tone);
        }
        for (size_t index = 0; index < luminance.size(); index++) {
            tones.values[index] = luminance[index] >= 0.0f ? luminance[index] : brightest;
        }

        Field paper = window(tones, kPaperRadius, [](float a, float b) { return std::max(a, b); });
        paper = window(paper, kPaperRadius, [](float a, float b) { return std::min(a, b); });

        Field ink(width, height);
        Field edge(width, height);
        std::vector<int> front;
        std::vector<bool> reached(luminance.size(), false);
        for (size_t index = 0; index < luminance.size(); index++) {
            ink.values[index] = std::clamp((kPaper - tones.values[index]) / (kPaper - kInk), 0.0f, 1.0f);
            if (paper.values[index] > kPaper) {
                float share = (paper.values[index] - tones.values[index]) / (paper.values[index] - kInk);
                edge.values[index] = std::clamp((share - kGrain) / (1.0f - kGrain), 0.0f, 1.0f);
            }
            if (ink.values[index] >= kInkSeed) {
                reached[index] = true;
                front.push_back(static_cast<int>(index));
            }
        }

        for (int step = 0; !front.empty(); step++) {
            std::vector<int> next;
            for (int index : front) {
                ink.values[index] = std::max(ink.values[index], edge.values[index]);
                int x = index % width;
                int y = index / width;
                for (int ny = std::max(y - 1, 0); ny <= std::min(y + 1, height - 1); ny++) {
                    for (int nx = std::max(x - 1, 0); nx <= std::min(x + 1, width - 1); nx++) {
                        int neighbor = ny * width + nx;
                        if (!reached[neighbor] && edge.values[neighbor] > (step < kFaintReach ? 0.0f : kClearLine)) {
                            reached[neighbor] = true;
                            next.push_back(neighbor);
                        }
                    }
                }
            }
            front.swap(next);
        }
        return ink;
    }

} // namespace

std::vector<unsigned char> muiSmoothLineArt(const std::vector<float>& luminance, int width, int height, int scale)
{
    if (width <= 0 || height <= 0 || scale <= 0 || luminance.size() != static_cast<size_t>(width) * height) {
        return {};
    }

    Field ink = inkOf(luminance, width, height);

    // Direction of the lines: the doubled angle of the gradient (so that both
    // sides of a line agree) and how sure it is.
    Field soft = blur(ink, 0.7f);
    Field cosines(width, height);
    Field sines(width, height);
    Field energy(width, height);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            float gx = soft.clamped(x + 1, y) - soft.clamped(x - 1, y);
            float gy = soft.clamped(x, y + 1) - soft.clamped(x, y - 1);
            cosines.at(x, y) = gx * gx - gy * gy;
            sines.at(x, y) = 2.0f * gx * gy;
            energy.at(x, y) = gx * gx + gy * gy;
        }
    }
    cosines = blur(cosines, kTensorBlur);
    sines = blur(sines, kTensorBlur);
    energy = blur(energy, kTensorBlur);

    // Unit vectors along the lines and their certainty, on a finer grid.
    constexpr int kGrid = 3;
    struct Direction {
        float x = 0.0f;
        float y = 0.0f;
        float certainty = 0.0f;
    };
    std::vector<Direction> directions(static_cast<size_t>(width) * height * kGrid * kGrid);
    for (int row = 0; row < height * kGrid; row++) {
        for (int column = 0; column < width * kGrid; column++) {
            float x = (column + 0.5f) / kGrid - 0.5f;
            float y = (row + 0.5f) / kGrid - 0.5f;
            float c = cosines.sample(x, y);
            float s = sines.sample(x, y);
            float length = std::sqrt(c * c + s * s);
            if (length < 1e-7f) {
                continue;
            }
            // Half of the angle, turned by 90 degrees.
            c /= length;
            float gx = std::sqrt(std::max((1.0f + c) * 0.5f, 0.0f));
            float gy = std::sqrt(std::max((1.0f - c) * 0.5f, 0.0f));
            Direction& direction = directions[static_cast<size_t>(row) * width * kGrid + column];
            direction.x = s < 0.0f ? gy : -gy;
            direction.y = gx;
            direction.certainty = std::min(length / (energy.sample(x, y) + 1e-7f), 1.0f);
        }
    }
    // Position in the picture's pixels, their corners at whole coordinates.
    auto along = [&](float x, float y) -> const Direction& {
        int column = std::clamp(static_cast<int>(x * kGrid), 0, width * kGrid - 1);
        int row = std::clamp(static_cast<int>(y * kGrid), 0, height * kGrid - 1);
        return directions[static_cast<size_t>(row) * width * kGrid + column];
    };

    Field density = blur(ink, kDensityBlur);
    Field base = enlarge(blur(ink, kBlur), scale);
    // Nothing to smooth further than this from the ink.
    Field near = window(ink, 2, [](float a, float b) { return std::max(a, b); });

    Field smooth(base.width, base.height);
    for (int y = 0; y < base.height; y++) {
        for (int x = 0; x < base.width; x++) {
            if (near.at(x / scale, y / scale) <= 0.0f) {
                continue;
            }

            float centerX = (x + 0.5f) / scale;
            float centerY = (y + 0.5f) / scale;
            const Direction& start = along(centerX, centerY);
            float reach = kReach * start.certainty * start.certainty;
            float value = base.at(x, y);
            float total = 1.0f;
            if (reach > 0.2f) {
                float weights[kSteps];
                for (int step = 0; step < kSteps; step++) {
                    float distance = (step + 1) * kStep;
                    weights[step] = std::exp(-distance * distance / (2.0f * reach * reach));
                }
                for (int side = -1; side <= 1; side += 2) {
                    float px = centerX;
                    float py = centerY;
                    float dx = start.x * side;
                    float dy = start.y * side;
                    for (int step = 0; step < kSteps && weights[step] > 0.02f; step++) {
                        px += dx * kStep;
                        py += dy * kStep;
                        value += weights[step] * base.clamped(static_cast<int>(px * scale), static_cast<int>(py * scale));
                        total += weights[step];

                        const Direction& next = along(px, py);
                        float turn = next.x * dx + next.y * dy;
                        if (std::fabs(turn) < 0.5f) {
                            break;
                        }
                        dx = turn < 0.0f ? -next.x : next.x;
                        dy = turn < 0.0f ? -next.y : next.y;
                    }
                }
            }
            smooth.at(x, y) = value / total;
        }
    }

    // The edge of the line: a clean cut, softened by about a pixel whatever
    // the slope there.
    std::vector<unsigned char> result(smooth.values.size(), 0);
    for (int y = 0; y < smooth.height; y++) {
        for (int x = 0; x < smooth.width; x++) {
            float value = smooth.at(x, y);
            if (value <= 0.0f) {
                continue;
            }
            float gx = (smooth.clamped(x + 1, y) - smooth.clamped(x - 1, y)) * 0.5f;
            float gy = (smooth.clamped(x, y + 1) - smooth.clamped(x, y - 1)) * 0.5f;
            float slope = std::max(std::sqrt(gx * gx + gy * gy), 0.02f);
            float edge = kThinEdge + kDenseEdge * density.sample((x + 0.5f) / scale - 0.5f, (y + 0.5f) / scale - 0.5f);
            float opacity = std::clamp(0.5f + (value - edge) / (slope * 2.0f * kEdgeSoftness), 0.0f, 1.0f);
            result[static_cast<size_t>(y) * smooth.width + x] = static_cast<unsigned char>(opacity * 255.0f + 0.5f);
        }
    }
    return result;
}

} // namespace fallout
