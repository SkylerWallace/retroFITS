#include "RebirthAddresses.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

// Steam 1.005 RVAs on the Epic Games Store 1.005 copy, through the FFVII Rebirth address map 2.0
// (third_party/rebirth_addr). Code is translated by the map's code layout and checked against the
// bytes the Steam build has there. Data goes by what refers to it: a global or vtable by the Steam
// instruction that reads it (translated, then decoded), a vtable slot as the one pointer in .rdata
// to its translated function (for a natives entry, the one whose name pointer reads its name).
// Steam passes through.
namespace rebirth_addresses {
namespace {

struct ExpectedCode {
    std::size_t rva;
    const char* pattern;
};

constexpr ExpectedCode kExpectedCode105[] = {
#include "SteamExpected105.inc"
};

// A global, read by a Steam 1.005 instruction: the instruction's RVA, its length, the offset of
// its rip-relative displacement and its bytes.
struct ReadGlobal {
    std::size_t rva;
    const char* name;
    std::uint32_t site;
    std::uint8_t length;
    std::uint8_t displacement;
    const char* pattern;
};

constexpr ReadGlobal kGlobals105[] = {
    {steam105::playerGameMode, "PlayerGameMode", 0x00800029, 7, 2, "83 3D ?? ?? ?? ?? 0E"},
    {steam105::accessorySelectAnimationName, "AccessorySelectAnimationName", 0x004772FA, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::statusLabelKeys, "StatusLabelKeys", 0x004A9A8E, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::previewActorGroup, "PreviewActorGroup", 0x0052353A, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::removeInputKey, "RemoveKey", 0x004EA807, 7, 3, "48 8D 15 ?? ?? ?? ??"},
    {steam105::skeletalMeshClassPointer, "USkeletalMesh class", 0x0167B33D, 7, 3, "48 8B 05 ?? ?? ?? ??"},
    {steam105::localizationManager, "LocalizationManager", 0x01122044, 7, 3, "4C 8B 35 ?? ?? ?? ??"},
    {steam105::platformFileManager, "PlatformFileManager", 0x009F0F27, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::contentMountManager, "ContentMountManager", 0x0246F28E, 7, 3, "48 89 05 ?? ?? ?? ??"},
    {steam105::pluginManagerReady, "PluginManagerReady", 0x0246F3F0, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::fieldManager, "FieldManager", 0x007A7796, 7, 3, "48 8B 0D ?? ?? ?? ??"},
    {steam105::playerGameState, "PlayerGameState", 0x00DCE443, 7, 3, "48 8B 15 ?? ?? ?? ??"},
    // Vtables, by the lea in each class's constructor.
    {steam105::canvasSlotVtable, "CanvasPanelSlot vtable", 0x008890AC, 7, 3, "48 8D 05 ?? ?? ?? ??"},
    {steam105::sizeBoxSlotVtable, "SizeBoxSlot vtable", 0x00888E73, 7, 3, "48 8D 05 ?? ?? ?? ??"},
};

// A vtable slot: the one pointer in .rdata to a function kExpectedCode105 translates.
struct FunctionSlot {
    std::size_t rva;
    const char* name;
    std::size_t function;
    const char* native;  // for a natives entry ({name, exec}): the name its pointer before the slot reads
};

constexpr FunctionSlot kSlots105[] = {
    {steam105::equipmentKeyDownSlot, "EndEquipWindow key handler slot", steam105::equipmentKeyDown, nullptr},
    {steam105::shopSetQuantitySlot, "shop SetPurchaseQuantity slot", steam105::setShopPurchaseQuantity, nullptr},
    {steam105::shopCheckAffordabilitySlot, "shop CheckAffordability slot", steam105::shopCheckAffordability, nullptr},
    {steam105::shopCommitPurchaseSlot, "shop CommitPurchase slot", steam105::commitShopPurchase, nullptr},
    {steam105::equipmentMeasureCategorySlot, "EndEquipWindow natives entry", steam105::equipmentMeasureCategory,
     "OnEquipCategoryMeasureItem"},
};

struct Moved {
    std::size_t steam;
    std::size_t running;
    bool code;
};

std::vector<Moved> moved;
bool translating = false;

rebirth_addr::Result Fail(rebirth_addr::Status status, const char* detail) {
    rebirth_addr::Result result;
    result.status = status;
    result.detail = detail;
    return result;
}

rebirth_addr::Result Found(std::uintptr_t address) {
    rebirth_addr::Result result;
    result.address = address;
    result.status = rebirth_addr::Status::Ok;
    return result;
}

// The global a translated instruction reads.
rebirth_addr::Result Global(const ReadGlobal& global) {
    const auto site = rebirth_addr::translate_steam_rva(global.site, global.pattern);
    if (!site) return site;
    std::int32_t displacement = 0;
    std::memcpy(&displacement, reinterpret_cast<const void*>(site.address + global.displacement), sizeof(displacement));
    return Found(site.address + global.length + displacement);
}

// The one 8-aligned pointer in the image's .rdata to function (a vtable slot). With native, only a
// pointer whose preceding pointer reads that name counts (the exec of a {name, exec} natives entry).
rebirth_addr::Result SlotOf(std::uintptr_t base, std::uintptr_t function, const char* native) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const std::uintptr_t image_end = base + nt->OptionalHeader.SizeOfImage;
    const std::size_t native_size = native ? std::strlen(native) + 1 : 0;
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".rdata", 7) != 0) continue;
        const std::uintptr_t begin = base + section->VirtualAddress;
        const std::uintptr_t end = begin + section->Misc.VirtualSize;
        std::uintptr_t slot = 0;
        for (std::uintptr_t at = (begin + 7) & ~std::uintptr_t(7); at + 8 <= end; at += 8) {
            if (*reinterpret_cast<const std::uintptr_t*>(at) != function) continue;
            if (native) {
                if (at < begin + 8) continue;
                const auto name = *reinterpret_cast<const std::uintptr_t*>(at - 8);
                if (name < base || name + native_size > image_end) continue;
                if (std::memcmp(reinterpret_cast<const void*>(name), native, native_size) != 0) continue;
            }
            if (slot) return Fail(rebirth_addr::Status::Ambiguous, "more than one .rdata pointer to its function");
            slot = at;
        }
        return slot ? Found(slot) : Fail(rebirth_addr::Status::NotFound, "no .rdata pointer to its function");
    }
    return Fail(rebirth_addr::Status::NotFound, "no .rdata section");
}

} // namespace

bool BindAddressMap(void (*log)(const char*)) {
    const auto build = rebirth_addr::current_build();
    if (build != rebirth_addr::Build::Steam_1_005 && build != rebirth_addr::Build::Epic_1_005) return false;
    std::vector<Moved> table;
    char line[256];
    bool complete = true;
    std::uintptr_t base = 0;
    const auto failed = [&](std::size_t rva, const char* what, const rebirth_addr::Result& result) {
        std::snprintf(line, sizeof(line), "Address map: Steam 1.005 %s 0x%zX: %s (%s)\r\n", what, rva,
                      rebirth_addr::status_name(result.status), result.detail);
        log(line);
        complete = false;
    };
    for (const auto& code : kExpectedCode105) {
        const auto result = rebirth_addr::translate_steam_rva(static_cast<std::uint32_t>(code.rva), code.pattern);
        if (!result) {
            failed(code.rva, "code", result);
            continue;
        }
        const std::uint32_t running = rebirth_addr::rva_of(result.address);
        base = result.address - running;
        table.push_back({code.rva, running, true});
    }
    const auto data = [&](std::size_t rva, const char* what, const rebirth_addr::Result& result) {
        if (!result) failed(rva, what, result);
        else table.push_back({rva, rebirth_addr::rva_of(result.address), false});
    };
    for (const auto& global : kGlobals105) data(global.rva, global.name, Global(global));
    for (const auto& slot : kSlots105) {
        const auto code = std::find_if(table.begin(), table.end(),
                                       [&](const Moved& entry) { return entry.code && entry.steam == slot.function; });
        if (code == table.end() || !base) {
            data(slot.rva, slot.name, Fail(rebirth_addr::Status::NotFound, "its function was not translated"));
            continue;
        }
        data(slot.rva, slot.name, SlotOf(base, base + code->running, slot.native));
    }
    std::sort(table.begin(), table.end(), [](const Moved& a, const Moved& b) { return a.steam < b.steam; });
    const std::size_t total = std::size(kExpectedCode105) + std::size(kGlobals105) + std::size(kSlots105);
    std::snprintf(line, sizeof(line), "Address map: %s, %zu of %zu Steam 1.005 addresses verified.\r\n",
                  rebirth_addr::build_name(build), table.size(), total);
    log(line);
    if (!complete) return false;
    moved = std::move(table);
    translating = build == rebirth_addr::Build::Epic_1_005;
    return true;
}

std::size_t MapRva(std::size_t rva) {
    if (!translating) return rva;
    auto next = std::upper_bound(moved.begin(), moved.end(), rva,
                                 [](std::size_t value, const Moved& entry) { return value < entry.steam; });
    if (next == moved.begin()) return rva;
    const auto& entry = *--next;
    // An exact address, or a few bytes into an instruction the table holds (a call's rel32 or end).
    if (entry.steam == rva || (entry.code && rva - entry.steam < 16)) return rva - entry.steam + entry.running;
    return rva; // Not a Steam constant: an RVA read from the running exe (headers, sections).
}

} // namespace rebirth_addresses
