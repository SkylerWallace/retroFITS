// Pages: a mod's page inside the game's own item-list page of Materia & Equipment.
//
// - Opening: a client calls open_page inside its row's on_press (game thread). The framework then runs the game's press
//   as the accessory row (rui_screen.cpp, as for RUI_PASS), so the game opens its item list (EquipList) with its own
//   animation and state. If the window isn't on its item list after that press, the game refused (a busy or locked
//   moment): the page closes at once.
// - Taking the list over: from the moment the page opens, the game's setup, select and press for that list
//   (OnEquipIdList*) are the page's. The game's first select (the end of its own build) is the hand-over: the framework
//   notes the count the game set, then sets the page's count, refreshes, and puts the cursor on the page's row with the
//   list's own SetSelectedIndex. Measure always runs the game's handler, with the index clamped to the game's count.
// - Painting: each cell the list sets up gets the row's title (Txt_Title), its value (Txt_Num, the game's right-hand
//   count), its icon (one image set of Icon_Item), the New mark for RUI_ROW_NEW and 0.45 opacity for RUI_ROW_DIMMED.
//   Every other part of the game's cell is collapsed (the gear lists leave their parts showing: Materia Loadouts turns 8,
//   14, 33); the cell's base, hover and selection images stay. What the framework changed is recorded per cell address
//   the first time, as the game had left it, and put back when the page closes, and before the game sets that cell up
//   for its own list if it is still recorded then (the list reuses its cells for every gear list).
// - The info panel (EquipInfo) shows the page's title and text: its item sub-panels and the accessory detail are hidden,
//   its root shown (it stays Hidden unless the game's own select shows it), all recorded and put back at close.
// - Keys (the window's key handler, slot 118): Back (the key's FName against the game's Virtual_Back global) goes to
//   on_back: RUI_HANDLED answers Handled with the game's own FReply::Handled (the page went up a level); RUI_PASS or
//   RUI_CLOSE closes the page, then the game's handler closes its list as it does for Accessory. Repeats of Back are
//   answered Handled with no callback. Keys named in swallow_keys are answered Handled (and reported to on_key); key
//   names come from the game's own name pool (rui_names.cpp). Every other key goes to the game; if the window's member
//   changed after it (LT/RT), on_member. The game rebuilds its list for the new member (Materia Loadouts turn 9: the list
//   stays open): when the count the framework set changes under it, the next select of that rebuild takes the list over
//   again.
// - Closing: on_back's RUI_PASS, on_press's RUI_CLOSE, close_page, a client that disconnects, or the window leaving its
//   item list (a later overview call with another state or another window). on_close always runs. If the list is still
//   showing (close_page, RUI_CLOSE), it goes back to the game: its count, a refresh and the game's select. The highlight
//   comes back to the row the page was opened from (rui_screen.cpp's return row).
// - Threads: everything here runs inside the game's own hook calls on its game thread; the API entries refuse any other
//   thread. No ProcessEvent callback, no ExecuteInGameThread; every game read runs under SEH and every ProcessEvent call
//   checks the UFunction's ParmsSize first (rui_game.cpp, and Invoke here).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "rui_page.h"
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_game.h"
#include "rui_names.h"
#include "rui_rows.h"
#include "rui_screen.h"
#include "rui_sites.h"

namespace rui {
namespace {

namespace P = page_layout;
namespace L = layout;

constexpr int kMaxPageRows = 64;
constexpr int kTitleChars = 64, kValueChars = 32, kIconNameChars = 32;
constexpr int kHeaderChars = 64, kInfoTitleChars = 64, kInfoTextChars = 768;
constexpr int kMaxSwallow = 8, kKeyNameChars = 48, kKeyCache = 32;
constexpr int kPageCells = 32;
constexpr float kDimmedOpacity = 0.45f;
constexpr uint8_t kNoVis = 0xFF;      // a part that isn't there (not recorded)

// ---- the cell's parts (UEndItemCell, then Item_Cell_C's own; header dump) ----
enum PartRole : uint8_t { RoleHide, RoleTitle, RoleIcon, RoleValue, RoleNew };
struct Part {
    uint32_t offset;
    uint8_t bp;       // Item_Cell_C only (checked per class)
    uint8_t role;
    const char* name;
};
const Part kParts[] = {
    {0x460, 0, RoleTitle, "Txt_Title"},
    {0x468, 0, RoleIcon, "Icon_Item"},
    {0x3F8, 0, RoleValue, "Txt_Num"},
    {0x420, 0, RoleNew, "Icon_New"},
    {0x3D0, 0, RoleHide, "Ap"},
    {0x3F0, 0, RoleHide, "Icon_Member"},
    {0x400, 0, RoleHide, "Materia_ListNew2"},
    {0x408, 0, RoleHide, "Core_List"},
    {0x410, 0, RoleHide, "Materia_Level"},
    {0x418, 0, RoleHide, "Txt_CraftRarity"},
    {0x428, 0, RoleHide, "Icon_Ability"},
    {0x430, 0, RoleHide, "Icon_Recover"},
    {0x438, 0, RoleHide, "AbilityExp"},
    {0x448, 0, RoleHide, "Icon_AbilityClear"},
    {0x450, 0, RoleHide, "Sp_AutoIcon"},
    {0x458, 0, RoleHide, "Txt_Auto"},
    {0x470, 0, RoleHide, "Pnl_AutoMark"},
    {0x478, 0, RoleHide, "Icon_Auto"},
    {0x480, 0, RoleHide, "ExpBox"},
    {0x488, 0, RoleHide, "Txt_Exp"},
    {0x490, 0, RoleHide, "Icon_Clear"},
    {0x498, 0, RoleHide, "LevelBox"},
    {0x4A0, 0, RoleHide, "Txt_Exp_1"},
    {0x4A8, 0, RoleHide, "Materia_LinkIcon"},
    {0x4B0, 0, RoleHide, "Icon_Chain"},
    {0x4B8, 0, RoleHide, "Txt_ChainNum"},
    {0x590, 1, RoleHide, "Icon_Lock"},
    {0x598, 1, RoleHide, "Icon_Shortage"},
    {0x5A0, 1, RoleHide, "Icon_WishList"},
    {0x5A8, 1, RoleHide, "Img_AbilityExp_Waku"},
    {0x5C0, 1, RoleHide, "LockCover"},
    {0x5D0, 1, RoleHide, "MarkBase"},
    {0x5D8, 1, RoleHide, "MarkFrame"},
    {0x5E0, 1, RoleHide, "ShortageCover"},
    {0x5E8, 1, RoleHide, "Txt_Num_1"},
};
constexpr int kPartCount = int(sizeof kParts / sizeof kParts[0]);

// RUI_ROW_EQUIPPED: the game's "equipped" mark (a blue bar with a yellow tick at the cell's bottom left). Its widget
// isn't known yet: the probe build logs every part's visibility on the game's own accessory list (equipped and not).
// Until then the flag shows nothing. Fill in the part offsets (from kParts) when the probe names them.
const uint32_t kEquippedParts[] = {0};
constexpr int kEquippedPartCount = 0;

// EquipInfo's item sub-panels, hidden while a page shows (UEndEquipInfo; header dump).
const uint32_t kInfoParts[] = {
    0x3D0,   // Icon_Item
    0x3E0,   // Icon_Member
    0x3E8,   // EquipStatus
    0x3F0,   // EquipStatus_Upgrade
    0x3F8,   // Materia_Level
    0x400,   // Materia_Ap
    0x408,   // AbilityName
    0x410,   // Txt_CraftItemLv
    0x420,   // Magic_Guide
    0x428,   // Materia_ListNew2
    0x430,   // Core_List
    0x438,   // Pnl_ChocoboSkill
};
constexpr int kInfoPartCount = int(sizeof kInfoParts / sizeof kInfoParts[0]);

// ---- state (game thread only; the page lives in the active implementation's copy) ----
enum Phase : int { PhaseClosed = 0, PhasePending, PhaseInPress, PhaseOpening, PhaseLive };
enum CloseHow : int { CloseBack, CloseHandback, CloseLeft, CloseGone, CloseUnshown };

struct PageRow {
    wchar_t title[kTitleChars];
    wchar_t value[kValueChars];
    char icon_name[kIconNameChars];
    uint32_t icon_kind;
    int32_t icon_index;
    uint32_t flags;
};

struct PageCell {
    void* cell;
    uint8_t bp;
    uint8_t vis[kPartCount];
    uint8_t images[L::kIconCount];
    float opacity;
    long seq;          // the rows' seq at the last paint (text and icon index skipped when unchanged)
    int32_t index;
};

struct InfoRecord {
    void* window;
    uint8_t parts[kInfoPartCount];
    uint8_t root, detail, title, text;
};

struct KeyEntry {
    uint64_t name;
    uint8_t swallow;
};

struct Page {
    uint32_t handle;
    int phase;
    int32_t client;
    uint32_t row;
    void* window;
    int32_t member;
    RuiPageCallbacks cb;
    int32_t count, cursor;
    long seq;
    PageRow rows[kMaxPageRows];
    int32_t count_set;       // the list's count the framework set last
    int32_t game_count;      // the count the game set for its own list (-1: not seen yet)
    uint8_t retake_due;      // the game set its count again (a rebuild): take the list over at its select
    uint8_t applying;        // the framework's own count, refresh and select are running
    uint8_t has_header, has_info;
    wchar_t header[kHeaderChars];
    wchar_t info_title[kInfoTitleChars];
    wchar_t info_text[kInfoTextChars];
    char swallow[kMaxSwallow][kKeyNameChars];
    int swallow_count;
    KeyEntry keys[kKeyCache];
    int key_count;
};

struct PressContext {
    uint8_t active;
    uint32_t row;
    int32_t client;
    void* window;
    int32_t member;
    DWORD thread;
};

Page g_page;
PressContext g_press;
uint32_t g_generation = 0;
DWORD g_game_thread = 0;
PageCell g_cells[kPageCells];
int g_cell_count = 0;
InfoRecord g_info;
uint8_t g_info_recorded = 0;
void* g_bp_class = nullptr;          // the last cell class checked, and whether it is Item_Cell_C
uint8_t g_bp_class_is = 0;
uint8_t g_logged_borrow = 0, g_logged_pool = 0, g_logged_handled = 0;
#ifdef RUI_DEV_PAGE_PROBES
int g_probe_lines = 0;
constexpr int kProbeLines = 600;
#endif

// ---- reads (SEH) ----
// ReadU8, ReadI32: rui_game.h (SEH, shared since 1.2)
bool ReadU64(const void* object, uint32_t offset, uint64_t* out)
{
    if (!object) return false;
    __try {
        *out = *reinterpret_cast<const volatile uint64_t*>(static_cast<const uint8_t*>(object) + offset);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadF32(const void* object, uint32_t offset, float* out)
{
    if (!object) return false;
    __try {
        *out = *reinterpret_cast<const volatile float*>(static_cast<const uint8_t*>(object) + offset);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteI32(void* at, int32_t value)
{
    if (!at) return false;
    __try {
        *static_cast<volatile int32_t*>(at) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint8_t Vis(void* widget)
{
    uint8_t v = kNoVis;
    ReadU8(widget, L::kWidgetVisibility, &v);
    return v;
}

bool Shows(uint8_t v) { return v == VisVisible || v == VisHitTestInvisible || v == VisSelfHitTestInvisible; }

// Only when it differs: a read is far cheaper than the game call.
void SetVis(void* widget, uint8_t v)
{
    if (!widget || v == kNoVis) return;
    if (Vis(widget) != v) Game().set_visibility(widget, v);
}

void SetOpacity(void* widget, float v)
{
    float now = -1.0f;
    if (!widget || (ReadF32(widget, P::kWidgetOpacity, &now) && now == v)) return;
    Game().set_opacity(widget, v);
}

// WindowMember: rui_screen.h (the same read, shared since 1.2)

uint8_t WindowState(const void* window)
{
    uint8_t s = 0xff;
    ReadU8(window, L::kWindowState, &s);
    return s;
}

bool ListShows(const void* window)
{
    const uint8_t s = WindowState(window);
    return s == P::kStateListA || s == P::kStateListB;
}

// Surely not on the item list: the member list (2) or the overview's own input (4).
bool OnOverview(const void* window)
{
    const uint8_t s = WindowState(window);
    return s == 2 || s == L::kWindowStateCategories;
}

void* EquipBox(const void* window) { return ReadPtr(ReadPtr(window, L::kWindowEquipList), L::kEquipListBox); }

int32_t BoxCount(const void* box)
{
    int32_t n = -1;
    ReadI32(box, L::kBoxItemCount, &n);
    return n;
}

bool OnGameThread() { return g_game_thread != 0 && GetCurrentThreadId() == g_game_thread; }

// ---- client callbacks: game thread, no lock, SEH; a fault turns the page's callbacks off ----
void DropPageCallbacks(const char* what)
{
    void* user = g_page.cb.user;
    memset(&g_page.cb, 0, sizeof g_page.cb);
    g_page.cb.user = user;
    Log("page %u: %s faulted; its callbacks are off (Back closes it)", g_page.handle, what);
}

bool SafeIndex(void (*fn)(void*, RuiPage, int32_t), void* user, RuiPage page, int32_t index)
{
    __try {
        fn(user, page, index);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReplyIndex(RuiReply (*fn)(void*, RuiPage, int32_t), void* user, RuiPage page, int32_t index, RuiReply* out)
{
    __try {
        *out = fn(user, page, index);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeReply(RuiReply (*fn)(void*, RuiPage), void* user, RuiPage page, RuiReply* out)
{
    __try {
        *out = fn(user, page);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeKey(RuiReply (*fn)(void*, RuiPage, const RuiKey*), void* user, RuiPage page, const RuiKey* key)
{
    __try {
        fn(user, page, key);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeClose(void (*fn)(void*, RuiPage), void* user, RuiPage page)
{
    __try {
        fn(user, page);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeSetupCell(void (*fn)(void*, RuiPage, int32_t, void*), void* user, RuiPage page, int32_t index, void* cell)
{
    __try {
        fn(user, page, index, cell);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CallSelect(int32_t index)
{
    const RuiPageCallbacks cb = g_page.cb;
    if (cb.on_select && !SafeIndex(cb.on_select, cb.user, g_page.handle, index)) DropPageCallbacks("on_select");
}

void CallMember(int32_t member)
{
    const RuiPageCallbacks cb = g_page.cb;
    if (cb.on_member && !SafeIndex(cb.on_member, cb.user, g_page.handle, member)) DropPageCallbacks("on_member");
}

RuiReply CallPress(int32_t index)
{
    const RuiPageCallbacks cb = g_page.cb;
    RuiReply reply = RUI_HANDLED;
    if (cb.on_press && !SafeReplyIndex(cb.on_press, cb.user, g_page.handle, index, &reply)) {
        DropPageCallbacks("on_press");
        reply = RUI_HANDLED;
    }
    return reply;
}

// A page without on_back (or one that faults) closes on Back.
RuiReply CallBack()
{
    const RuiPageCallbacks cb = g_page.cb;
    RuiReply reply = RUI_PASS;
    if (cb.on_back && !SafeReply(cb.on_back, cb.user, g_page.handle, &reply)) {
        DropPageCallbacks("on_back");
        reply = RUI_PASS;
    }
    return reply;
}

void CallKey(const RuiKey& key)
{
    const RuiPageCallbacks cb = g_page.cb;
    if (cb.on_key && !SafeKey(cb.on_key, cb.user, g_page.handle, &key)) DropPageCallbacks("on_key");
}

void CallSetupCell(int32_t index, void* cell)
{
    const RuiPageCallbacks cb = g_page.cb;
    if (cb.on_setup_cell && !SafeSetupCell(cb.on_setup_cell, cb.user, g_page.handle, index, cell))
        DropPageCallbacks("on_setup_cell");
}

// ---- icons ----
int IconSetIndex(const char* name)
{
    for (int k = 0; name && k < L::kIconCount; ++k)
        if (strcmp(kIconImageNames[k], name) == 0) return k;
    return -1;
}

// The image set an UEndIconItem shows (visible), and its SelectedIndex.
bool ShownImage(void* icon, int* set_out, int32_t* index_out)
{
    for (int k = 0; icon && k < L::kIconCount; ++k) {
        void* image = ReadPtr(icon, L::kIconImages + 8u * uint32_t(k));
        if (!image || !Shows(Vis(image))) continue;
        int32_t index = 0;
        if (!ReadI32(image, P::kImageSetIndex, &index)) continue;
        *set_out = k;
        *index_out = index;
        return true;
    }
    return false;
}

// ---- the item cell's class: Item_Cell_C has its own parts after UEndItemCell's ----
bool CellHasBpParts(void* cell)
{
    void* cls = ReadPtr(cell, P::kObjectClass);
    if (!cls) return false;
    if (cls == g_bp_class) return g_bp_class_is != 0;
    int32_t size = 0;
    bool is = ReadI32(cls, P::kStructSize, &size) && size == int32_t(P::kItemCellBpSize);
    const NamePool& pool = GameNamePool();
    uint64_t name = 0;
    char text[64];
    if (is && pool.blocks && ReadU64(cls, P::kObjectName, &name))
        is = DecodeName(pool, uint32_t(name), uint32_t(name >> 32), text, sizeof text) && strcmp(text, "Item_Cell_C") == 0;
    g_bp_class = cls;
    g_bp_class_is = is ? 1 : 0;
    if (!is) Log("page: the item list's cell class isn't Item_Cell_C (size %d): its own parts are left alone", size);
    return is;
}

// ---- cell records ----
PageCell* FindCell(void* cell)
{
    for (int i = 0; i < g_cell_count; ++i)
        if (g_cells[i].cell == cell) return &g_cells[i];
    return nullptr;
}

void* PartWidget(void* cell, const Part& part) { return ReadPtr(cell, part.offset); }

// Puts a cell back as the game had left it. False when a part couldn't be set (the record is kept for a retry).
bool RestoreCellRecord(PageCell& rec)
{
    const GameOps& g = Game();
    bool ok = true;
    for (int i = 0; i < kPartCount; ++i) {
        if (rec.vis[i] == kNoVis) continue;
        void* w = PartWidget(rec.cell, kParts[i]);
        if (w && Vis(w) != rec.vis[i] && !g.set_visibility(w, rec.vis[i])) ok = false;
    }
    void* icon = ReadPtr(rec.cell, P::kCellIcon);
    for (int k = 0; icon && k < L::kIconCount; ++k) {
        if (rec.images[k] == kNoVis) continue;
        void* image = ReadPtr(icon, L::kIconImages + 8u * uint32_t(k));
        if (image && Vis(image) != rec.images[k] && !g.set_visibility(image, rec.images[k])) ok = false;
    }
    float now = -1.0f;
    if (!(ReadF32(rec.cell, P::kWidgetOpacity, &now) && now == rec.opacity) && !g.set_opacity(rec.cell, rec.opacity)) ok = false;
    return ok;
}

void DropCell(PageCell* rec) { *rec = g_cells[--g_cell_count]; }

PageCell* RecordCell(void* cell)
{
    if (PageCell* rec = FindCell(cell)) return rec;
    if (g_cell_count == kPageCells) {
        Log("page: more than %d item cells painted: the oldest is put back and forgotten", kPageCells);
        RestoreCellRecord(g_cells[0]);
        DropCell(&g_cells[0]);
    }
    PageCell& rec = g_cells[g_cell_count++];
    memset(&rec, 0, sizeof rec);
    rec.cell = cell;
    rec.bp = CellHasBpParts(cell) ? 1 : 0;
    rec.seq = -1;
    rec.index = -1;
    for (int i = 0; i < kPartCount; ++i) {
        rec.vis[i] = kNoVis;
        if (kParts[i].bp && !rec.bp) continue;
        rec.vis[i] = Vis(PartWidget(cell, kParts[i]));
    }
    void* icon = ReadPtr(cell, P::kCellIcon);
    for (int k = 0; k < L::kIconCount; ++k) rec.images[k] = Vis(ReadPtr(icon, L::kIconImages + 8u * uint32_t(k)));
    rec.opacity = 1.0f;
    ReadF32(cell, P::kWidgetOpacity, &rec.opacity);
    return &rec;
}

void RestoreAllCells(bool widgets)
{
    for (int i = g_cell_count - 1; i >= 0; --i)
        if (!widgets || RestoreCellRecord(g_cells[i])) DropCell(&g_cells[i]);
}

// ---- painting ----
bool ResolveRowIcon(void* window, const PageRow& row, int* set, int32_t* index)
{
    return PageResolveIcon(window, row.icon_kind, row.icon_name, row.icon_index, set, index);
}

void PaintCell(void* cell, int32_t index)
{
    PageCell* rec = RecordCell(cell);
    const GameOps& g = Game();
    const bool has_row = index >= 0 && index < g_page.count;
    const PageRow* row = has_row ? &g_page.rows[index] : nullptr;
    const bool fresh = rec->seq != g_page.seq || rec->index != index;
    rec->seq = g_page.seq;
    rec->index = index;
    int set = -1;
    int32_t set_index = 0;
    if (row) ResolveRowIcon(g_page.window, *row, &set, &set_index);
    for (int i = 0; i < kPartCount; ++i) {
        const Part& part = kParts[i];
        if (rec->vis[i] == kNoVis) continue;
        void* w = PartWidget(cell, part);
        if (!w) continue;
        switch (part.role) {
        case RoleTitle:
            if (fresh) g.set_text(w, row ? row->title : L"");
            break;
        case RoleValue:
            if (row && row->value[0]) {
                if (fresh) g.set_text(w, row->value);
                SetVis(w, VisHitTestInvisible);
            } else {
                SetVis(w, VisCollapsed);
            }
            break;
        case RoleNew:
            SetVis(w, row && (row->flags & RUI_ROW_NEW) ? (Shows(rec->vis[i]) ? rec->vis[i] : VisHitTestInvisible) : VisCollapsed);
            break;
        case RoleIcon: {
            SetVis(w, set >= 0 ? (Shows(rec->vis[i]) ? rec->vis[i] : VisSelfHitTestInvisible) : VisCollapsed);
            for (int k = 0; set >= 0 && k < L::kIconCount; ++k) {
                void* image = ReadPtr(w, L::kIconImages + 8u * uint32_t(k));
                if (!image) continue;
                SetVis(image, k == set ? VisHitTestInvisible : VisCollapsed);
                if (k == set) {
                    int32_t now = -1;
                    if (fresh || !ReadI32(image, P::kImageSetIndex, &now) || now != set_index) g.set_selected_index(image, set_index);
                }
            }
            break;
        }
        default: {
            bool equipped_part = false;
            for (int e = 0; e < kEquippedPartCount; ++e) equipped_part = equipped_part || kEquippedParts[e] == part.offset;
            SetVis(w, equipped_part && row && (row->flags & RUI_ROW_EQUIPPED) ? VisHitTestInvisible : VisCollapsed);
        }
        }
    }
    SetOpacity(cell, row && (row->flags & RUI_ROW_DIMMED) ? kDimmedOpacity : 1.0f);
    if (row) CallSetupCell(index, cell);
}

// ---- the info panel, header ----
void* InfoRoot(void* info) { return ReadPtr(ReadPtr(info, P::kUserWidgetTree), P::kTreeRoot); }

void RecordInfo(void* window)
{
    if (g_info_recorded && g_info.window == window) return;
    void* info = ReadPtr(window, P::kWindowEquipInfo);
    g_info.window = window;
    for (int i = 0; i < kInfoPartCount; ++i) g_info.parts[i] = Vis(ReadPtr(info, kInfoParts[i]));
    g_info.root = Vis(InfoRoot(info));
    g_info.detail = Vis(ReadPtr(window, P::kWindowInfoAccessory));
    g_info.title = Vis(ReadPtr(info, P::kInfoTitle));
    g_info.text = Vis(ReadPtr(info, P::kInfoText));
    g_info_recorded = 1;
}

void ApplyInfoLayout(void* window)
{
    RecordInfo(window);
    void* info = ReadPtr(window, P::kWindowEquipInfo);
    for (int i = 0; i < kInfoPartCount; ++i) SetVis(ReadPtr(info, kInfoParts[i]), VisCollapsed);
    SetVis(ReadPtr(window, P::kWindowInfoAccessory), VisCollapsed);
    if (void* root = InfoRoot(info)) SetVis(root, VisSelfHitTestInvisible);
    const uint32_t texts[2] = {P::kInfoTitle, P::kInfoText};
    for (uint32_t at : texts)
        if (void* w = ReadPtr(info, at); w && !Shows(Vis(w))) SetVis(w, VisHitTestInvisible);
}

// Puts the info panel back. Only on the window it was recorded on (another window's widgets are never touched).
void RestoreInfo(bool widgets)
{
    if (!g_info_recorded) return;
    g_info_recorded = 0;
    if (!widgets) return;
    void* window = g_info.window;
    void* info = ReadPtr(window, P::kWindowEquipInfo);
    for (int i = 0; i < kInfoPartCount; ++i) SetVis(ReadPtr(info, kInfoParts[i]), g_info.parts[i]);
    SetVis(ReadPtr(window, P::kWindowInfoAccessory), g_info.detail);
    SetVis(InfoRoot(info), g_info.root);
    SetVis(ReadPtr(info, P::kInfoTitle), g_info.title);
    SetVis(ReadPtr(info, P::kInfoText), g_info.text);
}

void ApplyInfoTexts()
{
    void* info = ReadPtr(g_page.window, P::kWindowEquipInfo);
    if (void* t = ReadPtr(info, P::kInfoTitle)) Game().set_text(t, g_page.has_info ? g_page.info_title : L"");
    if (void* t = ReadPtr(info, P::kInfoText)) Game().set_text(t, g_page.has_info ? g_page.info_text : L"");
}

void ApplyHeader()
{
    if (!g_page.has_header) return;
    if (void* t = ReadPtr(g_page.window, L::kWindowListTitle)) Game().set_text(t, g_page.header);
}

// The list title back to the row's header (what the screen's select for the row wrote before the page).
void RestoreHeader(Registry* r)
{
    if (!g_page.has_header) return;
    const int slot = HandleSlot(g_page.row);
    if (slot < 0 || slot >= kMaxRows) return;
    wchar_t header[48] = L"";
    LockRegistry(r);
    if (r->rows[slot].used && r->rows[slot].handle == g_page.row) memcpy(header, r->rows[slot].header, sizeof header);
    UnlockRegistry(r);
    header[47] = 0;
    if (void* t = ReadPtr(g_page.window, L::kWindowListTitle)) Game().set_text(t, header);
}

// ---- the list ----
void ApplyRows(void* box)
{
    if (!box) return;
    const GameOps& g = Game();
    g_page.applying = 1;
    if (g.set_item_count(box, g_page.count)) g_page.count_set = g_page.count;
    g.refresh_items(box);
    if (g_page.count > 0) g.select_item(box, g_page.cursor, false);
    g_page.applying = 0;
}

#ifdef RUI_DEV_PAGE_PROBES
void ProbeLog(const char* fmt, ...);
void ProbeSockets(void* window);
#endif

// on_member once per change. Only where the game's own work on the list is over (its select, or after the key handler
// returned): the client usually sets new rows from it, and a refresh inside the game's own rebuild would nest in it.
void CheckMember(void* window)
{
    if (g_page.phase != PhaseLive) return;
    const int32_t m = WindowMember(window);
    if (m == g_page.member) return;
    Log("page %u: the member changed from %d to %d", g_page.handle, g_page.member, m);
    g_page.member = m;
    CallMember(m);
}

// The game's own build of its list is over (its first select, or the first after it set its count again).
void TakeOver(void* window, bool first)
{
    void* box = EquipBox(window);
    const int32_t game = BoxCount(box);
    if (first || game != g_page.count_set) g_page.game_count = game;
    g_page.retake_due = 0;
    g_page.phase = PhaseLive;
    ApplyInfoLayout(window);
    ApplyInfoTexts();
    ApplyHeader();
    const long seq = g_page.seq;
    g_page.count_set = -1;          // whatever the game set, the page's count goes in below
    if (!first) CheckMember(window);
    if (g_page.phase != PhaseLive) return;           // on_member closed the page
    if (g_page.seq == seq || g_page.count_set != g_page.count) ApplyRows(box);   // on_member set no rows: these
    Log("page %u: %s the item list (the game's count %d, the page's %d, cursor %d)", g_page.handle,
        first ? "took over" : "took back", g_page.game_count, g_page.count, g_page.cursor);
#ifdef RUI_DEV_PAGE_PROBES
    if (first) ProbeSockets(window);
#endif
    if (first && g_page.count > 0) CallSelect(g_page.cursor);
}

void ClosePageNow(Registry* r, CloseHow how, const char* why)
{
    if (g_page.phase == PhaseClosed) return;
    const int phase = g_page.phase;
    const RuiPageCallbacks cb = g_page.cb;
    const RuiPage handle = g_page.handle;
    void* window = g_page.window;
    g_page.phase = PhaseClosed;     // first: a callback below may call back in
    const bool widgets = how != CloseGone;
    RestoreAllCells(widgets);
    RestoreInfo(widgets);
    if (widgets && phase == PhaseLive) RestoreHeader(r);
    void* box = widgets && phase >= PhaseOpening ? EquipBox(window) : nullptr;
    if (box && g_page.game_count >= 0) {
        if (g_page.count_set != g_page.game_count) Game().set_item_count(box, g_page.game_count);
        if (how == CloseHandback) {
            // the list stays: the game sets its cells up again and its select fills its info panel
            Game().refresh_items(box);
            if (g_page.game_count > 0) Game().select_item(box, 0, true);
        }
    }
    if (how != CloseUnshown && how != CloseGone) ScreenArmReturn(r, g_page.row);
    Log("page %u closed: %s", handle, why);
    if (cb.on_close && !SafeClose(cb.on_close, cb.user, handle)) Log("page %u: on_close faulted", handle);
    if (g_page.phase == PhaseClosed) {       // (a callback may have opened nothing new: open_page needs a press)
        g_page.handle = 0;
        g_page.window = nullptr;
    }
}

// The game left its item list (an overview call with another state) or the page's window is gone.
void ObserveWindow(Registry* r, void* window)
{
    if (g_page.phase < PhaseOpening) {
        // no page: a window other than the one recorded means those widgets may be gone
        if (g_page.phase == PhaseClosed && window && g_info_recorded && g_info.window != window) {
            RestoreInfo(false);
            RestoreAllCells(false);
        }
        return;
    }
    // Live: anything but the item list's states is leaving it (Back leaves 36 on the way: Materia Loadouts turn 8).
    // Opening: only the overview's own states, as the game may pass through others on the way to its list.
    if (window != g_page.window) ClosePageNow(r, CloseGone, "the window changed");
    else if (g_page.phase == PhaseLive ? !ListShows(window) : OnOverview(window))
        ClosePageNow(r, CloseLeft, "the window left its item list");
}

bool Owns(int32_t client, RuiPage page)
{
    return page != 0 && g_page.phase != PhaseClosed && g_page.handle == page && g_page.client == client;
}

// ---- the real game calls (PageOps) ----
const uint8_t* ExeBase() { return reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr)); }

uint64_t RealBackName()
{
    const BuildInfo* b = CurrentBuild();
    if (!b || !b->sites) return 0;
    uint64_t v = 0;
    ReadU64(ExeBase(), b->sites->back_name_rva, &v);
    return v;
}

void* RealReplyHandled(void* reply)
{
    const BuildInfo* b = CurrentBuild();
    if (!b || !b->sites || !reply) return nullptr;
    using HandledFn = void* (*)(void*);
    auto fn = reinterpret_cast<HandledFn>(const_cast<uint8_t*>(ExeBase()) + b->sites->reply_handled_rva);
    __try {
        return fn(reply);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// OnMemberListSelectedIndexChanged(int32 CellIndex) through the window's own ProcessEvent, as rui_game.cpp's calls.
bool RealMemberSelect(void* window, int32_t index)
{
    const BuildInfo* b = CurrentBuild();
    if (!window || !b || !b->sites) return false;
    const BuildSites& s = *b->sites;
    auto* base = const_cast<uint8_t*>(ExeBase());
    const uint64_t process_event = reinterpret_cast<uint64_t>(base) + s.process_event_rva;
    int32_t parms[4] = {index, 0, 0, 0};
    __try {
        void* fn = *reinterpret_cast<void* volatile*>(base + s.member_select.cache_rva);
        if (!fn) return false;
        if (*reinterpret_cast<const volatile uint16_t*>(static_cast<uint8_t*>(fn) + 0xB6) != sizeof(int32_t)) return false;
        auto* const* vtable = *reinterpret_cast<void* const* const*>(window);
        if (reinterpret_cast<uint64_t>(vtable[s.process_event_slot]) != process_event) return false;
        reinterpret_cast<void (*)(void*, void*, void*)>(process_event)(window, fn, parms);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const PageOps kRealPageOps = {RealBackName, RealReplyHandled, RealMemberSelect};
const PageOps* g_page_ops = &kRealPageOps;

// ---- keys ----
bool KeyNameText(uint64_t name, char* out, size_t out_size)
{
    const NamePool& pool = GameNamePool();
    if (!pool.blocks) {
        if (!g_logged_pool) { g_logged_pool = 1; Log("page: the name pool isn't found; swallow_keys can't match any key"); }
        return false;
    }
    return DecodeName(pool, uint32_t(name), uint32_t(name >> 32), out, out_size);
}

bool ShouldSwallow(uint64_t name, char* text, size_t text_size)
{
    text[0] = 0;
    for (int i = 0; i < g_page.key_count; ++i)
        if (g_page.keys[i].name == name) {
            if (g_page.keys[i].swallow) KeyNameText(name, text, text_size);
            return g_page.keys[i].swallow != 0;
        }
    bool swallow = false;
    if (g_page.swallow_count > 0 && KeyNameText(name, text, text_size))
        for (int i = 0; i < g_page.swallow_count && !swallow; ++i) swallow = _stricmp(g_page.swallow[i], text) == 0;
    if (g_page.key_count < kKeyCache) g_page.keys[g_page.key_count++] = KeyEntry{name, uint8_t(swallow ? 1 : 0)};
    return swallow;
}

using KeyDownFn = void* (*)(void* window, void* reply, const void* geometry, const void* event);

void* CallOriginalKey(void* original, void* window, void* reply, const void* geometry, const void* event)
{
    return original ? reinterpret_cast<KeyDownFn>(original)(window, reply, geometry, event) : reply;
}

}  // namespace

// ================================================================ hooks from rui_screen.cpp

const PageOps& PageGame() { return *g_page_ops; }
void SetPageOpsForTesting(const PageOps* ops) { g_page_ops = ops ? ops : &kRealPageOps; }

bool PageResolveIcon(void* window, uint32_t kind, const char* name, int32_t index, int* set_out, int32_t* index_out)
{
    if (kind == RUI_ICON_IMAGE_SET) {
        const int k = IconSetIndex(name);
        if (k < 0) return false;
        *set_out = k;
        *index_out = index;
        return true;
    }
    if (kind != RUI_ICON_BORROWED || !name) return false;
    if (strcmp(name, "materia.weapon_skills") == 0) {
        // the Materia panel's weapon-skills row: Materia_List_All.Icon_Item_03, whichever image set it shows
        void* icon = ReadPtr(ReadPtr(window, P::kWindowMateriaList), P::kMateriaIcon03);
        if (ShownImage(icon, set_out, index_out)) return true;
        if (!g_logged_borrow) { g_logged_borrow = 1; Log("icon materia.weapon_skills: the Materia panel shows no image yet"); }
        return false;
    }
    // "materia.empty_socket": the empty socket's image isn't known yet (a probe of the Materia panel's cells finds it)
    return false;
}

bool PageExec(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original)
{
    g_game_thread = GetCurrentThreadId();
    if (slot >= SlotCategorySetup && slot <= SlotCategoryMeasure) {
        ObserveWindow(r, context);
        return false;
    }
    if (slot < SlotIdListSetup || slot > SlotIdListMeasure || !stack) return false;
    auto* locals = static_cast<uint8_t*>(ReadPtr(stack, L::kFrameLocals));
    if (ReadPtr(stack, L::kFrameCode) || !locals) return false;
    int32_t* index_at = reinterpret_cast<int32_t*>(locals + (slot == SlotIdListSetup ? 8 : 0));
    int32_t index = -1;
    if (!ReadI32(index_at, 0, &index)) return false;
    void* widget = slot == SlotIdListSetup ? ReadPtr(locals, 0) : nullptr;

    if (g_page.phase < PhaseInPress || context != g_page.window) {
        // The game's own list. What a page changed goes back before the game uses it.
        if (g_page.phase == PhaseClosed) {
            if (g_info_recorded) RestoreInfo(g_info.window == context);
            if (widget)
                if (PageCell* rec = FindCell(widget)) {
                    RestoreCellRecord(*rec);
                    DropCell(rec);
                }
        }
#ifdef RUI_DEV_PAGE_PROBES
        if (slot == SlotIdListSetup && widget && g_page.phase == PhaseClosed) {
            if (original) reinterpret_cast<void (*)(void*, void*, void*)>(original)(context, stack, result);
            ProbeLog("probe cell: game list item %d (window state %u):", index, WindowState(context));
            char line[480];
            int n = 0;
            const bool bp = CellHasBpParts(widget);
            for (int i = 0; i < kPartCount && n < int(sizeof line) - 32; ++i) {
                if (kParts[i].bp && !bp) continue;
                n += snprintf(line + n, sizeof line - size_t(n), " %s=%u", kParts[i].name, unsigned(Vis(ReadPtr(widget, kParts[i].offset))));
            }
            float op = -1.0f;
            ReadF32(widget, P::kWidgetOpacity, &op);
            ProbeLog("  %s opacity=%.2f", line, op);
            return true;
        }
#endif
        return false;
    }

    // The page's list.
    void* box = EquipBox(context);
    const int32_t now = BoxCount(box);
    if (g_page.phase == PhaseLive && !g_page.applying && now >= 0 && now != g_page.count_set && !g_page.retake_due) {
        g_page.game_count = now;
        g_page.retake_due = 1;
        Log("page %u: the game set its list's count to %d (a rebuild): the page takes it back at its select", g_page.handle, now);
    }
    switch (slot) {
    case SlotIdListSetup:
        if (widget) PaintCell(widget, index);
        return true;
    case SlotIdListMeasure: {
        // the game's own measure, for an index inside the list the game built
        const int32_t limit = g_page.phase == PhaseLive && g_page.game_count >= 0 ? g_page.game_count : now;
        const int32_t asked = index;
        const int32_t use = limit > 0 ? (index < limit ? index : limit - 1) : 0;
        if (use != asked && !WriteI32(index_at, use)) return true;
        if (original) reinterpret_cast<void (*)(void*, void*, void*)>(original)(context, stack, result);
        if (use != asked) WriteI32(index_at, asked);
        return true;
    }
    case SlotIdListSelect:
        if (g_page.applying) return true;                 // the framework's own select
        if (g_page.phase != PhaseLive) { TakeOver(context, true); return true; }
        // the end of the game's rebuild (LT/RT): its count, or the member, changed under the page
        if (g_page.retake_due || WindowMember(context) != g_page.member) { TakeOver(context, false); return true; }
        g_page.cursor = index;
        CallSelect(index);
        return true;
    case SlotIdListPress:
        if (g_page.phase != PhaseLive || g_page.applying) return true;
        if (index < 0 || index >= g_page.count) return true;
        if (CallPress(index) == RUI_CLOSE && g_page.phase != PhaseClosed) ClosePageNow(r, CloseHandback, "on_press answered RUI_CLOSE");
        return true;
    default:
        return true;
    }
}

void PageAfterExec(Registry*, int32_t slot, void* context)
{
    // the screen's select for a row (or the game's, in its rebuild) rewrote the list title
    if (slot == SlotCategorySelect && g_page.phase == PhaseLive && context == g_page.window) ApplyHeader();
}

void PageBeginPress(Registry*, uint32_t row, int32_t client, void* window, int32_t member)
{
    g_game_thread = GetCurrentThreadId();
    g_press = PressContext{1, row, client, window, member, GetCurrentThreadId()};
}

bool PageEndPress(Registry*)
{
    g_press.active = 0;
    if (g_page.phase != PhasePending) return false;
    g_page.phase = PhaseInPress;
    return true;
}

void PageAfterGamePress(Registry* r, void* window)
{
    if (g_page.phase != PhaseInPress && g_page.phase != PhaseLive) return;
    if (g_page.phase == PhaseLive) return;           // the game built and selected inside its press
    if (!OnOverview(window)) {
        if (!ListShows(window)) Log("page %u: window state %u after the game's press", g_page.handle, WindowState(window));
        g_page.phase = PhaseOpening;
        return;
    }
    Log("page %u: the game's press didn't open its item list (window state %u)", g_page.handle, WindowState(window));
    ClosePageNow(r, CloseLeft, "the game didn't open its item list");
}

void PageCategoryRefresh(Registry* r, void* window)
{
    g_game_thread = GetCurrentThreadId();
    ObserveWindow(r, window);
}

bool PageKeyDown(Registry* r, void* window, void* reply, const void* geometry, const void* event, void* original, void** out)
{
    if (g_page.phase < PhaseInPress || window != g_page.window || !event) return false;
    g_game_thread = GetCurrentThreadId();
    uint64_t name = 0;
    uint8_t repeat = 0;
    if (!ReadU64(event, 0x18, &name) || !ReadU8(event, 0x0A, &repeat)) return false;   // FKeyEvent: Key's FName, bIsRepeat
    const PageOps& ops = PageGame();
    const uint64_t back = ops.back_name();
    if (back != 0 && name == back) {
        if (repeat) {
            if (void* h = ops.reply_handled(reply)) { *out = h; return true; }
            return false;
        }
        const RuiReply answer = CallBack();
        if (answer == RUI_HANDLED && g_page.phase != PhaseClosed) {
            if (void* h = ops.reply_handled(reply)) { *out = h; return true; }
            if (!g_logged_handled) { g_logged_handled = 1; Log("page: FReply::Handled can't be called: Back closes the page"); }
        }
        ClosePageNow(r, CloseBack, answer == RUI_HANDLED ? "Back (the reply couldn't be Handled)" : "Back");
        *out = CallOriginalKey(original, window, reply, geometry, event);
        return true;
    }
    char text[kKeyNameChars + 16];
    if (ShouldSwallow(name, text, sizeof text)) {
        if (void* h = ops.reply_handled(reply)) {
            if (!repeat) CallKey(RuiKey{text, repeat});
            *out = h;
            return true;
        }
    }
    // Every other key is the game's. A member switch (LT/RT) shows after it.
#ifdef RUI_DEV_PAGE_PROBES
    char probe_name[96] = "?";
    KeyNameText(name, probe_name, sizeof probe_name);
    const uint8_t state_before = WindowState(window);
    const int32_t member_before = WindowMember(window), count_before = BoxCount(EquipBox(window));
#endif
    *out = CallOriginalKey(original, window, reply, geometry, event);
#ifdef RUI_DEV_PAGE_PROBES
    ProbeLog("probe key %s (0x%llx, repeat %u): state %u -> %u, member %d -> %d, list count %d -> %d", probe_name,
             static_cast<unsigned long long>(name), unsigned(repeat), state_before, WindowState(window), member_before,
             WindowMember(window), count_before, BoxCount(EquipBox(window)));
#endif
    if (g_page.phase >= PhaseOpening && window == g_page.window) {
        CheckMember(window);
        if (g_page.phase >= PhaseOpening) ObserveWindow(r, window);
    }
    return true;
}

// ================================================================ the API entries

RuiResult PageOpen(Registry*, int32_t client, RuiRow row, uint32_t flags, const RuiPageCallbacks* cb, RuiPage* out)
{
    if (!out || !cb || cb->size < offsetof(RuiPageCallbacks, on_select)) return RUI_E_ARGS;
    if (flags & RUI_PAGE_NO_GAME_PRESS) return RUI_E_ARGS;       // not supported: the game's own press opens the list
    if (!g_press.active || GetCurrentThreadId() != g_press.thread) return g_press.active ? RUI_E_THREAD : RUI_E_STATE;
    if (g_press.row != row || g_press.client != client || g_page.phase != PhaseClosed) return RUI_E_STATE;
    RestoreInfo(g_info_recorded && g_info.window == g_press.window);   // anything a last page left recorded
    memset(&g_page, 0, sizeof g_page);
    memcpy(&g_page.cb, cb, cb->size < sizeof g_page.cb ? cb->size : sizeof g_page.cb);
    g_page.cb.size = sizeof g_page.cb;
    g_page.handle = (++g_generation & 0xffffffu) | 0x1000000u;
    g_page.phase = PhasePending;
    g_page.client = client;
    g_page.row = row;
    g_page.window = g_press.window;
    g_page.member = g_press.member;
    g_page.count_set = -1;
    g_page.game_count = -1;
    *out = g_page.handle;
    Log("page %u opened from row %u (member %d)", g_page.handle, row, g_page.member);
    return RUI_OK;
}

RuiResult PageSetRows(Registry*, int32_t client, RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    if (!OnGameThread()) return RUI_E_THREAD;
    if (count < 0 || (count > 0 && !rows)) return RUI_E_ARGS;
    if (count > kMaxPageRows) return RUI_E_FULL;
    for (int32_t i = 0; i < count; ++i) {
        PageRow& dst = g_page.rows[i];
        CopyWide(dst.title, kTitleChars, rows[i].title);
        CopyWide(dst.value, kValueChars, rows[i].value);
        CopyText(dst.icon_name, kIconNameChars, rows[i].icon.name);
        dst.icon_kind = rows[i].icon.kind;
        dst.icon_index = rows[i].icon.index;
        dst.flags = rows[i].flags;
    }
    g_page.count = count;
    g_page.cursor = count == 0 ? 0 : cursor < 0 ? 0 : cursor >= count ? count - 1 : cursor;
    ++g_page.seq;
    if (g_page.phase == PhaseLive) ApplyRows(EquipBox(g_page.window));
    return RUI_OK;
}

RuiResult PageSetInfo(Registry*, int32_t client, RuiPage page, const wchar_t* title, const wchar_t* text)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    if (!OnGameThread()) return RUI_E_THREAD;
    CopyWide(g_page.info_title, kInfoTitleChars, title);
    CopyWide(g_page.info_text, kInfoTextChars, text);
    g_page.has_info = 1;
    if (g_page.phase == PhaseLive) ApplyInfoTexts();
    return RUI_OK;
}

RuiResult PageSetHeader(Registry*, int32_t client, RuiPage page, const wchar_t* text)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    if (!OnGameThread()) return RUI_E_THREAD;
    CopyWide(g_page.header, kHeaderChars, text);
    g_page.has_header = 1;
    if (g_page.phase == PhaseLive) ApplyHeader();
    return RUI_OK;
}

// The footer's prompts are one text the game writes itself (Materia Loadouts turns 18-19: Foot_C.Txt_Btn, rewritten at
// once, no UFunctions); no widget the framework can own yet.
RuiResult PageSetPrompts(Registry*, int32_t client, RuiPage page, const RuiPrompt*, int32_t)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    return RUI_E_STATE;
}

RuiResult PageSwallowKeys(Registry*, int32_t client, RuiPage page, const char* const* keys, int32_t count)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    if (!OnGameThread()) return RUI_E_THREAD;
    if (count < 0 || (count > 0 && !keys)) return RUI_E_ARGS;
    if (count > kMaxSwallow) return RUI_E_FULL;
    for (int32_t i = 0; i < count; ++i) {
        if (!keys[i] || !keys[i][0] || strlen(keys[i]) >= size_t(kKeyNameChars)) return RUI_E_ARGS;
    }
    for (int32_t i = 0; i < count; ++i) CopyText(g_page.swallow[i], kKeyNameChars, keys[i]);
    g_page.swallow_count = count;
    g_page.key_count = 0;      // answers are cached per FName: start again
    return RUI_OK;
}

RuiResult PageClose(Registry* r, int32_t client, RuiPage page)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    if (!OnGameThread()) return RUI_E_THREAD;
    if (g_page.phase == PhasePending) ClosePageNow(r, CloseUnshown, "close_page inside on_press");
    else if (g_page.phase == PhaseLive) ClosePageNow(r, CloseHandback, "close_page (the list goes back to the game)");
    else ClosePageNow(r, CloseLeft, "close_page while the game opens its list");
    return RUI_OK;
}

RuiResult PageRefreshMember(Registry* r, int32_t member)
{
    void* window = ScreenWindow(r);
    if (!window) return RUI_E_STATE;
    if (!OnGameThread()) return g_game_thread ? RUI_E_THREAD : RUI_E_STATE;
    if (member < 0) member = WindowMember(window);
    if (member >= kMaxMembers) return RUI_E_ARGS;
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
#ifdef RUI_DEV_PAGE_PROBES
    const uint8_t state_before = WindowState(window);
    const int32_t count_before = BoxCount(EquipBox(window));
#endif
    // The page may be open: the window's own member select refreshes Attributes and the overview's gear rows without
    // rebuilding the item list (Materia Loadouts turn 19). If it did rebuild it, the page takes the list back at its
    // select, as after LT/RT.
    const bool ok = PageGame().member_select(window, member);
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    const double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    Log("refresh: the window's member select (%d) %s, %.1f ms%s", member, ok ? "ran" : "could not be called", ms,
        g_page.phase == PhaseLive ? " (a page shows)" : "");
#ifdef RUI_DEV_PAGE_PROBES
    ProbeLog("probe refresh: state %u -> %u, list count %d -> %d, member now %d, page phase %d", state_before,
             WindowState(window), count_before, BoxCount(EquipBox(window)), WindowMember(window), g_page.phase);
#endif
    return ok ? RUI_OK : RUI_E_STATE;
}

void PageDisconnect(Registry* r, int32_t client)
{
    if (g_page.phase == PhaseClosed || g_page.client != client) return;
    memset(&g_page.cb, 0, sizeof g_page.cb);     // its callbacks are not called again
    if (OnGameThread()) {
        ClosePageNow(r, g_page.phase == PhaseLive ? CloseHandback : CloseLeft, "its client disconnected");
    } else {
        // off the game thread nothing is touched: the page stays with no callbacks, and Back closes it
        Log("page %u: its client disconnected off the game thread; Back closes it", g_page.handle);
    }
}

#ifdef RUI_TESTING
void PageResetForTesting()
{
    memset(&g_page, 0, sizeof g_page);
    memset(&g_press, 0, sizeof g_press);
    memset(g_cells, 0, sizeof g_cells);
    g_cell_count = 0;
    memset(&g_info, 0, sizeof g_info);
    g_info_recorded = 0;
    g_bp_class = nullptr;
    g_bp_class_is = 0;
    g_game_thread = 0;
    g_logged_borrow = g_logged_pool = g_logged_handled = 0;
}
#endif

#ifdef RUI_DEV_PAGE_PROBES
namespace {

void ProbeLog(const char* fmt, ...)
{
    if (g_probe_lines >= kProbeLines) return;
    if (++g_probe_lines == kProbeLines) { Log("probe: line limit reached"); return; }
    char line[480];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
    Log("%s", line);
}

// The Materia panel's cells: which image each socket shows (an empty socket's image and index are what
// "materia.empty_socket" needs). Compare with the panel on screen.
void ProbeSockets(void* window)
{
    void* panel = ReadPtr(window, P::kWindowMateriaList);
    const uint32_t icons[3] = {0x3E0, 0x3F8, 0x410};       // Icon_Item_01..03
    for (int i = 0; i < 3; ++i) {
        int set = -1;
        int32_t index = -1;
        ShownImage(ReadPtr(panel, icons[i]), &set, &index);
        ProbeLog("probe materia panel: Icon_Item_0%d shows %s %d", i + 1, set >= 0 ? kIconImageNames[set] : "nothing", index);
    }
    const uint32_t lists[2] = {0x3E8, 0x400};              // Materia_List1, Materia_List2 (UEndMateriaListNew)
    for (int l = 0; l < 2; ++l) {
        void* box = ReadPtr(ReadPtr(panel, lists[l]), 0x3C8);   // Materia_List_Box
        int32_t count = BoxCount(box);
        for (int32_t c = 0; box && c < count && c < 12; ++c) {
            void* cell = Game().child_at(box, c);
            int set = -1;
            int32_t index = -1;
            ShownImage(ReadPtr(cell, 0x3D8), &set, &index);   // UEndMateriaListCellNew::Icon_Item
            ProbeLog("probe materia panel: list %d socket %d shows %s %d", l + 1, c, set >= 0 ? kIconImageNames[set] : "nothing",
                     index);
        }
    }
}

}  // namespace
#endif

}  // namespace rui
