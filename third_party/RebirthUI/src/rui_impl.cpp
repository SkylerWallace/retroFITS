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

const char* Status(Registry* r)
{
    return r->status[0] ? r->status : "ok";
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
    memset(&row, 0, sizeof row);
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

// Pages, prompts and stats come in the next milestones.
RuiResult NotYet3(Registry*, int32_t, RuiRow, const RuiPrompt*, int32_t) { return RUI_E_STATE; }
RuiResult OpenPage(Registry*, int32_t, RuiRow, uint32_t, const RuiPageCallbacks*, RuiPage*) { return RUI_E_STATE; }
RuiResult SetPageRows(Registry*, int32_t, RuiPage, const RuiPageRow*, int32_t, int32_t) { return RUI_E_STATE; }
RuiResult SetPageInfo(Registry*, int32_t, RuiPage, const wchar_t*, const wchar_t*) { return RUI_E_STATE; }
RuiResult SetPageHeader(Registry*, int32_t, RuiPage, const wchar_t*) { return RUI_E_STATE; }
RuiResult SetPagePrompts(Registry*, int32_t, RuiPage, const RuiPrompt*, int32_t) { return RUI_E_STATE; }
RuiResult SwallowKeys(Registry*, int32_t, RuiPage, const char* const*, int32_t) { return RUI_E_STATE; }
RuiResult ClosePage(Registry*, int32_t, RuiPage) { return RUI_E_STATE; }
RuiResult RefreshOverview(Registry* r, int32_t) { ScreenRowsChanged(r); return RUI_OK; }
RuiResult RefreshStats(Registry*, int32_t, int32_t) { return RUI_E_STATE; }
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
};

}  // namespace rui
