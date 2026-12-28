#include "mui_nine_patch.h"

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

int main()
{
    // Corners keep their size whatever the length.
    MuiNineAxis axis = muiNineAxis(10.0f, 300.0f, 200, 40.0f, 20.0f, 0.5f);
    check(axis.position[0] == 10.0f && axis.position[1] == 30.0f, "first end");
    check(axis.position[2] == 300.0f && axis.position[3] == 310.0f, "last end");
    check(axis.texture[1] == 0.2f && axis.texture[2] == 0.9f, "cuts in the picture");

    // Cuts are on whole pixels and never cross.
    axis = muiNineAxis(0.4f, 33.3f, 200, 40.0f, 40.0f, 0.413f);
    for (int index = 0; index < 4; index++) {
        check(axis.position[index] == static_cast<int>(axis.position[index]), "whole pixels");
        check(index == 0 || axis.position[index] >= axis.position[index - 1], "in order");
    }

    // Too small for the corners: they shrink, all alike.
    check(muiNineScale(300.0f, 100.0f, 40.0f, 40.0f, 40.0f, 40.0f, 1.0f) == 1.0f, "scale kept");
    check(muiNineScale(300.0f, 40.0f, 40.0f, 40.0f, 40.0f, 40.0f, 1.0f) == 0.5f, "scale reduced");
    check(muiNineScale(300.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f) == 1.0f, "no ends");

    // The middle: stretched up to twice, then an odd number of copies.
    check(muiNineRepeats(100.0f, 100.0f, 0.5f) == 1, "stretched twice");
    check(muiNineRepeats(110.0f, 100.0f, 0.5f) == 3, "repeated");
    check(muiNineRepeats(310.0f, 100.0f, 0.5f) == 5, "odd number");
    check(muiNineRepeats(100.0f, 100.0f, 0.0f) == 1, "nothing to repeat");

    check(muiMipLevel(1.0f, 5) == 0 && muiMipLevel(0.6f, 5) == 0, "own size");
    check(muiMipLevel(0.5f, 5) == 1 && muiMipLevel(0.2f, 5) == 2, "halved");
    check(muiMipLevel(0.01f, 3) == 2 && muiMipLevel(0.0f, 3) == 2, "smallest");

    // Transparent magenta must not show at the edge of a green picture.
    MuiImage image;
    image.width = 3;
    image.height = 1;
    image.pixels = { 0, 200, 0, 255, 255, 0, 255, 0, 255, 0, 255, 0 };
    MuiImage half = muiHalveImage(image);
    check(half.width == 2 && half.height == 1, "half size");
    check(half.pixels[0] == 0 && half.pixels[1] == 200 && half.pixels[2] == 0 && half.pixels[3] == 128, "half's color");
    muiBleedImage(image);
    check(image.pixels[4] == 0 && image.pixels[5] == 200 && image.pixels[6] == 0 && image.pixels[7] == 0, "color of the edge");

    if (failures == 0) {
        printf("mui_nine_patch_test: OK\n");
    }
    return failures == 0 ? 0 : 1;
}
