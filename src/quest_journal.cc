#include "quest_journal.h"

#include <stdio.h>

#include <string>

#include "debug.h"
#include "game_charset.h"
#include "game_dialog.h"
#include "map.h"
#include "object.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "scripts.h"

namespace fallout {

// Files larger than any journal aren't read.
static constexpr long kMaxFileBytes = 32 * 1024 * 1024;

static JournalBook gJournal;
// The conversation going on was begun by the dialog's window.
static bool gJournalWindowConversation = false;

// Kept as UTF-8: the game's language can change between saves.
static std::string journalText(const char* text)
{
    std::string result;
    if (text == nullptr) {
        return result;
    }

    for (const unsigned char* ch = reinterpret_cast<const unsigned char*>(text); *ch != '\0'; ch++) {
        char32_t codepoint = gameCharsetDecode(*ch);
        if (codepoint < 0x80) {
            result.push_back(static_cast<char>(codepoint));
        } else if (codepoint < 0x800) {
            result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }
    return result;
}

static JournalMoment journalNow()
{
    JournalMoment moment;
    gameTimeGetDate(&moment.month, &moment.day, &moment.year);
    moment.hour = gameTimeGetHour();
    moment.map = mapGetCurrentMap();
    moment.elevation = gElevation;
    return moment;
}

const JournalBook& questJournalGet()
{
    return gJournal;
}

void questJournalReset()
{
    gJournal.clear();
    gJournalWindowConversation = false;
}

void questJournalBeginConversation(Object* speaker, bool window)
{
    if (speaker == nullptr || (window && gJournal.inConversation())) {
        return;
    }

    int scriptIndex = -1;
    Script* script;
    if (speaker->sid != -1 && scriptGetScript(speaker->sid, &script) != -1) {
        scriptIndex = script->index;
    }

    gJournalWindowConversation = window;
    gJournal.beginConversation(journalText(objectGetName(speaker)), scriptIndex, journalNow());
}

void questJournalEndConversation(bool window)
{
    if (window && !gJournalWindowConversation) {
        return;
    }

    gJournal.endConversation();
    gJournalWindowConversation = false;
}

void questJournalAddReply(const char* text)
{
    gJournal.say(false, journalText(text));
}

void questJournalAddAnswer(const char* text)
{
    gJournal.say(true, journalText(text));
}

void questJournalAddFloat(Object* speaker, const char* text)
{
    if (gJournal.inConversation() && speaker == gGameDialogSpeaker) {
        gJournal.say(false, journalText(text), true);
    }
}

void questJournalVarChanged(int gvar, int from, int to)
{
    if (from != to && pipboyIsQuestVar(gvar)) {
        gJournal.questChanged(gvar, from, to, journalNow());
    }
}

void questJournalMarkSeen(int key)
{
    gJournal.markSeen(key);
}

bool questJournalSave(const char* path, unsigned int gameTime)
{
    std::string data = gJournal.serialize(gameTime);

    FILE* stream = compat_fopen(path, "wb");
    if (stream == nullptr) {
        return false;
    }

    bool written = fwrite(data.data(), 1, data.size(), stream) == data.size();
    if (fclose(stream) != 0) {
        written = false;
    }
    if (!written) {
        // A cut one wouldn't be read anyway.
        compat_remove(path);
    }
    return written;
}

void questJournalLoad(const char* path, unsigned int gameTime)
{
    FILE* stream = compat_fopen(path, "rb");
    if (stream == nullptr) {
        return;
    }

    std::string data;
    if (fseek(stream, 0, SEEK_END) == 0) {
        long size = ftell(stream);
        if (size > 0 && size <= kMaxFileBytes && fseek(stream, 0, SEEK_SET) == 0) {
            data.resize(size);
            if (fread(&data[0], 1, data.size(), stream) != data.size()) {
                data.clear();
            }
        }
    }
    fclose(stream);

    JournalBook book;
    if (!book.parse(data, gameTime)) {
        debugPrint("LOADSAVE (CE): %s isn't the journal of this save.\n", path);
        return;
    }

    // The revision goes on: what was made of the old contents is stale.
    JournalBook later = gJournal;
    gJournal.parse(data, gameTime);
    gJournal.append(later);
}

} // namespace fallout
