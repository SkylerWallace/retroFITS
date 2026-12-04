// The left column rearranged for a long category list (rui_left.h).
//
// - Two columns: the Attributes list (UEndStatusList::StatusList, a virtual scroll box of ten stat cells) keeps its
//   size and cells; each cell is moved as a whole by render translation (row-major: Attack | Magic Attack, Defense |
//   Magic Defense, ...), and its value and difference move left by half a cell, so they end at their column's right
//   edge. The game's own setup keeps writing the cells' text and colours (the stat comparison) unchanged.
// - The five rows that frees (5 stat pitches, from the list's own measure and padding) go to the category list: the
//   Attributes (its header bar, title and panel) and the Materia block (header bar, title, socket rows) move down by
//   that much through their canvas slots, the Attributes background gets as much shorter at the bottom, and the five
//   separators below the last row are hidden. Playtime and gil don't move. The category list grows into the room.
// - Every slot change is a SetLayout from the slot's vanilla layout, recorded the first time; putting things back is
//   the same call with the record.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string.h>
#include "rui_left.h"
#include "rui_game.h"
#include "rui_internal.h"
#include "rui_screen.h"

namespace rui {
namespace {

namespace L = layout;

// The widgets that move down, as fields of the window (UEndEquipWindow, or its blueprint UEquip_C).
constexpr uint32_t kMovedWidgets[] = {
    L::kEquipMateriaTitle, L::kWindowMateriaTitleText, L::kWindowMateriaBlock,    // Materia
    L::kEquipStatusTitle, L::kEquipStatusTitleText, L::kWindowStatusList,         // Attributes
};
constexpr int kMovedCount = int(sizeof kMovedWidgets / sizeof kMovedWidgets[0]);

SlotRecord* Record(LeftState* st, void* slot)
{
    for (int i = 0; i < st->slot_count; ++i)
        if (st->slots[i].slot == slot) return &st->slots[i];
    if (st->slot_count == kLeftSlots) return nullptr;
    SlotRecord& rec = st->slots[st->slot_count];
    rec.slot = slot;
    if (!ReadBytes(slot, L::kSlotLayout, &rec.vanilla, sizeof rec.vanilla)) return nullptr;
    ++st->slot_count;
    return &rec;
}

void* SlotOf(const void* widget) { return ReadPtr(widget, L::kWidgetSlot); }

bool SameLayout(void* slot, const AnchorData& want)
{
    AnchorData now;
    return ReadBytes(slot, L::kSlotLayout, &now, sizeof now) && memcmp(&now, &want, sizeof now) == 0;
}

void PutBack(LeftState* st)
{
    for (int i = 0; i < st->slot_count; ++i)
        if (!SameLayout(st->slots[i].slot, st->slots[i].vanilla)) Game().set_layout(st->slots[i].slot, st->slots[i].vanilla);
}

void* StatusBox(void* window) { return ReadPtr(ReadPtr(window, L::kWindowStatusList), L::kStatusBox); }

void* StatusLine(void* window, int k) { return ReadPtr(ReadPtr(window, L::kWindowStatusList), L::kStatusLines + 8u * uint32_t(k)); }

bool Translation(const void* widget, Vec2* out) { return ReadBytes(widget, L::kWidgetTranslation, out, sizeof *out); }

void MoveTo(void* widget, Vec2 want)
{
    Vec2 now;
    if (widget && Translation(widget, &now) && (now.x != want.x || now.y != want.y)) Game().set_translation(widget, want.x, want.y);
}

// The stat cells in place (columns) or back where the list puts them (vanilla).
void PlaceCells(LeftState* st, void* window, bool columns)
{
    void* box = StatusBox(window);
    for (int i = 0; box && i < kStatRows; ++i) {
        void* cell = Game().child_at(box, i);
        if (!cell) continue;
        const Vec2 shift = columns ? StatCellShift(i, st->cell_width, st->stat_pitch) : Vec2{0.0f, 0.0f};
        const Vec2 text = columns ? StatValueShift(st->cell_width) : Vec2{0.0f, 0.0f};
        MoveTo(cell, shift);
        MoveTo(ReadPtr(cell, L::kStatCellValue), text);
        MoveTo(ReadPtr(cell, L::kStatCellDifference), text);
    }
}

// The row pitch and cell width of the Attributes list, from its own measure and padding.
bool MeasureStats(void* window, float* pitch, float* width)
{
    void* status = ReadPtr(window, L::kWindowStatusList);
    void* box = StatusBox(window);
    int32_t count = -1;
    if (!box || !ReadI32(box, L::kBoxItemCount, &count) || count != kStatRows) {
        Log("left column: the Attributes list has %d items, not the %d stats; the column stays as the game has it", count,
            kStatRows);
        return false;
    }
    Vec2 size{};
    Margin pad{};
    if (!Game().measure_status(status, 0, &size) || !ReadBytes(box, L::kBoxSlotPadding, &pad, sizeof pad)) {
        Log("left column: the Attributes list can't be measured");
        return false;
    }
    *pitch = size.y + pad.top + pad.bottom;
    *width = size.x;
    if (*pitch <= 0.0f || *pitch > 400.0f || *width <= 0.0f) {
        Log("left column: the Attributes rows measure %.1f x %.1f; the column stays as the game has it", size.x, *pitch);
        return false;
    }
    return true;
}

}  // namespace

float LeftMakeRoom(LeftState* st, void* window)
{
    if (st->window != window) {
        memset(st, 0, sizeof *st);
        st->window = window;
    }
    if (st->applied) return st->freed;
    if (st->refused) return 0.0f;
    st->refused = 1;                    // until everything below is done
    float pitch = 0.0f, width = 0.0f;
    if (!MeasureStats(window, &pitch, &width)) return 0.0f;
    const float freed = float(kStatRowsFreed) * pitch;
    // Every slot first, then the calls: all of them, or none.
    void* slots[kMovedCount + 1];   // and the Attributes background
    int n = 0;
    for (uint32_t offset : kMovedWidgets) slots[n++] = SlotOf(ReadPtr(window, offset));
    slots[n++] = SlotOf(ReadPtr(ReadPtr(window, L::kWindowStatusList), L::kStatusBg));
    for (int i = 0; i < n; ++i)
        if (!slots[i] || !Record(st, slots[i])) {
            Log("left column: widget %d of %d has no canvas slot to move; the column stays as the game has it", i + 1, n);
            return 0.0f;
        }
    for (int i = 0; i < n; ++i) {
        const SlotRecord* rec = Record(st, slots[i]);
        const bool background = i == n - 1;
        const AnchorData want = background ? GrownBottom(rec->vanilla, -freed) : MovedDown(rec->vanilla, freed);
        if (!Game().set_layout(slots[i], want)) {
            Log("left column: SetLayout couldn't be called on widget %d of %d; everything goes back", i + 1, n);
            PutBack(st);
            return 0.0f;
        }
    }
    for (int k = 0; k < kStatRowsFreed; ++k) {
        void* line = StatusLine(window, kStatRows - kStatRowsFreed + k);
        st->line_vis[k] = VisCollapsed;
        ReadU8(line, L::kWidgetVisibility, &st->line_vis[k]);
        if (line) Game().set_visibility(line, VisCollapsed);
    }
    st->applied = 1;
    st->refused = 0;
    st->freed = freed;
    st->stat_pitch = pitch;
    st->cell_width = width;
    Log("left column: Attributes in two columns (rows %.1f px, cells %.1f px): %.1f px freed below the category list",
        pitch, width, freed);
    PlaceCells(st, window, true);
    return freed;
}

void LeftGrowList(LeftState* st, void* window, float px)
{
    if (st->window != window || px == st->list_grown) return;
    void* list = ReadPtr(window, L::kWindowCategoryList);
    void* widgets[2] = {list, ReadPtr(list, L::kListBox)};
    for (void* widget : widgets) {
        void* slot = SlotOf(widget);
        uint8_t auto_size = 0;
        // An auto-sized slot takes the widget's desired size: the box's desired count already gives it the rows.
        if (!slot || !ReadU8(slot, L::kSlotAutoSize, &auto_size) || auto_size) continue;
        const SlotRecord* rec = Record(st, slot);
        if (rec) Game().set_layout(slot, GrownBottom(rec->vanilla, px));
    }
    st->list_grown = px;
}

void LeftKeepColumns(LeftState* st, void* window)
{
    if (!st->applied || st->window != window) return;
    int32_t count = -1;
    // "View More" or another list in the same box: the cells go back where the list puts them while it shows.
    PlaceCells(st, window, ReadI32(StatusBox(window), L::kBoxItemCount, &count) && count == kStatRows);
}

void LeftRestore(LeftState* st, void* window)
{
    if (st->window != window) {
        memset(st, 0, sizeof *st);
        st->window = window;
        return;
    }
    if (st->applied) {
        PlaceCells(st, window, false);
        for (int k = 0; k < kStatRowsFreed; ++k)
            if (void* line = StatusLine(window, kStatRows - kStatRowsFreed + k)) Game().set_visibility(line, st->line_vis[k]);
        Log("left column: back as the game has it");
    }
    PutBack(st);
    const uint8_t refused = st->refused;    // a window that refused once isn't tried again
    memset(st, 0, sizeof *st);
    st->window = window;
    st->refused = refused;
}

}  // namespace rui
