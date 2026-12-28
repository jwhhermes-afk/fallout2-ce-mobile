// The journal's book test (src/journal_book.cc): what is written down of a
// conversation, quest events in and out of one, repeated small talk, the
// limit, the save file (whole, cut, broken, of another save).

#include <stdio.h>
#include <stdlib.h>

#include <string>

#include "journal_book.h"

using namespace fallout;

#define CHECK(condition)                                                   \
    do {                                                                   \
        if (!(condition)) {                                                \
            fprintf(stderr, "FAIL: line %d: %s\n", __LINE__, #condition); \
            exit(EXIT_FAILURE);                                            \
        }                                                                  \
    } while (false)

static JournalMoment at(int day, int map = 3)
{
    JournalMoment moment;
    moment.year = 2241;
    moment.month = 7;
    moment.day = day;
    moment.hour = 915;
    moment.map = map;
    return moment;
}

static void talk(JournalBook& book, const char* name, int day, const char* reply, const char* answer)
{
    book.beginConversation(name, 7, at(day));
    book.say(false, reply);
    book.say(true, answer);
    book.endConversation();
}

int main()
{
    JournalBook book;

    // Nothing said, or only a line over the head: not written down.
    book.beginConversation("Guard", 1, at(1));
    book.say(false, "Move along.", true);
    book.endConversation();
    CHECK(book.conversations().empty());
    book.say(false, "Nobody's here");
    CHECK(book.conversations().empty());

    // With a quest that line is kept.
    book.beginConversation("Guard", 1, at(1));
    book.say(false, "The boss wants you.", true);
    book.questChanged(50, 0, 1, at(1));
    book.endConversation();
    CHECK(book.conversations().size() == 1 && book.conversations()[0].lines.size() == 1);
    CHECK(book.events().size() == 1 && book.events()[0].conversation == book.conversations()[0].id);

    // Steps of one conversation are one event, the lines after it are there.
    book.beginConversation("Elder", 2, at(2));
    book.say(false, "Find the GECK.");
    book.questChanged(10, 0, 1, at(2));
    book.questChanged(10, 1, 2, at(2));
    book.questChanged(10, 2, 2, at(2));
    book.say(true, "I will.");
    book.endConversation();
    CHECK(book.events().size() == 2 && book.events()[1].from == 0 && book.events()[1].to == 2);
    CHECK(book.conversations().back().lines.size() == 2);

    // Out of a conversation: a day at one place is one event.
    book.questChanged(10, 2, 3, at(3));
    book.questChanged(10, 3, 4, at(3));
    book.questChanged(10, 4, 5, at(4));
    CHECK(book.events().size() == 4 && book.events()[2].to == 4 && book.events()[2].conversation == 0);

    // The same small talk stays once, the last; one with a quest stays.
    talk(book, "Trader", 5, "Hello.", "Bye.");
    talk(book, "Trader", 6, "Hello.", "Bye.");
    talk(book, "Trader", 7, "Hello.", "Let me see.");
    CHECK(book.conversations().size() == 4 && book.conversations()[2].moment.day == 6);
    book.beginConversation("Elder", 2, at(8));
    book.say(false, "Find the GECK.");
    book.say(true, "I will.");
    book.endConversation();
    CHECK(book.conversations().size() == 5);

    book.markSeen(123);
    book.markSeen(123);
    CHECK(book.isSeen(123) && !book.isSeen(124));

    // Saved and loaded.
    std::string file = book.serialize(777);
    JournalBook loaded;
    CHECK(loaded.parse(file, 777));
    CHECK(loaded.serialize(777) == file);
    CHECK(loaded.conversations()[1].name == "Elder" && loaded.conversations()[1].lines[1].player);
    CHECK(loaded.findConversation(loaded.events()[1].conversation) == &loaded.conversations()[1]);
    CHECK(loaded.findConversation(1000) == nullptr);
    CHECK(loaded.isSeen(123));

    // Of another save, cut or broken: refused, what is there stays.
    CHECK(!loaded.parse(file, 778));
    for (size_t size = 0; size < file.size(); size++) {
        CHECK(!loaded.parse(file.substr(0, size), 777));
    }
    for (size_t index = 0; index < file.size(); index++) {
        std::string broken = file;
        broken[index] = static_cast<char>(broken[index] ^ 0xFF);
        JournalBook other;
        other.parse(broken, 777);
    }
    CHECK(loaded.serialize(777) == file);

    // What happened while the save was loading goes after it.
    JournalBook later;
    later.beginConversation("Guard", 1, at(9));
    later.say(false, "Halt!");
    later.questChanged(60, 0, 1, at(9));
    later.endConversation();
    size_t count = loaded.conversations().size();
    loaded.append(later);
    CHECK(loaded.conversations().size() == count + 1);
    CHECK(loaded.findConversation(loaded.events().back().conversation)->name == "Guard");
    talk(loaded, "Trader", 10, "New.", "Yes.");
    CHECK(loaded.findConversation(loaded.conversations().back().id) == &loaded.conversations().back());

    // The limit: the oldest without quests go, those with quests stay.
    loaded.trim(0);
    for (const JournalConversation& conversation : loaded.conversations()) {
        CHECK(conversation.name == "Elder" || conversation.name == "Guard");
    }
    CHECK(loaded.conversations().size() == 3);

    // Saved in the middle of a conversation, cleared in the middle.
    loaded.beginConversation("Vic", 9, at(11));
    loaded.say(false, "Hi.");
    CHECK(loaded.conversations().back().name == "Vic");
    loaded.clear();
    CHECK(loaded.conversations().empty() && !loaded.inConversation());
    loaded.endConversation();

    printf("OK\n");
    return 0;
}
