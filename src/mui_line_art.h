#ifndef MUI_LINE_ART_H
#define MUI_LINE_ART_H

#include <vector>

namespace fallout {

// Enlarges a small line drawing (dark ink on paper) into smooth lines.
//
// [luminance] holds width * height tones (0-255, negative where the picture is
// transparent). The result is the ink's opacity (0-255), [scale] times larger
// on both sides: jagged edges and short gaps of a line are smoothed along the
// line, so that it stays sharp across.
std::vector<unsigned char> muiSmoothLineArt(const std::vector<float>& luminance, int width, int height, int scale);

} // namespace fallout

#endif /* MUI_LINE_ART_H */
