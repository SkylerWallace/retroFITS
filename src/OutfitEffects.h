#pragma once

#include "DresscodeCatalog.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace outfit_effects {

struct MateriaLayout {
    std::uint8_t linkedPairs{};
    std::uint8_t single{};
};

struct WeaponProfile {
    std::string baseWeapon; // Empty selects this character's starter.
    int attack = -1, magicAttack = -1; // Inherit. Zero is an explicit override.
    std::vector<std::string> skills;
    std::string ability;
    std::string requiredItem, requiredStoryFlag;
    std::optional<MateriaLayout> materiaSlots;
};

struct WeaponSkin {
    std::uint8_t player;
    std::string id;
    std::wstring name;
    std::string mesh;
    std::vector<std::string> baseMeshes;
    WeaponProfile profile{};
    bool equippable = false;
    std::wstring family;
    bool familyDefault = false;
    bool familyExplicit = false;
    std::string familySource; // Automatically inferred names stay local to a plugin.
};

struct WeaponFamily {
    std::vector<std::size_t> variants;
    std::optional<std::size_t> equipment;
};

// Registration sees all definitions. The picker passes only owned, compatible
// finishes. A preferred preview never changes the equipment ID or skill set.
template<class Skin>
std::vector<WeaponFamily> GroupWeaponVariants(const std::vector<Skin>& skins,
                                             const std::vector<std::size_t>& candidates) {
    std::vector<WeaponFamily> groups;
    for (const auto i : candidates) {
        const auto& skin = skins[i];
        auto group = groups.end();
        if (!skin.family.empty()) {
            group = std::find_if(groups.begin(), groups.end(), [&](const auto& row) {
                const auto& first = skins[row.variants.front()];
                return first.player == skin.player && first.family == skin.family &&
                       first.familySource == skin.familySource;
            });
        }
        auto& row = group == groups.end() ? groups.emplace_back() : *group;
        if (skin.equippable && !row.equipment) row.equipment = i;
        row.variants.push_back(i);
    }
    for (auto& row : groups) {
        const auto preferred = std::find_if(row.variants.begin(), row.variants.end(),
            [&](const auto i) { return skins[i].familyDefault; });
        if (preferred != row.variants.end()) std::rotate(row.variants.begin(), preferred, preferred+1);
    }
    return groups;
}

// A missing sidecar permits implicit Dresscode entries. A malformed sidecar
// must not silently turn a gated weapon into a free one.
using WeaponOverrides = std::optional<std::vector<WeaponSkin>>;
WeaponOverrides LoadWeaponSkins(const std::filesystem::path& author, void (*log)(const char*));
std::vector<WeaponSkin> ResolveWeaponSkins(const std::vector<dresscode_catalog::Weapon>& weapons,
                                         WeaponOverrides overrides,
                                         const std::filesystem::path& player = {},
                                         void (*log)(const char*) = nullptr);

struct Stat {
    const char* key;
    const wchar_t* label;
};
inline constexpr Stat stats[] = {
    {"attack", L"Attack"}, {"magicAttack", L"Magic Attack"},
    {"defense", L"Defense"}, {"magicDefense", L"Magic Defense"},
    {"strength", L"Strength"}, {"magic", L"Magic"},
    {"vitality", L"Vitality"}, {"spirit", L"Spirit"},
    {"luck", L"Luck"}, {"speed", L"Speed"},
    {"maxHP", L"Max HP"}, {"maxMP", L"Max MP"},
};

struct Materia {
    std::wstring id;
    int level;
    int link = 0;
    bool armorVariant = false;
};

inline constexpr int maxFitRank = 5;

struct RankUpgrade {
    int totalAp;
    std::optional<std::vector<Materia>> materia;
};

struct ResolvedProgression {
    int rank;
    const std::vector<Materia>& materia;
    std::optional<int> nextRankAp;
};

struct Passives {
    bool regenOnBattleStart = false;
    bool autoLife = false;
    std::vector<std::wstring> effects;
};

struct PassiveDefinition {
    const wchar_t* id;
    const wchar_t* name;
    const wchar_t* description;
    const char* openingStatus;
    const char* accessory = nullptr;
};

inline constexpr PassiveDefinition passiveDefinitions[] = {
    {L"haste", L"Haste", L"Gain Haste at battle start. ATB fills faster.", "BSC_Haste"},
    {L"faith", L"Faith", L"Gain Faith at battle start. Magic attacks deal more damage.", "BSC_Faith"},
    {L"bravery", L"Bravery", L"Gain Bravery at battle start. Physical attacks deal more damage.", "BSC_Brave"},
    {L"barrier", L"Barrier", L"Gain Barrier at battle start to reduce physical damage.", "BSC_Barrier"},
    {L"manaward", L"Manaward", L"Gain Manaward at battle start to reduce magic damage.", "BSC_MBarrier"},
    {L"resist", L"Resist", L"Gain Resist at battle start to resist detrimental statuses.", "BSC_Resist"},
    {L"shell", L"Shell", L"Gain Shell at battle start to raise Magic Defense.", "BSC_Shell"},
    {L"reprieve", L"Reprieve", L"Survive an otherwise fatal hit at 1 HP once per battle.", "BSC_LastLeave"},
    {L"goldenBrawlersGloves", L"Limit Charge on Stagger", L"Charge the Limit gauge when you stagger an enemy.", nullptr, "E_ACC_0229"},
    {L"poisonImmunity", L"Poison Immunity", L"Prevents Poison.", nullptr},
    {L"toadImmunity", L"Toad Immunity", L"Prevents Toad.", nullptr},
    {L"lockedSlow", L"Slow", L"Start battle with Slow.", "BSC_Slow"},
    {L"lockedSilence", L"Silence", L"Start battle with Silence.", "BSC_Silence"},
    {L"enhancedDraconicRing", L"Limit Charge on Block", L"Successful blocks charge the Limit gauge faster.", nullptr, "E_ACC_0272"},
    {L"speedDemonKeychain", L"ATB Recovery on Weapon Ability", L"Recover ATB after using a weapon ability.", nullptr, "E_ACC_0222"},
    {L"healingCarcanet", L"Enhanced Healing", L"Increases the effectiveness of healing you perform.", nullptr, "E_ACC_0011"},
    {L"beastkillerBadge", L"Damage Negation While Debuffed", L"A small chance to take no damage while afflicted by a debuff.", nullptr, "E_ACC_0234"},
    {L"limitBooster", L"Starting Limit Charge", L"Boosts the opening Limit gauge.", nullptr, "E_ACC_0245"},
};

struct Modifier {
    int percent = 0;
};

inline constexpr int defaultShopPrice = 1000;

struct ShopOffer {
    std::string id;
    int gil;
};

struct Acquisition {
    std::vector<std::string> chests;
    std::vector<ShopOffer> shops;
    std::vector<std::string> quests;

    bool empty() const { return chests.empty() && shops.empty() && quests.empty(); }
};

struct ModularMaterial {
    std::wstring id;
    std::wstring label;
    std::wstring asset;
};

struct ModularOption {
    std::wstring id;
    std::wstring label;
    std::string slot;
    std::vector<ModularMaterial> materials;
    std::uint64_t discoveredSlot = 0;
    int defaultValue = 0;
    int visibilityIndex = -1;
};

struct ModularOutfit {
    std::wstring id;
    std::string competingController;
    std::vector<ModularOption> options;
    bool discovered = false;
};

struct Effects {
    std::wstring description;
    std::array<Modifier, std::size(stats)> modifiers{};
    std::vector<Materia> materia;
    Acquisition acquisition;
    std::optional<ModularOutfit> modular;
    bool modularResolved = false;
    std::optional<int> rarity;
    std::optional<int> beachwear;
    std::wstring displayName;
    bool hidden = false;
    bool equippable = false;
    std::vector<RankUpgrade> progression;
    std::optional<int> familyStartingRank;
    std::optional<std::size_t> familyBase;
    std::array<bool, std::size(stats)> statOverrides{};
    bool materiaOverridden = false;
    std::wstring family;
    std::string inferredFamilyKey;
    bool familyDefault = false;
    Passives passives;

    bool SameFamily(const Effects& other) const {
        return !family.empty() && family == other.family && inferredFamilyKey == other.inferredFamilyKey;
    }
};

// Acquisition is independent of visibility, equipment eligibility and story restrictions.
// The live override never grants ownership or changes the pack's requirements.
template<class Owned, class Opened, class Cleared>
bool IsOutfitUnlocked(const std::vector<Effects>& effects, std::size_t index, bool unlockAll,
                      Owned owned, Opened opened, Cleared cleared) {
    if (unlockAll) return true;
    const auto& outfit = effects[index];
    const auto& sources = outfit.acquisition;
    if (outfit.familyBase && !outfit.hidden) {
        bool hasAcquisition = false;
        for (std::size_t member = *outfit.familyBase; member < effects.size(); ++member) {
            if (effects[member].familyBase != outfit.familyBase) continue;
            if (owned(member)) return true;
            hasAcquisition |= !effects[member].hidden && !effects[member].acquisition.empty();
        }
        if (!hasAcquisition) return true;
    } else if (sources.empty() || owned(index)) {
        return true;
    }
    return std::any_of(sources.chests.begin(), sources.chests.end(), opened) ||
           std::any_of(sources.quests.begin(), sources.quests.end(), cleared);
}

struct FamilyRow {
    std::wstring family;
    std::vector<std::size_t> variants;
};

enum class SortMode { Rarity, Name };

// Sort displayed rows, after resolving localized labels and grouping variants.
struct MenuOrder {
    std::optional<int> rarity;
    std::wstring name;
    bool isDefault = false;
    bool favorite = false;

    bool Before(const MenuOrder& other, SortMode mode) const;
};

// Candidates are unlocked outfit indices in picker order.
std::vector<FamilyRow> GroupVariants(const std::vector<dresscode_catalog::Outfit>& outfits,
                                    const std::vector<Effects>& effects,
                                    const std::vector<std::size_t>& candidates);

ResolvedProgression ResolveProgression(const Effects& effects, std::uint64_t totalAp);
void ApplyDefaultProgression(Effects& effects);

std::size_t PortraitBase(std::size_t index, const std::vector<dresscode_catalog::Outfit>& outfits,
                         const std::vector<Effects>& effects);
bool CanUseGeneratedPortrait(std::size_t index, const std::vector<dresscode_catalog::Outfit>& outfits,
                             const std::vector<Effects>& effects, bool captureVariants);
bool ExportPortraitDemo(const std::filesystem::path& root,
                        const std::vector<dresscode_catalog::Outfit>& outfits,
                        const std::vector<Effects>& effects,
                        const std::vector<dresscode_catalog::Outfit>& portraitOutfits,
                        const std::vector<Effects>& portraitEffects, bool captureVariants, bool regenerate);

std::vector<Effects> Load(const std::filesystem::path& author,
                          const std::filesystem::path& player,
                          std::vector<dresscode_catalog::Outfit>& outfits,
                          void (*log)(const char*));

}
