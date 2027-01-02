#pragma once

#include "DresscodeCatalog.h"
#include "FitsOptions.h"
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

inline constexpr std::wstring_view elementalId = L"M_SUP_002";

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
    {L"haste", L"Haste (Hermes Shoes)", L"Gain Haste at battle start. ATB fills faster.", "BSC_Haste"},
    {L"faith", L"Faith", L"Gain Faith at battle start. Magic attacks deal more damage.", "BSC_Faith"},
    {L"bravery", L"Bravery", L"Gain Bravery at battle start. Physical attacks deal more damage.", "BSC_Brave"},
    {L"barrier", L"Barrier", L"Gain Barrier at battle start to reduce physical damage.", "BSC_Barrier"},
    {L"manaward", L"Manaward", L"Gain Manaward at battle start to reduce magic damage.", "BSC_MBarrier"},
    {L"resist", L"Resist", L"Gain Resist at battle start to resist detrimental statuses.", "BSC_Resist"},
    {L"shell", L"Shell", L"Gain Shell at battle start to raise Magic Defense.", "BSC_Shell"},
    {L"reprieve", L"Reprieve", L"Survive an otherwise fatal hit at 1 HP once per battle.", "BSC_LastLeave"},
    {L"lockedSlow", L"Slow", L"Start battle with Slow.", "BSC_Slow"},
    {L"lockedSilence", L"Silence", L"Start battle with Silence.", "BSC_Silence"},

    // One source per accessory. Hermes Shoes and Revival Earrings use the
    // existing Haste and Auto-Life status paths to avoid applying them twice.
    {L"beastkillerBadge", L"Beastkiller Badge (Damage Negation)", L"A small chance to take no damage while afflicted by a debuff.", nullptr, "E_ACC_0234"},
    {L"boxcrusherKeychain", L"Boxcrusher Keychain", L"Activates the native Stagger Recovery effect.", nullptr, "E_ACC_0235"},
    {L"camaraderieEarrings", L"Camaraderie Earrings", L"Increases synergy damage.", nullptr, "E_ACC_0225"},
    {L"chocokingsCape", L"Chocoking's Cape", L"Gain a larger ATB bonus at the start of battle.", nullptr, "E_ACC_0233"},
    {L"corsairsCompass", L"Corsair's Compass", L"Activates Brief Refocus under the compass's normal conditions.", nullptr, "E_ACC_0274"},
    {L"crescentMoonCharm", L"Crescent Moon Charm", L"Reduces damage taken when the wearer is not actively controlled.", nullptr, "E_ACC_0017"},
    {L"draconicRing", L"Draconic Ring", L"Successful blocks charge the Limit gauge.", nullptr, "E_ACC_0220"},
    {L"enchantedRing", L"Enchanted Ring", L"Extends beneficial effects applied to allies.", nullptr, "E_ACC_0024"},
    {L"enfeeblementRing", L"Enfeeblement Ring", L"Amphibious Curse. Applies Toad to the wearer.", nullptr, "E_ACC_0016"},
    {L"enhancedCamaraderieEarrings", L"Enhanced Camaraderie Earrings", L"Increases synergy damage at the enhanced rate.", nullptr, "E_ACC_0268"},
    {L"enhancedDraconicRing", L"Enhanced Draconic Ring (Limit Charge on Block)", L"Successful blocks charge the Limit gauge at the enhanced rate.", nullptr, "E_ACC_0272"},
    {L"enhancedExpeditionaryMedal", L"Enhanced Expeditionary Medal", L"Raises the starting Limit level by two.", nullptr, "E_ACC_0273"},
    {L"enhancedKarmicCowl", L"Enhanced Karmic Cowl", L"Applies the enhanced cowl's status and attribute resistances.", nullptr, "E_ACC_0270"},
    {L"enhancedMalboroOrb", L"Enhanced Malboro Orb", L"Extends outgoing debuffs and shortens incoming debuffs.", nullptr, "E_ACC_0271"},
    {L"enhancedPsychicsCharm", L"Enhanced Psychic's Charm", L"Applies the enhanced charm's status resistance.", nullptr, "E_ACC_0269"},
    {L"expeditionaryMedal", L"Expeditionary Medal", L"Raises the starting Limit level by one.", nullptr, "E_ACC_0218"},
    {L"furyRing", L"Fury Ring", L"Bloodlust. Start battle with Berserk.", nullptr, "E_ACC_0007"},
    {L"genjiEarrings", L"Genji Earrings", L"Glass Cannon. Boosts damage dealt and damage taken.", nullptr, "E_ACC_0226"},
    {L"genjiGloves", L"Genji Gloves", L"Limitless Power. Allows damage to exceed the normal cap.", nullptr, "E_ACC_0211"},
    {L"genjiRing", L"Genji Ring", L"Blunt Phalanx. Reduces damage dealt and damage taken.", nullptr, "E_ACC_0227"},
    {L"giWarriorsCharm", L"Gi Warrior's Charm", L"Raises the Limit gauge charge rate.", nullptr, "E_ACC_0224"},
    {L"goldenBrawlersGloves", L"Golden Brawler's Gloves (Limit Charge on Stagger)", L"Charge the Limit gauge at the higher rate when you stagger an enemy.", nullptr, "E_ACC_0229"},
    {L"headband", L"Headband", L"Prevents Sleep.", nullptr, "E_ACC_0005"},
    {L"healingCarcanet", L"Healing Carcanet (Enhanced Healing)", L"Increases the effectiveness of healing you perform.", nullptr, "E_ACC_0011"},
    {L"jeweledRing", L"Jeweled Ring", L"Applies the Jeweled Ring's native status and attribute resistances.", nullptr, "E_ACC_0209"},
    {L"karmicCowl", L"Karmic Cowl", L"Applies the Karmic Cowl's status and attribute resistances.", nullptr, "E_ACC_0217"},
    {L"kupoCharm", L"Kupo Charm", L"Applies the Kupo Charm's Moogle's Blessing effect.", nullptr, "E_ACC_9201"},
    {L"limitBooster", L"Limit Booster (Starting Limit Charge)", L"Boosts the opening Limit gauge.", nullptr, "E_ACC_0245"},
    {L"limitOverrider", L"Limit Overrider", L"Uses the native Limit Overrider effect. The catalog has no item name for this row.", nullptr, "E_ACC_0029"},
    {L"malboroOrb", L"Malboro Orb", L"Extends outgoing debuffs and shortens incoming debuffs.", nullptr, "E_ACC_0221"},
    {L"mooglesAmulet", L"Moogle's Amulet", L"Pack Rat. Increases the chance of item drops.", nullptr, "E_ACC_0015"},
    {L"mythicalAmulet", L"Mythical Amulet", L"Raises the summon's level.", nullptr, "E_ACC_0010"},
    {L"nobleThiefsGloves", L"Noble Thief's Gloves", L"Master Thief. Improves stealing.", nullptr, "E_ACC_0216"},
    {L"otherworldlyCrystal", L"Otherworldly Crystal", L"Shortens debuffs inflicted on the wearer.", nullptr, "E_ACC_0022"},
    {L"pedometerPin", L"Pedometer Pin", L"Walkathon Rewards. Uses the native step-based reward effect.", nullptr, "E_ACC_0223"},
    {L"protectiveBoots", L"Protective Boots", L"Protects against Slow and Stop.", nullptr, "E_ACC_0019"},
    {L"psychicsCharm", L"Psychic's Charm", L"Applies the Psychic's Charm status resistance.", nullptr, "E_ACC_0219"},
    {L"reclaimantChoker", L"Reclaimant Choker", L"Applies the Reclaimant Choker's Bloodsucker effect.", nullptr, "E_ACC_9202"},
    {L"ribbon", L"Ribbon", L"Combines broad status resistance with Stoic Caster.", nullptr, "E_ACC_1002"},
    {L"safetyBit", L"Safety Bit", L"Protects against instant death.", nullptr, "E_ACC_0215"},
    {L"salvationBadge", L"Salvation Badge", L"Boosts healing received by the wearer under the badge's conditions.", nullptr, "E_ACC_0023"},
    {L"silverBrawlersGloves", L"Silver Brawler's Gloves", L"Charge the Limit gauge when you stagger an enemy.", nullptr, "E_ACC_0228"},
    {L"spectralCogwheel", L"Spectral Cogwheel", L"Charge the Limit gauge by spending MP.", nullptr, "E_ACC_0014"},
    {L"speedDemonKeychain", L"Speed Demon Keychain (ATB Recovery)", L"Recover ATB after using a weapon ability.", nullptr, "E_ACC_0222"},
    {L"poisonImmunity", L"Star Pendant (Poison Immunity)", L"Prevents Poison.", nullptr, "E_ACC_0006"},
    {L"tarotCards", L"Tarot Cards", L"Extends debuffs inflicted on enemies.", nullptr, "E_ACC_0021"},
    {L"transferenceModule", L"Transference Module", L"Charge the Limit gauge by spending ATB.", nullptr, "E_ACC_0013"},
    {L"whistlewindScarf", L"Whistlewind Scarf", L"Gain ATB at the start of battle.", nullptr, "E_ACC_0009"},
    {L"toadImmunity", L"White Cape (Toad Immunity)", L"Prevents Toad.", nullptr, "E_ACC_0210"},

    // Materia earrings use the game's own effect and leave the eight FIT slots free.
    {L"assessMateriaEarrings", L"Assess Materia Earrings", L"Use the native earring effect for Assess Materia.", nullptr, "E_ACC_0236"},
    {L"barrierMateriaEarrings", L"Barrier Materia Earrings", L"Use the native earring effect for Barrier Materia.", nullptr, "E_ACC_0262"},
    {L"bindingMateriaEarrings", L"Binding Materia Earrings", L"Use the native earring effect for Binding Materia.", nullptr, "E_ACC_0260"},
    {L"chakraMateriaEarrings", L"Chakra Materia Earrings", L"Use the native earring effect for Chakra Materia.", nullptr, "E_ACC_0246"},
    {L"cleansingMateriaEarrings", L"Cleansing Materia Earrings", L"Use the native earring effect for Cleansing Materia.", nullptr, "E_ACC_0258"},
    {L"disempowermentMateriaEarrings", L"Disempowerment Materia Earrings", L"Use the native earring effect for Disempowerment Materia.", nullptr, "E_ACC_0266"},
    {L"empowermentMateriaEarrings", L"Empowerment Materia Earrings", L"Use the native earring effect for Empowerment Materia.", nullptr, "E_ACC_0264"},
    {L"enervationMateriaEarrings", L"Enervation Materia Earrings", L"Use the native earring effect for Enervation Materia.", nullptr, "E_ACC_0267"},
    {L"fireMateriaEarrings", L"Fire Materia Earrings", L"Use the native earring effect for Fire Materia.", nullptr, "E_ACC_0253"},
    {L"fortificationMateriaEarrings", L"Fortification Materia Earrings", L"Use the native earring effect for Fortification Materia.", nullptr, "E_ACC_0265"},
    {L"healingMateriaEarrings", L"Healing Materia Earrings", L"Use the native earring effect for Healing Materia.", nullptr, "E_ACC_0257"},
    {L"hpUpMateriaEarrings", L"HP Up Materia Earrings", L"Use the native earring effect for HP Up Materia.", nullptr, "E_ACC_0238"},
    {L"iceMateriaEarrings", L"Ice Materia Earrings", L"Use the native earring effect for Ice Materia.", nullptr, "E_ACC_0254"},
    {L"itemMasterMateriaEarrings", L"Item Master Materia Earrings", L"Use the native earring effect for Item Master Materia.", nullptr, "E_ACC_0251"},
    {L"lightningMateriaEarrings", L"Lightning Materia Earrings", L"Use the native earring effect for Lightning Materia.", nullptr, "E_ACC_0255"},
    {L"luckUpMateriaEarrings", L"Luck Up Materia Earrings", L"Use the native earring effect for Luck Up Materia.", nullptr, "E_ACC_0249"},
    {L"mpUpMateriaEarrings", L"MP Up Materia Earrings", L"Use the native earring effect for MP Up Materia.", nullptr, "E_ACC_0248"},
    {L"poisonMateriaEarrings", L"Poison Materia Earrings", L"Use the native earring effect for Poison Materia.", nullptr, "E_ACC_0259"},
    {L"prayerMateriaEarrings", L"Prayer Materia Earrings", L"Use the native earring effect for Prayer Materia.", nullptr, "E_ACC_0247"},
    {L"precisionDefenseFocusMateriaEarrings", L"Precision Defense Focus Materia Earrings", L"Use the native earring effect for Precision Defense Focus Materia.", nullptr, "E_ACC_0252"},
    {L"revivalMateriaEarrings", L"Revival Materia Earrings", L"Use the native earring effect for Revival Materia.", nullptr, "E_ACC_0237"},
    {L"steadfastBlockMateriaEarrings", L"Steadfast Block Materia Earrings", L"Use the native earring effect for Steadfast Block Materia.", nullptr, "E_ACC_0250"},
    {L"subversionMateriaEarrings", L"Subversion Materia Earrings", L"Use the native earring effect for Subversion Materia.", nullptr, "E_ACC_0263"},
    {L"timeMateriaEarrings", L"Time Materia Earrings", L"Use the native earring effect for Time Materia.", nullptr, "E_ACC_0261"},
    {L"windMateriaEarrings", L"Wind Materia Earrings", L"Use the native earring effect for Wind Materia.", nullptr, "E_ACC_0256"},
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
    bool familyExplicit = false;
    bool familyDefault = false;
    Passives passives;

    bool SameFamily(const Effects& other) const {
        return !family.empty() && family == other.family && inferredFamilyKey == other.inferredFamilyKey;
    }

    // Keep the displayed group name separate from the family used for AP,
    // stats, and ownership. A profile can also explicitly ungroup a slot.
    bool UsesDresscodeName(const dresscode_catalog::Outfit& outfit) const {
        return !familyExplicit && !outfit.modName.empty() && (!family.empty() || displayName.empty());
    }
    const std::wstring& OutfitLabel(const dresscode_catalog::Outfit& outfit) const {
        return UsesDresscodeName(outfit) ? outfit.modName : family;
    }
};

// Acquisition is independent of visibility, equipment eligibility, and story restrictions.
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
    std::wstring dresscodeLabel;

    const std::wstring& Label() const {
        return dresscodeLabel.empty() ? family : dresscodeLabel;
    }
};

// Sort displayed rows, after resolving localized labels and grouping variants.
struct MenuOrder {
    std::optional<int> rarity;
    std::wstring name;
    bool isDefault = false;
    bool favorite = false;
    std::size_t catalogOrder = 0;

    void UseDresscode(const std::vector<dresscode_catalog::Outfit>& outfits, std::size_t index,
                      const FamilyRow* group = nullptr);
    bool Before(const MenuOrder& other, SortMode mode) const;
};

// Candidates are unlocked outfit indices in picker order. Menus supply a
// slot label for disambiguation. Shops group solely by ownership family.
std::vector<FamilyRow> GroupVariants(const std::vector<dresscode_catalog::Outfit>& outfits,
                                    const std::vector<Effects>& effects,
                                    const std::vector<std::size_t>& candidates,
                                    std::wstring (*label)(const dresscode_catalog::Outfit&) = nullptr);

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
                          void (*log)(const char*), const std::filesystem::path& manifest = {});

}
