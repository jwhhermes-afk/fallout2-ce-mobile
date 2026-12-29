#include "mui_metal.h"

#include "mui.h"
#include "mui_classic.h"
#include "mui_drums.h"
#include "mui_nine_patch.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace fallout {

namespace {

    constexpr int kGrainSize = 256;

    float hashNoise(int x, int y, int period, unsigned int seed)
    {
        unsigned int value = static_cast<unsigned int>(((x % period) + period) % period) * 374761393u
            + static_cast<unsigned int>(((y % period) + period) % period) * 668265263u + seed * 2246822519u;
        value = (value ^ (value >> 13)) * 1274126177u;
        return static_cast<float>((value ^ (value >> 16)) & 0xFFFF) / 65535.0f;
    }

    // Smooth noise repeating over the grain, [cells] across it.
    float smoothNoise(int x, int y, int cells, unsigned int seed)
    {
        float fx = static_cast<float>(x) * cells / kGrainSize;
        float fy = static_cast<float>(y) * cells / kGrainSize;
        int ix = static_cast<int>(fx);
        int iy = static_cast<int>(fy);
        float tx = fx - ix;
        float ty = fy - iy;
        tx = tx * tx * (3.0f - 2.0f * tx);
        ty = ty * ty * (3.0f - 2.0f * ty);
        float top = hashNoise(ix, iy, cells, seed) * (1.0f - tx) + hashNoise(ix + 1, iy, cells, seed) * tx;
        float bottom = hashNoise(ix, iy + 1, cells, seed) * (1.0f - tx) + hashNoise(ix + 1, iy + 1, cells, seed) * tx;
        return top * (1.0f - ty) + bottom * ty;
    }

    // Wear over the metal: rust spots with chipped edges, stains, scratches.
    const std::vector<unsigned char>& grainPixels()
    {
        static std::vector<unsigned char> pixels;
        if (!pixels.empty()) {
            return pixels;
        }

        pixels.resize(kGrainSize * kGrainSize * 4);
        for (int y = 0; y < kGrainSize; y++) {
            for (int x = 0; x < kGrainSize; x++) {
                float patches = smoothNoise(x, y, 5, 1) * 0.55f + smoothNoise(x, y, 14, 2) * 0.3f + smoothNoise(x, y, 48, 3) * 0.15f;
                float stains = smoothNoise(x, y, 8, 4) * 0.6f + smoothNoise(x, y, 32, 5) * 0.4f;
                float speck = hashNoise(x, y, kGrainSize, 6);

                unsigned char* pixel = &pixels[(y * kGrainSize + x) * 4];
                if (patches > 0.665f) {
                    // Rust, darker towards the middle.
                    float depth = std::min((patches - 0.665f) * 9.0f, 1.0f);
                    pixel[0] = static_cast<unsigned char>(112 - depth * 34 + speck * 16);
                    pixel[1] = static_cast<unsigned char>(62 - depth * 22 + speck * 10);
                    pixel[2] = static_cast<unsigned char>(36 - depth * 14 + speck * 6);
                    pixel[3] = static_cast<unsigned char>(90 + depth * 90);
                } else if (patches > 0.652f) {
                    // Bare metal at the chip's edge.
                    pixel[0] = 176;
                    pixel[1] = 168;
                    pixel[2] = 140;
                    pixel[3] = 60;
                } else if (stains > 0.5f) {
                    pixel[0] = pixel[1] = pixel[2] = 0;
                    pixel[3] = static_cast<unsigned char>(std::min((stains - 0.5f) * 150.0f, 40.0f) + speck * 14.0f);
                } else {
                    pixel[0] = pixel[1] = 255;
                    pixel[2] = 220;
                    pixel[3] = static_cast<unsigned char>(std::min((0.5f - stains) * 50.0f, 14.0f) + speck * 9.0f);
                }
            }
        }

        // Scratches: short thin light lines.
        for (int index = 0; index < 26; index++) {
            float x = hashNoise(index, 1, 997, 7) * kGrainSize;
            float y = hashNoise(index, 2, 997, 7) * kGrainSize;
            float angle = hashNoise(index, 3, 997, 7) * 3.14159265f;
            int length = 5 + static_cast<int>(hashNoise(index, 4, 997, 7) * 22.0f);
            for (int step = 0; step < length; step++) {
                int px = (static_cast<int>(x + std::cos(angle) * step) + kGrainSize) % kGrainSize;
                int py = (static_cast<int>(y + std::sin(angle) * step) + kGrainSize) % kGrainSize;
                unsigned char* pixel = &pixels[(py * kGrainSize + px) * 4];
                pixel[0] = 206;
                pixel[1] = 200;
                pixel[2] = 172;
                pixel[3] = 46;
            }
        }
        return pixels;
    }

    void drawGrain(const MuiRect& rect, float dp, Uint8 alpha)
    {
        SDL_Texture* texture = muiRgbaTexture("metal.grain", grainPixels().data(), kGrainSize, kGrainSize, 1);
        if (texture == nullptr || rect.w <= 0.0f || rect.h <= 0.0f) {
            return;
        }

        // The grain stays with the place on the screen, so neighbours differ.
        SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
        float scale = std::max(dp * 0.75f, 1.0f);
        float tile = kGrainSize * scale;
        muiPushClip(rect);
        for (float y = std::floor(rect.y / tile) * tile; y < rect.bottom(); y += tile) {
            for (float x = std::floor(rect.x / tile) * tile; x < rect.right(); x += tile) {
                muiDrawTexture(texture, { x, y, tile, tile }, { 255, 255, 255, alpha });
            }
        }
        muiPopClip();
    }

    MuiColor scaled(MuiColor color, float factor)
    {
        auto channel = [factor](Uint8 value) {
            return static_cast<Uint8>(std::clamp(value * factor, 0.0f, 255.0f));
        };
        return { channel(color.r), channel(color.g), channel(color.b), color.a };
    }

    void drawScrew(float x, float y, float radius, float angle, Uint8 alpha)
    {
        muiFillCircle(x, y + radius * 0.15f, radius * 1.25f, muiRgb(0x15140F, alpha));
        muiFillCircle(x, y, radius, muiRgb(0x9A957F, alpha));
        muiFillCircle(x + radius * 0.12f, y + radius * 0.16f, radius * 0.84f, muiRgb(0x66624F, alpha));
        float dx = std::cos(angle) * radius * 0.72f;
        float dy = std::sin(angle) * radius * 0.72f;
        muiDrawLine(x - dx, y - dy, x + dx, y + dy, std::max(radius * 0.32f, 1.0f), muiRgb(0x1D1B14, alpha));
    }

} // namespace

// The drawn picture of the key; false - there's none.
static bool drawKeyPicture(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, bool pressed)
{
    // Pictures there are none of are the closest one, darker.
    MuiColor whole = muiRgb(0xFFFFFF);
    MuiColor darker = muiRgb(0xB4B4B4);
    // A lamp that is off.
    MuiColor dead = muiRgb(0x787878);
    // Its light, transparent - none.
    MuiColor glow = muiRgb(0xFFFFFF, 0);
    const MuiNinePatch* patch = &kMuiKeyCream;
    MuiColor tint = whole;
    if (state.lit) {
        patch = &kMuiKeyCreamLit;
        tint = state.disabled ? dead : (pressed ? darker : whole);
        glow = muiRgb(0xE4FFD6, 110);
    } else if (kind == MuiKeyKind::Cream) {
        patch = state.disabled ? &kMuiKeyCreamOff : (pressed ? &kMuiKeyCreamDown : &kMuiKeyCream);
    } else if (kind == MuiKeyKind::Dark) {
        patch = pressed ? &kMuiKeyDarkDown : &kMuiKeyDark;
        tint = state.disabled ? darker : whole;
    } else {
        patch = kind == MuiKeyKind::Amber ? &kMuiKeyDarkAmber : &kMuiKeyDarkRed;
        tint = state.disabled ? dead : (pressed ? darker : whole);
        glow = kind == MuiKeyKind::Amber ? muiRgb(0xFFE488, 120) : muiRgb(0xFF5A40, 90);
    }
    if (!muiDrawNinePatch(*patch, rect, kMuiPatchScale * dp, tint)) {
        return false;
    }
    if (glow.a != 0 && !state.disabled) {
        muiDrawNinePatch(kMuiKeyGlow, rect.inset(4.0f * dp), 1.0f, pressed ? glow.withAlpha(glow.a / 2) : glow);
    }
    return true;
}

MuiColor muiDrawKey(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, float* offset)
{
    bool pressed = state.pressed && !state.disabled;
    float down = pressed ? 1.2f * dp : 0.0f;
    if (offset != nullptr) {
        *offset = down;
    }

    // What stands on the key.
    MuiColor content;
    if (muiIsClassic() && muiClassicKey(rect, dp, kind, state, &content)) {
        return content;
    }
    if (state.lit) {
        content = muiRgb(0x06210B);
    } else if (kind == MuiKeyKind::Cream) {
        content = muiRgb(0x1B1810);
    } else {
        content = kind == MuiKeyKind::Amber ? muiRgb(0x1E0F02) : (kind == MuiKeyKind::Danger ? muiRgb(0xFFF0DC) : muiRgb(0xE2DABA));
        if (pressed && kind != MuiKeyKind::Amber) {
            content = scaled(content, 0.8f);
        }
    }
    if (state.disabled) {
        content = content.withAlpha(120);
    }

    if (drawKeyPicture(rect, dp, kind, state, pressed)) {
        return content;
    }

    float radius = std::min(4.0f * dp, std::min(rect.w, rect.h) * 0.18f);
    float socket = std::clamp(std::min(rect.w, rect.h) * 0.06f, 1.5f * dp, 3.0f * dp);

    if (state.lit) {
        // Light falling on the metal around.
        for (int step = 3; step >= 1; step--) {
            muiFillRoundRect(rect.inset(-step * 1.6f * dp), radius + step * 1.6f * dp, muiRgb(0x5CFF6E, 26));
        }
    }

    // Socket: dark, its lower edge catching the light.
    muiFillRoundRect({ rect.x, rect.y + dp, rect.w, rect.h }, radius + dp, muiRgb(0x8C876F, 110));
    muiFillRoundRect(rect, radius + dp, muiRgb(0x12110C));

    MuiColor top;
    MuiColor bottom;
    if (state.lit) {
        top = muiRgb(0x8DF598);
        bottom = muiRgb(0x4CC45C);
    } else if (kind == MuiKeyKind::Cream) {
        top = muiRgb(0xCFC7AA);
        bottom = muiRgb(0x958D73);
    } else {
        top = muiRgb(0x5E584A);
        bottom = muiRgb(0x38342B);
    }

    float factor = state.disabled ? 0.62f : (pressed ? 0.8f : 1.0f);
    top = scaled(top, factor);
    bottom = scaled(bottom, factor);
    if (pressed) {
        std::swap(top, bottom);
    }

    MuiRect face = rect.inset(socket);
    face.y += down;
    face.h -= down;

    // Bevel: lit above, dark below; the other way when pushed in.
    float edge = std::max(1.4f * dp, 1.0f);
    muiFillRoundRectVertical(face, radius, scaled(top, pressed ? 0.55f : 1.3f), scaled(bottom, pressed ? 1.15f : 0.5f));
    MuiRect plate = face.inset(edge);
    muiFillRoundRectVertical(plate, std::max(radius - edge, 0.0f), top, bottom);
    drawGrain(plate.inset(dp), dp, state.lit ? 60 : (kind == MuiKeyKind::Cream ? 105 : 150));

    if (kind == MuiKeyKind::Amber || kind == MuiKeyKind::Danger) {
        muiStrokeRoundRect(face, radius, edge, content.withAlpha(state.disabled ? 90 : 190));
    }

    return content;
}

MuiRect muiDrawKeyButton(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state)
{
    // Where the label still has twice the button's room.
    if (!muiIsClassic() || kind != MuiKeyKind::Amber || state.lit || rect.w < rect.h * 2.6f) {
        return rect;
    }

    float radius = std::min(rect.h * 0.3f, 13.0f * dp);
    bool pressed = state.pressed && !state.disabled;
    float x = rect.x + 7.0f * dp + radius;
    muiDrawPushButton(x, rect.centerY(), radius, dp, pressed);
    if (state.disabled) {
        muiFillCircle(x, rect.centerY(), radius, muiRgb(0x000000, 110));
    }
    // The label keeps the usual 10 dp from the key's right end.
    float left = x + radius - 5.0f * dp;
    return { left, rect.y, rect.right() - left, rect.h };
}

MuiColor muiDrawTab(const MuiRect& rect, float dp, MuiKeyKind kind, const MuiKeyState& state, float* offset)
{
    MuiColor content;
    if (muiIsClassic() && muiClassicTab(rect, state, &content)) {
        if (offset != nullptr) {
            *offset = state.pressed ? dp : 0.0f;
        }
        return content;
    }
    return muiDrawKey(rect, dp, kind, state, offset);
}

void muiDrawPlate(const MuiRect& rect, float dp, bool screws, Uint8 alpha)
{
    if (muiIsClassic() && muiClassicPlate(rect, dp, alpha)) {
        return;
    }
    // The picture has its screws.
    if (screws && muiDrawNinePatch(kMuiPanel, rect, kMuiPatchScale * dp, muiRgb(0xFFFFFF, alpha))) {
        return;
    }

    float radius = 7.0f * dp;
    float edge = std::max(1.5f * dp, 1.0f);
    muiFillRoundRect(rect, radius, muiRgb(0x0E0D09, alpha));
    MuiRect outer = rect.inset(std::max(dp, 1.0f));
    muiFillRoundRectVertical(outer, radius - dp, muiRgb(0x9C967C, alpha), muiRgb(0x26231A, alpha));
    MuiRect body = outer.inset(edge);
    muiFillRoundRectVertical(body, std::max(radius - dp - edge, 0.0f), muiRgb(0x686350, alpha), muiRgb(0x4A4638, alpha));
    drawGrain(body.inset(dp), dp, static_cast<Uint8>(alpha * 0.9f));

    if (screws && rect.w >= 60.0f * dp && rect.h >= 60.0f * dp) {
        float size = 2.6f * dp;
        float margin = 6.5f * dp;
        drawScrew(rect.x + margin, rect.y + margin, size, 0.7f, alpha);
        drawScrew(rect.right() - margin, rect.y + margin, size, 2.2f, alpha);
        drawScrew(rect.x + margin, rect.bottom() - margin, size, 1.9f, alpha);
        drawScrew(rect.right() - margin, rect.bottom() - margin, size, 0.3f, alpha);
    }
}

void muiDrawGlass(const MuiRect& rect, float dp, float radius, bool lit, Uint8 alpha)
{
    if (muiIsClassic()) {
        if (!lit && muiClassicWindow(rect, dp, alpha)) {
            return;
        }
        // A square hollow, its brass edge lighter below, nearly black inside.
        float edge = std::max(std::round(2.0f * dp), 1.0f);
        MuiRect glass = rect.inset(edge);
        muiFillRect(rect, muiRgb(0x120E07, alpha));
        muiFillRect({ rect.x, glass.bottom(), rect.w, edge }, muiRgb(0x9A7440, alpha));
        muiFillRect({ glass.right(), rect.y + edge, edge, rect.h - edge }, muiRgb(0x5E4626, alpha));
        muiFillRect({ rect.x, rect.y, edge * 0.5f, rect.h }, muiRgb(0x6B5230, alpha));
        muiFillRect(glass, lit ? muiRgb(0x0C3406, alpha) : muiRgb(0x040C00, alpha));
        if (lit) {
            muiStrokeRoundRect(glass, 0.0f, std::max(dp, 1.0f), muiRgb(0x3CC810, alpha));
        }
        return;
    }

    // Rim: dark above, light below, as a hollow.
    float rim = std::max(1.5f * dp, 1.0f);
    muiFillRoundRectVertical(rect, radius, muiRgb(0x14130D, alpha), muiIsClassic() ? muiRgb(0x6B6248, alpha) : muiRgb(0x8C876F, alpha));
    MuiRect glass = rect.inset(rim);
    float inner = std::max(radius - rim, 0.0f);
    muiFillRoundRect(glass, inner, muiRgb(0x030A05, alpha));
    muiFillRoundRectVertical(glass.inset(dp), std::max(inner - dp, 0.0f),
        lit ? muiRgb(0x12401F, alpha) : muiRgb(0x07160C, alpha),
        lit ? muiRgb(0x0C2C15, alpha) : muiRgb(0x0B2112, alpha));

    // Scan lines, far enough apart not to shimmer.
    float step = std::max(std::round(3.0f * dp), 3.0f);
    MuiRect lines = glass.inset(std::max(inner * 0.4f, 2.0f * dp), 2.0f * dp);
    for (float y = lines.y; y < lines.bottom(); y += step) {
        muiFillRect({ lines.x, y, lines.w, std::max(std::floor(dp * 0.5f), 1.0f) }, muiRgb(0x000000, 46));
    }

    if (lit) {
        muiStrokeRoundRect(glass, inner, rim, muiRgb(0x5CE070, alpha));
    }
}

// Dark key with a glass [rim] from its edges.
static void drawKeyWithGlass(const MuiRect& rect, float dp, const MuiKeyState& state, float rim, float* offset)
{
    MuiKeyState key;
    key.pressed = state.pressed;
    key.disabled = state.disabled;
    float down;
    if (muiIsClassic() && muiClassicGlassKey(rect, rim, state)) {
        if (offset != nullptr) {
            *offset = state.pressed && !state.disabled ? 1.2f * dp : 0.0f;
        }
        return;
    }
    muiDrawKey(rect, dp, MuiKeyKind::Dark, key, &down);
    if (offset != nullptr) {
        *offset = down;
    }

    MuiRect glass = rect.inset(rim);
    glass.y += down;
    glass.h -= down;
    muiDrawGlass(glass, dp, 5.0f * dp, state.lit && !state.disabled);
}

void muiDrawGlassKey(const MuiRect& rect, float dp, const MuiKeyState& state, float* offset)
{
    drawKeyWithGlass(rect, dp, state, std::min(4.5f * dp, std::min(rect.w, rect.h) * 0.12f), offset);
}

void muiDrawTextKey(const MuiRect& rect, float dp, const MuiKeyState& state, float* offset)
{
    drawKeyWithGlass(rect, dp, state, 2.8f * dp, offset);
}

void muiDrawRoundGlassKey(float x, float y, float radius, float dp, bool lit, Uint8 alpha)
{
    // Side of the pictures.
    constexpr float kPictureSize = 384.0f;

    // Without ends the whole picture stretches.
    MuiNinePatch picture = { lit ? "art\\intrface\\pip_round_lit.png" : "art\\intrface\\pip_round.png", 0.0f, 0.0f, 0.0f, 0.0f };
    MuiRect rect = { x - radius, y - radius, radius * 2.0f, radius * 2.0f };
    if (muiDrawNinePatch(picture, rect, rect.w / kPictureSize, muiRgb(0xFFFFFF, alpha))) {
        return;
    }

    auto disc = [&](float size, MuiColor top, MuiColor bottom) {
        muiFillRoundRectVertical({ x - size, y - size, size * 2.0f, size * 2.0f }, size, top, bottom);
    };
    float edge = std::max(1.2f * dp, 1.0f);
    float glass = radius - std::max(radius * 0.17f, 3.0f * dp);
    // Dark outline, the ring's bevel and body, the hollow around the glass.
    disc(radius, muiRgb(0x12110C, alpha), muiRgb(0x12110C, alpha));
    disc(radius - edge, muiRgb(0x9C967C, alpha), muiRgb(0x26231A, alpha));
    disc(radius - edge * 2.0f, muiRgb(0x5E584A, alpha), muiRgb(0x38342B, alpha));
    disc(glass + edge, muiRgb(0x14130D, alpha), muiRgb(0x8C876F, alpha));
    disc(glass, lit ? muiRgb(0x12401F, alpha) : muiRgb(0x07160C, alpha), lit ? muiRgb(0x0C2C15, alpha) : muiRgb(0x0B2112, alpha));
    if (lit) {
        muiStrokeCircle(x, y, glass, std::max(1.5f * dp, 1.0f), muiRgb(0x5CE070, alpha));
    }
}

// PNG of the icon, nullptr - there's none.
static const char* iconPicturePath(MuiIcon icon)
{
    switch (icon) {
    case MuiIcon::Menu:
        return "art\\intrface\\pip_icon_menu.png";
    case MuiIcon::QuickSave:
        return "art\\intrface\\pip_icon_save.png";
    case MuiIcon::QuickLoad:
        return "art\\intrface\\pip_icon_load.png";
    case MuiIcon::Inventory:
        return "art\\intrface\\pip_icon_inventory.png";
    case MuiIcon::Character:
        return "art\\intrface\\pip_icon_character.png";
    case MuiIcon::Pipboy:
        return "art\\intrface\\pip_icon_pipboy.png";
    case MuiIcon::Map:
        return "art\\intrface\\pip_icon_map.png";
    case MuiIcon::Skills:
        return "art\\intrface\\pip_icon_skills.png";
    case MuiIcon::Highlight:
        return "art\\intrface\\pip_icon_highlight.png";
    case MuiIcon::Sneak:
        return "art\\intrface\\pip_icon_sneak.png";
    case MuiIcon::Log:
        return "art\\intrface\\pip_icon_log.png";
    case MuiIcon::Aim:
        return "art\\intrface\\pip_icon_aim.png";
    case MuiIcon::ActionPoints:
        return "art\\intrface\\pip_icon_action_points.png";
    case MuiIcon::HitPoints:
        return "art\\intrface\\pip_icon_hit_points.png";
    case MuiIcon::Fist:
        return "art\\intrface\\pip_icon_fist.png";
    case MuiIcon::Kick:
        return "art\\intrface\\pip_icon_kick.png";
    case MuiIcon::FilterAll:
        return "art\\intrface\\pip_icon_all.png";
    case MuiIcon::FilterWeapons:
        return "art\\intrface\\pip_icon_weapons.png";
    case MuiIcon::FilterWeaponsAndAmmo:
        return "art\\intrface\\pip_icon_weapons_ammo.png";
    case MuiIcon::FilterArmor:
        return "art\\intrface\\pip_icon_armor.png";
    case MuiIcon::Doctor:
        return "art\\intrface\\pip_icon_medkit.png";
    case MuiIcon::FilterAmmo:
        return "art\\intrface\\pip_icon_ammo.png";
    case MuiIcon::FilterMisc:
        return "art\\intrface\\pip_icon_misc.png";
    case MuiIcon::Back:
        return "art\\intrface\\pip_icon_back.png";
    case MuiIcon::Use:
        return "art\\intrface\\pip_icon_hand.png";
    case MuiIcon::Weight:
        return "art\\intrface\\pip_icon_weight.png";
    case MuiIcon::Talk:
        return "art\\intrface\\pip_icon_talk.png";
    case MuiIcon::Barter:
        return "art\\intrface\\pip_icon_barter.png";
    case MuiIcon::Review:
        return "art\\intrface\\pip_icon_review.png";
    case MuiIcon::PartyOrders:
        return "art\\intrface\\pip_icon_party.png";
    case MuiIcon::Burst:
        return "art\\intrface\\pip_icon_burst.png";
    case MuiIcon::Spread:
        return "art\\intrface\\pip_icon_distance.png";
    case MuiIcon::Target:
        return "art\\intrface\\pip_icon_target.png";
    case MuiIcon::Stimpak:
        return "art\\intrface\\pip_icon_stimpak.png";
    case MuiIcon::Lockpick:
        return "art\\intrface\\pip_icon_lockpick.png";
    case MuiIcon::Steal:
        return "art\\intrface\\pip_icon_steal.png";
    case MuiIcon::Traps:
        return "art\\intrface\\pip_icon_traps.png";
    case MuiIcon::Science:
        return "art\\intrface\\pip_icon_science.png";
    case MuiIcon::Repair:
        return "art\\intrface\\pip_icon_repair.png";
    case MuiIcon::Holster:
        return "art\\intrface\\pip_icon_holster.png";
    case MuiIcon::Regroup:
        return "art\\intrface\\pip_icon_regroup.png";
    case MuiIcon::AutoLoot:
        return "art\\intrface\\pip_icon_auto_loot.png";
    case MuiIcon::Reload:
        return "art\\intrface\\pip_icon_reload.png";
    case MuiIcon::Look:
        return "art\\intrface\\pip_icon_look.png";
    case MuiIcon::Rotate:
        return "art\\intrface\\pip_icon_rotate.png";
    case MuiIcon::Drop:
        return "art\\intrface\\pip_icon_drop.png";
    case MuiIcon::Unload:
        return "art\\intrface\\pip_icon_unload.png";
    case MuiIcon::Push:
        return "art\\intrface\\pip_icon_push.png";
    case MuiIcon::TacticalView:
        return "art\\intrface\\pip_icon_tactical_view.png";
    case MuiIcon::EndTurn:
        return "art\\intrface\\pip_icon_end_turn.png";
    case MuiIcon::EndCombat:
        return "art\\intrface\\pip_icon_end_combat.png";
    default:
        return nullptr;
    }
}

bool muiHasIconPicture(MuiIcon icon)
{
    return iconPicturePath(icon) != nullptr;
}

bool muiDrawIconPainted(MuiIcon icon, float x, float y, float size, MuiColor tint)
{
    const char* path = iconPicturePath(icon);
    if (path == nullptr) {
        return false;
    }
    std::string painted = std::string("*") + path;
    return muiDrawNinePatch({ painted.c_str(), 0.0f, 0.0f, 0.0f, 0.0f }, { x - size / 2.0f, y - size / 2.0f, size, size }, size / 256.0f, tint);
}

bool muiDrawIconPicture(MuiIcon icon, float x, float y, float size, Uint8 alpha)
{
    // Side of the pictures.
    constexpr float kPictureSize = 256.0f;

    const char* path = iconPicturePath(icon);
    if (path == nullptr) {
        return false;
    }

    // Without ends the whole picture stretches.
    MuiNinePatch picture = { path, 0.0f, 0.0f, 0.0f, 0.0f };
    return muiDrawNinePatch(picture, { x - size / 2.0f, y - size / 2.0f, size, size }, size / kPictureSize, muiRgb(0xFFFFFF, alpha));
}

// [frame] - dp of the frame, thinner than [dp] around small screens.
static bool drawScreenPicture(const MuiRect& rect, float frame, float dp)
{
    if (muiIsClassic() && muiClassicScreen(rect, frame, dp)) {
        return true;
    }
    if (!muiDrawNinePatch(kMuiScreen, rect, kMuiPatchScale * frame)) {
        return false;
    }

    float scale = muiNineScale(rect.w, rect.h, kMuiScreen.left, kMuiScreen.top, kMuiScreen.right, kMuiScreen.bottom, kMuiPatchScale * frame);
    MuiRect glass = rect.inset(kMuiScreenGlass * scale);
    // Scan lines aren't in the picture: stretched, they'd differ in width.
    float step = std::max(std::round(3.0f * dp), 3.0f);
    MuiRect lines = glass.inset(20.0f * scale);
    for (float y = lines.y; y < lines.bottom(); y += step) {
        muiFillRect({ lines.x, y, lines.w, std::max(std::floor(dp * 0.5f), 1.0f) }, muiRgb(0x000000, 46));
    }
    muiDrawNinePatch(kMuiScreenGlow, glass, 1.0f);
    return true;
}

void muiDrawScreen(const MuiRect& rect, float dp)
{
    if (drawScreenPicture(rect, dp, dp)) {
        return;
    }
    muiDrawPlate(rect, dp, false);
    muiDrawGlass(rect.inset(8.0f * dp), dp, 7.0f * dp);
}

void muiDrawThinScreen(const MuiRect& rect, float dp)
{
    MuiRect outer = rect.inset(-3.0f * dp);
    if (muiIsClassic() && muiClassicThinScreen(outer, dp)) {
        return;
    }
    if (!drawScreenPicture(outer, 0.5f * dp, dp)) {
        muiDrawScreen(outer, 0.5f * dp);
    }
}

void muiDrawPipeScreen(const MuiRect& rect, float dp)
{
    if (!muiIsClassic() || !muiClassicPipeScreen(rect.inset(-4.5f * dp), dp)) {
        muiDrawThinScreen(rect, dp);
    }
}

void muiDrawNameplate(const MuiRect& rect, float dp, MuiColor* text, MuiColor* dim)
{
    if (muiIsClassic() && muiClassicNameplate(rect, dp)) {
        *text = kMuiEngraved;
        if (dim != nullptr) {
            *dim = kMuiEngravedDim;
        }
        return;
    }
    bool plate = muiDrawNinePatch(kMuiPlate, rect, kMuiPatchScale * dp);
    if (!plate) {
        // Green on glass.
        muiDrawGlass(rect, dp, 5.0f * dp);
    }
    *text = plate ? muiRgb(0xF4EBCB) : muiTheme().accent;
    if (dim != nullptr) {
        *dim = plate ? muiRgb(0xD8CFB0) : muiTheme().textDim;
    }
}

// The whole picture stretched over [rect]; [height] is the picture's, picks
// how detailed it is drawn.
static bool drawPart(const char* path, const MuiRect& rect, float height)
{
    MuiColor tint = muiRgb(0xFFFFFF);
    if (muiIsClassic()) {
        path = muiClassicPart(path, &tint);
    }
    return muiDrawNinePatch({ path, 0.0f, 0.0f, 0.0f, 0.0f }, rect, rect.h / height, tint);
}

void muiDrawPushButton(float x, float y, float radius, float dp, bool pressed)
{
    MuiRect rect = { x - radius, y - radius, radius * 2.0f, radius * 2.0f };
    if (drawPart(pressed ? "art\\intrface\\pip_push_down.png" : "art\\intrface\\pip_push.png", rect, 192.0f)) {
        return;
    }

    muiFillCircle(x, y, radius, muiRgb(0x12110C));
    muiFillCircle(x, y, radius - dp, muiRgb(0x5E584A));
    muiFillCircle(x, y, radius * 0.72f, muiRgb(0x12110C));
    muiFillCircle(x, y, radius * (pressed ? 0.58f : 0.64f), pressed ? muiRgb(0x8A1E16) : muiRgb(0xB8302A));
}

// Counter in the picture's pixels: its height, where the window's end with
// the first drum is cut off, from one drum to the next, and the first drum's
// middle. A dot takes `kCounterDot` heights more.
struct CounterShape {
    float height;
    float end;
    float step;
    float drum;
};
constexpr CounterShape kModernCounter = { 306.0f, 213.25f, 132.5f, 147.0f };
constexpr CounterShape kClassicCounter = { 322.0f, 203.0f, 190.0f, 112.0f };
constexpr float kCounterDot = 0.1f;

static const CounterShape& counterShape()
{
    return muiIsClassic() ? kClassicCounter : kModernCounter;
}

static bool isCounterDot(char32_t character)
{
    return !muiIsDrumDigit(character);
}

float muiCounterWidth(const std::u32string& text, float height)
{
    int dots = static_cast<int>(std::count_if(text.begin(), text.end(), isCounterDot));
    int drums = std::max(static_cast<int>(text.size()) - dots, 2);
    const CounterShape& shape = counterShape();
    return std::round(height * ((shape.end * 2.0f + shape.step * (drums - 2)) / shape.height + kCounterDot * dots));
}

// Drums of the counters on the screen, moved to this frame.
static const MuiDrums& counterDrums(const char* id, const std::u32string& text)
{
    struct Counter {
        MuiDrums drums;
        unsigned int frame = 0;
        unsigned int time = 0;
    };
    static std::map<std::string, Counter> counters;

    Counter& counter = counters[id];
    unsigned int frame = muiFrameNumber();
    unsigned int now = SDL_GetTicks();
    if (counter.frame == 0 || frame - counter.frame > 1 || muiReduceMotion()) {
        counter.drums.set(text);
    } else if (frame != counter.frame) {
        counter.drums.update(text, (now - counter.time) / 1000.0f);
    }
    counter.frame = frame;
    counter.time = now;
    return counter.drums;
}

// Drum [position] between two digits, in the drum's [face].
static void drawTurningDigit(const MuiRect& face, float textY, float size, float position, MuiColor ink)
{
    int digit = static_cast<int>(position) % 10;
    float turn = position - std::floor(position);
    std::u32string from(1, static_cast<char32_t>(U'0' + digit));
    std::u32string to(1, static_cast<char32_t>(U'0' + (digit + 1) % 10));
    float fromX = face.centerX() - muiTextWidth(from, size) / 2.0f;
    float toX = face.centerX() - muiTextWidth(to, size) / 2.0f;

    // Rolls up; digits are darker and flatter to the drum's edges.
    muiPushClip(face);
    float middle = face.centerY();
    float radius = face.h / 2.0f;
    auto roll = [&](const std::u32string& text, float x, float away) {
        float angle = away * 1.45f;
        float shift = std::sin(angle) * radius;
        float flat = std::max(std::cos(angle), 0.0f);
        muiDrawTextSqueezed(text, x, textY + shift, size, ink.withAlpha(static_cast<Uint8>(ink.a * (0.15f + 0.85f * flat))), flat, middle + shift);
    };
    roll(from, fromX, -turn);
    roll(to, toX, 1.0f - turn);
    muiPopClip();
}

void muiDrawCounter(const char* id, float x, float y, float height, float dp, const std::u32string& text, MuiColor ink)
{
    // Pieces meet on whole pixels, without seams.
    x = std::round(x);
    const CounterShape& shape = counterShape();
    float scale = height / shape.height;
    float size = height * 0.5f;
    float centerY = y + height * 0.503f;
    int drums = static_cast<int>(text.size() - std::count_if(text.begin(), text.end(), isCounterDot));
    int drum = 0;
    float cut = x;
    for (char32_t character : text) {
        float from = std::round(cut);
        if (isCounterDot(character)) {
            cut += height * kCounterDot;
            drawPart("art\\intrface\\pip_counter_gap.png", { from, y, std::round(cut) - from, height }, 232.0f);
            continue;
        }

        bool first = drum == 0;
        bool last = drum == drums - 1;
        cut += (first || last ? shape.end : shape.step) * scale;
        const char* path = first ? "art\\intrface\\pip_counter_left.png" : (last ? "art\\intrface\\pip_counter_right.png" : "art\\intrface\\pip_counter_drum.png");
        if (!drawPart(path, { from, y, std::round(cut) - from, height }, 232.0f)) {
            MuiRect rect = { x, y, muiCounterWidth(text, height), height };
            muiDrawGlass(rect, dp, 5.0f * dp);
            muiDrawTextAligned(text, rect, size, muiTheme().accent, MuiAlign::Center, MuiAlign::Center);
            return;
        }
        drum++;
    }

    // Digits over all the pieces. Classic: tall and narrow, light grey.
    if (muiIsClassic()) {
        muiSetFace(MuiFace::Drum);
        size = height * 0.96f;
        if (ink.r == kMuiCounterInk.r && ink.g == kMuiCounterInk.g) {
            ink = muiRgb(0xD4D4CC, ink.a);
        }
    }
    const MuiDrums& turning = counterDrums(id, text);
    cut = x;
    drum = 0;
    for (char32_t character : text) {
        if (isCounterDot(character)) {
            float middle = cut + height * kCounterDot / 2.0f;
            float radius = std::max(height * 0.036f, 1.0f);
            auto dot = [&](float place) {
                muiFillCircle(middle, centerY + height * place, radius + std::max(height * 0.015f, 1.0f), muiRgb(0x14130D));
                muiFillCircle(middle, centerY + height * place, radius, ink);
            };
            if (character == U':') {
                dot(-0.13f);
                dot(0.13f);
            } else {
                dot(0.17f);
            }
            cut += height * kCounterDot;
            continue;
        }

        float center = cut + (drum == 0 ? shape.drum : shape.step / 2.0f) * scale;
        float width = shape.step * scale;
        float position = turning.position(drum);
        if (position != std::floor(position)) {
            // The drum's visible face.
            float half = height * (muiIsClassic() ? 0.4f : 0.275f);
            MuiRect face = { center - height * 0.22f, centerY - half, height * 0.44f, half * 2.0f };
            drawTurningDigit(face, centerY - muiLineHeight(size) / 2.0f, size, position, ink);
        } else {
            char32_t digit = static_cast<char32_t>(U'0' + static_cast<int>(position));
            muiDrawTextAligned(std::u32string(1, digit), { center - width / 2.0f, centerY - height / 2.0f, width, height }, size, ink, MuiAlign::Center, MuiAlign::Center);
        }
        cut += (drum == 0 ? shape.end : shape.step) * scale;
        drum++;
    }
    muiSetFace(MuiFace::Screen);
}

void muiDrawBulb(float x, float y, float radius, MuiBulb bulb)
{
    static const struct {
        const char* path;
        MuiColor color;
    } kBulbs[] = {
        { "art\\intrface\\pip_lamp_off.png", muiRgb(0x26261F) },
        { "art\\intrface\\pip_lamp_green.png", muiRgb(0x35D648) },
        { "art\\intrface\\pip_lamp_amber.png", muiRgb(0xF2C12E) },
        { "art\\intrface\\pip_lamp_red.png", muiRgb(0xE8402C) },
    };
    const auto& look = kBulbs[static_cast<int>(bulb)];
    if (!drawPart(look.path, { x - radius, y - radius, radius * 2.0f, radius * 2.0f }, 96.0f)) {
        muiFillCircle(x, y, radius, muiRgb(0x12110C));
        muiFillCircle(x, y, radius * 0.8f, look.color);
    }
}

static const char* partPath(const char* path)
{
    MuiColor tint;
    return muiIsClassic() ? muiClassicPart(path, &tint) : path;
}

void muiDrawDial(float x, float y, float radius, float ratio, bool frame)
{
    MuiRect rect = { x - radius, y - radius, radius * 2.0f, radius * 2.0f };
    if (!drawPart(frame ? "art\\intrface\\pip_gauge.png" : "art\\intrface\\pip_gauge_small.png", rect, frame ? 256.0f : 128.0f)) {
        muiFillCircle(x, y, radius, muiRgb(0x5E584A));
        muiFillCircle(x, y, radius * 0.86f, muiRgb(0x12301C));
    }

    // Half of the scale's sweep, and where the needle turns on its picture.
    constexpr float kSweep = 129.0f;
    constexpr float kPivot = 0.72f;
    float degrees = (std::clamp(ratio, 0.0f, 1.06f) * 2.0f - 1.0f) * kSweep;
    if (!frame) {
        // Too small for the picture: a plain bright needle.
        float angle = degrees * 3.14159265f / 180.0f;
        float tail = radius * 0.2f;
        float tip = radius * 0.68f;
        muiDrawLine(x - std::sin(angle) * tail, y + std::cos(angle) * tail, x + std::sin(angle) * tip, y - std::cos(angle) * tip, std::max(radius * 0.13f, 1.5f), muiRgb(0xFF4A34));
        muiFillCircle(x, y, radius * 0.17f, muiRgb(0x1A1914));
        return;
    }

    float height = radius * 0.8f;
    float width = height * 0.2f;
    if (!muiDrawPictureTurned(partPath("art\\intrface\\pip_needle.png"), { x - width / 2.0f, y - height * kPivot, width, height }, degrees, 0.5f, kPivot)) {
        float angle = degrees * 3.14159265f / 180.0f;
        muiDrawLine(x, y, x + std::sin(angle) * height * kPivot, y - std::cos(angle) * height * kPivot, std::max(radius * 0.08f, 1.0f), muiRgb(0xD84030));
    }
}

void muiDrawKnob(float x, float y, float radius, float ratio)
{
    float degrees = (std::clamp(ratio, 0.0f, 1.0f) * 2.0f - 1.0f) * 135.0f;
    if (!muiDrawPictureTurned(partPath("art\\intrface\\pip_knob.png"), { x - radius, y - radius, radius * 2.0f, radius * 2.0f }, degrees, 0.5f, 0.5f)) {
        float angle = degrees * 3.14159265f / 180.0f;
        muiFillCircle(x, y, radius, muiRgb(0x2A2621));
        muiDrawLine(x + std::sin(angle) * radius * 0.6f, y - std::cos(angle) * radius * 0.6f, x + std::sin(angle) * radius * 0.9f, y - std::cos(angle) * radius * 0.9f, std::max(radius * 0.1f, 1.0f), kMuiCounterInk);
    }
}

void muiDrawTube(const MuiRect& rect, float dp, float ratio)
{
    if (muiIsClassic() && muiClassicTube(rect, dp, ratio)) {
        return;
    }
    // Its metal ends in the picture, and how far they go over the glass.
    constexpr float kEnd = 105.0f;
    constexpr float kHeight = 100.0f;
    float scale = rect.h / kHeight;
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    MuiRect glass = { rect.x + kEnd * scale, rect.y, rect.w - kEnd * scale * 2.0f, rect.h };
    if (muiDrawNinePatch({ "art\\intrface\\pip_tube.png", kEnd, 0.0f, kEnd, 0.0f }, rect, scale)) {
        if (ratio > 0.0f) {
            drawPart("art\\intrface\\pip_tube_lit.png", { glass.x, glass.y, std::max(glass.w * ratio, dp), glass.h }, kHeight);
        }
        return;
    }

    muiDrawGlass(rect, dp, 4.0f * dp);
    MuiRect light = rect.inset(3.0f * dp);
    light.w *= ratio;
    if (light.w > 0.0f) {
        muiFillRoundRectVertical(light, 2.0f * dp, muiRgb(0x7CF58A), muiRgb(0x3FA84E));
    }
}

void muiDrawTray(const MuiRect& rect, float dp, bool lit)
{
    if (muiIsClassic() && muiClassicTray(rect, dp, lit)) {
        return;
    }
    MuiNinePatch patch = { lit ? "art\\intrface\\pip_tray_lit.png" : "art\\intrface\\pip_tray.png", 64.0f, 64.0f, 64.0f, 64.0f };
    if (!muiDrawNinePatch(patch, rect, 0.15f * dp)) {
        muiDrawGlass(rect, dp, 5.0f * dp, lit);
        return;
    }
    // Darker bottom: small light numbers stand on it.
    if (!lit) {
        muiFillRoundRect(rect.inset(6.0f * dp), 2.5f * dp, muiRgb(0x020A05, 120));
    }
}

void muiDrawDisk(const MuiRect& rect, const std::u32string& label)
{
    MuiRect paper = { rect.x + rect.w * 0.13f, rect.y + rect.h * 0.33f, rect.w * 0.74f, rect.h * 0.32f };
    bool classic = muiIsClassic() && muiClassicDisk(rect, &paper);
    if (!classic && !drawPart("art\\intrface\\pip_disk.png", rect, 128.0f)) {
        muiFillRoundRect(rect, rect.h * 0.1f, muiRgb(0x5E584A));
        muiFillRect({ rect.x + rect.w * 0.12f, rect.y + rect.h * 0.33f, rect.w * 0.76f, rect.h * 0.32f }, kMuiCounterInk);
    }
    if (!label.empty()) {
        float size = muiFitTextSize(label, paper.w, rect.h * 0.36f, rect.h * 0.2f);
        muiDrawTextAligned(label, paper, size, muiRgb(0x1B1810), MuiAlign::Center, MuiAlign::Center);
    }
}

void muiDrawValve(float x, float bottom, float height, bool on)
{
    float width = height * kMuiValveRatio;
    if (on) {
        // Its warm light on the glass behind.
        for (int step = 4; step >= 1; step--) {
            muiFillCircle(x, bottom - height * 0.55f, height * (0.3f + step * 0.09f), muiRgb(0xFF9A3C, 14));
        }
    }
    drawPart(on ? "art\\intrface\\pip_valve_on.png" : "art\\intrface\\pip_valve_off.png", { x - width / 2.0f, bottom - height, width, height }, 200.0f);
}

MuiColor muiDrawPaper(const MuiRect& rect, float dp)
{
    if (muiIsClassic() && muiClassicLabel(rect, dp)) {
        return kMuiEngraved;
    }
    // The sticky ends hang over the edges.
    MuiRect whole = { rect.x - 6.0f * dp, rect.y, rect.w + 11.0f * dp, rect.h };
    if (muiDrawNinePatch({ "art\\intrface\\pip_paper.png", 80.0f, 0.0f, 80.0f, 0.0f }, whole, rect.h / 130.0f)) {
        return muiRgb(0x2A1E10);
    }
    muiDrawGlass(rect, dp, 5.0f * dp);
    return muiTheme().accent;
}

MuiColor muiDrawTape(const MuiRect& rect, float dp)
{
    if (muiIsClassic() && muiClassicLabel(rect, dp)) {
        return kMuiEngraved;
    }
    if (muiDrawNinePatch({ "art\\intrface\\pip_tape.png", 40.0f, 0.0f, 40.0f, 0.0f }, rect, rect.h / 100.0f)) {
        return muiRgb(0xF0EBDC);
    }
    muiDrawGlass(rect.inset(0.0f, dp), dp, 5.0f * dp);
    return muiTheme().accent;
}

void muiDrawSpeaker(const MuiRect& rect)
{
    if (muiIsClassic() && muiClassicSpeaker(rect)) {
        return;
    }
    drawPart("art\\intrface\\pip_speaker.png", rect, 280.0f);
}

void muiDrawCable(const MuiRect& rect)
{
    MuiColor tint = muiRgb(0xFFFFFF);
    const char* path = "art\\intrface\\pip_cable.png";
    if (muiIsClassic()) {
        path = muiClassicPart(path, &tint);
    }
    muiDrawNinePatch({ path, 240.0f, 0.0f, 240.0f, 0.0f }, rect, rect.h / 90.0f, tint);
}

void muiDrawCorners(const MuiRect& rect, float size)
{
    float width = size * 211.0f / 200.0f;
    float right = rect.right() - width;
    float bottom = rect.bottom() - size;
    drawPart("art\\intrface\\pip_corner.png", { rect.x, rect.y, width, size }, 200.0f);
    drawPart("art\\intrface\\pip_corner_right.png", { right, rect.y, width, size }, 200.0f);
    drawPart("art\\intrface\\pip_corner_bottom.png", { rect.x, bottom, width, size }, 200.0f);
    drawPart("art\\intrface\\pip_corner_bottom_right.png", { right, bottom, width, size }, 200.0f);
}

void muiDrawSwitch(const MuiRect& rect, float dp, bool on, bool pressed)
{
    if (muiIsClassic() && muiClassicSwitch(rect, dp, on, pressed)) {
        return;
    }
    float height = std::min(rect.h, 28.0f * dp);
    float width = std::min(rect.w, 52.0f * dp);
    // Lever: 308 x 160 in its picture.
    float plate = std::min(height, width * 160.0f / 308.0f);
    MuiRect lever = { rect.right() - plate * 308.0f / 160.0f, rect.centerY() - plate / 2.0f, plate * 308.0f / 160.0f, plate };
    MuiNinePatch picture = { on ? "art\\intrface\\pip_switch_on.png" : "art\\intrface\\pip_switch_off.png", 0.0f, 0.0f, 0.0f, 0.0f };
    if (muiDrawNinePatch(picture, lever, plate / 160.0f, pressed ? muiRgb(0xC8C8C8) : muiRgb(0xFFFFFF))) {
        return;
    }

    MuiRect groove = { rect.right() - width, rect.centerY() - height / 2.0f, width, height };
    muiDrawGlass(groove, dp, 5.0f * dp, on);

    float size = height - 2.0f * dp;
    float knobX = on ? groove.right() - size - dp : groove.x + dp;
    MuiKeyState state;
    state.pressed = pressed;
    state.lit = on;
    muiDrawKey({ knobX, groove.y + dp, size, size }, dp, MuiKeyKind::Cream, state);
}

void muiDrawSlider(const MuiRect& rect, float dp, float ratio, bool pressed)
{
    if (muiIsClassic() && muiClassicSlider(rect, dp, ratio, pressed)) {
        return;
    }
    // Plate with a slot, a ribbed key in it. The slot's ends in the picture:
    // the key goes from one to the other, the plate a little further.
    constexpr float kSlot = 66.0f;
    float plate = std::min(rect.h, 26.0f * dp);
    float scale = plate / 150.0f;
    MuiRect groovePlate = { rect.x - kSlot * scale, rect.centerY() - plate / 2.0f, rect.w + kSlot * scale * 2.0f, plate };
    if (muiDrawNinePatch({ "art\\intrface\\pip_slider_groove.png", 80.0f, 0.0f, 80.0f, 0.0f }, groovePlate, scale)) {
        float light = 14.0f * scale;
        float middle = rect.x + rect.w * ratio;
        if (ratio > 0.0f) {
            muiFillRoundRect({ rect.x, rect.centerY() - light, middle - rect.x, light * 2.0f }, light, muiRgb(0x5CFF6E, 50));
            muiFillRoundRectVertical({ rect.x, rect.centerY() - light / 2.0f, middle - rect.x, light }, light / 2.0f, muiRgb(0x9CFFA8), muiRgb(0x3FC854));
        }
        float height = plate * 0.86f;
        float width = height * 161.0f / 90.0f;
        MuiNinePatch key = { "art\\intrface\\pip_slider_knob.png", 0.0f, 0.0f, 0.0f, 0.0f };
        muiDrawNinePatch(key, { middle - width / 2.0f, rect.centerY() - height / 2.0f, width, height }, height / 90.0f, pressed ? muiRgb(0xC8FFC8) : muiRgb(0xFFFFFF));
        return;
    }

    float height = 12.0f * dp;
    MuiRect groove = { rect.x, rect.centerY() - height / 2.0f, rect.w, height };
    muiDrawGlass(groove, dp, 4.0f * dp);

    float x = rect.x + rect.w * ratio;
    MuiRect light = groove.inset(3.0f * dp);
    light.w = x - light.x;
    if (light.w > 0.0f) {
        muiFillRoundRectVertical(light, 2.0f * dp, muiRgb(0x7CF58A), muiRgb(0x3FA84E));
    }

    float knobWidth = 24.0f * dp;
    float knobHeight = std::min(rect.h, 32.0f * dp);
    MuiRect knob = { x - knobWidth / 2.0f, rect.centerY() - knobHeight / 2.0f, knobWidth, knobHeight };
    MuiKeyState state;
    state.pressed = pressed;
    float offset;
    MuiColor color = muiDrawKey(knob, dp, MuiKeyKind::Cream, state, &offset);
    float notch = std::max(1.5f * dp, 1.0f);
    for (int index = -1; index <= 1; index++) {
        muiFillRect({ x + index * 3.5f * dp - notch / 2.0f, knob.centerY() - 6.0f * dp + offset, notch, 12.0f * dp }, color.withAlpha(150));
    }
}

void muiDrawChangedLamp(float x, float y, float radius)
{
    muiFillCircle(x, y, radius * 1.4f, muiRgb(0x14130D));
    muiFillCircle(x, y, radius, muiRgb(0xFFB000));
    muiFillCircle(x - radius * 0.3f, y - radius * 0.3f, radius * 0.35f, muiRgb(0xFFFFFF, 190));
}

void muiDrawLamp(float x, float y, float radius, bool on)
{
    muiFillCircle(x, y, radius * 1.5f, muiRgb(0x14130D));
    if (on) {
        muiFillCircle(x, y, radius * 2.2f, muiRgb(0x5CFF6E, 50));
    }
    muiFillCircle(x, y, radius, on ? muiRgb(0x6CF57A) : muiRgb(0x4A3C22));
    muiFillCircle(x - radius * 0.3f, y - radius * 0.3f, radius * 0.35f, muiRgb(0xFFFFFF, on ? 190 : 70));
}

} // namespace fallout
