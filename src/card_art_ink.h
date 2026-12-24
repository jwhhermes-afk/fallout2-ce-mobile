#ifndef FALLOUT_CARD_ART_INK_H_
#define FALLOUT_CARD_ART_INK_H_

#include <vector>

namespace fallout {

// Opacity of a drawing's lines (0-255, by rows).
struct CardArtInk {
    int width = 0;
    int height = 0;
    std::vector<unsigned char> alpha;
};

// The lines of a drawing made outside the game (RGBA, any size): dark on a
// light background or light on a dark one. Its empty margins are cut off and
// it's reduced to [maxWidth] x [maxHeight] (never enlarged). False when there
// are no lines on it.
bool cardArtInkFromPicture(const unsigned char* rgba, int width, int height, int maxWidth, int maxHeight, CardArtInk* ink);

// Picture (RGBA) enlarged [scale] times, smoothly.
std::vector<unsigned char> cardArtEnlarge(const std::vector<unsigned char>& rgba, int width, int height, int scale);

} // namespace fallout

#endif /* FALLOUT_CARD_ART_INK_H_ */
