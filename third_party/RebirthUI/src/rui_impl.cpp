// This copy's implementation: what runs when this copy is the elected one. Rows and clients live in the registry (so a
// hand-over before first use loses nothing); per-screen state lives in Registry::impl_state.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"
#include "rui_rows.h"
#include "rui_screen.h"
#include "rui_page.h"      // pages: the page entries (rui_page.cpp)

namespace rui {
namespace {

bool OwnsRow(Registry* r, int32_t client, RuiRow handle, int* slot_out)
{
    const int slot = HandleSlot(handle);
    if (slot < 0 || slot >= kMaxRows) return false;
    const RowRecord& row = r->rows[slot];
    if (!row.used || row.handle != handle || row.client != client) return false;
    *slot_out = slot;
    return true;
}

// When the reflected layout couldn't be completed from the first window (rui_layout.h), the screen leaves the window
// alone: the status says why.
const char* Status(Registry* r)
{
    const char* base = r->status[0] ? r->status : "ok";
    if (!LayoutFailed()) return base;
    thread_local char text[sizeof r->status + 704];
    snprintf(text, sizeof text, "%s; %s", base, LayoutStatus());
    return text;
}

const char* Build(Registry*) { return CurrentBuildName(); }

RuiResult RegisterRow(Registry* r, int32_t client, const RuiRowSpec* spec, RuiRow* out)
{
    if (!spec || spec->size < offsetof(RuiRowSpec, cb) || !spec->id || !spec->id[0] || !out) return RUI_E_ARGS;
    if (strlen(spec->id) >= sizeof(RowRecord::id)) return RUI_E_ARGS;
    LockRegistry(r);
    int free_slot = -1;
    for (int i = 0; i < kMaxRows; ++i) {
        if (r->rows[i].used && strcmp(r->rows[i].id, spec->id) == 0) { UnlockRegistry(r); return RUI_E_DUPLICATE; }
        if (!r->rows[i].used && free_slot < 0) free_slot = i;
    }
    if (free_slot < 0) { UnlockRegistry(r); return RUI_E_FULL; }
    RowRecord& row = r->rows[free_slot];
    ChainRecord* chain = row.chain;     // the slot's block outlives its rows: the new row starts without entries
    memset(&row, 0, sizeof row);
    if (chain) {
        memset(chain->members, 0, sizeof chain->members);
        InterlockedIncrement(&chain->seq);
        row.chain = chain;
    }
    row.client = client;
    row.order = spec->order;
    row.enabled_mask = 0xffffffffu;
    row.icon_kind = spec->icon.kind;
    row.icon_index = spec->icon.index;
    CopyText(row.icon_name, sizeof row.icon_name, spec->icon.name);
    CopyText(row.id, sizeof row.id, spec->id);
    CopyWide(row.header, 48, spec->header);
    for (int k = 0; spec->keys && k < spec->key_count && k < kMaxRowKeys; ++k) {
        CopyText(row.keys[k], sizeof row.keys[k], spec->keys[k]);
        row.key_count = k + 1;
    }
    if (spec->size >= offsetof(RuiRowSpec, cb) + sizeof(RuiRowCallbacks)) {
        const RuiRowCallbacks& cb = spec->cb;
        row.cb.user = cb.user;
        if (cb.size > offsetof(RuiRowCallbacks, on_refresh)) row.cb.on_refresh = reinterpret_cast<void*>(cb.on_refresh);
        if (cb.size > offsetof(RuiRowCallbacks, on_focus)) row.cb.on_focus = reinterpret_cast<void*>(cb.on_focus);
        if (cb.size > offsetof(RuiRowCallbacks, on_press)) row.cb.on_press = reinterpret_cast<void*>(cb.on_press);
        if (cb.size > offsetof(RuiRowCallbacks, on_key)) row.cb.on_key = reinterpret_cast<void*>(cb.on_key);
        if (cb.size > offsetof(RuiRowCallbacks, on_setup_cell)) row.on_setup_cell = reinterpret_cast<void*>(cb.on_setup_cell);
    }
    row.spec_flags = spec->flags;
    const uint32_t generation = uint32_t(InterlockedIncrement(&r->row_generation)) & 0xffffff;
    row.handle = MakeHandle(generation, free_slot);
    *out = row.handle;
    MemoryBarrier();
    row.used = 1;
    UnlockRegistry(r);
    ScreenRowsChanged(r);
    Log("row %s registered by client %d (order %d)", row.id, client, row.order);
    return RUI_OK;
}

RuiResult UnregisterRow(Registry* r, int32_t client, RuiRow handle)
{
    LockRegistry(r);
    int slot = -1;
    if (!OwnsRow(r, client, handle, &slot)) { UnlockRegistry(r); return RUI_E_ARGS; }
    r->rows[slot].used = 0;
    UnlockRegistry(r);
    ScreenRowsChanged(r);
    return RUI_OK;
}

RuiResult SetRowValue(Registry* r, int32_t client, RuiRow handle, int32_t member, const wchar_t* text)
{
    if (member < 0 || member >= kMaxMembers) return RUI_E_ARGS;
    LockRegistry(r);
    int slot = -1;
    if (!OwnsRow(r, client, handle, &slot)) { UnlockRegistry(r); return RUI_E_ARGS; }
    CopyWide(r->rows[slot].value[member], 64, text);
    InterlockedIncrement(&r->rows[slot].value_seq);
    UnlockRegistry(r);
    ScreenRowValueChanged(r, slot);
    return RUI_OK;
}

RuiResult SetRowEnabled(Registry* r, int32_t client, RuiRow handle, int32_t member, uint8_t enabled)
{
    if (member < 0 || member >= kMaxMembers) return RUI_E_ARGS;
    LockRegistry(r);
    int slot = -1;
    if (!OwnsRow(r, client, handle, &slot)) { UnlockRegistry(r); return RUI_E_ARGS; }
    if (enabled) r->rows[slot].enabled_mask |= 1u << member;
    else r->rows[slot].enabled_mask &= ~(1u << member);
    InterlockedIncrement(&r->rows[slot].value_seq);
    UnlockRegistry(r);
    ScreenRowValueChanged(r, slot);
    return RUI_OK;
}

// The slot's chain block, made on first use. Called with the registry lock held.
ChainRecord* ChainBlock(RowRecord& row)
{
    if (row.chain) return row.chain;
    auto* chain = static_cast<ChainRecord*>(VirtualAlloc(nullptr, sizeof(ChainRecord), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!chain) return nullptr;
    chain->magic = kChainMagic;         // VirtualAlloc memory is zeroed
    chain->size = sizeof(ChainRecord);
    MemoryBarrier();
    row.chain = chain;
    return chain;
}

bool CopyChainIcon(ChainIcon* out, const RuiIcon& icon)
{
    memset(out, 0, sizeof *out);
    if (icon.kind == RUI_ICON_NONE) return true;
    if (icon.kind != RUI_ICON_IMAGE_SET || !icon.name || strlen(icon.name) >= sizeof out->name) return false;
    out->kind = icon.kind;
    out->index = icon.index;
    CopyText(out->name, sizeof out->name, icon.name);
    return true;
}

// The entry as the chain stores it, or false for one it can't show.
bool MakeChainMember(const RuiChainEntry& e, ChainMemberRecord* out)
{
    memset(out, 0, sizeof *out);
    if (e.size < offsetof(RuiChainEntry, sockets) + sizeof e.sockets) return false;
    if (e.icon.kind != RUI_ICON_IMAGE_SET || !CopyChainIcon(&out->icon, e.icon)) return false;
    if (e.socket_count < 0 || e.socket_count > kMaxSockets || !e.text || wcslen(e.text) >= 64) return false;
    for (int k = 0; e.sockets && k < e.socket_count; ++k)
        if (!CopyChainIcon(&out->sockets[k], e.sockets[k])) return false;
    CopyWide(out->text, 64, e.text);
    out->socket_count = e.socket_count;
    out->linked = e.linked & ((1u << (kMaxSockets / 2)) - 1);
    out->used = 1;
    return true;
}

RuiResult SetChainEntry(Registry* r, int32_t client, RuiRow handle, int32_t member, const RuiChainEntry* entry)
{
    if (member != RUI_ALL_MEMBERS && (member < 0 || member >= kMaxMembers)) return RUI_E_ARGS;
    ChainMemberRecord rec{};
    if (entry && !MakeChainMember(*entry, &rec)) return RUI_E_ARGS;
    LockRegistry(r);
    int slot = -1;
    if (!OwnsRow(r, client, handle, &slot)) { UnlockRegistry(r); return RUI_E_ARGS; }
    ChainRecord* chain = ChainBlock(r->rows[slot]);
    if (!chain) { UnlockRegistry(r); return RUI_E_FULL; }
    for (int m = 0; m < kMaxMembers; ++m)
        if (member == RUI_ALL_MEMBERS || member == m) chain->members[m] = rec;
    InterlockedIncrement(&chain->seq);
    UnlockRegistry(r);
    return RUI_OK;
}

// Row prompts come in a later milestone.
RuiResult NotYet3(Registry*, int32_t, RuiRow, const RuiPrompt*, int32_t) { return RUI_E_STATE; }

// ---- pages: rui_page.cpp ----
RuiResult OpenPage(Registry* r, int32_t client, RuiRow row, uint32_t flags, const RuiPageCallbacks* cb, RuiPage* out)
{
    return PageOpen(r, client, row, flags, cb, out);
}
RuiResult SetPageRows(Registry* r, int32_t client, RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor)
{
    return PageSetRows(r, client, page, rows, count, cursor);
}
RuiResult SetPageInfo(Registry* r, int32_t client, RuiPage page, const wchar_t* title, const wchar_t* text)
{
    return PageSetInfo(r, client, page, title, text);
}
RuiResult SetPageHeader(Registry* r, int32_t client, RuiPage page, const wchar_t* text)
{
    return PageSetHeader(r, client, page, text);
}
RuiResult SetPagePrompts(Registry* r, int32_t client, RuiPage page, const RuiPrompt* prompts, int32_t count)
{
    return PageSetPrompts(r, client, page, prompts, count);
}
RuiResult SwallowKeys(Registry* r, int32_t client, RuiPage page, const char* const* keys, int32_t count)
{
    return PageSwallowKeys(r, client, page, keys, count);
}
RuiResult ClosePage(Registry* r, int32_t client, RuiPage page) { return PageClose(r, client, page); }
// The rows show at the game's next build as before; on the game thread with the window up, the window's member select
// also redraws the overview (and Attributes) now. Off the game thread, or without the window, it stays RUI_OK.
RuiResult RefreshOverview(Registry* r, int32_t)
{
    ScreenRowsChanged(r);
    const RuiResult res = PageRefreshMember(r, -1);
    return res == RUI_E_THREAD || res == RUI_E_STATE ? RUI_OK : res;
}
RuiResult RefreshStats(Registry* r, int32_t, int32_t member)
{
    if (member < 0) return RUI_E_ARGS;
    return PageRefreshMember(r, member);
}
// ---- end pages ----
void* Window(Registry* r) { return ScreenWindow(r); }

RuiResult FocusRow(Registry* r, int32_t client, RuiRow handle)
{
    LockRegistry(r);
    int slot = -1;
    const bool owns = OwnsRow(r, client, handle, &slot);
    UnlockRegistry(r);
    if (!owns) return RUI_E_ARGS;
    return ScreenFocusRow(r, handle) ? RUI_OK : RUI_E_STATE;
}

void Disconnect(Registry* r, int32_t client)
{
    PageDisconnect(r, client);     // pages: the client's page closes first
    LockRegistry(r);
    for (auto& row : r->rows)
        if (row.used && row.client == client) row.used = 0;
    UnlockRegistry(r);
    ScreenRowsChanged(r);
}

bool InstallHooks(Registry* r) { return InstallHookLayer(r); }

void OnExec(Registry* r, int32_t slot, void* context, void* stack, void* result, void* original)
{
#ifdef RUI_TESTING
    InterlockedIncrement(&g_test_exec_hits);
#endif
    ScreenExec(r, slot, context, stack, result, original);
}

void* OnKeyDown(Registry* r, int32_t slot, void* window, void* reply, const void* geometry, const void* event, void* original)
{
    return ScreenKeyDown(r, slot, window, reply, geometry, event, original);
}

void OnCategoryRefresh(Registry* r, int32_t slot, void* window, void* original)
{
    ScreenCategoryRefresh(r, slot, window, original);
}

void OnTick(Registry* r, int32_t slot, void* window, const void* geometry, float delta, void* original)
{
    ScreenTick(r, slot, window, geometry, delta, original);
    PageTick(r, window);     // pages: the page cells' icons in colour again
}

void Adopt(Registry* r)
{
#ifdef RUI_TESTING
    InterlockedIncrement(&g_test_adopts);
#endif
    memset(r->impl_state, 0, sizeof r->impl_state);
    ScreenAdopt(r);
}

}  // namespace

const Impl kImpl = {
    sizeof(Impl), kLibraryVersion,
    Status, Build, RegisterRow, UnregisterRow, SetRowValue, SetRowEnabled, NotYet3,
    OpenPage, SetPageRows, SetPageInfo, SetPageHeader, SetPagePrompts, SwallowKeys, ClosePage,
    RefreshOverview, RefreshStats, Window, Disconnect,
    InstallHooks, OnExec, OnKeyDown, Adopt, OnCategoryRefresh,
    FocusRow,
    SetChainEntry,
    OnTick,
};

}  // namespace rui
