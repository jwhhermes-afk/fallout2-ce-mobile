#ifndef FALLOUT_JOURNAL_BOOK_H_
#define FALLOUT_JOURNAL_BOOK_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fallout {

// The player's journal (port enhancement): conversations as they were held
// and what happened to quests, with when and where. The engine keeps only the
// quests' global variables, so all of it is written down as it happens
// (quest_journal.h) and kept in a file of its own in the save's folder: a
// save without it (made by another engine or an earlier build) loads as
// before.
//
// Engine-independent; texts are UTF-8.

// Game time and place.
struct JournalMoment {
    int year = 0;
    int month = 0;
    int day = 0;
    // HHMM, as `gameTimeGetHour`.
    int hour = 0;
    int map = -1;
    int elevation = 0;
};

struct JournalLine {
    // The player's answer, otherwise the speaker's words.
    bool player = false;
    std::string text;

    bool operator==(const JournalLine& other) const { return player == other.player && text == other.text; }
};

struct JournalConversation {
    // 1 and up, unique in the book.
    int id = 0;
    std::string name;
    // The speaker's script: people of the same name are told apart by it.
    int script = -1;
    JournalMoment moment;
    std::vector<JournalLine> lines;
};

// A quest's global variable changed from [from] to [to].
struct JournalEvent {
    int gvar = -1;
    int from = 0;
    int to = 0;
    // `JournalConversation::id`, 0 - not in a conversation.
    int conversation = 0;
    JournalMoment moment;
};

class JournalBook {
public:
    // Texts of conversations kept, bytes: past it the oldest ones without
    // quests go.
    static constexpr size_t kMaxTextBytes = 3 * 1024 * 1024;

    void clear();

    // A conversation starts; it's written down with its first line or quest
    // event, `say`'s [greeting] (a line over the speaker's head) alone isn't
    // enough. Ends the one going on.
    void beginConversation(const std::string& name, int script, const JournalMoment& moment);
    void say(bool player, const std::string& text, bool greeting = false);
    void endConversation();
    bool inConversation() const { return talking; }

    // The variable of a quest changed, in the conversation going on if any.
    void questChanged(int gvar, int from, int to, const JournalMoment& moment);

    const std::vector<JournalConversation>& conversations() const { return conversationList; }
    const std::vector<JournalEvent>& events() const { return eventList; }
    const JournalConversation* findConversation(int id) const;

    // Quests the player has opened in the journal (any key).
    bool isSeen(int key) const;
    void markSeen(int key);

    // Changes with the contents.
    unsigned int revision() const { return revisionNumber; }

    // [stamp] - the save the file belongs to (its game time): a file left
    // from another save isn't read.
    std::string serialize(std::uint32_t stamp) const;
    // Replaces the contents; false - not a whole journal of [stamp], nothing
    // is changed.
    bool parse(const std::string& data, std::uint32_t stamp);

    // Adds what [later] wrote after this book's end.
    void append(const JournalBook& later);

    // Drops the oldest conversations without quests until the texts take at
    // most [maxBytes].
    void trim(size_t maxBytes);

private:
    std::vector<JournalConversation> conversationList;
    std::vector<JournalEvent> eventList;
    std::vector<int> seen;
    int nextId = 1;
    unsigned int revisionNumber = 0;

    // The conversation going on: not in the list until something is written
    // down.
    bool talking = false;
    bool written = false;
    JournalConversation current;

    void writeCurrent();
    bool hasEvents(int conversation) const;
};

} // namespace fallout

#endif /* FALLOUT_JOURNAL_BOOK_H_ */
