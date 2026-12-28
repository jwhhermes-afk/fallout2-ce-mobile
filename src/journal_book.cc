#include "journal_book.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace fallout {

namespace {

    constexpr char kMagic[] = { 'F', '2', 'J', 'R' };
    constexpr std::uint32_t kVersion = 1;

    // Little-endian numbers and strings, texts once each.
    class Writer {
    public:
        std::string data;

        void number(std::uint32_t value)
        {
            for (int shift = 0; shift < 32; shift += 8) {
                data.push_back(static_cast<char>((value >> shift) & 0xFF));
            }
        }

        void integer(int value) { number(static_cast<std::uint32_t>(value)); }

        void moment(const JournalMoment& value)
        {
            integer(value.year);
            integer(value.month);
            integer(value.day);
            integer(value.hour);
            integer(value.map);
            integer(value.elevation);
        }
    };

    class Reader {
    public:
        explicit Reader(const std::string& data)
            : data(data)
        {
        }

        bool ok = true;

        size_t left() const { return data.size() - position; }

        std::uint32_t number()
        {
            if (left() < 4) {
                ok = false;
                return 0;
            }
            std::uint32_t value = 0;
            for (int shift = 0; shift < 32; shift += 8) {
                value |= static_cast<std::uint32_t>(static_cast<unsigned char>(data[position++])) << shift;
            }
            return value;
        }

        int integer() { return static_cast<int>(number()); }

        // Count of records of at least [size] bytes: a broken one can't ask
        // for more than the file has.
        std::uint32_t count(size_t size)
        {
            std::uint32_t value = number();
            if (value > left() / size) {
                ok = false;
                return 0;
            }
            return value;
        }

        std::string bytes(size_t size)
        {
            if (left() < size) {
                ok = false;
                return std::string();
            }
            std::string value = data.substr(position, size);
            position += size;
            return value;
        }

        JournalMoment moment()
        {
            JournalMoment value;
            value.year = integer();
            value.month = integer();
            value.day = integer();
            value.hour = integer();
            value.map = integer();
            value.elevation = integer();
            return value;
        }

    private:
        const std::string& data;
        size_t position = 0;
    };

    size_t textBytes(const JournalConversation& conversation)
    {
        size_t size = conversation.name.size();
        for (const JournalLine& line : conversation.lines) {
            size += line.text.size();
        }
        return size;
    }

    bool sameDay(const JournalMoment& a, const JournalMoment& b)
    {
        return a.year == b.year && a.month == b.month && a.day == b.day && a.map == b.map;
    }

} // namespace

void JournalBook::clear()
{
    unsigned int revision = revisionNumber;
    *this = JournalBook();
    revisionNumber = revision + 1;
}

void JournalBook::beginConversation(const std::string& name, int script, const JournalMoment& moment)
{
    endConversation();

    talking = true;
    written = false;
    current = JournalConversation();
    current.name = name;
    current.script = script;
    current.moment = moment;
}

void JournalBook::say(bool player, const std::string& text, bool greeting)
{
    if (!talking || text.empty()) {
        return;
    }

    std::vector<JournalLine>& lines = written ? conversationList.back().lines : current.lines;
    lines.push_back({ player, text });
    revisionNumber++;
    if (!greeting) {
        writeCurrent();
    }
}

void JournalBook::writeCurrent()
{
    if (written) {
        return;
    }

    current.id = nextId++;
    conversationList.push_back(std::move(current));
    written = true;
    revisionNumber++;
}

void JournalBook::endConversation()
{
    if (!talking) {
        return;
    }
    talking = false;

    if (!written) {
        return;
    }
    written = false;

    // The same small talk again: only the last one stays.
    const JournalConversation& last = conversationList.back();
    for (size_t index = conversationList.size() - 1; index-- > 0;) {
        const JournalConversation& other = conversationList[index];
        if (other.script == last.script && other.name == last.name && other.lines == last.lines && !hasEvents(other.id)) {
            conversationList.erase(conversationList.begin() + index);
            break;
        }
    }

    trim(kMaxTextBytes);
    revisionNumber++;
}

bool JournalBook::hasEvents(int conversation) const
{
    return std::any_of(eventList.begin(), eventList.end(), [&](const JournalEvent& event) { return event.conversation == conversation; });
}

void JournalBook::questChanged(int gvar, int from, int to, const JournalMoment& moment)
{
    if (from == to) {
        return;
    }

    int conversation = 0;
    if (talking) {
        writeCurrent();
        conversation = conversationList.back().id;
    }

    revisionNumber++;

    // Steps of one conversation, or of a day at one place (counters), are one
    // event.
    for (size_t index = eventList.size(); index-- > 0;) {
        JournalEvent& event = eventList[index];
        if (event.gvar != gvar) {
            continue;
        }
        if (event.conversation == conversation && event.to == from && (conversation != 0 || sameDay(event.moment, moment))) {
            event.to = to;
            return;
        }
        break;
    }

    JournalEvent event;
    event.gvar = gvar;
    event.from = from;
    event.to = to;
    event.conversation = conversation;
    event.moment = moment;
    eventList.push_back(event);
}

const JournalConversation* JournalBook::findConversation(int id) const
{
    // Ids grow along the list.
    auto it = std::lower_bound(conversationList.begin(), conversationList.end(), id, [](const JournalConversation& conversation, int value) { return conversation.id < value; });
    return it != conversationList.end() && it->id == id ? &(*it) : nullptr;
}

bool JournalBook::isSeen(int key) const
{
    return std::find(seen.begin(), seen.end(), key) != seen.end();
}

void JournalBook::markSeen(int key)
{
    if (!isSeen(key)) {
        seen.push_back(key);
        revisionNumber++;
    }
}

void JournalBook::trim(size_t maxBytes)
{
    size_t size = 0;
    for (const JournalConversation& conversation : conversationList) {
        size += textBytes(conversation);
    }
    if (size <= maxBytes) {
        return;
    }

    std::unordered_set<int> linked;
    for (const JournalEvent& event : eventList) {
        linked.insert(event.conversation);
    }
    int last = written && !conversationList.empty() ? conversationList.back().id : 0;

    auto removed = std::remove_if(conversationList.begin(), conversationList.end(), [&](const JournalConversation& conversation) {
        if (size <= maxBytes || conversation.id == last || linked.count(conversation.id) != 0) {
            return false;
        }
        size -= textBytes(conversation);
        return true;
    });
    conversationList.erase(removed, conversationList.end());
    revisionNumber++;
}

std::string JournalBook::serialize(std::uint32_t stamp) const
{
    std::unordered_map<std::string, std::uint32_t> indexes;
    std::vector<const std::string*> texts;
    auto indexOf = [&](const std::string& text) {
        auto result = indexes.emplace(text, static_cast<std::uint32_t>(texts.size()));
        if (result.second) {
            texts.push_back(&(result.first->first));
        }
        return result.first->second;
    };

    Writer body;
    body.number(static_cast<std::uint32_t>(conversationList.size()));
    for (const JournalConversation& conversation : conversationList) {
        body.integer(conversation.id);
        body.number(indexOf(conversation.name));
        body.integer(conversation.script);
        body.moment(conversation.moment);
        body.number(static_cast<std::uint32_t>(conversation.lines.size()));
        for (const JournalLine& line : conversation.lines) {
            body.number(indexOf(line.text) * 2 + (line.player ? 1 : 0));
        }
    }

    body.number(static_cast<std::uint32_t>(eventList.size()));
    for (const JournalEvent& event : eventList) {
        body.integer(event.gvar);
        body.integer(event.from);
        body.integer(event.to);
        body.integer(event.conversation);
        body.moment(event.moment);
    }

    body.number(static_cast<std::uint32_t>(seen.size()));
    for (int key : seen) {
        body.integer(key);
    }

    Writer file;
    file.data.append(kMagic, sizeof(kMagic));
    file.number(kVersion);
    file.number(stamp);
    file.number(static_cast<std::uint32_t>(texts.size()));
    for (const std::string* text : texts) {
        file.number(static_cast<std::uint32_t>(text->size()));
        file.data += *text;
    }
    file.data += body.data;
    // The end is there: the file is whole.
    file.data.append(kMagic, sizeof(kMagic));
    return file.data;
}

bool JournalBook::parse(const std::string& data, std::uint32_t stamp)
{
    const std::string magic(kMagic, sizeof(kMagic));
    Reader reader(data);
    if (reader.bytes(magic.size()) != magic || reader.number() != kVersion || reader.number() != stamp) {
        return false;
    }

    std::vector<std::string> texts(reader.count(4));
    for (std::string& text : texts) {
        text = reader.bytes(reader.number());
        if (!reader.ok) {
            return false;
        }
    }

    JournalBook book;
    int lastId = 0;
    for (std::uint32_t left = reader.count(40); left > 0 && reader.ok; left--) {
        JournalConversation conversation;
        conversation.id = reader.integer();
        std::uint32_t name = reader.number();
        conversation.script = reader.integer();
        conversation.moment = reader.moment();
        if (conversation.id <= lastId || name >= texts.size()) {
            return false;
        }
        lastId = conversation.id;
        conversation.name = texts[name];

        for (std::uint32_t lines = reader.count(4); lines > 0 && reader.ok; lines--) {
            std::uint32_t line = reader.number();
            if (line / 2 >= texts.size()) {
                return false;
            }
            conversation.lines.push_back({ line % 2 != 0, texts[line / 2] });
        }
        book.conversationList.push_back(std::move(conversation));
    }
    book.nextId = lastId + 1;

    for (std::uint32_t left = reader.count(40); left > 0 && reader.ok; left--) {
        JournalEvent event;
        event.gvar = reader.integer();
        event.from = reader.integer();
        event.to = reader.integer();
        event.conversation = reader.integer();
        event.moment = reader.moment();
        book.eventList.push_back(event);
    }

    for (std::uint32_t left = reader.count(4); left > 0 && reader.ok; left--) {
        book.seen.push_back(reader.integer());
    }

    if (reader.bytes(magic.size()) != magic || !reader.ok) {
        return false;
    }

    book.revisionNumber = revisionNumber + 1;
    *this = std::move(book);
    return true;
}

void JournalBook::append(const JournalBook& later)
{
    endConversation();

    int shift = nextId - 1;
    for (JournalConversation conversation : later.conversationList) {
        conversation.id += shift;
        nextId = conversation.id + 1;
        conversationList.push_back(std::move(conversation));
    }
    for (JournalEvent event : later.eventList) {
        if (event.conversation != 0) {
            event.conversation += shift;
        }
        eventList.push_back(event);
    }
    for (int key : later.seen) {
        markSeen(key);
    }
    revisionNumber++;
}

} // namespace fallout
