#include "RebirthAddresses.h"
#include "third_party/rebirth_addr/rebirth_addr.h"

#include <algorithm>
#include <cstdio>
#include <vector>

// Steam 1.005 RVAs on the Epic Games Store 1.005 copy, through the FFVII Rebirth address map
// (third_party/rebirth_addr). Code is translated by the map's code layout and checked against the
// bytes the Steam build has there; globals and vtable slots go by name. Steam passes through.
namespace rebirth_addresses {
namespace {

struct ExpectedCode {
    std::size_t rva;
    const char* pattern;
};

constexpr ExpectedCode kExpectedCode105[] = {
#include "SteamExpected105.inc"
};

struct NamedData {
    std::size_t rva;
    const char* name;
};

constexpr NamedData kNamedData105[] = {
    {steam105::canvasSlotVtable, "game.ui.CanvasPanelSlot.vtable"},
    {steam105::sizeBoxSlotVtable, "game.ui.SizeBoxSlot.vtable"},
    {steam105::equipmentKeyDownSlot, "game.ui.EquipWindow.vtable.KeyDown"},
    {steam105::shopSetQuantitySlot, "game.ui.ShopWindow.vtable.SetPurchaseQuantity"},
    {steam105::shopCheckAffordabilitySlot, "game.ui.ShopWindow.vtable.CheckAffordability"},
    {steam105::shopCommitPurchaseSlot, "game.ui.ShopWindow.vtable.CommitPurchase"},
    {steam105::equipmentMeasureCategorySlot, "game.ui.EquipWindow.Natives.MeasureCategory"},
    {steam105::playerGameMode, "game.PlayerGameMode"},
    {steam105::accessorySelectAnimationName, "game.ui.AccessorySelectAnimationName"},
    {steam105::statusLabelKeys, "game.ui.StatusLabelKeys"},
    {steam105::previewActorGroup, "game.menu.PreviewActorGroup"},
    {steam105::removeInputKey, "game.input.RemoveKey"},
    {steam105::skeletalMeshClassPointer, "ue.USkeletalMesh.StaticClassPtr"},
    {steam105::localizationManager, "game.LocalizationManager"},
    {steam105::platformFileManager, "ue.PlatformFileManager"},
    {steam105::contentMountManager, "ue.ContentMountManager"},
    {steam105::pluginManagerReady, "ue.PluginManagerReady"},
    {steam105::fieldManager, "game.FieldManager"},
    {steam105::playerGameState, "game.fieldload.Root"},
};

struct Moved {
    std::size_t steam;
    std::size_t running;
    bool code;
};

std::vector<Moved> moved;
bool translating = false;

} // namespace

bool BindAddressMap(void (*log)(const char*)) {
    const auto build = rebirth_addr::current_build();
    if (build != rebirth_addr::Build::Steam_1_005 && build != rebirth_addr::Build::Epic_1_005) return false;
    std::vector<Moved> table;
    char line[256];
    bool complete = true;
    const auto failed = [&](std::size_t rva, const char* what, const rebirth_addr::Result& result) {
        std::snprintf(line, sizeof(line), "Address map: Steam 1.005 %s 0x%zX: %s (%s)\r\n", what, rva,
                      rebirth_addr::status_name(result.status), result.detail);
        log(line);
        complete = false;
    };
    for (const auto& code : kExpectedCode105) {
        const auto result = rebirth_addr::translate_steam_rva(static_cast<std::uint32_t>(code.rva), code.pattern);
        if (!result) failed(code.rva, "code", result);
        else table.push_back({code.rva, rebirth_addr::rva_of(result.address), true});
    }
    for (const auto& data : kNamedData105) {
        const auto result = rebirth_addr::resolve(data.name);
        if (!result) failed(data.rva, data.name, result);
        else table.push_back({data.rva, rebirth_addr::rva_of(result.address), false});
    }
    std::sort(table.begin(), table.end(), [](const Moved& a, const Moved& b) { return a.steam < b.steam; });
    std::snprintf(line, sizeof(line), "Address map: %s, %zu of %zu Steam 1.005 addresses verified.\r\n",
                  rebirth_addr::build_name(build), table.size(), std::size(kExpectedCode105) + std::size(kNamedData105));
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
