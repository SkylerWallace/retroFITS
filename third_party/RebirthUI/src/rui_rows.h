// Pure row logic: which row each cell of the category list shows, and the layout for a row count. No Windows, no game:
// tested offline (tests/rows_test.cpp).
#pragma once
#include <stdint.h>
#include <string.h>
#include "rui_registry.h"

namespace rui {

constexpr int kVanillaRows = 3;                 // weapon, armour, accessory
constexpr int kMaxLeadCells = kVanillaRows + 16;   // the game's rows and another mod's, before the framework's
constexpr int kMaxCells = kMaxLeadCells + kMaxRows;

// One cell of the category list: a vanilla row (0-2), a framework row (index into Registry::rows), or neither: a row
// another mod added itself, which the framework leaves to that mod.
struct Cell {
    int8_t vanilla;   // 0-2, or -1
    int8_t row;       // index into rows, or -1
};

struct CellMap {
    int count;
    Cell cells[kMaxCells];
};

// The framework's rows go by order, then by id.
inline bool RowAfter(int32_t order_a, const char* id_a, int32_t order_b, const char* id_b)
{
    return order_a > order_b || (order_a == order_b && strncmp(id_a, id_b, sizeof RowRecord::id) > 0);
}

// Vanilla rows first (they hold orders 0, 1, 2), then the rows another mod added itself (`lead` is the list's count
// before the framework's rows: 3, or more when another mod set its own), then framework rows by order, then by id. A
// row order below 3 still comes after them: the framework never moves rows it doesn't own.
inline CellMap MapCells(const RowRecord* rows, int row_count, int lead = kVanillaRows)
{
    CellMap map{};
    if (lead < kVanillaRows) lead = kVanillaRows;
    if (lead > kMaxLeadCells) lead = kMaxLeadCells;
    for (int i = 0; i < lead; ++i) map.cells[map.count++] = Cell{int8_t(i < kVanillaRows ? i : -1), -1};
    int picked[kMaxRows];
    int n = 0;
    for (int i = 0; i < row_count && i < kMaxRows; ++i)
        if (rows[i].used) picked[n++] = i;
    for (int a = 1; a < n; ++a) {               // insertion sort: at most 16
        const int x = picked[a];
        int b = a - 1;
        while (b >= 0) {
            const RowRecord& p = rows[picked[b]];
            const RowRecord& q = rows[x];
            if (!RowAfter(p.order, p.id, q.order, q.id)) break;
            picked[b + 1] = picked[b];
            --b;
        }
        picked[b + 1] = x;
    }
    for (int i = 0; i < n; ++i) map.cells[map.count++] = Cell{-1, int8_t(picked[i])};
    return map;
}

// Layouts. 3 rows: vanilla. More (owner, 2026-12-04): the left column makes room (the Attributes in two columns, the
// Materia block moved down onto them) and the list shows as many rows as fit at the normal pitch, scrolling only past
// that (LayoutRoomy). If the room can't be made, the 2026-12-03 rule holds: rows squeezed into the vanilla height, 4
// visible, scrolling past that (LayoutSqueezed). When another mod has set the count itself, its layout stays
// (LayoutForeign): the framework's rows follow its rows and take its spacing and scale (owner, 2026-12-04: append,
// don't step aside).
enum Layout : int { LayoutVanilla = 0, LayoutSqueezed = 1, LayoutForeign = 2, LayoutRoomy = 3 };

struct LayoutPlan {
    Layout layout;
    int item_count;     // the scroll box's ItemCount
    int desired_count;  // rows it sizes itself for (visible rows)
    float row_pitch;    // px per row in the list
    float icon_scale;   // frame and icon render scale
    bool scrolls;
};

// The game's cell is 58 px; its bottom SlotPadding -9 gives 49 px rows (Materia Loadouts, measured in game).
constexpr float kCellPx = 58.0f;
constexpr float kVanillaPitch = 49.0f;
constexpr float kSqueezedPitch = 37.0f;     // 4 rows in the vanilla height (ML 1.0, proven in game on Epic)
constexpr float kSqueezedIconScale = 0.82f;
constexpr int kVisibleRows = 4;             // visible rows once squeezed

// rows_fit: the rows the rearranged left column has room for (0 when it couldn't be rearranged).
inline LayoutPlan PlanLayout(int cells, int rows_fit = 0)
{
    if (cells <= kVanillaRows) return {LayoutVanilla, cells, kVanillaRows, kVanillaPitch, 1.0f, false};
    if (rows_fit > kVanillaRows) {
        const int visible = cells < rows_fit ? cells : rows_fit;
        return {LayoutRoomy, cells, visible, kVanillaPitch, 1.0f, cells > visible};
    }
    return {LayoutSqueezed, cells, kVisibleRows, kSqueezedPitch, kSqueezedIconScale, cells > kVisibleRows};
}

// Another mod's layout: the box keeps its padding and visible rows (`desired`, as that mod left it); only the count grows.
inline LayoutPlan PlanForeign(int cells, int desired)
{
    if (desired <= 0) desired = cells;
    return {LayoutForeign, cells, desired, 0.0f, 0.0f, cells > desired};
}

// Row handles: (generation << 8) | (slot + 1). Generation changes on each registration so a stale handle never
// reaches a row that was reused.
inline uint32_t MakeHandle(uint32_t generation, int slot) { return (generation << 8) | uint32_t(slot + 1); }
inline int HandleSlot(uint32_t handle) { return int(handle & 0xff) - 1; }

}  // namespace rui
