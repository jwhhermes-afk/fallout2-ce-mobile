#include "mui_drums.h"

#include <algorithm>
#include <cmath>

namespace fallout {

void MuiDrums::set(const std::u32string& text)
{
    _text = text;
    _drums.clear();
    for (char32_t character : text) {
        if (muiIsDrumDigit(character)) {
            _drums.push_back({ static_cast<int>(character - U'0'), 0.0f });
        }
    }
}

void MuiDrums::update(const std::u32string& text, float seconds)
{
    if (text != _text) {
        if (text.size() != _text.size()) {
            set(text);
            return;
        }

        // The same length: compared as text the order is the numbers'.
        bool number = std::all_of(text.begin(), text.end(), muiIsDrumDigit);
        bool forward = !number || text > _text;

        std::vector<float> positions;
        for (size_t index = 0; index < _drums.size(); index++) {
            positions.push_back(position(static_cast<int>(index)));
        }

        set(text);
        if (positions.size() != _drums.size()) {
            return;
        }

        for (size_t index = 0; index < _drums.size(); index++) {
            float left = _drums[index].digit - positions[index];
            // A drum standing at its digit already stays.
            if (std::fabs(left) < 0.001f) {
                continue;
            }
            if (forward && left < 0.0f) {
                left += 10.0f;
            } else if (!forward && left > 0.0f) {
                left -= 10.0f;
            }
            _drums[index].left = left;
        }
    }

    // Fast at first, slower to the end. A long frame doesn't skip it all.
    constexpr float kSlowest = 4.5f;
    constexpr float kPull = 7.0f;
    seconds = std::clamp(seconds, 0.0f, 0.05f);
    for (Drum& drum : _drums) {
        float left = std::fabs(drum.left);
        left = std::max(left - std::max(left * kPull, kSlowest) * seconds, 0.0f);
        drum.left = std::copysign(left, drum.left);
    }
}

float MuiDrums::position(int drum) const
{
    if (drum < 0 || drum >= static_cast<int>(_drums.size())) {
        return 0.0f;
    }

    float position = std::fmod(_drums[drum].digit - _drums[drum].left + 20.0f, 10.0f);
    return position >= 10.0f ? 0.0f : position;
}

} // namespace fallout
