#pragma once
#include "OutfitEffects.h"
#include "MateriaCatalog.h"
#include "PlayerRoster.h"
#include "third_party/reFramework/SettingsPage.h"
#include <fstream>
#include <map>
#include <windows.h>

namespace outfit_editor {
using namespace outfit_effects;
using Values = std::map<std::wstring, std::wstring>;
namespace fs = std::filesystem;

// Only stable ASCII identifiers and signed integer values are persisted.
// Never edit an installed sidecar, a deployment receipt, or a save slot.
inline std::wstring Wide(const std::string& s) { return {s.begin(), s.end()}; }
inline bool Read(const fs::path& file, Values& result) {
    if (!fs::exists(file)) return true;
    if (!fs::is_regular_file(file) || fs::file_size(file) > 4 * 1024 * 1024) return false;
    std::ifstream input(file);
    std::string line;
    if (!std::getline(input, line) || line != "retroFITS-outfits-v1") return false;
    while (std::getline(input, line)) {
        auto split = line.find('=');
        if (!split || split == line.npos || split + 1 == line.size() || line.size() > 240 ||
            line.find('=', split + 1) != line.npos ||
            line.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_/=-.") != line.npos ||
            !result.emplace(Wide(line.substr(0, split)), Wide(line.substr(split + 1))).second) return false;
    }
    return input.eof() && !input.bad();
}

struct Store {
    fs::path file;
    Values active, saved;
    bool valid{}, pending{};
    std::uint64_t revision{};
    explicit Store(const fs::path& path) : file(path) {
        try {
            if (file.empty() || !Read(file, saved)) return;
            active = saved;
            valid = true;
        } catch (...) {}
    }
    bool Save(Values next, Values live) {
        Values disk;
        if (!valid || !Read(file, disk) || disk != saved) return false;
        if (next == saved) return true;
        auto temp = file;
        temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        std::string bytes = "retroFITS-outfits-v1\n";
        for (const auto& [key, value] : next) {
            for (auto c : key) bytes.push_back(static_cast<char>(c));
            bytes += '=';
            for (auto c : value) bytes.push_back(static_cast<char>(c));
            bytes += '\n';
        }
        if (bytes.size() > 4 * 1024 * 1024) return false;
        HANDLE h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD written{};
        bool ok = WriteFile(h, bytes.data(), DWORD(bytes.size()), &written, nullptr) &&
                  written == bytes.size() && FlushFileBuffers(h);
        CloseHandle(h);
        if (!ok || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temp.c_str());
            return false;
        }
        saved.swap(next);
        if (active != live) {
            active.swap(live);
            ++revision;
        }
        pending = active != saved;
        return true;
    }
};

struct Option {
    std::wstring value, label;
    const wchar_t* icon{};
};

inline const wchar_t* MateriaIcon(unsigned type) {
    static constexpr const wchar_t* icons[] = {
        L"native:U_Icon_Materia_Green", L"native:U_Icon_Materia_Blue",
        L"native:U_Icon_Materia_Yellow", L"native:U_Icon_Materia_Purple",
        L"native:U_Icon_Materia_Red"
    };
    return type < std::size(icons) ? icons[type] : nullptr;
}
struct Control {
    std::wstring id, label, help;
    unsigned kind{};
    std::vector<Option> choices;
    unsigned initial{};
    unsigned Index(const Values& source, const std::wstring& prefix) const {
        auto found = source.find(prefix + id);
        if (found != source.end())
            for (unsigned i = 0; i < choices.size(); ++i)
                if (choices[i].value == found->second) return i;
        return initial;
    }
};

inline Control Check(std::wstring id, const wchar_t* label, const wchar_t* help, bool value) {
    return {id, label, help, RF_NODE_CHECK, {{L"0",L"Off"},{L"1",L"On"}}, unsigned(value)};
}

inline bool RankPage(std::wstring_view category) {
    constexpr std::wstring_view prefix = L"progression/rank";
    return category.size() == prefix.size()+1 && category.substr(0,prefix.size()) == prefix &&
           category.back() >= L'1' && category.back() <= L'5';
}

inline void Style(const wchar_t* route, const wchar_t* id, RF_RowStyle* out) noexcept {
    static constexpr const wchar_t* portraits[] = {
        L"native:U_Icon_Chara_00", L"native:U_Icon_Chara_01", L"native:U_Icon_Chara_02",
        L"native:U_Icon_Chara_03", L"native:U_Icon_Chara_04", L"native:U_Icon_Chara_05",
        L"native:U_Icon_Chara_06", L"native:U_Icon_Chara_07", L"native:U_Icon_Chara_08"
    };
    static_assert(std::size(portraits)==player_roster::outfitCount);
    static constexpr const wchar_t* icons[] = {
        L"native:U_Icon_PhysicalAttack", L"native:U_Icon_MagicalAttack",
        L"native:U_Icon_PhysicalDefense", L"native:U_Icon_MagicalDefense",
        L"native:U_Icon_Strength", L"native:U_Icon_MagicalPower",
        L"native:U_Icon_Vitality", L"native:U_Icon_Mind",
        L"native:U_Icon_Luck", L"native:U_Icon_Quick",
        L"native:U_Icon_CoreSkill_HPUp", L"native:U_Icon_CoreSkill_MPUp"
    };
    static_assert(std::size(icons)==std::size(stats));
    const std::wstring_view path(route), key(id);
    if (path.empty()) {
        for (size_t i=0; i<std::size(portraits); ++i)
            if (key==player_roster::characters[i].profile) out->icon=portraits[i];
        return;
    }
    auto first=path.find(L'/');
    if (first==path.npos) return;
    auto second=path.find(L'/',first+1);
    if (second==path.npos) return;
    const auto category=path.substr(second+1);
    if (category==L"stats") {
        out->flags=RF_ROW_LIVE;
        for (size_t i=0;i<std::size(stats);++i) {
            std::string_view name(stats[i].key);
            if (std::equal(name.begin(),name.end(),key.begin(),key.end())) out->icon=icons[i];
        }
    } else if (category==L"passives") {
        out->flags=RF_ROW_LIVE;
    } else if (category==L"materia" || RankPage(category)) {
        out->flags=RF_ROW_LIVE;
        if (key==L"3" || key==L"5" || key==L"7") out->flags|=RF_ROW_DIVIDER_BEFORE;
        if (key.substr(0,4)==L"link") out->flags|=RF_ROW_SWITCH;
    }
}

inline int StartingRank(const Effects& fit) {
    return fit.familyStartingRank.value_or(fit.rarity.value_or(1));
}

// Store the cost of a single step. Converting to cumulative AP at load time
// keeps thresholds increasing even when the player changes the first step.
inline int DefaultCost(const Effects& fit, size_t step) {
    if (step < fit.progression.size())
        return fit.progression[step].totalAp - (step ? fit.progression[step-1].totalAp : 0);
    constexpr int costs[] = {500, 1000, 2000, 4000};
    return costs[step];
}

inline std::vector<Control> ProgressionControls(const Effects& base, int start, int cap) {
    const wchar_t* names[] = {L"Common", L"Uncommon", L"Rare", L"Epic", L"Legendary"};
    const auto rarity = base.rarity ? names[*base.rarity-1] : L"Unrated";
    Control quality{L"rarity", L"Rarity", L"Sets the starting rank. Earned AP stays with the FIT.",
        RF_NODE_CHOICE, {{L"inherit", std::wstring(L"Default (") + rarity + L")"}}};
    Control limit{L"cap", L"Maximum Rank", L"Limit upgrades or extend progression. Default keeps the original number of upgrades.",
        RF_NODE_CHOICE, {{L"inherit",L"Default"}, {L"1",L"No upgrades"}}};
    for (int rank = 1; rank <= maxFitRank; ++rank) {
        auto number = std::to_wstring(rank);
        quality.choices.push_back({number, names[rank-1] + std::wstring(L" (Rank ") + number + L")"});
        if (rank > 1) limit.choices.push_back({number, L"Up to Rank " + number});
    }
    std::vector<Control> rows{std::move(quality),std::move(limit)};
    for (int rank = start+1; rank <= cap; ++rank) {
        auto number = std::to_wstring(rank);
        auto cost = std::to_wstring(DefaultCost(base,rank-start-1));
        Control row{L"ap" + number, L"AP to Rank " + number, L"Additional AP required from the previous rank.",
                    RF_NODE_SEARCH, {{L"inherit", L"Default (" + cost + L" AP)"}}};
        // Keep the native search popup below its 512-choice limit.
        auto addCosts = [&](int first, int last, int step) {
            for (int ap = first; ap <= last; ap += step) {
                auto amount = std::to_wstring(ap);
                row.choices.push_back({amount, amount + L" AP"});
            }
        };
        addCosts(1,100,1);
        addCosts(110,1000,10);
        addCosts(1050,10000,50);
        addCosts(10500,50000,500);
        rows.push_back(std::move(row));
    }
    return rows;
}

inline std::vector<Control> Controls(const Effects& base, const std::wstring& category) {
    std::vector<Control> result;
    if (category == L"stats") {
        for (size_t i = 0; i < std::size(stats); ++i) {
            int original = base.modifiers[i].percent;
            Control row{Wide(stats[i].key), stats[i].label, L"Percentage modifier while equipped.", RF_NODE_SLIDER};
            auto add = [&](int value) {
                if (value == original) row.initial = unsigned(row.choices.size());
                auto n = std::to_wstring(value);
                row.choices.push_back({n, n + L"%"});
            };
            if (original < -90) add(original);
            for (int value = -90; value <= 100; ++value) add(value);
            if (original > 100) add(original);
            result.push_back(std::move(row));
        }
    } else if (category == L"passives") {
        const auto& p = base.passives;
        result.push_back(Check(L"regen", L"Regen", L"Gain Regen at battle start.", p.regenOnBattleStart));
        result.push_back(Check(L"autoLife", L"Auto-Life (Revival Earrings)", L"Revive once per battle without consuming an accessory.", p.autoLife));
        for (const auto& effect : passiveDefinitions)
            result.push_back(Check(effect.id, effect.name, effect.description,
                std::find(p.effects.begin(), p.effects.end(), effect.id) != p.effects.end()));
    } else if (category == L"materia" || RankPage(category)) {
        const bool specific = RankPage(category);
        const auto inherit = specific ? L"Follow FIT settings" : L"Follow FIT rank";
        std::vector<Option> options{{L"inherit", inherit}, {L"none", L"Empty"}};
        for (const auto& m : materia_catalog::entries) {
            if (m.type == 4) continue; // Summon sockets are separate.
            for (int level = 1; level <= m.maxLevel; ++level) {
                const auto value = m.id + std::wstring(L".") + std::to_wstring(level);
                const auto suffix = L" Lv. " + std::to_wstring(level);
                if (m.id == elementalId) {
                    options.push_back({value, L"Elemental (Weapon)" + suffix, MateriaIcon(m.type)});
                    options.push_back({value + L".armor", L"Elemental (Armor)" + suffix, MateriaIcon(m.type)});
                } else {
                    options.push_back({value, m.searchName + suffix, MateriaIcon(m.type)});
                }
            }
        }
        auto addSlot = [&](int i) {
            auto slot = std::to_wstring(i + 1);
            result.push_back({slot, L"Materia " + slot,
                specific ? L"Override this slot only at this rank. Each Materia can appear only once." :
                           L"Override this slot at every rank. Each Materia can appear only once.",
                RF_NODE_SEARCH, options});
            if (specific || size_t(i) >= base.materia.size()) return;
            const auto& original = base.materia[i];
            for (const auto& m : materia_catalog::entries) {
                if (m.id != original.id) continue;
                result.back().choices[0].icon = MateriaIcon(m.type);
                const auto side = original.id != elementalId ? L"" : original.armorVariant ? L" Armor" : L" Weapon";
                result.back().choices[0].label = L"Default (" + std::wstring(m.searchName) + side +
                        L" Lv. " + std::to_wstring(original.level) + L")";
            }
        };
        // A single selection sets both ends. There is never a half-saved pair.
        for (int link = 1; link <= 4; ++link) {
            addSlot(2*link-2);
            addSlot(2*link-1);
            const size_t right=2*link-1;
            const bool linked=right<base.materia.size() && base.materia[right].link &&
                base.materia[right].link==base.materia[right-1].link;
            result.push_back(Check(L"link"+std::to_wstring(link),L"Linked",
                L"Link the two Materia above. Both slots must contain compatible Materia for the effect to work.",linked));
        }
    }
    return result;
}

// Address the original eight slots before empty entries are compacted.
// Preserve earlier explicit slot pairs until a switch changes their endpoints.
inline bool ConfigureLinks(std::array<int, 8>& links, const Values& values, const std::wstring& prefix) {
    std::array<int, 8> selected{};
    std::array<int, 4> switches{};
    for (int link = 1; link <= 4; ++link) {
        auto it = values.find(prefix + L"link" + std::to_wstring(link));
        if (it == values.end()) continue;
        const auto& pair = it->second;
        if (pair==L"0" || pair==L"1") {
            switches[link-1]=pair==L"1" ? 1 : -1;
            continue;
        }
        std::replace(links.begin(), links.end(), link, 0);
        if (pair == L"none") continue;
        if (pair.size() != 3 || pair[1] != L'-' || pair[0] < L'1' || pair[2] > L'8' || pair[0] >= pair[2])
            return false;
        const auto a = pair[0] - L'1', b = pair[2] - L'1';
        if (selected[a] || selected[b]) return false;
        selected[a] = selected[b] = link;
    }
    for (size_t i = 0; i < links.size(); ++i)
        if (selected[i]) links[i] = selected[i];
    for (size_t pair=0;pair<switches.size();++pair) {
        if (!switches[pair]) continue;
        const auto left=pair*2, right=left+1;
        links[left]=links[right]=0;
        if (switches[pair]<0) continue;
        // Authors can use an arbitrary link ID for an unrelated pair.
        int id=int(pair)+1;
        if (std::find(links.begin(),links.end(),id)!=links.end()) {
            for (id=1;id<=4;++id)
                if (std::count(links.begin(),links.end(),id)<2) break;
            std::replace(links.begin(),links.end(),id,0);
        }
        links[left]=links[right]=id;
    }
    return true;
}

// Reapply slot overrides to each authored rank without changing AP or inventory.
inline bool ApplySlots(std::vector<Materia>& slots, const Values& values, const std::wstring& prefix) {
    std::array<int, 8> links{};
    if (slots.size() > links.size()) return false;
    for (size_t i = 0; i < slots.size(); ++i) links[i] = slots[i].link;
    if (!ConfigureLinks(links, values, prefix)) return false;
    std::vector<Materia> next;
    for (size_t i = 0; i < 8; ++i) {
        auto found = values.find(prefix + std::to_wstring(i + 1));
        if (found == values.end()) {
            if (i < slots.size()) {
                next.push_back(slots[i]);
                next.back().link = links[i];
            }
        } else if (found->second != L"none") {
            auto split = found->second.find(L'.');
            if (split == std::wstring::npos) return false;
            const auto id = found->second.substr(0, split);
            auto level = found->second.substr(split + 1);
            const auto suffix = level.find(L'.');
            const bool armor = suffix != std::wstring::npos;
            if (armor) {
                if (id != elementalId || level.substr(suffix) != L".armor") return false;
                level.resize(suffix);
            }
            bool valid = false;
            for (const auto& m : materia_catalog::entries) {
                if (m.id != id || m.type == 4 || level.size() != 1 || level[0] < L'1' || level[0] > L'0' + m.maxLevel) continue;
                next.push_back({id, level[0] - L'0', links[i], armor});
                valid = true;
                break;
            }
            if (!valid) return false;
        }
    }
    for (auto& m : next) {
        if (std::count_if(next.begin(), next.end(), [&](const auto& other){return other.id == m.id;}) != 1)
            return false;
        if (m.link && std::count_if(next.begin(), next.end(), [&](const auto& other){return other.link == m.link;}) != 2)
            m.link = 0;
    }
    slots = std::move(next);
    return true;
}

struct RankPlan {
    int start{}, cap{};
    bool customRarity{};

    bool Read(const Effects& base, const Values& values, const std::wstring& path) {
        const auto prefix = path + L"/progression/";
        auto rankValue = [&](const wchar_t* id, int fallback) {
            const auto it = values.find(prefix + id);
            if (it == values.end()) return fallback;
            const auto& s = it->second;
            return s.size() == 1 && s[0] >= L'1' && s[0] <= L'5' ? s[0]-L'0' : 0;
        };
        customRarity = values.count(prefix + L"rarity") != 0;
        start = rankValue(L"rarity", StartingRank(base));
        cap = rankValue(L"cap", (std::min)(maxFitRank, start + int(base.progression.size())));
        if (!start || !cap) return false;
        cap = (std::max)(start,cap);
        return true;
    }
};

// Resolve the displayed switch against the same authored rank and overrides
// used in gameplay. Preserve the switch position even with one empty slot.
inline bool LinkStates(const Effects& base,const Values& values,const std::wstring& path,
                       const std::wstring& category,std::array<int,8>& links) {
    const auto* slots=&base.materia;
    const bool specific=RankPage(category);
    if (specific) {
        RankPlan plan;
        if (!plan.Read(base,values,path)) return false;
        const int steps=category.back()-L'0'-plan.start;
        for (int step=0;step<steps && size_t(step)<base.progression.size();++step)
            if (base.progression[step].materia) slots=&*base.progression[step].materia;
    }
    if (slots->size()>links.size()) return false;
    links.fill(0);
    for (size_t i=0;i<slots->size();++i) links[i]=(*slots)[i].link;
    Values overrides;
    for (int pair=1;pair<=4;++pair) {
        const auto key=L"link"+std::to_wstring(pair);
        auto entry=values.end();
        if (specific) entry=values.find(path+L"/"+category+L"/"+key);
        if (entry==values.end()) entry=values.find(path+L"/materia/"+key);
        if (entry!=values.end()) overrides.emplace(key,entry->second);
    }
    return ConfigureLinks(links,overrides,L"");
}

inline bool ApplyProgression(Effects& fit, const Values& values, const std::wstring& path) {
    const auto prefix = path + L"/progression/";
    const auto common = path + L"/materia/";
    const auto first = values.lower_bound(prefix);
    if (first == values.end() || first->first.compare(0,prefix.size(),prefix) != 0) {
        if (!ApplySlots(fit.materia, values, common)) return false;
        for (auto& rank : fit.progression)
            if (rank.materia && !ApplySlots(*rank.materia, values, common)) return false;
        return true;
    }

    RankPlan plan;
    if (!plan.Read(fit,values,path)) return false;
    if (plan.customRarity) {
        fit.rarity = plan.start;
        fit.familyStartingRank = plan.start;
    }
    std::vector<RankUpgrade> upgrades;
    auto authored = fit.materia;
    int total = 0;
    for (int rank = plan.start; rank <= plan.cap; ++rank) {
        const auto number = std::to_wstring(rank);
        if (rank > plan.start) {
            const size_t step = rank - plan.start - 1;
            if (step < fit.progression.size() && fit.progression[step].materia)
                authored = *fit.progression[step].materia;
            int cost = DefaultCost(fit,step);
            auto it = values.find(prefix + L"ap" + number);
            if (it != values.end()) {
                const auto& s = it->second;
                if (s.empty() || s.size() > 5 || s.find_first_not_of(L"0123456789") != s.npos) return false;
                cost = std::stoi(s);
                if (cost > 50000) return false;
            }
            if (cost <= 0 || cost > INT_MAX - total) return false;
            total += cost;
        }
        // Layer before compacting empty slots. Only authored loadouts carry
        // forward, so editing one rank never leaks into the next one.
        Values slots;
        for (const auto& scope : {common, prefix + L"rank" + number + L"/"}) {
            for (auto it = values.lower_bound(scope); it != values.end() &&
                 it->first.compare(0,scope.size(),scope) == 0; ++it)
                slots[it->first.substr(scope.size())] = it->second;
        }
        auto resolved = authored;
        if (!ApplySlots(resolved,slots,L"")) return false;
        if (rank == plan.start) fit.materia = std::move(resolved);
        else upgrades.push_back({total,std::move(resolved)});
    }
    fit.progression = std::move(upgrades);
    return true;
}

inline bool Apply(Effects& fit, const Values& values, const std::wstring& path) {
    for (size_t i = 0; i < std::size(stats); ++i) {
        auto value = values.find(path + L"/stats/" + Wide(stats[i].key));
        if (value == values.end()) continue;
        int percent = std::stoi(value->second);
        if (percent < -90 || percent > 100 || std::to_wstring(percent) != value->second) return false;
        fit.modifiers[i].percent = percent;
    }
    auto& p = fit.passives;
    for (const auto& row : Controls(fit, L"passives")) {
        auto it = values.find(path + L"/passives/" + row.id);
        if (it == values.end()) continue;
        if (it->second != L"0" && it->second != L"1") return false;
        bool on = it->second == L"1";
        if (row.id == L"regen") p.regenOnBattleStart = on;
        else if (row.id == L"autoLife") p.autoLife = on;
        else {
            auto effect = std::find(p.effects.begin(), p.effects.end(), row.id);
            if (on && effect == p.effects.end()) p.effects.push_back(row.id);
            if (!on && effect != p.effects.end()) p.effects.erase(effect);
        }
    }
    return ApplyProgression(fit,values,path);
}

inline bool Change(Store& store, const Effects& base, const std::wstring& path,
                   const std::wstring& category, const wchar_t* id, int index) {
    if (category!=L"stats" && category!=L"passives" && category!=L"materia" &&
        category!=L"progression" && !RankPage(category) && !category.empty()) return false;
    auto next = store.saved;
    auto prefix = path + L"/";
    if (!category.empty()) prefix += category + L"/";
    if (!id) {
        for (auto it = next.lower_bound(prefix); it != next.end() && it->first.compare(0, prefix.size(), prefix) == 0;)
            it = next.erase(it);
    } else {
        RankPlan plan;
        if (!plan.Read(base,store.saved,path)) return false;
        auto rows = category == L"progression" ? ProgressionControls(base,plan.start,plan.cap) : Controls(base,category);
        auto row = std::find_if(rows.begin(), rows.end(), [&](const auto& r){return r.id == id;});
        if (row == rows.end() || index < -1 || index >= int(row->choices.size())) return false;
        const bool linkSwitch=(category==L"materia" || RankPage(category)) && row->kind==RF_NODE_CHECK;
        if (index == -1 || (!linkSwitch && index == int(row->initial))) next.erase(prefix + id);
        else next[prefix + id] = row->choices[index].value;
    }
    auto check = base;
    if (!Apply(check,next,path)) return false;

    // Keep the current rank plan until restart. Per-rank Materia are live
    // even when the user is also staging an AP or rarity change.
    auto live=store.active;
    for (const auto& section : {L"/stats/", L"/passives/", L"/materia/", L"/progression/rank"}) {
        const auto scope=path+section;
        auto endOfScope=[&](auto it,auto end) {
            return it==end || it->first.compare(0,scope.size(),scope)!=0;
        };
        for (auto it=live.lower_bound(scope); !endOfScope(it,live.end());)
            it=live.erase(it);
        for (auto it=next.lower_bound(scope); !endOfScope(it,next.end()); ++it)
            live.insert(*it);
    }
    if (live!=next) {
        check=base;
        if (!Apply(check,live,path)) return false;
    }
    return store.Save(std::move(next),std::move(live));
}
}
