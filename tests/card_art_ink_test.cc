#include "card_art_ink.h"

#include <stdio.h>

using namespace fallout;

static int failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition) {
        printf("FAILED: %s\n", what);
        failures++;
    }
}

// Square of [ink] (50..150) on [paper], 400 x 300, with faint grain.
static std::vector<unsigned char> square(int paper, int ink)
{
    std::vector<unsigned char> rgba(400 * 300 * 4, 255);
    for (int y = 0; y < 300; y++) {
        for (int x = 0; x < 400; x++) {
            bool inside = x >= 50 && x < 150 && y >= 50 && y < 150;
            int tone = inside ? ink : paper + (paper >= 128 ? -1 : 1) * ((x * 7 + y * 3) % 15);
            for (int channel = 0; channel < 3; channel++) {
                rgba[(y * 400 + x) * 4 + channel] = static_cast<unsigned char>(tone);
            }
        }
    }
    return rgba;
}

static void checkSquare(const std::vector<unsigned char>& rgba, const char* what)
{
    CardArtInk ink;
    check(cardArtInkFromPicture(rgba.data(), 400, 300, 960, 720, &ink), what);
    // Margins cut to 3 pixels, not enlarged.
    check(ink.width == 106 && ink.height == 106, "margins");
    check(ink.alpha.size() == 106 * 106 && ink.alpha[53 * 106 + 53] == 255 && ink.alpha[0] == 0, "lines");
}

int main()
{
    checkSquare(square(255, 0), "dark on light");
    checkSquare(square(20, 230), "light on dark");

    // Transparent is empty paper whatever its color.
    std::vector<unsigned char> clear = square(255, 0);
    for (size_t index = 0; index < clear.size(); index += 4) {
        if (clear[index] != 0) {
            clear[index] = clear[index + 1] = clear[index + 2] = clear[index + 3] = 0;
        }
    }
    checkSquare(clear, "transparent background");

    CardArtInk ink;
    check(cardArtInkFromPicture(square(255, 0).data(), 400, 300, 53, 720, &ink) && ink.width == 53 && ink.height == 53, "reduced");
    check(ink.alpha[26 * 53 + 26] == 255 && ink.alpha[0] == 0, "reduced lines");
    check(!cardArtInkFromPicture(square(255, 250).data(), 400, 300, 960, 720, &ink), "empty picture");
    check(!cardArtInkFromPicture(nullptr, 0, 0, 960, 720, &ink), "no picture");

    std::vector<unsigned char> flat(5 * 4 * 4, 90);
    std::vector<unsigned char> large = cardArtEnlarge(flat, 5, 4, 6);
    bool same = large.size() == 30 * 24 * 4;
    for (unsigned char value : large) {
        same = same && value == 90;
    }
    check(same, "enlarged");
    check(cardArtEnlarge(flat, 5, 5, 6).empty(), "wrong size");

    if (failures == 0) {
        printf("card_art_ink_test: OK\n");
    }
    return failures == 0 ? 0 : 1;
}
