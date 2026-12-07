// Installing the hook layer into the running game, and the read-only checks behind eligibility (not built with
// RUI_TESTING, where rui_testing.cpp stands in).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include "rui_internal.h"
#include "rui_build.h"
#include "rui_hooks.h"
#include "rui_sites.h"

namespace rui {
namespace {

uint8_t* ExeBase() { return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }

}  // namespace

bool CheckSites(const BuildInfo& build, char* why, size_t why_size)
{
    if (!build.sites) { CopyText(why, why_size, "this build's sites weren't resolved"); return false; }
    return CheckSitesAt(ExeBase(), *build.sites, why, why_size);
}

bool InstallGameHooks(Registry* r)
{
    const BuildInfo* build = CurrentBuild();
    if (!build || !build->sites) { CopyText(r->status, sizeof r->status, "this build's sites weren't resolved"); return false; }
    char why[160] = "";
    HookPlan plan;
    if (!PlanHooks(ExeBase(), *build->sites, &plan, why, sizeof why)) {
        Log("hook layer not installed: %s", why);
        CopyText(r->status, sizeof r->status, why);
        return false;
    }
    void* forwarders[kHookSlots] = {};
    for (int slot = 0; slot < SlotExecCount; ++slot) forwarders[slot] = ExecForwarderFor(slot);
    forwarders[SlotEquipKeyDown] = KeyDownForwarderAddress();
    forwarders[SlotCategoryRefresh] = RefreshForwarderAddress();
    forwarders[SlotEquipTick] = TickForwarderAddress();
    // The forwarders read these as soon as the first swap lands.
    for (int slot = 0; slot < kHookSlots; ++slot) {
        r->originals[slot] = plan.targets[slot] ? plan.expected[slot] : 0;
        r->sites[slot] = reinterpret_cast<uint64_t>(plan.targets[slot]);
    }
    SetHookRegistry(r);
    MemoryBarrier();
    if (!ApplyHooks(plan, forwarders, why, sizeof why)) {
        for (int slot = 0; slot < kHookSlots; ++slot) r->originals[slot] = r->sites[slot] = 0;
        CopyText(r->status, sizeof r->status, why);
        Log("hook layer not installed: %s", why);
        return false;
    }
    snprintf(r->status, sizeof r->status, "installed on %s (%s), %s", build->name, build->brief, plan.note);
    Log("hook layer: installed on %s (%s), %s", build->name, build->brief, plan.note);   // in full (the status keeps 128 chars)
    return true;
}

}  // namespace rui
