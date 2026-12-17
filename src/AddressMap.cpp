#include "RebirthAddresses.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

namespace rebirth_addresses {
namespace {

struct ExpectedCode {
    Binding key;
    const char* pattern;
    std::size_t offset = 0;
};

constexpr ExpectedCode kExpectedCode105[] = {
#include "SteamExpected105.inc"
};

struct RelatedCode {
    Binding key;
    const char* rule;
};

constexpr RelatedCode kRelatedCode105[] = {
    {Binding::calculateAffinities, "PE8 ?? ?? ?? ?? C5 FA 10 45 1C 8B 45 18 48 8D 4D 20 41 BF 04 00 00 00 89 86 54 01 00 00 C5 FA 11 86 58 01 00 00|@1|?48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56|Tt"},
    {Binding::findNamedTextWidget, "PE8 ?? ?? ?? ?? 4C 8B F0 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 8A 54 24 21|@1|?48 89 5C 24 18 48 89 74 24 20 57|Tt"},
    {Binding::findNamedPanel, "PE8 ?? ?? ?? ?? 48 85 C0 74 ?? C5 F8 2F B0 1C 01 00 00|@1|?48 89 5C 24 18 48 89 74 24 20 57|Tt"},
    {Binding::lookupMateria, "PE8 ?? ?? ?? ?? 48 8B 5C 24 28 48 85 DB 74 ?? E8 ?? ?? ?? ?? 44 8B 83 44 01 00 00|@1|?48 89 5C 24 10 48 89 6C 24 18|Tt"},
    {Binding::findChangingRoomBillboard, "PE8 ?? ?? ?? ?? 48 85 C0 74 ?? 40 8A D6 48 8B C8 E8 ?? ?? ?? ?? E8 ?? ?? ?? ??|@1|?48 89 5C 24 18 48 89 74 24 20 57|Tt"},
    {Binding::mergeArmorStats, "PE8 ?? ?? ?? ?? 49 8B D4 48 8B CB E8 ?? ?? ?? ?? 41 B0 0C 66 C7 86 91 20 00 00 00 00|@1|?48 89 5C 24 08 48 89 74 24 20 55 57|Tt"},
    {Binding::switchToPreviousPickerMember, "PE8 ?? ?? ?? ?? 4C 8B 85 70 01 00 00 4C 8B CF 49 8B D7 48 8B CE E8 ?? ?? ?? ??|@1|?48 89 5C 24 08 57|Tt"},
    {Binding::switchPickerMember, "PE8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 41 BC 04 00 00 00 41 3A D4 0F 85 ?? ?? ?? ?? 8B 8E A8 05 00 00|@1|?48 89 5C 24 08 57|Tt"},
    {Binding::switchToNextPickerMember, "PE8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 80 FA 0C|@1|?48 89 5C 24 08 57|Tt"},
    {Binding::equipmentMeasureCategory, "Egame.ui.EquipWindow.Natives|KnOnEquipCategoryMeasureItem|+8|*|?48 89 5C 24 08 48 89 74 24 10 57|Tt"},
    {Binding::getImageWidgetClass, "WUImage|R|-3|?48 8D 05 ?? ?? ?? ?? 4C 8D 0D ?? ?? ?? ?? 48 89 44 24 20 4C 8D 05 ?? ?? ?? ?? 48 8D 15|@1D|?B8 28 00 00 00 E8|Tt"},
    {Binding::getScrollBoxClass, "WUScrollBox|R|-3|?48 8D 05 ?? ?? ?? ?? 4C 8D 0D ?? ?? ?? ?? 48 89 44 24 20 4C 8D 05 ?? ?? ?? ?? 48 8D 15|@1D|?B8 28 00 00 00 E8|Tt"},
    {Binding::placeMenuActor, "PE8 ?? ?? ?? ?? 48 8B 9C 24 60 01 00 00 41 88 45 00 48 81 C4 10 01 00 00 41 5F|@1|?B8 58 00 00 00 E8|Tt"},
};

struct CallSite {
    Binding key;
    Binding callee;
    const char* pattern;
};

constexpr CallSite kCallSites105[] = {
    {Binding::spawnCompanionActorSite, Binding::spawnPartyActor, "E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84 ?? ?? ?? ?? 48 8D 98 78 01 00 00"},
    {Binding::pressChangingRoomOutfitSite, Binding::pressChangingRoomOutfit, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {Binding::highlightChangingRoomOutfitSite, Binding::highlightChangingRoomRow, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {Binding::setupChangingRoomOutfitSite, Binding::setupChangingRoomRow, "E8 ?? ?? ?? ?? 48 8B 5C 24 50"},
    {Binding::buildChangingRoomSite, Binding::buildChangingRoom, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {Binding::equipmentPressCategorySite, Binding::equipmentPressCategory, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {Binding::equipmentPressPickerSite, Binding::equipmentPressPicker, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {Binding::equipmentSelectPickerSite, Binding::equipmentSelectPicker, "E8 ?? ?? ?? ?? 48 8B 5C 24 40"},
    {Binding::equipmentSetupPickerSite, Binding::equipmentSetupPicker, "E8 ?? ?? ?? ?? 48 8B 5C 24 50"},
    {Binding::setupExpandedStatusRowSite, Binding::setupExpandedStatusRow, "E8 ?? ?? ?? ?? 48 8B 5C 24 50"},
};

// Resolve an instruction reading the global, then decode its RIP-relative operand.
struct ReadGlobal {
    Binding key;
    std::uint8_t length;
    std::uint8_t displacement;
    const char* pattern;
    std::size_t offset = 0;
    const char* rule = nullptr;
};

constexpr ReadGlobal kGlobals105[] = {
    {Binding::playerGameMode, 7, 2, "83 3D ?? ?? ?? ?? 0E 48 8D 3D ?? ?? ?? ?? 8B C1"},
    {Binding::accessorySelectAnimationName, 7, 3, nullptr, 0, "SAccessorySelect_In|R|-3|?48 8D 15|+7|?48 8D 0D ?? ?? ?? ?? 48 83 C4 28 E9|Tt"},
    {Binding::statusLabelKeys, 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 15 ?? ?? ?? ?? 8D 42 12 3B 05 ?? ?? ?? ?? 89 05 ?? ?? ?? ?? 7E ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? C5 FC 10 05 ?? ?? ?? ?? C5 FC 11 01 8B 05 ?? ?? ?? ?? 89 41 20 33 DB"},
    {Binding::previewActorGroup, 7, 3, "48 3B 1D ?? ?? ?? ?? 74 ?? E8 ?? ?? ?? ?? 0F B7 CB"},
    {Binding::removeInputKey, 7, 3, "48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 20 E8 ?? ?? ?? ?? 4C 8B C0 48 8D 0D ?? ?? ?? ?? BA 05 00 00 00"},
    {Binding::skeletalMeshClassPointer, 7, 3, "48 8B 05 ?? ?? ?? ?? 33 C9 48 85 C0 0F 84 ?? ?? ?? ?? 48 81 C4 88 00 00 00 C3 CC 48 89 5C 24 08 57 B8 60 00 00 00"},
    {Binding::localizationManager, 7, 3, "4C 8B 35 ?? ?? ?? ?? 4D 85 F6 74 ?? 49 8B 06"},
    {Binding::platformFileManager, 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 1D ?? ?? ?? ?? 48 85 DB 74 ?? 45 84 F6"},
    {Binding::contentMountManager, 7, 3, "48 89 05 ?? ?? ?? ?? 85 FF 74 ?? 0F 1F 80 00 00 00 00"},
    {Binding::pluginManagerReady, 7, 3, "48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 89 35 ?? ?? ?? ??"},
    {Binding::fieldManager, 7, 3, "48 8B 0D ?? ?? ?? ?? 4C 8D 84 24 10 09 00 00"},
    {Binding::playerGameState, 7, 3, "48 8B 15 ?? ?? ?? ?? 48 8B 82 00 01 00 00 8A 88 91 01 00 00 C6 82 0C 01 00 00 00"},
    // Vtables, by the lea in each class's constructor.
    {Binding::canvasSlotVtable, 7, 3, "48 8D 05 ?? ?? ?? ?? 48 8D 4B 38 48 89 03 E8 ?? ?? ?? ?? 48 89 7B 70"},
    {Binding::sizeBoxSlotVtable, 7, 3, "48 8D 05 ?? ?? ?? ?? 48 8D 8B 08 01 00 00 48 89 03 E8 ?? ?? ?? ?? 48 8D 8B 90 01 00 00 E8 ?? ?? ?? ?? C5 F8 10 05 ?? ?? ?? ?? 48 8D 8B B0 01 00 00 C5 FA 7F 83 A0 01 00 00 E8 ?? ?? ?? ?? 48 8D 8B C4 01 00 00 C6 83 C0 01 00 00 02"},
};

// Find the callback's pointer in .rdata after resolving its function.
struct FunctionSlot {
    Binding key;
    Binding function;
    const char* native;  // for a natives entry ({name, exec}): the name its pointer before the slot reads
};

constexpr FunctionSlot kSlots105[] = {
    {Binding::changingRoomKeyDownSlot, Binding::changingRoomKeyDown, nullptr},
    {Binding::equipmentKeyDownSlot, Binding::equipmentKeyDown, nullptr},
    {Binding::shopSetQuantitySlot, Binding::setShopPurchaseQuantity, nullptr},
    {Binding::shopCheckAffordabilitySlot, Binding::shopCheckAffordability, nullptr},
    {Binding::shopCommitPurchaseSlot, Binding::commitShopPurchase, nullptr},
    {Binding::equipmentMeasureCategorySlot, Binding::equipmentMeasureCategory,
     "OnEquipCategoryMeasureItem"},
};

using BindingTable = std::array<std::uintptr_t, static_cast<std::size_t>(Binding::count)>;
BindingTable bindings;
void (*bindingLog)(const char*) = nullptr;

std::size_t Index(Binding binding) {
    return static_cast<std::size_t>(binding);
}

const char* Name(Binding binding) {
    constexpr const char* names[] = {
        "none",
#define REBIRTH_BINDING(name) #name,
#include "RebirthBindingNames.inc"
#undef REBIRTH_BINDING
    };
    return names[Index(binding)];
}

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
                if (name < base || name >= image_end || native_size > image_end - name) continue;
                if (std::memcmp(reinterpret_cast<const void*>(name), native, native_size) != 0) continue;
            }
            if (slot) return Fail(rebirth_addr::Status::Ambiguous, "more than one .rdata pointer to its function");
            slot = at;
        }
        return slot ? Found(slot) : Fail(rebirth_addr::Status::NotFound, "no .rdata pointer to its function");
    }
    return Fail(rebirth_addr::Status::NotFound, "no .rdata section");
}

constexpr ExpectedCode kExpectedCode104[] = {
#define RF104_CODE(name, pattern, offset) {Binding::name, pattern, offset},
#include "SteamExpected104.inc"
#undef RF104_CODE
};

constexpr ReadGlobal kGlobals104[] = {
#define RF104_GLOBAL(name, pattern, offset, length, displacement) {Binding::name, length, displacement, pattern, offset},
#include "SteamExpected104.inc"
#undef RF104_GLOBAL
};

constexpr RelatedCode kRelatedCode104[] = {
#define RF104_RELATED(name, rule) {Binding::name, rule},
#include "SteamExpected104.inc"
#undef RF104_RELATED
};

constexpr CallSite kCallSites104[] = {
#define RF104_CALL(name, callee, pattern) {Binding::name, Binding::callee, pattern},
#include "SteamExpected104.inc"
#undef RF104_CALL
};

constexpr FunctionSlot kSlots104[] = {
#define RF104_SLOT(name, function, native) {Binding::name, Binding::function, native},
#include "SteamExpected104.inc"
#undef RF104_SLOT
};

template<class Code, class Globals, class Related, class Calls, class Slots>
bool ResolveBindings(const Code& code, const Globals& globals, const Related& relatedCode,
                     const Calls& calls, const Slots& slots, const char* layout, void (*log)(const char*), bool hosted=false) {
    BindingTable table{};
    char line[256];
    std::uintptr_t base = 0;
    std::size_t resolved = 0, hostRoutes = 0;
    const auto bind = [&](Binding key, rebirth_addr::Result result) {
        const auto rva = result ? rebirth_addr::rva_of(result.address) : 0;
        if (result && !rva) {
            result = Fail(rebirth_addr::Status::CheckFailed, "resolved address lies outside the image");
        }
        if (result && table[Index(key)]) {
            result = Fail(rebirth_addr::Status::CheckFailed, "duplicate binding name");
        }
        if (!result) {
            std::snprintf(line, sizeof(line), "Address map: %s: %s (%s)\r\n",
                          Name(key), rebirth_addr::status_name(result.status), result.detail);
            log(line);
            return;
        }
        base = result.address - rva;
        table[Index(key)] = result.address;
        ++resolved;
    };
    const auto addOffset = [](rebirth_addr::Result result, std::size_t offset) {
        if (result) result.address += offset;
        return result;
    };

    std::vector<const char*> signatures;
    for (const auto& entry : code) signatures.push_back(entry.pattern);
    for (const auto& global : globals) {
        if (global.pattern) signatures.push_back(global.pattern);
    }
    std::vector<rebirth_addr::Result> matches(signatures.size());
    rebirth_addr::scan_batch(signatures.data(), matches.data(), matches.size());

    std::vector<const char*> rules;
    for (const auto& entry : relatedCode) rules.push_back(entry.rule);
    for (const auto& global : globals) {
        if (global.rule) rules.push_back(global.rule);
    }
    std::vector<rebirth_addr::Result> related(rules.size());
    rebirth_addr::run_rules(rules.data(), rules.size(), related.data());

    std::size_t signatureIndex = 0;
    std::size_t ruleIndex = 0;
    for (const auto& entry : code) {
        const auto match=matches[signatureIndex++];
        // reFramework has already installed these routes before preMount.
        // They remain unbound and are never used by the hosted client.
        if (hosted && (entry.key==Binding::nativeOutfitMountSite || entry.key==Binding::mountLooseStockOutfitSite)) {
            ++hostRoutes;
            continue;
        }
        bind(entry.key, addOffset(match, entry.offset));
    }
    for (const auto& entry : relatedCode) bind(entry.key, related[ruleIndex++]);
    for (const auto& global : globals) {
        const auto site = global.rule ? related[ruleIndex++] : addOffset(matches[signatureIndex++], global.offset);
        bind(global.key, Global(global, site));
    }

    std::vector<const char*> callPatterns;
    std::vector<std::uintptr_t> callTargets;
    for (const auto& call : calls) {
        callPatterns.push_back(call.pattern);
        callTargets.push_back(table[Index(call.callee)]);
    }
    std::vector<rebirth_addr::Result> callSites(callPatterns.size());
    rebirth_addr::scan_batch(callPatterns.data(), callSites.data(), callSites.size(), callTargets.data());
    for (std::size_t i = 0; i < callSites.size(); ++i) {
        bind(calls[i].key, callTargets[i] ? callSites[i] :
             Fail(rebirth_addr::Status::NotFound, "callee did not resolve"));
    }

    for (const auto& slot : slots) {
        const auto function = table[Index(slot.function)];
        bind(slot.key, function ? SlotOf(base, function, slot.native) :
             Fail(rebirth_addr::Status::NotFound, "callback function did not resolve"));
    }
    const std::size_t total = std::size(code) + std::size(relatedCode) + std::size(globals) +
        std::size(calls) + std::size(slots) - hostRoutes;
    std::snprintf(line, sizeof(line), "Address map: Rebirth %s layout, %zu of %zu runtime bindings verified.\r\n",
                  layout, resolved, total);
    log(line);
    if (resolved != total) return false;
    bindings = table;
    return true;
}

} // namespace

bool BindAddressMap(RuntimeLayout layout, void (*log)(const char*), bool hosted) {
    bindings = {};
    bindingLog = log;
    if (layout == RuntimeLayout::Rebirth104) {
        return ResolveBindings(kExpectedCode104, kGlobals104, kRelatedCode104, kCallSites104, kSlots104, "1.004", log, hosted);
    }
    return ResolveBindings(kExpectedCode105, kGlobals105, kRelatedCode105, kCallSites105, kSlots105, "1.005", log, hosted);
}

std::uintptr_t FindBinding(Binding binding) {
    return bindings[Index(binding)];
}

void* RequireBinding(Binding binding) {
    if (const auto address = FindBinding(binding)) return reinterpret_cast<void*>(address);
    if (bindingLog) {
        char line[128];
        std::snprintf(line, sizeof(line), "Address map: missing required binding %s.\r\n", Name(binding));
        bindingLog(line);
    }
    throw MissingBinding{};
}

} // namespace rebirth_addresses
