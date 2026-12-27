#ifndef FALLOUT_SCREEN_ORIENTATION_H_
#define FALLOUT_SCREEN_ORIENTATION_H_

namespace fallout {

// CE: The phone held upright (`[touch] portrait`) or sideways, switched by a
// button while the game runs: the main menu's and the game menu's.
//
// Upright the game's screen is 640 columns wide and as tall as the display's
// proportions make it, the HUD has a layout of its own (hud_layout.cc). The
// game screens laid out only for a wide screen are drawn turned by a quarter
// (mui.cc, `MuiScreen::needsWideScreen`): the phone is turned to read them.

// The buttons are there: a phone or a tablet, not a computer or a browser.
bool screenOrientationCanChange();

bool screenIsPortrait();

// Switches now. From the game's loop or the main menu's, with none of the
// game's windows open but the map's.
void screenSetPortrait(bool portrait);

} // namespace fallout

#endif /* FALLOUT_SCREEN_ORIENTATION_H_ */
