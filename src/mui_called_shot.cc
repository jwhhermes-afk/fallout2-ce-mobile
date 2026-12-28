#include "mui.h"
#include "mui_icons.h"
#include "mui_metal.h"
#include "mui_screens.h"

#include <algorithm>
#include <string>
#include <vector>

#include "art.h"
#include "combat.h"
#include "dev_autotest.h"
#include "fps_limiter.h"
#include "game.h"
#include "game_sound.h"
#include "hud_layout.h"
#include "input.h"
#include "kb.h"
#include "object.h"
#include "svga.h"
#include "touch_hud.h"

namespace fallout {

namespace {

    const MuiColor kLow = muiRgb(0xFF6E5E);
    const MuiColor kMiddle = muiRgb(0xFFB000);

    // Called shot: the target's picture between its hit locations (the
    // game's two columns), each with its name and hit chance. A panel over
    // the map where the HUD leaves room; a tap outside or back cancels.
    // A location's button from this width has the name beside the chance, dp.
    constexpr float kWideTarget = 165.0f;

    class CalledShotScreen : public MuiScreen {
    public:
        Object* critter = nullptr;
        CalledShotTarget targets[kCalledShotTargetCount];
        int chosen = -1;
        bool cancelled = false;

        CalledShotScreen()
        {
            modal = true;
        }

        void build(MuiContext& ui) override;
        void back() override { cancelled = true; }

    private:
        MuiRect freeArea(MuiContext& ui);
        void buildTarget(MuiContext& ui, int index, const MuiRect& rect, bool rightColumn);
    };

    CalledShotScreen gCalledShotScreen;

    // Room the HUD leaves: right of the left edge buttons, under the top
    // row, left of the combat and weapon groups.
    MuiRect CalledShotScreen::freeArea(MuiContext& ui)
    {
        MuiRect safe = ui.safeRect().inset(ui.dp(10.0f));
        float gap = ui.dp(12.0f);
        float left = safe.x;
        float top = safe.y;
        float right = safe.right();

        MuiRect rect;
        for (HudElementId id : { HudElementId::Skills, HudElementId::Highlight, HudElementId::Sneak, HudElementId::Log }) {
            if (touchHudGetElementRect(id, &rect) && rect.w > 0.0f) {
                left = std::max(left, rect.right() + gap);
            }
        }

        for (HudElementId id : { HudElementId::Menu, HudElementId::QuickSave, HudElementId::Inventory, HudElementId::Map }) {
            if (touchHudGetElementRect(id, &rect) && rect.w > 0.0f) {
                top = std::max(top, rect.bottom() + gap);
            }
        }

        for (HudElementId id : { HudElementId::EndTurn, HudElementId::EndCombat, HudElementId::Status, HudElementId::Modes, HudElementId::HandLeft }) {
            if (touchHudGetElementRect(id, &rect) && rect.w > 0.0f) {
                right = std::min(right, rect.x - gap);
            }
        }

        if (right - left < ui.dp(360.0f)) {
            return safe;
        }

        return { left, top, right - left, safe.bottom() - top };
    }

    void CalledShotScreen::buildTarget(MuiContext& ui, int index, const MuiRect& rect, bool rightColumn)
    {
        const MuiTheme& theme = muiTheme();
        const CalledShotTarget& target = targets[index];

        bool pressed;
        if (ui.touchable("calledshot." + std::to_string(index), rect, &pressed)) {
            chosen = index;
        }

        MuiKeyState state;
        state.pressed = pressed;
        state.lit = pressed;
        float offset = 0.0f;
        muiDrawTextKey(rect, ui.dp(1.0f), state, &offset);
        MuiRect face = { rect.x, rect.y + offset, rect.w, rect.h };

        // Chance at the outer side, name next to the picture.
        // No chance: dashes, like the game's window.
        std::string chanceText = target.chance >= 0 ? std::to_string(target.chance) + "%" : "--";
        std::u32string chance(chanceText.begin(), chanceText.end());
        MuiColor chanceColor = target.chance >= 50 ? theme.accent : (target.chance >= 25 ? kMiddle : kLow);
        float chanceSize = ui.dp(18.0f);
        float chanceWidth = muiTextWidth(U"100%", chanceSize);
        float padding = ui.dp(10.0f);

        MuiRect chanceRect = rightColumn
            ? MuiRect { rect.right() - padding - chanceWidth, face.y, chanceWidth, rect.h }
            : MuiRect { rect.x + padding, face.y, chanceWidth, rect.h };
        std::u32string name = muiDecodeGameText(target.name);
        if (rect.w < ui.dp(kWideTarget)) {
            // A screen held upright: the name under the chance, whole.
            float nameSize = ui.dp(12.0f);
            MuiRect inner = face.inset(ui.dp(9.0f), ui.dp(7.0f));
            std::vector<std::u32string> lines = muiWrapText(name, inner.w, nameSize);
            if (lines.size() > 2) {
                lines.resize(2);
            }
            float lineHeight = muiLineHeight(nameSize);
            float top = inner.y + ui.dp(20.0f);
            muiDrawTextAligned(chance, { inner.x, inner.y, inner.w, ui.dp(20.0f) }, ui.dp(16.0f), chanceColor, MuiAlign::Center, MuiAlign::Center);
            float y = top + (inner.bottom() - top - lineHeight * lines.size()) / 2.0f;
            for (const std::u32string& line : lines) {
                muiDrawTextAligned(line, { inner.x, y, inner.w, lineHeight }, muiFitTextSize(line, inner.w, nameSize, ui.dp(8.0f)), theme.text, MuiAlign::Center, MuiAlign::Center);
                y += lineHeight;
            }
            return;
        }

        MuiRect nameRect = rightColumn
            ? MuiRect { rect.x + padding, face.y, chanceRect.x - rect.x - padding * 2.0f, rect.h }
            : MuiRect { chanceRect.right() + padding, face.y, rect.right() - chanceRect.right() - padding * 2.0f, rect.h };
        muiDrawTextAligned(chance, chanceRect, chanceSize, chanceColor, rightColumn ? MuiAlign::End : MuiAlign::Start, MuiAlign::Center);
        float nameSize = muiFitTextSize(name, nameRect.w, ui.dp(14.0f), ui.dp(10.0f));
        muiDrawTextAligned(name, nameRect, nameSize, theme.text, rightColumn ? MuiAlign::Start : MuiAlign::End, MuiAlign::Center);
    }

    void CalledShotScreen::build(MuiContext& ui)
    {
        ui.metal = true;
        MuiRect area = freeArea(ui);

        float width = std::min(area.w, ui.dp(560.0f));
        bool narrow = width < ui.dp(480.0f) && area.h > area.w;
        float height = std::min(area.h, ui.dp(narrow ? 370.0f : 300.0f));
        MuiRect panel = { area.centerX() - width / 2.0f, area.centerY() - height / 2.0f, width, height };

        // Outside: cancel (the HUD stays visible, not touchable meanwhile).
        if (ui.tappedOutside(panel)) {
            cancelled = true;
        }

        ui.panel(panel);

        MuiRect inner = panel.inset(ui.dp(10.0f));

        // Header: the target, close at the right.
        float headerHeight = ui.dp(32.0f);
        MuiRect close = { inner.right() - headerHeight, inner.y, headerHeight, headerHeight };
        bool closePressed;
        if (ui.touchable("calledshot.cancel", close, &closePressed)) {
            _gsound_red_butt_press(-1, 0);
            cancelled = true;
        }
        MuiKeyState closeState;
        closeState.pressed = closePressed;
        float closeOffset = 0.0f;
        MuiColor closeColor = muiDrawKey(close, ui.dp(1.0f), MuiKeyKind::Dark, closeState, &closeOffset);
        muiDrawIcon(MuiIcon::Cancel, close.centerX(), close.centerY() + closeOffset, close.h * 0.45f, closeColor);

        std::u32string name = muiDecodeGameText(objectGetName(critter));
        MuiRect nameGlass = { inner.x, inner.y, close.x - inner.x - ui.dp(8.0f), headerHeight };
        MuiColor titleColor;
        muiDrawNameplate(nameGlass, ui.dp(1.0f), &titleColor);
        MuiRect nameRect = nameGlass.inset(ui.dp(kMuiNameplatePadding), 0.0f);
        muiDrawTextAligned(name, nameRect, muiFitTextSize(name, nameRect.w, ui.dp(16.0f), ui.dp(11.0f)), titleColor, MuiAlign::Start, MuiAlign::Center);

        // Columns: locations, picture, locations.
        MuiRect body = { inner.x, inner.y + headerHeight + ui.dp(8.0f), inner.w, inner.bottom() - inner.y - headerHeight - ui.dp(8.0f) };
        float gap = ui.dp(8.0f);
        float pictureWidth = std::min(body.w * (narrow ? 0.32f : 0.3f), body.h * 170.0f / 225.0f);
        float columnWidth = (body.w - pictureWidth - gap * 2.0f) / 2.0f;
        MuiRect leftColumn = { body.x, body.y, columnWidth, body.h };
        MuiRect picture = { leftColumn.right() + gap, body.y, pictureWidth, body.h };
        MuiRect rightColumn = { picture.right() + gap, body.y, columnWidth, body.h };

        // The frame goes into the gaps, the picture is as large as without it.
        // Dark behind it: no strips of the glass above and below.
        muiDrawScreen(picture.inset(-ui.dp(6.0f)), ui.dp(0.5f));
        muiFillRoundRect(picture, ui.dp(3.0f), muiRgb(0x030A05));

        int width2;
        int height2;
        const FrmId frmId(critter, ANIM_CALLED_SHOT_PIC, WeaponAnimation::None, ROTATION_NE);
        SDL_Texture* texture = muiArtTexture(frmId, 0, &width2, &height2);
        if (texture != nullptr) {
            muiDrawTexture(texture, muiFitRect(picture, static_cast<float>(width2), static_cast<float>(height2)));
        }

        float rowGap = ui.dp(6.0f);
        float rowHeight = std::min((body.h - rowGap * 3.0f) / 4.0f, ui.dp(narrow ? 72.0f : 56.0f));
        float top = body.y + (body.h - rowHeight * 4.0f - rowGap * 3.0f) / 2.0f;
        for (int row = 0; row < 4; row++) {
            float y = top + row * (rowHeight + rowGap);
            buildTarget(ui, row, { leftColumn.x, y, leftColumn.w, rowHeight }, false);
            buildTarget(ui, row + 4, { rightColumn.x, y, rightColumn.w, rowHeight }, true);
        }
    }

} // namespace

int muiSelectCalledShot(Object* critter, int hitMode, HitLocation* location)
{
    CalledShotScreen& screen = gCalledShotScreen;
    screen.critter = critter;
    screen.chosen = -1;
    screen.cancelled = false;
    calledShotGetTargets(critter, static_cast<HitMode>(hitMode), screen.targets);
    muiPush(&screen);

    while (screen.chosen == -1 && !screen.cancelled) {
        sharedFpsLimiter.mark();

        int keyCode = inputGetInput();
        if (keyCode == KEY_ESCAPE) {
            screen.back();
        }

        devAutotestTick();

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            screen.cancelled = true;
        }

        renderPresent();
        sharedFpsLimiter.throttle();
    }

    muiRemove(&screen);

    if (screen.chosen == -1) {
        return -1;
    }

    *location = screen.targets[screen.chosen].location;
    return 0;
}

} // namespace fallout
