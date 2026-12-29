#include "mui.h"
#include "mui_icons.h"
#include "mui_map_view.h"
#include "mui_metal.h"
#include "mui_notify.h"
#include "mui_screens.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "automap.h"
#include "critter.h"
#include "dev_autotest.h"
#include "fps_limiter.h"
#include "game.h"
#include "game_movie.h"
#include "game_sound.h"
#include "input.h"
#include "kb.h"
#include "movie.h"
#include "object.h"
#include "pipboy.h"
#include "quest_journal.h"
#include "scripts.h"
#include "stat.h"
#include "svga.h"
#include "worldmap.h"

namespace fallout {

namespace {

    const MuiColor kBackground = muiRgb(0x060A07);
    // Chosen row, over the green screen.
    const MuiColor kSelected = muiRgb(0x4CC45C, 56);
    const MuiColor kWarning = muiRgb(0xFF6E5E);
    // New quests and the quests of conversations.
    const MuiColor kNew = muiRgb(0xFFB000);

    // Texts in `game\ce.msg`.
    constexpr int kTextQuests = 199;
    constexpr int kTextData = 200;
    constexpr int kTextMaps = 201;
    constexpr int kTextVideos = 202;
    constexpr int kTextRest = 203;
    constexpr int kTextEmpty = 204;
    constexpr int kTextRestFor = 205;
    constexpr int kTextWakeUpAt = 206;
    constexpr int kTextUntilHealed = 207;
    constexpr int kTextMinutes = 208;
    constexpr int kTextHours = 209;
    constexpr int kTextStop = 210;
    constexpr int kTextPlay = 211;
    constexpr int kTextTalks = 1015;
    constexpr int kTextNoTalks = 1016;
    constexpr int kTextGivenBy = 1017;
    constexpr int kTextWhere = 1018;
    constexpr int kTextWhen = 1019;
    constexpr int kTextNoTalk = 1020;
    constexpr int kTextNoHistory = 1021;
    constexpr int kTextReceived = 1022;
    constexpr int kTextProgress = 1023;
    constexpr int kTextMentioned = 1024;
    constexpr int kTextStateDone = 1025;
    constexpr int kTextStateActive = 1026;
    constexpr int kTextDone = 1027;
    constexpr int kTextNew = 1028;
    constexpr int kTextQuest = 1029;
    constexpr int kTextShowOnMap = 1030;
    constexpr int kTextPlaceUnknown = 1031;

    // Texts in `game\pipboy.msg`.
    constexpr int kPipboyNoQuests = 203;
    constexpr int kPipboyHitPoints = 301;
    constexpr int kPipboyCannotRest = 215;

    // Minutes of the "rest for" options (`PipboyRestDuration`).
    const int kRestMinutes[] = { 10, 30, 60, 120, 180, 240, 300, 360 };

    std::u32string gameText(const char* text)
    {
        return muiDecodeGameText(text);
    }

    std::u32string ceText(int id, const char* fallback)
    {
        return muiDecodeGameText(muiText(id, fallback));
    }

    std::u32string number(int value, int digits = 1)
    {
        std::string text = std::to_string(value);
        while (static_cast<int>(text.size()) < digits) {
            text.insert(text.begin(), '0');
        }
        return std::u32string(text.begin(), text.end());
    }

    // "HH:MM" of game time as the game keeps it (HHMM).
    std::u32string clockText(int hourMinutes)
    {
        return number(hourMinutes / 100, 2) + U":" + number(hourMinutes % 100, 2);
    }

    std::u32string dateText()
    {
        int month;
        int day;
        int year;
        gameTimeGetDate(&month, &day, &year);
        return number(day, 2) + U"." + number(month, 2) + U"." + number(year);
    }

    // "25.07.2241, 09:15".
    std::u32string momentText(const JournalMoment& moment)
    {
        return number(moment.day, 2) + U"." + number(moment.month, 2) + U"." + number(moment.year) + U", " + clockText(moment.hour);
    }

    enum class ArrowKind {
        None,
        Left,
        Right,
        Up,
        Down,
    };

    void drawArrow(MuiContext& ui, float x, float y, ArrowKind kind, MuiColor color = muiTheme().textDim)
    {
        float along = ui.dp(3.0f);
        float across = ui.dp(5.5f);
        switch (kind) {
        case ArrowKind::None:
            return;
        case ArrowKind::Left:
            muiDrawPolyline({ { x + along, y - across }, { x - along, y }, { x + along, y + across } }, ui.dp(2.0f), color);
            return;
        case ArrowKind::Right:
            muiDrawPolyline({ { x - along, y - across }, { x + along, y }, { x - along, y + across } }, ui.dp(2.0f), color);
            return;
        case ArrowKind::Up:
            muiDrawPolyline({ { x - across, y + along }, { x, y - along }, { x + across, y + along } }, ui.dp(2.0f), color);
            return;
        case ArrowKind::Down:
            muiDrawPolyline({ { x - across, y - along }, { x, y + along }, { x + across, y - along } }, ui.dp(2.0f), color);
            return;
        }
    }

    // Key with a line of text on its glass, an arrow before it.
    bool textKey(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& text, bool lit, ArrowKind arrow)
    {
        MuiKeyState state;
        state.lit = lit;
        bool tapped = ui.touchable(id, rect, &state.pressed);
        float offset;
        muiDrawTextKey(rect, ui.dp(1.0f), state, &offset);

        MuiColor color = lit || state.pressed ? muiTheme().accent : muiTheme().text;
        MuiRect label = { rect.x + ui.dp(12.0f), rect.y + offset, rect.w - ui.dp(24.0f), rect.h };
        if (arrow != ArrowKind::None) {
            drawArrow(ui, label.x + ui.dp(3.0f), label.centerY(), arrow, color);
            label.x += ui.dp(14.0f);
            label.w -= ui.dp(14.0f);
        }
        muiDrawTextAligned(text, label, muiFitTextSize(text, label.w, ui.dp(15.0f), ui.dp(9.0f)), color, MuiAlign::Center, MuiAlign::Center);
        return tapped;
    }

    // Green screen of a list or its content.
    void greenScreen(MuiContext& ui, const MuiRect& rect)
    {
        ui.region(rect);
        muiDrawThinScreen(rect, ui.dp(1.0f));
    }

    enum class Section {
        Quests,
        Talks,
        Data,
        Maps,
        Videos,
        Rest,
        Count,
    };

    // What the loop around the screen runs (not while it's drawn).
    enum class Pending {
        None,
        Rest,
        Video,
    };

    // Pip-Boy: quests with their history and conversations (quest_journal.h), holodisks (data), saved automaps, seen movies, rest.
    // Sections at the top, a list at the left, its content at the right, the
    // game screens' tabs at the edge. Works over the Pip-Boy's state and
    // rules (pipboy.h), the game's window isn't created.
    class PipboyScreen : public MuiScreen {
    public:
        Pending pending = Pending::None;
        int pendingValue = 0;
        bool resting = false;
        // Tablet windows: the roomy sizes (`muiIsTallContent`).
        bool tall = false;
        // Upright: the lists over their details.
        bool upright = false;

        PipboyScreen()
        {
            modal = true;
        }

        bool coversScreen() override { return !muiUsesWindows(); }
        bool isGameScreen() override { return true; }

        // The movie plays over the whole screen.
        bool isActive() override { return !gameMovieIsPlaying(); }

        void reset(bool rest);
        void build(MuiContext& ui) override;
        void back() override;

        void runPending();

        // Stops the movie when it ended by itself.
        void updateMovie();
        void finishMovie();

    private:
        Section section = Section::Quests;
        int quest = 0;
        // `PipboyQuest::key` of the quest whose card is shown, -1 - the list.
        int openQuest = -1;
        // Its card shows the world map; the map is shown anew.
        bool questMap = false;
        bool questMapReset = false;
        // Done quests unfolded.
        bool doneOpen = false;
        // Conversations unfolded on the card or in the talks' list.
        std::set<int> openRows;

        struct Person {
            std::u32string name;
            // `JournalConversation::id`, new ones first.
            std::vector<int> conversations;
        };
        std::vector<Person> people;
        unsigned int peopleRevision = 0;
        bool peopleReady = false;
        int person = 0;

        struct TalkLine {
            std::u32string text;
            bool player;
            // Of a paragraph's gap before it.
            float gap;
        };
        std::unordered_map<std::string, std::vector<TalkLine>> wrappedTalks;

        int holodisk = 0;
        // Holodisk whose narration was started (-1 none).
        int narratedHolodisk = -1;
        int mapLocation = 0;
        int mapEntry = 0;
        int video = 0;
        // Movie playing in the player (-1 none), shown over the whole screen.
        int playingMovie = -1;
        bool fullscreen = false;
        unsigned int controlsTime = 0;
        std::string detailKey;
        MuiMapView mapView;
        std::string mapKey;
        unsigned int now = 0;

        void buildHeader(MuiContext& ui, const MuiRect& rect);
        void buildSections(MuiContext& ui, const MuiRect& rect);
        void buildQuests(MuiContext& ui, const MuiRect& list, const MuiRect& detail);
        void buildQuestCard(MuiContext& ui, const MuiRect& rect, const PipboyQuestLocation& location, const PipboyQuest& entry);
        void questTowns(MuiContext& ui, const MuiRect& list, const std::vector<PipboyQuestLocation>& locations);
        bool questIsNew(const PipboyQuest& entry) const;
        void buildTalks(MuiContext& ui, const MuiRect& list, const MuiRect& detail);
        float journalRow(MuiContext& ui, const std::string& scrollId, const MuiRect& inner, float y, bool draw, const std::u32string& title, const JournalMoment& moment, const JournalConversation* conversation, const std::vector<std::u32string>& quests);
        const std::vector<TalkLine>& talkLines(const JournalConversation& conversation, float width, float size);
        void buildData(MuiContext& ui, const MuiRect& list, const MuiRect& detail);
        void buildMaps(MuiContext& ui, const MuiRect& list, const MuiRect& detail);
        void buildVideos(MuiContext& ui, const MuiRect& list, const MuiRect& detail);
        void buildRest(MuiContext& ui, const MuiRect& left, const MuiRect& right);
        void buildFullscreenMovie(MuiContext& ui);
        bool playerButton(MuiContext& ui, const std::string& id, const MuiRect& rect, MuiIcon icon);

        bool row(MuiContext& ui, const std::string& id, const MuiRect& rect, bool selected);
        void listRows(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::vector<std::u32string>& names, const std::vector<std::u32string>& details, int* selected, bool disks = false, const std::vector<bool>& marks = {});
        void drawEmpty(MuiContext& ui, const MuiRect& rect, const std::u32string& text);
        void drawText(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& title, const std::vector<std::u32string>& paragraphs);
        bool restButton(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& label, const std::u32string& detail, bool enabled);
        bool resetDetail(MuiContext& ui, const std::string& key);
        MuiRect textRect(MuiContext& ui, const MuiRect& rect) const;
        void scrollBody(MuiContext& ui, const std::string& id, const MuiRect& inner, const std::function<float(bool draw, float y)>& body);
    };

    PipboyScreen gPipboyScreen;

    void PipboyScreen::reset(bool rest)
    {
        finished = false;
        pending = Pending::None;
        resting = false;
        section = rest ? Section::Rest : Section::Quests;
        quest = 0;
        openQuest = -1;
        questMap = false;
        doneOpen = false;
        openRows.clear();
        person = 0;
        peopleReady = false;
        wrappedTalks.clear();
        holodisk = 0;
        narratedHolodisk = -1;
        mapLocation = 0;
        mapEntry = 0;
        video = 0;
        playingMovie = -1;
        fullscreen = false;
        detailKey.clear();
        mapKey.clear();

        // Opened to rest where it isn't allowed: the game's message.
        if (rest && !pipboyCanRest()) {
            soundPlayFile("iisxxxx1");
            muiNotify(pipboyGetText(kPipboyCannotRest), MuiNoticeKind::Warning);
        }
    }

    void PipboyScreen::back()
    {
        // Resting: stops the game's rest (as Esc does).
        if (resting) {
            pipboyStopRest();
            return;
        }

        if (fullscreen) {
            fullscreen = false;
            return;
        }

        // The quest's map, its card, the list.
        if (section == Section::Quests && openQuest != -1) {
            soundPlayFile("ib1p1xx1");
            if (questMap) {
                questMap = false;
            } else {
                openQuest = -1;
            }
            return;
        }

        finished = true;
    }

    void PipboyScreen::updateMovie()
    {
        if (playingMovie != -1 && !movieIsMobile()) {
            finishMovie();
        }
    }

    void PipboyScreen::finishMovie()
    {
        if (playingMovie == -1) {
            return;
        }

        gameMovieFinishMobile();
        playingMovie = -1;
        fullscreen = false;
    }

    void PipboyScreen::runPending()
    {
        Pending what = pending;
        pending = Pending::None;

        switch (what) {
        case Pending::Rest:
            soundPlayFile("ib1p1xx1");
            resting = true;
            // The game's rest loop runs the clock; this screen shows it.
            if (pipboyRestFor(pendingValue)) {
                finished = true;
            }
            resting = false;
            soundPlayFile("ib2lu1x1");
            break;
        case Pending::Video:
            finishMovie();
            if (gameMovieStartMobile(pendingValue)) {
                playingMovie = pendingValue;
            }
            break;
        case Pending::None:
            break;
        }
    }

    void PipboyScreen::build(MuiContext& ui)
    {
        ui.metal = true;
        ui.glassTabs = true;
        now = ui.now;

        if (fullscreen && playingMovie != -1) {
            buildFullscreenMovie(ui);
            return;
        }

        // Opaque over the map, or a window over it.
        MuiScreenFrame frame = muiScreenFrame(ui, kBackground);

        // On the metal's edge, under everything else.
        muiDrawCorners(frame.window, ui.dp(tall ? 34.0f : 28.0f));

        // Leaving the holodisks stops the narration.
        if (section != Section::Data && narratedHolodisk != -1) {
            pipboySoundStop();
            narratedHolodisk = -1;
        }

        MuiRect content = frame.content;
        MuiRect tabs = frame.tabs;
        tall = muiIsTallContent(ui);
        upright = muiIsUprightContent(ui);

        // While resting only the stop button takes touches.
        bool interactive = ui.isInteractive;
        ui.isInteractive = interactive && !resting;

        MuiGameScreenTab tab = muiGameScreenTabs(ui, tabs, "pipboy", MuiGameScreenTab::Pipboy, true);
        if (tab == MuiGameScreenTab::Back || (frame.tappedOutside && !resting)) {
            back();
        } else if (tab != MuiGameScreenTab::None && muiSwitchGameScreen(ui, tab)) {
            finished = true;
        }

        float gap = ui.dp(tall ? 10.0f : 6.0f);
        float headerHeight = ui.dp(tall ? 40.0f : 30.0f);
        float sectionsHeight = ui.dp(upright ? 60.0f : (tall ? 44.0f : 34.0f));
        buildHeader(ui, { content.x, content.y, content.w, headerHeight });
        buildSections(ui, { content.x, content.y + headerHeight + gap, content.w, sectionsHeight });

        float bodyY = content.y + headerHeight + sectionsHeight + gap * 2.0f;
        MuiRect body = { content.x, bodyY, content.w, content.bottom() - bodyY };
        float listWidth = std::round(body.w * (tall ? 0.34f : 0.37f));
        float listGap = ui.dp(tall ? 10.0f : 8.0f);
        MuiRect list = { body.x, body.y, listWidth, body.h };
        MuiRect detail = { list.right() + listGap, body.y, body.right() - list.right() - listGap, body.h };
        if (upright) {
            list = { body.x, body.y, body.w, std::floor(body.h * 0.4f) };
            detail = { body.x, list.bottom() + listGap, body.w, body.bottom() - list.bottom() - listGap };
        }

        switch (section) {
        case Section::Quests:
            buildQuests(ui, list, detail);
            break;
        case Section::Talks:
            buildTalks(ui, list, detail);
            break;
        case Section::Data:
            buildData(ui, list, detail);
            break;
        case Section::Maps:
            buildMaps(ui, list, detail);
            break;
        case Section::Videos:
            buildVideos(ui, list, detail);
            break;
        case Section::Rest:
            ui.isInteractive = interactive;
            buildRest(ui, list, detail);
            break;
        case Section::Count:
            break;
        }

        ui.isInteractive = interactive;
    }

    // Date and time on drums (the time runs while resting), holiday
    // greeting; a cable to the speaker where there's room left.
    void PipboyScreen::buildHeader(MuiContext& ui, const MuiRect& rect)
    {
        float gap = ui.dp(tall ? 8.0f : 6.0f);
        float x = rect.x;

        const char* id = "pipboy.date";
        for (const std::u32string& text : { dateText(), clockText(gameTimeGetHour()) }) {
            muiDrawCounter(id, x, rect.y, rect.h, ui.dp(1.0f), text);
            x += muiCounterWidth(text, rect.h) + gap;
            id = "pipboy.time";
        }

        const char* holiday = pipboyGetHoliday();
        if (holiday != nullptr) {
            std::u32string text = gameText(holiday);
            float padding = ui.dp(tall ? 14.0f : 9.0f);
            float room = rect.right() - x - padding * 2.0f;
            float size = muiFitTextSize(text, room, ui.dp(tall ? 16.0f : 14.0f), ui.dp(9.0f));
            MuiRect chip = { x, rect.y, std::min(muiTextWidth(text, size), room) + padding * 2.0f, rect.h };
            muiDrawGlass(chip, ui.dp(1.0f), ui.dp(5.0f));
            muiDrawTextAligned(text, chip, size, muiTheme().textDim, MuiAlign::Center, MuiAlign::Center);
            x += chip.w + gap;
        }

        float speakerWidth = rect.h * kMuiSpeakerRatio;
        MuiRect speaker = { rect.right() - speakerWidth, rect.y, speakerWidth, rect.h };
        if (speaker.x < x) {
            return;
        }

        // Plugged into the metal on both sides.
        float cableHeight = rect.h * 0.42f;
        MuiRect cable = { x - gap - ui.dp(1.0f), rect.centerY() - cableHeight / 2.0f, speaker.x - x + gap + ui.dp(2.0f), cableHeight };
        if (cable.w >= cableHeight * kMuiCableEnds) {
            muiDrawCable(cable);
        }
        muiDrawSpeaker(speaker);
    }

    // Red buttons with their names on glass, the chosen one pushed in and
    // lit; the whole cell takes the touch.
    void PipboyScreen::buildSections(MuiContext& ui, const MuiRect& rect)
    {
        const struct {
            const char* id;
            int text;
            const char* fallback;
        } sections[] = {
            { "pipboy.section.quests", kTextQuests, "Quests" },
            { "pipboy.section.talks", kTextTalks, "Talks" },
            { "pipboy.section.data", kTextData, "Data" },
            { "pipboy.section.maps", kTextMaps, "Maps" },
            { "pipboy.section.videos", kTextVideos, "Videos" },
            { "pipboy.section.rest", kTextRest, "Rest" },
        };

        int count = static_cast<int>(Section::Count);
        float gap = ui.dp(tall ? 8.0f : 4.0f);
        std::vector<std::u32string> labels;
        for (int index = 0; index < count; index++) {
            labels.push_back(ceText(sections[index].text, sections[index].fallback));
        }
        // The button at the left of its name; upright, where the cells are
        // narrow, over it.
        float button = upright ? rect.h * 0.62f : rect.h + ui.dp(3.0f);
        float inset = upright ? 0.0f : button * 0.88f;
        MuiTabRow tabRow = muiLayoutTabRow(rect, labels, gap, inset + ui.dp(10.0f), ui.dp(tall ? 16.0f : 14.0f), ui.dp(10.0f));

        for (int index = 0; index < count; index++) {
            const MuiRect& tabRect = tabRow.cells[index];
            bool active = static_cast<int>(section) == index;
            bool pressed;
            bool tapped = ui.touchable(sections[index].id, tabRect, &pressed);

            MuiRect glass = tabRect;
            float buttonX = tabRect.x + button / 2.0f - ui.dp(1.5f);
            float buttonY = tabRect.centerY();
            if (upright) {
                glass.y += button * 0.94f;
                glass.h -= button * 0.94f;
                buttonX = tabRect.centerX();
                buttonY = tabRect.y + button / 2.0f - ui.dp(1.5f);
            } else {
                glass = { tabRect.x + button / 2.0f, tabRect.y + ui.dp(2.0f), tabRect.w - button / 2.0f, tabRect.h - ui.dp(4.0f) };
            }
            muiDrawGlass(glass, ui.dp(1.0f), ui.dp(5.0f), active || pressed);
            muiDrawPushButton(buttonX, buttonY, button / 2.0f, ui.dp(1.0f), active || pressed);

            MuiRect name = { tabRect.x + inset, glass.y, tabRect.w - inset, glass.h };
            const std::u32string& label = labels[index];
            float size = muiFitTextSize(label, name.w - ui.dp(8.0f), tabRow.textSize, ui.dp(10.0f));
            muiDrawTextAligned(label, name, size, active || pressed ? muiTheme().accent : muiTheme().text, MuiAlign::Center, MuiAlign::Center);

            if (tapped && !active) {
                _gsound_red_butt_press(-1, 0);
                section = static_cast<Section>(index);
                openQuest = -1;
                detailKey.clear();
                // The movie belongs to the videos section.
                finishMovie();
            }
        }
    }

    // MARK: Parts

    bool PipboyScreen::row(MuiContext& ui, const std::string& id, const MuiRect& rect, bool selected)
    {
        bool pressed;
        bool tapped = ui.touchable(id, rect, &pressed);
        if (pressed || selected) {
            muiFillRoundRect(rect, ui.dp(5.0f), pressed ? muiTheme().buttonPressed : kSelected);
        }
        return tapped;
    }

    // Scrolling list of rows with an optional detail at the right (counts),
    // [disks] - a data disk before each name, [marks] - a lamp (something new).
    void PipboyScreen::listRows(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::vector<std::u32string>& names, const std::vector<std::u32string>& details, int* selected, bool disks, const std::vector<bool>& marks)
    {
        const MuiTheme& theme = muiTheme();
        greenScreen(ui, rect);

        MuiRect inner = rect.inset(ui.dp(tall ? 8.0f : 6.0f));
        float rowHeight = ui.dp(tall ? 48.0f : 38.0f);
        float size = ui.dp(tall ? 16.0f : 14.5f);
        float padding = ui.dp(tall ? 14.0f : 8.0f);

        float offset = ui.scroll(id, inner, names.size() * rowHeight);
        bool scrolling = ui.isScrolling(id);

        muiPushClip(inner);
        for (int index = 0; index < static_cast<int>(names.size()); index++) {
            MuiRect rowRect = { inner.x, inner.y - offset + index * rowHeight, inner.w, rowHeight };
            if (rowRect.bottom() < inner.y || rowRect.y > inner.bottom()) {
                continue;
            }

            if (row(ui, id + "." + std::to_string(index), rowRect, index == *selected) && !scrolling && index != *selected) {
                soundPlayFile("ib1p1xx1");
                *selected = index;
                detailKey.clear();
            }

            const std::u32string& detail = index < static_cast<int>(details.size()) ? details[index] : std::u32string();
            float detailWidth = detail.empty() ? 0.0f : muiTextWidth(detail, size) + padding;
            bool marked = index < static_cast<int>(marks.size()) && marks[index];
            if (marked) {
                muiDrawChangedLamp(rowRect.right() - detailWidth - padding - ui.dp(2.0f), rowRect.centerY(), ui.dp(3.5f));
                detailWidth += ui.dp(16.0f);
            }
            float textX = rowRect.x + padding;
            if (disks) {
                float diskHeight = rowHeight * 0.62f;
                muiDrawDisk({ rowRect.x + ui.dp(4.0f), rowRect.centerY() - diskHeight / 2.0f, diskHeight * kMuiDiskRatio, diskHeight }, U"");
                textX = rowRect.x + ui.dp(11.0f) + diskHeight * kMuiDiskRatio;
            }
            float textSize = muiFitTextSize(names[index], rowRect.right() - padding - textX - detailWidth, size, ui.dp(10.0f));
            muiDrawTextAligned(names[index], { textX, rowRect.y, rowRect.w, rowRect.h }, textSize, index == *selected ? theme.accent : theme.text, MuiAlign::Start, MuiAlign::Center);
            if (!detail.empty()) {
                muiDrawTextAligned(detail, { rowRect.x, rowRect.y, rowRect.w - padding, rowRect.h }, size, theme.textDim, MuiAlign::End, MuiAlign::Center);
            }
        }
        muiPopClip();
    }

    void PipboyScreen::drawEmpty(MuiContext& ui, const MuiRect& rect, const std::u32string& text)
    {
        greenScreen(ui, rect);
        MuiRect inner = rect.inset(ui.dp(tall ? 20.0f : 14.0f));
        float size = ui.dp(tall ? 16.0f : 14.0f);
        float y = inner.y;
        for (const std::u32string& line : muiWrapText(text, inner.w, size)) {
            muiDrawText(line, inner.x, y, size, muiTheme().textDim);
            y += muiLineHeight(size);
        }
    }

    // Detail changed: its scroll starts at the top.
    bool PipboyScreen::resetDetail(MuiContext& ui, const std::string& key)
    {
        if (key == detailKey) {
            return false;
        }
        detailKey = key;
        ui.setScroll("pipboy.detail", 0.0f);
        return true;
    }

    // Text's place on the green screen over [rect].
    MuiRect PipboyScreen::textRect(MuiContext& ui, const MuiRect& rect) const
    {
        return tall ? rect.inset(ui.dp(20.0f), ui.dp(16.0f)) : rect.inset(ui.dp(12.0f), ui.dp(10.0f));
    }

    // Scrolling content made by [body] from [y] down, twice: measured
    // (returns its height), then drawn with its widgets.
    void PipboyScreen::scrollBody(MuiContext& ui, const std::string& id, const MuiRect& inner, const std::function<float(bool draw, float y)>& body)
    {
        float offset = ui.scroll(id, inner, body(false, inner.y));
        muiPushClip(inner);
        body(true, inner.y - offset);
        muiPopClip();
    }

    // Title and paragraphs, scrolling.
    void PipboyScreen::drawText(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& title, const std::vector<std::u32string>& paragraphs)
    {
        const MuiTheme& theme = muiTheme();
        greenScreen(ui, rect);

        MuiRect inner = tall ? rect.inset(ui.dp(20.0f), ui.dp(16.0f)) : rect.inset(ui.dp(12.0f), ui.dp(10.0f));
        float titleSize = ui.dp(tall ? 20.0f : 16.0f);
        float size = ui.dp(tall ? 16.0f : 14.0f);
        float lineHeight = muiLineHeight(size);
        float paragraphGap = ui.dp(tall ? 10.0f : 8.0f);
        float titleGap = ui.dp(tall ? 10.0f : 8.0f);

        std::vector<std::u32string> titleLines = muiWrapText(title, inner.w, titleSize);
        std::vector<std::vector<std::u32string>> wrapped;
        float height = titleLines.size() * muiLineHeight(titleSize) + titleGap;
        for (const std::u32string& paragraph : paragraphs) {
            wrapped.push_back(muiWrapText(paragraph, inner.w, size));
            height += wrapped.back().size() * lineHeight + paragraphGap;
        }

        float offset = ui.scroll(id, inner, height);

        muiPushClip(inner);
        float y = inner.y - offset;
        for (const std::u32string& line : titleLines) {
            muiDrawText(line, inner.x, y, titleSize, theme.accent);
            y += muiLineHeight(titleSize);
        }
        y += titleGap;

        for (const std::vector<std::u32string>& lines : wrapped) {
            for (const std::u32string& line : lines) {
                if (y + lineHeight >= inner.y && y <= inner.bottom()) {
                    muiDrawText(line, inner.x, y, size, theme.text);
                }
                y += lineHeight;
            }
            y += paragraphGap;
        }
        muiPopClip();
    }

    // MARK: Sections

    void PipboyScreen::questTowns(MuiContext& ui, const MuiRect& list, const std::vector<PipboyQuestLocation>& locations)
    {
        std::vector<std::u32string> names;
        std::vector<std::u32string> counts;
        std::vector<bool> marks;
        for (const PipboyQuestLocation& location : locations) {
            names.push_back(gameText(location.name));
            counts.push_back(location.activeCount != 0 ? number(location.activeCount) : U"");
            marks.push_back(std::any_of(location.quests.begin(), location.quests.end(), [&](const PipboyQuest& entry) { return questIsNew(entry); }));
        }

        // Another town: its list instead of the card.
        int before = quest;
        listRows(ui, "pipboy.quests", list, names, counts, &quest, false, marks);
        if (quest != before) {
            openQuest = -1;
        }
    }

    // Locations with the count of quests to do; their quests, done ones at
    // the end crossed out (like the game). A tap on a quest opens its card.
    void PipboyScreen::buildQuests(MuiContext& ui, const MuiRect& list, const MuiRect& detail)
    {
        const MuiTheme& theme = muiTheme();
        std::vector<PipboyQuestLocation> locations = pipboyGetQuests();
        if (locations.empty()) {
            drawEmpty(ui, { list.x, list.y, detail.right() - list.x, list.h }, gameText(pipboyGetText(kPipboyNoQuests)));
            return;
        }

        quest = std::min(quest, static_cast<int>(locations.size()) - 1);

        if (openQuest != -1) {
            for (const PipboyQuestLocation& location : locations) {
                for (const PipboyQuest& entry : location.quests) {
                    if (entry.key == openQuest) {
                        // Upright the card takes the list's place too.
                        MuiRect card = detail;
                        if (upright) {
                            card = { list.x, list.y, list.w, detail.bottom() - list.y };
                        } else {
                            questTowns(ui, list, locations);
                        }
                        if (openQuest != -1) {
                            buildQuestCard(ui, card, location, entry);
                        }
                        return;
                    }
                }
            }
            openQuest = -1;
        }

        questTowns(ui, list, locations);

        const PipboyQuestLocation& location = locations[quest];
        resetDetail(ui, std::string("quests.") + location.name);

        const std::vector<PipboyQuest>& quests = location.quests;
        int doneCount = static_cast<int>(quests.size()) - location.activeCount;
        // Done ones are folded, unless there's nothing else.
        bool showDone = doneOpen || location.activeCount == 0;

        greenScreen(ui, detail);
        MuiRect inner = textRect(ui, detail);
        float titleSize = ui.dp(tall ? 20.0f : 16.0f);
        float size = ui.dp(tall ? 16.0f : 14.0f);
        float lineHeight = muiLineHeight(size);
        float mark = ui.dp(tall ? 20.0f : 18.0f);
        float arrow = ui.dp(20.0f);
        float rowPadding = ui.dp(tall ? 11.0f : 9.0f);
        std::u32string newText = ceText(kTextNew, "new");
        float newWidth = muiTextWidth(newText, ui.dp(12.0f)) + ui.dp(10.0f);

        const PipboyQuest* tapped = nullptr;
        scrollBody(ui, "pipboy.detail", inner, [&](bool draw, float y) {
            float top = y;
            if (draw) {
                muiDrawText(gameText(location.name), inner.x, y, titleSize, theme.accent);
            }
            y += muiLineHeight(titleSize) + ui.dp(4.0f);

            auto questRow = [&](const PipboyQuest& entry) {
                bool isNew = questIsNew(entry);
                std::vector<std::u32string> lines = muiWrapText(gameText(entry.text), inner.w - mark - arrow - (isNew ? newWidth : 0.0f), size);
                MuiRect rect = { inner.x - ui.dp(4.0f), y, inner.w + ui.dp(8.0f), std::max(lines.size() * lineHeight + rowPadding * 2.0f, ui.dp(44.0f)) };
                y = rect.bottom();
                if (!draw || rect.bottom() < inner.y || rect.y > inner.bottom()) {
                    return;
                }

                if (row(ui, "pipboy.detail.quest." + std::to_string(entry.key), rect, false) && !ui.isScrolling("pipboy.detail")) {
                    tapped = &entry;
                }

                float lineY = rect.centerY() - lines.size() * lineHeight / 2.0f;
                float markY = lineY + lineHeight / 2.0f;
                if (entry.completed) {
                    // Check mark.
                    float cx = inner.x + ui.dp(6.0f);
                    muiDrawPolyline({ { cx - ui.dp(4.0f), markY }, { cx - ui.dp(1.0f), markY + ui.dp(3.0f) }, { cx + ui.dp(5.0f), markY - ui.dp(4.0f) } }, ui.dp(1.6f), theme.textDim);
                } else {
                    muiFillCircle(inner.x + ui.dp(6.0f), markY, ui.dp(3.0f), theme.accent);
                }
                for (const std::u32string& line : lines) {
                    muiDrawText(line, inner.x + mark, lineY, size, entry.completed ? theme.textDim : theme.text);
                    if (entry.completed) {
                        // Crossed out, as the game shows done quests.
                        float middle = lineY + lineHeight * 0.52f;
                        muiDrawLine(inner.x + mark, middle, inner.x + mark + muiTextWidth(line, size), middle, ui.dp(1.0f), theme.textDim);
                    }
                    lineY += lineHeight;
                }

                float right = inner.right();
                drawArrow(ui, right - ui.dp(6.0f), rect.centerY(), ArrowKind::Right);
                if (isNew) {
                    muiDrawTextAligned(newText, { right - arrow - newWidth, rect.y, newWidth, rect.h }, ui.dp(12.0f), kNew, MuiAlign::Center, MuiAlign::Center);
                }
            };

            for (const PipboyQuest& entry : quests) {
                if (!entry.completed) {
                    questRow(entry);
                }
            }

            if (doneCount != 0) {
                MuiRect rect = { inner.x - ui.dp(4.0f), y + ui.dp(4.0f), inner.w + ui.dp(8.0f), ui.dp(44.0f) };
                y = rect.bottom();
                if (draw) {
                    if (location.activeCount != 0) {
                        muiDrawLine(inner.x, rect.y - ui.dp(2.0f), inner.right(), rect.y - ui.dp(2.0f), ui.dp(1.0f), theme.textDim.withAlpha(90));
                        if (row(ui, "pipboy.detail.done", rect, false) && !ui.isScrolling("pipboy.detail")) {
                            soundPlayFile("ib1p1xx1");
                            doneOpen = !doneOpen;
                        }
                        drawArrow(ui, inner.right() - ui.dp(6.0f), rect.centerY(), showDone ? ArrowKind::Up : ArrowKind::Down);
                    }
                    muiDrawTextAligned(ceText(kTextDone, "Completed") + U": " + number(doneCount), { inner.x, rect.y, inner.w, rect.h }, size, theme.textDim, MuiAlign::Start, MuiAlign::Center);
                }
                if (showDone) {
                    for (const PipboyQuest& entry : quests) {
                        if (entry.completed) {
                            questRow(entry);
                        }
                    }
                }
            }
            return y - top;
        });

        if (tapped != nullptr) {
            soundPlayFile("ib1p1xx1");
            openQuest = tapped->key;
            // Its own scroll: the list stays where it was.
            ui.setScroll("pipboy.card", 0.0f);
            questMap = false;
            openRows.clear();
            questJournalMarkSeen(tapped->key);
            // The talk it was given in is open from the start.
            for (const JournalEvent& event : questJournalGet().events()) {
                if (event.gvar == tapped->gvar && event.from < tapped->displayThreshold && event.to >= tapped->displayThreshold) {
                    openRows.insert(event.conversation);
                    break;
                }
            }
        }
    }

    // Given since the journal is kept and not opened yet.
    bool PipboyScreen::questIsNew(const PipboyQuest& entry) const
    {
        const JournalBook& book = questJournalGet();
        if (entry.completed || book.isSeen(entry.key)) {
            return false;
        }
        return std::any_of(book.events().begin(), book.events().end(), [&](const JournalEvent& event) {
            return event.gvar == entry.gvar && event.from < entry.displayThreshold && event.to >= entry.displayThreshold;
        });
    }

    // A quest: who gave it, where and when, then what happened to it by date
    // with the conversations; or its town on the world map.
    void PipboyScreen::buildQuestCard(MuiContext& ui, const MuiRect& rect, const PipboyQuestLocation& location, const PipboyQuest& entry)
    {
        const MuiTheme& theme = muiTheme();
        const JournalBook& book = questJournalGet();

        // Keys over the screen: back to the list, the map.
        float keyHeight = ui.dp(44.0f);
        float gap = ui.dp(tall ? 10.0f : 7.0f);
        float backWidth = std::round((rect.w - gap) * (upright ? 0.36f : 0.4f));
        MuiRect backKey = { rect.x, rect.y, backWidth, keyHeight };
        MuiRect mapKey = { backKey.right() + gap, rect.y, rect.right() - backKey.right() - gap, keyHeight };
        MuiRect screen = { rect.x, rect.y + keyHeight + gap, rect.w, rect.h - keyHeight - gap };

        bool hasMap = location.area != -1;
        if (textKey(ui, "pipboy.quest.back", backKey, questMap ? ceText(kTextQuest, "Quest") : gameText(location.name), false, ArrowKind::Left)) {
            back();
            return;
        }
        if (hasMap && textKey(ui, "pipboy.quest.map", mapKey, ceText(kTextShowOnMap, "Show on the world map"), questMap, ArrowKind::None)) {
            soundPlayFile("ib1p1xx1");
            questMap = !questMap;
            questMapReset = true;
        }

        greenScreen(ui, screen);
        if (questMap && hasMap) {
            if (!wmAreaIsKnown(static_cast<City>(location.area))) {
                // Not given away: the player hasn't learned where it is.
                drawEmpty(ui, screen, ceText(kTextPlaceUnknown, "This place isn't on your world map yet."));
                return;
            }
            muiWorldmapPicture(ui, screen.inset(ui.dp(3.0f)), location.area, questMapReset);
            questMapReset = false;
            return;
        }

        std::vector<const JournalEvent*> events;
        const JournalEvent* given = nullptr;
        for (const JournalEvent& event : book.events()) {
            if (event.gvar != entry.gvar) {
                continue;
            }
            // Before the quest was given only talks are told.
            if (event.to < entry.displayThreshold && book.findConversation(event.conversation) == nullptr) {
                continue;
            }
            if (given == nullptr && event.from < entry.displayThreshold && event.to >= entry.displayThreshold) {
                given = &event;
            }
            events.push_back(&event);
        }

        MuiRect inner = textRect(ui, screen);
        float titleSize = ui.dp(tall ? 19.0f : 16.0f);
        float size = ui.dp(tall ? 16.0f : 14.0f);
        float lineHeight = muiLineHeight(size);

        scrollBody(ui, "pipboy.card", inner, [&](bool draw, float y) {
            float top = y;
            auto text = [&](const std::u32string& value, float textSize, MuiColor color) {
                for (const std::u32string& line : muiWrapText(value, inner.w, textSize)) {
                    if (draw) {
                        muiDrawText(line, inner.x, y, textSize, color);
                    }
                    y += muiLineHeight(textSize);
                }
            };

            text(gameText(entry.text), titleSize, theme.accent);
            y += ui.dp(2.0f);
            text(entry.completed ? ceText(kTextStateDone, "Completed") : ceText(kTextStateActive, "In progress"), size, theme.textDim);
            y += ui.dp(8.0f);

            if (given != nullptr) {
                const JournalConversation* conversation = book.findConversation(given->conversation);
                const std::pair<std::u32string, std::u32string> facts[] = {
                    { ceText(kTextGivenBy, "Given by"), conversation != nullptr ? muiDecodeUtf8(conversation->name.c_str()) : ceText(kTextNoTalk, "not in a conversation") },
                    { ceText(kTextWhere, "Where"), muiPlaceText(given->moment.map, given->moment.elevation) },
                    { ceText(kTextWhen, "When"), momentText(given->moment) },
                };
                float nameWidth = 0.0f;
                for (const auto& fact : facts) {
                    nameWidth = std::max(nameWidth, muiTextWidth(fact.first, size));
                }
                nameWidth += ui.dp(14.0f);
                for (const auto& fact : facts) {
                    if (fact.second.empty()) {
                        continue;
                    }
                    if (draw) {
                        muiDrawText(fact.first, inner.x, y, size, theme.textDim);
                    }
                    for (const std::u32string& line : muiWrapText(fact.second, inner.w - nameWidth, size)) {
                        if (draw) {
                            muiDrawText(line, inner.x + nameWidth, y, size, theme.text);
                        }
                        y += lineHeight;
                    }
                    y += ui.dp(3.0f);
                }
            } else {
                text(ceText(kTextNoHistory, "Who gave this quest wasn't written down: it was taken before the journal kept quests. The conversation may be among the talks. What happens next will be here."), size, theme.textDim);
            }
            y += ui.dp(8.0f);

            for (const JournalEvent* event : events) {
                std::u32string kind;
                if (event->to < entry.displayThreshold) {
                    kind = ceText(kTextMentioned, "Talked about it");
                } else if (event->from < entry.completedThreshold && event->to >= entry.completedThreshold) {
                    kind = ceText(kTextStateDone, "Completed");
                } else if (event->from < entry.displayThreshold) {
                    kind = ceText(kTextReceived, "Received");
                } else {
                    kind = ceText(kTextProgress, "Progress");
                }

                const JournalConversation* conversation = book.findConversation(event->conversation);
                std::u32string title = kind;
                if (conversation != nullptr) {
                    title += U": " + muiDecodeUtf8(conversation->name.c_str());
                }
                y += journalRow(ui, "pipboy.card", inner, y, draw, title, event->moment, conversation, {});
            }
            return y - top;
        });
    }

    // People talked to, the last one first; the conversations with the chosen
    // one, new ones first, the last one open.
    void PipboyScreen::buildTalks(MuiContext& ui, const MuiRect& list, const MuiRect& detail)
    {
        const JournalBook& book = questJournalGet();
        const std::vector<JournalConversation>& all = book.conversations();
        if (all.empty()) {
            drawEmpty(ui, { list.x, list.y, detail.right() - list.x, list.h }, ceText(kTextNoTalks, "No conversations yet. From now on they are all written down here."));
            return;
        }

        if (!peopleReady || peopleRevision != book.revision()) {
            peopleReady = true;
            peopleRevision = book.revision();
            people.clear();
            std::map<std::pair<std::string, int>, size_t> indexes;
            for (auto it = all.rbegin(); it != all.rend(); ++it) {
                auto result = indexes.emplace(std::make_pair(it->name, it->script), people.size());
                if (result.second) {
                    people.push_back({ muiDecodeUtf8(it->name.c_str()), {} });
                }
                people[result.first->second].conversations.push_back(it->id);
            }
        }
        person = std::min(person, static_cast<int>(people.size()) - 1);

        std::vector<std::u32string> names;
        std::vector<std::u32string> counts;
        for (const Person& entry : people) {
            names.push_back(entry.name);
            counts.push_back(entry.conversations.size() > 1 ? number(static_cast<int>(entry.conversations.size())) : U"");
        }
        listRows(ui, "pipboy.talks", list, names, counts, &person);

        const Person& chosen = people[person];
        if (resetDetail(ui, "talks." + std::to_string(chosen.conversations.front()))) {
            openRows = { chosen.conversations.front() };
        }

        // Quests of each conversation.
        std::vector<PipboyQuestLocation> locations = pipboyGetQuests();
        auto questsOf = [&](int conversation) {
            std::vector<std::u32string> result;
            for (const JournalEvent& event : book.events()) {
                if (event.conversation != conversation) {
                    continue;
                }
                for (const PipboyQuestLocation& location : locations) {
                    for (const PipboyQuest& entry : location.quests) {
                        if (entry.gvar == event.gvar) {
                            result.push_back(gameText(entry.text));
                        }
                    }
                }
            }
            return result;
        };

        greenScreen(ui, detail);
        MuiRect inner = textRect(ui, detail);
        float titleSize = ui.dp(tall ? 20.0f : 16.0f);
        scrollBody(ui, "pipboy.detail", inner, [&](bool draw, float y) {
            float top = y;
            for (const std::u32string& line : muiWrapText(chosen.name, inner.w, titleSize)) {
                if (draw) {
                    muiDrawText(line, inner.x, y, titleSize, muiTheme().accent);
                }
                y += muiLineHeight(titleSize);
            }
            y += ui.dp(6.0f);

            for (int id : chosen.conversations) {
                const JournalConversation* conversation = book.findConversation(id);
                if (conversation != nullptr) {
                    y += journalRow(ui, "pipboy.detail", inner, y, draw, U"", conversation->moment, conversation, questsOf(id));
                }
            }
            return y - top;
        });
    }

    // An entry of the journal in the scroll area [scrollId]: what, when and where, a tap opens the
    // conversation under it. Returns its height.
    float PipboyScreen::journalRow(MuiContext& ui, const std::string& scrollId, const MuiRect& inner, float y, bool draw, const std::u32string& title, const JournalMoment& moment, const JournalConversation* conversation, const std::vector<std::u32string>& quests)
    {
        const MuiTheme& theme = muiTheme();
        float top = y;
        float size = ui.dp(tall ? 16.0f : 14.0f);
        float smallSize = ui.dp(tall ? 14.0f : 12.5f);
        bool hasLines = conversation != nullptr && !conversation->lines.empty();
        float width = inner.w - ui.dp(24.0f);

        std::vector<std::pair<std::u32string, bool>> head;
        for (const std::u32string& line : muiWrapText(title, width, size)) {
            if (!title.empty()) {
                head.push_back({ line, true });
            }
        }
        std::u32string place = muiPlaceText(moment.map, moment.elevation);
        std::u32string when = momentText(moment) + (place.empty() ? U"" : U", " + place);
        for (const std::u32string& line : muiWrapText(when, width, smallSize)) {
            head.push_back({ line, false });
        }

        float height = 0.0f;
        for (const auto& line : head) {
            height += muiLineHeight(line.second ? size : smallSize);
        }
        MuiRect rect = { inner.x - ui.dp(4.0f), y + ui.dp(2.0f), inner.w + ui.dp(8.0f), std::max(height + ui.dp(10.0f), ui.dp(44.0f)) };
        y = rect.bottom();

        int id = conversation != nullptr ? conversation->id : 0;
        bool open = hasLines && openRows.count(id) != 0;
        if (draw) {
            muiDrawLine(inner.x, top, inner.right(), top, ui.dp(1.0f), theme.textDim.withAlpha(90));
            if (rect.bottom() >= inner.y && rect.y <= inner.bottom()) {
                if (hasLines) {
                    if (row(ui, scrollId + ".talk." + std::to_string(id), rect, false) && !ui.isScrolling(scrollId)) {
                        soundPlayFile("ib1p1xx1");
                        if (open) {
                            openRows.erase(id);
                        } else {
                            openRows.insert(id);
                        }
                    }
                    drawArrow(ui, inner.right() - ui.dp(6.0f), rect.centerY(), open ? ArrowKind::Up : ArrowKind::Down);
                }
                float lineY = rect.centerY() - height / 2.0f;
                for (const auto& line : head) {
                    float lineSize = line.second ? size : smallSize;
                    muiDrawText(line.first, inner.x, lineY, lineSize, line.second || title.empty() ? theme.text : theme.textDim);
                    lineY += muiLineHeight(lineSize);
                }
            }
        }

        for (const std::u32string& quest : quests) {
            for (const std::u32string& line : muiWrapText(ceText(kTextQuest, "Quest") + U": " + quest, inner.w, smallSize)) {
                if (draw) {
                    muiDrawText(line, inner.x, y, smallSize, kNew);
                }
                y += muiLineHeight(smallSize);
            }
            y += ui.dp(4.0f);
        }

        if (open) {
            float lineHeight = muiLineHeight(size);
            y += ui.dp(2.0f);
            for (const TalkLine& line : talkLines(*conversation, inner.w, size)) {
                y += line.gap * ui.dp(8.0f);
                if (draw && y + lineHeight >= inner.y && y <= inner.bottom()) {
                    muiDrawText(line.text, inner.x, y, size, line.player ? theme.accent : theme.text);
                }
                y += lineHeight;
            }
            y += ui.dp(12.0f);
        }
        return y - top;
    }

    // The conversation as the dialog screen's "what was said" shows it.
    const std::vector<PipboyScreen::TalkLine>& PipboyScreen::talkLines(const JournalConversation& conversation, float width, float size)
    {
        // Kept: the texts are wrapped once, not every frame.
        std::string key = std::to_string(conversation.id) + ":" + std::to_string(conversation.lines.size()) + ":" + std::to_string(width) + ":" + std::to_string(size);
        auto it = wrappedTalks.find(key);
        if (it != wrappedTalks.end()) {
            return it->second;
        }

        std::u32string speaker = muiDecodeUtf8(conversation.name.c_str());
        std::u32string dude = gameText(objectGetName(gDude));
        std::vector<TalkLine> lines;
        for (const JournalLine& said : conversation.lines) {
            float gap = lines.empty() ? 0.0f : (said.player ? 0.5f : 1.0f);
            for (const std::u32string& text : muiWrapText((said.player ? dude : speaker) + U": " + muiDecodeUtf8(said.text.c_str()), width, size)) {
                lines.push_back({ text, said.player, gap });
                gap = 0.0f;
            }
        }
        return wrappedTalks.emplace(key, std::move(lines)).first->second;
    }

    // Holodisks and their text (lines of the game joined into paragraphs).
    void PipboyScreen::buildData(MuiContext& ui, const MuiRect& list, const MuiRect& detail)
    {
        std::vector<PipboyHolodisk> holodisks = pipboyGetHolodisks();
        if (holodisks.empty()) {
            drawEmpty(ui, { list.x, list.y, detail.right() - list.x, list.h }, ceText(kTextEmpty, "Nothing here yet."));
            return;
        }

        holodisk = std::min(holodisk, static_cast<int>(holodisks.size()) - 1);

        std::vector<std::u32string> names;
        for (const PipboyHolodisk& entry : holodisks) {
            names.push_back(gameText(entry.name));
        }
        listRows(ui, "pipboy.data", list, names, {}, &holodisk, true);

        const PipboyHolodisk& entry = holodisks[holodisk];
        resetDetail(ui, "data." + std::to_string(entry.index));

        // As the game: a holodisk shown plays its narration.
        if (entry.index != narratedHolodisk) {
            pipboyPlayHolodiskNarration(entry.index);
            narratedHolodisk = entry.index;
        }

        std::vector<std::u32string> paragraphs;
        for (const std::string& paragraph : pipboyGetHolodiskText(entry.index)) {
            paragraphs.push_back(gameText(paragraph.c_str()));
        }
        drawText(ui, "pipboy.detail", detail, gameText(entry.name), paragraphs);
    }

    // Locations, a location's maps under it; the map of the chosen one.
    void PipboyScreen::buildMaps(MuiContext& ui, const MuiRect& list, const MuiRect& detail)
    {
        const MuiTheme& theme = muiTheme();
        std::vector<PipboyAutomapLocation> locations = pipboyGetAutomaps();
        if (locations.empty()) {
            drawEmpty(ui, { list.x, list.y, detail.right() - list.x, list.h }, ceText(kTextEmpty, "Nothing here yet."));
            return;
        }

        mapLocation = std::min(mapLocation, static_cast<int>(locations.size()) - 1);
        mapEntry = std::min(mapEntry, static_cast<int>(locations[mapLocation].maps.size()) - 1);

        // Accordion: the chosen location open.
        greenScreen(ui, list);
        MuiRect inner = list.inset(ui.dp(tall ? 8.0f : 6.0f));
        float rowHeight = ui.dp(tall ? 48.0f : 38.0f);
        float subHeight = ui.dp(tall ? 42.0f : 34.0f);
        float size = ui.dp(tall ? 16.0f : 14.5f);
        float padding = ui.dp(tall ? 14.0f : 8.0f);

        float height = locations.size() * rowHeight + locations[mapLocation].maps.size() * subHeight;
        float offset = ui.scroll("pipboy.maps", inner, height);
        bool scrolling = ui.isScrolling("pipboy.maps");

        muiPushClip(inner);
        float y = inner.y - offset;
        for (int index = 0; index < static_cast<int>(locations.size()); index++) {
            bool open = index == mapLocation;
            MuiRect rowRect = { inner.x, y, inner.w, rowHeight };
            y += rowHeight;

            if (row(ui, "pipboy.maps." + std::to_string(index), rowRect, false) && !scrolling && !open) {
                soundPlayFile("ib1p1xx1");
                mapLocation = index;
                mapEntry = 0;
            }

            // Open / closed arrow.
            float ax = rowRect.x + padding + ui.dp(4.0f);
            float ay = rowRect.centerY();
            float a = ui.dp(4.0f);
            if (open) {
                muiDrawPolyline({ { ax - a, ay - a / 2.0f }, { ax, ay + a / 2.0f }, { ax + a, ay - a / 2.0f } }, ui.dp(1.6f), theme.accent);
            } else {
                muiDrawPolyline({ { ax - a / 2.0f, ay - a }, { ax + a / 2.0f, ay }, { ax - a / 2.0f, ay + a } }, ui.dp(1.6f), theme.textDim);
            }

            std::u32string name = gameText(locations[index].name);
            float textX = ax + a + ui.dp(8.0f);
            muiDrawTextAligned(name, { textX, rowRect.y, rowRect.right() - textX - padding, rowRect.h }, muiFitTextSize(name, rowRect.right() - textX - padding, size, ui.dp(10.0f)), open ? theme.accent : theme.text, MuiAlign::Start, MuiAlign::Center);

            if (!open) {
                continue;
            }

            for (int entry = 0; entry < static_cast<int>(locations[index].maps.size()); entry++) {
                MuiRect subRect = { inner.x + ui.dp(14.0f), y, inner.w - ui.dp(14.0f), subHeight };
                y += subHeight;
                if (row(ui, "pipboy.maps." + std::to_string(index) + "." + std::to_string(entry), subRect, entry == mapEntry) && !scrolling && entry != mapEntry) {
                    soundPlayFile("ib1p1xx1");
                    mapEntry = entry;
                }

                std::u32string mapName = gameText(locations[index].maps[entry].name);
                float mapSize = muiFitTextSize(mapName, subRect.w - padding * 2.0f, ui.dp(tall ? 15.0f : 13.5f), ui.dp(10.0f));
                muiDrawTextAligned(mapName, { subRect.x + padding, subRect.y, subRect.w, subRect.h }, mapSize, entry == mapEntry ? theme.accent : theme.text, MuiAlign::Start, MuiAlign::Center);
            }
        }
        muiPopClip();

        // The map (saved tiles, the game shows no markers on them).
        const PipboyAutomap& automap = locations[mapLocation].maps[mapEntry];
        std::string key = std::to_string(automap.map) + "." + std::to_string(automap.elevation);
        if (key != mapKey) {
            mapKey = key;
            std::vector<unsigned char> tiles;
            if (!automapGetPipboyTiles(automap.map, automap.elevation, tiles)) {
                tiles.clear();
            }
            mapView.setTiles(key, tiles, HEX_GRID_WIDTH, tiles.empty() ? 0 : HEX_GRID_HEIGHT);
        }

        greenScreen(ui, detail);
        mapView.build(ui, "pipboy.map", detail.inset(ui.dp(4.0f)), {});
    }

    // Seen movies; the game plays the chosen one.
    void PipboyScreen::buildVideos(MuiContext& ui, const MuiRect& list, const MuiRect& detail)
    {
        const MuiTheme& theme = muiTheme();
        std::vector<PipboyVideo> videos = pipboyGetVideos();
        if (videos.empty()) {
            drawEmpty(ui, { list.x, list.y, detail.right() - list.x, list.h }, ceText(kTextEmpty, "Nothing here yet."));
            return;
        }

        video = std::min(video, static_cast<int>(videos.size()) - 1);

        std::vector<std::u32string> names;
        for (const PipboyVideo& entry : videos) {
            names.push_back(gameText(entry.name));
        }
        listRows(ui, "pipboy.videos", list, names, {}, &video);

        // Another one chosen: the playing one stops.
        if (playingMovie != -1 && playingMovie != videos[video].movie) {
            finishMovie();
        }

        greenScreen(ui, detail);
        MuiRect inner = detail.inset(ui.dp(tall ? 16.0f : 12.0f));
        float titleSize = ui.dp(tall ? 20.0f : 16.0f);
        std::u32string title = gameText(videos[video].name);
        float titleHeight = muiLineHeight(titleSize) + ui.dp(6.0f);
        muiDrawTextAligned(title, { inner.x, inner.y, inner.w, muiLineHeight(titleSize) }, muiFitTextSize(title, inner.w, titleSize, ui.dp(11.0f)), theme.accent, MuiAlign::Start, MuiAlign::Start);

        float controlsHeight = ui.dp(40.0f);
        MuiRect screen = { inner.x, inner.y + titleHeight, inner.w, inner.h - titleHeight - controlsHeight - ui.dp(8.0f) };

        if (playingMovie == -1) {
            // Not playing: black screen with the play button.
            muiDrawGlass(screen, ui.dp(1.0f), ui.dp(6.0f));
            float buttonSize = ui.dp(64.0f);
            MuiRect play = { screen.centerX() - buttonSize / 2.0f, screen.centerY() - buttonSize / 2.0f, buttonSize, buttonSize };
            bool pressed;
            if (ui.touchable("pipboy.videos.play", play, &pressed)) {
                _gsound_red_butt_press(-1, 0);
                pending = Pending::Video;
                pendingValue = videos[video].movie;
            }
            MuiKeyState state;
            state.pressed = pressed;
            float offset;
            MuiColor color = muiDrawKey(play, ui.dp(1.0f), MuiKeyKind::Cream, state, &offset);
            muiDrawIcon(MuiIcon::Play, play.centerX() + ui.dp(2.0f), play.centerY() + offset, buttonSize * 0.42f, color);

            std::u32string label = ceText(kTextPlay, "Play");
            muiDrawTextAligned(label, { inner.x, screen.bottom() + ui.dp(8.0f), inner.w, controlsHeight }, ui.dp(13.0f), theme.textDim, MuiAlign::Center, MuiAlign::Center);
            return;
        }

        muiDrawMovie(ui, screen);

        // Pause / go on, stop; full screen at the right.
        float button = controlsHeight;
        float y = screen.bottom() + ui.dp(8.0f);
        bool paused = movieIsPaused();
        if (playerButton(ui, "pipboy.videos.pause", { inner.x, y, button * 1.4f, button }, paused ? MuiIcon::Play : MuiIcon::Pause)) {
            moviePause(!paused);
        }
        if (playerButton(ui, "pipboy.videos.stop", { inner.x + button * 1.4f + ui.dp(6.0f), y, button * 1.4f, button }, MuiIcon::Stop)) {
            finishMovie();
        }
        if (playerButton(ui, "pipboy.videos.fullscreen", { inner.right() - button * 1.4f, y, button * 1.4f, button }, MuiIcon::Expand)) {
            fullscreen = true;
            controlsTime = now;
        }
    }

    bool PipboyScreen::playerButton(MuiContext& ui, const std::string& id, const MuiRect& rect, MuiIcon icon)
    {
        bool pressed;
        bool tapped = ui.touchable(id, rect, &pressed);
        MuiKeyState state;
        state.pressed = pressed;
        float offset;
        MuiColor color = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Cream, state, &offset);
        muiDrawIcon(icon, rect.centerX(), rect.centerY() + offset, rect.h * 0.46f, color);
        if (tapped) {
            _gsound_red_butt_press(-1, 0);
        }
        return tapped;
    }

    // The movie over the whole screen; a tap shows the controls for a while.
    void PipboyScreen::buildFullscreenMovie(MuiContext& ui)
    {
        constexpr unsigned int kControlsMs = 3000;

        muiDrawMovie(ui, ui.screenRect());

        bool paused = movieIsPaused();
        bool controls = paused || now - controlsTime < kControlsMs;
        if (controls) {
            MuiRect safe = ui.safeRect().inset(ui.dp(12.0f));
            float button = ui.dp(48.0f);
            float width = button * 1.4f;
            float gap = ui.dp(10.0f);
            float total = width * 3.0f + gap * 2.0f;
            float x = safe.centerX() - total / 2.0f;
            float y = safe.bottom() - button;
            muiFillRoundRect({ x - gap, y - gap, total + gap * 2.0f, button + gap * 2.0f }, ui.dp(10.0f), muiRgb(0x000000, 160));

            if (playerButton(ui, "pipboy.videos.pause", { x, y, width, button }, paused ? MuiIcon::Play : MuiIcon::Pause)) {
                moviePause(!paused);
                controlsTime = now;
            }
            if (playerButton(ui, "pipboy.videos.stop", { x + width + gap, y, width, button }, MuiIcon::Stop)) {
                finishMovie();
                return;
            }
            if (playerButton(ui, "pipboy.videos.fullscreen", { x + (width + gap) * 2.0f, y, width, button }, MuiIcon::Collapse)) {
                fullscreen = false;
                return;
            }
        }

        // Anywhere else: controls on / off.
        if (ui.touchable("pipboy.videos.screen", ui.screenRect())) {
            controlsTime = controls && !paused ? 0 : now;
        }
    }

    bool PipboyScreen::restButton(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& label, const std::u32string& detail, bool enabled)
    {
        bool pressed;
        bool tapped = ui.touchable(id, rect, &pressed);
        MuiKeyState state;
        state.pressed = pressed;
        state.disabled = !enabled;
        float offset;
        MuiColor color = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Cream, state, &offset);
        float size = muiFitTextSize(label, rect.w - ui.dp(8.0f), ui.dp(tall ? 16.0f : 14.0f), ui.dp(10.0f));
        if (detail.empty()) {
            muiDrawTextAligned(label, { rect.x, rect.y + offset, rect.w, rect.h }, size, color, MuiAlign::Center, MuiAlign::Center);
        } else {
            float detailSize = ui.dp(tall ? 12.5f : 11.0f);
            float total = muiLineHeight(size) + muiLineHeight(detailSize);
            float y = rect.centerY() - total / 2.0f + offset;
            muiDrawTextAligned(label, { rect.x, y, rect.w, muiLineHeight(size) }, size, color, MuiAlign::Center, MuiAlign::Start);
            muiDrawTextAligned(detail, { rect.x, y + muiLineHeight(size), rect.w, muiLineHeight(detailSize) }, detailSize, color.withAlpha(static_cast<Uint8>(color.a * 0.75f)), MuiAlign::Center, MuiAlign::Start);
        }
        return tapped && enabled;
    }

    // Clock, date, hit points; rest options by kind: how long, until an
    // hour, until healed (the game's options, its wake hours).
    void PipboyScreen::buildRest(MuiContext& ui, const MuiRect& left, const MuiRect& right)
    {
        const MuiTheme& theme = muiTheme();
        bool interactive = ui.isInteractive;
        bool canRest = pipboyCanRest();
        int time = gameTimeGetHour();

        greenScreen(ui, left);
        MuiRect inner = left.inset(ui.dp(12.0f));
        std::u32string clock = clockText(time);
        // Leaves room for the lines below it and the stop button.
        float clockRoom = inner.h - ui.dp(4.0f + 6.0f + (tall ? 34.0f + 24.0f : 30.0f + 22.0f) + 48.0f);
        float clockHeight = std::max(ui.dp(32.0f), std::min({ ui.dp(64.0f), inner.w / 2.6f, clockRoom }));
        float y = inner.y + ui.dp(4.0f);
        muiDrawCounter("pipboy.rest", inner.centerX() - muiCounterWidth(clock, clockHeight) / 2.0f, y, clockHeight, ui.dp(1.0f), clock);
        // Radio valves beside it, they glow while the time runs.
        float valveSpace = (inner.w - muiCounterWidth(clock, clockHeight)) / 2.0f;
        float valveHeight = std::min(clockHeight, valveSpace / kMuiValveRatio * 0.9f);
        if (valveHeight >= ui.dp(28.0f)) {
            muiDrawValve(inner.x + valveSpace / 2.0f, y + clockHeight, valveHeight, resting);
            muiDrawValve(inner.right() - valveSpace / 2.0f, y + clockHeight, valveHeight, resting);
        }
        y += clockHeight + ui.dp(6.0f);
        muiDrawTextAligned(dateText(), { inner.x, y, inner.w, ui.dp(tall ? 22.0f : 20.0f) }, ui.dp(tall ? 16.0f : 14.0f), theme.textDim, MuiAlign::Center, MuiAlign::Start);
        y += ui.dp(tall ? 34.0f : 30.0f);

        std::u32string hp = gameText(pipboyGetText(kPipboyHitPoints)) + U" " + number(critterGetHitPoints(gDude)) + U"/" + number(critterGetStat(gDude, STAT_MAXIMUM_HIT_POINTS));
        muiDrawTextAligned(hp, { inner.x, y, inner.w, ui.dp(tall ? 24.0f : 22.0f) }, ui.dp(tall ? 17.0f : 15.0f), theme.text, MuiAlign::Center, MuiAlign::Start);

        if (resting) {
            // The only touchable thing while resting: stops it like Esc.
            ui.isInteractive = interactive;
            MuiRect stop = { inner.x + ui.dp(10.0f), inner.bottom() - ui.dp(44.0f), inner.w - ui.dp(20.0f), ui.dp(44.0f) };
            bool pressed;
            if (ui.touchable("pipboy.rest.stop", stop, &pressed)) {
                _gsound_red_butt_press(-1, 0);
                pipboyStopRest();
            }
            MuiKeyState state;
            state.pressed = pressed;
            float offset;
            MuiColor color = muiDrawKey(stop, ui.dp(1.0f), MuiKeyKind::Danger, state, &offset);
            stop.y += offset;
            muiDrawTextAligned(ceText(kTextStop, "Stop"), stop, ui.dp(15.0f), color, MuiAlign::Center, MuiAlign::Center);
            ui.isInteractive = false;
        } else if (!canRest) {
            std::u32string text = gameText(pipboyGetText(kPipboyCannotRest));
            float size = ui.dp(13.0f);
            float ty = inner.bottom() - ui.dp(40.0f);
            for (const std::u32string& line : muiWrapText(text, inner.w, size)) {
                muiDrawTextAligned(line, { inner.x, ty, inner.w, muiLineHeight(size) }, size, kWarning, MuiAlign::Center, MuiAlign::Start);
                ty += muiLineHeight(size);
            }
        }

        greenScreen(ui, right);
        MuiRect options = right.inset(ui.dp(10.0f));
        float headingSize = ui.dp(tall ? 13.0f : 11.5f);
        float headingHeight = ui.dp(tall ? 26.0f : 20.0f);
        float gap = ui.dp(tall ? 8.0f : 6.0f);
        float buttonHeight = std::min(ui.dp(tall ? 56.0f : 46.0f), (options.h - headingHeight * 3.0f - gap * 6.0f) / 4.0f);
        float columnWidth = (options.w - gap * 3.0f) / 4.0f;
        bool enabled = canRest && !resting;
        std::u32string minutes = ceText(kTextMinutes, "min");
        std::u32string hours = ceText(kTextHours, "h");

        auto heading = [&](const std::u32string& text) {
            muiDrawTextAligned(text, { options.x + ui.dp(2.0f), y, options.w, headingHeight }, headingSize, theme.textDim, MuiAlign::Start, MuiAlign::Center);
            y += headingHeight;
        };

        auto choose = [&](int option) {
            pending = Pending::Rest;
            pendingValue = option;
        };

        // How long: when it ends.
        y = options.y;
        heading(ceText(kTextRestFor, "Rest for"));
        for (int option = PIPBOY_REST_DURATION_TEN_MINUTES; option <= PIPBOY_REST_DURATION_SIX_HOURS; option++) {
            int column = option % 4;
            int line = option / 4;
            MuiRect rect = { options.x + column * (columnWidth + gap), y + line * (buttonHeight + gap), columnWidth, buttonHeight };
            int restMinutes = kRestMinutes[option];
            std::u32string label = restMinutes < 60 ? number(restMinutes) + U" " + minutes : number(restMinutes / 60) + U" " + hours;
            int end = (time / 100 * 60 + time % 100 + restMinutes) % (24 * 60);
            if (restButton(ui, "pipboy.rest." + std::to_string(option), rect, label, clockText(end / 60 * 100 + end % 60), enabled)) {
                choose(option);
            }
        }
        y += (buttonHeight + gap) * 2.0f;

        // Until an hour (the game's wake hours, mods can change them).
        heading(ceText(kTextWakeUpAt, "Wake up at"));
        for (int option = PIPBOY_REST_DURATION_UNTIL_MORNING; option <= PIPBOY_REST_DURATION_UNTIL_MIDNIGHT; option++) {
            int column = option - PIPBOY_REST_DURATION_UNTIL_MORNING;
            MuiRect rect = { options.x + column * (columnWidth + gap), y, columnWidth, buttonHeight };
            int wakeHour = pipboyGetRestOptionWakeHour(option);
            if (restButton(ui, "pipboy.rest." + std::to_string(option), rect, clockText(wakeHour * 100), U"", enabled)) {
                choose(option);
            }
        }
        y += buttonHeight + gap;

        // Until healed (the party only with someone to heal).
        heading(ceText(kTextUntilHealed, "Until healed"));
        int healOptions = pipboyGetRestOptionCount() - PIPBOY_REST_DURATION_UNTIL_HEALED;
        float healWidth = (options.w - gap * (healOptions - 1)) / healOptions;
        for (int index = 0; index < healOptions; index++) {
            int option = PIPBOY_REST_DURATION_UNTIL_HEALED + index;
            MuiRect rect = { options.x + index * (healWidth + gap), y, healWidth, buttonHeight };
            if (restButton(ui, "pipboy.rest." + std::to_string(option), rect, gameText(pipboyGetRestOptionText(option)), U"", enabled)) {
                choose(option);
            }
        }
    }

} // namespace

void muiPipboyScreenRun(bool rest)
{
    PipboyScreen& screen = gPipboyScreen;
    screen.reset(rest);
    muiPush(&screen);

    while (!screen.finished) {
        sharedFpsLimiter.mark();

        int keyCode = inputGetInput();
        if (keyCode == KEY_ESCAPE) {
            screen.back();
        } else if (keyCode == KEY_LOWERCASE_P || keyCode == KEY_UPPERCASE_P) {
            // The Pip-Boy's key closes it (as in the game).
            screen.finished = true;
        }

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE || pipboyShouldClose()) {
            screen.finished = true;
        }

        screen.runPending();
        screen.updateMovie();

        devAutotestTick();

        renderPresent();
        sharedFpsLimiter.throttle();
    }

    screen.finishMovie();
    muiRemove(&screen);
}

} // namespace fallout
