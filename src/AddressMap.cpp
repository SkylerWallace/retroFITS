#include "RebirthAddresses.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

// The existing Steam constants key the bindings. Discover each migrated binding by a unique
// instruction signature, then decode globals and locate callback slots from the resolved code.
// Bindings without a unique signature still require the explicit 1.005 layout map.
namespace rebirth_addresses {
namespace {

struct ExpectedCode {
    std::size_t rva;
    const char* pattern;
    bool discover = false;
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
    bool discover = false;
};

constexpr ReadGlobal kGlobals105[] = {
    {steam105::playerGameMode, "PlayerGameMode", 0x00800029, 7, 2, "83 3D ?? ?? ?? ?? 0E 48 8D 3D ?? ?? ?? ?? 8B C1", true},
    {steam105::accessorySelectAnimationName, "AccessorySelectAnimationName", 0x004772FA, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::statusLabelKeys, "StatusLabelKeys", 0x004A9A8E, 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 15 ?? ?? ?? ?? 8D 42 12 3B 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 7E ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? C5 FC 10 05 ?? ?? ?? ?? C5 FC 11 01 8B 05 ?? ?? ?? ?? 89 41 20 33 DB", true},
    {steam105::previewActorGroup, "PreviewActorGroup", 0x0052353A, 7, 3, "48 8D 0D ?? ?? ?? ??"},
    {steam105::removeInputKey, "RemoveKey", 0x004EA807, 7, 3, "48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 E8 ?? ?? ?? ?? 4C 8B C0 48 8D 0D ?? ?? ?? ?? BA 05 00 00 00", true},
    {steam105::skeletalMeshClassPointer, "USkeletalMesh class", 0x0167B33D, 7, 3, "48 8B 05 ?? ?? ?? ??"},
    {steam105::localizationManager, "LocalizationManager", 0x01122044, 7, 3, "4C 8B 35 ?? ?? ?? ?? 4D 85 F6 74 ?? 49 8B 06", true},
    {steam105::platformFileManager, "PlatformFileManager", 0x009F0F27, 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 1D ?? ?? ?? ?? 48 85 DB 74 ?? 45 84 F6", true},
    {steam105::contentMountManager, "ContentMountManager", 0x0246F28E, 7, 3, "48 89 05 ?? ?? ?? ?? 85 FF 74 ?? 0F 1F 80 00 00 00 00", true},
    {steam105::pluginManagerReady, "PluginManagerReady", 0x0246F3F0, 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 89 35 ?? ?? ?? ??", true},
    {steam105::fieldManager, "FieldManager", 0x007A7796, 7, 3, "48 8B 0D ?? ?? ?? ?? 4C 8D 84 24 10 09 00 00", true},
    {steam105::playerGameState, "PlayerGameState", 0x00DCE443, 7, 3, "48 8B 15 ?? ?? ?? ?? 48 8B 82 00 01 00 00 8A 88 91 01 00 00 C6 82 0C 01 00 00 00", true},
    // Vtables, by the lea in each class's constructor.
    {steam105::canvasSlotVtable, "CanvasPanelSlot vtable", 0x008890AC, 7, 3, "48 8D 05 ?? ?? ?? ?? 48 8D 4B 38 48 89 03 E8 ?? ?? ?? ?? 48 89 7B 70", true},
    {steam105::sizeBoxSlotVtable, "SizeBoxSlot vtable", 0x00888E73, 7, 3, "48 8D 05 ?? ?? ?? ?? 48 8D 8B 08 01 00 00 48 89 03 E8 ?? ?? ?? ?? 48 8D 8B 90 01 00 00 E8 ?? ?? ?? ?? C5 F8 10 05 ?? ?? ?? ?? 48 8D 8B B0 01 00 00 C5 FA 7F 83 A0 01 00 00 E8 ?? ?? ?? ?? 48 8D 8B C4 01 00 00 C6 83 C0 01 00 00 02", true},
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
};

std::vector<Moved> moved;
bool translating = false;
void (*bindingLog)(const char*) = nullptr;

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
rebirth_addr::Result Global(const ReadGlobal& global, const rebirth_addr::Result& site) {
    if (!site) return site;
    std::int32_t displacement = 0;
    std::memcpy(&displacement, reinterpret_cast<const void*>(site.address + global.displacement), sizeof(displacement));
    const auto target = site.address + global.length + displacement;
    if (!rebirth_addr::rva_of(target)) {
        return Fail(rebirth_addr::Status::CheckFailed, "referenced address lies outside the image");
    }
    return Found(target);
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
    std::vector<const char*> signatures;
    for (const auto& code : kExpectedCode105) {
        if (code.discover) signatures.push_back(code.pattern);
    }
    for (const auto& global : kGlobals105) {
        if (global.discover) signatures.push_back(global.pattern);
    }
    std::vector<rebirth_addr::Result> matches(signatures.size());
    rebirth_addr::scan_batch(signatures.data(), matches.data(), matches.size());
    std::size_t discovery = 0;
    const auto resolve = [&](std::uint32_t rva, const char* pattern, bool discover) {
        if (!discover) return rebirth_addr::translate_steam_rva(rva, pattern);
        const auto result = matches[discovery++];
        if (result && build == rebirth_addr::Build::Steam_1_005 && rebirth_addr::rva_of(result.address) != rva) {
            return Fail(rebirth_addr::Status::CheckFailed, "signature matched the wrong Steam reference");
        }
        return result;
    };
    const auto failed = [&](std::size_t rva, const char* what, const rebirth_addr::Result& result) {
        std::snprintf(line, sizeof(line), "Address map: Steam 1.005 %s 0x%zX: %s (%s)\r\n", what, rva,
                      rebirth_addr::status_name(result.status), result.detail);
        log(line);
        complete = false;
    };
    for (const auto& code : kExpectedCode105) {
        const auto result = resolve(static_cast<std::uint32_t>(code.rva), code.pattern, code.discover);
        if (!result) {
            failed(code.rva, "code", result);
            continue;
        }
        const std::uint32_t running = rebirth_addr::rva_of(result.address);
        base = result.address - running;
        table.push_back({code.rva, running});
    }
    const auto data = [&](std::size_t rva, const char* what, const rebirth_addr::Result& result) {
        if (!result) failed(rva, what, result);
        else table.push_back({rva, rebirth_addr::rva_of(result.address)});
    };
    for (const auto& global : kGlobals105) {
        data(global.rva, global.name, Global(global, resolve(global.site, global.pattern, global.discover)));
    }
    for (const auto& slot : kSlots105) {
        const auto code = std::find_if(table.begin(), table.end(),
                                       [&](const Moved& entry) { return entry.steam == slot.function; });
        if (code == table.end() || !base) {
            data(slot.rva, slot.name, Fail(rebirth_addr::Status::NotFound, "its function was not translated"));
            continue;
        }
        data(slot.rva, slot.name, SlotOf(base, base + code->running, slot.native));
    }
    std::sort(table.begin(), table.end(), [](const Moved& a, const Moved& b) { return a.steam < b.steam; });
    const std::size_t total = std::size(kExpectedCode105) + std::size(kGlobals105) + std::size(kSlots105);
    std::snprintf(line, sizeof(line), "Address map: %s, %zu of %zu bindings verified (%zu runtime signatures).\r\n",
                  rebirth_addr::build_name(build), table.size(), total, matches.size());
    log(line);
    if (!complete) return false;
    moved = std::move(table);
    bindingLog = log;
    translating = build == rebirth_addr::Build::Epic_1_005;
    return true;
}

std::size_t MapRva(std::size_t rva) {
    if (!translating) return rva;
    const auto entry = std::lower_bound(moved.begin(), moved.end(), rva,
                                       [](const Moved& item, std::size_t value) { return item.steam < value; });
    if (entry != moved.end() && entry->steam == rva) return entry->running;
    char line[128];
    std::snprintf(line, sizeof(line), "Address map: missing required Epic binding for 0x%zX.\r\n", rva);
    bindingLog(line);
    throw MissingEpicBinding{};
}

} // namespace rebirth_addresses
