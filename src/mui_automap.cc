#include "mui.h"
#include "mui_icons.h"
#include "mui_map_view.h"
#include "mui_metal.h"
#include "mui_notify.h"
#include "mui_screens.h"

#include <algorithm>
#include <string>
#include <vector>

#include "automap.h"
#include "dev_autotest.h"
#include "fps_limiter.h"
#include "game.h"
#include "game_sound.h"
#include "input.h"
#include "kb.h"
#include "map.h"
#include "object.h"
#include "svga.h"
#include "worldmap.h"

namespace fallout {

namespace {

    const MuiColor kBackground = muiRgb(0x060A07);
    const MuiColor kDude = muiRgb(0xFF5A4A);
    const MuiColor kExit = muiRgb(0xFFB000);
    const MuiColor kCritter = muiRgb(0xFF3B30);

    // Texts in `game\ce.msg`.
    constexpr int kTextDetails = 212;
    constexpr int kTextMotionSensor = 213;
    constexpr int kTextTownTravel = 1008;
    constexpr int kTextTownTravelBlocked = 1009;

    // Map: the automap of the current map as the game's window shows it
    // (seen walls, scenery with details, the player, exit grids, critters
    // with the motion sensor), dragged and pinched; the game screens' tabs at
    // the edge.
    class AutomapScreen : public MuiScreen {
    public:
        AutomapScreen()
        {
            modal = true;
        }

        bool coversScreen() override { return !muiUsesWindows(); }
        bool isGameScreen() override { return true; }

        void reset();
        void build(MuiContext& ui) override;
        void back() override { finished = true; }

        // The town map is asked for (shown from the screen's loop).
        bool townTravelAsked = false;

    private:
        MuiMapView mapView;
        bool opened = false;
        // Tablet windows: the roomy sizes (`muiIsTallContent`).
        bool tall = false;

        // What the automap shows, taken again when it changes (the game is
        // paused under the screen).
        AutomapView view;
        bool viewDirty = true;

        bool toggle(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& label, bool on, bool enabled);
    };

    AutomapScreen gAutomapScreen;

    void AutomapScreen::reset()
    {
        finished = false;
        opened = false;
        viewDirty = true;
        townTravelAsked = false;
    }

    bool AutomapScreen::toggle(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& label, bool on, bool enabled)
    {
        bool pressed;
        bool tapped = ui.touchable(id, rect, &pressed);
        MuiKeyState state;
        state.pressed = pressed;
        state.lit = on;
        state.disabled = !enabled && !on;
        float offset;
        MuiColor text = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Cream, state, &offset);
        float size = muiFitTextSize(label, rect.w - ui.dp(12.0f), ui.dp(tall ? 16.0f : 14.0f), ui.dp(10.0f));
        muiDrawTextAligned(label, { rect.x, rect.y + offset, rect.w, rect.h }, size, text, MuiAlign::Center, MuiAlign::Center);
        return tapped;
    }

    void AutomapScreen::build(MuiContext& ui)
    {
        const MuiTheme& theme = muiTheme();
        ui.metal = true;
        ui.glassTabs = true;

        // Opaque over the map, or a window over it.
        MuiScreenFrame frame = muiScreenFrame(ui, kBackground);
        const MuiRect& content = frame.content;

        MuiGameScreenTab tab = muiGameScreenTabs(ui, frame.tabs, "automap", MuiGameScreenTab::Map, true);
        if (tab == MuiGameScreenTab::Back || frame.tappedOutside) {
            back();
        } else if (tab != MuiGameScreenTab::None && muiSwitchGameScreen(ui, tab)) {
            finished = true;
        }

        // Header: where (the game's names), details and motion sensor at the
        // right. Tablet windows: the roomy sizes.
        tall = muiIsTallContent(ui);
        float headerHeight = ui.dp(tall ? 44.0f : 32.0f);
        MuiRect header = { content.x, content.y, content.w, headerHeight };
        float size = ui.dp(tall ? 16.0f : 14.0f);
        float padding = ui.dp(tall ? 16.0f : 9.0f);
        float gap = ui.dp(tall ? 8.0f : 6.0f);

        Map map = mapGetCurrentMap();
        float x = header.x;
        if (mapIsValid(map)) {
            std::u32string city = muiDecodeGameText(mapGetCityName(map));
            std::u32string name = muiDecodeGameText(mapGetName(map, gElevation));
            for (const auto& chip : { std::make_pair(city, theme.accent), std::make_pair(name, theme.textDim) }) {
                if (chip.first.empty()) {
                    continue;
                }
                float width = muiTextWidth(chip.first, size) + padding * 2.0f;
                MuiRect rect = { x, header.y, width, header.h };
                // A little lower than the keys beside it.
                muiDrawGlass(rect.inset(0.0f, ui.dp(1.0f)), ui.dp(1.0f), ui.dp(5.0f));
                muiDrawTextAligned(chip.first, rect, size, chip.second, MuiAlign::Center, MuiAlign::Center);
                x += width + gap;
            }
        }

        float buttonWidth = ui.dp(tall ? 200.0f : 170.0f);
        float detailsWidth = ui.dp(tall ? 140.0f : 120.0f);
        MuiRect sensor = { header.right() - buttonWidth, header.y, buttonWidth, header.h };
        MuiRect details = { sensor.x - gap - detailsWidth, header.y, detailsWidth, header.h };
        if (muiIsUprightContent(ui)) {
            // In a row of their own.
            header.h = ui.dp(44.0f);
            header.y = content.y + headerHeight + gap;
            details = { header.x, header.y, std::floor((header.w - gap) * 0.42f), header.h };
            sensor = { details.right() + gap, header.y, header.right() - details.right() - gap, header.h };
        }

        // High details: scenery too (the game's switch, remembered).
        if (toggle(ui, "automap.details", details, muiDecodeGameText(muiText(kTextDetails, "Details")), automapGetHighDetails(), true)) {
            _gsound_toggle_butt_press_(-1, 0);
            automapSetHighDetails(!automapGetHighDetails());
            viewDirty = true;
        }

        // Motion sensor in the hands: critters for this look (a charge).
        bool scanner = automapIsScannerActive();
        if (toggle(ui, "automap.sensor", sensor, muiDecodeGameText(muiText(kTextMotionSensor, "Motion sensor")), scanner, !scanner) && !scanner) {
            const char* error = automapActivateScanner();
            if (error != nullptr) {
                soundPlayFile("iisxxxx1");
                muiNotify(error, MuiNoticeKind::Warning);
            } else {
                _gsound_red_butt_press(-1, 0);
                viewDirty = true;
            }
        }

        float bodyGap = ui.dp(tall ? 10.0f : 8.0f);
        MuiRect body = { content.x, header.bottom() + bodyGap, content.w, content.bottom() - header.bottom() - bodyGap };
        ui.region(body);
        muiDrawThinScreen(body, ui.dp(1.0f));

        if (viewDirty) {
            viewDirty = false;
            automapGetView(gElevation, &view);
        }
        mapView.setTiles("automap." + std::to_string(map) + "." + std::to_string(gElevation), view.tiles, HEX_GRID_WIDTH, HEX_GRID_HEIGHT);
        if (!opened) {
            opened = true;
            mapView.fit();
        }

        std::vector<MuiMapMarker> markers;
        for (const auto& exit : view.exits) {
            markers.push_back({ static_cast<float>(exit.first), static_cast<float>(exit.second), kExit, 2.5f });
        }
        for (const auto& critter : view.critters) {
            markers.push_back({ static_cast<float>(critter.first), static_cast<float>(critter.second), kCritter, 3.0f });
        }
        if (view.dudeX != -1) {
            markers.push_back({ static_cast<float>(view.dudeX), static_cast<float>(view.dudeY), kDude, 4.0f });
        }

        // Fast travel in town: a key over the map's corner. Its touch is taken
        // before the map's gestures.
        TownTravelState townTravel = wmTownTravelGetState();
        bool pressed = false;
        MuiRect travel;
        std::u32string travelLabel;
        float travelSize = ui.dp(tall ? 16.0f : 14.0f);
        if (townTravel != TownTravelState::None) {
            travelLabel = muiDecodeGameText(muiText(kTextTownTravel, "Travel in town"));
            float width = std::min(muiTextWidth(travelLabel, travelSize) + ui.dp(36.0f), body.w * 0.6f);
            float height = ui.dp(48.0f);
            float margin = ui.dp(tall ? 14.0f : 10.0f);
            travel = { body.right() - margin - width, body.bottom() - margin - height, width, height };
            if (ui.touchable("automap.travel", travel, &pressed)) {
                if (townTravel == TownTravelState::Ready) {
                    _gsound_red_butt_press(-1, 0);
                    townTravelAsked = true;
                } else {
                    soundPlayFile("iisxxxx1");
                    muiNotify(muiText(kTextTownTravelBlocked, "You can travel in town only where you can rest."), MuiNoticeKind::Warning);
                }
            }
        }

        mapView.build(ui, "automap.map", body.inset(ui.dp(4.0f)), markers);

        if (townTravel != TownTravelState::None) {
            MuiKeyState state;
            state.pressed = pressed;
            state.disabled = townTravel == TownTravelState::Blocked;
            float offset;
            MuiColor color = muiDrawKey(travel, ui.dp(1.0f), MuiKeyKind::Amber, state, &offset);
            MuiRect labelRect = muiDrawKeyButton(travel, ui.dp(1.0f), MuiKeyKind::Amber, state);
            float fitted = muiFitTextSize(travelLabel, labelRect.w - ui.dp(16.0f), travelSize, ui.dp(10.0f));
            muiDrawTextAligned(travelLabel, { labelRect.x, labelRect.y + offset, labelRect.w, labelRect.h }, fitted, color, MuiAlign::Center, MuiAlign::Center);
        }
    }

} // namespace

void muiAutomapScreenRun()
{
    AutomapScreen& screen = gAutomapScreen;
    screen.reset();
    muiPush(&screen);

    while (!screen.finished) {
        sharedFpsLimiter.mark();

        int keyCode = inputGetInput();
        switch (keyCode) {
        // The game's keys closing the automap.
        case KEY_ESCAPE:
        case KEY_TAB:
        case KEY_UPPERCASE_A:
        case KEY_LOWERCASE_A:
            screen.back();
            break;
        }

        // The town map over this one; back returns here.
        if (screen.townTravelAsked) {
            screen.townTravelAsked = false;
            if (wmTownTravelChoose()) {
                screen.finished = true;
            }
        }

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            screen.finished = true;
        }

        devAutotestTick();

        renderPresent();
        sharedFpsLimiter.throttle();
    }

    muiRemove(&screen);
}

} // namespace fallout
