#ifndef FALLOUT_MUI_METAL_H_
#define FALLOUT_MUI_METAL_H_

#include "mui_draw.h"

namespace fallout {

// The mobile UI's worn metal look: plates with screws, raised keys in dark
// sockets, green glass screens. Drawn from shapes and a generated grain, no
// art of the game. [dp] is output pixels per dp everywhere.

enum class MuiKeyKind {
    // Cream key with dark letters.
    Cream,
    // Dark metal key with cream letters (icons, small keys).
    Dark,
    // Dark metal key with amber letters in an amber frame (confirm).
    Amber,
    // The same in red (delete, overwrite).
    Danger,
};

struct MuiKeyState {
    bool pressed = false;
    // Lit green (chosen).
    bool lit = false;
    bool disabled = false;
};

// The key; the color of what stands on it is returned, [offset] is how far
// it moves down when pressed.
MuiColor muiDrawKey(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, float* offset = nullptr);

// Metal body; [screws] in the corners where there is room.
void muiDrawPlate(const MuiRect& rect, float dp, bool screws, Uint8 alpha = 255);

// Green glass sunk into the metal around it.
void muiDrawGlass(const MuiRect& rect, float dp, float radius, bool lit = false, Uint8 alpha = 255);

// Signal lamp.
void muiDrawLamp(float x, float y, float radius, bool on);

} // namespace fallout

#endif /* FALLOUT_MUI_METAL_H_ */
