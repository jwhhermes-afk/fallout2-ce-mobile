#ifndef FALLOUT_SCREEN_ORIENTATION_H_
#define FALLOUT_SCREEN_ORIENTATION_H_

namespace fallout {

// CE: The phone held upright or sideways: chosen in the settings (`[touch]
// orientation`), or as it is held; the screen turns while the game runs.
//
// Upright the game's screen is 640 columns wide and as tall as the display's
// proportions make it, the HUD has a layout of its own (hud_layout.cc), and
// the game screens too (`muiIsUprightContent`).

enum ScreenOrientation {
    SCREEN_ORIENTATION_SIDEWAYS,
    SCREEN_ORIENTATION_UPRIGHT,
    SCREEN_ORIENTATION_AUTO,
};

// The choice is there: a phone or a tablet, not a computer or a browser.
bool screenOrientationCanChange();

// The one chosen; none yet (an earlier build's settings): as the screen is.
ScreenOrientation screenOrientationChosen();

bool screenIsPortrait();

// Turns the screen when it isn't as chosen (or as the device is held). From
// the game's input (`inputGetInput`): not while the map loads, a movie or
// another window made for the screen as it is shows, or a menu is open at a
// place on the map - then as soon as they end.
void screenOrientationUpdate();

} // namespace fallout

#endif /* FALLOUT_SCREEN_ORIENTATION_H_ */
