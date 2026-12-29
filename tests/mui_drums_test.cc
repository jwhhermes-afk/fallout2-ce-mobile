#include "mui_drums.h"

#include <cmath>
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

static bool at(const MuiDrums& drums, int drum, float position)
{
    return std::fabs(drums.position(drum) - position) < 0.0001f;
}

// Frames of 60 a second until every drum is at [text], up to a second.
static int framesTo(MuiDrums& drums, const std::u32string& text)
{
    for (int frame = 1; frame <= 60; frame++) {
        drums.update(text, 1.0f / 60.0f);
        bool there = true;
        int drum = 0;
        for (char32_t character : text) {
            if (muiIsDrumDigit(character)) {
                there = there && at(drums, drum++, static_cast<float>(character - U'0'));
            }
        }
        if (there) {
            return frame;
        }
    }
    return 1000;
}

int main()
{
    MuiDrums drums;
    drums.set(U"045");
    check(at(drums, 0, 0) && at(drums, 1, 4) && at(drums, 2, 5), "shown at once");

    // Back when the number gets smaller, other drums stay.
    drums.update(U"042", 0.02f);
    check(at(drums, 1, 4) && drums.position(2) < 5.0f && drums.position(2) > 4.0f, "turns back");
    check(framesTo(drums, U"042") < 30, "gets there");

    // Forward through 9 to 0.
    drums.set(U"009");
    drums.update(U"010", 0.02f);
    check(drums.position(2) > 9.0f && drums.position(1) > 0.0f && drums.position(1) < 1.0f, "forward through 9");
    check(framesTo(drums, U"010") < 20, "one digit is quick");

    // Back through 0 to 9.
    drums.set(U"100");
    drums.update(U"099", 0.02f);
    check(drums.position(0) < 1.0f && drums.position(1) > 9.0f && drums.position(2) > 9.0f, "back through 0");

    // The longest turn.
    drums.set(U"999");
    check(framesTo(drums, U"000") <= 32, "half a second at most");

    // Changed on the way: goes on from where it is.
    drums.set(U"010");
    drums.update(U"015", 0.05f);
    float before = drums.position(2);
    drums.update(U"012", 0.0f);
    check(at(drums, 2, before), "no jump on the way");
    check(framesTo(drums, U"012") < 32, "the last number is shown");

    // Time and date go forward only.
    drums.set(U"23:59");
    drums.update(U"00:00", 0.02f);
    check(drums.position(0) > 2.0f && drums.position(1) > 3.0f && drums.position(3) > 9.0f, "midnight forward");

    // Changed every frame (resting), then stops.
    int minutes = 0;
    for (int frame = 0; frame < 200; frame++) {
        minutes = (minutes + 7) % 60;
        drums.update(std::u32string(U"10:") + static_cast<char32_t>(U'0' + minutes / 10) + static_cast<char32_t>(U'0' + minutes % 10), 0.016f);
        for (int drum = 0; drum < 4; drum++) {
            check(drums.position(drum) >= 0.0f && drums.position(drum) < 10.0f, "within the drum");
        }
    }
    check(framesTo(drums, U"11:30") < 32, "stops at the time");

    drums.update(U"1000", 0.02f);
    drums.update(U"999", 0.02f);
    check(at(drums, 0, 9) && at(drums, 2, 9), "other number of drums at once");

    if (failures == 0) {
        printf("OK\n");
    }
    return failures == 0 ? 0 : 1;
}
