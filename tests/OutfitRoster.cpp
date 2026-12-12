#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/OutfitEffects.h"
#include "../src/PlayerRoster.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>

namespace {
using Bytes = std::vector<std::uint8_t>;

// One cooked export with create/serialize commands, as used by ReadWardrobe.
Bytes WardrobePackage(bool config, bool alternateCase, bool stringKeys, bool fullPaths,
                      bool invalidMap = false) {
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
        config ? (alternateCase ? "/Pack/Metadata/DA_ModConfig" : "/Pack/MetaData/DA_ModConfig") : "/Pack/ModActor",
        config ? "DA_ModConfig" : "Default__ModActor_C", "None", "MapProperty", "ArrayProperty",
        "NameProperty", "StrProperty", "IntProperty", "StructProperty", "SlotToggles",
        "ExampleMeshPaths", "WhitelistMeshNames", "Body", "ModConfiguration", "hidehat", "Label",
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
        if (mapValue) name(mapValue);
        data.push_back(0);
        const auto start = data.size();
        write();
        put(size, unsigned(data.size() - start));
    };
    if (config) {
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
        "E_ModType", "E_ModType::NewEnumerator2",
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

int main() {
    namespace fs = std::filesystem;
    CheckMenuOrder();
    CheckWardrobe();
    auto entries = dresscode_catalog::Read(Registration(false));
    auto& outfits = entries.outfits;
    assert(outfits.size() == 5 && entries.weapons.empty());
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
    std::ofstream(file) << R"({"schemaVersion":1,"outfits":[
        {"registration":{"character":"zack","name":"Guest","actor":"/Test/Z.Z"}},
        {"registration":{"character":"sephiroth","name":"Guest","actor":"/Test/S.S"},"equippable":true},
        {"registration":{"character":"vincent","name":"Portrait","mesh":"/Test/V.V"}},
        {"registration":{"character":"cid","name":"Portrait","mesh":"/Test/C.C"}}
    ]})";
    outfits.clear();
    const auto log = [](const char* line) { std::cout << line; };
    const auto effects = outfit_effects::Load(file, {}, outfits, log);
    assert(outfits.size() == 4 && effects.size() == 4);
    assert(outfits[0].player == 7 && !effects[0].equippable);
    assert(outfits[1].player == 8 && effects[1].equippable);
    assert(outfits[2].player >= player_roster::outfitCount && outfits[3].player >= player_roster::outfitCount);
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
