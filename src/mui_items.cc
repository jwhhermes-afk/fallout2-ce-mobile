#include "mui_screens.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "art.h"
#include "critter.h"
#include "inventory.h"
#include "item.h"
#include "mui_icons.h"
#include "mui_metal.h"
#include "mui_notify.h"
#include "object.h"
#include "proto_types.h"
#include "stat.h"

namespace fallout {

namespace {

    // Indexed by `MuiItemFilter`.
    const MuiIcon kFilterIcons[static_cast<int>(MuiItemFilter::Count)] = {
        MuiIcon::FilterAll,
        MuiIcon::FilterWeapons,
        MuiIcon::FilterWeaponsAndAmmo,
        MuiIcon::FilterArmor,
        // Medkits, chems: as the doctor's bag.
        MuiIcon::Doctor,
        MuiIcon::FilterAmmo,
        MuiIcon::FilterMisc,
    };

} // namespace

bool muiItemMatchesFilter(Object* item, const MuiItemFilterState& state)
{
    int type = itemGetType(item);
    switch (state.filter) {
    case MuiItemFilter::All:
        return true;
    case MuiItemFilter::Weapons:
        if (type != ITEM_TYPE_WEAPON) {
            return false;
        }
        // Firearms and energy weapons use ammo.
        return !state.gunsOnly || ammoGetCapacity(item) > 0;
    case MuiItemFilter::WeaponsAndAmmo:
        return type == ITEM_TYPE_WEAPON || type == ITEM_TYPE_AMMO;
    case MuiItemFilter::Armor:
        return type == ITEM_TYPE_ARMOR;
    case MuiItemFilter::Drugs:
        return type == ITEM_TYPE_DRUG;
    case MuiItemFilter::Ammo:
        return type == ITEM_TYPE_AMMO;
    case MuiItemFilter::Misc:
        return type == ITEM_TYPE_MISC || type == ITEM_TYPE_CONTAINER || type == ITEM_TYPE_KEY;
    default:
        return true;
    }
}

void muiItemFilterRow(MuiContext& ui, const std::string& id, const MuiRect& rect, MuiItemFilterState* state)
{
    const MuiTheme& theme = muiTheme();
    int count = static_cast<int>(MuiItemFilter::Count);
    float gap = ui.dp(3.0f);
    // Two rows in a place high enough for them.
    int rows = rect.h > ui.dp(56.0f) ? 2 : 1;
    int columns = (count + rows - 1) / rows;
    float width = (rect.w - gap * (columns - 1)) / columns;
    float height = (rect.h - gap * (rows - 1)) / rows;

    for (int index = 0; index < count; index++) {
        MuiRect button = { rect.x + index % columns * (width + gap), rect.y + index / columns * (height + gap), width, height };
        MuiItemFilter filter = static_cast<MuiItemFilter>(index);

        bool pressed;
        bool longPressed;
        bool tapped = ui.touchable(id + "." + std::to_string(index), button, &pressed, &longPressed);

        if (tapped) {
            state->filter = filter;
            state->gunsOnly = false;
        } else if (longPressed && filter == MuiItemFilter::Weapons) {
            state->filter = filter;
            state->gunsOnly = !state->gunsOnly;
        }

        bool active = state->filter == filter;
        float size = std::min(button.w, button.h) * 0.6f;
        if (ui.metal) {
            MuiKeyState key;
            key.pressed = pressed;
            key.lit = active;
            float offset;
            muiDrawGlassKey(button, ui.dp(1.0f), key, &offset);
            MuiColor color = active ? theme.text : theme.accent;
            if (!muiDrawIconPicture(kFilterIcons[index], button.centerX(), button.centerY() + offset, std::min(button.w, button.h) * 0.68f)) {
                muiDrawIcon(kFilterIcons[index], button.centerX(), button.centerY() + offset, size, color);
            }
            if (active && filter == MuiItemFilter::Weapons && state->gunsOnly) {
                muiFillCircle(button.right() - ui.dp(7.0f), button.y + ui.dp(7.0f) + offset, ui.dp(2.5f), color);
            }
            continue;
        }

        MuiColor fill = pressed ? theme.buttonPressed : (active ? theme.buttonPrimary : theme.button);
        MuiColor color = active && !pressed ? theme.buttonPrimaryText : theme.accent;
        muiFillRoundRect(button, ui.dp(5.0f), fill);
        muiStrokeRoundRect(button, ui.dp(5.0f), ui.dp(1.0f), active ? theme.accent : theme.buttonBorder);

        muiDrawIcon(kFilterIcons[index], button.centerX(), button.centerY(), size, color);

        // Firearms only: a dot in the corner.
        if (active && filter == MuiItemFilter::Weapons && state->gunsOnly) {
            muiFillCircle(button.right() - ui.dp(5.0f), button.y + ui.dp(5.0f), ui.dp(2.5f), color);
        }
    }
}

std::vector<MuiListItem> muiInventoryItems(Object* owner, const MuiItemFilterState& state)
{
    std::vector<MuiListItem> items;
    if (owner == nullptr) {
        return items;
    }

    // The game lists the last added item first.
    Inventory* inventory = &(owner->data.inventory);
    for (int index = inventory->length - 1; index >= 0; index--) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (muiItemMatchesFilter(inventoryItem->item, state)) {
            items.push_back({ inventoryItem->item, inventoryItem->quantity });
        }
    }

    // Money first.
    std::stable_partition(items.begin(), items.end(), [](const MuiListItem& entry) {
        return ProtoId(entry.item) == ItemProtoTypeId::Money;
    });

    return items;
}

int muiItemsWeight(const std::vector<MuiListItem>& items)
{
    int weight = 0;
    for (const MuiListItem& entry : items) {
        weight += itemStackWeight(entry.item, entry.quantity);
    }
    return weight;
}

static int listItemCost(const MuiListItem& entry, const MuiItemCost& cost)
{
    return cost != nullptr ? cost(entry) : itemStackCost(entry.item, entry.quantity);
}

void muiSortItems(std::vector<MuiListItem>& items, MuiItemSort sort, const MuiItemCost& cost)
{
    if (sort == MuiItemSort::None) {
        return;
    }

    std::vector<std::pair<double, MuiListItem>> keys;
    keys.reserve(items.size());
    for (const MuiListItem& entry : items) {
        // Money and what weighs nothing but costs something cost nothing to
        // carry: before the rest.
        constexpr double kWeightless = 1e9;
        double key;
        if (sort == MuiItemSort::Weight) {
            key = itemStackWeight(entry.item, entry.quantity);
        } else if (ProtoId(entry.item) == ItemProtoTypeId::Money) {
            key = kWeightless * 10.0;
        } else {
            key = listItemCost(entry, cost);
            if (sort == MuiItemSort::Value) {
                int weight = itemStackWeight(entry.item, entry.quantity);
                key = weight > 0 ? key / weight : (key > 0.0 ? kWeightless + key : 0.0);
            }
        }
        keys.push_back({ key, entry });
    }

    std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) {
        return a.first > b.first;
    });
    for (size_t index = 0; index < items.size(); index++) {
        items[index] = keys[index].second;
    }
}

void muiSortMenu(const std::string& id, const MuiRect& anchor, MuiItemSort current, std::function<void(MuiItemSort)> onChoose, std::function<bool()> keepOpen)
{
    if (muiIsActionListOpen(id)) {
        muiCloseActionList();
        return;
    }

    // Texts in `game\ce.msg` from this one, indexed by `MuiItemSort`.
    constexpr int kTextSort = 1036;
    const char* const kFallbacks[] = { "Usual order", "By weight", "By price", "By price for the weight" };
    const MuiIcon kIcons[] = { MuiIcon::FilterAll, MuiIcon::Weight, MuiIcon::Barter, MuiIcon::Inventory };

    std::vector<MuiActionItem> items(static_cast<int>(MuiItemSort::Count));
    for (int index = 0; index < static_cast<int>(items.size()); index++) {
        items[index].icon = kIcons[index];
        items[index].label = muiDecodeGameText(muiText(kTextSort + index, kFallbacks[index]));
        items[index].chosen = index == static_cast<int>(current);
    }
    muiShowActionList(id, items, anchor, anchor, [onChoose](int index) { onChoose(static_cast<MuiItemSort>(index)); }, keepOpen);
}

float muiItemCellSize(MuiContext& ui, bool roomy)
{
    return ui.dp(roomy ? 88.0f : 68.0f);
}

int muiItemColumns(MuiContext& ui, float width, float gap, bool roomy)
{
    float cell = muiItemCellSize(ui, roomy);
    return std::max(1, static_cast<int>(std::lround((width + gap) / (cell + gap))));
}

std::u32string muiCarriedText(Object* owner, bool* over)
{
    *over = false;
    std::string text;
    if (ProtoId(owner).objectType() == OBJ_TYPE_CRITTER) {
        int weight = objectGetInventoryWeight(owner);
        int carry = critterGetStat(owner, STAT_CARRY_WEIGHT);
        *over = weight > carry;
        text = std::to_string(weight) + "/" + std::to_string(carry);
    } else {
        text = std::to_string(objectGetInventoryWeight(owner));
    }
    return muiDecodeUtf8(text.c_str());
}

float muiCarriedRatio(Object* owner)
{
    if (ProtoId(owner).objectType() != OBJ_TYPE_CRITTER) {
        return -1.0f;
    }
    int carry = critterGetStat(owner, STAT_CARRY_WEIGHT);
    return carry > 0 ? static_cast<float>(objectGetInventoryWeight(owner)) / carry : -1.0f;
}

bool muiContainerVolume(Object* owner, int* used, int* capacity)
{
    if (ProtoId(owner).objectType() != OBJ_TYPE_ITEM || itemGetType(owner) != ITEM_TYPE_CONTAINER) {
        return false;
    }

    *used = containerGetTotalSize(owner);
    *capacity = containerGetMaxSize(owner);
    return true;
}

void muiNotifyPartyMemberOutOfReach(Object* critter)
{
    // Text in `game\ce.msg`.
    constexpr int kTextOutOfReach = 326;

    char text[160];
    snprintf(text, sizeof(text), muiText(kTextOutOfReach, "%s is too far away."), critterGetName(critter));
    muiNotify(text, MuiNoticeKind::Warning);
}

float muiDrawTextParts(const std::vector<InventoryTextPart>& parts, float x, float y, float width, float lineHeight, float size, bool labelOnNewLine, bool draw)
{
    const MuiTheme& theme = muiTheme();
    float space = muiTextWidth(U" ", size);
    float lineX = 0.0f;
    float lineY = y;
    bool lineStart = true;
    for (size_t index = 0; index < parts.size(); index++) {
        const InventoryTextPart& part = parts[index];
        std::u32string text = muiDecodeGameText(part.text.c_str());
        MuiColor color = part.label ? theme.textDim : theme.text;
        // The game's spacing: one space after a label, three before one.
        float gap = lineStart ? 0.0f : (part.label ? space * 3.0f : space);
        float textWidth = muiTextWidth(text, size);
        if (!lineStart && ((labelOnNewLine && part.label) || lineX + gap + textWidth > width)) {
            lineY += lineHeight;
            lineX = 0.0f;
            gap = 0.0f;
            lineStart = true;
        }

        if (lineStart && textWidth > width) {
            std::vector<std::u32string> lines = muiWrapText(text, width, size);
            for (size_t line = 0; line < lines.size(); line++) {
                if (draw) {
                    muiDrawTextAligned(lines[line], { x, lineY, width, lineHeight }, size, color, MuiAlign::Start, MuiAlign::Center);
                }
                if (line + 1 < lines.size()) {
                    lineY += lineHeight;
                }
            }
            lineX = lines.empty() ? 0.0f : muiTextWidth(lines.back(), size);
        } else {
            if (draw) {
                muiDrawTextAligned(text, { x + lineX + gap, lineY, textWidth + space, lineHeight }, size, color, MuiAlign::Start, MuiAlign::Center);
            }
            lineX += gap + textWidth;
        }
        lineStart = false;
    }
    return parts.empty() ? 0.0f : lineY + lineHeight - y;
}

void muiDrawItemImage(MuiContext& ui, const MuiRect& rect, Object* item, bool pressed)
{
    const MuiTheme& theme = muiTheme();
    if (ui.metal) {
        muiDrawTray(rect, ui.dp(1.0f), pressed);
    } else {
        muiFillRoundRect(rect, ui.dp(5.0f), pressed ? theme.buttonPressed : theme.button);
        muiStrokeRoundRect(rect, ui.dp(5.0f), ui.dp(1.0f), pressed ? theme.accent : theme.buttonBorder);
    }
    muiDrawItemArt(ui, rect, item);
}

void muiDrawItemArt(MuiContext& ui, const MuiRect& rect, Object* item)
{
    int width;
    int height;
    SDL_Texture* texture = muiArtTexture(itemGetInventoryFrmId(item), 0, &width, &height);
    if (texture != nullptr && width > 0 && height > 0) {
        // Integer scale keeps pixels even, smaller art is fitted.
        MuiRect area = rect.inset(ui.dp(4.0f));
        float scale = std::min(area.w / width, area.h / height);
        if (scale >= 1.0f) {
            scale = std::floor(scale);
        }
        float w = width * scale;
        float h = height * scale;
        muiDrawTexture(texture, { area.centerX() - w / 2.0f, area.centerY() - h / 2.0f, w, h });
    }
}

void muiDrawItemCell(MuiContext& ui, const MuiRect& rect, Object* item, int quantity, bool pressed, int price)
{
    const MuiTheme& theme = muiTheme();
    muiDrawItemImage(ui, rect, item, pressed);

    // Numbers inside the tray's rim.
    MuiRect inner = ui.metal ? rect.inset(ui.dp(2.5f)) : rect;
    if (price >= 0) {
        std::string label = "$" + std::to_string(price);
        float size = ui.dp(10.0f);
        MuiRect labelRect = { inner.x, inner.y + ui.dp(2.0f), inner.w - ui.dp(4.0f), muiLineHeight(size) };
        muiDrawTextAligned(muiDecodeUtf8(label.c_str()), labelRect, size, ui.metal ? theme.text.withAlpha(215) : theme.textDim, MuiAlign::End, MuiAlign::Start);
    }

    muiDrawItemAmount(ui, inner, item, quantity);
}

void muiDrawSortMark(float x, float y, float size, float thickness, MuiColor color)
{
    constexpr float kLengths[] = { 1.0f, 0.65f, 0.3f };
    for (int line = 0; line < 3; line++) {
        float lineY = y + (line - 1) * size * 0.34f;
        muiDrawPolyline({ { x - size / 2.0f, lineY }, { x - size / 2.0f + size * kLengths[line], lineY } }, thickness, color);
    }
}

void muiDrawItemSortValue(MuiContext& ui, const MuiRect& rect, const MuiListItem& entry, MuiItemSort sort, const MuiItemCost& cost, bool atBottom)
{
    if (sort == MuiItemSort::None || (sort != MuiItemSort::Weight && ProtoId(entry.item) == ItemProtoTypeId::Money)) {
        return;
    }

    // Weight: the icon and the number; price for the weight: "$12.5/" and the
    // icon, of what weighs nothing its price alone.
    const MuiTheme& theme = muiTheme();
    int weight = itemStackWeight(entry.item, entry.quantity);
    bool iconFirst = sort == MuiItemSort::Weight;
    bool iconLast = sort == MuiItemSort::Value && weight > 0;
    char text[32];
    if (iconFirst) {
        snprintf(text, sizeof(text), "%d", weight);
    } else {
        int total = listItemCost(entry, cost);
        if (!iconLast) {
            snprintf(text, sizeof(text), "$%d", total);
        } else if (total < weight * 10 && total % weight != 0) {
            snprintf(text, sizeof(text), "$%.1f/", static_cast<double>(total) / weight);
        } else {
            snprintf(text, sizeof(text), "$%d/", total / weight);
        }
    }

    std::u32string label = muiDecodeUtf8(text);
    float size = ui.dp(11.0f);
    float iconSize = iconFirst || iconLast ? ui.dp(9.0f) : 0.0f;
    float textWidth = muiTextWidth(label, size);
    float width = textWidth + iconSize + ui.dp(iconSize > 0.0f ? 7.0f : 5.0f);
    MuiRect inner = ui.metal ? rect.inset(ui.dp(2.5f)) : rect;
    float height = muiLineHeight(size) + ui.dp(1.0f);
    MuiRect plate = { inner.x, atBottom ? inner.bottom() - height : inner.y, width, height };

    // Dark under it: the item's art reaches there.
    muiFillRoundRect(plate, ui.dp(3.0f), muiRgb(0x07100A, 200));
    float textX = plate.x + (iconFirst ? iconSize + ui.dp(4.0f) : ui.dp(2.5f));
    if (iconSize > 0.0f) {
        float iconX = iconFirst ? plate.x + ui.dp(2.0f) : textX + textWidth + ui.dp(1.5f);
        muiDrawIcon(MuiIcon::Weight, iconX + iconSize / 2.0f, plate.centerY(), iconSize, theme.accent);
    }
    MuiRect labelRect = { textX, plate.y, width, plate.h };
    muiDrawTextAligned(label, labelRect, size, theme.text, MuiAlign::Start, MuiAlign::Center);
}

void muiDrawItemAmount(MuiContext& ui, const MuiRect& rect, Object* item, int quantity)
{
    const MuiTheme& theme = muiTheme();
    bool money = ProtoId(item) == ItemProtoTypeId::Money;
    int amount = itemStackAmount(item, quantity);
    if (money || amount > 1 || itemGetType(item) == ITEM_TYPE_AMMO) {
        std::string label = (money ? "$" : "x") + std::to_string(amount);
        float size = ui.dp(11.0f);
        MuiRect labelRect = { rect.x, rect.bottom() - muiLineHeight(size) - ui.dp(2.0f), rect.w - ui.dp(4.0f), muiLineHeight(size) };
        muiDrawTextAligned(muiDecodeUtf8(label.c_str()), labelRect, size, theme.text, MuiAlign::End, MuiAlign::Start);
    }
}

void muiDrawDraggedItem(MuiContext& ui, Object* item, int quantity, int price)
{
    const MuiTheme& theme = muiTheme();

    // The lists' scroll marks first (they'd come after the screen's build):
    // the item goes over them.
    ui.drawScrollMarks();

    float size = ui.dp(64.0f);
    MuiRect cell = { ui.pointerX() - size / 2.0f, ui.pointerY() - size * 1.1f, size, size };
    muiDrawItemCell(ui, cell, item, quantity, true);

    std::u32string name = muiDecodeGameText(objectGetName(item));
    std::u32string amount = muiDecodeUtf8(("x" + std::to_string(itemStackAmount(item, 1))).c_str());
    std::u32string weight = muiDecodeUtf8(std::to_string(itemStackWeight(item, 1)).c_str());
    std::u32string cost = price >= 0 ? muiDecodeUtf8(("$" + std::to_string(price)).c_str()) : U"";

    float textSize = ui.dp(13.0f);
    float iconSize = ui.dp(13.0f);
    float gap = ui.dp(10.0f);
    float width = ui.dp(10.0f) + muiTextWidth(name, textSize)
        + gap + muiTextWidth(amount, textSize)
        + gap + iconSize + ui.dp(4.0f) + muiTextWidth(weight, textSize)
        + (cost.empty() ? 0.0f : gap + muiTextWidth(cost, textSize))
        + ui.dp(10.0f);
    MuiRect bubble = { std::clamp(ui.pointerX() - width / 2.0f, 0.0f, ui.screenRect().w - width), cell.y - ui.dp(30.0f), width, ui.dp(26.0f) };
    muiFillRoundRect(bubble, ui.dp(6.0f), theme.panel);
    muiStrokeRoundRect(bubble, ui.dp(6.0f), ui.dp(1.0f), theme.accent);

    float x = bubble.x + ui.dp(10.0f);
    auto text = [&](const std::u32string& value, const MuiColor& color) {
        muiDrawTextAligned(value, { x, bubble.y, width, bubble.h }, textSize, color, MuiAlign::Start, MuiAlign::Center);
        x += muiTextWidth(value, textSize);
    };
    text(name, theme.text);
    x += gap;
    text(amount, theme.textDim);
    x += gap;
    muiDrawIcon(MuiIcon::Weight, x + iconSize / 2.0f, bubble.centerY(), iconSize, theme.textDim);
    x += iconSize + ui.dp(4.0f);
    text(weight, theme.text);
    if (!cost.empty()) {
        x += gap;
        text(cost, theme.text);
    }
}

} // namespace fallout
