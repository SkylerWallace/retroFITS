#include "RebirthAddresses.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

// The Steam constants key existing callers. Discover the running locations by instruction
// signatures, named registrations and references to other resolved bindings.
namespace rebirth_addresses {
namespace {

struct ExpectedCode {
    std::size_t rva;
    const char* pattern;
    std::size_t offset = 0;
};

constexpr ExpectedCode kExpectedCode105[] = {
#include "SteamExpected105.inc"
};

struct RelatedCode {
    std::size_t rva;
    const char* rule;
};

constexpr RelatedCode kRelatedCode105[] = {
    {steam105::findNamedTextWidget, "PE8 ?? ?? ?? ?? 4C 8B F0 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 8A 54 24 21|@1|?48 89 5C 24 18 48 89 74 24 20 57|Tt"},
    {steam105::findNamedPanel, "PE8 ?? ?? ?? ?? 48 85 C0 74 ?? C5 F8 2F B0 1C 01 00 00|@1|?48 89 5C 24 18 48 89 74 24 20 57|Tt"},
    {steam105::lookupMateria, "PE8 ?? ?? ?? ?? 48 8B 5C 24 28 48 85 DB 74 ?? E8 ?? ?? ?? ?? 44 8B 83 44 01 00 00|@1|?48 89 5C 24 10 48 89 6C 24 18|Tt"},
    {steam105::findChangingRoomBillboard, "PE8 ?? ?? ?? ?? 48 85 C0 74 ?? 40 8A D6 48 8B C8 E8 ?? ?? ?? ?? E8 ?? ?? ?? ??|@1|?48 89 5C 24 18 48 89 74 24 20 57|Tt"},
    {steam105::mergeArmorStats, "PE8 ?? ?? ?? ?? 49 8B D4 48 8B CB E8 ?? ?? ?? ?? 41 B0 0C 66 C7 86 91 20 00 00 00 00|@1|?48 89 5C 24 08 48 89 74 24 20 55 57|Tt"},
    {steam105::switchToPreviousPickerMember, "PE8 ?? ?? ?? ?? 4C 8B 85 70 01 00 00 4C 8B CF 49 8B D7 48 8B CE E8 ?? ?? ?? ??|@1|?48 89 5C 24 08 57|Tt"},
    {steam105::switchPickerMember, "PE8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 41 BC 04 00 00 00 41 3A D4 0F 85 ?? ?? ?? ?? 8B 8E A8 05 00 00|@1|?48 89 5C 24 08 57|Tt"},
    {steam105::switchToNextPickerMember, "PE8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 80 FA 0C|@1|?48 89 5C 24 08 57|Tt"},
    {steam105::equipmentMeasureCategory, "Egame.ui.EquipWindow.Natives|KnOnEquipCategoryMeasureItem|+8|*|?48 89 5C 24 08 48 89 74 24 10 57|Tt"},
    {steam105::getImageWidgetClass, "WUImage|R|-3|?48 8D 05 ?? ?? ?? ?? 4C 8D 0D ?? ?? ?? ?? 48 89 44 24 20 4C 8D 05 ?? ?? ?? ?? 48 8D 15|@1D|?B8 28 00 00 00 E8|Tt"},
    {steam105::getScrollBoxClass, "WUScrollBox|R|-3|?48 8D 05 ?? ?? ?? ?? 4C 8D 0D ?? ?? ?? ?? 48 89 44 24 20 4C 8D 05 ?? ?? ?? ?? 48 8D 15|@1D|?B8 28 00 00 00 E8|Tt"},
    {kFitNative105.placeMenuActor.rva, "PE8 ?? ?? ?? ?? 48 8B 9C 24 60 01 00 00 41 88 45 00 48 81 C4 10 01 00 00 41 5F|@1|?B8 58 00 00 00 E8|Tt"},
};

struct CallSite {
    std::size_t rva;
    std::size_t callee;
    const char* pattern;
};

constexpr CallSite kCallSites105[] = {
    {steam105::pressChangingRoomOutfitSite, steam105::pressChangingRoomOutfit, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {steam105::highlightChangingRoomOutfitSite, steam105::highlightChangingRoomRow, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {steam105::setupChangingRoomOutfitSite, steam105::setupChangingRoomRow, "E8 ?? ?? ?? ?? 48 8B 5C 24 50"},
    {steam105::buildChangingRoomSite, steam105::buildChangingRoom, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {steam105::equipmentPressCategorySite, steam105::equipmentPressCategory, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {steam105::equipmentPressPickerSite, steam105::equipmentPressPicker, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {steam105::equipmentSelectPickerSite, steam105::equipmentSelectPicker, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {steam105::equipmentSetupPickerSite, steam105::equipmentSetupPicker, "E8 ?? ?? ?? ?? 48 8B 5C 24 50"},
    {steam105::setupExpandedStatusRowSite, steam105::setupExpandedStatusRow, "E8 ?? ?? ?? ?? 48 8B 5C 24 50"},
};

// Resolve an instruction reading the global, then decode its RIP-relative operand.
struct ReadGlobal {
    std::size_t rva;
    const char* name;
    std::uint8_t length;
    std::uint8_t displacement;
    const char* pattern;
    std::size_t offset = 0;
    const char* rule = nullptr;
};

constexpr ReadGlobal kGlobals105[] = {
    {steam105::playerGameMode, "PlayerGameMode", 7, 2, "83 3D ?? ?? ?? ?? 0E 48 8D 3D ?? ?? ?? ?? 8B C1"},
    {steam105::accessorySelectAnimationName, "AccessorySelectAnimationName", 7, 3, nullptr, 0, "SAccessorySelect_In|R|-3|?48 8D 15|+7|?48 8D 0D ?? ?? ?? ?? 48 83 C4 28 E9|Tt"},
    {steam105::statusLabelKeys, "StatusLabelKeys", 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 15 ?? ?? ?? ?? 8D 42 12 3B 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 7E ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? C5 FC 10 05 ?? ?? ?? ?? C5 FC 11 01 8B 05 ?? ?? ?? ?? 89 41 20 33 DB"},
    {steam105::previewActorGroup, "PreviewActorGroup", 7, 3, "48 3B 1D ?? ?? ?? ?? 74 ?? E8 ?? ?? ?? ?? 0F B7 CB"},
    {steam105::removeInputKey, "RemoveKey", 7, 3, "48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 E8 ?? ?? ?? ?? 4C 8B C0 48 8D 0D ?? ?? ?? ?? BA 05 00 00 00"},
    {steam105::skeletalMeshClassPointer, "USkeletalMesh class", 7, 3, "48 8B 05 ?? ?? ?? ?? 33 C9 48 85 C0 0F 84 ?? ?? ?? ?? 48 81 C4 88 00 00 00 C3 CC 48 89 5C 24 08 57 B8 60 00 00 00"},
    {steam105::localizationManager, "LocalizationManager", 7, 3, "4C 8B 35 ?? ?? ?? ?? 4D 85 F6 74 ?? 49 8B 06"},
    {steam105::platformFileManager, "PlatformFileManager", 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 1D ?? ?? ?? ?? 48 85 DB 74 ?? 45 84 F6"},
    {steam105::contentMountManager, "ContentMountManager", 7, 3, "48 89 05 ?? ?? ?? ?? 85 FF 74 ?? 0F 1F 80 00 00 00 00"},
    {steam105::pluginManagerReady, "PluginManagerReady", 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 89 35 ?? ?? ?? ??"},
    {steam105::fieldManager, "FieldManager", 7, 3, "48 8B 0D ?? ?? ?? ?? 4C 8D 84 24 10 09 00 00"},
    {steam105::playerGameState, "PlayerGameState", 7, 3, "48 8B 15 ?? ?? ?? ?? 48 8B 82 00 01 00 00 8A 88 91 01 00 00 C6 82 0C 01 00 00 00"},
    // Vtables, by the lea in each class's constructor.
    {steam105::canvasSlotVtable, "CanvasPanelSlot vtable", 7, 3, "48 8D 05 ?? ?? ?? ?? 48 8D 4B 38 48 89 03 E8 ?? ?? ?? ?? 48 89 7B 70"},
    {steam105::sizeBoxSlotVtable, "SizeBoxSlot vtable", 7, 3, "48 8D 05 ?? ?? ?? ?? 48 8D 8B 08 01 00 00 48 89 03 E8 ?? ?? ?? ?? 48 8D 8B 90 01 00 00 E8 ?? ?? ?? ?? C5 F8 10 05 ?? ?? ?? ?? 48 8D 8B B0 01 00 00 C5 FA 7F 83 A0 01 00 00 E8 ?? ?? ?? ?? 48 8D 8B C4 01 00 00 C6 83 C0 01 00 00 02"},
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
    std::uintptr_t base = 0;
    const auto bind = [&](std::size_t key, const char* what, rebirth_addr::Result result) {
        const auto rva = result ? rebirth_addr::rva_of(result.address) : 0;
        if (result && (!rva || (build == rebirth_addr::Build::Steam_1_005 && rva != key))) {
            result = Fail(rebirth_addr::Status::CheckFailed, "resolved address differs from the Steam reference or lies outside the image");
        }
        if (!result) {
            std::snprintf(line, sizeof(line), "Address map: %s 0x%zX: %s (%s)\r\n", what, key,
                          rebirth_addr::status_name(result.status), result.detail);
            log(line);
            return;
        }
        base = result.address - rva;
        table.push_back({key, rva});
    };
    const auto addressOf = [&](std::size_t key) -> std::uintptr_t {
        const auto entry = std::find_if(table.begin(), table.end(), [&](const Moved& binding) {
            return binding.steam == key;
        });
        return entry == table.end() ? 0 : base + entry->running;
    };
    const auto addOffset = [](rebirth_addr::Result result, std::size_t offset) {
        if (result) result.address += offset;
        return result;
    };

    std::vector<const char*> signatures;
    for (const auto& code : kExpectedCode105) signatures.push_back(code.pattern);
    for (const auto& global : kGlobals105) {
        if (global.pattern) signatures.push_back(global.pattern);
    }
    std::vector<rebirth_addr::Result> matches(signatures.size());
    rebirth_addr::scan_batch(signatures.data(), matches.data(), matches.size());

    std::vector<const char*> rules;
    for (const auto& code : kRelatedCode105) rules.push_back(code.rule);
    for (const auto& global : kGlobals105) {
        if (global.rule) rules.push_back(global.rule);
    }
    std::vector<rebirth_addr::Result> related(rules.size());
    rebirth_addr::run_rules(rules.data(), rules.size(), related.data());

    std::size_t signatureIndex = 0;
    std::size_t ruleIndex = 0;
    for (const auto& code : kExpectedCode105) {
        bind(code.rva, "signature", addOffset(matches[signatureIndex++], code.offset));
    }
    for (const auto& code : kRelatedCode105) bind(code.rva, "reference rule", related[ruleIndex++]);
    for (const auto& global : kGlobals105) {
        const auto site = global.rule ? related[ruleIndex++] : addOffset(matches[signatureIndex++], global.offset);
        bind(global.rva, global.name, Global(global, site));
    }

    std::vector<const char*> callPatterns;
    std::vector<std::uintptr_t> callTargets;
    for (const auto& call : kCallSites105) {
        callPatterns.push_back(call.pattern);
        callTargets.push_back(addressOf(call.callee));
    }
    std::vector<rebirth_addr::Result> callSites(callPatterns.size());
    rebirth_addr::scan_batch(callPatterns.data(), callSites.data(), callSites.size(), callTargets.data());
    for (std::size_t i = 0; i < callSites.size(); ++i) {
        bind(kCallSites105[i].rva, "call site", callTargets[i] ? callSites[i] :
             Fail(rebirth_addr::Status::NotFound, "callee did not resolve"));
    }

    for (const auto& slot : kSlots105) {
        const auto function = addressOf(slot.function);
        bind(slot.rva, slot.name, function ? SlotOf(base, function, slot.native) :
             Fail(rebirth_addr::Status::NotFound, "callback function did not resolve"));
    }
    std::sort(table.begin(), table.end(), [](const Moved& a, const Moved& b) { return a.steam < b.steam; });
    const std::size_t total = std::size(kExpectedCode105) + std::size(kRelatedCode105) + std::size(kGlobals105) +
        std::size(kCallSites105) + std::size(kSlots105);
    std::snprintf(line, sizeof(line), "Address map: %s, %zu of %zu runtime bindings verified.\r\n",
                  rebirth_addr::build_name(build), table.size(), total);
    log(line);
    if (table.size() != total) return false;
    if (std::adjacent_find(table.begin(), table.end(), [](const Moved& a, const Moved& b) {
            return a.steam == b.steam;
        }) != table.end()) {
        log("Address map: duplicate binding key.\r\n");
        return false;
    }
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
