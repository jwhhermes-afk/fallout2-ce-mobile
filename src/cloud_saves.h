#ifndef FALLOUT_CLOUD_SAVES_H_
#define FALLOUT_CLOUD_SAVES_H_

namespace fallout {

// The game's saves on several devices, shared through a file of the player's
// on Google Drive (Android: CloudSaves.java, which reads and writes it in the
// background and lets the player choose it). Saves of another device go to
// slots of their own (loadsave.h `lsgMobileIsCloudSlot`).

// The app can do it.
bool cloudSavesSupported();

// The file is being looked at since the game was opened: a newer save may
// come.
bool cloudSavesAreChecked();
// The last look didn't work (no connection, the file is gone).
bool cloudSavesFailed();

// Main menu's and game's loops: makes saves that came the game's own. Their
// number, 0 - none came.
int cloudSavesUpdate();

} // namespace fallout

#endif /* FALLOUT_CLOUD_SAVES_H_ */
