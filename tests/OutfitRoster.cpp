#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../src/ChangingRoom.h"
#include "../src/Loveless.h"
#include "../src/OutfitEffects.h"
#include "../src/OutfitTicker.h"
#include "../src/PlayerRoster.h"
#include "../src/third_party/nlohmann/json.hpp"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>

namespace {
using Bytes = std::vector<std::uint8_t>;

// One cooked export with create/serialize commands, as used by ReadWardrobe.
Bytes WardrobePackage(bool config, bool alternateCase, bool stringKeys, bool fullPaths,
                      bool invalidMap = false, const char* modName = nullptr) {
    Bytes data(64);
    auto put = [&](std::size_t offset, auto value) {
        std::memcpy(data.data() + offset, &value, sizeof(value));
    };
    auto append = [&](auto value) {
        data.resize(data.size() + sizeof(value));
        put(data.size() - sizeof(value), value);
    };
    auto name = [&](int id) { append(std::uint64_t(id)); };
    auto string = [&](std::string_view text) {
        append(int(text.size() + 1));
        data.insert(data.end(), text.begin(), text.end());
        data.push_back(0);
    };
    const std::string_view names[] = {
        modName ? (alternateCase ? "/Pack/Metadata/DA_ModMetaData" : "/Pack/MetaData/DA_ModMetaData") :
            config ? (alternateCase ? "/Pack/Metadata/DA_ModConfig" : "/Pack/MetaData/DA_ModConfig") : "/Pack/ModActor",
        modName ? "DA_ModMetaData" : config ? "DA_ModConfig" : "Default__ModActor_C", "None", "MapProperty", "ArrayProperty",
        "NameProperty", "StrProperty", "IntProperty", "StructProperty", "SlotToggles",
        "ExampleMeshPaths", "WhitelistMeshNames", "Body", "ModConfiguration", "hidehat", "Label",
        "MetaData", "FriendlyName_4_ABC",
    };
    for (auto text : names) {
        append(std::uint8_t{0});
        append(std::uint8_t(text.size()));
        data.insert(data.end(), text.begin(), text.end());
    }
    const auto table = unsigned(data.size());
    data.resize(table + 72 + 24);
    put(24, 64);
    put(28, table - 64);
    put(36, unsigned((std::size(names) + 1) * 8));
    put(44, table);
    put(48, table + 72);
    put(52, table + 96);
    put(table + 16, 1);
    put(table + 92, 1);
    auto property = [&](int field, int type, int inner, int mapValue, auto write) {
        name(field);
        name(type);
        const auto size = data.size();
        append(0);
        append(0);
        if (inner) name(inner);
        if (type == 8) data.resize(data.size() + 16);
        if (mapValue) name(mapValue);
        data.push_back(0);
        const auto start = data.size();
        write();
        put(size, unsigned(data.size() - start));
    };
    if (modName) {
        property(16, 8, 16, 0, [&] {
            property(17, 6, 0, 0, [&] { string(modName); });
            name(2);
        });
    } else if (config) {
        property(13, 3, 5, 8, [&] {
            append(0); append(1); name(14);
            property(15, 6, 0, 0, [&] { string("Hide Hat"); });
            name(2);
        });
    } else {
        property(9, 3, stringKeys ? 6 : 5, invalidMap ? 6 : 7, [&] {
            append(0); append(1);
            if (stringKeys) string("hidehat");
            else name(14);
            append(10);
        });
        property(fullPaths ? 10 : 11, 4, fullPaths ? 6 : 5, 0, [&] {
            append(fullPaths ? 3 : 1);
            if (fullPaths) {
                string("/Pack/A/Body.Body");
                string("/Pack/B/Variant.Variant");
                string("/Other/Foreign.Foreign");
            } else name(12);
        });
    }
    name(2);
    put(table + 8, std::uint64_t(data.size() - table - 96));
    return data;
}

void CheckWardrobe() {
    // Mix the conventions independently, including both package orders.
    for (int combination = 0; combination < 16; ++combination) {
        const bool alternateCase = (combination & 1) != 0;
        const bool stringKeys = (combination & 2) != 0;
        const bool fullPaths = (combination & 4) != 0;
        const bool configFirst = (combination & 8) != 0;
        dresscode_catalog::Wardrobe wardrobe;
        for (bool config : {configFirst, !configFirst}) {
            dresscode_catalog::ReadWardrobe(WardrobePackage(config, alternateCase, stringKeys, fullPaths), wardrobe);
        }
        assert(wardrobe.settings.size() == 1 && wardrobe.settings[0].label == "Hide Hat");
        assert(wardrobe.slots.size() == 1 && wardrobe.slots[0].first == wardrobe.settings[0].key);
        assert(wardrobe.slots[0].second == 10);
        assert(wardrobe.TargetsMesh("/Pack/A/Body.Body"));
        assert(wardrobe.TargetsMesh("/Pack/B/Variant.Variant") == fullPaths);
        assert(wardrobe.TargetsMesh("/Pack/B/Body.Body") == !fullPaths);
        assert(!wardrobe.TargetsMesh("/Other/Foreign.Foreign"));
    }
    for (bool stringKeys : {false, true}) {
        dresscode_catalog::Wardrobe invalid;
        dresscode_catalog::ReadWardrobe(WardrobePackage(false, false, stringKeys, false, true), invalid);
        assert(invalid.slots.empty());
    }
}

// Minimal cooked registration with a single Character Data array. Use the
// public reader so the test covers both enum decoding and catalog filtering.
Bytes Registration(bool weapon) {
    Bytes data(64);
    const std::string_view names[] = {
        "None", "Character Data", "ArrayProperty", "StructProperty", "GeneralData",
        "Name", "StrProperty", "SkeletalMeshData", "PlayerType", "EnumProperty",
        "SkeletalMesh", "SoftObjectProperty", "EPlayerType::ZACK", "SEPHIROTH",
        "CAITSITH", "VINCENT", "/Example/Body.Body", "Mod Type", "ByteProperty",
        "E_ModType", "E_ModType::NewEnumerator2", "AdditionalData", "CustomData", "MapProperty",
        "NameProperty", "GroupKey", "ConfigType", "UDE_ModConfigType", "UDE_ModConfigType::NewEnumerator3",
        "DefaultString",
    };
    auto put = [&](std::size_t offset, auto value) {
        std::memcpy(data.data() + offset, &value, sizeof(value));
    };
    auto append = [&](auto value) {
        data.resize(data.size() + sizeof(value));
        put(data.size() - sizeof(value), value);
    };
    auto name = [&](int index) { append(std::uint64_t(index)); };
    for (auto text : names) {
        append(std::uint8_t{0});
        append(std::uint8_t(text.size()));
        data.insert(data.end(), text.begin(), text.end());
    }
    const auto table = unsigned(data.size());
    data.resize(table + 72);
    put(24, 64);
    put(28, table - 64);
    put(36, unsigned((std::size(names) + 1) * 8));
    put(44, table);
    put(48, table + 72);
    put(52, table + 72);
    put(table + 32, 0xbc84a4240bbde881ULL);
    auto property = [&](int field, int type, int inner, auto write) {
        name(field);
        name(type);
        const auto size = data.size();
        append(0);
        append(0);
        if (inner >= 0) name(inner);
        if (type == 23) name(3);
        if (type == 3) data.resize(data.size() + 16);
        append(std::uint8_t{0});
        const auto start = data.size();
        write();
        put(size, unsigned(data.size() - start));
    };
    if (weapon) property(17, 18, 19, [&] { name(20); });
    property(1, 2, 3, [&] {
        append(6);
        property(1, 3, 0, [&] {
            for (int player : {12, 13, 14, 15, 12, 13}) {
                property(4, 3, 0, [&] {
                    property(5, 6, -1, [&] {
                        append(4);
                        data.insert(data.end(), {'F', 'i', 't', 0});
                    });
                    name(0);
                });
                property(7, 3, 0, [&] {
                    property(8, 9, 0, [&] { name(player); });
                    property(10, 11, -1, [&] { name(16); append(0); });
                    name(0);
                });
                if (player == 12) property(21, 3, 0, [&] {
                    property(22, 23, 24, [&] {
                        append(0); append(1); name(25);
                        property(26, 18, 27, [&] { name(28); });
                        property(29, 6, -1, [&] {
                            append(5);
                            data.insert(data.end(), {'Z', 'a', 'c', 'k', 0});
                        });
                        name(0);
                    });
                    name(0);
                });
                name(0);
            }
        });
    });
    name(0);
    put(table + 8, std::uint64_t(data.size() - table - 72));
    return data;
}
}

static void CheckMenuOrder() {
    using outfit_effects::MenuOrder;
    std::vector<MenuOrder> rows{
        {std::nullopt, L"Zulu"}, {5, L"Ancient"}, {2, L"Wild Surf"},
        {1, L"Summer Orange"}, {2, L"ocean Chocobo"}, {1, L"alpha"},
        {std::nullopt, L"Blue"}, {2, L"Ocean Chocobo"}, {4, L"SOLDIER", true}
    };
    using outfit_effects::SortMode;
    const auto sort = [&](SortMode mode) {
        std::stable_sort(rows.begin(), rows.end(),
            [mode](const auto& a, const auto& b) { return a.Before(b, mode); });
    };
    sort(SortMode::Rarity);
    const wchar_t* expected[]{L"SOLDIER", L"alpha", L"Summer Orange", L"ocean Chocobo", L"Ocean Chocobo",
                              L"Wild Surf", L"Ancient", L"Blue", L"Zulu"};
    for (std::size_t i = 0; i < rows.size(); ++i) assert(rows[i].name == expected[i]);
    sort(SortMode::Name);
    const wchar_t* alphabetical[]{L"SOLDIER", L"alpha", L"Ancient", L"Blue", L"ocean Chocobo",
                                  L"Ocean Chocobo", L"Summer Orange", L"Wild Surf", L"Zulu"};
    for (std::size_t i = 0; i < rows.size(); ++i) assert(rows[i].name == alphabetical[i]);

    for (auto& row : rows) row.favorite = row.name == L"Ancient" || row.name == L"Wild Surf" || row.name == L"Zulu";
    sort(SortMode::Rarity);
    assert(rows[0].isDefault && rows[1].name == L"Wild Surf" && rows[2].name == L"Ancient" &&
           rows[3].name == L"Zulu" && rows[4].name == L"alpha");
    sort(SortMode::Name);
    assert(rows[0].isDefault && rows[1].name == L"Ancient" && rows[2].name == L"Wild Surf" &&
           rows[3].name == L"Zulu" && rows[4].name == L"alpha");
    rows[2].favorite = false;
    sort(SortMode::Name);
    assert(rows[2].name == L"Zulu" && rows.back().name == L"Wild Surf");
}

static void CheckDresscodeOrder(const std::filesystem::path& manifest) {
    using namespace outfit_effects;
    using namespace dresscode_catalog;
    std::ofstream(manifest) << R"({"FriendlyName":"Descriptor Name"})";
    const auto label = [](const Outfit& outfit) { return std::wstring(outfit.name.begin(), outfit.name.end()); };
    for (bool alternateCase : {false, true}) {
        Wardrobe wardrobe;
        auto metadata = WardrobePackage(false, alternateCase, false, false, false, " AA_Outfit_demo ");
        ReadWardrobe(metadata, wardrobe);
        ReadWardrobe(WardrobePackage(true, false, false, false), wardrobe);
        assert(wardrobe.modName == L"AA_Outfit_demo" && !wardrobe.settings.empty());
        metadata.pop_back();
        Wardrobe bad;
        ReadWardrobe(metadata, bad);
        assert(bad.modName.empty());
        std::vector<Outfit> outfits(4);
        const char* names[]{"Purple", "Blue", "Red", "Black"};
        for (std::size_t i = 0; i < outfits.size(); ++i) {
            outfits[i].name = names[i];
            outfits[i].modName = wardrobe.modName;
            outfits[i].variantFamily = names[0];
            outfits[i].variantFamilyKey = "Pack:colors";
        }
        outfits[3].variantDefault = true;
        auto effects = Load({}, {}, outfits, nullptr, manifest);
        effects[1].hidden = true;
        const auto groups = GroupVariants(outfits, effects, {0, 1, 2, 3}, label);
        assert(groups.size() == 1);
        const auto& group = groups.front();
        assert(group.Label() == L"AA_Outfit_demo" && group.family == L"Purple");
        assert(group.variants.front() == 3);
        MenuOrder root{5, group.Label()};
        assert(root.Before({1, L"Beach"}, SortMode::Name));
        assert(root.Before({5, L"Beach"}, SortMode::Rarity));
        root.UseDresscode(outfits, group.variants.front(), &group);
        assert(root.catalogOrder == 1 && root.Before({1, L"Beach"}, SortMode::Dresscode));
        assert(!root.Before({1, L"Beach", false, true}, SortMode::Dresscode));
        std::vector<MenuOrder> variants;
        for (auto i : group.variants) {
            MenuOrder key{int(5 - i), label(outfits[i])};
            key.UseDresscode(outfits, i);
            variants.push_back(key);
        }
        std::stable_sort(variants.begin(), variants.end(),
            [](const auto& a, const auto& b) { return a.Before(b, SortMode::Dresscode); });
        assert(variants.size() == 3 && variants[0].catalogOrder == 1 &&
               variants[1].catalogOrder == 3 && variants[2].catalogOrder == 4);
        outfits[3].modName = L"Purple";
        const auto keyed = GroupVariants(outfits, effects, {0, 2, 3}, label);
        assert(keyed.size() == 2 && keyed[0].Label() == L"AA_Outfit_demo" && keyed[1].Label() == L"Purple");
        assert(keyed[1].family.empty() && GroupVariants(outfits, effects, {0, 2, 3}).size() == 1);
        outfits[3].modName = wardrobe.modName;
        effects[3].family.clear();
        const auto split = GroupVariants(outfits, effects, {0, 1, 2, 3}, label);
        assert(split.size() == 2 && split[0].Label() == L"AA_Outfit_demo - Purple");
        assert(split[1].family.empty() && split[1].Label() == L"AA_Outfit_demo - Black");
        effects[0].familyExplicit = effects[2].familyExplicit = true;
        effects[3].displayName = L"My override";
        const auto named = GroupVariants(outfits, effects, {0, 2, 3}, label);
        assert(named[0].Label() == L"Purple" && named[1].Label().empty());
    }
    std::vector<Outfit> single(1);
    single[0].name = "Slot zero";
    const auto effects = Load({}, {}, single, nullptr, manifest);
    const auto rows = GroupVariants(single, effects, {0}, label);
    assert(rows[0].family.empty() && rows[0].Label() == L"Descriptor Name");
    single[0].modName.clear();
    std::ofstream(manifest) << "invalid";
    Load({}, {}, single, nullptr, manifest);
    assert(single[0].modName == manifest.stem().wstring());
}

static void CheckBoothPortraits() {
    using namespace changing_room;
    std::vector<Row> rows(12);
    std::vector<std::uint64_t> textures;
    auto collect = [&](int focus, int visible = 4) {
        CollectPortraits(rows, focus, visible, [](auto widget) { return widget != 99; }, textures);
    };
    BindPortrait(rows, 0, 10, 100);
    BindPortrait(rows, 1, 11, 100); // Multiple sprites share a backing texture.
    BindPortrait(rows, 2, 99, 200); // Collected widget.
    BindPortrait(rows, 3, 13, 300);
    BindPortrait(rows, 4, 14, 400);
    BindPortrait(rows, 11, 15, 500);
    collect(0);
    assert((textures == std::vector<std::uint64_t>{100, 300}));
    BindPortrait(rows, 8, 10, 600); // Tile reused while the second sprite is visible.
    collect(0, 0);
    assert((textures == std::vector<std::uint64_t>{100, 300}));
    BindPortrait(rows, 1, 11, 0); // Changed to a native or single-level portrait.
    collect(0);
    assert((textures == std::vector<std::uint64_t>{300}));
    collect(11);
    assert((textures == std::vector<std::uint64_t>{600, 500}));
    std::swap(rows[3], rows[11]);
    collect(11, 1);
    assert((textures == std::vector<std::uint64_t>{300}));
    collect(-1);
    assert(textures.empty());
}

static void CheckLoveless() {
    using namespace loveless;
    for (int step = 12120; step < 12130; ++step) {
        assert(UseScriptedCostume(false, true, step));
        assert(!UseScriptedCostume(false, true, step, true));
        assert(!UseScriptedCostume(true, true, step));
        assert(!UseScriptedCostume(false, false, step));
    }
    assert(!UseScriptedCostume(false, true, 12119));
    assert(!UseScriptedCostume(false, true, 12130));
    assert(!UseScriptedCostume(false, true, 0));
    std::vector<std::wstring> keys;
    for (const auto& fit : outfits) {
        const auto& options = fit.profile.options;
        for (const auto& option : options) {
            assert(!option.defaultValue && option.materials.empty());
            const auto key = fit.profile.id + L"." + option.id;
            assert(std::find(keys.begin(), keys.end(), key) == keys.end());
            keys.push_back(key);
        }
        if (fit.player == 0) {
            assert(options.size() == 2 && options[0].label == L"Cape" && options[1].label == L"Mask");
            assert(options[0].slot == CapeSlot(false) && options[1].slot.empty());
            assert(std::string_view(CapeSlot(true)) == "PC0000_17_Cloak");
        } else if (fit.player == 1) {
            assert(options.size() == 2 && options[0].label == L"Helmet" && options[1].label == L"Cape");
            assert(options[0].slot == "PC0001_04_BodyA" && options[1].slot == "PC0001_04_Mantle");
        } else {
            assert(fit.player == 2 || fit.player == 3 || fit.player == 5);
            assert(options.size() == 1 && options[0].label == L"Tiara");
            assert(options[0].slot == std::string(fit.spec, 9) + "_Acc");
            assert(fit.accessorySection >= 0 && fit.tiaraHeight > 0);
        }
    }
    assert(keys.size() == 7);
}

static void CheckModdedOutfitAcquisition() {
    std::vector<outfit_effects::Effects> effects(5);
    effects[1].acquisition.chests.push_back("chest");
    effects[2].acquisition.quests.push_back("quest");
    effects[3].acquisition.shops.push_back({"shop", 500});
    effects[3].familyBase = effects[4].familyBase = 3;

    bool bought = false, opened = false, cleared = false;
    int queries = 0;
    auto unlocked = [&](std::size_t index, bool bypass) {
        return outfit_effects::IsOutfitUnlocked(effects, index, bypass,
            [&](std::size_t member) { ++queries; return bought && member == 3; },
            [&](const auto& id) { ++queries; return opened && id == "chest"; },
            [&](const auto& id) { ++queries; return cleared && id == "quest"; });
    };
    assert(unlocked(0, false));
    for (std::size_t i = 1; i < effects.size(); ++i) {
        assert(!unlocked(i, false));
        const int before = queries;
        assert(unlocked(i, true) && queries == before);
        assert(!unlocked(i, false));
    }
    bought = true;
    assert(unlocked(3, false) && unlocked(4, false));
    assert(!unlocked(1, false) && !unlocked(2, false));
    opened = cleared = true;
    assert(unlocked(1, false) && unlocked(2, false));
}

static void CheckChangingRoom() {
    using namespace changing_room;
    std::vector<outfit_effects::Effects> effects(4);
    effects[1].equippable = effects[2].equippable = effects[3].equippable = true;
    effects[2].hidden = true;
    assert(IncludeImport(effects[0], true, false, false));
    assert(!IncludeImport(effects[0], false, false, false));
    assert(!IncludeImport(effects[0], true, true, true));
    assert(!IncludeImport(effects[1], true, true, false));
    assert(IncludeImport(effects[1], false, true, true));
    assert(!IncludeImport(effects[2], true, false, false));

    // A mixed family may start with a cosmetic variant. An unrelated
    // equippable variant must not slip into the same native item slot.
    const Row mixed{42, {0, 0, 1}, {L"Family", {0, 1, 2}}, false, true};
    assert(!mixed.CanEquip(mixed.choice, effects));
    assert(mixed.CanEquip({0, 0, 2}, effects));
    assert(!mixed.CanEquip({0, 0, 3}, effects));
    assert(!mixed.CanEquip({0, 0, 4}, effects));
    assert(!mixed.CanEquip({0, 0, 5}, effects));
    const Row extra{42, {123, -1}, {}, false, false, true};
    assert(!extra.CanEquip(extra.choice, effects));

    std::vector<Row> rows{mixed, {91, {10}}, {42, {20}, {}, true}};
    std::uint64_t items[3]{};
    int equipped = -1;
    assert(PublishOrder(rows, items, equipped) == 0 && equipped == 2 && items[1] == 91);
    std::rotate(rows.begin(), rows.begin() + 1, rows.end());
    assert(PublishOrder(rows, items, equipped) == 2 && equipped == 1 && items[0] == 91);
    rows[1].equipped = false;
    assert(PublishOrder(rows, items, equipped) == 2 && equipped == -1);

    std::vector<Button> palette;
    for (int i = 0; i < 32; ++i) palette.push_back({L"Color", {Action::SetValue, mixed.choice, 3, i}});
    Command current{Action::Palette, mixed.choice, 3};
    int seen = 0;
    for (int page = 0; page < 5; ++page) {
        auto buttons = Page(palette, current);
        assert(buttons.size() <= 9);
        for (const auto& button : buttons) {
            const auto& next = button.command;
            assert(next.setting == 3 && next.choice.Same(mixed.choice));
            if (next.action == Action::SetValue) {
                assert(next.value == seen);
                ++seen;
            } else if (next.page > page) current = next;
            else assert(next.page == page - 1);
        }
    }
    assert(seen == 32);
}

void CheckOutfitTicker() {
    using namespace outfit_ticker;
    const auto width = [](const std::wstring& value) {
        float total = 0;
        for (const auto ch : value) total += ch == L'W' ? 3.f : 1.f;
        return total;
    };
    const auto fit = [&](const std::wstring& name, float available) {
        return Shorten(name, width(name), available, width);
    };
    assert(fit(L"", 6).empty());
    assert(fit(L"WW", 6) == L"WW");
    assert(fit(L"iiiiii", 6) == L"iiiiii");
    assert(fit(L"WWiiii", 6) == L"W...");
    assert(fit(L"Red Velvet Tifa", 7) == L"Red...");
    assert(fit(L"\u2605 Red Velvet Tifa", 8) == L"\u2605 Red...");
    assert(fit(L"AB\U0001F451 Velvet Tifa", 6) == L"AB...");
    assert(fit(L"ABe\u0301 Velvet Tifa", 6) == L"AB...");
    assert(fit(L"ABe\u0301 Velvet Tifa", 7) == L"ABe\u0301...");
    const std::wstring huge = std::wstring(256, L'W') + L" (Midnight)";
    int probes = 0;
    assert(Shorten(huge, width(huge), 33, [&](const auto& name) {
        ++probes;
        return width(name);
    }) == std::wstring(10, L'W') + L"...");
    assert(probes <= 11 && huge.substr(256) == L" (Midnight)");

    Motion scroll;
    assert(!scroll.Offset(true, 0, 0));
    assert(!scroll.Offset(false, 150, 10));
    assert(!scroll.Offset(true, 150, 500));
    assert(!scroll.Offset(true, 150, 999));
    assert(scroll.Offset(true, 150, 1000) == 0);
    assert(scroll.Offset(true, 150, 2000) == 75);
    assert(scroll.Offset(true, 150, 3000) == 150);
    assert(scroll.Offset(true, 150, 4199) == 150);
    assert(scroll.Offset(true, 150, 4200) == 0);
    assert(!scroll.Offset(false, 150, 4800));
    assert(!scroll.Offset(true, 150, 4900));
    assert(scroll.Offset(true, 150, 5400) == 0);
    assert(!scroll.Offset(true, 0, 5500));
    assert(!scroll.Offset(true, 150, 5600));

    // Only the highlighted row advances. Moving back starts a fresh delay,
    // even if the former row was already scrolling.
    Motion first, second;
    const auto navigate = [&](int selected, std::uint64_t now) {
        const auto a = first.Offset(selected == 0, 150, now);
        const auto b = second.Offset(selected == 1, 150, now);
        assert(!(a && b));
        return a ? a : b;
    };
    assert(!navigate(0, 0));
    assert(!navigate(1, 100));
    assert(!navigate(1, 599));
    assert(navigate(1, 1600) == 75);
    assert(!navigate(0, 1601));
    assert(navigate(0, 2101) == 0);
    assert(!navigate(-1, 2200));
    assert(!navigate(0, 3000));
}

int main() {
    namespace fs = std::filesystem;
    CheckOutfitTicker();
    CheckLoveless();
    CheckModdedOutfitAcquisition();
    CheckChangingRoom();
    CheckBoothPortraits();
    CheckMenuOrder();
    CheckWardrobe();
    auto entries = dresscode_catalog::Read(Registration(false));
    auto& outfits = entries.outfits;
    assert(outfits.size() == 5 && entries.weapons.empty());
    assert(outfits[0].modName == L"Zack" && outfits[1].modName.empty() && outfits[3].modName == L"Zack");
    assert(outfits[0].player == 7 && outfits[1].player == 8 && outfits[2].player == 6);
    assert(outfits[0].variantDefault && outfits[1].variantDefault);
    assert(!outfits[3].variantDefault && !outfits[4].variantDefault);
    for (auto& outfit : outfits) outfit.variantFamilyKey.clear();
    dresscode_catalog::GroupPluginVariants(outfits, "Example");
    assert(!outfits[0].variantFamilyKey.empty() && !outfits[1].variantFamilyKey.empty());
    assert(outfits[2].variantFamilyKey.empty());
    const auto weapons = dresscode_catalog::Read(Registration(true));
    assert(weapons.outfits.empty() && weapons.weapons.size() == 5);
    for (std::size_t i = 0; i < outfits.size(); ++i) assert(weapons.weapons[i].player == outfits[i].player);

    const auto file = fs::path("build") / ("outfit-roster-" + std::to_string(GetCurrentProcessId()) + ".json");
    CheckDresscodeOrder(file);
    const auto log = [](const char* line) { std::cout << line; };
    const auto caitAsset = outfits[2].AppearanceAsset();
    assert(outfits[2].player == player_roster::caitSith);
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"match":{"character":"caitSith","name":"Fit"},
         "materia":[{"id":"M_SUP_002","slot":"armor","level":1,"link":1},{"id":"Fire","level":2,"link":1}],
         "progression":[{"totalAp":100,"materia":[{"id":"M_SUP_002","slot":"weapon","level":2}]}]}
    ]})";
    const auto elemental = outfit_effects::Load({}, file, outfits, log);
    assert(elemental[2].materia.size()==2 && elemental[2].materia[0].armorVariant);
    assert(elemental[2].materia[1].id==L"M_MAG_004");
    assert(elemental[2].progression.size()==1 && !elemental[2].progression[0].materia->front().armorVariant);
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"match":{"character":"caitSith","name":"Fit"},"moogleMesh":"/Test/Mog.Mog"}
    ]})";
    outfit_effects::Load({}, file, outfits, log);
    assert(outfits[2].moogleMeshPath == "/Test/Mog.Mog" && outfits[2].AppearanceAsset() == caitAsset);
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"match":{"character":"caitSith","name":"Fit"},"moogleMesh":null}
    ]})";
    outfit_effects::Load({}, file, outfits, log);
    assert(outfits[2].moogleMeshPath.empty());
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"registration":{"character":"caitSith","name":"Jacket","mesh":"/Test/Cait.Cait"},
         "moogleMesh":"/Test/Mog.Mog"}
    ]})";
    outfits.clear();
    outfit_effects::Load(file, {}, outfits, log);
    assert(outfits.size() == 1 && outfits.front().moogleMeshPath == "/Test/Mog.Mog");
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"registration":{"character":"zack","name":"Guest","mesh":"/Test/Z.Z"},
         "moogleMesh":"/Test/Mog.Mog"}
    ]})";
    outfit_effects::Load(file, {}, outfits, log);
    assert(outfits.size() == 1);
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"registration":{"character":"zack","name":"Guest","actor":"/Test/Z.Z"}},
        {"registration":{"character":"sephiroth","name":"Guest","actor":"/Test/S.S"},"equippable":true},
        {"registration":{"character":"vincent","name":"Portrait","mesh":"/Test/V.V"}},
        {"registration":{"character":"cid","name":"Portrait","mesh":"/Test/C.C"}}
    ]})";
    outfits.clear();
    const auto effects = outfit_effects::Load(file, {}, outfits, log);
    assert(outfits.size() == 4 && effects.size() == 4);
    assert(outfits[0].player == 7 && !effects[0].equippable);
    assert(outfits[1].player == 8 && effects[1].equippable);
    assert(outfits[2].player >= player_roster::outfitCount && outfits[3].player >= player_roster::outfitCount);
    const auto demo = file.parent_path() / file.stem();
    assert(fs::create_directory(demo));
    auto portraits = outfits;
    portraits[2].name = u8"\u96ea \"Portrait\"";
    portraits[2].portraitPose = L"\u661f";
    assert(outfit_effects::ExportPortraitDemo(demo, portraits, effects, {}, {}, true, false));
    const auto catalog = demo / ".retrofits-portrait-demo.json";
    const auto jobs = nlohmann::json::parse(std::ifstream(catalog));
    assert(jobs.at("unsupported").size() == 2 && jobs.at("outfits").size() == 2);
    const auto& job = jobs.at("outfits").at(0);
    assert(job.at("name") == portraits[2].name && job.at("portraitPose") == u8"\u661f");
    assert(job.at("mesh") == "/Test/V.V");
    fs::remove(catalog);
    fs::remove(demo);
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"match":{"character":"sephiroth","name":"Guest"},"equippable":true},
        {"match":{"character":"zack","name":"Guest"},"equippable":false}
    ]})";
    const auto matched = outfit_effects::Load({}, file, outfits, log);
    assert(!matched[0].equippable && matched[1].equippable);
    std::ofstream(file) << R"({"schemaVersion":1,"weapons":[
        {"id":"test","character":"zack","name":"Test","mesh":"/Test/Z.Z"},
        {"id":"test","character":"sephiroth","name":"Test","mesh":"/Test/S.S"}
    ]})";
    const auto skins = outfit_effects::LoadWeaponSkins(file, log);
    assert(skins && skins->size() == 2 && skins->at(0).player == 7 && skins->at(1).player == 8);
    std::ofstream(file) << R"({"schemaVersion":1,"weapons":[
        {"match":{"character":"sephiroth","id":"test"},"family":"Katana"}
    ]})";
    const auto resolved = outfit_effects::ResolveWeaponSkins({}, skins, file, log);
    assert(resolved.size() == 2 && resolved[0].family.empty() && resolved[1].family == L"Katana");
    std::ofstream(file) << R"({"schemaVersion":1,"weapons":[
        {"id":"test","character":"zack","name":"Test","mesh":"/Test/Z.Z","equippable":true}
    ]})";
    assert(!outfit_effects::LoadWeaponSkins(file, log));
    std::ofstream(file) << R"({"schemaVersion":1,"weapons":[
        {"id":"test","character":"cid","name":"Test","mesh":"/Test/C.C"}
    ]})";
    assert(!outfit_effects::LoadWeaponSkins(file, log));
    fs::remove(file);
    std::cout << "Outfit roster checks passed\n";
}
