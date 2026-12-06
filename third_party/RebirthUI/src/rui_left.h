// The left column of Materia & Equipment, rearranged while the framework adds category rows (owner, 2026-12-04): the
// Attributes' ten stats in two columns of five, the Attributes and the Materia block moved down by the height that
// frees, and the category list grown into the room left below it. With the game's 3 rows nothing here runs.
#pragma once
#include <stdint.h>
#include "rui_game.h"
#include "rui_panels.h"

namespace rui {

constexpr int kLeftSlots = 24;
constexpr int kLeftLines = 2 * kStatRowsFreed;    // the separators the two columns don't use: the panel's and the window's
constexpr int kFadedWidgets = 4 + kStatRows;      // the Attributes' title bar, its text, the panel, the window's box, ruler

// What a recorded slot moves with: the Materia block (it fades with the categories), the Attributes (they stay on
// screen through the game's fades), or the category list (it grows with the rows, not with the stage).
enum SlotGroup : uint8_t { GroupMateria = 0, GroupAttributes = 1, GroupList = 2 };

// A canvas slot the framework changes: as the game laid it out, and as the rearranged column has it.
struct SlotRecord {
    void* slot;
    AnchorData vanilla;
    AnchorData moved;
    uint8_t group;             // SlotGroup
};

// A stat cell's line as last fitted (rui_panels.h FitStatLine).
struct StatLine {
    void* cell;
    uint32_t signature;        // its texts and the difference's visibility when it was fitted (0: not fitted)
    float scale;               // the value's and the difference's (the label keeps the game's size)
    float widths[3];           // label, value, difference: as measured (logged)
};

// Where the window is (rui_left.cpp StageOf): the member list, the category list, an item list, an item list on its
// way in that the game hasn't faded in yet (the categories still show), or the game's Set Materia screen (its Materia
// panel and Attributes as the game has them).
enum LeftStage : uint8_t {
    StageNone = 0, StageMemberList = 1, StageCategories = 2, StageItemList = 3, StageItemWait = 4, StageSetMateria = 5
};

constexpr int kItemListStates = 4;

struct LeftState {
    void* window;              // the window these records belong to
    uint8_t measured;          // the rulers were read and the slots recorded
    uint8_t refused;           // this window's column can't be rearranged: not tried again
    uint8_t materia_applied;   // the Materia block's moves are in place
    uint8_t attrs_applied;     // the Attributes' moves (and the hidden separators) are in place
    uint8_t columns;           // the stat cells are in two columns
    uint8_t cells_read;        // a built cell's icon and value were read (stats.icon_left, stats.value_right)
    uint8_t cells_refused;     // ... and couldn't be: logged once
    uint8_t stage;             // the stage last logged (LeftStage; StageNone without the framework's rows)
    uint8_t box_unclipped;     // the Attributes list's clipping turned off (the columns reach past the list's edge)
    uint8_t box_clipping;      // ... as the game had it
    uint8_t list_sized;        // the scrolling category box is sized and culled to its rows
    uint8_t list_auto;         // ... its slot's auto-size, as the game had it
    uint8_t view_more;         // the Attributes list shows View More's items (logged on change)
    uint8_t comparison;        // a stat line shows a difference (logged on change)
    uint8_t have_state;        // `state` was read
    uint8_t state;             // the window state last seen (logged on change)
    uint8_t open_state;        // the state the window opened in (its member list): never an item list's
    uint8_t item_state_count;
    uint8_t item_states[kItemListStates];   // states seen while an item list had the input
    // ---- the way the window goes (turn 4) ----
    uint8_t press_pending;     // the game took a category press: the next state off the categories is an item list's
    uint8_t press_ticks;       // ticks it has waited with the categories still in (rui_left.cpp kPressTicks)
    uint8_t item_path;         // the window left the categories for an item list, and isn't back yet
    uint8_t item_leaving;      // ... and the item list is closing (a key or an item press changed its state)
    uint8_t item_steps;        // ... the states it has gone through since the categories
    uint8_t item_fading;       // ... and the game is swapping the categories for it (or has)
    uint8_t attrs_target;      // where the Attributes are heading (1: rearranged)
    uint8_t ticking;           // the window's tick runs: the Attributes dip through the game's fades
    uint8_t dipping;           // the Attributes are fading out and in around their move
    uint8_t dip_switched;      // ... and have moved
    uint8_t labels_frozen;     // View More has shown other items: the cells' stats are known by their labels
    uint8_t shadows_set;       // the category box's scroll shadows are tinted as the item list box's
    float shadow_alpha[2];     // ... as the game had them (top, bottom tint alpha)
    uint8_t have_scroll;
    int32_t settle;            // ticks left that keep the cells in place (the list sets them up as it draws)
    float dip_time, dip_opacity;
    void* materia_canvas;      // the canvas the Materia widgets share (null: not theirs alone)
    float materia_opacity;     // ... its own opacity, as the game had it
    float materia_written;     // ... the opacity last set (-1: none)
    uint8_t materia_fought;    // ... something else changed it: logged once
    uint8_t materia_home;      // the Materia block is heading for the game's own place (Set Materia shows it there)
    uint8_t at_home;           // ... it was put there, and shows there
    uint8_t home_logged;       // ... and was logged there
    uint8_t rows_dip;          // the dip under way carries the Materia block to or from the game's place (the category
                               // rows past the game's three fade with it: LeftLowerRows)
    float scroll;              // the category box's scroll offset last logged
    float list_pitch;          // its row pitch
    float list_overlap;        // ... and how far a cell reaches past it
    float faded_opacity[kFadedWidgets];   // the Attributes' widgets' own opacity
    void* faded[kFadedWidgets];
    uint32_t labels[kStatRows];           // each stat's label as the list first wrote it (0: not seen yet)
    uint8_t line_vis[kLeftLines];
    void* lines[kLeftLines];   // the separators hidden while rearranged (null where the window has no ruler)
    StatGeometry stats;
    float room;                // units freed below the category list (in the canvas the moved widgets share)
    float list_grown;          // units the category list grew by
    void* list_slot;           // the scrolling category box's slot (its layout recorded in slots) ...
    Margin list_culling;       // ... and its culling, as the game had it
    int32_t list_rows;         // the rows it is sized to
    uint8_t fit_refused;       // a stat line's texts couldn't be measured: logged once
    uint32_t fit_signature;    // all the stat lines' signatures, last logged
    StatLine fit[kStatRows];
    int32_t slot_count;
    SlotRecord slots[kLeftSlots];
};

// Reads the left column once per window, changing nothing on screen: the Attributes' rulers, the scale they are drawn
// at, the slots that move. Returns the px the rearranged column frees below the category list, or 0 when it can't be
// rearranged (a widget isn't where the header dump puts it, a slot can't be laid out, the rulers aren't even).
float LeftMeasure(LeftState* st, void* window);

// Follows the window's stage when `want` (StageOf): the categories rearranged; an item list with the game's
// Attributes under it once the game fades it in; the member list's Attributes as the game has them; Set Materia's
// Attributes and Materia block as the game has them, shown. Elsewhere the Materia block stays moved and shows only
// over rearranged Attributes. Keeps the
// stat cells in their columns and each stat line fitted in its column: the game's list makes and reuses them and
// writes their texts, so this runs at each hook on the screen; it calls the game only for what isn't in place.
void LeftSync(LeftState* st, void* window, bool want);

// The window's tick, each frame: a state no hook saw is followed, and a stage change the Attributes make is a dip
// (out, moved, back in) through the game's own fade, the Materia block's canvas faded with the rearranged Attributes.
void LeftTick(LeftState* st, void* window, bool want, float delta);

// Grows the category list's widget by px (from the game's layout; 0 puts it back). A list that scrolls shows `rows`
// whole rows of `pitch`: its box is sized to them, at the item list's width, and culls the rows past them.
void LeftGrowList(LeftState* st, void* window, float px, bool scrolls, int rows, float pitch);

// An item list has the input (its select or press): the window's state now is an item list's, unless it is the
// categories' or the one the window opened in.
void LeftItemListState(LeftState* st, void* window);

// Around the game's category press for one of its own rows: the state it leaves the categories for is an item list's.
void LeftCategoryPress(LeftState* st, void* window);

// Before a key the window gets, or an item press: the window's state now (0xff for another window). A key clears a
// pending category press: a press it makes sets its own after this.
uint8_t LeftBeforeInput(LeftState* st, void* window, bool key);

// After a key or an item press: in an item list, a changed state means the list is closing.
void LeftAfterInput(LeftState* st, void* window, uint8_t before);

// The category rows past the game's three, as a share of their own opacity (rui_screen.cpp applies it to their cells).
// Set Materia lays the Materia block out under the game's three rows, where the roomy list's fourth row is (the
// sockets2 turn: its header over the lower half of "Loadouts"), so they show none of themselves while the block is
// there, and fade out and back in with the Attributes' dip that carries the block there and back. 1 elsewhere.
float LeftLowerRows(const LeftState* st);

// The first row the scrolling category box shows whole (from its scroll offset, last tracked); 0 for a list that
// doesn't scroll. The rows past the game's three are counted from it.
int LeftFirstRow(const LeftState* st);

// Puts back everything the framework changed, as the game had it. Records for another window are dropped untouched.
void LeftRestore(LeftState* st, void* window);

}  // namespace rui
