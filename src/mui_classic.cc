#include "mui_classic.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "settings.h"

namespace fallout {

namespace {

    // The ends (picture pixels) go with tools/pipboy/slice_classic.py.
    constexpr MuiNinePatch evenPatch(const char* path, float end)
    {
        return { path, end, end, end, end };
    }

    constexpr MuiNinePatch kKey = evenPatch("art\\intrface\\classic_key.png", 56.0f);
    constexpr MuiNinePatch kKeyDown = evenPatch("art\\intrface\\classic_key_down.png", 56.0f);
    constexpr MuiNinePatch kKeyLit = evenPatch("art\\intrface\\classic_key_lit.png", 56.0f);
    constexpr MuiNinePatch kGlass = evenPatch("art\\intrface\\classic_glass.png", 62.0f);
    constexpr MuiNinePatch kGlassDown = evenPatch("art\\intrface\\classic_glass_down.png", 62.0f);
    constexpr MuiNinePatch kGlassLit = evenPatch("art\\intrface\\classic_glass_lit.png", 62.0f);
    constexpr MuiNinePatch kPanel = evenPatch("art\\intrface\\classic_panel.png", 90.0f);
    constexpr MuiNinePatch kScreen = evenPatch("art\\intrface\\classic_screen.png", 110.0f);
    constexpr MuiNinePatch kScreenThin = evenPatch("art\\intrface\\classic_screen_thin.png", 74.0f);
    constexpr MuiNinePatch kScreenPipes = evenPatch("art\\intrface\\classic_screen_pipes.png", 112.0f);
    constexpr MuiNinePatch kNameplate = evenPatch("art\\intrface\\classic_nameplate.png", 95.0f);
    constexpr MuiNinePatch kLabel = evenPatch("art\\intrface\\classic_label.png", 36.0f);
    constexpr MuiNinePatch kPaper = evenPatch("art\\intrface\\classic_paper.png", 100.0f);
    constexpr MuiNinePatch kTray = evenPatch("art\\intrface\\classic_tray.png", 54.0f);
    constexpr MuiNinePatch kTrayLit = evenPatch("art\\intrface\\classic_tray_lit.png", 54.0f);

    // Glass key: from its edge to the glass, picture pixels.
    constexpr float kGlassRim = 30.0f;

    constexpr MuiColor kWhole = muiRgb(0xFFFFFF);

    bool drawWhole(const char* path, const MuiRect& rect, float height, MuiColor tint = kWhole)
    {
        return muiDrawNinePatch({ path, 0.0f, 0.0f, 0.0f, 0.0f }, rect, rect.h / height, tint);
    }

    // Scan lines over the glass, [inset] from the edges of [rect].
    void drawScanLines(const MuiRect& rect, float inset, float dp)
    {
        float step = std::max(std::round(3.0f * dp), 3.0f);
        MuiRect lines = rect.inset(inset);
        for (float y = lines.y; y < lines.bottom(); y += step) {
            muiFillRect({ lines.x, y, lines.w, std::max(std::floor(dp * 0.5f), 1.0f) }, muiRgb(0x000000, 60));
        }
    }

} // namespace

bool muiIsClassic()
{
    return settings.touch.interface_style == 1;
}

bool muiClassicKey(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, MuiColor* content)
{
    bool pressed = state.pressed && !state.disabled;
    const MuiNinePatch* patch = state.lit ? &kKeyLit : (pressed ? &kKeyDown : &kKey);
    MuiColor tint = kWhole;
    if (state.disabled) {
        tint = muiRgb(0x8C8C8C);
    } else if (state.lit) {
        tint = pressed ? muiRgb(0xB8B8B8) : kWhole;
    } else if (kind == MuiKeyKind::Danger) {
        tint = muiRgb(0xFF9A84);
    } else if (kind == MuiKeyKind::Amber) {
        tint = muiRgb(0xFFE2A8);
    }
    if (!muiDrawNinePatch(*patch, rect, kMuiPatchScale * dp, tint)) {
        return false;
    }

    if (state.lit) {
        *content = muiRgb(0x1E1503);
    } else if (kind == MuiKeyKind::Danger) {
        *content = muiRgb(0xFFE2C4);
    } else {
        *content = pressed ? kMuiEngravedDim : kMuiEngraved;
    }
    if (state.disabled) {
        *content = content->withAlpha(120);
    }
    return true;
}

bool muiClassicGlassKey(const MuiRect& rect, float rim, const MuiKeyState& state)
{
    bool pressed = state.pressed && !state.disabled;
    const MuiNinePatch* patch = state.lit && !state.disabled ? &kGlassLit : (pressed ? &kGlassDown : &kGlass);
    return muiDrawNinePatch(*patch, rect, rim / kGlassRim, state.disabled ? muiRgb(0xA0A0A0) : kWhole);
}

bool muiClassicPlate(const MuiRect& rect, float dp, Uint8 alpha)
{
    return muiDrawNinePatch(kPanel, rect, kMuiPatchScale * dp, muiRgb(0xFFFFFF, alpha));
}

bool muiClassicScreen(const MuiRect& rect, float frame, float dp)
{
    if (!muiDrawNinePatch(kScreen, rect, kMuiPatchScale * frame)) {
        return false;
    }
    drawScanLines(rect, 78.0f * kMuiPatchScale * frame, dp);
    return true;
}

bool muiClassicThinScreen(const MuiRect& rect, float dp)
{
    if (!muiDrawNinePatch(kScreenThin, rect, 0.125f * dp)) {
        return false;
    }
    drawScanLines(rect, 5.5f * dp, dp);
    return true;
}

bool muiClassicPipeScreen(const MuiRect& rect, float dp)
{
    if (!muiDrawNinePatch(kScreenPipes, rect, 0.145f * dp)) {
        return false;
    }
    drawScanLines(rect, 6.0f * dp, dp);
    return true;
}

bool muiClassicNameplate(const MuiRect& rect, float dp)
{
    return muiDrawNinePatch(kNameplate, rect, kMuiPatchScale * dp);
}

bool muiClassicLabel(const MuiRect& rect, float dp)
{
    return muiDrawNinePatch(kLabel, rect, kMuiPatchScale * dp);
}

bool muiClassicTab(const MuiRect& rect, const MuiKeyState& state, MuiColor* content)
{
    // The sides slant along the whole height, so it stretches as one piece.
    constexpr float kHeight = 72.0f;
    MuiNinePatch patch = { state.lit ? "art\\intrface\\classic_tab_lit.png" : "art\\intrface\\classic_tab.png", 60.0f, 0.0f, 60.0f, 0.0f };
    if (!muiDrawNinePatch(patch, rect, rect.h / kHeight, state.pressed ? muiRgb(0xB8B8B8) : kWhole)) {
        return false;
    }
    *content = state.lit ? muiRgb(0x1E1503) : kMuiEngraved;
    return true;
}

bool muiClassicPaper(const MuiRect& rect, float dp)
{
    return muiDrawNinePatch(kPaper, rect, 0.16f * dp);
}

bool muiClassicConnector(const MuiRect& rect)
{
    return drawWhole("art\\intrface\\classic_connector.png", rect, 115.0f);
}

bool muiClassicTube(const MuiRect& rect, float dp, float ratio)
{
    constexpr float kEnd = 131.0f;
    constexpr float kHeight = 169.0f;
    float scale = rect.h / kHeight;
    if (!muiDrawNinePatch({ "art\\intrface\\classic_tube.png", kEnd, 0.0f, kEnd, 0.0f }, rect, scale)) {
        return false;
    }
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    MuiRect glass = { rect.x + kEnd * scale, rect.y, rect.w - kEnd * scale * 2.0f, rect.h };
    if (ratio > 0.0f && glass.w > 0.0f) {
        drawWhole("art\\intrface\\classic_tube_lit.png", { glass.x, glass.y, std::max(glass.w * ratio, dp), glass.h }, kHeight);
    }
    return true;
}

bool muiClassicTray(const MuiRect& rect, float dp, bool lit)
{
    return muiDrawNinePatch(lit ? kTrayLit : kTray, rect, 0.16f * dp);
}

bool muiClassicDisk(const MuiRect& rect, MuiRect* paper)
{
    MuiRect disk = muiFitRect(rect, 249.0f, 256.0f);
    *paper = { disk.x + disk.w * 0.13f, disk.y + disk.h * 0.45f, disk.w * 0.74f, disk.h * 0.46f };
    return drawWhole("art\\intrface\\classic_disk.png", disk, 256.0f);
}

bool muiClassicSpeaker(const MuiRect& rect)
{
    return drawWhole("art\\intrface\\classic_speaker.png", muiFitRect(rect, 1.0f, 1.0f), 280.0f);
}

bool muiClassicSwitch(const MuiRect& rect, float dp, bool on, bool pressed)
{
    constexpr float kWidth = 282.0f;
    constexpr float kHeight = 164.0f;
    float height = std::min({ rect.h, 30.0f * dp, std::min(rect.w, 52.0f * dp) * kHeight / kWidth });
    float width = height * kWidth / kHeight;
    MuiRect lever = { rect.right() - width, rect.centerY() - height / 2.0f, width, height };
    return drawWhole(on ? "art\\intrface\\classic_switch_on.png" : "art\\intrface\\classic_switch_off.png", lever, kHeight, pressed ? muiRgb(0xC8C8C8) : kWhole);
}

bool muiClassicSlider(const MuiRect& rect, float dp, float ratio, bool pressed)
{
    // As `muiDrawSlider`: the slot's ends in the picture are the ends of
    // [rect].
    constexpr float kSlot = 60.0f;
    constexpr float kHeight = 138.0f;
    float plate = std::min(rect.h, 26.0f * dp);
    float scale = plate / kHeight;
    MuiRect groove = { rect.x - kSlot * scale, rect.centerY() - plate / 2.0f, rect.w + kSlot * scale * 2.0f, plate };
    if (!muiDrawNinePatch({ "art\\intrface\\classic_slider_groove.png", 90.0f, 0.0f, 90.0f, 0.0f }, groove, scale)) {
        return false;
    }
    float middle = rect.x + rect.w * ratio;
    if (ratio > 0.0f) {
        float light = 11.0f * scale;
        muiFillRoundRectVertical({ rect.x, rect.centerY() - light / 2.0f, middle - rect.x, light }, light / 2.0f, muiRgb(0x7CF06A), muiRgb(0x2F9A35));
    }
    float height = plate * 0.66f;
    float width = height * 151.0f / 69.0f;
    drawWhole("art\\intrface\\classic_slider_knob.png", { middle - width / 2.0f, rect.centerY() - height / 2.0f, width, height }, 69.0f, pressed ? muiRgb(0xFFE0A0) : kWhole);
    return true;
}

const char* muiClassicPart(const char* path, MuiColor* tint)
{
    static const char* kParts[][2] = {
        { "art\\intrface\\pip_push.png", "art\\intrface\\classic_push.png" },
        { "art\\intrface\\pip_push_down.png", "art\\intrface\\classic_push_down.png" },
        { "art\\intrface\\pip_lamp_off.png", "art\\intrface\\classic_lamp_off.png" },
        { "art\\intrface\\pip_lamp_green.png", "art\\intrface\\classic_lamp_green.png" },
        { "art\\intrface\\pip_lamp_amber.png", "art\\intrface\\classic_lamp_amber.png" },
        { "art\\intrface\\pip_lamp_red.png", "art\\intrface\\classic_lamp_red.png" },
        { "art\\intrface\\pip_gauge.png", "art\\intrface\\classic_gauge.png" },
        { "art\\intrface\\pip_gauge_small.png", "art\\intrface\\classic_gauge_small.png" },
        { "art\\intrface\\pip_needle.png", "art\\intrface\\classic_needle.png" },
        { "art\\intrface\\pip_knob.png", "art\\intrface\\classic_knob.png" },
        { "art\\intrface\\pip_counter_left.png", "art\\intrface\\classic_counter_left.png" },
        { "art\\intrface\\pip_counter_right.png", "art\\intrface\\classic_counter_right.png" },
        { "art\\intrface\\pip_counter_drum.png", "art\\intrface\\classic_counter_drum.png" },
        { "art\\intrface\\pip_counter_gap.png", "art\\intrface\\classic_counter_gap.png" },
    };
    for (const auto& part : kParts) {
        if (strcmp(path, part[0]) == 0) {
            return part[1];
        }
    }
    *tint = { static_cast<Uint8>(tint->r * 200 / 255), static_cast<Uint8>(tint->g * 184 / 255), static_cast<Uint8>(tint->b * 140 / 255), tint->a };
    return path;
}

} // namespace fallout
