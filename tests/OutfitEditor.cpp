#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "OutfitEditor.h"
#include "FitElemental.h"
#include <cassert>
#include <iostream>
#include <set>

using namespace outfit_editor;

void TestAccessoryControls() {
    const auto rows = Controls({}, L"passives");
    assert(rows.size() == std::size(passiveDefinitions) + 2);
    std::set<std::wstring> ids;
    Values selected;
    for (const auto& row : rows) {
        assert(ids.insert(row.id).second && row.id.size() <= 64);
        assert(!row.label.empty() && row.label.size() <= 64 && !row.help.empty() && row.help.size() <= 160);
        assert(row.kind == RF_NODE_CHECK && row.initial == 0);
        selected[L"test/passives/" + row.id] = L"1";
    }
    Effects fit;
    assert(Apply(fit, selected, L"test"));
    assert(fit.passives.autoLife && fit.passives.regenOnBattleStart);
    assert(fit.passives.effects.size() == std::size(passiveDefinitions));
    std::wofstream report("passives.csv");
    report << "Id,Accessory,Status\n";
    for (const auto& effect : passiveDefinitions) {
        assert(ids.count(effect.id) == 1);
        assert(bool(effect.openingStatus) != bool(effect.accessory));
        report << effect.id << ',' << (effect.accessory ? effect.accessory : "")
               << ',' << (effect.openingStatus ? effect.openingStatus : "") << '\n';
    }
    assert(report.good());
}

void TestElemental(Store& prefs) {
    using namespace fit_elemental;
    const std::wstring path = L"test/elemental";
    Effects base;
    base.materia = {{L"M_SUP_002",1,1,true}, {L"M_MAG_004",2,1}};
    base.progression.push_back({100,base.materia});
    const auto rows = Controls(base,L"materia");
    const auto& options = rows[0].choices;
    assert(options.front().label == L"Default (Elemental Armor Lv. 1)");
    for (int level=1;level<=3;++level) {
        for (bool armor : {false,true}) {
            const auto key = L"M_SUP_002." + std::to_wstring(level) + (armor ? L".armor" : L"");
            const auto index = rows[0].Index({{L"1",key}},L"");
            assert(index && options[index].icon && options[index].label.find(armor ? L"(Armor)" : L"(Weapon)") != std::wstring::npos);
            assert(Change(prefs,base,path,L"materia",L"1",index));
            Store reload(prefs.file);
            auto fit = base;
            assert(Apply(fit,reload.active,path));
            assert(fit.materia.front().armorVariant == armor && fit.materia.front().level == level);
            assert(fit.progression.front().materia->front().armorVariant == armor);
            assert(!Change(prefs,base,path,L"materia",L"3",index));
        }
    }
    assert(Change(prefs,base,path,L"progression/rank2",L"1",rows[0].Index({{L"1",L"M_SUP_002.2"}},L"")));
    auto fit = base;
    assert(Apply(fit,prefs.active,path));
    assert(fit.materia.front().armorVariant && !fit.progression.front().materia->front().armorVariant);
    assert(Change(prefs,base,path,L"",nullptr,-1));
    assert(!ApplySlots(fit.materia,{{L"1",L"M_MAG_005.2.armor"}},L""));

    // Simulate the game's result. The game determines masks and magnitudes.
    int calls = 0;
    const auto load = [](Record& record, const Materia& m) {
        record[0xE8] = std::byte(m.level);
        return true;
    };
    const auto calculate = [&](Affinities* result) {
        ++calls;
        const auto* weapon = reinterpret_cast<const SocketPair*>(result->weapon);
        const auto* armor = reinterpret_cast<const SocketPair*>(result->armor);
        assert(weapon->pairs + armor->pairs == 1 && result->equipment[1] == 42);
        const auto& pair = weapon->pairs ? *weapon : *armor;
        assert(pair.spell[0x13C] == std::byte{1} && pair.support[0x13C] == std::byte{1});
        assert(pair.spell[0xF0] == std::byte{1} && pair.support[0xF0] == std::byte{0});
        assert(pair.spell[0xE8] == std::byte{2} && pair.support[0xE8] == std::byte{1});
        result->statusResistance[0] = 99;
        if (weapon->pairs) {
            result->attackElements = 3;
            result->attackBonus = 0.125f;
        } else result->resistance = {2,2,0,0};
    };
    Affinities state{};
    state.equipment[1] = 42;
    auto slots = base.materia;
    slots[1].id = L"M_MAG_108";
    fit_elemental::Apply(state,slots,load,calculate);
    assert(calls==1 && !state.attackElements && state.resistance[0]==2 && state.resistance[1]==2);
    fit_elemental::Apply(state,slots,load,calculate);
    assert(calls==1);
    slots[0].armorVariant=false;
    std::reverse(slots.begin(),slots.end());
    fit_elemental::Apply(state,slots,load,calculate);
    assert(calls==2 && state.attackElements==3 && state.attackBonus==0.125f);
    assert(state.resistance[0]==2 && !state.statusResistance[0] && !state.weapon && !state.armor);
    fit_elemental::Apply(state,slots,load,calculate);
    state = {};
    fit_elemental::Apply(state,slots,[](Record&,const Materia&){return false;},calculate);
    slots[0].id=L"M_MAG_001";
    fit_elemental::Apply(state,slots,load,calculate);
    slots[0].id=L"M_MAG_109";
    slots[0].link=0;
    fit_elemental::Apply(state,slots,load,calculate);
    assert(calls==2 && !state.attackElements && !state.resistance[0]);
}

void TestLinks(Store& prefs) {
    const std::wstring path = L"test/links";
    Effects fit;
    fit.materia = {{L"M_MAG_004",1,1}, {L"M_SUP_001",1,1}};
    auto rank = fit.materia;
    rank.push_back({L"M_MAG_001",2});
    fit.progression.push_back({500,rank});
    const auto controls = Controls(fit,L"materia");
    assert(controls.size() == 12);
    for (int pair=0;pair<4;++pair) {
        assert(controls[3*pair].id==std::to_wstring(2*pair+1));
        assert(controls[3*pair+1].id==std::to_wstring(2*pair+2));
        assert(controls[3*pair+2].id==L"link"+std::to_wstring(pair+1));
        const auto& toggle=controls[3*pair+2];
        assert(toggle.label==L"Linked" && toggle.kind==RF_NODE_CHECK && toggle.choices.size()==2);
        assert(toggle.initial==unsigned(pair==0));
    }
    assert(!controls[0].choices[1].icon);
    for (const auto& c:controls[0].choices) {
        if (c.value==L"M_MAG_004.1") assert(c.icon && !wcscmp(c.icon,L"native:U_Icon_Materia_Green"));
        if (c.value==L"M_SUP_001.1") assert(c.icon && !wcscmp(c.icon,L"native:U_Icon_Materia_Blue"));
    }
    assert(Change(prefs,fit,path,L"materia",L"link1",0));
    auto edited = fit;
    assert(Apply(edited,prefs.saved,path) && !edited.materia[0].link && !edited.materia[1].link);
    std::array<int,8> state{};
    assert(LinkStates(fit,prefs.active,path,L"progression/rank2",state) && !state[0]);
    assert(Change(prefs,fit,path,L"progression/rank2",L"link1",1));
    assert(LinkStates(fit,prefs.active,path,L"progression/rank2",state) && state[0]==1 && state[1]==1);
    assert(LinkStates(fit,prefs.active,path,L"materia",state) && !state[0]);
    assert(Change(prefs,fit,path,L"progression/rank2",L"link1",-1));
    assert(Change(prefs,fit,path,L"materia",L"link2",1));
    assert(!Change(prefs,fit,path,L"materia",L"link3",2));
    assert(LinkStates(fit,prefs.active,path,L"materia",state) && state[2]==2 && state[3]==2);
    assert(Change(prefs,fit,path,L"materia",L"4",6));
    Store reload(prefs.file);
    edited = fit;
    assert(Apply(edited,reload.active,path));
    assert(!edited.materia[0].link && !edited.materia[1].link);
    const auto& upgraded = *edited.progression.front().materia;
    assert(!upgraded[0].link && !upgraded[1].link && upgraded[2].link==2 && upgraded[3].link==2);
    assert(Change(prefs,fit,path,L"materia",nullptr,-1) && prefs.saved.empty());
    edited = fit;
    assert(Apply(edited,prefs.saved,path) && edited.materia[0].link == 1 && edited.materia[1].link == 1);

    // A gap in the list must not change the slot numbers in a saved pair.
    Values sparse{{L"8",L"M_MAG_001.1"},{L"link4",L"2-8"}};
    auto slots = fit.materia;
    assert(ApplySlots(slots,sparse,L"") && slots.size() == 3);
    assert(!slots[0].link && slots[1].link == 4 && slots[2].link == 4);
    for (auto bad : {L"1-1",L"0-2",L"1-9",L"4-2",L"1+2",L"2"}) {
        sparse[L"link4"] = bad;
        assert(!ApplySlots(slots,sparse,L""));
    }
    std::array<int,8> links{};
    assert(ConfigureLinks(links,{{L"link1",L"1-8"},{L"link2",L"2-7"},{L"link3",L"3-6"},{L"link4",L"4-5"}},L""));
    assert((links == std::array<int,8>{1,2,3,4,4,3,2,1}));
    links={0,0,1,1};
    assert(ConfigureLinks(links,{{L"link1",L"1"}},L""));
    assert(links[2]==1 && links[3]==1 && links[0]==links[1] && links[0]==2);
}

void TestProgression(Store& prefs) {
    const std::wstring path = L"test/progression";
    Effects base;
    base.rarity = 1;
    base.materia = {{L"M_MAG_001",1}};
    base.progression.push_back({100,std::vector<Materia>{{L"M_MAG_001",2}}});
    base.progression.push_back({300,std::nullopt});
    const auto set = [&](const wchar_t* id, int index) {
        return Change(prefs,base,path,L"progression",id,index);
    };
    assert(set(L"rarity",3) && set(L"cap",5));
    assert(!set(L"ap2",4)); // Below the new starting rank.
    assert(set(L"ap4",25) && set(L"ap5",50));
    assert(Change(prefs,base,path,L"progression/rank4",L"1",1));
    assert(prefs.pending && prefs.active.size()==1);
    assert(prefs.active.at(path+L"/progression/rank4/1")==L"none");
    assert(Change(prefs,base,path,L"stats",L"attack",110));
    auto current=base;
    assert(Apply(current,prefs.active,path) && current.modifiers[0].percent==20);
    assert(current.rarity==1 && current.progression.front().totalAp==100);
    assert(Change(prefs,base,path,L"stats",nullptr,-1) && prefs.pending);
    auto edited = base;
    Store reload(prefs.file);
    assert(Apply(edited,reload.active,path));
    assert(edited.rarity == 3 && edited.progression.size() == 2);
    assert(ResolveProgression(edited,24).rank == 3);
    assert(ResolveProgression(edited,25).rank == 4 && ResolveProgression(edited,25).materia.empty());
    assert(ResolveProgression(edited,74).nextRankAp == 75);
    assert(ResolveProgression(edited,75).rank == 5 && ResolveProgression(edited,75).materia[0].level == 2);
    assert(set(L"rarity",5));
    edited = base;
    assert(Apply(edited,prefs.saved,path) && edited.progression.empty() && StartingRank(edited) == 5);
    assert(set(nullptr,-1) && prefs.saved.empty());
    edited = base;
    assert(Apply(edited,prefs.saved,path) && ResolveProgression(edited,100).rank == 2);
    assert(edited.progression[1].totalAp == 300 && !edited.progression[1].materia);
    base.progression.clear();
    assert(set(L"cap",5));
    edited = base;
    assert(Apply(edited,prefs.saved,path) && edited.progression.size() == 4);
    assert(ResolveProgression(edited,7499).rank == 4 && ResolveProgression(edited,7500).rank == 5);
    assert(set(nullptr,-1));
    base.familyStartingRank = 5;
    assert(set(L"rarity",2) && set(L"cap",4));
    edited = base;
    assert(Apply(edited,prefs.saved,path) && StartingRank(edited) == 2 && edited.progression.size() == 2);
    assert(set(nullptr,-1) && prefs.saved.empty());
    auto rows = ProgressionControls(base,1,5);
    assert(rows.size()==6 && rows.back().choices.size()<=512);
    assert(!Apply(edited,{{path+L"/progression/rarity",L"6"}},path));
    base.familyStartingRank.reset();
    base.progression = {{INT_MAX,std::nullopt}};
    assert(!set(L"cap",5)); // An extra step would overflow cumulative AP.
}

void TestStyle() {
    std::set<std::wstring> portraits, icons;
    for (int i=0;i<player_roster::outfitCount;++i) {
        RF_RowStyle style{};
        Style(L"",player_roster::characters[i].profile,&style);
        assert(!style.flags && style.icon && portraits.insert(style.icon).second);
    }
    for (const auto& row:Controls({},L"stats")) {
        RF_RowStyle style{};
        Style(L"cloud/test/stats",row.id.c_str(),&style);
        assert(style.flags==RF_ROW_LIVE && style.icon && icons.insert(style.icon).second);
    }
    for (auto section:{L"materia",L"progression/rank2",L"passives"}) {
        const auto path=std::wstring(L"cloud/test/")+section;
        for (const auto& row:Controls({},section)) {
            RF_RowStyle style{};
            Style(path.c_str(),row.id.c_str(),&style);
            assert(style.flags & RF_ROW_LIVE);
            assert(bool(style.flags & RF_ROW_SWITCH)==(row.id.substr(0,4)==L"link"));
            assert(bool(style.flags & RF_ROW_DIVIDER_BEFORE)==(row.id==L"3" || row.id==L"5" || row.id==L"7"));
        }
    }
    RF_RowStyle staged{};
    Style(L"cloud/test/progression",L"rarity",&staged);
    assert(!staged.flags && !staged.icon);
}

int wmain(int argc,wchar_t** argv) {
    TestStyle();
    assert(argc==2);
    Store prefs(argv[1]);
    assert(prefs.valid && prefs.saved.empty());
    TestElemental(prefs);
    TestLinks(prefs);
    TestAccessoryControls();
    TestProgression(prefs);
    Effects base;
    base.modifiers[0].percent=5;
    base.materia={{L"M_MAG_001",1,1},{L"M_SUP_004",1,1}};
    base.progression.push_back({500,base.materia});
    base.passives.autoLife=true;
    const std::wstring path=L"tifa/PC0002_10_Tifa_Loveless";
    const std::wstring sibling=L"tifa/PC0002_08_Tifa_CostaClothing";
    auto statsPage=Controls(base,L"stats");
    assert(statsPage.size()==12 && statsPage[0].initial==95);
    assert(Change(prefs,base,path,L"stats",L"attack",103));
    assert(Change(prefs,base,sibling,L"stats",L"attack",102));
    assert(Change(prefs,base,path,L"passives",L"autoLife",0));
    assert(Change(prefs,base,path,L"passives",L"haste",1));
    assert(!Change(prefs,base,path,L"passives",L"autoLife",2));
    auto slots=Controls(base,L"materia");
    assert(slots.size()==12 && slots.front().choices.size()<=512);
    assert(!Change(prefs,base,path,L"materia",L"3",2)); // Duplicate Healing.
    assert(Change(prefs,base,path,L"materia",L"1",3));
    assert(prefs.active==prefs.saved && !prefs.pending);
    Store reload(argv[1]);
    assert(reload.active==prefs.saved);
    auto applied=base;
    assert(Apply(applied,prefs.active,path));
    assert(applied.modifiers[0].percent==13 && !applied.passives.autoLife);
    assert(applied.passives.effects.size()==1 && applied.passives.effects[0]==L"haste");
    assert(applied.materia[0].level==2 && applied.materia[0].link==1);
    assert(applied.progression.front().materia->front().level==2);
    assert(Change(prefs,base,path,L"materia",L"1",1));
    applied=base;
    assert(Apply(applied,prefs.saved,path) && applied.materia.size()==1 && applied.materia[0].link==0);
    assert(Change(prefs,base,path,L"passives",nullptr,-1));
    assert(prefs.saved.size()==3 && prefs.active==prefs.saved);
    assert(Change(prefs,base,path,L"",nullptr,-1));
    assert(prefs.saved.size()==1 && prefs.saved.at(sibling+L"/stats/attack")==L"12");
    assert(!Change(reload,base,path,L"stats",L"attack",103)); // Stale writer.
    assert(reload.revision==0 && reload.active==reload.saved);
    assert(Change(prefs,base,sibling,L"stats",L"attack",-1) && prefs.saved.empty());
    assert(prefs.active.empty() && !prefs.pending);
    std::ofstream(prefs.file)<<"unexpected file";
    assert(!Store(argv[1]).valid && !Change(prefs,base,path,L"passives",L"haste",1));
    std::cout<<"Outfit Editor persistence, AP progression, linked Materia, validation, and scoped reset passed\n";
}
