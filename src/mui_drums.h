#ifndef FALLOUT_MUI_DRUMS_H_
#define FALLOUT_MUI_DRUMS_H_

#include <string>
#include <vector>

namespace fallout {

// Turning of a counter's number drums, without the drawing itself
// (`muiDrawCounter` in mui_metal.h).

inline bool muiIsDrumDigit(char32_t character)
{
    return character >= U'0' && character <= U'9';
}

class MuiDrums {
public:
    // The digits are there at once: a counter just shown.
    void set(const std::u32string& text);

    // Called every frame with the text to show and the time since the last
    // one. Every drum turns on its own through the digits between: forward
    // when the number grows, back when it gets smaller, always forward for a
    // time or a date. Half a second at most, whatever the change; never waits
    // for anything. Another number of drums is shown at once.
    void update(const std::u32string& text, float seconds);

    // What the drum is at, 0 up to 10: 3.25 - a quarter of the way from 3
    // to 4 (from 9 to 0 after 9).
    float position(int drum) const;

private:
    struct Drum {
        int digit;
        // Digits left to turn to it, negative - back.
        float left;
    };

    std::u32string _text;
    std::vector<Drum> _drums;
};

} // namespace fallout

#endif /* FALLOUT_MUI_DRUMS_H_ */
