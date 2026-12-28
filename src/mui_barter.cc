#include "mui_screens.h"

#include <algorithm>
#include <string>
#include <vector>

#include "game.h"
#include "game_charset.h"
#include "game_dialog.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "kb.h"
#include "message.h"
#include "mui_icons.h"
#include "mui_metal.h"
#include "object.h"
#include "proto_types.h"
#include "settings.h"
#include "stat.h"

namespace fallout {

namespace {

    // Texts in `game\ce.msg`, English fallbacks for data without them.
    constexpr int kTextOffer = 117;
    constexpr int kTextYourOffer = 118;
    constexpr int kTextRequest = 119;

    const MuiColor kBackground = muiRgb(0x060A07);

    // Item lists of the barter screen.
    enum List {
        LIST_PLAYER,
        LIST_PLAYER_TABLE,
        LIST_BARTERER_TABLE,
        LIST_BARTERER,
        LIST_COUNT,
    };

    const char* const kListIds[LIST_COUNT] = {
        "barter.player",
        "barter.offer",
        "barter.request",
        "barter.barterer",
    };

    // Drag payload: list and index in it.
    constexpr int kPayloadListStride = 100000;

    // Where the screen's parts are.
    struct BarterLayout {
        struct Side {
            MuiRect header;
            MuiRect filters;
            MuiRect list;
            MuiRect totals;
            // The side's table: its title, price and items.
            MuiRect tableTitle;
            MuiRect tableSum;
            MuiRect table;
        };
        Side player;
        Side barterer;
        MuiRect button;
        int sideColumns = 2;
        int tableColumns = 1;
        bool upright = false;
    };

    // Barter screen: player side (party tabs, filters, three columns), offer
    // and request tables (a column each), trader side (filters, three
    // columns). All item cells are squares of one size.
    // Tap moves an item to the table and back, dragging does the same and
    // gives items to party members over their tabs. Works over the game's
    // barter loop (see `barterQueueAction`).
    class BarterScreen : public MuiScreen {
    public:
        MuiItemFilterState playerFilter;
        MuiItemFilterState bartererFilter;
        // The order of a side's items (LIST_PLAYER, LIST_BARTERER; the tables
        // keep the game's), what it goes by is on the cells. Kept until the
        // game is closed.
        MuiItemSort sorts[LIST_COUNT] = {};
        // The list to show from its start again, -1.
        int scrollToTop = -1;
        bool wasActive = false;

        std::vector<MuiListItem> lists[LIST_COUNT];
        MuiRect listRects[LIST_COUNT];
        std::vector<MuiRect> partyTabRects;
        float cellSize = 0.0f;
        // Tablet windows: the roomy sizes (`muiIsTallContent`).
        bool tall = false;

        MessageList messageList;
        bool messageListLoaded = false;

        BarterScreen()
        {
            modal = true;
        }

        bool coversScreen() override { return !muiUsesWindows(); }
        bool isGameScreen() override { return true; }

        bool isActive() override
        {
            BarterView view;
            bool active = muiIsEnabled() && barterGetView(&view);
            if (active && !wasActive) {
                // New barter.
                playerFilter = MuiItemFilterState();
                bartererFilter = MuiItemFilterState();
            }
            wasActive = active;
            return active;
        }

        void build(MuiContext& ui) override;
        // Back to talk (the talk tab).
        void back() override { barterRequest(BarterRequest::Talk); }

        const char* text(int id, const char* fallback)
        {
            if (messageListLoaded) {
                MessageListItem item;
                item.num = id;
                if (messageListGetItem(&messageList, &item)) {
                    return item.text;
                }
            }
            return fallback;
        }

    private:
        BarterLayout layoutWide(MuiContext& ui, const MuiRect& content);
        BarterLayout layoutUpright(MuiContext& ui, const MuiRect& content);
        void buildSum(MuiContext& ui, const BarterView& view, const std::u32string& title, int value, const MuiRect& header, const MuiRect& sum);
        void buildList(MuiContext& ui, const BarterView& view, int list, int columns, const MuiRect& rect);
        MuiRect buildTotalsKey(MuiContext& ui, const std::string& id, const MuiRect& rect, int list);
        void buildPartyTabs(MuiContext& ui, const BarterView& view, const MuiRect& rect);
        void handleTap(int list, Object* item);
        void openActionMenu(MuiContext& ui, int list, Object* item);
        void handleDrop(MuiContext& ui, const BarterView& view);
        void drawDragged(MuiContext& ui, const BarterView& view);
    };

    BarterScreen* gBarterScreen = nullptr;

    void queue(BarterActionType type, bool playerSide, Object* item, int partyIndex = -1)
    {
        barterQueueAction({ type, playerSide, item, partyIndex });
    }

    std::u32string number(int value)
    {
        return muiDecodeUtf8(std::to_string(value).c_str());
    }

    // Price of a whole stack in this deal, as on the cells.
    MuiItemCost stackPrice(int list)
    {
        bool playerSide = list == LIST_PLAYER;
        return [playerSide](const MuiListItem& entry) { return barterGetItemPrice(entry.item, entry.quantity, playerSide); };
    }

    // [text] after the weight icon, as the other screens show weight: at the
    // start of [rect], centered in it or at its end. Long ones get smaller.
    // With a [ratio] a gauge instead of the icon.
    void drawWeight(MuiContext& ui, const std::u32string& text, const MuiRect& rect, float size, MuiColor color, MuiAlign horizontal, float ratio = -1.0f)
    {
        bool gauge = ratio >= 0.0f;
        float iconSize = gauge ? std::min(rect.h, ui.dp(34.0f)) : size * 1.3f;
        float gap = ui.dp(5.0f);
        size = muiFitTextSize(text, rect.w - iconSize - gap, size, ui.dp(8.0f));
        float width = iconSize + gap + muiTextWidth(text, size);
        float x = horizontal == MuiAlign::Center ? rect.centerX() - width / 2.0f : (horizontal == MuiAlign::End ? rect.right() - width : rect.x);
        if (gauge) {
            muiDrawDial(x + iconSize / 2.0f, rect.centerY(), iconSize / 2.0f, ratio, false);
        } else if (!muiDrawIconPicture(MuiIcon::Weight, x + iconSize / 2.0f, rect.centerY(), iconSize)) {
            muiDrawIcon(MuiIcon::Weight, x + iconSize / 2.0f, rect.centerY(), size, color);
        }
        muiDrawTextAligned(text, { x + iconSize + gap, rect.y, width, rect.h }, size, color, MuiAlign::Start, MuiAlign::Center);
    }

    void BarterScreen::build(MuiContext& ui)
    {
        const MuiTheme& theme = muiTheme();

        BarterView view;
        if (!barterGetView(&view)) {
            return;
        }

        ui.metal = true;
        ui.glassTabs = true;

        // Opaque over the map, or a window over it.
        MuiScreenFrame frame = muiScreenFrame(ui, kBackground);
        const MuiRect& content = frame.content;

        int tab = muiDialogTabs(ui, frame.tabs, MuiDialogTab::Barter, true, gameDialogSpeakerIsPartyMember());
        if (tab == static_cast<int>(MuiDialogTab::Talk) || frame.tappedOutside) {
            // Back to talk, tables go back like with the game's talk button.
            barterRequest(BarterRequest::Talk);
        } else if (tab == static_cast<int>(MuiDialogTab::Review)) {
            muiGameDialogOpenReview();
            barterRequest(BarterRequest::Talk);
        } else if (tab == static_cast<int>(MuiDialogTab::Party)) {
            muiGameDialogOpenParty();
            barterRequest(BarterRequest::Talk);
        }

        tall = muiIsTallContent(ui);
        BarterLayout layout = muiIsUprightContent(ui) ? layoutUpright(ui, content) : layoutWide(ui, content);
        const BarterLayout::Side& player = layout.player;
        const BarterLayout::Side& barterer = layout.barterer;

        // Headers: party tabs (or player name), trader name and money.
        buildPartyTabs(ui, view, player.header);

        float nameSize = ui.dp(tall ? 16.0f : 14.0f);
        std::u32string bartererName = muiDecodeGameText(objectGetName(view.barterer));
        if (!view.partyMemberBarter) {
            bartererName += U"  $" + number(itemGetTotalCaps(view.barterer));
        }
        MuiColor nameColor = muiDrawTape(barterer.header, ui.dp(1.0f));
        MuiRect nameRect = barterer.header.inset(ui.dp(10.0f), 0.0f);
        muiDrawTextAligned(bartererName, nameRect, muiFitTextSize(bartererName, nameRect.w, nameSize, ui.dp(9.0f)), nameColor, MuiAlign::Start, MuiAlign::Center);

        // Table titles and prices (weights when bartering with a party
        // member), filters.
        buildSum(ui, view, muiDecodeGameText(text(kTextYourOffer, "OFFER")), view.offerValue, player.tableTitle, player.tableSum);
        buildSum(ui, view, muiDecodeGameText(text(kTextRequest, "REQUEST")), view.requestValue, barterer.tableTitle, barterer.tableSum);
        muiItemFilterRow(ui, "barter.filter.player", player.filters, &playerFilter);
        muiItemFilterRow(ui, "barter.filter.barterer", barterer.filters, &bartererFilter);

        // Lists.
        MuiItemFilterState all;
        lists[LIST_PLAYER] = muiInventoryItems(view.dude, playerFilter);
        lists[LIST_PLAYER_TABLE] = muiInventoryItems(view.playerTable, all);
        lists[LIST_BARTERER_TABLE] = muiInventoryItems(view.bartererTable, all);
        lists[LIST_BARTERER] = muiInventoryItems(view.barterer, bartererFilter);
        for (int list : { LIST_PLAYER, LIST_BARTERER }) {
            muiSortItems(lists[list], sorts[list], stackPrice(list));
        }
        if (scrollToTop != -1) {
            ui.setScroll(kListIds[scrollToTop], 0.0f);
            scrollToTop = -1;
        }

        buildList(ui, view, LIST_PLAYER, layout.sideColumns, player.list);
        buildList(ui, view, LIST_PLAYER_TABLE, layout.tableColumns, player.table);
        buildList(ui, view, LIST_BARTERER_TABLE, layout.tableColumns, barterer.table);
        buildList(ui, view, LIST_BARTERER, layout.sideColumns, barterer.list);

        // Totals: player's weight and money (and of the shown category).
        float infoSize = ui.dp(tall ? 15.0f : 12.0f);
        int weight = objectGetInventoryWeight(view.dude);
        int carry = critterGetStat(view.dude, STAT_CARRY_WEIGHT);
        std::u32string playerInfo = number(weight) + U"/" + number(carry) + U"  $" + number(itemGetTotalCaps(view.dude));
        if (playerFilter.filter != MuiItemFilter::All) {
            playerInfo += U"  (" + number(muiItemsWeight(lists[LIST_PLAYER])) + U")";
        }
        drawWeight(ui, playerInfo, buildTotalsKey(ui, "barter.sort.player", player.totals, LIST_PLAYER), infoSize, theme.text, MuiAlign::Start, muiCarriedRatio(view.dude));

        // The trader as the player: weight / carry weight (and of the shown
        // category), at the right.
        bool over = false;
        std::u32string bartererInfo = muiCarriedText(view.barterer, &over);
        if (bartererFilter.filter != MuiItemFilter::All) {
            bartererInfo += U"  (" + number(muiItemsWeight(lists[LIST_BARTERER])) + U")";
        }
        drawWeight(ui, bartererInfo, buildTotalsKey(ui, "barter.sort.barterer", barterer.totals, LIST_BARTERER), infoSize, over ? kMuiOverLimit : theme.text, layout.upright ? MuiAlign::Start : MuiAlign::End, muiCarriedRatio(view.barterer));

        if (ui.button("barter.offer.button", layout.button, muiDecodeGameText(text(kTextOffer, "OFFER")), MuiButtonStyle::Primary)) {
            barterRequest(BarterRequest::Offer);
        }

        handleDrop(ui, view);
        drawDragged(ui, view);
    }

    // The sides beside each other, their tables between them. Phones and
    // windows alike: the tables' titles in the header row between the sides'
    // headers, their prices under them (in the filters' row), all four lists
    // down to the offer button under the tables, the sides' totals beside it.
    BarterLayout BarterScreen::layoutWide(MuiContext& ui, const MuiRect& content)
    {
        BarterLayout layout;

        // Item columns: player's, offer 1, request 1, trader's as many as
        // the player's - as many as keep the cells nearest every screen's
        // size. A list is its cells with gaps between them and around.
        float cellGap = ui.dp(tall ? 5.0f : 4.0f);
        float groupGap = ui.dp(tall ? 10.0f : 8.0f);
        auto cellFor = [&](int sideColumns) {
            int listGaps = (sideColumns + 1) * 2 + 2 * 2;
            return (content.w - groupGap * 3.0f - cellGap * listGaps) / (sideColumns * 2 + 2);
        };
        float target = muiItemCellSize(ui, tall);
        layout.sideColumns = 2;
        for (int columns = 3; columns <= 6; columns++) {
            if (std::fabs(cellFor(columns) - target) < std::fabs(cellFor(layout.sideColumns) - target)) {
                layout.sideColumns = columns;
            }
        }
        cellSize = cellFor(layout.sideColumns);
        float sideWidth = cellSize * layout.sideColumns + cellGap * (layout.sideColumns + 1);
        float unit = cellSize + cellGap * 2.0f;
        float playerX = content.x;
        float offerX = playerX + sideWidth + groupGap;
        float requestX = offerX + unit + groupGap;
        float bartererX = requestX + unit + groupGap;

        float rowHeight = ui.dp(tall ? 36.0f : 30.0f);
        float filterHeight = ui.dp(tall ? 40.0f : 30.0f);
        float gap = ui.dp(tall ? 8.0f : 6.0f);
        float buttonHeight = ui.dp(tall ? 52.0f : 40.0f);
        float headerY = content.y;
        float filterY = headerY + rowHeight + gap;
        float listY = filterY + filterHeight + gap;
        float buttonY = content.bottom() - buttonHeight;
        float listHeight = buttonY - gap - listY;

        auto side = [&](float x, float tableX) {
            BarterLayout::Side side;
            side.header = { x, headerY, sideWidth, rowHeight };
            side.filters = { x, filterY, sideWidth, filterHeight };
            side.list = { x, listY, sideWidth, listHeight };
            side.totals = { x, buttonY, sideWidth, buttonHeight };
            side.tableTitle = { tableX, headerY, unit, rowHeight };
            side.tableSum = { tableX, filterY, unit, filterHeight };
            side.table = { tableX, listY, unit, listHeight };
            return side;
        };
        layout.player = side(playerX, offerX);
        layout.barterer = side(bartererX, requestX);
        layout.button = { offerX, buttonY, requestX + unit - offerX, buttonHeight };
        return layout;
    }

    // The trader over the player, each with the table beside the items (they
    // are dragged sideways), the offer button at the bottom.
    BarterLayout BarterScreen::layoutUpright(MuiContext& ui, const MuiRect& content)
    {
        BarterLayout layout;
        layout.upright = true;
        layout.sideColumns = 4;
        layout.tableColumns = 2;

        float cellGap = ui.dp(4.0f);
        float gap = ui.dp(6.0f);
        cellSize = (content.w - gap - cellGap * (layout.sideColumns + layout.tableColumns + 2)) / (layout.sideColumns + layout.tableColumns);
        float sideWidth = cellSize * layout.sideColumns + cellGap * (layout.sideColumns + 1);
        float tableX = content.x + sideWidth + gap;
        float tableWidth = content.right() - tableX;

        float rowHeight = ui.dp(34.0f);
        float filterHeight = ui.dp(36.0f);
        float totalsHeight = ui.dp(28.0f);
        float buttonHeight = ui.dp(44.0f);
        float sideGap = ui.dp(12.0f);
        float height = (content.h - buttonHeight - gap - sideGap) / 2.0f;

        auto side = [&](float y) {
            BarterLayout::Side side;
            side.header = { content.x, y, sideWidth, rowHeight };
            side.filters = { content.x, side.header.bottom() + gap, sideWidth, filterHeight };
            side.totals = { content.x, y + height - totalsHeight, sideWidth, totalsHeight };
            float listY = side.filters.bottom() + gap;
            side.list = { content.x, listY, sideWidth, side.totals.y - gap - listY };
            side.tableTitle = { tableX, side.header.y, tableWidth, rowHeight };
            side.tableSum = { tableX, side.filters.y, tableWidth, filterHeight };
            side.table = { tableX, listY, tableWidth, y + height - listY };
            return side;
        };
        layout.barterer = side(content.y);
        layout.player = side(content.y + height + sideGap);
        layout.button = { content.x, content.bottom() - buttonHeight, content.w, buttonHeight };
        return layout;
    }

    // One glass over both rows of a table's column: its title and price.
    void BarterScreen::buildSum(MuiContext& ui, const BarterView& view, const std::u32string& title, int value, const MuiRect& header, const MuiRect& sum)
    {
        const MuiTheme& theme = muiTheme();
        muiDrawGlass({ header.x, header.y + ui.dp(1.0f), header.w, sum.bottom() - header.y - ui.dp(2.0f) }, ui.dp(1.0f), ui.dp(5.0f));

        MuiRect titleRect = header.inset(ui.dp(5.0f), 0.0f);
        muiDrawTextAligned(title, titleRect, muiFitTextSize(title, titleRect.w, ui.dp(tall ? 13.0f : 12.0f), ui.dp(8.0f)), theme.textDim, MuiAlign::Center, MuiAlign::Center);

        MuiRect sumRect = sum.inset(ui.dp(5.0f), 0.0f);
        float size = ui.dp(tall ? 16.0f : 13.0f);
        if (view.partyMemberBarter) {
            drawWeight(ui, number(value), sumRect, size, theme.text, MuiAlign::Center);
        } else {
            std::u32string price = U"$" + number(value);
            muiDrawTextAligned(price, sumRect, muiFitTextSize(price, sumRect.w, size, ui.dp(8.0f)), theme.text, MuiAlign::Center, MuiAlign::Center);
        }
    }

    // Key under a side's weight: the choice of its [list]'s order. What the text
    // gets of it is returned.
    MuiRect BarterScreen::buildTotalsKey(MuiContext& ui, const std::string& id, const MuiRect& rect, int list)
    {
        const MuiTheme& theme = muiTheme();
        bool pressed;
        if (ui.touchable(id, rect, &pressed)) {
            muiSortMenu(
                id + ".menu", rect, sorts[list],
                [this, list](MuiItemSort chosen) {
                    sorts[list] = chosen;
                    scrollToTop = list;
                },
                [this]() { return isActive(); });
        }

        MuiKeyState state;
        state.pressed = pressed;
        state.lit = sorts[list] != MuiItemSort::None;
        float offset;
        muiDrawTextKey(rect, ui.dp(1.0f), state, &offset);

        float markSize = ui.dp(tall ? 18.0f : 14.0f);
        float padding = ui.dp(9.0f);
        muiDrawSortMark(rect.right() - padding - markSize / 2.0f, rect.centerY() + offset, markSize, ui.dp(2.0f), state.lit ? theme.text : theme.accent);
        return { rect.x + padding, rect.y + offset, rect.w - markSize - padding * 3.0f, rect.h };
    }

    void BarterScreen::buildPartyTabs(MuiContext& ui, const BarterView& view, const MuiRect& rect)
    {
        const MuiTheme& theme = muiTheme();
        partyTabRects.clear();

        // Only the player: just the name.
        if (view.party.size() <= 1) {
            MuiColor color = muiDrawTape(rect, ui.dp(1.0f));
            muiDrawTextAligned(muiDecodeGameText(objectGetName(view.dude)), rect.inset(ui.dp(10.0f), 0.0f), ui.dp(tall ? 16.0f : 14.0f), color, MuiAlign::Start, MuiAlign::Center);
            return;
        }

        int dragPayload;
        bool dragFromPlayer = ui.dragging(&dragPayload) && dragPayload / kPayloadListStride == LIST_PLAYER;

        float gap = ui.dp(3.0f);
        int count = static_cast<int>(view.party.size());
        float width = (rect.w - gap * (count - 1)) / count;
        for (int index = 0; index < count; index++) {
            MuiRect tab = { rect.x + index * (width + gap), rect.y, width, rect.h };
            partyTabRects.push_back(tab);

            bool active = index == view.partyIndex;
            bool pressed;
            bool tapped = ui.touchable("barter.party." + std::to_string(index), tab, &pressed);

            // Tabs of other members are drop targets for player's items.
            bool reachable = inventoryPartyMemberIsReachable(view.party[index]);
            bool target = dragFromPlayer && !active && reachable;
            MuiKeyState state;
            state.pressed = pressed;
            state.lit = active;
            state.disabled = !reachable;
            float offset;
            MuiColor color = muiDrawKey(tab, ui.dp(1.0f), MuiKeyKind::Cream, state, &offset);
            if (target) {
                muiStrokeRoundRect(tab, ui.dp(5.0f), ui.dp(2.0f), theme.accent);
            }

            MuiRect label = tab.inset(ui.dp(7.0f), 0.0f);
            label.y += offset;
            std::u32string name = muiDecodeGameText(objectGetName(view.party[index]));
            muiPushClip(label);
            muiDrawTextAligned(name, label, muiFitTextSize(name, label.w, ui.dp(tall ? 14.0f : 12.0f), ui.dp(9.0f)), color, MuiAlign::Center, MuiAlign::Center);
            muiPopClip();

            if (tapped && !active) {
                if (reachable) {
                    queue(BarterActionType::SelectPartyMember, true, nullptr, index);
                } else {
                    muiNotifyPartyMemberOutOfReach(view.party[index]);
                }
            }
        }
    }

    void BarterScreen::buildList(MuiContext& ui, const BarterView& view, int list, int columns, const MuiRect& rect)
    {
        const MuiTheme& theme = muiTheme();
        listRects[list] = rect;
        bool playerSide = list == LIST_PLAYER || list == LIST_PLAYER_TABLE;

        // Table columns are drop targets while dragging from their side.
        int dragPayload;
        bool dragging = ui.dragging(&dragPayload);
        int dragList = dragging ? dragPayload / kPayloadListStride : -1;
        bool target = (list == LIST_PLAYER_TABLE && dragList == LIST_PLAYER)
            || (list == LIST_PLAYER && dragList == LIST_PLAYER_TABLE)
            || (list == LIST_BARTERER_TABLE && dragList == LIST_BARTERER)
            || (list == LIST_BARTERER && dragList == LIST_BARTERER_TABLE);

        muiDrawThinScreen(rect, ui.dp(1.0f));
        if (target) {
            muiStrokeRoundRect(rect, ui.dp(6.0f), ui.dp(2.0f), theme.accent);
        }

        float gap = ui.dp(4.0f);
        MuiRect area = rect.inset(gap);
        float cell = cellSize;
        float cellHeight = cellSize;
        const std::vector<MuiListItem>& items = lists[list];
        int rows = (static_cast<int>(items.size()) + columns - 1) / columns;
        float contentHeight = rows * (cellHeight + gap);

        std::string id = kListIds[list];
        float offset = ui.scroll(id, area, contentHeight);
        bool scrolling = ui.isScrolling(id);
        // Vertical moves scroll only a list that doesn't fit.
        bool scrollable = contentHeight > area.h;

        muiPushClip(area);
        for (int index = 0; index < static_cast<int>(items.size()); index++) {
            int row = index / columns;
            int column = index % columns;
            MuiRect cellRect = { area.x + column * (cell + gap), area.y - offset + row * (cellHeight + gap), cell, cellHeight };
            if (cellRect.bottom() < area.y || cellRect.y > area.bottom()) {
                continue;
            }

            MuiRect touchRect = cellRect;
            touchRect.y = std::max(cellRect.y, area.y);
            touchRect.h = std::min(cellRect.bottom(), area.bottom()) - touchRect.y;

            std::string cellId = id + "." + std::to_string(index);
            ui.mark(id + ".pid." + std::to_string(items[index].item->pid), touchRect);
            bool pressed;
            bool longPressed;
            bool tapped = ui.touchable(cellId, touchRect, &pressed, &longPressed);
            if (longPressed && !scrolling) {
                openActionMenu(ui, list, items[index].item);
            }
            bool dragged = ui.dragSource(cellId, list * kPayloadListStride + index, !scrollable);

            if (dragged) {
                // Placeholder, the item follows the finger.
                muiStrokeRoundRect(cellRect, ui.dp(5.0f), ui.dp(1.0f), theme.buttonBorder);
                continue;
            }

            // With a trader, the price of one as dragging shows it (money
            // has its sum); the price for the weight takes its place.
            bool byValue = sorts[list] == MuiItemSort::Value;
            int price = -1;
            if (!view.partyMemberBarter && !byValue && settings.enhancements.barter_unit_price && ProtoId(items[index].item) != ItemProtoTypeId::Money) {
                price = barterGetItemPrice(items[index].item, 1, playerSide);
            }
            muiDrawItemCell(ui, cellRect, items[index].item, items[index].quantity, pressed, price);
            // Not on money: it weighs nothing and its sum takes the place.
            if (ProtoId(items[index].item) != ItemProtoTypeId::Money) {
                muiDrawItemSortValue(ui, cellRect, items[index], sorts[list], stackPrice(list), !byValue);
            }

            if (tapped && !scrolling) {
                handleTap(list, items[index].item);
            }
        }
        muiPopClip();
    }

    // Long press: the game's action menu (look, use, unload) around the
    // finger, like on the map.
    void BarterScreen::openActionMenu(MuiContext& ui, int list, Object* item)
    {
        BarterAction action;
        action.type = BarterActionType::OpenActionMenu;
        action.playerSide = list == LIST_PLAYER || list == LIST_PLAYER_TABLE;
        action.item = item;
        action.onTable = list == LIST_PLAYER_TABLE || list == LIST_BARTERER_TABLE;
        muiToScreen(ui.pointerX(), ui.pointerY(), &(action.x), &(action.y));
        barterQueueAction(action);
    }

    void BarterScreen::handleTap(int list, Object* item)
    {
        switch (list) {
        case LIST_PLAYER:
            queue(BarterActionType::MoveToTable, true, item);
            break;
        case LIST_PLAYER_TABLE:
            queue(BarterActionType::MoveFromTable, true, item);
            break;
        case LIST_BARTERER_TABLE:
            queue(BarterActionType::MoveFromTable, false, item);
            break;
        case LIST_BARTERER:
            queue(BarterActionType::MoveToTable, false, item);
            break;
        }
    }

    void BarterScreen::handleDrop(MuiContext& ui, const BarterView& view)
    {
        int payload;
        if (!ui.dragging(&payload)) {
            return;
        }

        int list = payload / kPayloadListStride;
        int index = payload % kPayloadListStride;
        if (list < 0 || list >= LIST_COUNT || index >= static_cast<int>(lists[list].size())) {
            return;
        }
        Object* item = lists[list][index].item;

        // Player's item over another party member's tab: give it.
        if (list == LIST_PLAYER) {
            for (int tab = 0; tab < static_cast<int>(partyTabRects.size()); tab++) {
                if (tab != view.partyIndex && ui.dropped(partyTabRects[tab], nullptr)) {
                    if (inventoryPartyMemberIsReachable(view.party[tab])) {
                        queue(BarterActionType::GiveToPartyMember, true, item, tab);
                    } else {
                        muiNotifyPartyMemberOutOfReach(view.party[tab]);
                    }
                    return;
                }
            }
        }

        int target = -1;
        switch (list) {
        case LIST_PLAYER:
            target = LIST_PLAYER_TABLE;
            break;
        case LIST_PLAYER_TABLE:
            target = LIST_PLAYER;
            break;
        case LIST_BARTERER_TABLE:
            target = LIST_BARTERER;
            break;
        case LIST_BARTERER:
            target = LIST_BARTERER_TABLE;
            break;
        }

        if (target != -1 && ui.dropped(listRects[target], nullptr)) {
            handleTap(list, item);
        }
    }

    // Dragged item under the finger with its name, weight and price in this
    // deal (weight only when bartering with a party member).
    void BarterScreen::drawDragged(MuiContext& ui, const BarterView& view)
    {
        int payload;
        if (!ui.dragging(&payload)) {
            return;
        }

        int list = payload / kPayloadListStride;
        int index = payload % kPayloadListStride;
        if (list < 0 || list >= LIST_COUNT || index >= static_cast<int>(lists[list].size())) {
            return;
        }

        const MuiListItem& entry = lists[list][index];
        bool playerSide = list == LIST_PLAYER || list == LIST_PLAYER_TABLE;
        int price = view.partyMemberBarter ? -1 : barterGetItemPrice(entry.item, 1, playerSide);
        muiDrawDraggedItem(ui, entry.item, entry.quantity, price);
    }

} // namespace

void muiBarterInit()
{
    if (!muiIsEnabled() || gBarterScreen != nullptr) {
        return;
    }

    gBarterScreen = new BarterScreen();
    if (messageListInit(&(gBarterScreen->messageList))) {
        gBarterScreen->messageListLoaded = messageListLoadInLanguage(&(gBarterScreen->messageList), "game\\ce.msg", gameCharsetUiLanguage());
    }
    muiPush(gBarterScreen);
}

void muiBarterExit()
{
    if (gBarterScreen == nullptr) {
        return;
    }

    muiRemove(gBarterScreen);
    if (gBarterScreen->messageListLoaded) {
        messageListFree(&(gBarterScreen->messageList));
    }
    delete gBarterScreen;
    gBarterScreen = nullptr;
}

} // namespace fallout
