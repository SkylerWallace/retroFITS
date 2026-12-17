#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "OutfitEditor.h"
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

void TestLinks(Store& prefs) {
    const std::wstring path = L"test/links";
    Effects fit;
    fit.materia = {{L"M_MAG_004",1,1}, {L"M_SUP_001",1,1}};
    auto rank = fit.materia;
    rank.push_back({L"M_MAG_001",2});
    fit.progression.push_back({500,rank});
    const auto controls = Controls(fit,L"materia");
    assert(controls.size() == 12 && controls[8].choices.size() == 30);
    assert(!controls[0].choices[1].icon);
    for (const auto& c:controls[0].choices) {
        if (c.value==L"M_MAG_004.1") assert(c.icon && !wcscmp(c.icon,L"native:U_Icon_Materia_Green"));
        if (c.value==L"M_SUP_001.1") assert(c.icon && !wcscmp(c.icon,L"native:U_Icon_Materia_Blue"));
    }
    assert(controls[8].choices[0].label == L"Default (1 + 2)");
    assert(Change(prefs,fit,path,L"materia",L"link1",1)); // Unlink the preset.
    auto edited = fit;
    assert(Apply(edited,prefs.saved,path) && !edited.materia[0].link && !edited.materia[1].link);
    assert(Change(prefs,fit,path,L"materia",L"link1",-1));
    assert(Change(prefs,fit,path,L"materia",L"link2",3)); // Slots 1 and 3.
    assert(!Change(prefs,fit,path,L"materia",L"link3",2)); // Slot 1 is taken.
    Store reload(prefs.file);
    edited = fit;
    assert(Apply(edited,reload.active,path));
    assert(!edited.materia[0].link && !edited.materia[1].link);
    const auto& upgraded = *edited.progression.front().materia;
    assert(upgraded[0].link == 2 && !upgraded[1].link && upgraded[2].link == 2);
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

int wmain(int argc,wchar_t** argv) {
    assert(argc==2);
    Store prefs(argv[1]);
    assert(prefs.valid && prefs.saved.empty());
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
    assert(prefs.active.empty());
    Store reload(argv[1]);
    assert(reload.active==prefs.saved);
    auto applied=base;
    assert(Apply(applied,reload.active,path));
    assert(applied.modifiers[0].percent==13 && !applied.passives.autoLife);
    assert(applied.passives.effects.size()==1 && applied.passives.effects[0]==L"haste");
    assert(applied.materia[0].level==2 && applied.materia[0].link==1);
    assert(applied.progression.front().materia->front().level==2);
    assert(Change(prefs,base,path,L"materia",L"1",1));
    applied=base;
    assert(Apply(applied,prefs.saved,path) && applied.materia.size()==1 && applied.materia[0].link==0);
    assert(Change(prefs,base,path,L"passives",nullptr,-1));
    assert(prefs.saved.size()==3);
    assert(Change(prefs,base,path,L"",nullptr,-1));
    assert(prefs.saved.size()==1 && prefs.saved.at(sibling+L"/stats/attack")==L"12");
    assert(!Change(reload,base,path,L"stats",L"attack",103)); // Stale writer.
    assert(Change(prefs,base,sibling,L"stats",L"attack",-1) && prefs.saved.empty());
    std::ofstream(prefs.file)<<"unexpected file";
    assert(!Store(argv[1]).valid && !Change(prefs,base,path,L"passives",L"haste",1));
    std::cout<<"Outfit Editor persistence, AP progression, linked Materia, validation and scoped reset passed\n";
}
