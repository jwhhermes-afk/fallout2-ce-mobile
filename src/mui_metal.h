#ifndef FALLOUT_MUI_METAL_H_
#define FALLOUT_MUI_METAL_H_

#include "mui_draw.h"
#include "mui_icons.h"

#include <string>

namespace fallout {

// The mobile UI's worn metal look: plates with screws, raised keys in dark
// sockets, green glass screens. Keys and plates are the pictures below, or
// shapes with a generated grain where there are none. No art of the game.
// [dp] is output pixels per dp everywhere.

// dp per pixel of the pictures' ends.
inline constexpr float kMuiPatchScale = 0.145f;

// The drawn parts (`muiDrawNinePatch`), cut from their sheets by
// tools/pipboy/slice_ui.py. Keys in a thin dark socket:
constexpr MuiNinePatch muiKeyPatch(const char* path)
{
    return { path, 75.0f, 75.0f, 75.0f, 75.0f };
}
inline constexpr MuiNinePatch kMuiKeyCream = muiKeyPatch("art\\intrface\\pip_key_cream.png");
inline constexpr MuiNinePatch kMuiKeyCreamDown = muiKeyPatch("art\\intrface\\pip_key_cream_down.png");
inline constexpr MuiNinePatch kMuiKeyCreamLit = muiKeyPatch("art\\intrface\\pip_key_cream_lit.png");
inline constexpr MuiNinePatch kMuiKeyCreamOff = muiKeyPatch("art\\intrface\\pip_key_cream_off.png");
inline constexpr MuiNinePatch kMuiKeyDark = muiKeyPatch("art\\intrface\\pip_key_dark.png");
inline constexpr MuiNinePatch kMuiKeyDarkDown = muiKeyPatch("art\\intrface\\pip_key_dark_down.png");
inline constexpr MuiNinePatch kMuiKeyDarkAmber = muiKeyPatch("art\\intrface\\pip_key_dark_amber.png");
inline constexpr MuiNinePatch kMuiKeyDarkRed = muiKeyPatch("art\\intrface\\pip_key_dark_red.png");

// Light of a lamp key, white, stretched over the whole key: in the key's own
// picture it would break up into a cross.
inline constexpr MuiNinePatch kMuiKeyGlow = { "art\\intrface\\pip_key_glow.png", 0.0f, 0.0f, 0.0f, 0.0f };

// The same keys in a wide metal frame with screws, for large buttons.
constexpr MuiNinePatch muiFramePatch(const char* path)
{
    return { path, 125.0f, 125.0f, 125.0f, 125.0f };
}
inline constexpr MuiNinePatch kMuiFrameCream = muiFramePatch("art\\intrface\\pip_frame_cream.png");
inline constexpr MuiNinePatch kMuiFrameCreamDown = muiFramePatch("art\\intrface\\pip_frame_cream_down.png");
inline constexpr MuiNinePatch kMuiFrameCreamLit = muiFramePatch("art\\intrface\\pip_frame_cream_lit.png");
inline constexpr MuiNinePatch kMuiFrameCreamOff = muiFramePatch("art\\intrface\\pip_frame_cream_off.png");
inline constexpr MuiNinePatch kMuiFrameDark = muiFramePatch("art\\intrface\\pip_frame_dark.png");
inline constexpr MuiNinePatch kMuiFrameDarkDown = muiFramePatch("art\\intrface\\pip_frame_dark_down.png");
inline constexpr MuiNinePatch kMuiFrameDarkAmber = muiFramePatch("art\\intrface\\pip_frame_dark_amber.png");
inline constexpr MuiNinePatch kMuiFrameDarkRed = muiFramePatch("art\\intrface\\pip_frame_dark_red.png");

inline constexpr MuiNinePatch kMuiPanel = { "art\\intrface\\pip_panel.png", 110.0f, 110.0f, 110.0f, 110.0f };
inline constexpr MuiNinePatch kMuiScreen = { "art\\intrface\\pip_screen.png", 130.0f, 130.0f, 130.0f, 130.0f };
// Light and glare of the screen, over its glass: this far from the edges of
// the picture above.
inline constexpr MuiNinePatch kMuiScreenGlow = { "art\\intrface\\pip_screen_glow.png", 0.0f, 0.0f, 0.0f, 0.0f };
inline constexpr float kMuiScreenGlass = 49.0f;
inline constexpr MuiNinePatch kMuiPlate = { "art\\intrface\\pip_plate.png", 85.0f, 85.0f, 85.0f, 85.0f };

enum class MuiKeyKind {
    // Cream key with dark letters.
    Cream,
    // Dark metal key with cream letters (icons, small keys).
    Dark,
    // Amber lamp with dark letters (confirm).
    Amber,
    // Red lamp with light letters (delete, overwrite).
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

// The classic look (mui_classic.h) has a round red button at the left end of
// an `Amber` key: draws it over the key where there's room and returns the
// part of [rect] left for the label. Otherwise [rect] itself.
MuiRect muiDrawKeyButton(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state);

// A tab over a screen: a folder's one with slanted sides in the classic look,
// a key otherwise.
MuiColor muiDrawTab(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, float* offset = nullptr);

// Metal body; [screws] in the corners where there is room.
void muiDrawPlate(const MuiRect& rect, float dp, bool screws, Uint8 alpha = 255);

// Green glass sunk into the metal around it.
void muiDrawGlass(const MuiRect& rect, float dp, float radius, bool lit = false, Uint8 alpha = 255);

// Key with a green glass on it, for `muiDrawIconPicture`: a dark metal rim,
// the glass lit when chosen.
void muiDrawGlassKey(const MuiRect& rect, float dp, const MuiKeyState& state, float* offset = nullptr);

// The same with a thinner rim, for a line of text (its paddings are the flat
// buttons').
void muiDrawTextKey(const MuiRect& rect, float dp, const MuiKeyState& state, float* offset = nullptr);

// The round one: a metal ring around a green glass, lit while the finger is
// on it.
void muiDrawRoundGlassKey(float x, float y, float radius, float dp, bool lit, Uint8 alpha = 255);

// Classic look: the picture in the metal letters' paint.
bool muiDrawIconPainted(MuiIcon icon, float x, float y, float size, MuiColor tint = muiRgb(0xFFFFFF));

// The icon's drawn picture (green, for dark glass only; cut by
// tools/pipboy/slice_icons.py), centered at [x], [y]. false - this icon has
// none, nothing is drawn: `muiDrawIcon`. [alpha] dims it on a key that can't
// be used (`kMuiIconDisabledAlpha`).
inline constexpr Uint8 kMuiIconDisabledAlpha = 110;
bool muiDrawIconPicture(MuiIcon icon, float x, float y, float size, Uint8 alpha = 255);
bool muiHasIconPicture(MuiIcon icon);

// Metal frame with screws around a green glass screen; the content goes at
// least `kMuiScreenPadding` dp from its edges.
inline constexpr float kMuiScreenPadding = 14.0f;
void muiDrawScreen(const MuiRect& rect, float dp);

// The same with a thin frame that goes into the gaps around [rect] (3 dp), so
// what's on it is as large as without one.
void muiDrawThinScreen(const MuiRect& rect, float dp);

// The same for a large list: in the classic look the frame is a thick pipe.
void muiDrawPipeScreen(const MuiRect& rect, float dp);

// Name plate with screws for a window's title on its metal; [text] and [dim]
// are the colors to write on it with, at least `kMuiNameplatePadding` dp from
// its ends.
inline constexpr float kMuiNameplatePadding = 14.0f;
void muiDrawNameplate(const MuiRect& rect, float dp, MuiColor* text, MuiColor* dim = nullptr);

// Parts of an old device, cut by tools/pipboy/slice_parts.py and
// slice_parts_2.py.

// Round red button in a metal ring, pushed in or not.
void muiDrawPushButton(float x, float y, float radius, float dp, bool pressed);

// Window with number drums [height] high: every digit of [text] is on a drum
// (at least two of them), dots and colons are between them.
float muiCounterWidth(const std::u32string& text, float height);
// Color of the digits.
inline constexpr MuiColor kMuiCounterInk = muiRgb(0xF0E7C8);
// A changed digit turns to the new one: the drum rolls. [id] tells counters on the screen apart; shown at once when
// it wasn't there the frame before.
void muiDrawCounter(const char* id, float x, float y, float height, float dp, const std::u32string& text, MuiColor ink = kMuiCounterInk);

// Round bulbs in a thin metal rim.
enum class MuiBulb {
    Off,
    Green,
    Amber,
    Red,
};
void muiDrawBulb(float x, float y, float radius, MuiBulb bulb);

// Gauge with a needle at [ratio] (0-1, a little further when it's more);
// [frame] - in a wide ring with screws.
void muiDrawDial(float x, float y, float radius, float ratio, bool frame);

// Round knob with a mark, turned to [ratio] (0-1).
void muiDrawKnob(float x, float y, float radius, float ratio);

// Glass tube in metal ends, filled with light up to [ratio] (0-1).
void muiDrawTube(const MuiRect& rect, float dp, float ratio);

// Metal tray for an item on a green screen.
void muiDrawTray(const MuiRect& rect, float dp, bool lit);

// Data disk; what is written on its label (may be empty).
inline constexpr float kMuiDiskRatio = 190.0f / 128.0f;
void muiDrawDisk(const MuiRect& rect, const std::u32string& label);

// Radio valve, [height] high, standing on [bottom].
inline constexpr float kMuiValveRatio = 135.0f / 200.0f;
void muiDrawValve(float x, float bottom, float height, bool on);

// Paper label on sticky tape and black plastic tape under a name; the color
// to write on them with is returned.
MuiColor muiDrawPaper(const MuiRect& rect, float dp);
MuiColor muiDrawTape(const MuiRect& rect, float dp);

// Speaker grille; width to height of the picture. Nothing is drawn without
// pictures for this and the ones below: they are only decoration.
inline constexpr float kMuiSpeakerRatio = 479.0f / 280.0f;
void muiDrawSpeaker(const MuiRect& rect);
// Cable with a connector at each end, along [rect]; at least
// `kMuiCableEnds` of its heights long.
inline constexpr float kMuiCableEnds = 5.5f;
void muiDrawCable(const MuiRect& rect);
// Metal brackets on the four corners of [rect], [size] long.
void muiDrawCorners(const MuiRect& rect, float size);

// Signal lamp.
void muiDrawLamp(float x, float y, float radius, bool on);
// The amber one: something changed here.
void muiDrawChangedLamp(float x, float y, float radius);

// On / off switch at the right end of [rect]: a key sliding in a glass
// groove, both lit when on.
void muiDrawSwitch(const MuiRect& rect, float dp, bool on, bool pressed);

// Slider over [rect] at [ratio] (0-1): a grooved key on a glass groove lit
// up to it.
void muiDrawSlider(const MuiRect& rect, float dp, float ratio, bool pressed);

} // namespace fallout

#endif /* FALLOUT_MUI_METAL_H_ */
