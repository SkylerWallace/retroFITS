// rui_connect: joining the process registry and the election, and the client-facing API that forwards every call to
// the active implementation (whichever copy that is, now or after a hand-over).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"

namespace rui {
namespace {

Registry* g_registry = nullptr;
HANDLE g_mapping = nullptr;
RegistryAnchor* g_anchor = nullptr;
int32_t g_candidate = -1;
int32_t g_client = -1;
char g_last_error[192] = "";
char g_version_text[160] = "";
char g_library_version[32] = "";

void SetError(const char* text)
{
    CopyText(g_last_error, sizeof g_last_error, text);
}

// Named objects are per process ("Local\", with the pid) and per ABI major ("RebirthUI1").
void ObjectName(wchar_t* out, size_t count, const wchar_t* kind)
{
    swprintf(out, count, L"Local\\RebirthUI%u.%s.%lu", unsigned(RUI_ABI_MAJOR), kind, GetCurrentProcessId());
}

HMODULE ThisModule()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ThisModule), &module);
    return module;
}

// Keeps this copy's code loaded for the life of the process: the registry holds pointers into it (its forwarders,
// its implementation table, its clients' callbacks).
void PinThisModule()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&ThisModule), &module);
}

// Opens or creates the anchor and the registry. Called with the named mutex held.
Registry* OpenRegistry()
{
    if (g_registry) return g_registry;
    wchar_t name[96];
    ObjectName(name, 96, L"Registry");
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, name);
    if (!mapping) { SetError("could not open the registry mapping"); return nullptr; }
    const bool created = GetLastError() != ERROR_ALREADY_EXISTS;
    auto* anchor = static_cast<RegistryAnchor*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RegistryAnchor)));
    if (!anchor) { CloseHandle(mapping); SetError("could not map the registry"); return nullptr; }
    if (created || anchor->magic == 0) {
        auto* r = static_cast<Registry*>(VirtualAlloc(nullptr, sizeof(Registry), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!r) { UnmapViewOfFile(anchor); CloseHandle(mapping); SetError("could not allocate the registry"); return nullptr; }
        // VirtualAlloc memory is zeroed.
        r->magic = kRegistryMagic;
        r->layout = kRegistryLayout;
        r->size = sizeof(Registry);
        r->lock = nullptr;            // SRWLOCK_INIT is all zero
        r->active = -1;
        r->phase = PhaseOpen;
        anchor->registry = r;
        anchor->registry_size = sizeof(Registry);
        anchor->layout = kRegistryLayout;
        MemoryBarrier();
        anchor->magic = kRegistryMagic;
    }
    if (anchor->magic != kRegistryMagic || anchor->layout != kRegistryLayout || !anchor->registry ||
        anchor->registry_size < sizeof(Registry) || anchor->registry->magic != kRegistryMagic ||
        anchor->registry->layout != kRegistryLayout) {
        SetError("another copy made the registry with a layout this copy doesn't know; this copy stays out of the way");
        UnmapViewOfFile(anchor);
        CloseHandle(mapping);
        return nullptr;
    }
    g_mapping = mapping;             // kept open for the life of the process
    g_anchor = anchor;
    g_registry = anchor->registry;
    return g_registry;
}

int32_t JoinAsCandidate(Registry* r)
{
    const HMODULE module = ThisModule();
    for (long i = 0; i < r->candidate_count; ++i)
        if (r->candidates[i].module == module) return int32_t(i);
    if (r->candidate_count >= kMaxCandidates) return -1;
    const long index = r->candidate_count;
    Candidate& c = r->candidates[index];
    c.version = kLibraryVersion;
    c.impl = &kImpl;
    c.module = module;
    char why[128] = "";
    c.flags = CheckEligible(why, sizeof why) ? kCandidateEligible : 0;
    CopyText(c.why, sizeof c.why, why);
    MemoryBarrier();
    r->candidate_count = index + 1;
    Log("joined as candidate %ld, %s%s%s", index, c.flags ? "eligible" : "not eligible", why[0] ? ": " : "", why);
    return int32_t(index);
}

int32_t JoinAsClient(Registry* r, const char* id, const char* version, int32_t candidate)
{
    for (int32_t i = 0; i < kMaxClients; ++i)
        if (r->clients[i].used && strncmp(r->clients[i].id, id, sizeof r->clients[i].id - 1) == 0) {
            r->clients[i].candidate = candidate;
            return i;
        }
    for (int32_t i = 0; i < kMaxClients; ++i)
        if (!r->clients[i].used) {
            Client& c = r->clients[i];
            CopyText(c.id, sizeof c.id, id);
            CopyText(c.version, sizeof c.version, version ? version : "");
            c.candidate = candidate;
            c.used = 1;
            InterlockedIncrement(&r->client_count);
            return i;
        }
    return -1;
}

void SetActiveImpl(Registry* r, const Impl* impl)
{
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(const_cast<Impl**>(&r->active_impl)),
                               const_cast<Impl*>(impl));
}

// Elects the highest eligible version (ties: the first to join). Before any hook is installed the elected copy
// installs its hook layer; after that, until the screen is first used, a newer copy takes over the installed
// forwarders; once locked, nothing changes. Called with the named mutex held.
void Elect(Registry* r)
{
    for (;;) {
        if (r->phase == PhaseLocked) return;
        long best = -1;
        for (long i = 0; i < r->candidate_count; ++i) {
            const Candidate& c = r->candidates[i];
            if (!(c.flags & kCandidateEligible)) continue;
            if (best < 0 || c.version > r->candidates[best].version) best = i;
        }
        if (best < 0 || best == r->active) return;
        Candidate& winner = r->candidates[best];
        if (r->phase == PhaseOpen) {
            if (!winner.impl->install_hooks(r)) {
                winner.flags &= ~kCandidateEligible;
                CopyText(winner.why, sizeof winner.why, r->status);
                Log("candidate %ld couldn't install: %s", best, r->status);
                continue;
            }
            r->installer_module = winner.module;
            r->active = best;
            SetActiveImpl(r, winner.impl);
            InterlockedExchange(&r->phase, PhaseInstalled);
            Log("candidate %ld (%u.%u.%u, %s) installed the hook layer and is active", best, VersionMajor(winner.version),
                VersionMinor(winner.version), VersionPatch(winner.version), winner.owner);
        } else {
            const long previous = r->active;
            r->active = best;
            if (winner.impl->size > offsetof(Impl, adopt) && winner.impl->adopt) winner.impl->adopt(r);
            SetActiveImpl(r, winner.impl);
            Log("hand-over before first use: candidate %ld (%u.%u.%u, %s) replaces %ld", best,
                VersionMajor(winner.version), VersionMinor(winner.version), VersionPatch(winner.version), winner.owner,
                previous);
        }
        return;
    }
}

// ---- The client-facing API: every entry forwards to the active implementation. ----
const Impl* Active()
{
    Registry* r = g_registry;
    return r ? r->active_impl : nullptr;
}
#define RUI_HAS(impl, field) ((impl) && (impl)->size > offsetof(Impl, field) && (impl)->field)

const char* ApiStatus()
{
    const Impl* impl = Active();
    return RUI_HAS(impl, status) ? impl->status(g_registry) : "off: no active implementation";
}
const char* ApiVersion()
{
    Registry* r = g_registry;
    if (!r || r->active < 0) return "";
    const Candidate& c = r->candidates[r->active];
    snprintf(g_version_text, sizeof g_version_text, "%u.%u.%u (from %s)", VersionMajor(c.version), VersionMinor(c.version),
             VersionPatch(c.version), c.owner[0] ? c.owner : "?");
    return g_version_text;
}
const char* ApiBuild()
{
    const Impl* impl = Active();
    return RUI_HAS(impl, build) ? impl->build(g_registry) : "";
}
RuiResult ApiRegisterRow(const RuiRowSpec* spec, RuiRow* out)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, register_row) ? impl->register_row(g_registry, g_client, spec, out) : RUI_E_VERSION;
}
RuiResult ApiUnregisterRow(RuiRow row)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, unregister_row) ? impl->unregister_row(g_registry, g_client, row) : RUI_E_VERSION;
}
RuiResult ApiSetRowValue(RuiRow row, int32_t member, const wchar_t* text)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_row_value) ? impl->set_row_value(g_registry, g_client, row, member, text) : RUI_E_VERSION;
}
RuiResult ApiSetRowEnabled(RuiRow row, int32_t member, uint8_t enabled)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_row_enabled) ? impl->set_row_enabled(g_registry, g_client, row, member, enabled) : RUI_E_VERSION;
}
RuiResult ApiSetRowPrompts(RuiRow row, const RuiPrompt* prompts, int32_t count)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_row_prompts) ? impl->set_row_prompts(g_registry, g_client, row, prompts, count) : RUI_E_VERSION;
}
RuiResult ApiOpenPage(RuiRow row, uint32_t flags, const RuiPageCallbacks* cb, RuiPage* out)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, open_page) ? impl->open_page(g_registry, g_client, row, flags, cb, out) : RUI_E_VERSION;
}
RuiResult ApiSetPageRows(RuiPage page, const RuiPageRow* rows, int32_t count, int32_t cursor)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_page_rows) ? impl->set_page_rows(g_registry, g_client, page, rows, count, cursor) : RUI_E_VERSION;
}
RuiResult ApiSetPageInfo(RuiPage page, const wchar_t* title, const wchar_t* text)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_page_info) ? impl->set_page_info(g_registry, g_client, page, title, text) : RUI_E_VERSION;
}
RuiResult ApiSetPageHeader(RuiPage page, const wchar_t* text)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_page_header) ? impl->set_page_header(g_registry, g_client, page, text) : RUI_E_VERSION;
}
RuiResult ApiSetPagePrompts(RuiPage page, const RuiPrompt* prompts, int32_t count)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_page_prompts) ? impl->set_page_prompts(g_registry, g_client, page, prompts, count) : RUI_E_VERSION;
}
RuiResult ApiSwallowKeys(RuiPage page, const char* const* keys, int32_t count)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, swallow_keys) ? impl->swallow_keys(g_registry, g_client, page, keys, count) : RUI_E_VERSION;
}
RuiResult ApiClosePage(RuiPage page)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, close_page) ? impl->close_page(g_registry, g_client, page) : RUI_E_VERSION;
}
RuiResult ApiRefreshOverview()
{
    const Impl* impl = Active();
    return RUI_HAS(impl, refresh_overview) ? impl->refresh_overview(g_registry, g_client) : RUI_E_VERSION;
}
RuiResult ApiRefreshStats(int32_t member)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, refresh_stats) ? impl->refresh_stats(g_registry, g_client, member) : RUI_E_VERSION;
}
RuiResult ApiFocusRow(RuiRow row)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, focus_row) ? impl->focus_row(g_registry, g_client, row) : RUI_E_VERSION;
}
RuiResult ApiSetChainEntry(RuiRow row, int32_t member, const RuiChainEntry* entry)
{
    const Impl* impl = Active();
    return RUI_HAS(impl, set_chain_entry) ? impl->set_chain_entry(g_registry, g_client, row, member, entry) : RUI_E_VERSION;
}
void* ApiWindow()
{
    const Impl* impl = Active();
    return RUI_HAS(impl, window) ? impl->window(g_registry) : nullptr;
}

const RuiApi kApi = {
    sizeof(RuiApi), RUI_ABI_MAJOR, RUI_ABI_MINOR,
    ApiStatus, ApiVersion, ApiBuild,
    ApiRegisterRow, ApiUnregisterRow, ApiSetRowValue, ApiSetRowEnabled, ApiSetRowPrompts,
    ApiOpenPage, ApiSetPageRows, ApiSetPageInfo, ApiSetPageHeader, ApiSetPagePrompts, ApiSwallowKeys, ApiClosePage,
    ApiRefreshOverview, ApiRefreshStats, ApiWindow,
    ApiFocusRow,
    ApiSetChainEntry,
};

}  // namespace

Registry* CurrentRegistry() { return g_registry; }

void LockRegistry(Registry* r) { AcquireSRWLockExclusive(reinterpret_cast<PSRWLOCK>(&r->lock)); }
void UnlockRegistry(Registry* r) { ReleaseSRWLockExclusive(reinterpret_cast<PSRWLOCK>(&r->lock)); }

void CopyText(char* dst, size_t dst_count, const char* src)
{
    if (!dst || dst_count == 0) return;
    size_t i = 0;
    if (src) for (; i + 1 < dst_count && src[i]; ++i) dst[i] = src[i];
    dst[i] = 0;
}

void CopyWide(wchar_t* dst, size_t dst_count, const wchar_t* src)
{
    if (!dst || dst_count == 0) return;
    size_t i = 0;
    if (src) for (; i + 1 < dst_count && src[i]; ++i) dst[i] = src[i];
    dst[i] = 0;
}

void Log(const char* fmt, ...)
{
    static SRWLOCK lock = SRWLOCK_INIT;
    char line[512];
    int n = snprintf(line, sizeof line, "[%u.%u.%u] ", unsigned(RUI_LIB_MAJOR), unsigned(RUI_LIB_MINOR), unsigned(RUI_LIB_PATCH));
    va_list args;
    va_start(args, fmt);
    vsnprintf(line + n, sizeof line - n, fmt, args);
    va_end(args);
    OutputDebugStringA(line);
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!len || len >= MAX_PATH) return;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return;
    wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), L"RebirthUI.log");
    AcquireSRWLockExclusive(&lock);
    HANDLE file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        char stamp[32];
        const int s = snprintf(stamp, sizeof stamp, "%02u:%02u:%02u.%03u ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        DWORD written = 0;
        WriteFile(file, stamp, DWORD(s), &written, nullptr);
        WriteFile(file, line, DWORD(strlen(line)), &written, nullptr);
        WriteFile(file, "\r\n", 2, &written, nullptr);
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&lock);
}

}  // namespace rui

using namespace rui;

extern "C" const RuiApi* rui_connect(uint16_t major, uint16_t min_minor, const char* client_id, const char* client_version)
{
    if (major != RUI_ABI_MAJOR) { SetError("this copy serves ABI major 1 only"); return nullptr; }
    if (!client_id || !client_id[0]) { SetError("a client id is required"); return nullptr; }
    wchar_t name[96];
    ObjectName(name, 96, L"Lock");
    HANDLE mutex = CreateMutexW(nullptr, FALSE, name);
    if (!mutex) { SetError("could not open the registry lock"); return nullptr; }
    WaitForSingleObject(mutex, INFINITE);
    const RuiApi* api = nullptr;
    Registry* r = OpenRegistry();
    if (r) {
        g_candidate = JoinAsCandidate(r);
        if (g_candidate >= 0 && !r->candidates[g_candidate].owner[0])
            CopyText(r->candidates[g_candidate].owner, sizeof r->candidates[g_candidate].owner, client_id);
        LockRegistry(r);
        g_client = JoinAsClient(r, client_id, client_version, g_candidate);
        UnlockRegistry(r);
        PinThisModule();
        if (g_candidate < 0 || g_client < 0) {
            SetError("the registry is full");
        } else {
            Elect(r);
            if (r->active < 0) {
                char why[192];
                snprintf(why, sizeof why, "off: no copy can serve this game (%s)", r->candidates[g_candidate].why);
                SetError(why);
            } else if (VersionMinor(r->candidates[r->active].version) < min_minor) {
                char why[192];
                snprintf(why, sizeof why, "the active framework (%s) is older than minor %u, and it can't change any more",
                         ApiVersion(), unsigned(min_minor));
                SetError(why);
            } else {
                g_last_error[0] = 0;
                api = &kApi;
            }
        }
        if (!api && g_client >= 0) {    // a refused client leaves nothing behind
            LockRegistry(r);
            r->clients[g_client].used = 0;
            InterlockedDecrement(&r->client_count);
            UnlockRegistry(r);
            g_client = -1;
        }
    }
    Log("connect %s %s: %s", client_id, client_version ? client_version : "", api ? ApiVersion() : g_last_error);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return api;
}

extern "C" void rui_disconnect(void)
{
    Registry* r = g_registry;
    if (!r || g_client < 0) return;
    const Impl* impl = r->active_impl;
    if (RUI_HAS(impl, disconnect)) impl->disconnect(r, g_client);
    LockRegistry(r);
    r->clients[g_client].used = 0;
    InterlockedDecrement(&r->client_count);
    UnlockRegistry(r);
    g_client = -1;
}

extern "C" const char* rui_last_error(void) { return g_last_error; }

extern "C" const char* rui_library_version(void)
{
    snprintf(g_library_version, sizeof g_library_version, "%u.%u.%u", unsigned(RUI_LIB_MAJOR), unsigned(RUI_LIB_MINOR),
             unsigned(RUI_LIB_PATCH));
    return g_library_version;
}
