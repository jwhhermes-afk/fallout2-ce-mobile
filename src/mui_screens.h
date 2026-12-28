#ifndef FALLOUT_MUI_SCREENS_H_
#define FALLOUT_MUI_SCREENS_H_

#include <functional>
#include <string>
#include <vector>

#include "hud_layout.h"
#include "message.h"
#include "mui.h"
#include "mui_icons.h"
#include "obj_types.h"

namespace fallout {

struct InventoryTextPart;

// The port's pages and its author's (the main menu, the about section).
constexpr const char* kPortSourceUrl = "https://github.com/imbaner/fallout2-ce-mobile";
constexpr const char* kPortIssuesUrl = "https://github.com/imbaner/fallout2-ce-mobile/issues";
constexpr const char* kPortTelegramUrl = "https://t.me/imbaner";
constexpr const char* kPortYouTubeUrl = "https://www.youtube.com/@imbaner_dev";
constexpr const char* kPortThanksUrl = "https://boosty.to/imbaner";

// Parts shared by the mobile UI game screens (talk, barter, later loot and
// inventory).

// Tabs of the dialog screens at the right edge.
enum class MuiDialogTab {
    Talk,
    Barter,
    Review,
    // Party member control (party members only).
    Party,
};

// Dialog screens' content area and the tab column at the right edge (upright:
// the row at the bottom), the same on every dialog screen.
void muiDialogLayout(MuiContext& ui, MuiRect* content, MuiRect* tabs);

// Where a game screen lays out. Phones: the safe area with its tabs
// (`muiDialogLayout`). With windows (`muiUsesWindows`): a
// window centered over the dimmed world (smaller than the screen, the UI
// size included), the tab column outside it at its top right, the window
// moved left when the column doesn't fit next to it (4:3).
struct MuiScreenFrame {
    // The window (phones: the screen).
    MuiRect window;
    MuiRect content;
    // Tab column (`muiGameScreenTabs`, `muiDialogTabs`).
    MuiRect tabs;
    bool windowed = false;
    // A tap on the world outside the window and its tabs: the screen's Back.
    bool tappedOutside = false;
};

// Lays out a game screen and draws its background: phones - [background]
// over the screen; windows - the world (screens of the title menu: its
// picture, [overTitle]) dimmed as under the game menu and the window's panel
// of [background].
MuiScreenFrame muiScreenFrame(MuiContext& ui, MuiColor background, bool overTitle = false);

// The same layout, nothing drawn (`tappedOutside` not set).
MuiScreenFrame muiScreenFrameLayout(MuiContext& ui);

// The screens' tall layouts (the tablet's, one part over another) rather
// than the phone's (side by side): by the screen's room and shape
// (`muiScreenPlan`), in a window or not.
bool muiIsTallContent(MuiContext& ui);

// The screens' upright layouts, for a phone held so: everything one under
// another in the phone's sizes, the tabs in a row at the bottom.
bool muiIsUprightContent(MuiContext& ui);

// Tab column outside [rect] at its top right (screens with a card of their
// own size, the elevator).
MuiRect muiTabsBeside(MuiContext& ui, const MuiRect& rect);

// Tab buttons in [column], or in a row (barter only when available), returns the tapped
// tab or -1.
int muiDialogTabs(MuiContext& ui, const MuiRect& column, MuiDialogTab active, bool barterAvailable, bool partyAvailable);

// Square tab button of a tab column: icon, highlighted when [active].
// Returns true when tapped while not active (with the button sound unless
// [sound] is false: what it opens plays its own).
bool muiTabButton(MuiContext& ui, const std::string& id, const MuiRect& rect, MuiIcon icon, bool active, bool sound = true);

// Game screens switched between with the tabs at the right edge (the HUD's
// inventory, character, Pip-Boy and map buttons).
enum class MuiGameScreenTab {
    None,
    Back,
    Inventory,
    Character,
    Pipboy,
    Map,
};

// Back, then the game screens' tabs ([active] highlighted) in [column] or a
// row;
// [screens] false - back only. Widget ids "<idPrefix>.back",
// "<idPrefix>.inventory", ... Returns the tapped tab.
MuiGameScreenTab muiGameScreenTabs(MuiContext& ui, const MuiRect& column, const std::string& idPrefix, MuiGameScreenTab active, bool screens);

// Switches to the screen of [tab] (not back): posts the game's command of the
// HUD button opening it (the game's own rules and sound, run once the
// showing screen, which closes itself, is gone), keeps the frame until it
// shows. Returns false when the game wouldn't open it now (combat: action
// points for the inventory, no Pip-Boy): the game's message shows, the
// showing screen stays.
bool muiSwitchGameScreen(MuiContext& ui, MuiGameScreenTab tab);

// Action points opening the inventory costs now (combat, dude's turn);
// false when it's free. [blocked] - not enough of them.
bool muiInventoryCost(std::u32string* text, bool* blocked);

// Small number at the top right corner of [button] (costs), red when
// [warning].
void muiDrawCostBadge(MuiContext& ui, const MuiRect& button, const std::u32string& text, bool warning);

// Sections inside one screen (settings): text buttons down [column] (ids
// "<idPrefix>.<index>"), [selected] highlighted, [marked] ones with a dot
// (changed). Returns the section tapped, else [selected]. Moving between
// screens stays with the tab column at the right edge. [roomy] - the tablet
// windows' sizes.
int muiSectionList(MuiContext& ui, const std::string& idPrefix, const MuiRect& column, const std::vector<std::u32string>& labels, int selected, const std::vector<bool>& marked, bool roomy = false);

// Where [map] / [elevation] is: "city · map" as the game names them (empty
// for an unknown map).
std::u32string muiPlaceText(int map, int elevation);

// The world map as the party knows it over [rect], [area] on it marked: a
// finger moves it, two zoom. [reset] - it's shown anew, with the area and the
// party in view (mui_worldmap.cc).
void muiWorldmapPicture(MuiContext& ui, const MuiRect& rect, int area, bool reset);
// The same with names from [names] (MAP.MSG loaded by the caller: the game
// loads it only for a game, not in the main menu).
std::u32string muiPlaceText(int map, int elevation, MessageList* names);

// The saves' import ([import]) or export, as the settings' "Game files" do
// them (mui_preferences.cc): Android - the app's screen over the game; the
// browser - its save exchange. The screen showing waits until it's back.
void muiExchangeSaves(bool import);

// Game menu (mui_options.cc) over what shows: continue, save and load if
// [saveLoad], settings, exit; [place] in its header (the current map's if
// null). Returns 1 if a game was saved or loaded.
int muiGameMenuRun(bool saveLoad, const std::u32string* place);

// Visual unavailable state shared by game-screen tabs and HUD buttons.
// Leaves the touch target active so the game's existing feedback still runs.
void muiDrawUnavailableOverlay(MuiContext& ui, const MuiRect& button, float radiusDp);

// Talk screen opens its review panel when it shows next.
void muiGameDialogOpenReview();
// Talk screen opens its party member control panel when it shows next.
void muiGameDialogOpenParty();

// Popup list of actions (party orders, later skills): rows with an icon and
// a name next to [anchor] (output pixels), on the side with room that
// doesn't cover [avoid] (what the actions are for). Tap on a row calls
// [onChoose] with its index and closes the list, tap outside closes it.
// [keepOpen] (optional) closes it when it returns false (e.g. the HUD is
// hidden). Row widget ids are "<id>.<index>".
struct MuiActionItem {
    MuiIcon icon;
    std::u32string label;
    // Shown at the right (skill value).
    std::u32string detail;
    // Disabled items are dimmed and can't be chosen.
    bool enabled = true;
    // The value set now: its key is lit.
    bool chosen = false;
};

void muiShowActionList(const std::string& id, const std::vector<MuiActionItem>& items, const MuiRect& anchor, const MuiRect& avoid, std::function<void(int)> onChoose, std::function<bool()> keepOpen = nullptr);
void muiCloseActionList();
bool muiIsActionListOpen(const std::string& id);

// The same list for synchronous game flows (skilldex): returns the chosen
// index or -1.
int muiChooseAction(const std::string& id, const std::vector<MuiActionItem>& items, const MuiRect& anchor, const MuiRect& avoid);

// Rect of [width] x [height] next to [anchor] (right, left, below, above)
// inside the safe area, not over [avoid] when possible.
MuiRect muiPlacePopup(MuiContext& ui, const MuiRect& anchor, const MuiRect& avoid, float width, float height);

// Screen rect of [object] (output pixels) as the world view shows it.
bool muiObjectRect(Object* object, MuiRect* rect);

// Where popups for a skill or item used on [target] stand: next to the
// target, or next to HUD element [fallback] (no target).
void muiPopupAnchor(Object* target, HudElementId fallback, MuiRect* anchor, MuiRect* avoid);

// Frame of the movie playing in the mobile UI player (`gameMovieStartMobile`)
// fit into [rect] on black, its subtitle at the bottom.
void muiDrawMovie(MuiContext& ui, const MuiRect& rect);

// Item categories of the lists (like the Inventory Filter mod), taken from
// game item types.
enum class MuiItemFilter {
    All,
    Weapons,
    WeaponsAndAmmo,
    Armor,
    Drugs,
    Ammo,
    Misc,
    Count,
};

struct MuiItemFilterState {
    MuiItemFilter filter = MuiItemFilter::All;
    // Long press on weapons: firearms only.
    bool gunsOnly = false;
};

bool muiItemMatchesFilter(Object* item, const MuiItemFilterState& state);

// Row of filter buttons over [rect], ids start with [id].
void muiItemFilterRow(MuiContext& ui, const std::string& id, const MuiRect& rect, MuiItemFilterState* state);

struct MuiListItem {
    Object* item;
    int quantity;
};

// Items of [owner] as the game lists them (newest first), money first,
// filtered.
std::vector<MuiListItem> muiInventoryItems(Object* owner, const MuiItemFilterState& state);

// Total weight of the listed items.
int muiItemsWeight(const std::vector<MuiListItem>& items);

// Order of an item list, chosen from the key under it (`muiSortMenu`).
enum class MuiItemSort {
    // The game's.
    None,
    // The heaviest first.
    Weight,
    // The most expensive first.
    Price,
    // What costs the most for its weight first.
    Value,
    Count,
};

// Cost of the whole stack where it's not the item's own (a trader's price).
using MuiItemCost = std::function<int(const MuiListItem&)>;

// Stacks count as a whole (a stack's price for its weight is its item's);
// equal ones keep their order, money stays first by price.
void muiSortItems(std::vector<MuiListItem>& items, MuiItemSort sort, const MuiItemCost& cost = nullptr);

// The choice of the order next to the key [anchor]. [keepOpen] as for
// `muiShowActionList`.
void muiSortMenu(const std::string& id, const MuiRect& anchor, MuiItemSort current, std::function<void(MuiItemSort)> onChoose, std::function<bool()> keepOpen);

// The one item cell size of every screen's grid, px ([roomy] - the tablet
// windows' tall layouts): grids take the column count keeping their cells
// nearest it (`muiItemColumns`).
float muiItemCellSize(MuiContext& ui, bool roomy);

// Columns of [gap]-spaced cells across [width] nearest that size.
int muiItemColumns(MuiContext& ui, float width, float gap, bool roomy);

// What [owner] carries: critters - weight / carry weight ([over] when above
// it), the rest - weight.
std::u32string muiCarriedText(Object* owner, bool* over);
// How full it is for a gauge (more than 1 - over), below 0 - no limit.
float muiCarriedRatio(Object* owner);

// Containers' room as the game's inventory tells it: their items' size and
// the capacity (`containerGetMaxSize`) - a volume, not a weight. False for
// the rest (no limit).
bool muiContainerVolume(Object* owner, int* used, int* capacity);

// Weight above what can be carried.
constexpr MuiColor kMuiOverLimit = muiRgb(0xFF4A3A);

// A summary line (`InventoryTextPart`s) from [x, y] in [width]: labels
// dim, values bright; a part goes on the next line where it doesn't fit
// (one too long for a line wraps on its own), and with [labelOnNewLine]
// every label after the first starts one. Returns the height; measures
// only without [draw].
float muiDrawTextParts(const std::vector<InventoryTextPart>& parts, float x, float y, float width, float lineHeight, float size, bool labelOnNewLine, bool draw);

// Item cell without the count: frame and inventory art (crisp pixels).
void muiDrawItemImage(MuiContext& ui, const MuiRect& rect, Object* item, bool pressed);

// Its parts, for cells with a frame of their own: the art alone, and the
// count at the bottom right as `muiDrawItemCell` shows it.
void muiDrawItemArt(MuiContext& ui, const MuiRect& rect, Object* item);
void muiDrawItemAmount(MuiContext& ui, const MuiRect& rect, Object* item, int quantity);

// Item cell: `muiDrawItemImage` and how many of it [quantity] of its stack
// are (`itemStackAmount`: ammo in rounds, always, as the game shows), at the
// top right [price] (barter: of one in the deal; < 0: not shown).
void muiDrawItemCell(MuiContext& ui, const MuiRect& rect, Object* item, int quantity, bool pressed, int price = -1);

// What the list is sorted by at the top left of the cell, or at the bottom left
// (barter's prices are at the top): weight or cost of the whole stack, cost of
// a unit of weight. Not on money by price.
void muiDrawItemSortValue(MuiContext& ui, const MuiRect& rect, const MuiListItem& entry, MuiItemSort sort, const MuiItemCost& cost = nullptr, bool atBottom = false);

// Sort mark centered at ([x], [y]): lines getting shorter downwards.
void muiDrawSortMark(float x, float y, float size, float thickness, MuiColor color);

// The dragged item under the finger: its cell ([quantity] of its stack) and,
// above, its name with how many the least part that moves is (one, ammo's
// first clip in rounds), its weight and [price] (< 0: not shown).
void muiDrawDraggedItem(MuiContext& ui, Object* item, int quantity, int price);

// Party member tabs (barter, loot): one out of reach
// (`inventoryPartyMemberIsReachable`) is dimmed, a tap or a drop on it says
// why.
void muiNotifyPartyMemberOutOfReach(Object* critter);

} // namespace fallout

#endif /* FALLOUT_MUI_SCREENS_H_ */
