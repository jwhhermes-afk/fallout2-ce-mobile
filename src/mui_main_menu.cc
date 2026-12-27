#include "mui.h"
#include "mui_screens.h"

#include <stdio.h>

#include <algorithm>
#include <string>

#include "app_update.h"
#include "art.h"
#include "cloud_saves.h"
#include "fps_limiter.h"
#include "game.h"
#include "game_card.h"
#include "input.h"
#include "loadsave.h"
#include "mainmenu.h"
#include "message.h"
#include "mui_draw.h"
#include "mui_metal.h"
#include "mui_update.h"
#include "platform_compat.h"
#include "screen_orientation.h"
#include "settings.h"
#include "svga.h"

#include <SDL.h>

namespace fallout {

namespace {

    // The buttons going away before a screen opens in windows.
    constexpr unsigned int kLeaveMs = 150;

    const MuiColor kBackground = muiRgb(0x000000);

    // Texts in `game\ce.msg`.
    constexpr int kTextContinue = 214;
    constexpr int kTextLoadGame = 216;
    constexpr int kTextSettings = 217;
    constexpr int kTextExit = 218;
    constexpr int kTextNewGame = 290;
    constexpr int kTextIntro = 291;
    constexpr int kTextCredits = 292;
    constexpr int kTextChangeGame = 520;
    constexpr int kTextCloudChecked = 539;
    constexpr int kTextCloudFailed = 540;

    // Continue waits this long for a save of the other device (cloud_saves.h).
    constexpr unsigned int kCloudWaitMs = 15000;

    // The game's 640x480 menu picture (used only when the high resolution
    // one is missing) has its button plates drawn at the left: the part
    // right of them is shown.
    constexpr int kVanillaArtLeft = 215;

    // How far down the picture goes on a screen held upright: its part right
    // of the plates over the whole width.
    float titleArtHeight(const MuiRect& screen)
    {
        return std::min(screen.w * 480.0f / (640.0f - kVanillaArtLeft), screen.h);
    }

    // The metal plate around the buttons.
    constexpr float kPlatePadding = 16.0f;

    // Key of the metal look (mui_metal.h) with a label.
    bool metalButton(MuiContext& ui, const std::string& id, const MuiRect& rect, const std::u32string& label, MuiKeyKind kind)
    {
        MuiKeyState state;
        bool clicked = ui.touchable(id, rect, &state.pressed);
        float offset;
        MuiColor color = muiDrawKey(rect, ui.dp(1.0f), kind, state, &offset);
        // Long labels (other languages, narrow buttons) get smaller.
        float size = muiFitTextSize(label, rect.w - ui.dp(muiTheme().padding), ui.dp(muiTheme().buttonTextSize), ui.dp(10.0f));
        muiDrawTextAligned(label, { rect.x, rect.y + offset, rect.w, rect.h }, size, color, MuiAlign::Center, MuiAlign::Center);
        return clicked;
    }

    // Title menu: the game's picture fit to the screen height at the right
    // edge (a wider picture shows more of itself on wider screens), buttons at
    // the left; on a screen held upright the picture at the top, the buttons
    // under it. Continue loads the save made last, the rest are the game's
    // buttons (the menu's loop runs them).
    class MainMenuScreen : public MuiScreen {
    public:
        MainMenuScreen();

        bool coversScreen() override { return true; }
        void build(MuiContext& ui) override;
        // Exit, as the game's menu does on Esc.
        void back() override { choice = MainMenuOption::Exit; }

        MainMenuOption choice = MainMenuOption::Invalid;
        // Going away in windows (`muiMainMenuLeave`): the buttons fade out
        // over the picture.
        unsigned int leaveTime = 0;
        bool pendingUpdate = false;
        bool pendingTurn = false;

        // The saves changed.
        void readSaves();

    private:
        // The save Continue loads, -1 - none (or the button is off).
        int continueSlot = -1;
        // Load game only when there's a save to load (as Continue).
        bool hasSaves = false;
        std::u32string continuePlace;
        unsigned int openTime = SDL_GetTicks();

        void buildButtons(MuiContext& ui, const MuiRect& column);
        void buildLinks(MuiContext& ui, const MuiRect& safe);
        void buildTurn(MuiContext& ui, const MuiRect& safe);
        void buildGame(MuiContext& ui, const MuiRect& safe);
    };

    MainMenuScreen::MainMenuScreen()
    {
        modal = true;
        readSaves();
        gameCardStarted();
    }

    void MainMenuScreen::readSaves()
    {
        hasSaves = lsgMobileNewestSlot() != -1;

        // Where the newest save is: on Continue, and on the game's card in
        // the app's list of games (game_card.h).
        int newest = lsgMobileNewestSlot();
        std::u32string place;
        MobileSaveSlotInfo info;
        if (newest != -1 && lsgMobileGetSlotInfo(newest, &info)) {
            // Map names aren't loaded before a game starts.
            MessageList names;
            if (messageListInit(&names)) {
                char path[COMPAT_MAX_PATH];
                snprintf(path, sizeof(path), "%smap.msg", gGameMsgPath);
                if (messageListLoad(&names, path)) {
                    place = muiPlaceText(info.map, info.elevation, &names);
                }
                messageListFree(&names);
            }
            if (place.empty()) {
                place = muiDecodeGameText(info.characterName);
            }
        }

        if (settings.enhancements.main_menu_continue) {
            continueSlot = newest;
            continuePlace = place;
        }

        gameCardWrite(place);
    }

    void MainMenuScreen::build(MuiContext& ui)
    {
        MuiRect safe = ui.safeRect();
        float margin = ui.dp(24.0f);
        float width = std::min(ui.dp(300.0f), safe.w * 0.42f);
        MuiRect column = { safe.x + margin, safe.y + margin, width, safe.h - margin * 2.0f };
        MuiRect screen = ui.screenRect();
        if (screen.h > screen.w) {
            // Between the picture (over its lower part where it's short
            // there) and the game's button.
            width = std::min(ui.dp(360.0f), safe.w - margin * 2.0f);
            float bottom = safe.bottom() - ui.dp(gameCardName().empty() ? 24.0f : 78.0f);
            float top = std::max(safe.y + ui.dp(78.0f), std::min(titleArtHeight(screen) - ui.dp(48.0f), bottom - ui.dp(360.0f)));
            column = { safe.centerX() - width / 2.0f, top, width, bottom - top };
        }
        muiDrawTitleArt(ui, column.right() + margin);

        // The buttons fade in and out over the picture (which stays: the
        // screens opened over it in windows draw it too).
        float alpha = ui.appear();
        if (leaveTime != 0 && !muiReduceMotion()) {
            alpha = 1.0f - std::min(static_cast<float>(ui.now - leaveTime) / kLeaveMs, 1.0f);
        }
        float layer = muiLayerAlpha();
        muiSetLayerAlpha(alpha);
        buildButtons(ui, column);
        buildLinks(ui, safe);
        buildTurn(ui, safe);
        buildGame(ui, safe);
        muiSetLayerAlpha(layer);
    }

    void MainMenuScreen::buildButtons(MuiContext& ui, const MuiRect& column)
    {
        const MuiTheme& theme = muiTheme();
        float gap = ui.dp(8.0f);
        float buttonHeight = ui.dp(44.0f);
        float continueHeight = continueSlot != -1 ? ui.dp(56.0f) : 0.0f;
        float smallHeight = ui.dp(38.0f);

        // Center the actions that are actually visible, including the
        // update row only once a release is available.
        bool update = appUpdateHasRelease();
        float height = (continueSlot != -1 ? continueHeight + gap : 0.0f) + (buttonHeight + gap) * (hasSaves ? 3.0f : 2.0f) + smallHeight
            + (update ? buttonHeight + gap : 0.0f);
        float scale = std::min(1.0f, std::max(column.h, 0.0f) / height);
        buttonHeight *= scale;
        continueHeight *= scale;
        smallHeight *= scale;
        gap *= scale;
        height *= scale;
        float y = column.y + std::max((column.h - height) / 2.0f, 0.0f);

        float padding = ui.dp(kPlatePadding);
        muiDrawPlate({ column.x - padding, y - padding, column.w + padding * 2.0f, height + padding * 2.0f }, ui.dp(1.0f), true);

        if (continueSlot != -1) {
            MuiRect rect = { column.x, y, column.w, continueHeight };
            // The main one, lit.
            MuiKeyState state;
            // A newer save may be coming from the other device.
            state.disabled = cloudSavesAreChecked() && SDL_GetTicks() - openTime < kCloudWaitMs;
            state.lit = !state.disabled;
            if (state.disabled) {
                state.pressed = false;
            } else if (ui.touchable("mainmenu.continue", rect, &state.pressed)) {
                choice = MainMenuOption::Continue;
            }
            float offset;
            MuiColor text = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Cream, state, &offset);
            rect.y += offset;
            MuiRect title = { rect.x + ui.dp(12.0f), rect.y + ui.dp(6.0f), rect.w - ui.dp(24.0f), rect.h * 0.55f - ui.dp(6.0f) };
            MuiRect place = { title.x, title.bottom(), title.w, rect.bottom() - title.bottom() - ui.dp(6.0f) };
            std::u32string label = muiDecodeGameText(muiText(kTextContinue, "Continue"));
            muiDrawTextAligned(label, title, ui.dp(theme.buttonTextSize), text, MuiAlign::Center, MuiAlign::Center);
            std::u32string note = continuePlace;
            if (state.disabled) {
                note = muiDecodeGameText(muiText(kTextCloudChecked, "Checking Google Drive..."));
            } else if (cloudSavesFailed()) {
                note = muiDecodeGameText(muiText(kTextCloudFailed, "Google Drive isn't available"));
            }
            if (!note.empty()) {
                muiDrawTextAligned(note, place, muiFitTextSize(note, place.w, ui.dp(11.0f), ui.dp(9.0f)), text.withAlpha(200), MuiAlign::Center, MuiAlign::Center);
            }
            y += continueHeight + gap;
        }

        struct Button {
            const char* id;
            int textId;
            const char* fallback;
            MainMenuOption choice;
        };
        const Button buttons[] = {
            { "mainmenu.new", kTextNewGame, "New game", MainMenuOption::NewGame },
            { "mainmenu.load", kTextLoadGame, "Load game", MainMenuOption::LoadGame },
            { "mainmenu.settings", kTextSettings, "Settings", MainMenuOption::Options },
        };
        for (const Button& button : buttons) {
            if (button.choice == MainMenuOption::LoadGame && !hasSaves) {
                continue;
            }
            if (metalButton(ui, button.id, { column.x, y, column.w, buttonHeight }, muiDecodeGameText(muiText(button.textId, button.fallback)), MuiKeyKind::Cream)) {
                choice = button.choice;
            }
            y += buttonHeight + gap;
        }

        if (update) {
            std::u32string label = muiDecodeGameText(muiText(appUpdateReady() ? 406 : appUpdateState() == AppUpdateState::Downloading ? 409
                                                                                                                                      : 405,
                appUpdateReady() ? "Update ready" : appUpdateState() == AppUpdateState::Downloading ? "Downloading update…"
                                                                                                    : "Update available"));
            if (metalButton(ui, "mainmenu.update", { column.x, y, column.w, buttonHeight }, label, MuiKeyKind::Amber)) pendingUpdate = true;
            y += buttonHeight + gap;
        }

        // Seldom used ones in a row.
        const Button small[] = {
            { "mainmenu.intro", kTextIntro, "Intro", MainMenuOption::Intro },
            { "mainmenu.credits", kTextCredits, "Credits", MainMenuOption::Credits },
            { "mainmenu.exit", kTextExit, "Exit", MainMenuOption::Exit },
        };
        float smallWidth = (column.w - gap * 2.0f) / 3.0f;
        for (int index = 0; index < 3; index++) {
            MuiRect rect = { column.x + (smallWidth + gap) * index, y, smallWidth, smallHeight };
            if (metalButton(ui, small[index].id, rect, muiDecodeGameText(muiText(small[index].textId, small[index].fallback)), MuiKeyKind::Dark)) {
                choice = small[index].choice;
            }
        }
    }

    // The port author's pages at the top right, over the picture: small, as
    // HUD buttons are, and open in the browser.
    void MainMenuScreen::buildLinks(MuiContext& ui, const MuiRect& safe)
    {
        const MuiTheme& theme = muiTheme();
        struct Link {
            const char* id;
            MuiIcon icon;
            const char* url;
        };
        const Link links[] = {
            { "mainmenu.telegram", MuiIcon::Telegram, kPortTelegramUrl },
            { "mainmenu.youtube", MuiIcon::YouTube, kPortYouTubeUrl },
            { "mainmenu.github", MuiIcon::GitHub, kPortSourceUrl },
        };
        float size = ui.dp(38.0f);
        float gap = ui.dp(8.0f);
        float margin = ui.dp(16.0f);
        float x = safe.right() - margin - size * 3.0f - gap * 2.0f;
        for (const Link& link : links) {
            MuiRect rect = { x, safe.y + margin, size, size };
            MuiKeyState state;
            if (ui.touchable(link.id, rect, &state.pressed)) SDL_OpenURL(link.url);
            float offset;
            MuiColor color = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Dark, state, &offset);
            muiDrawIcon(link.icon, rect.centerX(), rect.centerY() + offset, size * 0.5f, color);
            x += size + gap;
        }
        // Whose pages they are: the port's author, not Fallout's.
        float right = safe.right() - margin;
        MuiRect caption = { right - size * 3.0f - gap * 2.0f - ui.dp(60.0f), safe.y + margin + size + ui.dp(4.0f), size * 3.0f + gap * 2.0f + ui.dp(60.0f), ui.dp(16.0f) };
        muiDrawTextAligned(muiDecodeGameText(muiText(463, "Port by imbaner")), caption, ui.dp(11.0f), theme.textDim, MuiAlign::End, MuiAlign::Center);
    }

    // Left of the links: holding the screen the other way.
    void MainMenuScreen::buildTurn(MuiContext& ui, const MuiRect& safe)
    {
        if (!screenOrientationCanChange()) {
            return;
        }

        MuiTurnScreenText text = muiTurnScreenText();
        std::u32string label = muiDecodeGameText(muiText(text.textId, text.fallback));
        float margin = ui.dp(16.0f);
        float height = ui.dp(38.0f);
        float padding = ui.dp(12.0f);
        float iconSize = height * 0.55f;
        float iconGap = ui.dp(7.0f);
        float right = safe.right() - margin - height * 3.0f - ui.dp(8.0f) * 2.0f - ui.dp(16.0f);
        float maxWidth = std::min(right - safe.x - margin, ui.dp(220.0f));
        float maxText = maxWidth - padding * 2.0f - iconSize - iconGap;
        float size = muiFitTextSize(label, maxText, ui.dp(13.0f), ui.dp(10.0f));
        float width = padding * 2.0f + iconSize + iconGap + std::min(muiTextWidth(label, size), maxText);
        MuiRect rect = { right - width, safe.y + margin, width, height };

        MuiKeyState state;
        if (ui.touchable("mainmenu.turn", rect, &state.pressed)) {
            pendingTurn = true;
        }
        float offset;
        MuiColor color = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Dark, state, &offset);
        rect.y += offset;
        muiDrawIcon(MuiIcon::TurnScreen, rect.x + padding + iconSize / 2.0f, rect.centerY(), iconSize, color);
        muiDrawTextAligned(label, { rect.x + padding + iconSize + iconGap, rect.y, maxText, rect.h }, size, color, MuiAlign::Start, MuiAlign::Center);
    }

    // The game played, at the bottom right (the port's pages are at the top
    // right): one button to the app's list of games, where there is one
    // (game_card.h). The game's copyright and version are in that list.
    void MainMenuScreen::buildGame(MuiContext& ui, const MuiRect& safe)
    {
        const std::string& name = gameCardName();
        if (name.empty()) {
            return;
        }

        const MuiTheme& theme = muiTheme();
        std::u32string game = muiDecodeUtf8(name.c_str());
        std::u32string separator = U"  \u00B7  ";
        std::u32string action = muiDecodeGameText(muiText(kTextChangeGame, "Change game"));
        float margin = ui.dp(16.0f);
        float padding = ui.dp(14.0f);
        float height = ui.dp(38.0f);
        float maxWidth = ui.screenRect().h > ui.screenRect().w ? safe.w - margin * 2.0f : safe.w * 0.5f;
        float size = muiFitTextSize(game + separator + action, maxWidth - padding * 2.0f, ui.dp(13.0f), ui.dp(10.0f));
        float gameWidth = muiTextWidth(game, size);
        float separatorWidth = muiTextWidth(separator, size);
        float actionWidth = muiTextWidth(action, size);
        float width = gameWidth + separatorWidth + actionWidth + padding * 2.0f;
        MuiRect rect = { safe.right() - margin - width, safe.bottom() - margin - height, width, height };
        if (ui.screenRect().h > ui.screenRect().w) {
            rect.x = safe.centerX() - width / 2.0f;
        }

        MuiKeyState state;
        if (ui.touchable("mainmenu.games", rect, &state.pressed)) {
            gameCardOpenGames();
        }
        float offset;
        MuiColor color = muiDrawKey(rect, ui.dp(1.0f), MuiKeyKind::Dark, state, &offset);
        rect.y += offset;
        float x = rect.x + padding;
        muiDrawTextAligned(game, { x, rect.y, gameWidth, rect.h }, size, color, MuiAlign::Start, MuiAlign::Center);
        x += gameWidth;
        muiDrawTextAligned(separator, { x, rect.y, separatorWidth, rect.h }, size, color.withAlpha(140), MuiAlign::Start, MuiAlign::Center);
        x += separatorWidth;
        muiDrawTextAligned(action, { x, rect.y, actionWidth, rect.h }, size, theme.accent, MuiAlign::Start, MuiAlign::Center);
    }

    MainMenuScreen* gMainMenuScreen = nullptr;

} // namespace

void muiDrawTitleArt(MuiContext& ui, float fadeRight)
{
    MuiRect screen = ui.screenRect();
    muiFillRect(screen, kBackground);

    // The high resolution menu picture (f2_res.dat) has no button plates.
    int width;
    int height;
    int left = 0;
    SDL_Texture* texture = muiPictureTexture(InterfaceFrmId("HR_MAINMENU.FRM"), &width, &height);
    if (texture == nullptr) {
        texture = muiPictureTexture(FrmId(InterfaceFrameId::MainMenuBackgroundImage), &width, &height);
        left = kVanillaArtLeft;
    }
    if (texture == nullptr || height <= 0 || width <= left) {
        return;
    }

    SDL_Rect source = { left, 0, width - left, height };
    if (screen.h > screen.w) {
        // At the top, its right part (as wide as the screen), fading down
        // into the background.
        float artHeight = titleArtHeight(screen);
        float artScale = std::max(artHeight / height, screen.w / source.w);
        int part = std::min(static_cast<int>(screen.w / artScale), source.w);
        source.x += source.w - part;
        source.w = part;
        artHeight = height * artScale;
        muiDrawTexturePart(texture, source, { screen.x, screen.y, screen.w, artHeight });
        float fade = artHeight * 0.35f;
        MuiColor clear = kBackground.withAlpha(0);
        muiFillGradient({ screen.x, screen.y + artHeight - fade, screen.w, fade + 1.0f }, clear, clear, kBackground, kBackground);
        return;
    }

    float scale = screen.h / height;
    MuiRect rect = { screen.right() - source.w * scale, screen.y, source.w * scale, screen.h };
    muiDrawTexturePart(texture, source, rect);

    // Its left edge fades into the background: a narrow strip, or up to
    // the buttons when the picture goes under them.
    float fadeWidth = std::max(rect.w * 0.08f, fadeRight - rect.x);
    MuiRect fadeRect = { rect.x, rect.y, std::min(fadeWidth, rect.w), rect.h };
    muiFillHorizontalGradient(fadeRect, kBackground, kBackground.withAlpha(0));
    if (rect.x > screen.x) {
        muiFillRect({ screen.x, screen.y, rect.x - screen.x, screen.h }, kBackground);
    }
}

void muiMainMenuShow()
{
    if (gMainMenuScreen != nullptr) {
        return;
    }

    gMainMenuScreen = new MainMenuScreen();
    muiPush(gMainMenuScreen);
    if (settings.touch.update_check) appUpdateCheck(false);
}

void muiMainMenuLeave()
{
    if (gMainMenuScreen == nullptr || muiReduceMotion()) {
        return;
    }

    gMainMenuScreen->leaveTime = SDL_GetTicks();
    while (SDL_GetTicks() - gMainMenuScreen->leaveTime < kLeaveMs) {
        sharedFpsLimiter.mark();
        inputGetInput();
        renderPresent();
        sharedFpsLimiter.throttle();
    }
}

void muiMainMenuHide()
{
    if (gMainMenuScreen == nullptr) {
        return;
    }

    muiRemove(gMainMenuScreen);
    delete gMainMenuScreen;
    gMainMenuScreen = nullptr;
}

MainMenuOption muiMainMenuTakeChoice()
{
    if (gMainMenuScreen == nullptr) {
        return MainMenuOption::Invalid;
    }

    if (cloudSavesUpdate() > 0) {
        gMainMenuScreen->readSaves();
    }

    if (gMainMenuScreen->pendingUpdate) {
        gMainMenuScreen->pendingUpdate = false;
        muiUpdateShow();
    }

    if (gMainMenuScreen->pendingTurn) {
        gMainMenuScreen->pendingTurn = false;
        screenSetPortrait(!screenIsPortrait());
    }

    MainMenuOption choice = gMainMenuScreen->choice;
    gMainMenuScreen->choice = MainMenuOption::Invalid;
    return choice;
}

} // namespace fallout
