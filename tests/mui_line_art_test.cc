#include "mui_line_art.h"

#include <cstdio>
#include <vector>

namespace fallout {

static int gFailures = 0;

static void check(bool condition, const char* what)
{
    if (!condition) {
        printf("FAILED: %s\n", what);
        gFailures++;
    }
}

constexpr int kWidth = 40;
constexpr int kHeight = 30;
constexpr int kScale = 5;
constexpr float kPaperTone = 150.0f;

static unsigned char inkAt(const std::vector<unsigned char>& ink, int x, int y)
{
    return ink[static_cast<size_t>(y * kScale + kScale / 2) * kWidth * kScale + x * kScale + kScale / 2];
}

static void testBlankPaper()
{
    // A wide stain, faint grain and a transparent corner aren't ink.
    std::vector<float> tones(kWidth * kHeight, kPaperTone);
    for (int y = 0; y < kHeight; y++) {
        for (int x = 0; x < kWidth; x++) {
            tones[y * kWidth + x] += (x * 7 + y * 3) % 5;
            if (x > 20 && y > 12) {
                tones[y * kWidth + x] -= 60.0f;
            }
        }
    }
    tones[0] = -1.0f;
    bool blank = true;
    for (unsigned char value : muiSmoothLineArt(tones, kWidth, kHeight, kScale)) {
        blank = blank && value == 0;
    }
    check(blank, "paper stays blank");
}

static void testLineGaps()
{
    // Dashes with soft tones between them make a whole line.
    std::vector<float> tones(kWidth * kHeight, kPaperTone);
    for (int x = 5; x < 35; x++) {
        tones[15 * kWidth + x] = x % 3 == 0 ? 85.0f : 10.0f;
    }
    std::vector<unsigned char> ink = muiSmoothLineArt(tones, kWidth, kHeight, kScale);
    check(ink.size() == static_cast<size_t>(kWidth * kHeight * kScale * kScale), "enlarged size");
    bool whole = true;
    for (int x = 7; x < 33; x++) {
        whole = whole && inkAt(ink, x, 15) > 200;
    }
    check(whole, "line without gaps");
    check(inkAt(ink, 20, 12) == 0 && inkAt(ink, 20, 18) == 0, "line stays thin");
}

static void testFill()
{
    std::vector<float> tones(kWidth * kHeight, kPaperTone);
    for (int y = 10; y < 20; y++) {
        for (int x = 10; x < 30; x++) {
            tones[y * kWidth + x] = 5.0f;
        }
    }
    std::vector<unsigned char> ink = muiSmoothLineArt(tones, kWidth, kHeight, kScale);
    check(inkAt(ink, 20, 15) == 255 && inkAt(ink, 11, 15) == 255, "filled area stays filled");
    check(inkAt(ink, 7, 15) == 0 && inkAt(ink, 20, 22) == 0, "filled area keeps its size");
}

static void testBadInput()
{
    check(muiSmoothLineArt({}, 0, 0, kScale).empty(), "empty picture");
    check(muiSmoothLineArt({ 1.0f }, 2, 2, kScale).empty(), "wrong size");
}

} // namespace fallout

int main()
{
    fallout::testBlankPaper();
    fallout::testLineGaps();
    fallout::testFill();
    fallout::testBadInput();

    if (fallout::gFailures == 0) {
        printf("mui_line_art_test: OK\n");
    }
    return fallout::gFailures == 0 ? 0 : 1;
}
