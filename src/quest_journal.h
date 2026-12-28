#ifndef FALLOUT_QUEST_JOURNAL_H_
#define FALLOUT_QUEST_JOURNAL_H_

#include "journal_book.h"
#include "obj_types.h"

namespace fallout {

// CE: The journal of the game going on (journal_book.h): the dialog, the
// scripts' global variables and the saves tell it what happens, the Pip-Boy
// shows it.

const JournalBook& questJournalGet();

void questJournalReset();

// The conversation with [speaker]. [window] - told by the dialog's window
// (scripts can open it without the "talk" action): ignored in a conversation
// begun by the action, which goes on after its window closes.
void questJournalBeginConversation(Object* speaker, bool window);
void questJournalEndConversation(bool window);

// Said in the dialog's window, in the game's charset.
void questJournalAddReply(const char* text);
void questJournalAddAnswer(const char* text);
// A line over [speaker]'s head: kept when it's who the player talks to.
void questJournalAddFloat(Object* speaker, const char* text);

// Global variable [gvar] is about to change.
void questJournalVarChanged(int gvar, int from, int to);

void questJournalMarkSeen(int key);

// The journal's file [path] of the save made at [gameTime]. Loading adds what
// happened since `questJournalReset` (the map's scripts run while a save
// loads) after what the file has; no file or another save's - only that.
bool questJournalSave(const char* path, unsigned int gameTime);
void questJournalLoad(const char* path, unsigned int gameTime);

} // namespace fallout

#endif /* FALLOUT_QUEST_JOURNAL_H_ */
