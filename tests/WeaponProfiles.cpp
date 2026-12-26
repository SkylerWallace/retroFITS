#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/OutfitEffects.h"
#include "../src/StockWeapons.h"
#include "../src/WeaponAppearances.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
void CheckAppearances() {
    using namespace player_roster;
    // A new catalog entry can change Zack's preferred mesh even if his
    // saved skin is unchanged. Equipment changes also affect the fallback.
    weapon_looks::SelectionCache selection;
    std::size_t calls{};
    const auto resolve = [&] { return ++calls; };
    assert(selection.Get("Cloud", "item", 1, resolve) == 1);
    assert(selection.Get("Cloud", "item", 1, resolve) == 1 && calls == 1);
    assert(selection.Get("Cloud", "item", 2, resolve) == 2);
    assert(selection.Get("", "item", 2, resolve) == 3);
    assert(selection.Get("", "other", 2, resolve) == 4);
    assert(selection.Get("", "other", 2, resolve) == 4 && calls == 4);
    for (const auto& weapon : stock_weapons::weapons) {
        const std::string_view path(weapon.mesh);
        std::wstring package(path.begin(), path.begin() + path.rfind('.'));
        CharLowerBuffW(package.data(), static_cast<DWORD>(package.size()));
        assert(loose_weapon::Player(package) == weapon.player);
    }
    const std::wstring split = L"/game/character/weapon/we0000_00_zacks_sword/model/we0000_00";
    assert(loose_weapon::Player(split) == zack);
    assert(loose_weapon::Player(split + L"_condition") == -1);
    assert(loose_weapon::Player(L"/game/character/weapon/we0000_00_cloud_a/model/we0000_01") == -1);
    assert(loose_weapon::Player(L"/game/character/weapon/we0000_00_cloudy_a/model/we0000_00") == -1);
    assert(loose_weapon::Player(L"/game/character/weapon/we0010_00_sephiroth_a/model/we0010_00") == sephiroth);
    const std::wstring source = L"/Game/Character/Weapon/WE0000_00_Cloud_BusterSword/Model/WE0000_00";
    const std::wstring alias = L"/Game/Character/Weapon/WE0000_00_Zack_Sword/Model/WE0000_00";
    assert(loose_weapon::Donor(alias, {}).empty());
    assert(loose_weapon::Donor(alias, {source + L"_PhysicsAsset"}) == source);
    assert(loose_weapon::Donor(source, {source + L"_PhysicsAsset"}).empty());

    struct Skin {
        int player;
        std::string mesh, sourcePlugin;
        std::wstring name;
        bool vanilla = false;
    };
    using weapon_looks::ForPlayer;
    std::vector<Skin> looks{{0,"/A","pack",L"A"}, {0,"/B","pack",L"B",true}, {2,"/C","pack",L"C"}};
    assert(ForPlayer(looks, 0, zack) == 0);
    assert(ForPlayer(looks, 0, sephiroth) == looks.size());
    assert(ForPlayer(looks, 1, zack) == looks.size());
    assert(ForPlayer(looks, 2, zack) == looks.size());
    looks.push_back({zack,"/a","pack",L"Custom"});
    assert(ForPlayer(looks, 0, zack) == 3 && ForPlayer(looks, 0, 0) == 0);
    assert(ForPlayer(looks, 3, 0) == looks.size());
    looks.back() = {zack,"/D","pack",L"A"};
    assert(ForPlayer(looks, 0, zack) == 3);
    looks.back().sourcePlugin = "other";
    assert(ForPlayer(looks, 0, zack) == 0);
}

std::string lastLog;
void Log(const char* line) { lastLog = line; }

void Write(const std::filesystem::path& path, const std::string& json) {
    std::ofstream file(path, std::ios::binary);
    file << json;
    file.close();
    assert(file);
    lastLog.clear();
}
}

int main() {
    CheckAppearances();
    using namespace outfit_effects;
    namespace fs = std::filesystem;
    const auto dir = fs::absolute("build") / ("weapon-profiles-" + std::to_string(GetCurrentProcessId()) +
                                              "-" + std::to_string(GetTickCount64()));
    if (!fs::create_directory(dir)) return 1;
    const auto author = dir / "retroFITS.json";
    const auto player = dir / "Test.json";
    const std::vector<dresscode_catalog::Weapon> cooked{{0, "Example", "/Test/Sword.Sword", ""}};
    auto resolve = [&] { return ResolveWeaponSkins(cooked, LoadWeaponSkins(author, Log), player, Log); };
    auto rows = resolve();
    assert(rows.size() == 1 && rows[0].id == "/test/sword.sword");
    assert(!rows[0].equippable && !GroupWeaponVariants(rows, {0})[0].equipment);
    assert(rows[0].profile.baseWeapon.empty() && rows[0].profile.attack == -1 &&
           rows[0].profile.magicAttack == -1 && rows[0].profile.ability.empty() &&
           rows[0].profile.skills.empty() && rows[0].profile.requiredItem.empty() &&
           rows[0].profile.requiredStoryFlag.empty());

    // A collection can customize an implicit weapon without changing the saved key.
    Write(player, R"({"schemaVersion":1,"weapons":[{"match":{"character":"cloud","mesh":"/test/sword.sword"},"requiredItem":"W_TSW_0101"}]})");
    rows = resolve();
    assert(rows.size() == 1 && rows[0].id == "/test/sword.sword" && rows[0].profile.requiredItem == "W_TSW_0101");
    fs::remove(player);

    const std::string fields = R"("id":"test","name":"Test","character":"cloud","mesh":"/Test/Sword.Sword")";
    auto weapon = [&](const std::string& extra) {
        return R"({"schemaVersion":1,"weapons":[{)" + fields + "," + extra + "}]}";
    };
    Write(author, "\xef\xbb\xbf" R"({"schemaVersion":1,"weapons":[{"id":"test","name":"\u96ea\ud83c\udf1f","character":"cloud","mesh":"/Test/Sword.Sword"}]})");
    auto unicode = LoadWeaponSkins(author, Log);
    assert(unicode && unicode->size() == 1 && unicode->front().name == L"\u96ea\U0001f31f");
    for (const auto& bad : {weapon(R"("attack":true)"), weapon(R"("skills":{})"),
                            weapon(R"("attack":1)") + std::string("\0junk", 5),
                            weapon(R"("family":"\ud800")")}) {
        Write(author, bad);
        assert(!LoadWeaponSkins(author, Log));
    }
    Write(author, R"({"schemaVersion":1,"weaponSkins":[{)" + fields + R"(,"baseMeshes":["WE0000_00"]}]})");
    rows = resolve();
    assert(rows.size() == 1 && rows[0].id == "test" && rows[0].baseMeshes.at(0) == "WE0000_00");
    assert(!rows[0].equippable);
    assert(rows[0].profile.attack == -1 && rows[0].profile.baseWeapon.empty());

    Write(author, weapon(R"("baseWeapon":"W_TSW_0001","attack":0,"magicAttack":9999,"ability":"PC0000_AtkBurst08","skills":["W_TSW_0101_09_0001","W_TSW_0001_00_0001"],"requiredItem":"W_TSW_0101")"));
    Write(player, R"({"schemaVersion":1,"outfits":[],"weapons":[{"match":{"character":"cloud","id":"test"},"magicAttack":40,"skills":["W_TSW_0001_06_0001"],"requiredStoryFlag":"stfStory2250_CORLM_Ch07_Parent"}]})");
    auto declared = LoadWeaponSkins(author, Log);
    assert(declared && declared->size() == 1);
    const auto& a = declared->front().profile;
    assert(a.magicAttack == 9999 && a.skills.size() == 2 && a.skills[0] == "W_TSW_0101_09_0001");
    rows = resolve();
    assert(rows.size() == 1 && rows[0].id == "test" && rows[0].name == L"Test");
    assert(!rows[0].equippable); // Older stat and unlock metadata stays cosmetic.
    const auto& r = rows[0].profile;
    assert(r.baseWeapon == "W_TSW_0001" && r.attack == 0 && r.magicAttack == 40 &&
           r.ability == "PC0000_AtkBurst08" && r.requiredItem == "W_TSW_0101" &&
           r.requiredStoryFlag == "stfStory2250_CORLM_Ch07_Parent");
    assert(r.skills.size() == 1 && r.skills[0] == "W_TSW_0001_06_0001");
    std::vector<dresscode_catalog::Outfit> outfits;
    Load(author, player, outfits, Log);
    assert(lastLog.find("Loaded FITS sidecar") != std::string::npos);

    // Never replace a broken gated entry with a free implicit Dresscode entry.
    for (const auto bad : {
        R"({"schemaVersion":1,"weapons":[{"match":{"character":"cloud","id":"missing"}}]})",
        R"({"schemaVersion":1,"weapons":[{"match":{"character":"cloud","id":"test"},"attack":-1}]})",
        R"({"schemaVersion":1,"weapons":[{"match":{"character":"cloud","id":"test"}},{"match":{"character":"cloud","mesh":"/Test/Sword.Sword"}}]})",
        R"({"schemaVersion":1,"weapons":[{"match":{"character":"cloud","id":"test","mesh":"/Test/Sword.Sword"}}]})"
    }) {
        Write(player, bad);
        assert(resolve().empty() && lastLog.find("Skipped weapons") != std::string::npos);
    }
    fs::remove(player);
    Write(author, weapon(R"("materiaSlots":{"linkedPairs":2,"single":2})"));
    rows = resolve();
    assert(rows.size() == 1 && rows[0].profile.materiaSlots &&
           rows[0].profile.materiaSlots->linkedPairs == 2 && rows[0].profile.materiaSlots->single == 2);
    Write(player, R"({"schemaVersion":1,"weapons":[{"match":{"character":"cloud","id":"test"},"materiaSlots":{"linkedPairs":0,"single":0}}]})");
    rows = resolve();
    assert(rows.size() == 1 && rows[0].profile.materiaSlots &&
           !rows[0].profile.materiaSlots->single && !rows[0].profile.materiaSlots->linkedPairs);
    fs::remove(player);
    for (const auto bad : {
        R"("baseWeapon":"W_GUN_0001")", R"("ability":"PC0001_AtkBurst08")",
        R"("materiaSlots":{"linkedPairs":2,"single":3})", R"("materiaSlots":{"linkedPairs":4,"single":0})",
        R"("materiaSlots":{"single":1})", R"("materiaSlots":{"linkedPairs":1.5,"single":0})",
        R"("materiaSlots":{"linkedPairs":0,"single":1,"extra":1})",
        R"("skills":["W_GLV_0001_00_0001"])", R"("skills":["W_TSW_0001_01_0002"])",
        R"("skills":["W_TSW_0001_00_0001","W_TSW_0001_00_0001"])", R"("skills":[])",
        R"("attack":-1)", R"("attack":10000)", R"("magicAttack":0.5)", R"("attack":"2")",
        R"("requiredItem":"")", R"("requiredStoryFlag":"None")", R"("requiredItme":"W_TSW_0101")"
    }) {
        Write(author, weapon(bad));
        assert(resolve().empty() && lastLog.find("Skipped weapons") != std::string::npos);
    }
    for (const auto bad : {"{", R"({"schemaVersion":1,"weapons":[],"weaponSkins":[]})"}) {
        Write(author, bad);
        assert(resolve().empty() && lastLog.find("Skipped weapons") != std::string::npos);
    }

    // Validate every stock ability and the 490 selectable upgrade rows.
    const char* characters[]{"cloud", "barret", "tifa", "aerith", "redXIII", "yuffie", "caitSith"};
    std::string profile = R"({"schemaVersion":1,"weapons":[)";
    for (const auto& stock : stock_weapons::weapons) {
        if (profile.back() != '[') profile += ',';
        profile += R"({"id":"w)" + std::to_string(stock.uniqueId) + R"(","name":"Test","character":")" +
                   characters[stock.player] + R"(","mesh":")" + stock.mesh + R"(","baseWeapon":")" +
                   stock.id + R"(","ability":")" + stock.ability + R"(","skills":[)";
        for (int i = 0; i < 10; ++i) {
            if (i) profile += ',';
            profile += '"' + std::string(stock.id) + "_0" + std::to_string(i) + "_0001\"";
        }
        profile += "]}";
    }
    Write(author, profile + "]}");
    rows = ResolveWeaponSkins({}, LoadWeaponSkins(author, Log));
    assert(rows.size() == 49);
    for (const auto& row : rows) assert(row.profile.skills.size() == 10);
    Write(author, R"({"schemaVersion":1,"weapons":[
        {"character":"cloud","id":"base","name":"Original","mesh":"/Test/Base.Base","family":"Set","equippable":true,"attack":42},
        {"character":"cloud","id":"alt","name":"Azure","mesh":"/Test/Alt.Alt","family":"Set","familyDefault":true},
        {"character":"cloud","id":"gold","name":"Gold","mesh":"/Test/Gold.Gold","family":"Set","equippable":true},
        {"character":"tifa","id":"other","name":"Other","mesh":"/Test/Other.Other","family":"Set"}
    ],"outfits":[{"registration":{"character":"cloud","name":"Coat","mesh":"/Test/Coat.Coat"},"equippable":true},
                 {"registration":{"character":"cloud","name":"Coat 2","mesh":"/Test/Coat2.Coat2"}}]})");
    rows = ResolveWeaponSkins({},LoadWeaponSkins(author,Log));
    assert(rows.size()==4 && rows[0].equippable && !rows[1].equippable);
    auto groups=GroupWeaponVariants(rows, {0,1,2,3});
    assert(groups.size()==2 && groups[0].equipment==0 && !groups[1].equipment);
    assert(groups[0].variants==std::vector<std::size_t>({1,0,2}));
    assert(GroupWeaponVariants(rows, {0,2})[0].variants.front()==0);
    assert(GroupWeaponVariants(rows, {0})[0].variants.size()==1);
    outfits.clear();
    auto effects=Load(author, {}, outfits, Log);
    assert(effects.size()==2 && effects[0].equippable && !effects[1].equippable);
    Write(player, R"({"schemaVersion":1,"weapons":[
      {"match":{"character":"cloud","id":"alt"},"family":null,"equippable":true},
      {"match":{"character":"cloud","id":"base"},"equippable":false}],
      "outfits":[{"match":{"character":"cloud","name":"Coat"},"equippable":false},
                 {"match":{"character":"cloud","name":"Coat 2"},"equippable":true}]})");
    rows=ResolveWeaponSkins({},LoadWeaponSkins(author,Log),player,Log);
    groups=GroupWeaponVariants(rows,{0,1,2,3});
    assert(groups.size()==3 && groups[0].equipment==2 && groups[1].equipment==1);
    outfits.clear();
    effects=Load(author,player,outfits,Log);
    assert(effects.size()==2 && !effects[0].equippable && effects[1].equippable);
    fs::remove(player);
    const std::vector<dresscode_catalog::Weapon> finishes{
        {0,"Edge","/Test/A.A","Red"},{0,"Edge","/Test/B.B","Blue"},{0,"Other","/Test/C.C",""}};
    rows=ResolveWeaponSkins(finishes, std::vector<WeaponSkin>{});
    assert(rows[0].name==L"Edge (Red)" && rows[1].name==L"Edge (Blue)");
    groups=GroupWeaponVariants(rows,{0,1,2});
    assert(groups.size()==2 && groups[0].variants.size()==2 && !groups[0].equipment);
    rows[1].familySource="other plugin";
    assert(GroupWeaponVariants(rows,{0,1}).size()==2);
    Write(author, weapon(R"("equippable":"true")"));
    assert(!LoadWeaponSkins(author,Log));
    Write(author, weapon(R"("family":"  ")"));
    assert(!LoadWeaponSkins(author,Log));
    Write(author,R"json({"schemaVersion":1,"weaponSkins":[{"character":"cloud","id":"we0000_11","name":"Example Set (WE0000_11)","mesh":"/Game/RetroFITS/RetroFITS_Weapon_aaa/WE0000_11.WE0000_11","baseMeshes":["WE0000_11"]}]})json");
    rows=ResolveWeaponSkins({},LoadWeaponSkins(author,Log));
    assert(rows.size()==1 && rows[0].family==L"Example Set" && !rows[0].equippable);
    fs::remove(author);
    fs::remove(dir);
    std::cout << "Weapon profile checks passed\n";
}
