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
//   for its own list if it is still recorded then (the list reuses its cells for every gear list). That includes
//   Txt_Num's text: the gear lists show it but never write it (Materia Loadouts turn, L11: a page's values stayed on
//   the weapon and accessory lists).
// - The info panel (EquipInfo) shows the page's title and text: its item sub-panels (the materia "Lv." row and its bar,
//   Pnl_StatusCell, among them) and the accessory detail are hidden, its root shown (it stays Hidden unless the game's
//   own select shows it), and its icon shows the highlighted row's icon in the game's ring, as the game's own info does
//   (turn 2: an empty ring otherwise). All recorded and put back at close.
// - The list title: a page shows its header. When the list goes back to the game (handback) the title goes back to the
//   game's own text for its accessory list, as the game wrote it at the accessory row's select (the title is an
//   UEndTextBlock: its own FString, copied); when that was never seen, to the row's header (turn 2: "Test Pages" over the
//   game's list). Turn 5: UTextBlock::GetText can't be called on it (the name finds UEndTextBlock's FString GetText).
// - The overview's gear rows: a refresh asked for while the item list shows (refresh_overview, refresh_stats) runs the
//   member select at once (the arc, the Materia panel, Attributes), and the category list's RefreshItems at the first
//   window tick on the way back (state 36), with the page closed: the member select doesn't redraw the category rows'
//   text (Materia Loadouts turn, L16), and on the overview (4) RefreshItems came after the game had faded the old rows in
//   (turn 7: 5 frames). The window's category refresh (slot 151) is never called: on the way back it sent the window to
//   its member list and wedged the screen (game, 2026-12-05). The member list (2) or a closing window (0) drops the
//   redraw: A on a member builds the overview afresh.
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
constexpr int kTitleChars = 64, kValueChars = 32, kIconNameChars = 32, kNumTextChars = 64;
constexpr int kHeaderChars = 64, kInfoTitleChars = 64, kInfoTextChars = 768;
constexpr int kMaxSwallow = 8, kKeyNameChars = 48, kKeyCache = 32;
constexpr int kPageCells = 32;
constexpr float kDimmedOpacity = 0.45f;
constexpr uint8_t kNoVis = 0xFF;      // a part that isn't there (not recorded)

// ---- the cell's parts (UEndItemCell, then Item_Cell_C's own; header dump, from the reflection: rui_layout.h) ----
enum PartRole : uint8_t { RoleHide, RoleTitle, RoleIcon, RoleValue, RoleNew };
struct Part {
    LayoutOffset offset;
    uint8_t bp;       // Item_Cell_C only (checked per class)
    uint8_t role;
    const char* name;
};
const Part kParts[] = {
    {P::kCellTitle, 0, RoleTitle, "Txt_Title"},
    {P::kCellIcon, 0, RoleIcon, "Icon_Item"},
    {P::kCellNum, 0, RoleValue, "Txt_Num"},
    {P::kCellNew, 0, RoleNew, "Icon_New"},
    {LayoutOffset{LayoutId::ItemCellAp}, 0, RoleHide, "Ap"},
    {LayoutOffset{LayoutId::ItemCellIconMember}, 0, RoleHide, "Icon_Member"},
    {LayoutOffset{LayoutId::ItemCellMateriaList}, 0, RoleHide, "Materia_ListNew2"},
    {LayoutOffset{LayoutId::ItemCellCoreList}, 0, RoleHide, "Core_List"},
    {LayoutOffset{LayoutId::ItemCellMateriaLevel}, 0, RoleHide, "Materia_Level"},
    {LayoutOffset{LayoutId::ItemCellCraftRarity}, 0, RoleHide, "Txt_CraftRarity"},
    {LayoutOffset{LayoutId::ItemCellIconAbility}, 0, RoleHide, "Icon_Ability"},
    {LayoutOffset{LayoutId::ItemCellIconRecover}, 0, RoleHide, "Icon_Recover"},
    {LayoutOffset{LayoutId::ItemCellAbilityExp}, 0, RoleHide, "AbilityExp"},
    {LayoutOffset{LayoutId::ItemCellIconAbilityClear}, 0, RoleHide, "Icon_AbilityClear"},
    {LayoutOffset{LayoutId::ItemCellSpAutoIcon}, 0, RoleHide, "Sp_AutoIcon"},
    {LayoutOffset{LayoutId::ItemCellTxtAuto}, 0, RoleHide, "Txt_Auto"},
    {LayoutOffset{LayoutId::ItemCellAutoMark}, 0, RoleHide, "Pnl_AutoMark"},
    {LayoutOffset{LayoutId::ItemCellIconAuto}, 0, RoleHide, "Icon_Auto"},
    {LayoutOffset{LayoutId::ItemCellExpBox}, 0, RoleHide, "ExpBox"},
    {LayoutOffset{LayoutId::ItemCellTxtExp}, 0, RoleHide, "Txt_Exp"},
    {LayoutOffset{LayoutId::ItemCellIconClear}, 0, RoleHide, "Icon_Clear"},
    {LayoutOffset{LayoutId::ItemCellLevelBox}, 0, RoleHide, "LevelBox"},
    {LayoutOffset{LayoutId::ItemCellTxtExp1}, 0, RoleHide, "Txt_Exp_1"},
    {LayoutOffset{LayoutId::ItemCellLinkIcon}, 0, RoleHide, "Materia_LinkIcon"},
    {LayoutOffset{LayoutId::ItemCellIconChain}, 0, RoleHide, "Icon_Chain"},
    {LayoutOffset{LayoutId::ItemCellChainNum}, 0, RoleHide, "Txt_ChainNum"},
    {LayoutOffset{LayoutId::ItemCellIconLock}, 1, RoleHide, "Icon_Lock"},
    {LayoutOffset{LayoutId::ItemCellIconShortage}, 1, RoleHide, "Icon_Shortage"},
    {LayoutOffset{LayoutId::ItemCellIconWishList}, 1, RoleHide, "Icon_WishList"},
    {LayoutOffset{LayoutId::ItemCellAbilityExpWaku}, 1, RoleHide, "Img_AbilityExp_Waku"},
    {LayoutOffset{LayoutId::ItemCellLockCover}, 1, RoleHide, "LockCover"},
    {LayoutOffset{LayoutId::ItemCellMarkBase}, 1, RoleHide, "MarkBase"},
    {LayoutOffset{LayoutId::ItemCellMarkFrame}, 1, RoleHide, "MarkFrame"},
    {LayoutOffset{LayoutId::ItemCellShortageCover}, 1, RoleHide, "ShortageCover"},
    {LayoutOffset{LayoutId::ItemCellNum1}, 1, RoleHide, "Txt_Num_1"},
};
constexpr int kPartCount = int(sizeof kParts / sizeof kParts[0]);

// RUI_ROW_EQUIPPED: the game's "equipped" mark (a blue bar with a yellow tick at the cell's bottom left). Its widget
// isn't known yet: the probe build logs every part's visibility on the game's own accessory list (equipped and not).
// Until then the flag shows nothing. Fill in the part offsets (from kParts) when the probe names them.
const uint32_t kEquippedParts[] = {0};
constexpr int kEquippedPartCount = 0;

// EquipInfo's item sub-panels, hidden while a page shows (UEndEquipInfo; header dump).
const LayoutOffset kInfoParts[] = {
    P::kInfoStatusCell,   // Pnl_StatusCell: the materia "Lv." row and its bar (turn 2 probe: the game hides it on its accessory info)
    P::kInfoIcon,   // Icon_Item (shown again with the row's icon: ApplyInfoIcon)
    LayoutOffset{LayoutId::InfoIconMember},   // Icon_Member
    LayoutOffset{LayoutId::InfoEquipStatus},   // EquipStatus
    LayoutOffset{LayoutId::InfoEquipStatusUpgrade},   // EquipStatus_Upgrade
    LayoutOffset{LayoutId::InfoMateriaLevel},   // Materia_Level
    LayoutOffset{LayoutId::InfoMateriaAp},   // Materia_Ap
    LayoutOffset{LayoutId::InfoAbilityName},   // AbilityName
    LayoutOffset{LayoutId::InfoCraftItemLv},   // Txt_CraftItemLv
    LayoutOffset{LayoutId::InfoMagicGuide},   // Magic_Guide
    LayoutOffset{LayoutId::InfoMateriaList},   // Materia_ListNew2
    LayoutOffset{LayoutId::InfoCoreList},   // Core_List
    LayoutOffset{LayoutId::InfoChocoboSkill},   // Pnl_ChocoboSkill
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
    uint8_t num_kept;        // Txt_Num's text as the game left it (the gear lists show it empty: L11)
    wchar_t num_text[kNumTextChars];
    float opacity;
    int8_t tint_set;         // the image set drawn untinted (-1: none), and the colours it replaced
    float icon_color[4], set_color[4];
    long seq;          // the rows' seq at the last paint (text and icon index skipped when unchanged)
    int32_t index;
    uint8_t focused;   // dev probe build: the focus animation played on it (FocusExperiment)
    uint8_t lit;       // the row under the list's cursor (Highlight)
    uint8_t played;    // the page played BtnHover forward on it (the game didn't light it)
    void* hover;       // its BtnHover, once found (HoverAnimation)
};

constexpr int kInfoRowMax = 16;

struct InfoRecord {
    void* window;
    uint8_t parts[kInfoPartCount];
    uint8_t root, detail, title, text;
    void* ring;        // EquipInfo_C's Base_Black: null on another class
    uint8_t ring_vis;
    int row_count;     // the rows beside the text's panel (InfoRows), with their visibility
    void* rows[kInfoRowMax];
    uint8_t row_vis[kInfoRowMax];
    uint8_t icon_images[L::kIconCount];    // Icon_Item's image sets: visibility and SelectedIndex
    int32_t icon_index[L::kIconCount];
};

// The list title as the game wrote it at its accessory row's select, for the handback.
struct GameTitle {
    void* window;
    wchar_t text[kHeaderChars];
    uint8_t held;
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
    uint8_t icon_range_logged;   // a row's icon index past its image set's images was logged
    uint32_t color_holds;        // the game's setter darkened a full-colour icon: put back white at once (logged at close)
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
void* g_cells_window = nullptr;      // the window whose item cells the records are for
uint8_t g_cells_kept = 0;            // a page closed with its list going away: its cells keep the page's look until the
                                     // game sets them up for its own list (the list fades out with them: rui2, finding 3)
// The rows set_page_rows changed (bit i: row i), for a repaint of only those rows; all set when the count changed.
uint64_t g_rows_changed = ~0ull;
// set_page_rows' cost, for its log line (slow calls only)
double g_paint_ms = 0.0;
int g_paint_cells = 0;
// "materia.empty_socket": per item cell, a widget of the Materia panel's socket cell class in the row icon's canvas
struct SocketWidget {
    void* cell;
    void* widget;
    void* hover;      // its Blueprint's hover and unhover events (QuietSocket), or null
    void* unhover;
    uint8_t ringed;   // the page ran its hover: the cursor ring shows (RingSocket)
};
SocketWidget g_sockets[kPageCells];
int g_socket_count = 0;
void* g_socket_window = nullptr;     // the window the socket widgets were made in (they live as long as its cells)
uint8_t g_socket_refused = 0;        // making one failed on this window: no more tries there
InfoRecord g_info;
uint8_t g_info_recorded = 0;
GameTitle g_title;
void* g_overview_due = nullptr;      // the window whose gear rows a refresh asked for while its item list showed
int32_t g_category_select = -1;     // the index of the category select running (PageExec -> PageAfterExec)
constexpr int32_t kGameAccessoryRow = 2;   // the game's accessory row in the category list (rui_screen.cpp)
void* g_bp_class = nullptr;          // the last cell class checked, and whether it is Item_Cell_C
uint8_t g_bp_class_is = 0;
uint8_t g_logged_borrow = 0, g_logged_pool = 0, g_logged_handled = 0, g_logged_select = 0, g_logged_num = 0;
uint8_t g_logged_socket = 0;
uint8_t g_logged_socket_glow = 0;    // the hidden parts found shown again (HoldSocketsDark), a bit each
uint8_t g_logged_socket_button = 0;   // the socket's button looked up (QuietSocket), once
uint8_t g_logged_socket_ring = 0;     // the ring shown (1), put out (4) or refused (2), once each
// PageCalls with no call site in the game's C++ to read a cache from: found by name only
enum : int { PageCallPlayAnimationEx = kPageCalls, kAllPageCalls };
void* g_page_fn[kAllPageCalls];      // PageCalls found by name (UFunctions live as long as the game)
uint8_t g_logged_highlight = 0;
char g_refusal[128];                 // why the last PageCall didn't run, for the log
int g_own_color = 0;                 // the framework's own SetColorAndOpacity on a user widget is running (the filter skips it)
void* volatile g_color_original = nullptr;   // UUserWidget::SetColorAndOpacity's Func that the icon colour filter replaced
uint8_t g_color_hook_tried = 0;      // the filter's install was tried (once for the process)
#ifdef RUI_DEV_PAGE_PROBES
int g_probe_lines = 0;
constexpr int kProbeLines = 1500;
char g_focus_anim[2][24];           // RebirthUI.focusanim beside the exe: "<focus>[,<unfocus>]" (FocusExperiment)
char g_info_anim[24];               // RebirthUI.infoanim: one of the info panel's mode animations (InfoExperiment)
uint8_t g_info_anim_played = 0;
uint8_t g_category_code = 0;        // the category select running came from script (its index isn't in the locals)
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

// An UEndTextBlock's own text (its FString). False when unreadable or longer than `out` holds (a cut copy would put
// back the wrong text).
bool ReadText(void* text_block, wchar_t* out, size_t out_chars)
{
    out[0] = 0;
    const wchar_t* data = static_cast<const wchar_t*>(ReadPtr(text_block, L::kTextString));
    int32_t num = 0;
    if (!text_block || !ReadI32(text_block, L::kTextString + 8, &num) || num < 0) return false;
    if (!data || num == 0) return true;
    if (size_t(num) > out_chars) return false;
    __try {
        size_t k = 0;
        for (; k + 1 < out_chars && k < size_t(num) && data[k]; ++k) out[k] = data[k];
        out[k] = 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
        return false;
    }
}

bool WriteU8(void* at, uint8_t value)
{
    if (!at) return false;
    __try {
        *static_cast<volatile uint8_t*>(at) = value;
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

// ---- the highlight ----
// The game's selected row is blue by the cell's own BtnHover animation: a hover callback the game's setup puts on the
// cell's button plays it forward on the row the cursor reaches, and in reverse on the row it leaves. A cell the game
// never set up keeps its Blueprint's bindings, which play nothing, and a page's row on it stayed pale (rui2, finding 2:
// blue only on cells the game's own armour list had set up earlier). The page plays BtnHover on those cells itself; a
// cell with the game's callback is left to it. The game's setup empties the button's OnHovered: a binding still in it
// is a cell the game never set up.
bool GameLightsCell(void* cell)
{
    void* button = ReadPtr(cell, P::kCellButton);
    int32_t bound = -1;
    return button && ReadI32(button, P::kButtonOnHoveredNum, &bound) && bound == 0;
}

// An FName (its 8 bytes at `at`) whose text is `want`, case ignored.
bool NameIs(const void* object, uint32_t at, const char* want)
{
    const NamePool& pool = GameNamePool();
    uint64_t value = 0;
    char text[64];
    return pool.blocks && object && ReadU64(object, at, &value) &&
           DecodeName(pool, uint32_t(value), uint32_t(value >> 32), text, sizeof text) && _stricmp(text, want) == 0;
}

// The cell's BtnHover, and where it was found (for the log). Item_Cell_C's own property is null on a cell the game
// never set up (rui3: "the cell has no BtnHover" on every launch; turn 4 read them all null). The game's hover callback
// plays it by name from UEndUserWidget::SharedAnimations, a TMap<FName, UWidgetAnimation*>: its elements are
// {key, value, hash next, hash index}, 24 bytes each. Else the class's Animations, where UMG names it BtnHover_INST.
void* HoverAnimation(void* cell, const char** from)
{
    if (void* anim = ReadPtr(cell, P::kCellBtnHover)) { *from = "the cell's property"; return anim; }
    void* data = ReadPtr(cell, P::kSharedAnimations);
    int32_t num = 0;
    ReadI32(cell, P::kSharedAnimations + 8, &num);
    for (int32_t i = 0; data && i < num && i < 256; ++i) {
        const uint8_t* element = static_cast<const uint8_t*>(data) + 24u * uint32_t(i);
        void* anim = ReadPtr(element, 8);
        if (anim && NameIs(element, 0, "BtnHover")) { *from = "SharedAnimations"; return anim; }
    }
    void* cls = ReadPtr(cell, P::kObjectClass);
    for (int depth = 0; cls && depth < 8; ++depth, cls = ReadPtr(cls, P::kStructSuper)) {
        void* list = ReadPtr(cls, P::kClassAnimations);
        int32_t count = 0;
        ReadI32(cls, P::kClassAnimations + 8, &count);
        for (int32_t i = 0; list && i < count && i < 64; ++i) {
            void* anim = ReadPtr(list, 8u * uint32_t(i));
            if (anim && NameIs(anim, P::kObjectName, "BtnHover_INST")) { *from = "the cell class's Animations"; return anim; }
        }
    }
    return nullptr;
}

// Lights or puts out a row's cell. A cell the game lights is left to it; one the page lit is put out by the page, even
// once the game has set it up since (the record keeps what the page played).
void Highlight(PageCell& rec, bool lit)
{
    if (!rec.bp || rec.lit == uint8_t(lit ? 1 : 0)) return;
    rec.lit = lit ? 1 : 0;
    if (lit ? GameLightsCell(rec.cell) : !rec.played) return;
    const char* from = "";
    if (!rec.hover) rec.hover = HoverAnimation(rec.cell, &from);
    void* anim = rec.hover;
    if (anim && PageGame().play_cell_animation && PageGame().play_cell_animation(rec.cell, anim, lit ? 0 : 1)) {
        rec.played = lit ? 1 : 0;
        if (!(g_logged_highlight & 1)) {
            // the game's callbacks play the animation SharedAnimations holds: the cell's own property when this is 0
            uint8_t dup = 0xFF;
            ReadU8(rec.cell, P::kAnimationDuplication, &dup);
            g_logged_highlight |= 1;
            Log("page: BtnHover (from %s) played on a cell the game never set up (bAnimationDuplication %u)",
                from[0] ? from : "the record", dup);
        }
        return;
    }
    if (!(g_logged_highlight & 2)) {
        g_logged_highlight |= 2;
        Log("page: the highlighted row isn't drawn blue: %s", anim ? g_refusal : "no BtnHover on the cell, in its "
            "SharedAnimations or in its class's Animations");
    }
}

// The cursor's row lit, every other row's cell not: the row left first, as the game's hover callbacks run.
void RingSocket(void* cell, bool on);
void HighlightCursor()
{
    for (int i = 0; i < g_cell_count; ++i)
        if (g_cells[i].index != g_page.cursor) { Highlight(g_cells[i], false); RingSocket(g_cells[i].cell, false); }
    for (int i = 0; i < g_cell_count; ++i)
        if (g_cells[i].index == g_page.cursor) { Highlight(g_cells[i], true); RingSocket(g_cells[i].cell, true); }
}

#ifdef RUI_DEV_PAGE_PROBES
void ProbeLog(const char* fmt, ...);
void ProbeSockets(void* window);
void ProbeInfo(void* window, const char* when);
void ProbeFocus(void* window, const char* when);
void FocusExperiment(PageCell& rec, bool focused);
void ReadFocusAnim();
void ProbeTitle(void* window, const char* when);
void InfoExperiment(void* info);
#endif

// ---- icon tint ----
// The item list tints its icons (dark in a row): right for its one-colour gear icons, but it draws materia as black
// dots (turn 1, arm 3), while the category list shows them in colour. A full-colour image set is drawn untinted:
// white on the icon widget and on the set, put back with the cell.
const float kWhite[4] = {1.0f, 1.0f, 1.0f, 1.0f};

bool FullColour(int set) { return set >= 0 && set < L::kIconCount && strcmp(kIconImageNames[set], "Icon_MateriaIcon") == 0; }

bool ReadColor(void* widget, uint32_t offset, float out[4])
{
    for (uint32_t i = 0; i < 4; ++i)
        if (!ReadF32(widget, offset + 4u * i, &out[i])) return false;
    return true;
}

bool IsColor(void* widget, uint32_t offset, const float want[4])
{
    float now[4];
    return ReadColor(widget, offset, now) && memcmp(now, want, sizeof now) == 0;
}

void* IconImage(void* icon, int set) { return ReadPtr(icon, L::kIconImages + 8u * uint32_t(set)); }

bool RestoreTint(PageCell& rec)
{
    if (rec.tint_set < 0) return true;
    void* icon = ReadPtr(rec.cell, P::kCellIcon);
    void* image = IconImage(icon, rec.tint_set);
    const PageOps& o = PageGame();
    bool ok = true;
    if (icon && !IsColor(icon, P::kUserWidgetColor, rec.icon_color) && !o.set_color(icon, ColorUserWidget, rec.icon_color)) ok = false;
    if (image && !IsColor(image, P::kImageSetColor, rec.set_color) && !o.set_color(image, ColorImageSet, rec.set_color)) ok = false;
    if (ok) rec.tint_set = -1;
    return ok;
}

// The cell's icon shows `set` (-1: none): untinted when it's a full-colour set, the game's tint otherwise.
void TintIcon(PageCell& rec, int set)
{
    if (rec.tint_set >= 0 && rec.tint_set != set && !RestoreTint(rec)) return;
    if (!FullColour(set)) return;
    void* icon = ReadPtr(rec.cell, P::kCellIcon);
    void* image = IconImage(icon, set);
    if (!icon || !image) return;
    if (rec.tint_set < 0) {
        if (!ReadColor(icon, P::kUserWidgetColor, rec.icon_color) || !ReadColor(image, P::kImageSetColor, rec.set_color)) return;
        rec.tint_set = int8_t(set);
#ifdef RUI_DEV_PAGE_PROBES
        ProbeLog("probe tint: cell %p icon (%.2f, %.2f, %.2f, %.2f), %s (%.2f, %.2f, %.2f, %.2f) -> white", rec.cell,
                 rec.icon_color[0], rec.icon_color[1], rec.icon_color[2], rec.icon_color[3], kIconImageNames[set],
                 rec.set_color[0], rec.set_color[1], rec.set_color[2], rec.set_color[3]);
#endif
    }
    const PageOps& o = PageGame();
    if (!g_color_hook_tried) {
        g_color_hook_tried = 1;
        if (o.hold_icon_color && o.hold_icon_color(icon))
            Log("page: a full-colour icon's colour is held white through the game's own animation (the user widget's "
                "SetColorAndOpacity filtered)");
        else
            Log("page: the icon colour filter isn't installed (%s): the window's tick puts the colour back after the game's "
                "animation", g_refusal[0] ? g_refusal : "no PageOps");
    }
    if (!IsColor(icon, P::kUserWidgetColor, kWhite)) o.set_color(icon, ColorUserWidget, kWhite);
    if (!IsColor(image, P::kImageSetColor, kWhite)) o.set_color(image, ColorImageSet, kWhite);
}

// ---- "materia.empty_socket": the game's own empty socket in a row's icon ----
// An empty socket is the Materia panel's socket cell (UEndMateriaListCellNew) with its orb collapsed: its hole layers
// show (turn 7, probe 3: no image-set index draws it). A row with this icon gets a widget of that cell class, made once
// per item cell and added to the canvas that holds the row icon's materia image set, its hole over where the orb shows.
// It is collapsed whenever the cell shows anything else, and stays in the cell (collapsed) for the window's life.
bool IsEmptySocket(const PageRow& row)
{
    return row.icon_kind == RUI_ICON_BORROWED && strcmp(row.icon_name, "materia.empty_socket") == 0;
}

int MateriaSet() { return IconSetIndex("Icon_MateriaIcon"); }

// The Materia panel's socket cell class (its first cell in either list), or null while it shows no socket.
void* SocketClass(void* window)
{
    void* panel = ReadPtr(window, P::kWindowMateriaList);
    const uint32_t lists[2] = {P::kMateriaList1, P::kMateriaList2};
    for (uint32_t at : lists) {
        void* box = ReadPtr(ReadPtr(panel, at), P::kMateriaListBox);
        if (BoxCount(box) <= 0) continue;
        void* cls = ReadPtr(Game().child_at(box, 0), P::kObjectClass);
        int32_t size = 0;
        if (cls && ReadI32(cls, P::kStructSize, &size) && size >= int32_t(P::kSocketCellSize)) return cls;
    }
    return nullptr;
}

bool SlotLayout(void* widget, AnchorData* out)
{
    void* slot = ReadPtr(widget, L::kWidgetSlot);
    return slot && ReadBytes(slot, L::kSlotLayout, out, sizeof *out);
}

// A point-anchored layout's box in its parent's anchor frame: top left and size (false for a stretched or odd one).
bool PointBox(const AnchorData& a, Vec2* at, Vec2* size)
{
    if (a.min.x != a.max.x || a.min.y != a.max.y) return false;
    if (!(a.right > 1.0f && a.right < 512.0f && a.bottom > 1.0f && a.bottom < 512.0f)) return false;
    *size = {a.right, a.bottom};
    *at = {a.left - a.alignment.x * a.right, a.top - a.alignment.y * a.bottom};
    return true;
}

// The panel's own orb where it draws: a live socket's orb image (a filled socket's), its size and centre in its cell's
// layout frame, and the cell's size, from their cached geometry (the overview drew them). The socket cell's layout
// boxes don't give it: its Icon_Item box is 100 x 30 around a smaller orb (rui3: drawn at 0.32, a third of the size).
bool LiveOrb(void* window, Vec2* centre, Vec2* size, Vec2* whole)
{
    const GameOps& g = Game();
    if (!g.cached_geometry || !g.child_at) return false;
    const int set = MateriaSet();
    void* panel = ReadPtr(window, P::kWindowMateriaList);
    const uint32_t lists[2] = {P::kMateriaList1, P::kMateriaList2};
    for (uint32_t at : lists) {
        void* box = ReadPtr(ReadPtr(panel, at), P::kMateriaListBox);
        const int n = BoxCount(box);
        for (int i = 0; i < n && i < 16; ++i) {
            void* cell = g.child_at(box, i);
            void* orb = set >= 0 ? IconImage(ReadPtr(cell, P::kSocketOrb), set) : nullptr;
            Geometry c{}, o{};
            if (!orb || !g.cached_geometry(cell, &c) || !g.cached_geometry(orb, &o)) continue;
            if (!(c.scale > 0.0f && o.scale > 0.0f && o.size.x > 4.0f && o.size.y > 4.0f && c.size.x > 4.0f &&
                  c.size.y > 4.0f && c.size.x < 1024.0f && c.size.y < 1024.0f))
                continue;
            const float k = o.scale / c.scale;
            *size = {o.size.x * k, o.size.y * k};
            *centre = {(o.absolute.x - c.absolute.x) / c.scale + size->x * 0.5f,
                       (o.absolute.y - c.absolute.y) / c.scale + size->y * 0.5f};
            *whole = c.size;
            if (size->x < 512.0f && centre->x > -512.0f && centre->x < 1024.0f && centre->y > -512.0f && centre->y < 1024.0f)
                return true;
        }
    }
    return false;
}

// The socket's orb, scaled to the row's orb and centred on it (render scale about its top left): measured on the
// panel's live orb, else from the socket cell's own layout.
constexpr float kSocketOrbUnits = 32.0f;   // the socket cell's orb box, in its own units (the live measure, turn sockets)
constexpr float kSocketHoleFit = 0.65f;    // the hole (37 at scale 1) to about a row orb's drawn size (22 of its 32)

// One placement per window: every row's socket the same size and place (the first one made sets it).
struct SocketPlace {
    void* window;
    AnchorData layout;
    float scale;
};
SocketPlace g_socket_place{};

bool PlaceSocket(void* widget, void* slot, void* row_orb)
{
    const GameOps& g = Game();
    if (g_socket_place.window && g_socket_place.window == g_page.window) {
        if (!g.set_layout(slot, g_socket_place.layout)) return false;
        g.set_render_pivot(widget, 0.0f, 0.0f);
        g.set_render_scale(widget, g_socket_place.scale, g_socket_place.scale);
        return true;
    }
    AnchorData row{}, own{};
    Vec2 row_at{}, row_size{}, own_at{}, own_size{};
    if (!SlotLayout(row_orb, &row) || !PointBox(row, &row_at, &row_size)) return false;
    Vec2 centre{}, whole{};
    const bool live = LiveOrb(g_page.window, &centre, &own_size, &whole);
    if (!live) {
        if (!SlotLayout(ReadPtr(widget, P::kSocketOrb), &own) || !PointBox(own, &own_at, &own_size)) return false;
        if (!(g.layout_prepass && g.desired_size && g.layout_prepass(widget) && g.desired_size(widget, &whole)) ||
            !(whole.x >= own_size.x && whole.y >= own_size.y && whole.x < 1024.0f && whole.y < 1024.0f))
            whole = {own_at.x * 2.0f + own_size.x, own_at.y * 2.0f + own_size.y};
        centre = {own_at.x + own_size.x * 0.5f, own_at.y + own_size.y * 0.5f};
    }
    // the hole is larger than the orb box it sits under: matched box to box, its dark disc drew 37 px across beside
    // the rows' 22 px orbs (turn sockets, scale 1.00) and its glow reached the label. kSocketHoleFit brings the hole to
    // about the orb's size. The layout path's orb box (100 x 30) isn't the orb: there the row's box stands for it.
    const float s = (live ? row_size.x / own_size.x : row_size.x / kSocketOrbUnits) * kSocketHoleFit;
    AnchorData want{};
    want.min = row.min;
    want.max = row.max;
    want.left = row_at.x + row_size.x * 0.5f - centre.x * s;
    want.top = row_at.y + row_size.y * 0.5f - centre.y * s;
    want.right = whole.x;
    want.bottom = whole.y;
    if (!g.set_layout(slot, want)) return false;
    g.set_render_pivot(widget, 0.0f, 0.0f);
    g.set_render_scale(widget, s, s);
    g_socket_place = SocketPlace{g_page.window, want, s};
    if (!g_logged_socket) {
        g_logged_socket = 1;
        Log("page: \"materia.empty_socket\": the socket cell (%.0f x %.0f, its orb %.0f x %.0f centred at %.0f, %.0f, %s) "
            "drawn at %.2f over the row's orb (%.0f x %.0f at %.0f, %.0f)", whole.x, whole.y, own_size.x, own_size.y,
            centre.x, centre.y, live ? "measured on the panel" : "from its layout", s, row_size.x, row_size.y, row_at.x,
            row_at.y);
    }
    return true;
}

// The socket cell's parts an empty socket doesn't show: the orb, the link line, the light (its canvas holds the glow
// images), its line, and the selection cursor.
const LayoutOffset kSocketHidden[5] = {P::kSocketOrb, P::kSocketLine, P::kSocketLight, P::kSocketLightLine, P::kSocketCursor};
const char* const kSocketHiddenNames[5] = {"orb", "link line", "light", "light line", "cursor"};

// The sockets' hidden parts kept hidden (an empty socket shows its hole only). The cursor ring is other parts, the
// Blueprint's own (RingSocket).
void HoldSocketsDark(void* window)
{
    if (window != g_socket_window) return;
    for (int i = 0; i < g_socket_count; ++i) {
        void* widget = g_sockets[i].widget;
        if (!widget || Vis(widget) == VisCollapsed) continue;
        for (int k = 0; k < 5; ++k) {
            void* part = ReadPtr(widget, kSocketHidden[k]);
            const uint8_t vis = part ? Vis(part) : VisCollapsed;
            if (vis == VisCollapsed || vis == kNoVis) continue;
            SetVis(part, VisCollapsed);
            if (!(g_logged_socket_glow & (1u << k))) {
                g_logged_socket_glow |= uint8_t(1u << k);
                Log("page: \"materia.empty_socket\": the socket's %s showed again (visibility %u): hidden",
                    kSocketHiddenNames[k], unsigned(vis));
            }
        }
    }
}

// The socket's cursor ring (turn gate; the owner: "I like the ring i thought it was supposed to be there on navigating
// down as well as up"). Materia_List_CellNew_C binds two events to Materia_Button's hover
// (BndEvt__Materia_Button_..._OnButtonHoverEvent). Its graph, read from the game's package: on hover, stop UnHover,
// play BtnHover once and BtnHover_Loop looping; on unhover, play UnHover once, stop BtnHover_Loop and BtnHover. Those
// show and hide the ring (Cursor_Waku, Cursor_Light, Cursor_Arrow1-4). Left bound, they ran only when the cursor moved
// Up onto a row. The page takes them: it finds each event by the function name its binding holds, empties the button's
// bindings as the game's setup empties its own cells', and runs them itself as the cursor reaches or leaves the row.
void* SocketButton(void* widget)
{
    void* stack[64];
    int top = 0, seen = 0;
    if (void* root = ReadPtr(ReadPtr(widget, P::kUserWidgetTree), P::kTreeRoot)) stack[top++] = root;
    while (top > 0 && seen++ < 128) {
        void* w = stack[--top];
        if (NameIs(w, P::kObjectName, "Materia_Button")) return w;
        void* cls = ReadPtr(w, P::kObjectClass);
        bool panel = false;
        for (int depth = 0; cls && depth < 32 && !panel; ++depth, cls = ReadPtr(cls, P::kStructSuper))
            panel = NameIs(cls, P::kObjectName, "PanelWidget");
        void* slots = panel ? ReadPtr(w, L::kPanelSlots) : nullptr;
        int32_t num = 0;
        if (!slots || !ReadI32(w, L::kPanelSlots + 8, &num)) continue;
        for (int32_t i = 0; i < num && i < 64 && top < 64; ++i)
            if (void* child = ReadPtr(ReadPtr(slots, 8u * uint32_t(i)), L::kSlotContent)) stack[top++] = child;
    }
    return nullptr;
}

// The UFunction a delegate list's first binding names, in the object's class (or a super). Null when there isn't one.
void* BoundEvent(void* object, const void* button, uint32_t list)
{
    void* data = ReadPtr(button, list);
    int32_t num = 0;
    uint64_t name = 0;
    if (!data || !ReadI32(button, list + 8, &num) || num < 1 || num > 8 || !ReadU64(data, 8, &name) || !name) return nullptr;
    void* cls = ReadPtr(object, P::kObjectClass);
    for (int depth = 0; cls && depth < 8; ++depth, cls = ReadPtr(cls, P::kStructSuper)) {
        void* fn = ReadPtr(cls, P::kStructChildren);
        uint64_t have = 0;
        for (int n = 0; fn && n < 1024; ++n, fn = ReadPtr(fn, P::kFieldNext))
            if (ReadU64(fn, P::kObjectName, &have) && have == name) return fn;
    }
    return nullptr;
}

// Takes the socket's hover events from its button: found, then the bindings emptied (only with both found). And the
// button made unfocusable before its Slate button is built (the widget isn't in a panel yet): the item list moves its
// highlight by focus, and a focusable button inside the row took it when the cursor came from below (step 0 of the
// footage turn: on cells the game had set up, moving Up left the row grey, its own button unfocused; turn gate: the
// socket's hover ran on Up only).
void QuietSocket(SocketWidget& s)
{
    void* button = SocketButton(s.widget);
    int32_t hovered = -1, unhovered = -1;
    uint8_t focusable = 0xFF;
    if (button) {
        ReadU8(button, P::kButtonIsFocusable, &focusable);
        if (focusable) WriteU8(static_cast<uint8_t*>(button) + P::kButtonIsFocusable, 0);
        ReadI32(button, P::kButtonOnHoveredNum, &hovered);
        ReadI32(button, P::kButtonOnUnhoveredNum, &unhovered);
        s.hover = BoundEvent(s.widget, button, P::kButtonOnHovered);
        s.unhover = BoundEvent(s.widget, button, P::kButtonOnUnhovered);
    }
    const bool both = s.hover && s.unhover;
    if (both) {
        auto* at = static_cast<uint8_t*>(button);
        WriteI32(at + P::kButtonOnHoveredNum, 0);
        WriteI32(at + P::kButtonOnUnhoveredNum, 0);
    } else {
        s.hover = s.unhover = nullptr;
    }
    if (!g_logged_socket_button) {
        g_logged_socket_button = 1;
        if (both)
            Log("page: \"materia.empty_socket\": the socket's Materia_Button hover events (OnHovered %d, OnUnhovered %d) "
                "found and emptied: the page runs them as the cursor reaches and leaves the row; the button made "
                "unfocusable (it was %u)", hovered, unhovered, unsigned(focusable));
        else
            Log("page: \"materia.empty_socket\": the socket's hover events weren't found (button %s, OnHovered %d, "
                "OnUnhovered %d): its cursor ring is left to the game", button ? "found" : "not found", hovered, unhovered);
    }
}

SocketWidget* SocketRecord(void* cell)
{
    if (!cell || g_socket_window != g_cells_window) return nullptr;
    for (int i = 0; i < g_socket_count; ++i)
        if (g_sockets[i].cell == cell) return &g_sockets[i];
    return nullptr;
}

// The cell's socket widget, if this window has one for it.
void* FindSocket(void* cell)
{
    SocketWidget* s = SocketRecord(cell);
    return s ? s->widget : nullptr;
}

// The cell's socket ring on (the cursor's row, its socket showing) or off, once per change, as the game's hover and
// unhover would.
void RingSocket(void* cell, bool on)
{
    SocketWidget* s = SocketRecord(cell);
    if (!s || !s->hover || s->ringed == uint8_t(on ? 1 : 0)) return;
    if (on && Vis(s->widget) == VisCollapsed) return;
    const bool ok = PageGame().call_event && PageGame().call_event(s->widget, on ? s->hover : s->unhover);
    s->ringed = on ? 1 : 0;   // not retried: a refused call is logged once
    const uint8_t bit = !ok ? 2 : on ? 1 : 4;
    if (!(g_logged_socket_ring & bit)) {
        g_logged_socket_ring |= bit;
        if (ok) Log("page: \"materia.empty_socket\": the cursor ring %s (the socket's own %s event)", on ? "shown" : "put out",
                    on ? "hover" : "unhover");
        else Log("page: \"materia.empty_socket\": the socket's %s event didn't run: %s", on ? "hover" : "unhover", g_refusal);
    }
}

void* MakeSocket(void* cell)
{
    if (g_socket_window != g_page.window) {
        g_socket_window = g_page.window;
        g_socket_count = 0;
        g_socket_refused = 0;
    }
    if (g_socket_refused || g_socket_count == kPageCells) return nullptr;
    const GameOps& g = Game();
    void* orb = IconImage(ReadPtr(cell, P::kCellIcon), MateriaSet());
    void* canvas = ReadPtr(ReadPtr(orb, L::kWidgetSlot), L::kSlotParent);
    void* cls = SocketClass(g_page.window);
    if (!cls) {
        if (!g_logged_borrow) { g_logged_borrow = 1; Log("icon materia.empty_socket: the Materia panel shows no socket yet"); }
        return nullptr;    // tried again at the next paint
    }
    const char* why = !orb ? "the row icon has no materia image set" : !canvas ? "the row icon's image set has no panel"
                    : !(g.create_widget && g.add_to_canvas && g.set_layout) ? "the game calls it needs aren't there" : nullptr;
    void* widget = why ? nullptr : g.create_widget(g_page.window, cls);
    SocketWidget made{cell, widget, nullptr, nullptr, 0};
    if (widget) QuietSocket(made);   // before it joins the canvas, where its Slate widgets are built
    void* slot = widget ? g.add_to_canvas(canvas, widget) : nullptr;
    if (!why && !widget) why = "a socket cell couldn't be made";
    else if (!why && !slot) why = "the socket cell couldn't be added to the row icon's canvas";
    else if (!why && !PlaceSocket(widget, slot, orb)) why = "the socket cell couldn't be placed over the row's orb";
    if (why) {
        if (widget) SetVis(widget, VisCollapsed);
        g_socket_refused = 1;
        Log("page: \"materia.empty_socket\" is off on this window: %s", why);
        return nullptr;
    }
    // as the panel draws an empty socket (turn 7): no orb, no link line or its light, no cursor; the hole shows
    for (uint32_t at : kSocketHidden) SetVis(ReadPtr(widget, at), VisCollapsed);
    SetVis(ReadPtr(widget, P::kSocketBase), VisSelfHitTestInvisible);
    SetVis(ReadPtr(widget, P::kSocketLightBase), VisHitTestInvisible);
    g_sockets[g_socket_count++] = made;
    return widget;
}

// Shows or hides the cell's socket. True when it shows.
bool ShowSocket(void* cell, bool show)
{
    void* widget = FindSocket(cell);
    if (show && !widget) widget = MakeSocket(cell);
    if (!show) RingSocket(cell, false);   // the ring out before it hides: shown again later, it starts without
    if (widget) SetVis(widget, show ? VisHitTestInvisible : VisCollapsed);
    return show && widget;
}

// Puts a cell back as the game had left it. False when a part couldn't be set (the record is kept for a retry).
bool RestoreCellRecord(PageCell& rec)
{
    const GameOps& g = Game();
    bool ok = true;
    Highlight(rec, false);    // a row the page lit goes out before the game has the cell again
    ShowSocket(rec.cell, false);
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
    if (void* num = rec.num_kept ? ReadPtr(rec.cell, P::kCellNum) : nullptr) {
        wchar_t text[kNumTextChars];
        if ((!ReadText(num, text, kNumTextChars) || wcscmp(text, rec.num_text) != 0) && !g.set_text(num, rec.num_text)) ok = false;
    }
    float now = -1.0f;
    if (!(ReadF32(rec.cell, P::kWidgetOpacity, &now) && now == rec.opacity) && !g.set_opacity(rec.cell, rec.opacity)) ok = false;
    if (!RestoreTint(rec)) ok = false;
#ifdef RUI_DEV_PAGE_PROBES
    FocusExperiment(rec, false);
#endif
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
    rec.tint_set = -1;
    for (int i = 0; i < kPartCount; ++i) {
        rec.vis[i] = kNoVis;
        if (kParts[i].bp && !rec.bp) continue;
        rec.vis[i] = Vis(PartWidget(cell, kParts[i]));
    }
    void* icon = ReadPtr(cell, P::kCellIcon);
    for (int k = 0; k < L::kIconCount; ++k) rec.images[k] = Vis(ReadPtr(icon, L::kIconImages + 8u * uint32_t(k)));
    void* num = ReadPtr(cell, P::kCellNum);
    rec.num_kept = num && ReadText(num, rec.num_text, kNumTextChars) ? 1 : 0;
    if (num && !rec.num_kept && !g_logged_num) {
        g_logged_num = 1;
        Log("page: an item cell's Txt_Num text couldn't be read: a page's value may stay on the game's own list");
    }
    rec.opacity = 1.0f;
    ReadF32(cell, P::kWidgetOpacity, &rec.opacity);
    return &rec;
}

void RestoreAllCells(bool widgets)
{
    for (int i = g_cell_count - 1; i >= 0; --i)
        if (!widgets || RestoreCellRecord(g_cells[i])) DropCell(&g_cells[i]);
    if (g_cell_count == 0) g_cells_kept = 0;
}

// ---- painting ----
bool ResolveRowIcon(void* window, const PageRow& row, int* set, int32_t* index)
{
    return PageResolveIcon(window, row.icon_kind, row.icon_name, row.icon_index, set, index);
}

// Each frame (the window's tick), a page cell's full-colour icon white again where the game tinted it: the cell's own
// animation for a row the highlight leaves drives the icon widget's colour to black over the next frames (turn 5: the
// log at the select read white, the frames showed black from the next frame on; the cell's normal colour is (0, 0, 0,
// 1)). Only the icon widget: the animation leaves the image set's colour alone.
void RetintCells()
{
    for (int i = 0; i < g_cell_count; ++i) {
        PageCell& rec = g_cells[i];
        if (rec.tint_set < 0 || rec.seq != g_page.seq || rec.index < 0 || rec.index >= g_page.count) continue;
        void* icon = ReadPtr(rec.cell, P::kCellIcon);
        float now[4];
        if (!icon || !ReadColor(icon, P::kUserWidgetColor, now) || memcmp(now, kWhite, sizeof now) == 0) continue;
        PageGame().set_color(icon, ColorUserWidget, kWhite);
#ifdef RUI_DEV_PAGE_PROBES
        ProbeLog("probe tint (tick): row %d's icon (%.2f, %.2f, %.2f, %.2f) -> white", rec.index, now[0], now[1], now[2], now[3]);
#endif
    }
}

// After the game's own SetColorAndOpacity on a user widget (the icon colour filter): a live page's full-colour icon goes
// back to white in the same call, so no frame draws it dark. The cell's own animation for a row the highlight leaves sets
// the icon's colour every frame through that setter (a property track calls it by ProcessEvent), after the window's tick
// (turn 6: the tick's retint held only once the animation ended, 3-5 frames black per move). Its other tracks (the
// row's own fade) play as the game has them.
void HoldIconWhite(void* widget)
{
    if ((g_page.phase != PhaseLive && !g_cells_kept) || !widget || g_own_color) return;   // kept: the fading rows too
    for (int i = 0; i < g_cell_count; ++i) {
        const PageCell& rec = g_cells[i];
        if (rec.tint_set < 0 || rec.seq != g_page.seq || rec.index < 0 || rec.index >= g_page.count) continue;
        if (ReadPtr(rec.cell, P::kCellIcon) != widget) continue;
        float now[4];
        if (!ReadColor(widget, P::kUserWidgetColor, now) || memcmp(now, kWhite, sizeof now) == 0) return;
        ++g_page.color_holds;
        PageGame().set_color(widget, ColorUserWidget, kWhite);
#ifdef RUI_DEV_PAGE_PROBES
        ProbeLog("probe tint (setter): row %d's icon (%.2f, %.2f, %.2f, %.2f) -> white", rec.index, now[0], now[1], now[2], now[3]);
#endif
        return;
    }
}

// An image set draws nothing for an index past its images (Materia Loadouts turn: Icon_MateriaIcon 6, the empty
// slot): said once per page, so the client can pick an index the set has.
void NoteIconRange(void* image, int set, int32_t set_index, int32_t row)
{
    int32_t images = 0;
    if (g_page.icon_range_logged || !ReadI32(image, P::kImageSetImages + 8, &images) || images <= 0 || set_index < images) return;
    g_page.icon_range_logged = 1;
    Log("page %u: row %d's icon %s %d is past the set's %d images (0-%d): nothing draws there", g_page.handle, row,
        kIconImageNames[set], set_index, images, images - 1);
}

// A text block's text, set only when it differs: the game's SetText relays the text out (rui2: a slot list's rows cost
// 10-23 ms with every text set again).
void SetTextIfDiffers(void* text_block, const wchar_t* text)
{
    wchar_t now[kNumTextChars];
    if (ReadText(text_block, now, kNumTextChars) && wcscmp(now, text) == 0) return;
    Game().set_text(text_block, text);
}

void PaintCell(void* cell, int32_t index)
{
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    if (g_cell_count && g_cells_window != g_page.window) RestoreAllCells(false);   // another window's cells: gone
    g_cells_window = g_page.window;
    PageCell* rec = RecordCell(cell);
    const GameOps& g = Game();
    const bool has_row = index >= 0 && index < g_page.count;
    const PageRow* row = has_row ? &g_page.rows[index] : nullptr;
    const bool fresh = rec->seq != g_page.seq || rec->index != index;
    rec->seq = g_page.seq;
    rec->index = index;
    int set = -1;
    int32_t set_index = 0;
    const bool socket = row && IsEmptySocket(*row);
    if (row && !socket) ResolveRowIcon(g_page.window, *row, &set, &set_index);
    for (int i = 0; i < kPartCount; ++i) {
        const Part& part = kParts[i];
        if (rec->vis[i] == kNoVis) continue;
        void* w = PartWidget(cell, part);
        if (!w) continue;
        switch (part.role) {
        case RoleTitle:
            SetTextIfDiffers(w, row ? row->title : L"");
            break;
        case RoleValue:
            if (row && row->value[0]) {
                SetTextIfDiffers(w, row->value);
                SetVis(w, VisHitTestInvisible);
            } else {
                SetVis(w, VisCollapsed);
            }
            break;
        case RoleNew:
            SetVis(w, row && (row->flags & RUI_ROW_NEW) ? (Shows(rec->vis[i]) ? rec->vis[i] : VisHitTestInvisible) : VisCollapsed);
            break;
        case RoleIcon: {
            // the empty socket: the icon's own image sets hidden, the socket widget in its canvas shown
            const bool socket_shows = socket && ShowSocket(cell, true);
            if (!socket_shows) ShowSocket(cell, false);
            const bool shows = set >= 0 || socket_shows;
            SetVis(w, shows ? (Shows(rec->vis[i]) ? rec->vis[i] : VisSelfHitTestInvisible) : VisCollapsed);
            for (int k = 0; shows && k < L::kIconCount; ++k) {
                void* image = ReadPtr(w, L::kIconImages + 8u * uint32_t(k));
                if (!image) continue;
                SetVis(image, k == set ? VisHitTestInvisible : VisCollapsed);
                if (k == set) {
                    int32_t now = -1;
                    if (fresh || !ReadI32(image, P::kImageSetIndex, &now) || now != set_index) g.set_selected_index(image, set_index);
                    if (fresh) NoteIconRange(image, set, set_index, index);
                }
            }
            TintIcon(*rec, set);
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
    Highlight(*rec, row && index == g_page.cursor);
    RingSocket(cell, socket && index == g_page.cursor);
#ifdef RUI_DEV_PAGE_PROBES
    FocusExperiment(*rec, row && index == g_page.cursor);
#endif
    if (row) CallSetupCell(index, cell);
    QueryPerformanceCounter(&t1);
    g_paint_ms += double(t1.QuadPart - t0.QuadPart);   // in counts; ApplyRows turns it into ms
    ++g_paint_cells;
}

// ---- the info panel, header ----
void* InfoRoot(void* info) { return ReadPtr(ReadPtr(info, P::kUserWidgetTree), P::kTreeRoot); }

// EquipInfo_C's own parts are read only on that class (its size; the header dump's layout).
bool InfoHasBpParts(void* info)
{
    int32_t size = 0;
    return ReadI32(ReadPtr(info, P::kObjectClass), P::kStructSize, &size) && size == int32_t(P::kInfoBpSize);
}

// Whether `w` is `panel` or inside it (each widget's slot names the panel that holds it).
bool Inside(void* w, void* panel)
{
    for (int depth = 0; w && depth < 24; ++depth, w = ReadPtr(ReadPtr(w, L::kWidgetSlot), L::kSlotParent))
        if (w == panel) return true;
    return false;
}

void* SlotParent(void* w) { return ReadPtr(ReadPtr(w, L::kWidgetSlot), L::kSlotParent); }

// The rows a game item's info leaves beside the page's text (turn 4: Pnl_MateriaLevelAp and Pnl_Weapon, two empty
// bars with diamonds, though the "Lv." label inside was hidden): every other child of the box that holds the text's
// panel (Sub_Info). None when that box is the root; a child that holds the title, the icon or the ring is left alone.
int InfoRows(void* info, void** out, int max)
{
    void* text_panel = SlotParent(ReadPtr(info, P::kInfoText));
    void* box = SlotParent(text_panel);
    if (!text_panel || !box || box == InfoRoot(info)) return 0;
    void* slots = ReadPtr(box, L::kPanelSlots);
    int32_t num = 0;
    if (!slots || !ReadI32(box, L::kPanelSlots + 8, &num)) return 0;
    const uint32_t shown[3] = {P::kInfoTitle, P::kInfoIcon, P::kInfoBaseBlack};
    int n = 0;
    for (int32_t i = 0; i < num && i < 64 && n < max; ++i) {
        void* child = ReadPtr(ReadPtr(slots, 8u * uint32_t(i)), L::kSlotContent);
        bool keep = !child || child == text_panel;
        for (uint32_t at : shown) keep = keep || Inside(ReadPtr(info, at), child);
        if (!keep) out[n++] = child;
    }
    return n;
}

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
    const bool bp = InfoHasBpParts(info);
    g_info.ring = bp ? ReadPtr(info, P::kInfoBaseBlack) : nullptr;
    g_info.ring_vis = Vis(g_info.ring);
    g_info.row_count = bp ? InfoRows(info, g_info.rows, kInfoRowMax) : 0;
    for (int i = 0; i < g_info.row_count; ++i) g_info.row_vis[i] = Vis(g_info.rows[i]);
    void* icon = ReadPtr(info, P::kInfoIcon);
    for (int k = 0; k < L::kIconCount; ++k) {
        void* image = IconImage(icon, k);
        g_info.icon_images[k] = Vis(image);
        g_info.icon_index[k] = -1;
        ReadI32(image, P::kImageSetIndex, &g_info.icon_index[k]);
    }
    g_info_recorded = 1;
}

// The info panel's icon shows the highlighted row's icon (one image set) in its ring, or neither for a row without one
// (turn 3: an empty black ring).
void ApplyInfoIcon()
{
    if (g_page.phase != PhaseLive || !g_info_recorded) return;
    void* icon = ReadPtr(ReadPtr(g_page.window, P::kWindowEquipInfo), P::kInfoIcon);
    if (!icon) return;
    int set = -1;
    int32_t set_index = 0;
    // an empty socket's row: the game's empty ring, no icon in it
    bool socket = false;
    if (g_page.cursor >= 0 && g_page.cursor < g_page.count) {
        socket = IsEmptySocket(g_page.rows[g_page.cursor]);
        if (!socket) ResolveRowIcon(g_page.window, g_page.rows[g_page.cursor], &set, &set_index);
    }
    SetVis(icon, set >= 0 ? VisSelfHitTestInvisible : VisCollapsed);
    SetVis(g_info.ring, set < 0 && !socket ? VisCollapsed : Shows(g_info.ring_vis) ? g_info.ring_vis : VisHitTestInvisible);
    for (int k = 0; set >= 0 && k < L::kIconCount; ++k) {
        void* image = IconImage(icon, k);
        if (!image) continue;
        SetVis(image, k == set ? VisHitTestInvisible : VisCollapsed);
        int32_t now = -1;
        if (k == set && (!ReadI32(image, P::kImageSetIndex, &now) || now != set_index)) Game().set_selected_index(image, set_index);
    }
}

void ApplyInfoLayout(void* window)
{
    RecordInfo(window);
    void* info = ReadPtr(window, P::kWindowEquipInfo);
    for (int i = 0; i < kInfoPartCount; ++i) SetVis(ReadPtr(info, kInfoParts[i]), VisCollapsed);
    SetVis(ReadPtr(window, P::kWindowInfoAccessory), VisCollapsed);
    for (int i = 0; i < g_info.row_count; ++i) SetVis(g_info.rows[i], VisCollapsed);
    SetVis(g_info.ring, VisCollapsed);       // shown again with a row's icon (ApplyInfoIcon)
    if (void* root = InfoRoot(info)) SetVis(root, VisSelfHitTestInvisible);
    const uint32_t texts[2] = {P::kInfoTitle, P::kInfoText};
    for (uint32_t at : texts)
        if (void* w = ReadPtr(info, at); w && !Shows(Vis(w))) SetVis(w, VisHitTestInvisible);
#ifdef RUI_DEV_PAGE_PROBES
    ProbeInfo(window, "page");
    InfoExperiment(info);
#endif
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
    SetVis(g_info.ring, g_info.ring_vis);
    for (int i = 0; i < g_info.row_count; ++i) SetVis(g_info.rows[i], g_info.row_vis[i]);
    void* icon = ReadPtr(info, P::kInfoIcon);
    for (int k = 0; k < L::kIconCount; ++k) {
        void* image = IconImage(icon, k);
        int32_t now = -1;
        if (image && g_info.icon_index[k] >= 0 && ReadI32(image, P::kImageSetIndex, &now) && now != g_info.icon_index[k])
            Game().set_selected_index(image, g_info.icon_index[k]);
        SetVis(image, g_info.icon_images[k]);
    }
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

// After the game's own select of its accessory row: the list title it wrote, kept for the handback.
void KeepGameTitle(void* window)
{
    void* title = ReadPtr(window, L::kWindowListTitle);
    wchar_t now[kHeaderChars];
    const bool read = title && ReadText(title, now, kHeaderChars);
    if (!read || !now[0]) {
        Log("page: the game's list title at its accessory row couldn't be read (%s): a handback keeps the row's header",
            !title ? "no title widget" : !read ? "unreadable, or longer than the framework keeps" : "an empty text");
        return;
    }
    if (!g_title.held || g_title.window != window) Log("page: the game's own list title kept for a handback");
    g_title.window = window;
    memcpy(g_title.text, now, sizeof now);
    g_title.held = 1;
}

// At the handback: the game's own title for its list, as it wrote it. False when it was never seen on this window.
bool RestoreGameTitle(void* window)
{
    if (!g_title.held || g_title.window != window) return false;
    void* title = ReadPtr(window, L::kWindowListTitle);
    if (title && Game().set_text(title, g_title.text)) return true;
    Log("page: the game's own list title couldn't be put back (%s)", title ? "its SetText refused" : "no title widget");
    return false;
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
// The page's rows into the list. A full apply sets the count and has the list set every visible cell up again (the
// takeover, a new count); otherwise only the rows set_page_rows changed are set up again (RefreshItem), and the cells
// of the others keep their paint (rui2, finding 4: the full refresh cost 10-23 ms per slot-list draw).
void ApplyRows(void* box, bool full)
{
    if (!box) return;
    const GameOps& g = Game();
    LARGE_INTEGER t0, t1, t2, f;
    QueryPerformanceCounter(&t0);
    g_paint_ms = 0.0;
    g_paint_cells = 0;
    g_page.applying = 1;
    full = full || g_page.count_set != g_page.count || BoxCount(box) != g_page.count;
    int refreshed = -1;
    if (full) {
        if (BoxCount(box) == g_page.count || g.set_item_count(box, g_page.count)) g_page.count_set = g_page.count;
        g.refresh_items(box);
    } else {
        // the cells of unchanged rows stay as painted: they count as painted for these rows (the icon's colour hold)
        for (int i = 0; i < g_cell_count; ++i) {
            PageCell& rec = g_cells[i];
            if (rec.seq == g_page.seq - 1 && rec.index >= 0 && rec.index < g_page.count && rec.index < 64 &&
                !((g_rows_changed >> rec.index) & 1u))
                rec.seq = g_page.seq;
        }
        refreshed = 0;
        for (int32_t k = 0; k < g_page.count && k < 64; ++k)
            if ((g_rows_changed >> k) & 1u) { g.refresh_item(box, k); ++refreshed; }
    }
    QueryPerformanceCounter(&t1);
    const double list_paint = g_paint_ms;   // the select paints cells too (its setup calls): kept apart (rui3: -4.9 ms)
    if (g_page.count > 0) g.select_item(box, g_page.cursor, false);
    g_page.applying = 0;
    HighlightCursor();
    QueryPerformanceCounter(&t2);
    QueryPerformanceFrequency(&f);
    const double ms = double(t2.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    if (ms >= 4.0) {
        char how[48];
        if (refreshed < 0) snprintf(how, sizeof how, "all rows");
        else snprintf(how, sizeof how, "%d changed row(s)", refreshed);
        const double tick = 1000.0 / double(f.QuadPart);
        Log("page %u: rows set in %.1f ms (%d rows, %s: %d cell(s) painted in %.1f ms; the list's own %.1f ms; the select "
            "%.1f ms, %.1f ms of it painting)", g_page.handle, ms, g_page.count, how, g_paint_cells, g_paint_ms * tick,
            (double(t1.QuadPart - t0.QuadPart) - list_paint) * tick, double(t2.QuadPart - t1.QuadPart) * tick,
            (g_paint_ms - list_paint) * tick);
    }
}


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
    g_cells_kept = 0;               // the kept cells are this page's now
    ApplyInfoLayout(window);
    ApplyInfoTexts();
    ApplyHeader();
    const long seq = g_page.seq;
    g_page.count_set = -1;          // whatever the game set, the page's count goes in below
    if (!first) CheckMember(window);
    if (g_page.phase != PhaseLive) return;           // on_member closed the page
    if (g_page.seq == seq || g_page.count_set != g_page.count) ApplyRows(box, true);   // on_member set no rows: these
    Log("page %u: %s the item list (the game's count %d, the page's %d, cursor %d)", g_page.handle,
        first ? "took over" : "took back", g_page.game_count, g_page.count, g_page.cursor);
#ifdef RUI_DEV_PAGE_PROBES
    if (first) ProbeSockets(window);
#endif
    if (first && g_page.count > 0) CallSelect(g_page.cursor);
    ApplyInfoIcon();
#ifdef RUI_DEV_PAGE_PROBES
    ProbeFocus(window, "page, taken over");
#endif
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
    // The list going away (Back, or the window leaving it) fades out with the page's rows on it: their cells keep the
    // page's look, and each is put back just before the game sets it up for its own list (rui2, finding 3: put back
    // here, the game's item-list parts showed on the fading rows for 2 frames). A handback puts them back now.
    if (widgets && phase == PhaseLive && (how == CloseBack || how == CloseLeft) && g_cell_count > 0) g_cells_kept = 1;
    else RestoreAllCells(widgets);
    RestoreInfo(widgets);
    if (widgets && phase == PhaseLive) {
        // the handback leaves the game's own list showing: its own title; any other close comes back to the row
        if (how != CloseHandback) {
            RestoreHeader(r);
        } else if (RestoreGameTitle(window)) {
            Log("page %u: the list title back to the game's own", handle);
        } else {
            Log("page %u: the game's own list title wasn't seen: the row's header", handle);
            RestoreHeader(r);
        }
    }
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
    if (g_page.color_holds)
        Log("page %u: the game's animation darkened a full-colour icon %u time(s); each put back white in the same call",
            handle, g_page.color_holds);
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
        if (g_page.phase == PhaseClosed && window && g_info_recorded && g_info.window != window) RestoreInfo(false);
        if (g_page.phase == PhaseClosed && window && g_cell_count && g_cells_window != window) RestoreAllCells(false);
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
    // 1.3.0: the global comes from the key handler's first compare, so check once that it is Virtual_Back's FName
    static int checked = 0;   // 0: not yet, 1: it is, -1: it isn't (Back stays the game's)
    if (v && checked == 0) {
        char text[32] = "";
        const NamePool& pool = GameNamePool();
        if (pool.blocks && DecodeName(pool, uint32_t(v), uint32_t(v >> 32), text, sizeof text)) {
            checked = strcmp(text, "Virtual_Back") == 0 ? 1 : -1;
            Log("pages: the key handler's compare reads the FName \"%s\"%s", text,
                checked > 0 ? "" : ", not Virtual_Back: Back isn't swallowed for pages");
        }
    }
    return checked > 0 ? v : 0;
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

// Whether the object's class is the UFunction's class or derives from it (UStruct::SuperStruct): a call on another class
// would have its native code read the object as the wrong type.
bool IsA(void* object, void* fn)
{
    void* want = ReadPtr(fn, P::kFunctionOuter);
    void* cls = ReadPtr(object, P::kObjectClass);
    for (int depth = 0; cls && want && depth < 32; ++depth, cls = ReadPtr(cls, P::kStructSuper))
        if (cls == want) return true;
    return false;
}

// ---- PageCalls by name ----
// The class that declares each PageCall and its name, for when the game's own cache of the UFunction is empty (it is
// filled only where the game's C++ calls the function: turn 3 refused every PlayAnimation) or holds another one (turn
// 4: a cache held a ParmsSize 0x10 function, not the call's). A class's Children are its UFunctions.
const struct { const char* owner; const char* name; } kPageCallNames[kAllPageCalls] = {
    {"EndImageSet", "SetColorAndOpacity"}, {"UserWidget", "SetColorAndOpacity"}, {"UserWidget", "PlayAnimation"},
    {"EndUserWidget", "PlayAnimationEx"}};

bool ObjectNameIs(void* object, const char* name)
{
    const NamePool& pool = GameNamePool();
    uint64_t value = 0;
    char text[64];
    return pool.blocks && ReadU64(object, P::kObjectName, &value) &&
           DecodeName(pool, uint32_t(value), uint32_t(value >> 32), text, sizeof text) && strcmp(text, name) == 0;
}

void* FindPageFunction(void* object, int call, const char* why)
{
    if (g_page_fn[call]) return g_page_fn[call];
    const auto& want = kPageCallNames[call];
    void* cls = ReadPtr(object, P::kObjectClass);
    for (int depth = 0; cls && !ObjectNameIs(cls, want.owner); ++depth) cls = depth < 32 ? ReadPtr(cls, P::kStructSuper) : nullptr;
    void* fn = ReadPtr(cls, P::kStructChildren);
    for (int n = 0; fn && !ObjectNameIs(fn, want.name); ++n) fn = n < 1024 ? ReadPtr(fn, P::kFieldNext) : nullptr;
    if (fn) {
        g_page_fn[call] = fn;
        Log("page: %s::%s found by name (the game's cache of it %s)", want.owner, want.name, why);
    }
    return fn;
}

uint16_t ParmsSize(void* fn) { return *reinterpret_cast<const volatile uint16_t*>(static_cast<uint8_t*>(fn) + P::kFunctionParmsSize); }

// Whether a UFunction is this call's: its ParmsSize, and a class the object is (faults are the caller's to catch).
bool Fits(void* fn, void* object, uint16_t parms_size) { return ParmsSize(fn) == parms_size && IsA(object, fn); }

enum Refusal : int { Ran = 0, RefusedNoFunction, RefusedParms, RefusedClass, RefusedSlot, RefusedFault, FaultedInCall };

void NoteRefusal(int call, int why, uint16_t size, uint16_t want)
{
    const char* name = kPageCallNames[call].name;
    switch (why) {
    case RefusedNoFunction: snprintf(g_refusal, sizeof g_refusal, "%s: no UFunction (the cache is empty, none by name)", name); break;
    case RefusedParms: snprintf(g_refusal, sizeof g_refusal, "%s: its ParmsSize is 0x%x, the call's 0x%x", name, size, want); break;
    case RefusedClass: snprintf(g_refusal, sizeof g_refusal, "%s: the object isn't of its class", name); break;
    case RefusedSlot: snprintf(g_refusal, sizeof g_refusal, "%s: the object's ProcessEvent isn't the game's", name); break;
    case RefusedFault: snprintf(g_refusal, sizeof g_refusal, "%s: a fault reading the UFunction or the object", name); break;
    default: snprintf(g_refusal, sizeof g_refusal, "%s: the game's call faulted after it began (it may have run in part)", name); break;
    }
}

// A PageCall on `object` through its own ProcessEvent: the UFunction's ParmsSize and class are checked first. False when
// it didn't run, with the reason in g_refusal; a fault inside the game's own call is told apart from a check.
bool PageInvoke(void* object, int call, void* parms, uint16_t parms_size)
{
    g_refusal[0] = 0;
    const BuildInfo* b = CurrentBuild();
    if (!object || !b || !b->sites || call < 0 || call >= kAllPageCalls) {
        snprintf(g_refusal, sizeof g_refusal, "no object or no build");
        return false;
    }
    const BuildSites& s = *b->sites;
    auto* base = const_cast<uint8_t*>(ExeBase());
    const uint64_t process_event = reinterpret_cast<uint64_t>(base) + s.process_event_rva;
    void* fn = nullptr;
    uint16_t size = 0;
    int why = Ran;
    __try {
        fn = call < kPageCalls ? *reinterpret_cast<void* volatile*>(base + s.page_calls[call].cache_rva) : nullptr;
        if (!fn) fn = FindPageFunction(object, call, "is empty");
        else if (!Fits(fn, object, parms_size))
            if (void* named = FindPageFunction(object, call, "holds another")) fn = named;
        auto* const* vtable = *reinterpret_cast<void* const* const*>(object);
        if (!fn) why = RefusedNoFunction;
        else if ((size = ParmsSize(fn)) != parms_size) why = RefusedParms;
        else if (!IsA(object, fn)) why = RefusedClass;
        else if (reinterpret_cast<uint64_t>(vtable[s.process_event_slot]) != process_event) why = RefusedSlot;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        why = RefusedFault;
    }
    if (why == Ran) {
        __try {
            reinterpret_cast<void (*)(void*, void*, void*)>(process_event)(object, fn, parms);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            why = FaultedInCall;
        }
    }
    if (why != Ran) NoteRefusal(call, why, size, parms_size);
    return why == Ran;
}

// SetColorAndOpacity(FLinearColor) on an image set or a user widget.
bool RealSetColor(void* widget, int call, const float rgba[4])
{
    if (call != ColorImageSet && call != ColorUserWidget) return false;
    float parms[4] = {rgba[0], rgba[1], rgba[2], rgba[3]};
    ++g_own_color;
    const bool ok = PageInvoke(widget, call, parms, sizeof parms);
    --g_own_color;
    return ok;
}

// UUserWidget::SetColorAndOpacity's Func while the filter is in: the game's own setter first, unchanged (a property
// track's ProcessEvent or a Blueprint's bytecode alike), then a live page's full-colour icon white again. Off the game
// thread, and for the framework's own calls, only the game's setter.
using ExecFn = void (*)(void* context, void* stack, void* result);
void IconColorFilter(void* context, void* stack, void* result)
{
    if (auto original = reinterpret_cast<ExecFn>(g_color_original)) original(context, stack, result);
    if (g_own_color || g_page.phase != PhaseLive || GetCurrentThreadId() != g_game_thread) return;
    __try {
        HoldIconWhite(context);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Puts IconColorFilter into UUserWidget::SetColorAndOpacity's UFunction::Func: a pointer swap, as the hook layer's late
// install, kept for the life of the process (the filter does nothing while no page shows). The UFunction is the one the
// framework's own calls use, checked the same way on the icon.
bool RealHoldIconColor(void* icon)
{
    g_refusal[0] = 0;
    const BuildInfo* b = CurrentBuild();
    if (!icon || !b || !b->sites) {
        snprintf(g_refusal, sizeof g_refusal, "no icon or no build");
        return false;
    }
    auto* base = const_cast<uint8_t*>(ExeBase());
    __try {
        void* fn = *reinterpret_cast<void* volatile*>(base + b->sites->page_calls[ColorUserWidget].cache_rva);
        if (!fn || !Fits(fn, icon, 16)) fn = FindPageFunction(icon, ColorUserWidget, fn ? "holds another" : "is empty");
        if (!fn || !Fits(fn, icon, 16)) {
            snprintf(g_refusal, sizeof g_refusal, "SetColorAndOpacity: no UFunction of the icon's class with ParmsSize 0x10");
            return false;
        }
        auto* slot = reinterpret_cast<void* volatile*>(static_cast<uint8_t*>(fn) + kFuncOffset);
        void* func = *slot;
        if (func == reinterpret_cast<void*>(&IconColorFilter)) return true;
        if (!func) {
            snprintf(g_refusal, sizeof g_refusal, "SetColorAndOpacity: the UFunction has no native pointer");
            return false;
        }
        g_color_original = func;
        MemoryBarrier();
        if (InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(&IconColorFilter), func) != func) {
            g_color_original = nullptr;
            snprintf(g_refusal, sizeof g_refusal, "SetColorAndOpacity: its Func changed while it was swapped");
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        snprintf(g_refusal, sizeof g_refusal, "SetColorAndOpacity: a fault reading the UFunction");
        return false;
    }
}

// UUserWidget::PlayAnimation(InAnimation, StartAtTime 0, NumLoopsToPlay 1, PlayMode, PlaybackSpeed 1, bRestoreState
// false): returns its sequence player, not kept.
bool RealPlayAnimation(void* widget, void* animation, uint8_t mode)
{
    struct {
        void* animation;
        float start;
        int32_t loops;
        uint8_t mode, pad0[3];
        float speed;
        uint8_t restore, pad1[7];
        void* player;
    } parms{animation, 0.0f, 1, mode, {}, 1.0f, 0, {}, nullptr};
    static_assert(sizeof parms == 0x28, "PlayAnimation's parameters");
    return animation && PageInvoke(widget, PageCallPlayAnimation, &parms, sizeof parms);
}

// UEndUserWidget::PlayAnimationEx(InAnimation, StartAtTime 0, NumLoopsToPlay 1, PlayMode, PlaybackSpeed 1): the game's
// own animation player on its widgets, the one the cells' hover callbacks play BtnHover on.
bool RealPlayCellAnimation(void* widget, void* animation, uint8_t mode)
{
    struct {
        void* animation;
        float start;
        int32_t loops;
        uint8_t mode, pad0[3];
        float speed;
    } parms{animation, 0.0f, 1, mode, {}, 1.0f};
    static_assert(sizeof parms == 0x18, "PlayAnimationEx's parameters");
    return animation && PageInvoke(widget, PageCallPlayAnimationEx, &parms, sizeof parms);
}

// A Blueprint event (a UFunction of the object's class) through the object's own ProcessEvent, its parms zeroed: the
// socket's hover events take only the button that fired them, which their graph doesn't read.
bool RealCallEvent(void* object, void* fn)
{
    g_refusal[0] = 0;
    const BuildInfo* b = CurrentBuild();
    if (!object || !fn || !b || !b->sites) { snprintf(g_refusal, sizeof g_refusal, "no object, event or build"); return false; }
    const BuildSites& s = *b->sites;
    auto* base = const_cast<uint8_t*>(ExeBase());
    const uint64_t process_event = reinterpret_cast<uint64_t>(base) + s.process_event_rva;
    alignas(16) uint8_t parms[64] = {};
    const char* why = nullptr;
    __try {
        auto* const* vtable = *reinterpret_cast<void* const* const*>(object);
        if (ParmsSize(fn) > sizeof parms) why = "its parms are larger than expected";
        else if (!IsA(object, fn)) why = "the object isn't of its class";
        else if (reinterpret_cast<uint64_t>(vtable[s.process_event_slot]) != process_event) why = "the object's ProcessEvent isn't the game's";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        why = "a fault reading the event or the object";
    }
    if (!why) {
        __try {
            reinterpret_cast<void (*)(void*, void*, void*)>(process_event)(object, fn, parms);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            why = "the game's call faulted after it began";
        }
    }
    if (why) snprintf(g_refusal, sizeof g_refusal, "%s", why);
    return !why;
}

const PageOps kRealPageOps = {RealBackName, RealReplyHandled, RealMemberSelect, RealSetColor, RealPlayAnimation,
                              RealHoldIconColor, RealPlayCellAnimation, RealCallEvent};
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
        g_category_select = -1;
        if (slot == SlotCategorySelect && stack && !ReadPtr(stack, L::kFrameCode))
            ReadI32(ReadPtr(stack, L::kFrameLocals), 0, &g_category_select);
#ifdef RUI_DEV_PAGE_PROBES
        g_category_code = slot == SlotCategorySelect && stack && ReadPtr(stack, L::kFrameCode) ? 1 : 0;
#endif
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
            if (g_cell_count && context != g_cells_window) RestoreAllCells(false);   // another window's: gone
            if (widget)
                if (PageCell* rec = FindCell(widget)) {
                    RestoreCellRecord(*rec);
                    DropCell(rec);
                    if (g_cell_count == 0) g_cells_kept = 0;
                }
        }
#ifdef RUI_DEV_PAGE_PROBES
        if (slot == SlotIdListSetup && widget && g_page.phase == PhaseClosed) {
            if (original) reinterpret_cast<void (*)(void*, void*, void*)>(original)(context, stack, result);
            ProbeLog("probe cell: game list item %d (window state %u):", index, WindowState(context));
            if (index == 0) ProbeInfo(context, "game list");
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
            // the tint and the focus fill the game gives its own rows (the page draws neither yet: turn 1)
            void* icon = ReadPtr(widget, P::kCellIcon);
            float ic[4] = {-1, -1, -1, -1}, sc[4] = {-1, -1, -1, -1};
            int set = -1;
            int32_t set_index = 0;
            ReadColor(icon, P::kUserWidgetColor, ic);
            if (ShownImage(icon, &set, &set_index)) ReadColor(IconImage(icon, set), P::kImageSetColor, sc);
            ProbeLog("  icon (%.2f, %.2f, %.2f, %.2f), %s %d (%.2f, %.2f, %.2f, %.2f)", ic[0], ic[1], ic[2], ic[3],
                     set >= 0 ? kIconImageNames[set] : "no set", set_index, sc[0], sc[1], sc[2], sc[3]);
            return true;
        }
        if (slot == SlotIdListSelect && g_page.phase == PhaseClosed) {
            // the game's own select: what it does to its cells (the focus fill the page doesn't draw yet: turn 1, 2)
            if (original) reinterpret_cast<void (*)(void*, void*, void*)>(original)(context, stack, result);
            char when[48];
            snprintf(when, sizeof when, "game list, select %d", index);
            ProbeFocus(context, when);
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
        HighlightCursor();
#ifdef RUI_DEV_PAGE_PROBES
        for (int i = 0; i < g_cell_count; ++i) FocusExperiment(g_cells[i], g_cells[i].index == index);
#endif
        CallSelect(index);
        ApplyInfoIcon();
#ifdef RUI_DEV_PAGE_PROBES
        {
            char when[48];
            snprintf(when, sizeof when, "page, select %d", index);
            ProbeFocus(context, when);
        }
#endif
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
    if (slot != SlotCategorySelect) return;
    // the screen's select for a row (or the game's, in its rebuild) rewrote the list title
    if (g_page.phase == PhaseLive && context == g_page.window) ApplyHeader();
    // the game's own select of its accessory row wrote its own title: kept for a handback
    else if (g_page.phase == PhaseClosed && g_category_select == kGameAccessoryRow) KeepGameTitle(context);
    else if (g_page.phase == PhaseClosed && g_category_select < 0 && !g_logged_select) {
        g_logged_select = 1;
        Log("page: a category select's index wasn't read (the call came from script): its row isn't known there");
    }
#ifdef RUI_DEV_PAGE_PROBES
    ProbeTitle(context, "category select");
#endif
    g_category_select = -1;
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
        // the page's info from the list's first frame: the game's press shows its panel as its last item left it, and
        // the list's first select (the takeover) can come frames later (turn 3: the game's last item for 2 frames)
        ApplyInfoLayout(window);
        ApplyInfoTexts();
        return;
    }
    Log("page %u: the game's press didn't open its item list (window state %u)", g_page.handle, WindowState(window));
    ClosePageNow(r, CloseLeft, "the game didn't open its item list");
}

// The gear rows a refresh asked for while the item list showed (L16). The window's member select
// (OnMemberListSelectedIndexChanged), which the refresh ran at once, redraws the gear arc, the Materia panel and
// Attributes, but not the category rows' text (turn 6, arm 4: the rows kept the old names). The game's own member change
// then calls RefreshItems on Equip_CategoryList's box (ff7rebirth_.exe 1.005 Epic: 0x17f1e47 the member select,
// 0x17f1e64 RefreshItems), which sets every row up again: that is all that is left to do, so the member select doesn't
// run twice (it costs 17-27 ms; turn 7). It runs at the first tick on the way back (36, after the game's own category
// select in that tick), before the game fades the rows in; at 37 or 4 if the tick in 36 was missed. On 4 alone it came
// 5 frames after the old rows had faded in (turn 7). Never the category refresh (vtable slot 151): on the way back
// (35/36) it sent the window to the member list (turn 6, arm 1: the wedge).
static void RedrawOverviewIfDue(void* window)
{
    if (!g_overview_due) return;
    if (g_overview_due != window) {
        g_overview_due = nullptr;    // another window: its own build shows its gear
        return;
    }
    const uint8_t state = WindowState(window);
    if (state == 0 || state == 2) {
        g_overview_due = nullptr;    // closing, or the member list: A on a member builds the overview afresh
        return;
    }
    // the list still showing (34, 35), a page open or opening, or another state: wait
    const bool back = state == P::kStateListClosing || state == P::kStateListClosed || state == L::kWindowStateCategories;
    if (!back || g_page.phase != PhaseClosed) return;
    g_overview_due = nullptr;
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    void* box = ReadPtr(ReadPtr(window, L::kWindowCategoryList), L::kListBox);
    const bool rows = box && Game().refresh_items(box);
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    Log("refresh: the overview's gear rows set up again on the way back (%s, %.1f ms, window state %u)",
        rows ? "the category list's RefreshItems ran" : box ? "RefreshItems refused" : "no category list",
        double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart), state);
}

void PageTick(Registry*, void* window)
{
    if (!ScreenLayoutReady(window)) return;     // the layout isn't known: the window is the game's alone
    if (g_page.phase == PhaseLive ? window == g_page.window : g_cells_kept && window == g_cells_window) {
        RetintCells();
        HoldSocketsDark(window);
    }
    // kept cells go back once the window is on its member list or closing (nothing shows the item list there)
    if (g_cells_kept && g_page.phase == PhaseClosed && window == g_cells_window) {
        const uint8_t state = WindowState(window);
        if (state == 0 || state == 2) RestoreAllCells(true);
    }
    RedrawOverviewIfDue(window);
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
#ifdef RUI_DEV_PAGE_PROBES
    // the key as the window got it: the game's keyboard keys arrive under their pad names (turn 2: G as
    // Gamepad_FaceButton_Left); the key code says which device it came from
    char probe_name[96] = "?";
    KeyNameText(name, probe_name, sizeof probe_name);
    uint32_t key_code = 0, char_code = 0;
    ReadI32(event, P::kKeyCode, reinterpret_cast<int32_t*>(&key_code));
    ReadI32(event, P::kKeyCharacterCode, reinterpret_cast<int32_t*>(&char_code));
#endif
    if (ShouldSwallow(name, text, sizeof text)) {
        if (void* h = ops.reply_handled(reply)) {
#ifdef RUI_DEV_PAGE_PROBES
            ProbeLog("probe key %s (0x%llx, repeat %u, key code 0x%x, character 0x%x): swallowed", probe_name,
                     static_cast<unsigned long long>(name), unsigned(repeat), key_code, char_code);
#endif
            if (!repeat) CallKey(RuiKey{text, repeat});
            *out = h;
            return true;
        }
    }
    // Every other key is the game's. A member switch (LT/RT) shows after it.
#ifdef RUI_DEV_PAGE_PROBES
    const uint8_t state_before = WindowState(window);
    const int32_t member_before = WindowMember(window), count_before = BoxCount(EquipBox(window));
#endif
    *out = CallOriginalKey(original, window, reply, geometry, event);
#ifdef RUI_DEV_PAGE_PROBES
    ProbeLog("probe key %s (0x%llx, repeat %u, key code 0x%x, character 0x%x): the game's; state %u -> %u, member %d -> %d, "
             "list count %d -> %d", probe_name, static_cast<unsigned long long>(name), unsigned(repeat), key_code, char_code,
             state_before, WindowState(window), member_before, WindowMember(window), count_before, BoxCount(EquipBox(window)));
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
#ifdef RUI_DEV_PAGE_PROBES
    ReadFocusAnim();
#endif
    return RUI_OK;
}

RuiResult PageSetRows(Registry*, int32_t client, RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor)
{
    if (!Owns(client, page)) return RUI_E_ARGS;
    if (!OnGameThread()) return RUI_E_THREAD;
    if (count < 0 || (count > 0 && !rows)) return RUI_E_ARGS;
    if (count > kMaxPageRows) return RUI_E_FULL;
    uint64_t changed = count != g_page.count ? ~0ull : 0;
    for (int32_t i = 0; i < count; ++i) {
        PageRow next{};
        CopyWide(next.title, kTitleChars, rows[i].title);
        CopyWide(next.value, kValueChars, rows[i].value);
        CopyText(next.icon_name, kIconNameChars, rows[i].icon.name);
        next.icon_kind = rows[i].icon.kind;
        next.icon_index = rows[i].icon.index;
        next.flags = rows[i].flags;
        PageRow& dst = g_page.rows[i];
        if (wcscmp(dst.title, next.title) != 0 || wcscmp(dst.value, next.value) != 0 ||
            strcmp(dst.icon_name, next.icon_name) != 0 || dst.icon_kind != next.icon_kind ||
            dst.icon_index != next.icon_index || dst.flags != next.flags)
            changed |= 1ull << i;
        dst = next;
    }
    g_rows_changed = changed;
    g_page.count = count;
    g_page.cursor = count == 0 ? 0 : cursor < 0 ? 0 : cursor >= count ? count - 1 : cursor;
    ++g_page.seq;
    if (g_page.phase == PhaseLive) {
        ApplyRows(EquipBox(g_page.window), false);
        ApplyInfoIcon();          // the highlighted row's icon may have changed
    }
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
    // The page may be open: the window's own member select refreshes Attributes without rebuilding the item list
    // (Materia Loadouts turn 19). If it did rebuild it, the page takes the list back at its select, as after LT/RT. It
    // leaves the overview's category rows as they were while the list shows (L16): the category list's RefreshItems runs
    // at the window's first tick on the way back (PageTick).
    const bool ok = PageGame().member_select(window, member);
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    const double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    const bool list = ListShows(window);
    if (list) g_overview_due = window;
    Log("refresh: the window's member select (%d) %s, %.1f ms%s%s", member, ok ? "ran" : "could not be called", ms,
        g_page.phase == PhaseLive ? " (a page shows)" : "", list ? "; the gear rows on the way back" : "");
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
void PageIconColorSetForTesting(void* widget) { HoldIconWhite(widget); }

void PageResetForTesting()
{
    memset(&g_page, 0, sizeof g_page);
    memset(&g_press, 0, sizeof g_press);
    memset(g_cells, 0, sizeof g_cells);
    g_cell_count = 0;
    g_cells_window = nullptr;
    g_cells_kept = 0;
    g_rows_changed = ~0ull;
    memset(g_sockets, 0, sizeof g_sockets);
    g_socket_count = 0;
    g_socket_window = nullptr;
    g_socket_refused = 0;
    g_logged_socket = 0;
    g_logged_socket_glow = 0;
    g_logged_socket_button = 0;
    g_logged_socket_ring = 0;
    g_socket_place = SocketPlace{};
    g_logged_highlight = 0;
    memset(&g_info, 0, sizeof g_info);
    g_info_recorded = 0;
    memset(&g_title, 0, sizeof g_title);
    g_overview_due = nullptr;
    g_category_select = -1;
    g_own_color = 0;
    g_color_hook_tried = 0;
    g_bp_class = nullptr;
    g_bp_class_is = 0;
    g_game_thread = 0;
    g_logged_borrow = g_logged_pool = g_logged_handled = g_logged_select = g_logged_num = 0;
    memset(g_page_fn, 0, sizeof g_page_fn);
}

void* PageFindFunctionForTesting(void* object, int call)
{
    return call >= 0 && call < kAllPageCalls ? FindPageFunction(object, call, "is empty") : nullptr;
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

// Item_Cell_C's animations (kCellAnims order) and EquipInfo_C's mode animations (kInfoAnims order).
const char* const kAnimNames[P::kCellAnimCount] = {"BtnHover_Gray", "Gray", "Normal", "ChainAction", "Selected", "Magic",
                                                   "Sort", "BattleSetting", "BtnHover2", "Craft", "EquipItem", "BtnHover"};
const char* const kInfoAnimNames[P::kInfoAnimCount] = {"Craft", "ChocoboEquip", "Magic_Recover", "Magic", "Item", "Core",
                                                       "Status", "Materia", "Accessory", "Armor", "Weapon"};

bool NameOf(void* object, char* out, size_t out_size)
{
    const NamePool& pool = GameNamePool();
    uint64_t value = 0;
    out[0] = 0;
    return pool.blocks && ReadU64(object, P::kObjectName, &value) &&
           DecodeName(pool, uint32_t(value), uint32_t(value >> 32), out, out_size);
}

// The animation named `name` in the widget's class chain's Animations (UMG names each object <Name>_INST).
void* ClassAnim(void* widget, const char* name)
{
    char want[48], have[64];
    snprintf(want, sizeof want, "%s_INST", name);
    void* cls = ReadPtr(widget, P::kObjectClass);
    for (int depth = 0; cls && depth < 8; ++depth, cls = ReadPtr(cls, P::kStructSuper)) {
        void* data = ReadPtr(cls, P::kClassAnimations);
        int32_t num = 0;
        ReadI32(cls, P::kClassAnimations + 8, &num);
        for (int32_t i = 0; data && i < num && i < 64; ++i) {
            void* anim = ReadPtr(data, 8u * uint32_t(i));
            if (NameOf(anim, have, sizeof have) && _stricmp(have, want) == 0) return anim;
        }
    }
    return nullptr;
}

// A widget's animation by name: its own property (turn 4 read them all null), else its class's (ClassAnim).
void* NamedAnim(void* widget, uint32_t anims_at, const char* const* names, int count, const char* name)
{
    if (!name || !name[0]) return nullptr;
    for (int i = 0; i < count; ++i)
        if (_stricmp(names[i], name) == 0)
            if (void* anim = ReadPtr(widget, anims_at + 8u * uint32_t(i))) return anim;
    return ClassAnim(widget, name);
}

// The animations in one of a widget's sequence player arrays, by their objects' names.
void AnimList(void* widget, uint32_t array_at, char* out, size_t out_size)
{
    out[0] = 0;
    void* data = ReadPtr(widget, array_at);
    int32_t num = 0;
    ReadI32(widget, array_at + 8, &num);
    size_t n = 0;
    for (int32_t i = 0; data && i < num && i < 8 && n + 40 < out_size; ++i) {
        char name[40];
        if (!NameOf(ReadPtr(ReadPtr(data, 8u * uint32_t(i)), P::kPlayerAnimation), name, sizeof name)) snprintf(name, sizeof name, "?");
        n += size_t(snprintf(out + n, out_size - n, "%s%s", i ? " " : "", name));
    }
    if (!out[0]) snprintf(out, out_size, "-");
}

// The names of a widget's class's animations (the first few classes up its chain): what NamedAnim can find.
void ClassAnimNames(void* widget, char* out, size_t out_size)
{
    out[0] = 0;
    size_t n = 0;
    void* cls = ReadPtr(widget, P::kObjectClass);
    for (int depth = 0; cls && depth < 8; ++depth, cls = ReadPtr(cls, P::kStructSuper)) {
        void* data = ReadPtr(cls, P::kClassAnimations);
        int32_t num = 0;
        ReadI32(cls, P::kClassAnimations + 8, &num);
        for (int32_t i = 0; data && i < num && i < 32 && n + 48 < out_size; ++i) {
            char name[44];
            if (NameOf(ReadPtr(data, 8u * uint32_t(i)), name, sizeof name))
                n += size_t(snprintf(out + n, out_size - n, "%s%s", n ? " " : "", name));
        }
    }
    if (!out[0]) snprintf(out, out_size, "-");
}

bool ClassIs(void* object, const char* name)
{
    void* cls = ReadPtr(object, P::kObjectClass);
    for (int depth = 0; cls && depth < 32; ++depth, cls = ReadPtr(cls, P::kStructSuper))
        if (ObjectNameIs(cls, name)) return true;
    return false;
}

// An UEndTextBlock's own FString, as far as it fits.
void TextOf(void* text_block, wchar_t* out, size_t out_chars)
{
    out[0] = 0;
    const wchar_t* data = static_cast<const wchar_t*>(ReadPtr(text_block, L::kTextString));
    int32_t num = 0;
    if (!data || !ReadI32(text_block, L::kTextString + 8, &num) || num <= 0) return;
    __try {
        size_t k = 0;
        for (; k + 1 < out_chars && k < size_t(num) && data[k]; ++k) out[k] = data[k] == L'\n' ? L'|' : data[k];
        out[k] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

// Every widget under the info panel's root (its first few probes on a page and on the game's list): name, class,
// visibility, opacity and a text's text. Names the panel of the "Lv." row and its bar (turn 3), and what the game's own
// accessory info shows and hides.
void ProbeInfoTree(void* info, const char* when)
{
    static int page_trees = 0, game_trees = 0;
    int& trees = strcmp(when, "game list") == 0 ? game_trees : page_trees;
    if (++trees > 3) return;
    struct Item { void* w; int depth; } stack[128];
    int top = 0;
    if (void* root = InfoRoot(info)) stack[top++] = {root, 0};
    for (int lines = 0; top > 0 && lines < 120; ++lines) {
        const Item it = stack[--top];
        char name[64], cls[64];
        NameOf(it.w, name, sizeof name);
        NameOf(ReadPtr(it.w, P::kObjectClass), cls, sizeof cls);
        float op = -1.0f;
        ReadF32(it.w, P::kWidgetOpacity, &op);
        wchar_t text[48] = L"";
        if (ClassIs(it.w, "EndTextBlock")) TextOf(it.w, text, 48);
        ProbeLog("probe info tree (%s): %*s%s (%s) vis %u opacity %.2f%s%ls%s", when, 2 * it.depth, "", name, cls,
                 unsigned(Vis(it.w)), op, text[0] ? " \"" : "", text, text[0] ? "\"" : "");
        if (!ClassIs(it.w, "PanelWidget")) continue;
        void* slots = ReadPtr(it.w, L::kPanelSlots);
        int32_t num = 0;
        ReadI32(it.w, L::kPanelSlots + 8, &num);
        for (int32_t i = num - 1; slots && i >= 0 && top < 128; --i)    // reversed: they log in order
            if (void* child = ReadPtr(ReadPtr(slots, 8u * uint32_t(i)), L::kSlotContent)) stack[top++] = {child, it.depth + 1};
    }
}

// The list title's text at each category select, with the index the hook read (-1: none) and whether the call came
// from script: why the game's own title is or isn't kept for a handback (turn 3: never kept).
void ProbeTitle(void* window, const char* when)
{
    wchar_t text[48];
    TextOf(ReadPtr(window, L::kWindowListTitle), text, 48);
    ProbeLog("probe title (%s): index %d%s, window state %u, page phase %d: \"%ls\"", when, g_category_select,
             g_category_code ? " (from script)" : "", WindowState(window), g_page.phase, text);
}

// RebirthUI.infoanim beside the exe: one of the info panel's mode animations (kInfoAnimNames), played once per page
// open where the page lays out its info. A try of whether the game's own accessory mode hides the "Lv." row and bar.
void InfoExperiment(void* info)
{
    if (!g_info_anim[0] || g_info_anim_played) return;
    g_info_anim_played = 1;
    void* anim = NamedAnim(info, P::kInfoAnims, kInfoAnimNames, P::kInfoAnimCount, g_info_anim);
    const bool ok = anim && PageGame().play_animation(info, anim, 0);
    ProbeLog("probe info: mode animation %s %s%s%s", g_info_anim, ok ? "played" : "not played", ok ? "" : ": ",
             ok ? "" : anim ? g_refusal : "no such animation");
}

// The info panel's own parts (EquipInfo_C after UEndEquipInfo; header dump): which show, and where, on the game's
// accessory info and on a page. The page leaves a materia "Lv." row and an empty bar showing (turn 1): these lines name
// the parts to hide.
void ProbeInfo(void* window, const char* when)
{
    static const struct { uint32_t offset; const char* name; } kBpParts[] = {
        {0x498, "Base_Black"}, {0x4A0, "Bg"}, {0x4A8, "Bg_1"}, {0x4B0, "Bg_2"}, {0x4B8, "Bg_3"}, {0x4C0, "Bg_4"},
        {0x4C8, "Bg_6"}, {0x4D0, "Bg_7"}, {0x4D8, "Bg_8"}, {0x4E0, "Bg_9"}, {0x4E8, "Bg_10"}, {0x4F0, "Bg_11"},
        {0x4F8, "EndImage"}, {0x500, "EndImage_1"}, {0x508, "EndImage_2"}, {0x510, "EndImage_107"},
        {0x518, "EndImage_170"}, {0x520, "Gradation2_1"}, {0x528, "Img_Slash_03"}, {0x530, "Line_Info"},
        {0x538, "ListPoint"}, {0x540, "ListPoint_1"}, {0x548, "ListPoint_2"}, {0x550, "ListPoint_3"},
        {0x558, "ListPoint_4"}, {0x560, "ListPoint_5"}, {0x570, "Txt_CraftItemLv_Title"},
        {0x578, "Txt_InformationSkill"}, {0x580, "Txt_Lv_Title"}, {0x3C8, "Pnl_StatusCell"}, {0x3D0, "Icon_Item"},
        {0x3E8, "EquipStatus"}, {0x3F8, "Materia_Level"}, {0x400, "Materia_Ap"}, {0x418, "Txt_EquipInfo"},
    };
    void* info = ReadPtr(window, P::kWindowEquipInfo);
    int32_t size = 0;
    ReadI32(ReadPtr(info, P::kObjectClass), P::kStructSize, &size);
    ProbeLog("probe info (%s): EquipInfo %p, class size 0x%x (EquipInfo_C: 0x588)", when, info, unsigned(size));
    if (size != int32_t(P::kInfoBpSize)) return;
    char active[200], stopped[200];
    AnimList(info, P::kActivePlayers, active, sizeof active);
    AnimList(info, P::kStoppedPlayers, stopped, sizeof stopped);
    char rows[256] = "";
    for (int i = 0, n = 0; g_info_recorded && i < g_info.row_count && n + 48 < int(sizeof rows); ++i) {
        char name[40];
        NameOf(g_info.rows[i], name, sizeof name);
        n += snprintf(rows + n, sizeof rows - size_t(n), " %s %u", name, unsigned(Vis(g_info.rows[i])));
    }
    ProbeLog("probe info (%s): mode animations running %s; stopped %s; rows beside the text (name, vis):%s", when,
             active, stopped, !g_info_recorded ? " not recorded" : rows[0] ? rows : " none");
    char names[600];
    ClassAnimNames(info, names, sizeof names);
    ProbeLog("probe info (%s): class animations %s", when, names);
    ProbeInfoTree(info, when);
    for (const auto& part : kBpParts) {
        void* w = ReadPtr(info, part.offset);
        float o[4] = {-1, -1, -1, -1};
        ReadColor(ReadPtr(w, L::kWidgetSlot), L::kSlotLayout, o);     // the canvas slot's offsets (L, T, R, B)
        float op = -1.0f;
        ReadF32(w, P::kWidgetOpacity, &op);
        ProbeLog("probe info (%s):   %s vis %u opacity %.2f offsets (%.1f, %.1f, %.1f, %.1f)", when, part.name,
                 unsigned(Vis(w)), op, o[0], o[1], o[2], o[3]);
    }
}

// The list's cells after a select: what shows on each (visibility, opacity) and which animations run or ran. The game's
// own select draws a blue focus bar on its row and the page's doesn't (turns 1, 2): comparing the two names the part
// and the animation.
void ProbeFocus(void* window, const char* when)
{
    static const struct { uint32_t offset; const char* name; } kFill[] = {
        {0x548, "Base2"}, {0x550, "Base2_1"}, {0x558, "Base_Btn"}, {0x560, "Base_Hover"}, {0x568, "Base_Selected"},
        {0x570, "EndImage"}, {0x578, "EndImage_74"}, {0x580, "Frame1"}, {0x588, "Frame1_1"}, {0x5B0, "Line1"},
        {0x5B8, "Line2"}, {0x5C8, "MainMenu_Btn"},
    };
    void* box = EquipBox(window);
    for (int32_t c = 0; box && c < 10; ++c) {
        void* cell = Game().child_at(box, c);
        if (!cell) break;
        if (!CellHasBpParts(cell)) { ProbeLog("probe focus (%s) child %d: not Item_Cell_C", when, c); continue; }
        char parts[400];
        size_t n = 0;
        for (const auto& f : kFill) {
            void* w = ReadPtr(cell, f.offset);
            float op = -1.0f;
            ReadF32(w, P::kWidgetOpacity, &op);
            n += size_t(snprintf(parts + n, sizeof parts - n, " %s %u/%.2f", f.name, unsigned(Vis(w)), op));
            if (n >= sizeof parts) break;
        }
        float op = -1.0f;
        ReadF32(cell, P::kWidgetOpacity, &op);
        const PageCell* rec = FindCell(cell);
        ProbeLog("probe focus (%s) child %d %p (page row %d) opacity %.2f:%s", when, c, cell, rec ? rec->index : -1, op, parts);
        char active[200], stopped[200];
        AnimList(cell, P::kActivePlayers, active, sizeof active);
        AnimList(cell, P::kStoppedPlayers, stopped, sizeof stopped);
        ProbeLog("probe focus (%s) child %d animations: running %s; stopped %s", when, c, active, stopped);
        if (c == 0) {
            char names[600];
            ClassAnimNames(cell, names, sizeof names);
            ProbeLog("probe focus (%s) cell class animations: %s", when, names);
        }
        // the icon's colours (turn 3: a page row's materia icon turned black once the highlight left it)
        void* icon = ReadPtr(cell, P::kCellIcon);
        float ic[4] = {-1, -1, -1, -1}, sc[4] = {-1, -1, -1, -1};
        int set = -1;
        int32_t set_index = 0;
        ReadColor(icon, P::kUserWidgetColor, ic);
        if (ShownImage(icon, &set, &set_index)) ReadColor(IconImage(icon, set), P::kImageSetColor, sc);
        ProbeLog("probe focus (%s) child %d icon (%.2f, %.2f, %.2f, %.2f), %s %d (%.2f, %.2f, %.2f, %.2f)", when, c, ic[0],
                 ic[1], ic[2], ic[3], set >= 0 ? kIconImageNames[set] : "no set", set_index, sc[0], sc[1], sc[2], sc[3]);
    }
}

// A small file beside the exe (the dev probe's experiments), or an empty text.
void ReadBesideExe(const wchar_t* file, char* text, size_t text_size)
{
    memset(text, 0, text_size);
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!len || len >= MAX_PATH || !slash || size_t(slash - path) + wcslen(file) + 2 >= MAX_PATH) return;
    wcscpy_s(slash + 1, MAX_PATH - size_t(slash + 1 - path), file);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"rb") != 0 || !f) return;
    fread(text, 1, text_size - 1, f);
    fclose(f);
}

// RebirthUI.focusanim, read at each open: "<focus animation>[,<unfocus animation>]" (names as in kAnimNames). A try in
// the game of which of the cell's own animations draws the game's focus bar on a page's row. RebirthUI.infoanim: one
// mode animation for InfoExperiment.
void ReadFocusAnim()
{
    memset(g_focus_anim, 0, sizeof g_focus_anim);
    char info[32];
    ReadBesideExe(L"RebirthUI.infoanim", info, sizeof info);
    memset(g_info_anim, 0, sizeof g_info_anim);
    for (size_t k = 0; info[k] > ' ' && k < sizeof g_info_anim - 1; ++k) g_info_anim[k] = info[k];
    g_info_anim_played = 0;
    if (g_info_anim[0]) Log("probe info: the info experiment plays \"%s\" where the page lays out its info", g_info_anim);
    char text[64];
    ReadBesideExe(L"RebirthUI.focusanim", text, sizeof text);
    if (!text[0]) return;
    char* comma = strchr(text, ',');
    if (comma) *comma = 0;
    for (int i = 0; i < 2; ++i) {
        const char* src = i == 0 ? text : (comma ? comma + 1 : "");
        size_t k = 0;
        for (; src[k] && k < sizeof g_focus_anim[i] - 1 && src[k] > ' '; ++k) g_focus_anim[i][k] = src[k];
    }
    Log("probe focus: the focus experiment plays \"%s\" on the highlighted row and %s%s%s on the others", g_focus_anim[0],
        g_focus_anim[1][0] ? "\"" : "it in reverse", g_focus_anim[1], g_focus_anim[1][0] ? "\"" : "");
}

void FocusExperiment(PageCell& rec, bool focused)
{
    if (!g_focus_anim[0][0] || !rec.bp || rec.focused == uint8_t(focused ? 1 : 0)) return;
    rec.focused = focused ? 1 : 0;
    const bool own_unfocus = !focused && g_focus_anim[1][0];
    void* anim = NamedAnim(rec.cell, P::kCellAnims, kAnimNames, P::kCellAnimCount, own_unfocus ? g_focus_anim[1] : g_focus_anim[0]);
    const uint8_t mode = focused || own_unfocus ? 0 : 1;       // EUMGSequencePlayMode: Forward 0, Reverse 1
    const bool ok = PageGame().play_animation(rec.cell, anim, mode);
    ProbeLog("probe focus: row %d %s: %s %s%s%s%s", rec.index, focused ? "highlighted" : "left",
             own_unfocus ? g_focus_anim[1] : g_focus_anim[0], mode ? "reversed" : "played", ok ? "" : " (refused: ",
             ok ? "" : anim ? g_refusal : "no such animation", ok ? "" : ")");
}

// An object's name, or "-" (none, or the name pool isn't found).
const char* ObjectNameText(void* object, char* out, size_t out_size)
{
    const NamePool& pool = GameNamePool();
    uint64_t value = 0;
    if (!object || !pool.blocks || !ReadU64(object, P::kObjectName, &value) ||
        !DecodeName(pool, uint32_t(value), uint32_t(value >> 32), out, out_size))
        snprintf(out, out_size, "-");
    return out;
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
            void* icon = ReadPtr(cell, 0x3D8);                // UEndMateriaListCellNew::Icon_Item
            int set = -1;
            int32_t index = -1;
            ShownImage(icon, &set, &index);
            ProbeLog("probe materia panel: list %d socket %d shows %s %d", l + 1, c, set >= 0 ? kIconImageNames[set] : "nothing",
                     index);
            // what an empty socket draws ("materia.empty_socket", Materia Loadouts): the icon's own visibility and colour,
            // the shown image's texture, and the cell's other parts (Base, Line, Light, LightBase, LightLine) with theirs
            char tex[64], name[64];
            float rgba[4] = {-1, -1, -1, -1};
            ReadColor(icon, P::kUserWidgetColor, rgba);
            int32_t images = -1;
            void* image = set >= 0 ? IconImage(icon, set) : nullptr;
            void* array = ReadPtr(image, P::kImageSetImages);
            ReadI32(image, P::kImageSetImages + 8, &images);
            void* res = index >= 0 && index < images ? ReadPtr(array, 0xB0u * uint32_t(index) + 0x48u) : nullptr;  // FEndMenuImage::Brush.ResourceObject
            ProbeLog("probe socket %d/%d: Icon_Item vis %u colour (%.2f, %.2f, %.2f, %.2f); %d images; texture %s", l + 1, c,
                     unsigned(Vis(icon)), rgba[0], rgba[1], rgba[2], rgba[3], images, ObjectNameText(res, tex, sizeof tex));
            const struct { uint32_t offset; const char* part; bool image; } parts[5] = {
                {0x3C8, "Base", false}, {0x3D0, "Line", true}, {0x3E0, "Light", false}, {0x3E8, "LightBase", true},
                {0x3F0, "LightLine", true}};
            for (const auto& part : parts) {
                void* w = ReadPtr(cell, part.offset);
                float c4[4] = {-1, -1, -1, -1};
                if (part.image) ReadColor(w, 0x1A0, c4);          // UEndImage::ColorAndOpacity
                ProbeLog("probe socket %d/%d: %s %s vis %u%s%s colour (%.2f, %.2f, %.2f, %.2f)", l + 1, c, part.part,
                         ObjectNameText(w, name, sizeof name), unsigned(Vis(w)), part.image ? " texture " : "",
                         part.image ? ObjectNameText(ReadPtr(w, 0x150), tex, sizeof tex) : "",   // Brush.ResourceObject
                         c4[0], c4[1], c4[2], c4[3]);
            }
        }
    }
}

}  // namespace
#endif

}  // namespace rui
