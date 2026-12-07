// Rows on Materia & Equipment's category list.
//
// - The count: the window's category refresh (vtable slot 151, wrapped) sets the list to 3 items and asks it to
//   refresh. Right after it returns, the framework sets the layout (padding, desired count) for 3 + the mod rows and
//   does the same two calls with the new count (SetItemCount, RefreshItems), before the list builds its cells.
// - Another mod's rows: if the count after the game's refresh is N > 3, another mod set it and owns rows 4 to N. The
//   framework's rows follow them (N + 1 on), in that mod's layout: the padding and visible rows stay as it left them,
//   and the framework's icons take the scale of the rows before them (owner, 2026-12-04: append, don't step aside).
//   If a mod changes the count after the framework's refresh, a larger count keeps the framework's rows (that mod
//   appended after them) and a smaller one turns them off until the next refresh. Each is logged.
// - Cells 0-2 are the game's rows, and another mod's cells are that mod's: they go down the chain unchanged. A mod row's cell is set up and measured as the
//   accessory row (index 2), so it is the game's own cell, then painted with the row's text and icon. Selecting it
//   skips the game's handler: the header bar shows the row's header, the prompts hide, and the client hears on_focus.
//   Pressing it calls on_press.
// - A row flagged RUI_ROWSPEC_GAME_SELECT runs the game's select as the accessory row instead (its prompts and panels),
//   then gets its header. If the row already had focus (focus_row, the highlight coming back), the client hears
//   on_focus(1) again, with no on_focus(0) before it, so it can put back what the game's select reset (1.3.1). A press
//   the client answers with RUI_PASS runs the game's press as the accessory row, so the game opens its item list.
// - The highlight comes back: after a key on a framework row (Set Materia, a press, a member switch), the game's next
//   select that isn't the list's own navigation (window state not 4) is turned back onto that row.
// - The list reuses cells as it scrolls. What the framework changed on a cell (icon images, counter, lock, opacity) is
//   recorded the first time and put back before the game sets the cell up for another row.
// - Calls from blueprint bytecode (FFrame::Code set), the item list's hooks and anything outside the map go to the
//   game unchanged.
// - The layout (1.2): with mod rows, the left column makes room (rui_left.cpp: the Attributes in two columns, the
//   Attributes and Materia moved down) and the list shows the rows that fit at the normal pitch, scrolling past that.
//   If the room can't be made, the rows squeeze as before. Back to 3 rows, everything goes back.
// - After the refresh, a select or press on the list, and a key the window got: the left column follows the stage
//   (the game's own on the member list, from the window's state) and the gear chain's entries follow the member and
//   the rows (rui_chain.cpp).
//   The window's other hook calls keep the Attributes cells in their columns as the list builds them.
// - A row's on_refresh runs when the game sets its cell up, and when the window's tick sees the game's Set Materia screen
//   start its way out (12 -> 13, the first of its exit states, or straight back to the categories, 9-19 -> 4): the
//   return sets no cell up, so then for every row, with the changed ones repainted and the chain updated, once per visit
//   (LeavingSetMateria). The sockets2 turn saw the old value for ~0.4 s at 16 -> 4, while the overview faded in.
// - On Set Materia the game lays its Materia block out under its three rows: the roomy list's rows past them show none
//   of themselves there, fading out and back in with the left column's dip (ShowRows, rui_left.h LeftLowerRows).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string.h>
#include "rui_screen.h"
#include "rui_page.h"      // pages: hooks into rui_page.cpp, each marked "pages:"
#include "rui_internal.h"
#include "rui_chain.h"
#include "rui_game.h"
#include "rui_left.h"
#include "rui_probe.h"
#include "rui_rows.h"

namespace rui {

const char* const kIconImageNames[layout::kIconCount] = {
    "Icon_WeaponIcon", "Icon_ArmorIcon", "Icon_AccessoryIcon", "Icon_MateriaIcon", "Icon_CraftIcon", "Icon_Core",
    "Icon_WeaponCore", "Icon_BaseStatus", "Icon_PageCategory", "Icon_Other", "Icon_CoreSkill", "Icon_ItemList",
    "Icon_Currency", "Icon_Override",
};

void ShowIconImage(void* icon_item, const char* image_set, int32_t index)
{
    const GameOps& g = Game();
    for (int k = 0; icon_item && k < layout::kIconCount; ++k) {
        void* image = ReadPtr(icon_item, layout::kIconImages + 8u * uint32_t(k));
        if (!image) continue;
        const bool want = image_set && strcmp(kIconImageNames[k], image_set) == 0;
        g.set_visibility(image, want ? VisHitTestInvisible : VisCollapsed);
        if (want) g.set_selected_index(image, index);
    }
}

bool ScreenLayoutReady(const void* window)
{
    return window && LayoutResolveFrom(window) && WindowMemberOffset() && WindowStateOffset();
}

int32_t WindowMember(const void* window)
{
    int32_t m = 0;
    if (!ReadI32(window, layout::kWindowMember, &m) || m < 0 || m >= kMaxMembers) return 0;
    return m;
}

namespace {

using ExecFn = void (*)(void* context, void* stack, void* result);
using KeyDownFn = void* (*)(void* window, void* reply, const void* geometry, const void* event);
using RefreshFn = void (*)(void* window);
using TickFn = void (*)(void* window, const void* geometry, float delta);

constexpr uint32_t kStateMagic = 0x31524353u;   // "SCR1"
constexpr int kAccessoryRow = 2;
constexpr float kDimmedOpacity = 0.45f;          // a row set_row_enabled turned off: RebirthUI's own dim, not the game's look (CLEAN-ROOM.md)
constexpr int kCellRecords = 16;

// A cell the framework painted, as the game had set it up (as the accessory row) before the framework changed it.
struct CellRecord {
    void* cell;
    uint8_t images[layout::kIconCount];
    uint8_t not_used, lock;
    int32_t index;                   // the cell index it shows now (painted last as), or -1
    float written;                   // the opacity ShowRows last set (-1: none)
};

struct ScreenState {
    uint32_t magic;
    int32_t focused;                 // the focused mod row's cell, or -1
    void* window;
    void* box;                       // the category box the last refresh counted
    CellMap map;
    LayoutPlan plan;
    uint32_t handles[kMaxCells];     // the mod row each cell showed at the refresh (0 for the game's rows)
    long painted_seq[kMaxCells];
    Margin vanilla_padding;
    uint8_t have_vanilla_padding;
    uint8_t scaled;                  // cells were scaled down (scale them back once vanilla)
    uint8_t prompts_hidden;
    uint8_t saved_remove_vis;
    uint8_t saved_auto_vis;
    uint8_t foreign_logged;          // logged once: a count the framework can't place rows after
    uint8_t scroll_probe_logged;     // logged once: the category box's scroll bar beside the item list's
    uint8_t have_lead_scale;
    float lead_scale;                // icon scale of the other mod's rows (LayoutForeign)
    int32_t count_set;               // the list's count after the framework's refresh
    int32_t foreign_count;           // the count another mod set (logged when it changes), or 0
    uint32_t return_handle;          // the row the highlight goes back to at the game's next non-navigation select
    int32_t cell_records;
    CellRecord cells[kCellRecords];
    LeftState left;                  // the left column, rearranged for a long list (1.2)
    void* tick_window;               // the window the tick last ran for, its state and visibility (logged on change)
    uint8_t tick_state;
    uint8_t tick_vis;
    uint8_t refreshed;               // on_refresh just ran for every row: the setups RepaintChanged asks for skip it
    uint8_t left_set_materia;        // ... on Set Materia's way out, this visit (once per visit)
    uint8_t rows_faded;              // the rows past the game's three aren't at their own opacity (ShowRows)
    uint8_t rows_logged;             // ... and were logged hidden, this Set Materia visit
    uint8_t rows_fought;             // ... something else changed a hidden cell's opacity: logged once
    ChainState chain;                // the framework's gear chain entries (1.2)
};
static_assert(sizeof(ScreenState) <= sizeof(Registry::impl_state), "screen state must fit impl_state");

ScreenState* State(Registry* r)
{
    auto* st = reinterpret_cast<ScreenState*>(r->impl_state);
    if (st->magic != kStateMagic) {
        memset(st, 0, sizeof *st);
        st->magic = kStateMagic;
        st->focused = -1;
    }
    return st;
}

bool WriteI32(void* object, int32_t value)
{
    if (!object) return false;
    __try {
        *static_cast<volatile int32_t*>(object) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadMargin(const void* object, uint32_t offset, Margin* out) { return ReadBytes(object, offset, out, sizeof *out); }

// A copy of the row a cell shows, as the registry has it now, if the cell still shows that row.
bool CopyRow(Registry* r, const ScreenState* st, int cell, RowRecord* out)
{
    if (cell < 0 || cell >= st->map.count) return false;
    const int8_t row = st->map.cells[cell].row;
    if (row < 0) return false;
    LockRegistry(r);
    const bool ok = r->rows[row].used && r->rows[row].handle == st->handles[cell];
    if (ok) *out = r->rows[row];
    UnlockRegistry(r);
    return ok;
}

// A client callback that faults loses its callbacks for the session; the game and the other clients go on.
void DropCallbacks(Registry* r, uint32_t handle, const char* what)
{
    LockRegistry(r);
    for (auto& row : r->rows)
        if (row.used && row.handle == handle) {
            memset(&row.cb, 0, sizeof row.cb);
            row.on_setup_cell = nullptr;
            Log("row %s: %s faulted; its callbacks are off for this session", row.id, what);
        }
    UnlockRegistry(r);
}

// Client callbacks run on the game thread, without the registry lock, under SEH.
bool SafeRefresh(void* fn, void* user, RuiRow row, int32_t member)
{
    __try {
        reinterpret_cast<void (*)(void*, RuiRow, int32_t)>(fn)(user, row, member);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeFocus(void* fn, void* user, RuiRow row, int32_t member, uint8_t focused)
{
    __try {
        reinterpret_cast<void (*)(void*, RuiRow, int32_t, uint8_t)>(fn)(user, row, member, focused);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafePress(void* fn, void* user, RuiRow row, int32_t member, RuiReply* reply)
{
    __try {
        *reply = reinterpret_cast<RuiReply (*)(void*, RuiRow, int32_t)>(fn)(user, row, member);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeSetupCell(void* fn, void* user, RuiRow row, int32_t member, void* cell)
{
    __try {
        reinterpret_cast<void (*)(void*, RuiRow, int32_t, void*)>(fn)(user, row, member, cell);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CallRefresh(Registry* r, const RowRecord& rec, int32_t member)
{
    if (rec.cb.on_refresh && !SafeRefresh(rec.cb.on_refresh, rec.cb.user, rec.handle, member))
        DropCallbacks(r, rec.handle, "on_refresh");
}

void CallFocus(Registry* r, const RowRecord& rec, int32_t member, uint8_t focused)
{
    if (rec.cb.on_focus && !SafeFocus(rec.cb.on_focus, rec.cb.user, rec.handle, member, focused))
        DropCallbacks(r, rec.handle, "on_focus");
}

// The client's answer to a press; a row without on_press (or one that faults) handles it by doing nothing.
RuiReply CallPress(Registry* r, const RowRecord& rec, int32_t member)
{
    RuiReply reply = RUI_HANDLED;
    if (rec.cb.on_press && !SafePress(rec.cb.on_press, rec.cb.user, rec.handle, member, &reply)) {
        DropCallbacks(r, rec.handle, "on_press");
        reply = RUI_HANDLED;
    }
    return reply;
}

void CallSetupCell(Registry* r, const RowRecord& rec, int32_t member, void* cell)
{
    if (rec.on_setup_cell && !SafeSetupCell(rec.on_setup_cell, rec.cb.user, rec.handle, member, cell))
        DropCallbacks(r, rec.handle, "on_setup_cell");
}

CellRecord* FindCellRecord(ScreenState* st, void* cell)
{
    for (int i = 0; i < st->cell_records; ++i)
        if (st->cells[i].cell == cell) return &st->cells[i];
    return nullptr;
}

// Before the framework first paints a cell: how the game set it up.
void RecordCell(ScreenState* st, void* cell)
{
    if (!cell || FindCellRecord(st, cell)) return;
    if (st->cell_records == kCellRecords) {
        Log("more than %d cells painted: the oldest record is dropped", kCellRecords);
        memmove(&st->cells[0], &st->cells[1], sizeof st->cells[0] * (kCellRecords - 1));
        --st->cell_records;
    }
    CellRecord& rec = st->cells[st->cell_records++];
    memset(&rec, 0, sizeof rec);
    rec.cell = cell;
    void* icon = ReadPtr(cell, layout::kCellIcon);
    for (int k = 0; k < layout::kIconCount; ++k) {
        rec.images[k] = VisCollapsed;
        ReadU8(ReadPtr(icon, layout::kIconImages + 8u * uint32_t(k)), layout::kWidgetVisibility, &rec.images[k]);
    }
    rec.not_used = rec.lock = VisCollapsed;
    rec.index = -1;
    rec.written = -1.0f;
    ReadU8(ReadPtr(cell, layout::kCellNotUsed), layout::kWidgetVisibility, &rec.not_used);
    ReadU8(ReadPtr(cell, layout::kCellLock), layout::kWidgetVisibility, &rec.lock);
}

// Before the game sets a cell up for one of its rows, or another mod's: what the framework changed goes back.
void RestoreCell(ScreenState* st, void* cell)
{
    CellRecord* rec = cell ? FindCellRecord(st, cell) : nullptr;
    if (!rec) return;
    const GameOps& g = Game();
    void* icon = ReadPtr(cell, layout::kCellIcon);
    for (int k = 0; icon && k < layout::kIconCount; ++k)
        if (void* image = ReadPtr(icon, layout::kIconImages + 8u * uint32_t(k))) g.set_visibility(image, rec->images[k]);
    if (void* w = ReadPtr(cell, layout::kCellNotUsed)) g.set_visibility(w, rec->not_used);
    if (void* w = ReadPtr(cell, layout::kCellLock)) g.set_visibility(w, rec->lock);
    g.set_opacity(cell, 1.0f);
    *rec = st->cells[--st->cell_records];
}

// The icon frame and icon, scaled about their centres (ML's squeezed rows).
void ScaleCell(void* cell, float scale)
{
    const GameOps& g = Game();
    void* parts[3] = {ReadPtr(cell, layout::kCellIcon), ReadPtr(cell, layout::kCellBaseBlue),
                      ReadPtr(cell, layout::kCellBaseRing)};
    for (void* w : parts) {
        if (!w) continue;
        g.set_render_pivot(w, 0.5f, 0.5f);
        g.set_render_scale(w, scale, scale);
    }
}

float RowOpacity(const RowRecord& rec, int32_t member) { return (rec.enabled_mask >> member) & 1u ? 1.0f : kDimmedOpacity; }

// A cell index's share of its row's opacity: the rows past the game's three, counted from the first the box shows,
// take the left column's (LeftLowerRows: none while Set Materia's Materia block is under the game's three rows).
float RowShare(const ScreenState* st, int cell_index)
{
    return cell_index >= LeftFirstRow(&st->left) + kVanillaRows ? LeftLowerRows(&st->left) : 1.0f;
}

void Paint(void* window, void* cell, const RowRecord& rec, int32_t member, float share)
{
    const GameOps& g = Game();
    const wchar_t* text = rec.value[member][0] ? rec.value[member] : rec.header;
    if (void* t = ReadPtr(cell, layout::kCellText)) g.set_text(t, text);
    if (rec.icon_kind == RUI_ICON_IMAGE_SET && rec.icon_name[0]) {
        ShowIconImage(ReadPtr(cell, layout::kCellIcon), rec.icon_name, rec.icon_index);
    } else if (rec.icon_kind == RUI_ICON_BORROWED && rec.icon_name[0]) {
        // pages: a borrowed icon (PageResolveIcon); an unresolved one keeps the game's
        int set = -1;
        int32_t shown = 0;
        if (PageResolveIcon(window, rec.icon_kind, rec.icon_name, rec.icon_index, &set, &shown) && set >= 0)
            ShowIconImage(ReadPtr(cell, layout::kCellIcon), kIconImageNames[set], shown);
    }
    // the accessory row's "not used" counter and lock mark don't belong on a mod row
    if (void* w = ReadPtr(cell, layout::kCellNotUsed)) g.set_visibility(w, VisCollapsed);
    if (void* w = ReadPtr(cell, layout::kCellLock)) g.set_visibility(w, VisCollapsed);
    g.set_opacity(cell, RowOpacity(rec, member) * share);
}

void PaintCell(Registry* r, ScreenState* st, int cell_index, void* cell, int32_t member)
{
    RowRecord rec;
    if (!CopyRow(r, st, cell_index, &rec)) return;
    if (!st->refreshed) CallRefresh(r, rec, member);
    if (!CopyRow(r, st, cell_index, &rec)) return;    // the client may have set its value just now
    RecordCell(st, cell);
    if (CellRecord* painted = FindCellRecord(st, cell)) painted->index = cell_index;
    Paint(st->window, cell, rec, member, RowShare(st, cell_index));
    st->painted_seq[cell_index] = rec.value_seq;
    CallSetupCell(r, rec, member, cell);
}

// Rows whose value changed since they were painted, repainted from the game thread at the next list call.
// With scrolling, child index and cell index differ: the list sets the row's cell up again (RefreshItem), through the
// framework's setup. Returns the number of rows repainted.
int RepaintChanged(Registry* r, ScreenState* st)
{
    if (!st->box) return 0;
    const int32_t member = WindowMember(st->window);
    int repainted = 0;
    for (int i = 0; i < st->map.count; ++i) {
        RowRecord rec;
        if (!CopyRow(r, st, i, &rec) || rec.value_seq == st->painted_seq[i]) continue;
        if (st->plan.scrolls) {
            st->painted_seq[i] = rec.value_seq;
            Game().refresh_item(st->box, i);
            ++repainted;
        } else if (void* cell = Game().child_at(st->box, i)) {
            Paint(st->window, cell, rec, member, RowShare(st, i));
            st->painted_seq[i] = rec.value_seq;
            CallSetupCell(r, rec, member, cell);    // the client's own parts of the cell, as after a setup
            ++repainted;
        }
    }
    return repainted;
}

int CellOf(const ScreenState* st, uint32_t handle)
{
    for (int i = 0; handle && i < st->map.count; ++i)
        if (st->map.cells[i].row >= 0 && st->handles[i] == handle) return i;
    return -1;
}

void HidePrompts(ScreenState* st, void* window)
{
    if (st->prompts_hidden) return;
    void* list = ReadPtr(window, layout::kWindowCategoryList);
    void* remove = ReadPtr(list, layout::kListRemove);
    void* automatic = ReadPtr(list, layout::kListAutoSetting);
    st->saved_remove_vis = VisVisible;
    st->saved_auto_vis = VisVisible;
    ReadU8(remove, layout::kWidgetVisibility, &st->saved_remove_vis);
    ReadU8(automatic, layout::kWidgetVisibility, &st->saved_auto_vis);
    if (remove) Game().set_visibility(remove, VisCollapsed);
    if (automatic) Game().set_visibility(automatic, VisCollapsed);
    st->prompts_hidden = 1;
}

void RestorePrompts(ScreenState* st, void* window)
{
    if (!st->prompts_hidden) return;
    void* list = ReadPtr(window, layout::kWindowCategoryList);
    if (void* remove = ReadPtr(list, layout::kListRemove)) Game().set_visibility(remove, st->saved_remove_vis);
    if (void* automatic = ReadPtr(list, layout::kListAutoSetting)) Game().set_visibility(automatic, st->saved_auto_vis);
    st->prompts_hidden = 0;
}

// Read only, once per session: the category box's scroll bar settings beside those of the game's item list on the same
// screen, which scrolls. The scroll indicator the framework shows must be the game's own (owner, 2026-12-03); this says
// what the category box already has.
void LogScrollProbe(void* window, void* box)
{
    void* items = ReadPtr(ReadPtr(window, layout::kWindowEquipList), layout::kEquipListBox);
    // the sizes from the layout (1.005: 0x22 and 0x4D0), at most the buffers'
    uint8_t a[0x40] = {}, b[0x40] = {};
    static uint8_t sa[0x800], sb[0x800];
    const uint32_t fields_at = layout::kBoxBarFields, fields_end = layout::kBoxBarFieldsEnd;
    const uint32_t fields = fields_end > fields_at && fields_end - fields_at <= sizeof a ? fields_end - fields_at : 0;
    const uint32_t style = layout::kBoxBarStyleSize <= sizeof sa ? uint32_t(layout::kBoxBarStyleSize) : 0;
    if (!fields || !style || !ReadBytes(box, fields_at, a, fields) || !ReadBytes(items, fields_at, b, fields) ||
        !ReadBytes(box, layout::kBoxBarStyle, sa, style) || !ReadBytes(items, layout::kBoxBarStyle, sb, style)) {
        Log("scroll probe: the item list's box can't be read");
        return;
    }
    int diff = 0;
    for (uint32_t i = 0; i < style; i += 8) diff += memcmp(sa + i, sb + i, 8) != 0;
    // the fields' places from Orientation, as on 1.005 (a log line only: the buffer is large enough either way)
    auto line = [](const char* who, const uint8_t* f) {
        float tx, ty;
        memcpy(&tx, f + 4, 4);
        memcpy(&ty, f + 8, 4);
        Log("scroll probe: %s: orientation %u, bar visibility %u, thickness %.1fx%.1f, always %u, position %u, page scroll %u, "
            "key down %u", who, f[0], f[1], tx, ty, f[0xC], f[0xD], f[0x20], f[0x21]);
    };
    line("category box", a);
    line("item list box", b);
    Log("scroll probe: bar style: %d of %u qwords differ", diff, unsigned(style / 8));
    uint8_t clip_box = 0xff, clip_items = 0xff;
    ReadU8(box, layout::kWidgetClipping, &clip_box);
    ReadU8(items, layout::kWidgetClipping, &clip_items);
    Log("scroll probe: clipping: category box %u, item list box %u", clip_box, clip_items);
}

void SetFocus(Registry* r, ScreenState* st, int cell, int32_t member)
{
    if (st->focused == cell) return;
    RowRecord rec;
    if (st->focused >= 0 && CopyRow(r, st, st->focused, &rec)) CallFocus(r, rec, member, 0);
    st->focused = cell;
    if (cell >= 0 && CopyRow(r, st, cell, &rec)) CallFocus(r, rec, member, 1);
}

}  // namespace

void ScreenRowsChanged(Registry*) {}            // takes effect at the game's next refresh of the list
void ScreenRowValueChanged(Registry*, int) {}   // repainted at the next list call (RepaintChanged)

void* ScreenWindow(Registry* r) { return State(r)->window; }

bool ScreenFocusRow(Registry* r, uint32_t handle)
{
    ScreenState* st = State(r);
    const int cell = st->box ? CellOf(st, handle) : -1;
    if (cell < 0 || !Game().select_item(st->box, cell, true)) return false;
    // The list's forced select runs the row's select through the framework's hook. If it didn't, the row isn't focused.
    if (st->focused == cell) return true;
    Log("focus_row: the list's select didn't reach row %d", cell + 1);
    return false;
}

namespace {

float IconScale(void* cell)
{
    float scale = 0.0f;
    void* icon = ReadPtr(cell, layout::kCellIcon);
    if (!icon || !ReadBytes(icon, layout::kWidgetRenderScale, &scale, sizeof scale)) return 0.0f;
    return scale;
}

void Adopt(ScreenState* st, void* box, const CellMap& map, const LayoutPlan& plan, const RowRecord* rows)
{
    st->box = box;
    st->map = map;
    st->plan = plan;
    for (int i = 0; i < kMaxCells; ++i) {
        st->handles[i] = (i < map.count && map.cells[i].row >= 0) ? rows[map.cells[i].row].handle : 0;
        st->painted_seq[i] = -1;
    }
}

#ifdef RUI_DEV_SIMULATE_FOREIGN
// Dev simulation, built only into the in-game test client F (tests/game_client): a mod that squeezes the list and adds
// one row of its own after the game's, as Materia Loadouts' appended row would. It runs before the framework reads
// the count, as a mod inside the framework's hook would. Its row is the game's accessory row with its own text.
constexpr int kSimRow = kVanillaRows;
constexpr wchar_t kSimText[] = L"Simulated mod row";

int32_t SimForeignRefresh(ScreenState* st, void* box)
{
    const GameOps& g = Game();
    if (st->have_vanilla_padding) {
        Margin padding = st->vanilla_padding;
        padding.bottom = -(kCellPx - kSqueezedPitch);
        g.set_padding(box, padding);
    }
    g.set_desired_count(box, kVisibleRows);
    g.set_item_count(box, kSimRow + 1);
    g.refresh_items(box);
    int32_t count = -1;
    ReadI32(box, layout::kBoxItemCount, &count);
    return count;
}
#endif

// The list's count changed after the framework's refresh: another mod set it later.
void CountChanged(Registry* r, ScreenState* st, int32_t now)
{
    if (now > st->count_set) {
        Log("the category list's count went from %d to %d after the framework's refresh: another mod's rows follow the "
            "framework's", st->count_set, now);
        st->count_set = now;
        return;
    }
    Log("the category list's count went from %d to %d after the framework's refresh: another mod set it later; the "
        "framework's rows are off until the next refresh", st->count_set, now);
    RestorePrompts(st, st->window);
    SetFocus(r, st, -1, WindowMember(st->window));
    st->box = nullptr;
    st->map.count = 0;
}

// The rows past the game's three at their share of their own opacity (RowShare), on the cells the framework painted
// (in the roomy layout every row past the game's three is the framework's). Each call while they aren't at their own
// opacity, and once more after: the list and the framework's repaints set a cell's opacity as they set it up. One line
// per Set Materia visit once they are hidden; something else changing a hidden cell's opacity is logged once.
void ShowRows(Registry* r, ScreenState* st)
{
    const float share = st->left.window == st->window ? LeftLowerRows(&st->left) : 1.0f;
    if (share >= 1.0f && !st->rows_faded) return;
    const int32_t member = WindowMember(st->window);
    const int first = LeftFirstRow(&st->left);
    int hidden = 0, low = 0, high = 0;
    float most = 0.0f;
    for (int i = 0; i < st->cell_records; ++i) {
        CellRecord& c = st->cells[i];
        RowRecord rec;
        if (!CopyRow(r, st, c.index, &rec)) continue;
        const bool lower = c.index >= first + kVanillaRows;
        const float want = RowOpacity(rec, member) * (lower ? share : 1.0f);
        float now = want;
        ReadBytes(c.cell, layout::kWidgetRenderOpacity, &now, sizeof now);
        if (lower && share < 1.0f && c.written >= 0.0f && fabsf(now - c.written) > 1e-3f && fabsf(now - want) > 1e-3f &&
            !st->rows_fought) {
            st->rows_fought = 1;
            Log("category list: row %d's cell opacity changed under the framework (%.2f, set %.2f)", c.index + 1, now,
                c.written);
        }
        if (now != want) Game().set_opacity(c.cell, want);
        c.written = want;
        if (!lower) continue;
        ReadBytes(c.cell, layout::kWidgetRenderOpacity, &now, sizeof now);
        most = hidden ? fmaxf(most, now) : now;
        low = hidden ? (c.index < low ? c.index : low) : c.index;
        high = hidden ? (c.index > high ? c.index : high) : c.index;
        ++hidden;
    }
    st->rows_faded = share < 1.0f;
    if (share >= 1.0f) st->rows_logged = 0;      // the visit is over
    if (share > 0.0f || st->rows_logged) return;
    st->rows_logged = 1;
    if (hidden)
        Log("category list: Set Materia: rows %d-%d shown above the Materia block, rows %d-%d hidden (%d cell(s), "
            "opacity %.2f)", first + 1, first + kVanillaRows, low + 1, high + 1, hidden, most);
    else
        Log("category list: Set Materia: rows %d-%d shown above the Materia block, no cell past them to hide", first + 1,
            first + kVanillaRows);
}

// The left column follows the stage (rui_left.cpp): rearranged with the framework's rows, off the member list. The rows
// past the game's three follow its share.
void SyncLeft(Registry* r, ScreenState* st, void* window)
{
    LeftSync(&st->left, window, st->plan.layout == LayoutRoomy);
    ShowRows(r, st);
#ifdef RUI_DEV_PROBE
    ProbeScreen(window, WindowMember(window), st->left.attrs_applied != 0);
#endif
}

// After the game's own work on the screen: the left column follows the stage and the chain the member and the rows.
void Upkeep(Registry* r, ScreenState* st, void* window)
{
    SyncLeft(r, st, window);
    ChainUpdate(r, &st->chain, window);
}

void RefreshCategories(Registry* r, void* window, void* original)
{
    PageCategoryRefresh(r, window);     // pages: the overview is being built: a page left open closes
    if (original) reinterpret_cast<RefreshFn>(original)(window);
#ifdef RUI_DEV_PROBE
    ProbeScreen(window, WindowMember(window), State(r)->left.attrs_applied != 0);     // before the framework's refresh
#endif
    void* box = ReadPtr(ReadPtr(window, layout::kWindowCategoryList), layout::kListBox);
    int32_t count = -1;
    if (!box || !ReadI32(box, layout::kBoxItemCount, &count)) return;
    ScreenState* st = State(r);
    if (st->window) SetFocus(r, st, -1, WindowMember(st->window));   // the refresh rebuilds the cells
    if (st->window != window) st->rows_faded = st->rows_logged = 0;   // another window's cells: ShowRows leaves them
    st->window = window;
    if (!st->have_vanilla_padding && count == kVanillaRows && ReadMargin(box, layout::kBoxSlotPadding, &st->vanilla_padding))
        st->have_vanilla_padding = 1;
#ifdef RUI_DEV_SIMULATE_FOREIGN
    if (count == kVanillaRows) count = SimForeignRefresh(st, box);
#endif
    st->box = nullptr;                  // until this refresh is planned
    st->map.count = 0;
    if (count < kVanillaRows || count > kMaxLeadCells) {
        if (!st->foreign_logged) {
            Log("the category list has %d items after the game's refresh: the framework can't place rows after that many, "
                "none shown", count);
            st->foreign_logged = 1;
        }
        return;
    }
    if (!st->scroll_probe_logged) {
        st->scroll_probe_logged = 1;
        LogScrollProbe(window, box);
    }
    static RowRecord rows[kMaxRows];    // game thread only
    LockRegistry(r);
    memcpy(rows, r->rows, sizeof rows);
    UnlockRegistry(r);
    const CellMap map = MapCells(rows, kMaxRows, count);
    const GameOps& g = Game();

    if (count != kVanillaRows) {
        // Another mod owns rows 4 to `count`, in its own layout: the framework's rows follow, and it adds only the count.
        LeftRestore(&st->left, window);
        int32_t desired = 0;
        ReadI32(box, layout::kBoxDesiredCount, &desired);
        if (count != st->foreign_count) {
            Log("the category list has %d items after the game's refresh: another mod's %d row(s) come first, then the "
                "framework's %d, in that mod's layout (%d visible)", count, count - kVanillaRows, map.count - count,
                desired > 0 ? desired : count);
            st->foreign_count = count;
        }
        Adopt(st, box, map, PlanForeign(map.count, desired), rows);
        st->count_set = count;
        if (map.count == count) return;
        // The new count first: the refresh measures the rows through the framework's hook, which must not take the
        // framework's own count for another mod's (turn 1 logged "3 to 8 ... another mod's rows follow" with none).
        st->count_set = map.count;
        if (!g.set_item_count(box, map.count)) {
            Log("SetItemCount(%d) could not be called; the list keeps the other mod's %d rows", map.count, count);
            st->map.count = st->count_set = count;
            return;
        }
        g.refresh_items(box);
        return;
    }

    st->foreign_count = 0;
    // More rows than the game's: the left column makes room for them at the normal pitch, or they squeeze.
    // The room is in the window canvas's units, which the category list's rows share (turn 1: 49 units drew 32.5 px
    // there, as the moved headers' 270 units drew 180 px).
    int fit = 0;
    if (map.count > kVanillaRows && st->have_vanilla_padding)
        fit = RowsThatFit(kVanillaRows, LeftMeasure(&st->left, window), kVanillaPitch);
    const LayoutPlan plan = PlanLayout(map.count, fit);
    if (plan.layout != LayoutRoomy) LeftRestore(&st->left, window);
    LeftGrowList(&st->left, window,
                 plan.layout == LayoutRoomy ? float(plan.desired_count - kVanillaRows) * kVanillaPitch : 0.0f,
                 plan.layout == LayoutRoomy && plan.scrolls, plan.desired_count, kVanillaPitch);
    if (plan.layout == LayoutRoomy && plan.item_count != st->plan.item_count)
        Log("left column: %d rows, %d fit at the normal pitch, %d shown%s", plan.item_count, fit, plan.desired_count,
            plan.scrolls ? ": the list scrolls past them" : "");
    const auto ours = [](Layout l) { return l == LayoutSqueezed || l == LayoutRoomy; };
    if (st->have_vanilla_padding && (ours(plan.layout) || ours(st->plan.layout))) {
        Margin padding = st->vanilla_padding;
        if (plan.layout == LayoutSqueezed) padding.bottom = -(kCellPx - plan.row_pitch);
        g.set_padding(box, padding);
        g.set_desired_count(box, plan.desired_count);
    }
    Adopt(st, box, map, plan, rows);
    st->count_set = kVanillaRows;
    // Without the layout (padding unreadable), keep the game's 3 rows rather than overfill the list.
    if (plan.layout == LayoutVanilla || !st->have_vanilla_padding) {
        st->map.count = kVanillaRows;
        return;
    }
    st->count_set = plan.item_count;    // before the calls: the refresh measures the rows through the framework's hook
    if (!g.set_item_count(box, plan.item_count)) {
        Log("SetItemCount(%d) could not be called; the list keeps the game's 3 rows", plan.item_count);
        st->map.count = st->count_set = kVanillaRows;
        return;
    }
    g.refresh_items(box);
}

void ExecCategory(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original)
{
    auto call = [&] { if (original) reinterpret_cast<ExecFn>(original)(context, stack, result); };
    if (slot < SlotCategorySetup || slot > SlotCategoryMeasure || !stack) { call(); return; }
    auto* locals = static_cast<uint8_t*>(ReadPtr(stack, layout::kFrameLocals));
    if (ReadPtr(stack, layout::kFrameCode) || !locals) { call(); return; }
    ScreenState* st = State(r);
    int32_t now = -1;
    if (st->box && ReadI32(st->box, layout::kBoxItemCount, &now) && now != st->count_set) CountChanged(r, st, now);
    int32_t* index_at = reinterpret_cast<int32_t*>(locals + (slot == SlotCategorySetup ? 8 : 0));
    int32_t index = -1;
    if (!st->box || !ReadI32(index_at, 0, &index) || index < 0 || index >= st->map.count) { call(); return; }
    st->window = context;
    const int32_t member = WindowMember(context);
    const Cell cell = st->map.cells[index];
    const bool squeezed = st->plan.layout == LayoutSqueezed;
    const bool foreign = st->plan.layout == LayoutForeign;
    void* widget = slot == SlotCategorySetup ? ReadPtr(locals, 0) : nullptr;

    // The row's select: the header, the prompts (hidden, or the game's for a GAME_SELECT row) and the client's focus.
    auto select_row = [&](int c) {
        RowRecord rec;
        if (!CopyRow(r, st, c, &rec)) return;
        bool game_select = false;
        if (rec.spec_flags & RUI_ROWSPEC_GAME_SELECT) {
            RestorePrompts(st, context);
            if (WriteI32(index_at, kAccessoryRow)) {
                call();
                WriteI32(index_at, index);
                game_select = true;
            }
        } else {
            HidePrompts(st, context);
        }
        if (void* title = ReadPtr(context, layout::kWindowListTitle)) Game().set_text(title, rec.header);
        const bool again = st->focused == c;
        SetFocus(r, st, c, member);
        // The game's select reset the header bar's prompts: a row that already had focus hears on_focus again.
        if (game_select && again) CallFocus(r, rec, member, 1);
    };

    if (cell.row < 0) {                 // the game's row, or another mod's
        if (slot == SlotCategorySelect && st->return_handle) {
            uint8_t state = 0xff;
            ReadU8(context, layout::kWindowState, &state);
            const uint32_t back = st->return_handle;
            st->return_handle = 0;
            const int c = state == layout::kWindowStateCategories ? -1 : CellOf(st, back);
            if (c >= 0) {
                Log("the game came back to the list on row %d (window state %u): the highlight goes back to row %d",
                    index + 1, state, c + 1);
                Game().select_item(st->box, c, false);
                select_row(c);
                RepaintChanged(r, st);
                return;
            }
        }
        if (slot == SlotCategorySelect) {
            RestorePrompts(st, context);
            SetFocus(r, st, -1, member);
        }
        if (widget) RestoreCell(st, widget);
        if (foreign && widget && st->scaled) ScaleCell(widget, 1.0f);   // a cell of ours, recycled: the other mod scales
#ifdef RUI_DEV_SIMULATE_FOREIGN
        if (foreign && index == kSimRow) {
            if (!WriteI32(index_at, kAccessoryRow)) return;
            call();
            WriteI32(index_at, index);
            if (widget) {
                if (void* t = ReadPtr(widget, layout::kCellText)) Game().set_text(t, kSimText);
                if (void* w = ReadPtr(widget, layout::kCellNotUsed)) Game().set_visibility(w, VisCollapsed);
                if (void* w = ReadPtr(widget, layout::kCellLock)) Game().set_visibility(w, VisCollapsed);
            }
        } else {
            call();
        }
        if (foreign && widget) ScaleCell(widget, kSqueezedIconScale);
#else
        call();
#endif
        if (widget && foreign) {
            const float scale = IconScale(widget);
            if (scale > 0.0f) {
                st->lead_scale = scale;
                st->have_lead_scale = 1;
            }
        } else if (widget && (squeezed || st->scaled)) {
            ScaleCell(widget, squeezed ? st->plan.icon_scale : 1.0f);
            st->scaled = squeezed;
        }
        if (slot == SlotCategorySelect) RepaintChanged(r, st);
        return;
    }

    switch (slot) {
    case SlotCategorySetup: {
        if (!WriteI32(index_at, kAccessoryRow)) return;
        call();
        WriteI32(index_at, index);          // later hooks on this call see the row that was asked for
        if (widget) {
            PaintCell(r, st, index, widget, member);
            const float scale = squeezed ? st->plan.icon_scale
                              : (foreign && st->have_lead_scale) ? st->lead_scale : 1.0f;
            if (scale != 1.0f || st->scaled) ScaleCell(widget, scale);
            if (scale != 1.0f) st->scaled = 1;
        }
        break;
    }
    case SlotCategoryMeasure:
        if (!WriteI32(index_at, kAccessoryRow)) return;
        call();
        WriteI32(index_at, index);
        break;
    case SlotCategorySelect:
        st->return_handle = 0;              // the list's own navigation reached a framework row
        select_row(index);
        RepaintChanged(r, st);
        break;
    case SlotCategoryPress: {
        RowRecord rec;
        if (!CopyRow(r, st, index, &rec)) break;
        PageBeginPress(r, rec.handle, rec.client, context, member);     // pages: open_page is allowed in on_press
        const RuiReply reply = CallPress(r, rec, member);
        const bool page = PageEndPress(r);                               // pages: a page opened
        if (reply == RUI_PASS || page) {
            st->return_handle = rec.handle;     // the game opens its item list; the highlight comes back here
            if (WriteI32(index_at, kAccessoryRow)) {
                call();
                WriteI32(index_at, index);
            }
        }
        if (page) PageAfterGamePress(r, context);                        // pages: the page takes the game's list over
        break;
    }
    default:
        call();
    }
}

// Each window's state and visibility changes, logged where the left column logs none (no rearrangement): each launch's
// log covers its last screen and the window's close (turn 3's logs ended before them).
void TrackWindow(ScreenState* st, void* window)
{
    uint8_t state = 0xff, vis = 0xff;
    ReadU8(window, layout::kWindowState, &state);
    ReadU8(window, layout::kWidgetVisibility, &vis);
    const bool fresh = st->tick_window != window;
    const bool logged_by_left = st->left.window == window && st->left.measured;
    if (fresh)
        Log("screen: window %p ticks: state %u, visibility %u", window, state, vis);
    else if (state != st->tick_state && !logged_by_left)
        Log("screen: window state %u -> %u (the left column as the game has it)", st->tick_state, state);
    if (!fresh && vis != st->tick_vis)
        Log("screen: window visibility %u -> %u%s", st->tick_vis, vis,
            vis == VisCollapsed || vis == VisHidden ? " (closing)" : "");
    st->tick_window = window;
    st->tick_state = state;
    st->tick_vis = vis;
}

bool InSetMateria(uint8_t state)
{
    return state >= layout::kWindowStateSetMateriaFirst && state <= layout::kWindowStateSetMateriaLast;
}

// Set Materia on its way out: into its exit states (13-16) from the rest of it, or straight to the categories (a cancel
// at 9, ...). Not its moves inside (12 -> 11, 12 -> 17 -> 18 -> 19 -> 12).
bool LeavesSetMateria(uint8_t from, uint8_t to)
{
    const bool into_exit = to >= layout::kWindowStateSetMateriaExitFirst && to <= layout::kWindowStateSetMateriaExitLast;
    const bool exiting = from >= layout::kWindowStateSetMateriaExitFirst && from <= layout::kWindowStateSetMateriaExitLast;
    return InSetMateria(from) && ((into_exit && !exiting) || to == layout::kWindowStateCategories);
}

// Set Materia on its way back to the categories, where the member's materia may have changed: the game sets no
// category cell up on the way (the 1.2.7 game turn's log: no setup until a member switch), so each row's on_refresh is
// called as the way out starts (12 -> 13, ~0.7-1.1 s before 16 -> 4: the sockets2 turn saw the old value for ~0.4 s
// at 16 -> 4, while the overview faded in), the rows whose value changed are repainted, and the chain shows any entry
// set in on_refresh. The item lists (20-37) and the member list (2, 3) come back through the list's own setups, which
// call on_refresh themselves.
void LeavingSetMateria(Registry* r, ScreenState* st, void* window, uint8_t from, uint8_t to)
{
    const int32_t member = WindowMember(window);
    int refreshed = 0;
    for (int i = 0; st->box && i < st->map.count; ++i) {
        RowRecord rec;
        if (!CopyRow(r, st, i, &rec)) continue;
        CallRefresh(r, rec, member);
        ++refreshed;
    }
    st->refreshed = 1;                  // a scrolling list's RefreshItem sets the cell up through PaintCell
    const int repainted = RepaintChanged(r, st);
    st->refreshed = 0;
    ChainUpdate(r, &st->chain, window);
    Log("refresh: leaving Set Materia (window state %u -> %u): on_refresh for %d row(s), %d repainted", from, to,
        refreshed, repainted);
}

}  // namespace

// The window's tick, each frame, after the game's own: the left column follows the game's fades (the rows past the
// game's three with it), and the rows are refreshed once per Set Materia visit as it starts its way out.
void ScreenTick(Registry* r, int32_t, void* window, const void* geometry, float delta, void* original)
{
    if (original) reinterpret_cast<TickFn>(original)(window, geometry, delta);
    if (!ScreenLayoutReady(window)) return;     // the layout isn't known: the window is the game's alone
    ScreenState* st = State(r);
    const uint8_t was = st->tick_window == window ? st->tick_state : 0xff;
    TrackWindow(st, window);
    if (st->window == window) LeftTick(&st->left, window, st->plan.layout == LayoutRoomy, delta);
    const uint8_t now = st->tick_state;
    if (st->window == window && !st->left_set_materia && LeavesSetMateria(was, now)) {
        LeavingSetMateria(r, st, window, was, now);
        st->left_set_materia = 1;
    }
    if (!InSetMateria(now)) st->left_set_materia = 0;      // the next visit refreshes again
    if (st->window == window) ShowRows(r, st);
#ifdef RUI_DEV_PROBE
    ProbeScreen(window, WindowMember(window), st->left.attrs_applied != 0);   // settles 100 ms after a change
#endif
}

void ScreenCategoryRefresh(Registry* r, int32_t, void* window, void* original)
{
    if (!ScreenLayoutReady(window)) {
        if (original) reinterpret_cast<RefreshFn>(original)(window);
        return;
    }
    RefreshCategories(r, window, original);
    ScreenState* st = State(r);
    if (st->window == window) Upkeep(r, st, window);
}

// pages: an open page sees every exec hook call first (the item list's are its own), and the header after the screen's
// The left column follows the way the window goes: a category press is on its way to an item list (set before the
// press, which may change the state inside it), an item press that changes the state closes the item list, and the
// item list's own select and press tell its states (before an open page takes them).
void ScreenExec(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original)
{
    if (!ScreenLayoutReady(context)) {
        if (original) reinterpret_cast<ExecFn>(original)(context, stack, result);
        return;
    }
    ScreenState* st = State(r);
    if (slot == SlotIdListSelect || slot == SlotIdListPress) LeftItemListState(&st->left, context);
    const uint8_t before = slot == SlotIdListPress ? LeftBeforeInput(&st->left, context, false) : 0xff;
    if (slot == SlotCategoryPress) LeftCategoryPress(&st->left, context);
    if (PageExec(r, slot, context, stack, result, original)) return;
    ExecCategory(r, slot, context, stack, result, original);
    PageAfterExec(r, slot, context);
    if (st->window != context) return;
    if (slot == SlotIdListPress) LeftAfterInput(&st->left, context, before);
    if (slot == SlotCategorySelect || slot == SlotCategoryPress) {
        Upkeep(r, st, context);
    } else {
        // The Attributes list builds its cells as it draws: each place they can be reached from keeps them in columns.
        SyncLeft(r, st, context);
    }
}

// A key the window gets while a framework row has the highlight (Set Materia, a member switch, Back): the game's next
// select that isn't the list's own navigation goes back to that row.
void* ScreenKeyDown(Registry* r, int32_t, void* window, void* reply, const void* geometry, const void* event, void* original)
{
    if (!ScreenLayoutReady(window))
        return original ? reinterpret_cast<KeyDownFn>(original)(window, reply, geometry, event) : reply;
    void* answered = nullptr;
    if (PageKeyDown(r, window, reply, geometry, event, original, &answered)) return answered;   // pages: an open page's keys
    ScreenState* st = State(r);
    if (st->box && st->window == window && st->focused >= 0 && st->focused < st->map.count)
        st->return_handle = st->handles[st->focused];
    const uint8_t before = LeftBeforeInput(&st->left, window, true);
    void* handled = original ? reinterpret_cast<KeyDownFn>(original)(window, reply, geometry, event) : reply;
    LeftAfterInput(&st->left, window, before);          // a key that changes an item list's state closes it
    if (st->window == window) Upkeep(r, st, window);    // a member switch, View More, ... (keys the game took)
    return handled;
}

void ScreenAdopt(Registry* r) { State(r); }

// pages: a page's close sends the highlight back to its row at the game's next select
void ScreenArmReturn(Registry* r, uint32_t handle) { State(r)->return_handle = handle; }

}  // namespace rui
