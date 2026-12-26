#ifndef FALLOUT_CARD_ART_H_
#define FALLOUT_CARD_ART_H_

#include <string>
#include <vector>

#include "art.h"

namespace fallout {

// The player's own pictures for the character screen's cards instead of the
// game's (skilldex drawings): chosen on the device, kept in the app's folder
// and shared by its games. Nothing of them is in the app itself.

// Pictures can be chosen here (Android).
bool cardArtCanChoose();

// Changes with every picture added or removed.
unsigned int cardArtVersion();

bool cardArtExists(const FrmId& frmId);

// The player's picture: opacity of its lines by rows, false when there's
// none.
bool cardArtLoad(const FrmId& frmId, std::vector<unsigned char>& alpha, int* width, int* height);

// Opens the system's choice of a picture. It's shown once chosen and read,
// `cardArtVersion` tells when.
void cardArtChoose(const FrmId& frmId);

// Opens the system's choice of an archive with pictures made of
// `cardArtSaveAll`'s: each goes to the card of the number its name starts
// with, the cards with none in the archive stay as they are.
void cardArtChooseAll();

// Back to the game's picture.
void cardArtRemove(const FrmId& frmId);

// Puts the game's own picture, enlarged, in the device's gallery under
// [name].
bool cardArtSaveOriginal(const FrmId& frmId, const std::u32string& name);

// All the game's own pictures, enlarged, as one archive in the device's
// downloads. Reads them at once, the archive is written off the game's
// thread and then offered to other apps. [nameOf]: what a picture is of,
// empty: named after its file. False when it can't be started.
bool cardArtSaveAll(std::u32string (*nameOf)(SkillDexFrameId frameId));

} // namespace fallout

#endif /* FALLOUT_CARD_ART_H_ */
