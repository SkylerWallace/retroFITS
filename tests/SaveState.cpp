#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/ShopOwnership.h"
#include "../src/WeaponInventory.h"
#include "../src/OutfitAppearance.h"
#include "../src/OutfitRefresh.h"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

static void CheckEffectRefresh() {
    using namespace fits_shop;
    int first{}, other{};
    const outfit_effects::RefreshInputs applied{&first, 1, EffectRevision(), 10, 0, 10};
    auto next = applied;
    assert(applied.Unchanged(next));
    ++next.editorRevision;
    assert(applied.SameCharacter(next) && !applied.Unchanged(next));
    next = applied;
    next.storySpec = 12; // Same native outfit, different flashback definition.
    assert(!applied.Unchanged(next));
    next = applied;
    next.spec = 11;
    assert(!applied.Unchanged(next));
    next = applied;
    next.custom = 2;
    assert(!applied.Unchanged(next));
    next = applied;
    next.playerState = &other;
    assert(!applied.SameCharacter(next) && !applied.Unchanged(next));
    next = applied;
    ++next.generation;
    assert(!applied.SameCharacter(next) && !applied.Unchanged(next));

    const auto key = OutfitKey("vanilla:fixture");
    AwardOutfitAp(key, 0);
    assert(EffectRevision() == applied.effectRevision);
    AwardOutfitAp(key, 1);
    next = applied;
    next.effectRevision = EffectRevision();
    assert(applied.SameCharacter(next) && !applied.Unchanged(next));
    ToggleModifiers(0);
    assert(EffectRevision() != next.effectRevision && ModifiersDisabled(0));
    const auto toggled = EffectRevision();
    Reset();
    assert(EffectRevision() != toggled && !ModifiersDisabled(0) && !OutfitAp(key));
}

int main() {
    namespace fs = std::filesystem;
    using namespace fits_shop;
    // Redirect only this process. Never use the player's ownership files.
    const auto root = fs::absolute("build") / ("save-test-" + std::to_string(GetCurrentProcessId()) +
                                               "-" + std::to_string(GetTickCount64()));
    if (!fs::create_directory(root) || !SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str())) return 1;
    CheckEffectRefresh();
    constexpr int size = 0xE4320 + 16;
    std::vector<std::byte> snapshot(size);
    const int length = size - 16;
    std::memcpy(snapshot.data() + 8, &length, sizeof length);
    std::memcpy(snapshot.data() + 16, "RESDRESDRESDRESD", 16);
    const auto key = OutfitKey("fixture");
    WeaponEquipment gear{}, active{};
    gear[2] = OutfitKey("gear");
    WeaponSkins skins{};
    skins[2] = OutfitKey("skin");
    skins[player_roster::zack] = OutfitKey("zack-sword");
    skins[player_roster::sephiroth] = OutfitKey("sephiroth-sword");
    static_assert(gear.size() == 7 && skins.size() == 9);
    int paid = 0;
    auto pay = [&](int price) { paid += price; return true; };
    assert(Purchase(key, pay, 50));
    assert(!Purchase(key, pay, 50) && paid == 50);
    const auto unlock = OutfitKey("weapon-unlock:fixture:W_TSW_0101:flag");
    RememberUnlock(unlock);
    AwardOutfitAp(key, 2);
    AwardOutfitAp(key, 3);
    ToggleModifiers(2);
    Save(snapshot.data(), size, L"SlotA", {key}, skins, gear);
    Reset();
    assert(!IsOwned(key) && !ModifiersDisabled(2) && !OutfitAp(key));
    AwardOutfitAp(key, 10);
    Save(snapshot.data(), size, L"SlotB", {}, {}, {});
    WeaponSkins loaded{};
    auto load = [&](const wchar_t* slot) {
        const auto revision = EffectRevision();
        auto result = Load(snapshot.data(), size, slot, loaded, active);
        assert(EffectRevision() != revision);
        return result;
    };
    assert(load(L"slota").count(key) && IsOwned(key) && ModifiersDisabled(2));
    assert(IsOwned(unlock));
    assert(loaded == skins && active == gear && OutfitAp(key) == 5);
    assert(load(L"SlotB").empty() && loaded == WeaponSkins{} && active == WeaponEquipment{} && !IsOwned(key));
    assert(!ModifiersDisabled(2) && OutfitAp(key) == 10);
    assert(!IsOwned(unlock));
    snapshot.back() = std::byte{1};
    assert(load(L"SlotB").empty() && !OutfitAp(key));
    snapshot.back() = std::byte{};
    assert(load(L"SlotB").empty() && OutfitAp(key) == 10);
    Save(snapshot.data(), size, L"", {key}, skins, {});
    assert(load(L"Legacy").count(key) && loaded == skins && active == WeaponEquipment{});
    Reset();
    Save(snapshot.data(), size, L"Legacy", {}, {}, {});
    assert(load(L"Legacy").empty() && !OutfitAp(key));
    Save(snapshot.data(), size, L"GearOnly", {}, {}, gear);
    assert(load(L"GearOnly").empty() && active == gear && loaded == WeaponSkins{});
    WeaponLoadouts skills{{key, "640-"}, {OutfitKey("second-item"), "1-9-"}}, restored;
    Save(snapshot.data(), size, L"Skills", {}, {}, gear, skills);
    Load(snapshot.data(), size, L"Skills", loaded, active, &restored);
    assert(active == gear && restored == skills);
    Load(snapshot.data(), size, L"GearOnly", loaded, active, &restored);
    assert(restored.empty());
    Save(snapshot.data(), size, L"GearOnly", {}, {}, {});
    assert(load(L"GearOnly").empty() && active == WeaponEquipment{});
    // Save the stock fallback, then reload the same mod with a new transient ID.
    // The sidecar must match the cleaned snapshot and keep skill positions.
    {
        using namespace weapon_data;
        auto buffer = snapshot;
        auto* bytes = buffer.data();
        Write(bytes+0x24, length);
        Write(bytes+0xcc, 300000);
        for (int i=0; i<128; ++i) {
            auto* item = bytes+0x5fa68+i*32;
            auto* upgrade = bytes+0xb3a68+i*96;
            Write(item, i ? 0xff0000 : 0x30000);
            Write(item+4, 300000+i);
            Write(item+8, i ? -1 : 1001);
            Write(upgrade, i ? -1 : 300000);
            Write(upgrade+4, i ? -1 : 1001);
            std::memset(upgrade+16, 0xff, 32);
        }
        const auto vanilla = buffer;
        Inventory inventory;
        assert(inventory.Bind(bytes, buffer.size()));
        Registration row{nullptr, OutfitKey("weapon:fixture:0:one"), "", 0, 1801};
        assert(inventory.Grant(row, 0, {}, {}));
        Write(bytes+0xcc, 300127);
        Write(bytes+0xb3a68+127*96+16, SkillKey(row.unique, 3));
        WeaponEquipment selected{};
        WeaponLoadouts choices;
        assert(inventory.Extract(row, 0, selected, choices));
        assert(buffer == vanilla && choices.at(row.identity) == "3---");
        RememberUnlock(unlock);
        Save(bytes, size, L"Mod", {}, skins, selected, choices);
        Reset();
        Load(bytes, size, L"Mod", loaded, active, &restored);
        assert(IsOwned(unlock) && loaded == skins && active == selected && restored == choices);
        row.unique = 1827;
        assert(inventory.Grant(row, 0, active, restored));
        assert(Read<int>(bytes+0xcc) == 300127);
        assert(Read<unsigned>(bytes+0xb3a68+127*96+16) == SkillKey(row.unique, 3));
        assert(!inventory.Contains(1801));
    }
    // A nonstandard FIT stays equipped while the standard appearance supplies gloves.
    {
        using namespace outfit_appearance;
        Wardrobe<player_roster::outfitCount> wardrobe;
        const auto player = player_roster::tifa;
        const Choice standard{200}, beach{208, 1};
        const auto gloves = [&](bool menu) {
            return NeedsStandardGloves(wardrobe.Visible(player, beach, menu), standard.spec, false);
        };
        assert(!gloves(false));
        wardrobe.PreviewLook(player, standard);
        assert(gloves(true) && !gloves(false));
        wardrobe.Confirm(player, standard);
        assert(gloves(true) && gloves(false));
        wardrobe.PreviewLook(player, {});
        assert(!gloves(true) && gloves(false));
        wardrobe.Confirm(player, {});
        assert(!gloves(true) && !gloves(false));
        assert(NeedsStandardGloves(Choice{0, 0, 1}, standard.spec, true));
        assert(!NeedsStandardGloves(Choice{0, 0, 1}, standard.spec, false));
    }
    // Equipment, visible variants, and temporary previews are independent.
    {
        using namespace outfit_appearance;
        Wardrobe<player_roster::outfitCount> wardrobe;
        const Choice base{0,0,2}, variant{0,0,3}, helmet{104,-1}, bare{105,1};
        // The title screen has no story flags. A save made before this
        // member is spawned must still remember their equipped selection.
        RestoredFit restoredFit{helmet};
        Choice activeFit{};
        assert(!activeFit.Selected() && restoredFit.ForSave(activeFit).Same(helmet));
        int checks = 0;
        assert(restoredFit.Resolve(activeFit, [&](const Choice& c) { ++checks; return c.Same(helmet); }));
        assert(activeFit.Same(helmet) && activeFit.variant == -1 && checks == 1);
        activeFit = bare;
        assert(restoredFit.Resolve(activeFit, [&](const Choice&) { ++checks; return true; }));
        assert(checks == 1 && restoredFit.ForSave(activeFit).Same(bare));
        restoredFit.pending = variant;
        assert(!restoredFit.Resolve(activeFit, [](const Choice&) { return false; }));
        assert(activeFit.Same(bare) && !restoredFit.pending.Selected());
        restoredFit.pending = variant;
        restoredFit = {};
        assert(restoredFit.ForSave(activeFit).Same(bare));
        assert(wardrobe.Visible(0,base,true).Same(base));
        // Pinning today's equipped FIT survives a later change of equipment.
        wardrobe.Confirm(0,base);
        assert(wardrobe.Visible(0,variant,false).Same(base));
        wardrobe.Confirm(0,{});
        assert(wardrobe.Visible(0,variant,false).Same(variant));
        assert(wardrobe.PreviewLook(0,variant));
        assert(wardrobe.Visible(0,base,true).Same(variant));
        assert(wardrobe.Visible(0,base,false).Same(base));
        assert(wardrobe.Visible(1,base,true).Same(base));
        wardrobe.Confirm(0,variant);
        assert(wardrobe.Visible(0,helmet,false).Same(variant));
        assert(wardrobe.PreviewLook(0,{}));
        assert(wardrobe.Visible(0,helmet,true).Same(helmet));
        assert(wardrobe.Visible(0,helmet,false).Same(variant));
        wardrobe.preview.reset();
        assert(wardrobe.Visible(0,base,true).Same(variant));
        wardrobe.Confirm(0,helmet);
        assert(wardrobe.PreviewLook(0,bare));
        assert(wardrobe.Visible(0,base,true).Same(bare));
        assert(wardrobe.Visible(0,base,false).Same(helmet));
        wardrobe.Confirm(0,{});
        assert(wardrobe.Visible(0,base,false).Same(base));

        Reset();
        OutfitSkins looks{}, readLooks{};
        looks[0] = OutfitKey("stock-outfit:PC0000_07_Cloud_Soldier");
        looks[2] = OutfitKey("variant-3");
        looks[player_roster::zack] = OutfitKey("zack-look");
        looks[player_roster::sephiroth] = OutfitKey("sephiroth-look");
        ToggleModifiers(player_roster::zack);
        ToggleModifiers(player_roster::sephiroth);
        std::set<std::string> allEquipped;
        for (int i = 0; i < player_roster::outfitCount; ++i)
            allEquipped.insert(OutfitKey("fit-" + std::to_string(i)));
        Save(snapshot.data(),size,L"Looks",{}, {}, {}, {}, looks);
        Save(snapshot.data(),size,L"Both",allEquipped,skins,gear,skills,looks);
        Reset();
        const auto read = [&](const wchar_t* slot) {
            return Load(snapshot.data(),size,slot,loaded,active,&restored,&readLooks);
        };
        assert(read(L"Both")==allEquipped && readLooks==looks && loaded==skins && active==gear && restored==skills);
        assert(ModifiersDisabled(player_roster::zack) && ModifiersDisabled(player_roster::sephiroth));
        assert(!ModifiersDisabled(6));
        assert(read(L"Looks").empty() && readLooks==looks && loaded==WeaponSkins{} && active==WeaponEquipment{});
        assert(read(L"SlotA").count(key) && readLooks==OutfitSkins{});
        assert(!ModifiersDisabled(player_roster::zack) && !ModifiersDisabled(player_roster::sephiroth));
        Reset();
        Save(snapshot.data(),size,L"Looks",{}, {}, {});
        assert(read(L"Looks").empty() && readLooks==OutfitSkins{});
    }
    // A malformed legacy file must block writes until a healthy load.
    const auto folder = root / "retroFITS" / "ShopOwnership";
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.path().extension() == ".fits") std::ofstream(entry.path()) << "invalid\n";
    }
    try { load(L"Corrupt"); assert(false); } catch (const std::runtime_error&) {}
    assert(!CanPurchase());
    Save(snapshot.data(), size, L"SlotA", {}, {}, {});
    assert(load(L"SlotA").count(key) && OutfitAp(key) == 5 && CanPurchase());
    fs::remove_all(root);
    std::cout << "Save state checks passed\n";
}
