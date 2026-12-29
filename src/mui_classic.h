#ifndef FALLOUT_MUI_CLASSIC_H_
#define FALLOUT_MUI_CLASSIC_H_

#include "mui_metal.h"

#include <string>

namespace fallout {

// The "Classic" look of the mobile UI (`[touch] interface_style=1`): dark
// olive cast metal, black glass, engraved ochre letters, old paper, as the
// 1998 interface. Same places and sizes as the modern look: mui_metal.cc asks
// here first. Pictures: tools/pipboy/slice_classic.py. The functions drawing a
// part return false when its picture is missing, nothing is drawn then.

bool muiIsClassic();

// Letters engraved in the metal; `muiDrawText` puts a dark edge under this
// very color (whatever its alpha).
inline constexpr MuiColor kMuiEngraved = muiRgb(0xD6A83A);
inline constexpr MuiColor kMuiEngravedDim = muiRgb(0xA8863A);
// On ochre and on red metal.
inline constexpr MuiColor kMuiEngravedDark = muiRgb(0x1E1503);
inline constexpr MuiColor kMuiEngravedDanger = muiRgb(0xFFE2C4);
// On the old paper, and its own color.
inline constexpr MuiColor kMuiPaperInk = muiRgb(0x1C1206);
inline constexpr MuiColor kMuiPaperInkDim = muiRgb(0x3E2810);
inline constexpr MuiColor kMuiPaperShade = muiRgb(0xA88A5E);

bool muiClassicKey(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, MuiColor* content);
bool muiClassicGlassKey(const MuiRect& rect, float rim, const MuiKeyState& state);
bool muiClassicPlate(const MuiRect& rect, float dp, Uint8 alpha);
bool muiClassicScreen(const MuiRect& rect, float frame, float dp);
bool muiClassicThinScreen(const MuiRect& rect, float dp);
bool muiClassicPipeScreen(const MuiRect& rect, float dp);
// Small black window, its lower edges ochre.
bool muiClassicWindow(const MuiRect& rect, float dp, Uint8 alpha);
bool muiClassicNameplate(const MuiRect& rect, float dp);
// Small plate under a name.
bool muiClassicLabel(const MuiRect& rect, float dp);
// Folder tab with slanted sides.
bool muiClassicTab(const MuiRect& rect, const MuiKeyState& state, MuiColor* content);
bool muiClassicPaper(const MuiRect& rect, float dp);
// Joins a counter to a screen.
bool muiClassicConnector(const MuiRect& rect);
bool muiClassicTube(const MuiRect& rect, float dp, float ratio);
bool muiClassicTray(const MuiRect& rect, float dp, bool lit);
// A diskette in the middle of [rect]; [paper] is where its label is.
bool muiClassicDisk(const MuiRect& rect, MuiRect* paper);
bool muiClassicSpeaker(const MuiRect& rect);
bool muiClassicSwitch(const MuiRect& rect, float dp, bool on, bool pressed);
bool muiClassicSlider(const MuiRect& rect, float dp, float ratio, bool pressed);

// The classic picture in place of the modern part at [path]. Parts it has
// none of stay, [tint] takes them to the olive metal.
const char* muiClassicPart(const char* path, MuiColor* tint);

} // namespace fallout

#endif /* FALLOUT_MUI_CLASSIC_H_ */
