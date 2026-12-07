// Checks of the resolved sites (rui_resolve.cpp) and the pointer swaps. The 1.005 tables are test oracles now
// (tests/oracle_105.cpp).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "rui_internal.h"
#include "rui_names.h"
#include "rui_sites.h"
#include "rui_x64.h"

namespace rui {

const char* const kExecSiteNames[kExecSites] = {
    "OnEquipCategorySetupItem",
    "OnEquipCategorySelectedIndexChanged",
    "OnEquipCategoryPressedItem",
    "OnEquipCategoryMeasureItem",
    "OnEquipIdListSetupItem",
    "OnEquipIdListSelectedIndexChanged",
    "OnEquipIdListPressedItem",
    "OnEquipIdListMeasureItem",
};

// FReply::Handled's whole body (tools/find_sites.py REPLY_HANDLED; Materia Loadouts' ReplyHandledBytes).
const uint8_t kReplyHandledBytes[126] = {
    0x33, 0xC0, 0xC6, 0x01, 0x01, 0x48, 0x89, 0x41, 0x08, 0x48, 0x89, 0x41, 0x10, 0x88, 0x41, 0x20, 0x48, 0x89, 0x41,
    0x28, 0x48, 0x89, 0x41, 0x30, 0x48, 0x89, 0x41, 0x38, 0x48, 0x89, 0x41, 0x40, 0x48, 0x89, 0x41, 0x48, 0x48, 0x89,
    0x41, 0x50, 0x48, 0x89, 0x41, 0x58, 0x48, 0x89, 0x41, 0x60, 0x48, 0x89, 0x41, 0x68, 0x48, 0x89, 0x41, 0x70, 0x48,
    0x89, 0x41, 0x78, 0x48, 0x89, 0x81, 0x80, 0x00, 0x00, 0x00, 0x48, 0x89, 0x81, 0x88, 0x00, 0x00, 0x00, 0x48, 0x89,
    0x81, 0x90, 0x00, 0x00, 0x00, 0x48, 0x89, 0x81, 0x98, 0x00, 0x00, 0x00, 0x48, 0x89, 0x81, 0xA0, 0x00, 0x00, 0x00,
    0x48, 0x89, 0x81, 0xA8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xC1, 0x81, 0xA1, 0xB4, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF,
    0xFF, 0xC7, 0x81, 0xB0, 0x00, 0x00, 0x00, 0x02, 0x07, 0x02, 0x00, 0xC3,
};

namespace {

// `mov edx, 3; mov rcx, [rcx+d32]; call` (the list's offset d32 and the rel32 follow).
const uint8_t kCountCallHead[] = {0xBA, 0x03, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x89};

uint32_t ImageSize(const uint8_t* base)
{
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage;
}

uint64_t Q(const uint8_t* base, uint32_t rva) { return *reinterpret_cast<const uint64_t*>(base + rva); }

// `mov rax, qword ptr [rip + d]` at rva, reading the global at want.
bool LoadsGlobal(const uint8_t* base, uint32_t rva, uint32_t want)
{
    const uint8_t* p = base + rva;
    if (p[0] != 0x48 || p[1] != 0x8B || p[2] != 0x05) return false;
    int32_t disp;
    memcpy(&disp, p + 3, 4);
    return int64_t(rva) + 7 + disp == int64_t(want);
}

bool Fail(char* why, size_t why_size, const char* fmt, const char* name = "")
{
    snprintf(why, why_size, fmt, name);
    return false;
}

void AppendNote(HookPlan* plan, const char* text)
{
    const size_t used = strlen(plan->note);
    if (used + 2 < sizeof plan->note) snprintf(plan->note + used, sizeof plan->note - used, "%s%s", used ? "; " : "", text);
}

void NoteTaken(HookPlan* plan, const char* what, uint64_t value)
{
    char module_name[MAX_PATH] = "?";
    HMODULE module = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(value), &module) && module) {
        GetModuleFileNameA(module, module_name, MAX_PATH);
    }
    // UE4SS C++ mods are all ...\Mods\<ModName>\dlls\main.dll: name the mod folder, not the file
    const char* shown = module_name;
    if (const char* file = strrchr(module_name, '\\')) {
        shown = file + 1;
        if (_stricmp(shown, "main.dll") == 0) {
            const char* p = file;
            for (int up = 0; up < 2 && p > module_name; ++up)
                do { --p; } while (p > module_name && *p != '\\');
            if (*p == '\\') shown = p + 1;   // "<ModName>\dlls\main.dll"
        }
    }
    char text[200];
    snprintf(text, sizeof text, "%s already held by %s (wrapped)", what, shown);
    AppendNote(plan, text);
}

// Reads a UFunction's outer and Func, or fails on a fault.
bool ReadFunction(const uint8_t* fn, uint64_t* outer, uint64_t* func)
{
    __try {
        *outer = *reinterpret_cast<const volatile uint64_t*>(fn + kOuterOffset);
        *func = *reinterpret_cast<const volatile uint64_t*>(fn + kFuncOffset);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The instruction at code has the given opcode and a [reg + disp32] operand with disp32 == offset.
bool ReadsField(const uint8_t* code, uint8_t map, uint8_t op, uint32_t offset)
{
    Insn i;
    return Decode(code, 15, &i) && i.map == map && i.op == op && i.Mem() && !i.rip && i.disp_size == 4 &&
           uint32_t(i.disp) == offset && offset != 0;
}

bool SwapPointer(uint64_t* target, uint64_t from, uint64_t to, bool protect)
{
    DWORD old = 0;
    if (protect && !VirtualProtect(target, 8, PAGE_READWRITE, &old)) return false;
    const bool ok = uint64_t(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(target), LONG64(to),
                                                          LONG64(from))) == from;
    if (protect) {
        DWORD ignored = 0;
        VirtualProtect(target, 8, old, &ignored);
    }
    return ok;
}

}  // namespace

bool CheckSitesAt(const uint8_t* base, const BuildSites& s, char* why, size_t why_size)
{
    const uint32_t size = ImageSize(base);
    const uint64_t b = reinterpret_cast<uint64_t>(base);
    auto inside = [size](uint32_t rva, uint32_t n) { return rva != 0 && uint64_t(rva) + n <= size; };
    if (!inside(s.natives_rva, 16 * s.natives_count) || !inside(s.class_load_rva, 7) || !inside(s.class_rva, 8) ||
        s.key_slot < 100 || s.key_slot > 140 || !inside(s.vtable_rva, 8 * (s.key_slot + 1)) ||
        !inside(s.key_handler_rva, 16))
        return Fail(why, why_size, "a site lies outside the image");
    if (!LoadsGlobal(base, s.class_load_rva, s.class_rva))
        return Fail(why, why_size, "UEndEquipWindow's StaticClass differs");
    if (Q(base, s.vtable_rva + 8 * s.key_slot) == 0) return Fail(why, why_size, "the key handler's vtable slot is empty");
    for (int i = 0; i < kExecSites; ++i) {
        const ExecSiteRow& e = s.exec[i];
        const char* name = kExecSiteNames[i];
        if (!inside(e.name_rva, 64) || !inside(e.pair_rva, 16) || !inside(e.thunk_rva, 1) || !inside(e.load_rva, 7) ||
            !inside(e.cache_rva, 8))
            return Fail(why, why_size, "%s: a site lies outside the image", name);
        if (strcmp(reinterpret_cast<const char*>(base + e.name_rva), name) != 0)
            return Fail(why, why_size, "%s: the name string differs", name);
        if (e.pair_rva < s.natives_rva || e.pair_rva >= s.natives_rva + 16 * s.natives_count ||
            (e.pair_rva - s.natives_rva) % 16 != 0)
            return Fail(why, why_size, "%s: the pair isn't in the natives table", name);
        if (Q(base, e.pair_rva) != b + e.name_rva) return Fail(why, why_size, "%s: the natives pair names another function", name);
        if (Q(base, e.pair_rva + 8) == 0) return Fail(why, why_size, "%s: the natives pair is empty", name);
        if (!LoadsGlobal(base, e.load_rva, e.cache_rva)) return Fail(why, why_size, "%s: the UFunction constructor differs", name);
    }
    // the category refresh (vtable slot 151) and its SetItemCount(3) call, which the screen relies on (read only)
    if (s.refresh_slot < 120 || s.refresh_slot > 200 || !inside(s.vtable_rva, 8 * (s.refresh_slot + 1)) ||
        !inside(s.refresh_rva, 1) || Q(base, s.vtable_rva + 8 * s.refresh_slot) == 0)
        return Fail(why, why_size, "the category refresh's vtable slot is missing");
    const uint32_t site = s.count_call_rva;
    if (site < s.refresh_rva || site - s.refresh_rva > 0x400 || !inside(site - 12, 17) || !inside(s.set_item_count_rva, 1) ||
        memcmp(base + site - 12, kCountCallHead, sizeof kCountCallHead) != 0 || base[site] != 0xE8)
        return Fail(why, why_size, "the category refresh's count call differs");
    int32_t rel;
    memcpy(&rel, base + site + 1, 4);
    if (int64_t(site) + 5 + rel != int64_t(s.set_item_count_rva))
        return Fail(why, why_size, "the category refresh's count call was changed (another mod patched it)");
    // ProcessEvent, and the UFunctions the screen calls through it
    if (!inside(s.process_event_rva, 1) || s.process_event_slot < 60 || s.process_event_slot > 80 ||
        Q(base, s.vtable_rva + 8 * s.process_event_slot) != b + s.process_event_rva)
        return Fail(why, why_size, "ProcessEvent's vtable slot differs");
    for (int i = 0; i < kCallSites; ++i)
        if (!inside(s.calls[i].load_rva, 7) || !inside(s.calls[i].cache_rva, 8) ||
            !LoadsGlobal(base, s.calls[i].load_rva, s.calls[i].cache_rva))
            return Fail(why, why_size, "a widget function's constructor differs");
    // pages: Virtual_Back's compare in the key handler, FReply::Handled, and the window's member select
    const uint32_t cmp = s.back_compare_rva;
    if (!inside(cmp, 7) || !inside(s.back_name_rva, 8) || !inside(s.reply_handled_rva, sizeof kReplyHandledBytes) ||
        !inside(s.member_select.load_rva, 7) || !inside(s.member_select.cache_rva, 8))
        return Fail(why, why_size, "a page site lies outside the image");
    int32_t disp;
    memcpy(&disp, base + cmp + 3, 4);
    if (cmp < s.key_handler_rva || cmp - s.key_handler_rva > 0x200 || (base[cmp] & 0xFB) != 0x48 ||
        (base[cmp + 1] != 0x3B && base[cmp + 1] != 0x8B) ||
        (base[cmp + 2] & 0xC7) != 0x05 || int64_t(cmp) + 7 + disp != int64_t(s.back_name_rva))
        return Fail(why, why_size, "the key handler's Virtual_Back compare differs");
    if (memcmp(base + s.reply_handled_rva, kReplyHandledBytes, sizeof kReplyHandledBytes) != 0)
        return Fail(why, why_size, "FReply::Handled's bytes differ");
    if (!LoadsGlobal(base, s.member_select.load_rva, s.member_select.cache_rva))
        return Fail(why, why_size, "the member select's constructor differs");
    // pages: the name pool's getter (`lea rax, [rip+P]`), and the icon colour functions
    const uint32_t lea = s.name_pool_lea_rva;
    if (!inside(lea, 7) || !inside(s.name_pool_rva, 0x10 + 8 * kNameMaxBlocks))
        return Fail(why, why_size, "the name pool lies outside the image");
    memcpy(&disp, base + lea + 3, 4);
    if (base[lea] != 0x48 || base[lea + 1] != 0x8D || base[lea + 2] != 0x05 || int64_t(lea) + 7 + disp != int64_t(s.name_pool_rva))
        return Fail(why, why_size, "the name pool's getter differs");
    for (int i = 0; i < kPageCalls; ++i)
        if (!inside(s.page_calls[i].load_rva, 7) || !inside(s.page_calls[i].cache_rva, 8) ||
            !LoadsGlobal(base, s.page_calls[i].load_rva, s.page_calls[i].cache_rva))
            return Fail(why, why_size, "a page function's constructor differs");
    // the window's tick (vtable slot 103) and its read of the window's state, which the left column follows (read only)
    const uint32_t read = s.tick_state_rva;
    if (s.tick_slot < 90 || s.tick_slot > 117 || !inside(s.tick_rva, 1) || Q(base, s.vtable_rva + 8 * s.tick_slot) == 0 ||
        read < s.tick_rva || read - s.tick_rva > 0x80 || !inside(read, 15) || !ReadsField(base + read, 0x01, 0xB6, s.state_offset))
        return Fail(why, why_size, "the window's tick differs");
    // the member select's store of the shown member (the offset the pages read and write)
    if (!inside(s.member_store_rva, 15) || !ReadsField(base + s.member_store_rva, 0x00, 0x89, s.member_offset))
        return Fail(why, why_size, "the member select's store differs");
    if (why && why_size) why[0] = 0;
    return true;
}

bool PlanHooks(uint8_t* base, const BuildSites& s, HookPlan* plan, char* why, size_t why_size)
{
    memset(plan, 0, sizeof *plan);
    const uint64_t b = reinterpret_cast<uint64_t>(base);
    const uint64_t cls = *reinterpret_cast<volatile uint64_t*>(base + s.class_rva);
    int built = 0;
    uint64_t fns[kExecSites];
    for (int i = 0; i < kExecSites; ++i) {
        fns[i] = *reinterpret_cast<volatile uint64_t*>(base + s.exec[i].cache_rva);
        built += fns[i] != 0;
    }
    if (!cls && built == 0) {
        plan->mode = InstallEarly;
        for (int i = 0; i < kExecSites; ++i) {
            auto* target = reinterpret_cast<uint64_t*>(base + s.exec[i].pair_rva + 8);
            plan->targets[i] = target;
            plan->expected[i] = *target;
            plan->protect[i] = true;
            if (*target != b + s.exec[i].thunk_rva) NoteTaken(plan, kExecSiteNames[i], *target);
        }
    } else if (cls && built == kExecSites) {
        plan->mode = InstallLate;
        for (int i = 0; i < kExecSites; ++i) {
            uint64_t outer = 0, func = 0;
            if (!ReadFunction(reinterpret_cast<const uint8_t*>(fns[i]), &outer, &func))
                return Fail(why, why_size, "%s: the UFunction can't be read", kExecSiteNames[i]);
            if (outer != cls) return Fail(why, why_size, "%s: the UFunction's outer isn't UEndEquipWindow", kExecSiteNames[i]);
            if (!func) return Fail(why, why_size, "%s: the UFunction has no native pointer", kExecSiteNames[i]);
            plan->targets[i] = reinterpret_cast<uint64_t*>(fns[i] + kFuncOffset);
            plan->expected[i] = func;
            plan->protect[i] = false;
            if (func != b + s.exec[i].thunk_rva) NoteTaken(plan, kExecSiteNames[i], func);
        }
    } else {
        char text[128];
        snprintf(text, sizeof text, "the game is building UEndEquipWindow right now (class %s, %d of 8 functions)",
                 cls ? "made" : "not made", built);
        return Fail(why, why_size, "%s", text);
    }
    auto* key = reinterpret_cast<uint64_t*>(base + s.vtable_rva + 8 * s.key_slot);
    plan->targets[SlotEquipKeyDown] = key;
    plan->expected[SlotEquipKeyDown] = *key;
    plan->protect[SlotEquipKeyDown] = true;
    if (*key != b + s.key_handler_rva) NoteTaken(plan, "key handler", *key);
    auto* refresh = reinterpret_cast<uint64_t*>(base + s.vtable_rva + 8 * s.refresh_slot);
    plan->targets[SlotCategoryRefresh] = refresh;
    plan->expected[SlotCategoryRefresh] = *refresh;
    plan->protect[SlotCategoryRefresh] = true;
    if (*refresh != b + s.refresh_rva) NoteTaken(plan, "category refresh", *refresh);
    auto* tick = reinterpret_cast<uint64_t*>(base + s.vtable_rva + 8 * s.tick_slot);
    plan->targets[SlotEquipTick] = tick;
    plan->expected[SlotEquipTick] = *tick;
    plan->protect[SlotEquipTick] = true;
    if (*tick != b + s.tick_rva) NoteTaken(plan, "window tick", *tick);
    AppendNote(plan, plan->mode == InstallEarly ? "early: natives table" : "late: UFunction::Func");
    if (why && why_size) why[0] = 0;
    return true;
}

bool ApplyHooks(const HookPlan& plan, void* const forwarders[kHookSlots], char* why, size_t why_size)
{
    int done[kHookSlots];
    int count = 0;
    for (int slot = 0; slot < kHookSlots; ++slot) {
        if (!plan.targets[slot]) continue;
        if (!forwarders[slot]) return Fail(why, why_size, "a planned slot has no forwarder");
    }
    for (int slot = 0; slot < kHookSlots; ++slot) {
        if (!plan.targets[slot]) continue;
        if (!SwapPointer(plan.targets[slot], plan.expected[slot], reinterpret_cast<uint64_t>(forwarders[slot]),
                         plan.protect[slot])) {
            for (int k = count - 1; k >= 0; --k) {
                const int d = done[k];
                SwapPointer(plan.targets[d], reinterpret_cast<uint64_t>(forwarders[d]), plan.expected[d], plan.protect[d]);
            }
            char text[96];
            snprintf(text, sizeof text, "slot %d changed while installing; nothing installed", slot);
            return Fail(why, why_size, "%s", text);
        }
        done[count++] = slot;
    }
    if (why && why_size) why[0] = 0;
    return true;
}

void UndoHooks(const HookPlan& plan, void* const forwarders[kHookSlots])
{
    for (int slot = 0; slot < kHookSlots; ++slot)
        if (plan.targets[slot])
            SwapPointer(plan.targets[slot], reinterpret_cast<uint64_t>(forwarders[slot]), plan.expected[slot], plan.protect[slot]);
}

}  // namespace rui
