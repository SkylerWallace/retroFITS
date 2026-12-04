// The left column of Materia & Equipment, rearranged while the framework adds category rows (owner, 2026-12-04): the
// Attributes' ten stats in two columns of five, the Attributes and the Materia block moved down by the height that
// frees, and the category list grown into the room left below it. With the game's 3 rows nothing here runs.
#pragma once
#include <stdint.h>
#include "rui_panels.h"

namespace rui {

constexpr int kLeftSlots = 12;

// A canvas slot the framework changed, as the game had laid it out.
struct SlotRecord {
    void* slot;
    AnchorData vanilla;
};

struct LeftState {
    void* window;              // the window these records belong to
    uint8_t applied;           // the moves are in place
    uint8_t refused;           // this window's column couldn't be rearranged: not tried again
    uint8_t line_vis[kStatRowsFreed];   // the separators the two columns don't use, as the game had them
    float freed;               // px freed below the category list
    float cell_width;          // a stat cell's width (its measure)
    float stat_pitch;          // px from one stat row to the next
    float list_grown;          // px the category list grew by
    int32_t slot_count;
    SlotRecord slots[kLeftSlots];
};

// Rearranges the left column: returns the px freed below the category list, or 0 when nothing was changed (a widget
// isn't where the header dump puts it, a call can't be made, or the Attributes list isn't the ten stats).
float LeftMakeRoom(LeftState* st, void* window);

// Grows the category list's widget and its scroll box by px (from the game's layout; 0 puts it back).
void LeftGrowList(LeftState* st, void* window, float px);

// Keeps the Attributes cells in their columns. The game's list makes and reuses them, so this runs at each screen
// update while the moves are in place; it calls the game only for a cell that isn't where it belongs.
void LeftKeepColumns(LeftState* st, void* window);

// Puts back everything the framework changed, as the game had it. Records for another window are dropped untouched.
void LeftRestore(LeftState* st, void* window);

}  // namespace rui
