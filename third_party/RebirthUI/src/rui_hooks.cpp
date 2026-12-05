// Hook layer 1: the forwarders. FROZEN behaviour: whichever copy installs first owns them for the life of the process,
// and a newer copy must be able to run behind them. A forwarder only (1) locks the election on the screen's first use,
// (2) calls the active implementation's entry for its slot with the pointer it replaced, and (3) falls back to that
// pointer if there is no implementation. Nothing else belongs here.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stddef.h>
#include "rui_internal.h"
#include "rui_hooks.h"

namespace rui {
namespace {

Registry* g_hook_registry = nullptr;   // the installing copy's view of the registry

using ExecFn = void (*)(void* context, void* stack, void* result);
using KeyDownFn = void* (*)(void* window, void* reply, const void* geometry, const void* event);

inline Registry* EnterHook()
{
    Registry* r = g_hook_registry;
    if (r->phase == PhaseInstalled) InterlockedCompareExchange(&r->phase, PhaseLocked, PhaseInstalled);
    InterlockedIncrement(&r->hook_calls);
    return r;
}

template <int Slot>
void ExecForwarder(void* context, void* stack, void* result)
{
    Registry* r = EnterHook();
    const Impl* impl = r->active_impl;
    void* original = reinterpret_cast<void*>(r->originals[Slot]);
    if (impl && impl->on_exec) impl->on_exec(r, Slot, context, stack, result, original);
    else if (original) reinterpret_cast<ExecFn>(original)(context, stack, result);
}

void* KeyDownForwarder(void* window, void* reply, const void* geometry, const void* event)
{
    Registry* r = EnterHook();
    const Impl* impl = r->active_impl;
    void* original = reinterpret_cast<void*>(r->originals[SlotEquipKeyDown]);
    if (impl && impl->on_key_down) return impl->on_key_down(r, SlotEquipKeyDown, window, reply, geometry, event, original);
    return original ? reinterpret_cast<KeyDownFn>(original)(window, reply, geometry, event) : reply;
}

using RefreshFn = void (*)(void* window);

void RefreshForwarder(void* window)
{
    Registry* r = EnterHook();
    const Impl* impl = r->active_impl;
    void* original = reinterpret_cast<void*>(r->originals[SlotCategoryRefresh]);
    if (impl && impl->size > offsetof(Impl, on_category_refresh) && impl->on_category_refresh)
        impl->on_category_refresh(r, SlotCategoryRefresh, window, original);
    else if (original)
        reinterpret_cast<RefreshFn>(original)(window);
}

using TickFn = void (*)(void* window, const void* geometry, float delta);

void TickForwarder(void* window, const void* geometry, float delta)
{
    Registry* r = EnterHook();
    const Impl* impl = r->active_impl;
    void* original = reinterpret_cast<void*>(r->originals[SlotEquipTick]);
    if (impl && impl->size > offsetof(Impl, on_tick) && impl->on_tick)
        impl->on_tick(r, SlotEquipTick, window, geometry, delta, original);
    else if (original)
        reinterpret_cast<TickFn>(original)(window, geometry, delta);
}

}  // namespace

void* TickForwarderAddress() { return reinterpret_cast<void*>(&TickForwarder); }

void* RefreshForwarderAddress() { return reinterpret_cast<void*>(&RefreshForwarder); }

void* ExecForwarderFor(int slot)
{
    switch (slot) {
    case SlotCategorySetup: return reinterpret_cast<void*>(&ExecForwarder<SlotCategorySetup>);
    case SlotCategorySelect: return reinterpret_cast<void*>(&ExecForwarder<SlotCategorySelect>);
    case SlotCategoryPress: return reinterpret_cast<void*>(&ExecForwarder<SlotCategoryPress>);
    case SlotCategoryMeasure: return reinterpret_cast<void*>(&ExecForwarder<SlotCategoryMeasure>);
    case SlotIdListSetup: return reinterpret_cast<void*>(&ExecForwarder<SlotIdListSetup>);
    case SlotIdListSelect: return reinterpret_cast<void*>(&ExecForwarder<SlotIdListSelect>);
    case SlotIdListPress: return reinterpret_cast<void*>(&ExecForwarder<SlotIdListPress>);
    case SlotIdListMeasure: return reinterpret_cast<void*>(&ExecForwarder<SlotIdListMeasure>);
    default: return nullptr;
    }
}

void* KeyDownForwarderAddress() { return reinterpret_cast<void*>(&KeyDownForwarder); }

void SetHookRegistry(Registry* r) { g_hook_registry = r; }

#ifdef RUI_TESTING
namespace {
long g_test_original_calls = 0;
void TestOriginal(void*, void*, void*) { InterlockedIncrement(&g_test_original_calls); }
void TestRefresh(void*) { InterlockedIncrement(&g_test_original_calls); }
void TestTick(void*, const void*, float) { InterlockedIncrement(&g_test_original_calls); }
}  // namespace
long TestOriginalCalls() { return g_test_original_calls; }

bool InstallHookLayer(Registry* r)
{
    if (!g_test_install_ok) {
        CopyText(r->status, sizeof r->status, "test: install refused");
        return false;
    }
    SetHookRegistry(r);
    for (int slot = 0; slot < SlotExecCount; ++slot) {
        r->originals[slot] = reinterpret_cast<uint64_t>(&TestOriginal);
        r->sites[slot] = reinterpret_cast<uint64_t>(ExecForwarderFor(slot));   // test: the site is the forwarder
    }
    r->originals[SlotCategoryRefresh] = reinterpret_cast<uint64_t>(&TestRefresh);
    r->sites[SlotCategoryRefresh] = reinterpret_cast<uint64_t>(RefreshForwarderAddress());
    r->originals[SlotEquipTick] = reinterpret_cast<uint64_t>(&TestTick);
    r->sites[SlotEquipTick] = reinterpret_cast<uint64_t>(TickForwarderAddress());
    Log("test hook layer installed");
    return true;
}
#else
bool InstallHookLayer(Registry* r) { return InstallGameHooks(r); }
#endif

}  // namespace rui
