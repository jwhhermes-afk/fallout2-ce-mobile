#include "mui_metal.h"

#include "mui.h"
#include "mui_nine_patch.h"

#include <algorithm>
#include <cmath>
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

void muiDrawPlate(const MuiRect& rect, float dp, bool screws, Uint8 alpha)
{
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
    // Rim: dark above, light below, as a hollow.
    float rim = std::max(1.5f * dp, 1.0f);
    muiFillRoundRectVertical(rect, radius, muiRgb(0x14130D, alpha), muiRgb(0x8C876F, alpha));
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
    default:
        return nullptr;
    }
}

bool muiHasIconPicture(MuiIcon icon)
{
    return iconPicturePath(icon) != nullptr;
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
    if (!drawScreenPicture(outer, 0.5f * dp, dp)) {
        muiDrawScreen(outer, 0.5f * dp);
    }
}

void muiDrawNameplate(const MuiRect& rect, float dp, MuiColor* text, MuiColor* dim)
{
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

void muiDrawSwitch(const MuiRect& rect, float dp, bool on, bool pressed)
{
    float height = std::min(rect.h, 28.0f * dp);
    float width = std::min(rect.w, 52.0f * dp);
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
