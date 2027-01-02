// Included beside the native FIT definitions. No world, save slot, or
// character model needs to be loaded to browse these pages at the title.
namespace fitPages {
using namespace outfit_editor;
constexpr const wchar_t* players[] = {
    L"Cloud",L"Barret",L"Tifa",L"Aerith",L"Red XIII",L"Yuffie",L"Cait Sith",L"Zack",L"Sephiroth"
};
static_assert(std::size(players) == kPlayerCount);

Store& Preferences() {
    static Store store([] {
        fs::path path = modular_outfit::SettingsPath();
        if (!path.empty()) path.replace_filename(L"retroFITS.outfits");
        return path;
    }());
    static const bool reported=[] {
        if (!store.valid) Log("Outfit Editor preferences unavailable. Keeping the original FIT definitions.\r\n");
        else if (!store.active.empty()) Log(("Outfit Editor loaded " + std::to_string(store.active.size()) +
            " saved values.\r\n").c_str());
        return true;
    }();
    (void)reported;
    return store;
}

std::wstring StockLabel(const CostumeLabel& costume) {
    if (costume.text.data[0] != L'$') return costume.text.data;
    std::string_view spec = costume.spec;
    if (spec.find("SoldierNoHelmet") != spec.npos) return L"Seventh Infantry";
    if (spec.find("Loveless") != spec.npos) return L"Loveless";
    if (spec.find("Sailor") != spec.npos) return L"Sailor";
    if (spec.find("Moogle") != spec.npos) return L"Moogle";
    if (spec.find("WelcomeDance") != spec.npos) return L"Welcome Dance";
    return costume.player == 0 ? L"EX-SOLDIER: First Class" : L"Standard";
}

struct Entry {
    std::wstring id, label;
    const Effects* base;
};

std::vector<Entry> Outfits(int player) {
    std::vector<Entry> entries;
    for (const auto& c : kCostumeLabels) {
        if (c.player != player || !std::strcmp(c.spec,kCloudFlashbackDirty)) continue;
        // Helmet variants share the bare outfit's gameplay definition.
        if (std::any_of(std::begin(kInfantryOutfits),std::end(kInfantryOutfits),
            [&](const auto& pair){return !std::strcmp(c.spec,pair.helmet);})) continue;
        if (auto base=StockEffects(c.spec)) entries.push_back({Wide(c.spec), StockLabel(c), base});
    }
    for (size_t i=0; i<importedOutfits.size(); ++i) {
        const auto& outfit=importedOutfits[i];
        const auto& fit=importedEffects[i];
        if (outfit.player!=player || !fit.equippable || fit.hidden) continue;
        auto label=CustomLabel(outfit);
        const auto& family=fit.OutfitLabel(outfit);
        if (!family.empty() && label!=family) label=family + L" - " + label;
        if (label.empty() || label.front()==L'$') label=L"Imported FIT";
        for (auto& c:label) if (c<L' ' || c==L'<') c=L' ';
        if (std::any_of(entries.begin(),entries.end(),[&](const auto& row){return row.label==label.substr(0,64);}))
            label=label.substr(0,54) + L" " + Wide(outfitPurchaseKeys[i].substr(0,8));
        entries.push_back({Wide(outfitPurchaseKeys[i]),label.substr(0,64),&fit});
    }
    return entries;
}

struct Page {
    int player{-1};
    std::wstring outfit, category, path;
    const Effects* base{};
    explicit Page(const std::wstring& route) {
        auto split=route.find(L'/');
        const auto name=route.substr(0,split);
        for (int i=0;i<kPlayerCount;++i)
            if (name==player_roster::characters[i].profile) player=i;
        if (player<0 || split==route.npos) return;
        auto end=route.find(L'/',split+1);
        outfit=route.substr(split+1,end-split-1);
        if (outfit.empty()) { player=-1; return; }
        path=route.substr(0,end);
        if (end!=route.npos) category=route.substr(end+1);
        for (const auto& row:Outfits(player)) if (row.id==outfit) base=row.base;
    }
};

int Describe(const wchar_t* route, RF_EmitRow emit, void* context) noexcept {
    try {
        auto& prefs=Preferences();
        if (!prefs.valid || !route || !emit) return 0;
        auto link=[&](const std::wstring& id,const std::wstring& label,const wchar_t* help) {
            RF_TreeRow row{id.c_str(),label.c_str(),help,RF_NODE_LINK};
            return emit(context,&row);
        };
        if (!*route) {
            for (int i=0;i<kPlayerCount;++i) {
                if (Outfits(i).empty()) continue;
                if (!link(player_roster::characters[i].profile,players[i],L"Customize this character's equippable FITs.")) return 0;
            }
            return RF_TREE_OK;
        }
        Page page(route);
        if (page.player<0) return 0;
        if (page.outfit.empty()) {
            for (const auto& row:Outfits(page.player))
                if (!link(row.id,row.label,L"Applies when equipped, across all saves. Appearance overrides remain cosmetic.")) return 0;
            return RF_TREE_OK;
        }
        if (!page.base) return 0;
        if (page.category.empty()) {
            if (!link(L"stats",L"Stats",L"Change percentage modifiers for this FIT.") ||
                !link(L"materia",L"Materia",L"Set fixed Materia without changing inventory or AP.") ||
                !link(L"passives",L"Combat Passives",L"Choose effects for this FIT in battle.") ||
                !link(L"progression",L"Rarity & Progression",L"Set rarity, AP costs, and Materia for each rank. Earned AP is preserved.")) return 0;
        } else {
            const auto prefix=std::wstring(route)+L"/";
            const bool progression=page.category==L"progression";
            RankPlan plan;
            if (progression && !plan.Read(*page.base,prefs.saved,page.path)) return 0;
            auto fields=progression ? ProgressionControls(*page.base,plan.start,plan.cap) : Controls(*page.base,page.category);
            const bool materia=page.category==L"materia" || RankPage(page.category);
            std::array<int,8> links{};
            if (materia && !LinkStates(*page.base,prefs.saved,page.path,page.category,links)) return 0;
            for (auto& field:fields) {
                std::vector<const wchar_t*> labels;
                for (auto& choice:field.choices) labels.push_back(choice.label.c_str());
                RF_TreeRow row{field.id.c_str(),field.label.c_str(),field.help.c_str(),field.kind,
                    uint32_t(labels.size()),labels.data(),field.initial,field.Index(prefs.saved,prefix),field.Index(prefs.active,prefix)};
                if (materia && field.kind==RF_NODE_CHECK) {
                    const auto left=2*(field.id.back()-L'1');
                    row.saved=row.active=links[left]!=0 && links[left]==links[left+1];
                }
                if (std::any_of(field.choices.begin(),field.choices.end(),[](const auto& c){return c.icon != nullptr;})) {
                    std::vector<const wchar_t*> icons;
                    for (const auto& choice:field.choices) icons.push_back(choice.icon);
                    row.kind=RF_NODE_ICON_SEARCH;
                    RF_IconSearchRow decorated{row,icons.data()};
                    if (!emit(context,&decorated.base)) return 0;
                } else if (!emit(context,&row)) return 0;
            }
            if (progression) {
                for (int rank=plan.start;rank<=plan.cap;++rank) {
                    auto number=std::to_wstring(rank);
                    if (!link(L"rank"+number,L"Rank "+number+L" Materia",L"Override Materia and links only at this rank.")) return 0;
                }
            }
        }
        return RF_TREE_OK | RF_TREE_RESET;
    } catch (...) { return 0; }
}

// Native previews and gameplay callbacks borrow pointers into Effects. Keep
// published versions stable and invalidate only the edited catalog entry.
struct FitCache {
    std::mutex mutex;
    std::map<const Effects*,const Effects*> resolved;
    std::deque<Effects> snapshots;
    std::array<std::atomic<std::uint64_t>,kPlayerCount> revisions{};
};

FitCache& Cache() {
    static FitCache cache;
    return cache;
}

int Edit(const wchar_t* route,const wchar_t* id,int index) noexcept {
    try {
        if (!route) return 0;
        Page page(route);
        if (!page.base) return 0;
        auto& prefs=Preferences();
        auto& cache=Cache();
        const std::lock_guard lock(cache.mutex);
        const auto before=prefs.revision;
        if (!Change(prefs,*page.base,page.path,page.category,id,index)) return 0;
        if (prefs.revision!=before) {
            cache.resolved.erase(page.base);
            ++cache.revisions[page.player];
            Log("Outfit Editor applied a live change.\r\n");
        }
        return 1;
    } catch (...) { return 0; }
}

int Pending() noexcept {
    try {
        const auto& prefs=Preferences();
        return prefs.valid && prefs.pending;
    } catch (...) { return 0; }
}

bool enabled{};
bool Register(const RF_DualHost* host) {
    static const RF_SettingsPageV2 descriptor=[] {
        RF_SettingsPageV2 page{fitsSettings::page,L"Outfit Editor",Describe,Edit,Pending};
        page.base.size=sizeof(page);
        page.base.version=RF_SETTINGS_PAGE_V2;
        return page;
    }();
    static const RF_StyledSettingsPage styled=[] {
        RF_StyledSettingsPage page{descriptor,Style};
        page.base.base.size=sizeof(page);
        return page;
    }();
    static const RF_TabbedSettingsPage tabbed=[] {
        RF_TabbedSettingsPage page{styled,[](const wchar_t* path) -> int { return path && !*path; }};
        page.base.base.base.size=sizeof(page);
        return page;
    }();
    enabled=host->registerPage(&tabbed.base.base.base) || host->registerPage(&styled.base.base) ||
        host->registerPage(&descriptor.base);
    return enabled || host->registerPage(&fitsSettings::page);
}

const Effects* Resolve(const Effects* base, int player, std::string_view id) {
    const auto& prefs=Preferences();
    if (!prefs.valid || player<0 || player>=kPlayerCount) return base;
    auto& cache=Cache();
    const std::lock_guard lock(cache.mutex);
    if (prefs.active.empty()) return base;
    auto found=cache.resolved.find(base);
    if (found!=cache.resolved.end()) return found->second;
    const auto path=std::wstring(player_roster::characters[player].profile)+L"/"+std::wstring(id.begin(),id.end());
    const auto first=prefs.active.lower_bound(path+L"/");
    if (first==prefs.active.end() || first->first.compare(0,path.size()+1,path+L"/")!=0)
        return cache.resolved.emplace(base,base).first->second;
    auto fit=*base;
    try {
        if (!Apply(fit,prefs.active,path)) throw std::invalid_argument("incompatible FIT");
        const auto linked=std::count_if(fit.materia.begin(),fit.materia.end(),
            [](const auto& slot){return slot.link!=0;});
        Log(("Outfit Editor applied overrides to an equipped or previewed FIT. Starting rank=" +
            std::to_string(StartingRank(fit)) + " upgrades=" + std::to_string(fit.progression.size()) +
            " first AP=" + std::to_string(fit.progression.empty() ? 0 : fit.progression.front().totalAp) +
            " starting pairs=" + std::to_string(linked/2) +
            " effects=" + std::to_string(fit.passives.effects.size()) + "\r\n").c_str());
    } catch (...) {
        Log("Ignoring incompatible Outfit Editor overrides.\r\n");
        return cache.resolved.emplace(base,base).first->second;
    }
    cache.snapshots.push_back(std::move(fit));
    return cache.resolved.emplace(base,&cache.snapshots.back()).first->second;
}
}
