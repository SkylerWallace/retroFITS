#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include "OutfitEffects.h"
#include "PlayerRoster.h"
#include "ChestCatalog.h"
#include "MateriaCatalog.h"
#include "StockWeapons.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>

namespace outfit_effects {
namespace {

using namespace winrt;
using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

constexpr std::size_t kMaxFileBytes = 256 * 1024;
using player_roster::characters;

struct Apartment {
    HRESULT result = RoInitialize(RO_INIT_MULTITHREADED);
    Apartment() {
        if (result != RPC_E_CHANGED_MODE) {
            check_hresult(result);
        }
    }
    ~Apartment() {
        if (SUCCEEDED(result)) {
            RoUninitialize();
        }
    }
};

void Require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template<typename... Keys>
void CheckKeys(const JsonObject& object, Keys... keys) {
    for (const auto& entry : object) {
        Require(((entry.Key() == keys) || ...), "unknown property");
    }
}

int Integer(double number, int min, int max) {
    Require(number >= min && number <= max && number == static_cast<int>(number), "integer out of range");
    return static_cast<int>(number);
}

std::wstring Text(const JsonObject& object, const wchar_t* key, std::size_t maximum) {
    const auto value = object.GetNamedString(key);
    Require(value.size() <= maximum && std::wstring_view(value).find(L'\0') == std::wstring_view::npos, "invalid text length or null character");
    return std::wstring(value);
}

std::string AssetPath(const JsonObject& object, const wchar_t* key) {
    auto path = to_string(Text(object, key, 1024));
    const auto dot = path.find('.');
    const auto slash = path.rfind('/');
    const auto root = path.find('/', 1);
    Require(!path.empty() && path.front() == '/' && root != path.npos && dot != path.npos &&
            slash + 1 < dot && dot + 1 < path.size() &&
            path.find('.', dot + 1) == path.npos && path.find("//") == path.npos &&
            std::all_of(path.begin(), path.end(), [](char ch) {
                return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                       (ch >= '0' && ch <= '9') || ch == '/' || ch == '_' || ch == '-' || ch == '.';
            }), "expected a cooked Unreal object path such as /Plugin/Folder/Asset.Asset");
    return path;
}

std::uint8_t ProfilePlayer(const JsonObject& object, bool weapon = false) {
    const auto character = Text(object, L"character", 16);
    const auto count = weapon ? player_roster::weaponAppearanceCount : std::size(characters);
    for (std::uint8_t player = 0; player < count; ++player) {
        if (character == characters[player].profile) return player;
    }
    throw std::runtime_error(weapon ? "unknown weapon character" : "unknown outfit character");
}

dresscode_catalog::Outfit ReadRegistration(const JsonObject& registration) {
    CheckKeys(registration, L"character", L"name", L"mesh", L"actor");
    dresscode_catalog::Outfit outfit{};
    outfit.player = ProfilePlayer(registration);
    outfit.name = to_string(Text(registration, L"name", 255));
    Require(!outfit.name.empty(), "registered outfit name must not be empty");
    if (registration.HasKey(L"mesh")) {
        outfit.meshPath = AssetPath(registration, L"mesh");
    }
    if (registration.HasKey(L"actor")) {
        outfit.actorPath = AssetPath(registration, L"actor");
    }
    Require(!outfit.meshPath.empty() || !outfit.actorPath.empty(), "registration requires mesh or actor");
    Require(outfit.player < player_roster::outfitCount || outfit.actorPath.empty(),
            "this character requires a mesh for portrait capture");
    return outfit;
}

std::size_t Match(const JsonObject& match, const std::vector<dresscode_catalog::Outfit>& outfits) {
    CheckKeys(match, L"character", L"name", L"asset");
    const auto character = Text(match, L"character", 16);
    const auto name = to_string(Text(match, L"name", 255));
    const auto asset = match.HasKey(L"asset") ? to_string(Text(match, L"asset", 1024)) : std::string{};
    Require(!match.HasKey(L"asset") || !asset.empty(), "asset must be a nonempty path");
    std::size_t selected = outfits.size();
    for (std::size_t i = 0; i < outfits.size(); ++i) {
        const auto& outfit = outfits[i];
        if (outfit.player >= std::size(characters) || character != characters[outfit.player].profile ||
            name != outfit.name || (!asset.empty() && asset != outfit.actorPath && asset != outfit.meshPath)) {
            continue;
        }
        Require(selected == outfits.size(), "outfit match is ambiguous; specify its registered asset path");
        selected = i;
    }
    Require(selected != outfits.size(), "outfit match was not found in this plugin");
    return selected;
}

std::string ResolveChestSource(const std::string& source) {
    const auto slash = source.find('/');
    const auto placement = slash == std::string::npos ? source : source.substr(slash + 1);
    const auto location = slash == std::string::npos ? std::string{} : source.substr(0, slash);
    const auto entry = std::find_if(std::begin(chest_catalog::entries), std::end(chest_catalog::entries),
        [&](const auto& candidate) { return _stricmp(placement.c_str(), candidate.placement) == 0; });
    Require(entry != std::end(chest_catalog::entries), "unknown chest placement ID");
    Require(slash == std::string::npos || _stricmp(location.c_str(), entry->location) == 0,
            "chest location does not match its placement ID");
    return std::string(entry->location) + "/" + entry->placement;
}

std::string ReadSourceId(const winrt::hstring& value) {
    auto id = to_string(value);
    Require(!id.empty() && id.size() <= 128 && std::all_of(id.begin(), id.end(), [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
               (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '/';
    }), "invalid acquisition source ID");
    return id;
}

std::vector<std::string> ReadSources(const JsonObject& source, const wchar_t* key,
                                     bool resolveChest = false) {
    if (!source.HasKey(key)) {
        return {};
    }
    const auto array = source.GetNamedArray(key);
    Require(array.Size() <= 64, "too many acquisition sources");
    std::vector<std::string> ids;
    for (const auto& value : array) {
        auto id = ReadSourceId(value.GetString());
        if (resolveChest) {
            id = ResolveChestSource(id);
        }
        Require(std::none_of(ids.begin(), ids.end(), [&](const auto& existing) {
            return _stricmp(existing.c_str(), id.c_str()) == 0;
        }), "duplicate acquisition source ID");
        ids.push_back(std::move(id));
    }
    return ids;
}

std::vector<ShopOffer> ReadShopOffers(const JsonObject& source) {
    if (!source.HasKey(L"shops")) {
        return {};
    }
    const auto array = source.GetNamedArray(L"shops");
    Require(array.Size() <= 64, "too many acquisition sources");
    std::vector<ShopOffer> offers;
    for (const auto& value : array) {
        ShopOffer offer{{}, defaultShopPrice};
        if (value.ValueType() == JsonValueType::String) {
            offer.id = ReadSourceId(value.GetString());
        } else {
            const auto entry = value.GetObject();
            CheckKeys(entry, L"id", L"gil");
            offer.id = ReadSourceId(entry.GetNamedString(L"id"));
            offer.gil = Integer(entry.GetNamedNumber(L"gil"), 1, 99999999);
        }
        Require(std::none_of(offers.begin(), offers.end(), [&](const auto& existing) {
            return _stricmp(existing.id.c_str(), offer.id.c_str()) == 0;
        }), "duplicate shop ID");
        offers.push_back(std::move(offer));
    }
    return offers;
}

std::vector<Materia> ReadMateria(const JsonArray& values) {
    std::vector<Materia> materia;
    Require(values.Size() <= 8, "maximum of eight fixed materia entries");
    std::array<int, 5> links{};
    for (const auto& value : values) {
        const auto item = value.GetObject();
        CheckKeys(item, L"id", L"level", L"link", L"slot");
        auto id = Text(item, L"id", 48);
        Require(!id.empty() && id.find_first_of(L"\r\n\t") == std::wstring::npos, "invalid materia id");
        // Older sidecars use the display name. Normalize before checking pairs and duplicates.
        if (_wcsicmp(id.c_str(), L"Fire") == 0) id = L"M_MAG_004";
        const int level = Integer(item.GetNamedNumber(L"level"), 1, 5);
        Require(std::none_of(materia.begin(), materia.end(),
            [&](const auto& materia) { return materia.id == id; }), "duplicate materia id");
        const int link = item.HasKey(L"link") ? Integer(item.GetNamedNumber(L"link"), 1, 4) : 0;
        if (link) {
            ++links[link];
        }
        bool armor = false;
        if (item.HasKey(L"slot")) {
            const auto slot = Text(item, L"slot", 6);
            Require(id == elementalId && (slot == L"weapon" || slot == L"armor"),
                    "slot must be weapon or armor on Elemental Materia");
            armor = slot == L"armor";
        }
        materia.push_back({std::move(id), level, link, armor});
    }
    Require(std::all_of(links.begin(), links.end(), [](int count) { return count == 0 || count == 2; }),
            "each fixed materia link must contain exactly two entries");
    return materia;
}

std::wstring ModularId(const JsonObject& object, const wchar_t* key) {
    const auto value = Text(object, key, 64);
    Require(!value.empty() && std::all_of(value.begin(), value.end(), [](wchar_t ch) {
        return (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') ||
            ch == L'_' || ch == L'-';
    }), "invalid modular outfit ID");
    return value;
}

ModularOutfit ReadModular(const JsonObject& data, const dresscode_catalog::Outfit& outfit) {
    CheckKeys(data, L"id", L"options", L"competingController");
    ModularOutfit modular;
    modular.id = ModularId(data, L"id");
    if (data.HasKey(L"competingController")) {
        modular.competingController = AssetPath(data, L"competingController");
        const auto& appearance = outfit.AppearanceAsset();
        const auto slash = appearance.find('/', 1);
        Require(slash != appearance.npos &&
            _strnicmp(appearance.c_str(), modular.competingController.c_str(), slash + 1) == 0,
            "modular controller must belong to the outfit's mount");
    }
    const auto rows = data.GetNamedArray(L"options");
    Require(rows.Size() > 0 && rows.Size() <= 32, "expected 1 to 32 modular outfit options");
    for (const auto& row : rows) {
        const auto option = row.GetObject();
        CheckKeys(option, L"id", L"label", L"slot", L"materials");
        ModularOption next{ModularId(option, L"id"), Text(option, L"label", 48),
                           to_string(Text(option, L"slot", 128)), {}};
        Require(!next.label.empty() && !next.slot.empty() &&
            std::none_of(modular.options.begin(), modular.options.end(), [&](const auto& previous) {
                return previous.id == next.id || _stricmp(previous.slot.c_str(), next.slot.c_str()) == 0;
            }), "empty or duplicate modular outfit option");
        if (option.HasKey(L"materials")) {
            const auto materials = option.GetNamedArray(L"materials");
            Require(materials.Size() >= 2 && materials.Size() <= 32, "expected 2 to 32 modular materials");
            for (const auto& value : materials) {
                const auto material = value.GetObject();
                CheckKeys(material, L"id", L"label", L"asset");
                const auto path = AssetPath(material, L"asset");
                ModularMaterial choice{ModularId(material, L"id"), Text(material, L"label", 48),
                                       std::wstring(path.begin(), path.end())};
                Require(!choice.label.empty() &&
                    std::none_of(next.materials.begin(), next.materials.end(), [&](const auto& previous) {
                        return previous.id == choice.id;
                    }), "empty or duplicate modular material");
                next.materials.push_back(std::move(choice));
            }
        }
        modular.options.push_back(std::move(next));
    }
    return modular;
}

void Apply(const JsonObject& entry, dresscode_catalog::Outfit& outfit, Effects& result) {
    CheckKeys(entry, L"match", L"registration", L"portrait", L"portraitPose", L"shopPortrait", L"description", L"stats", L"materia",
              L"acquisition", L"rarity", L"displayName", L"hidden", L"beachwear", L"progression", L"family",
              L"passives", L"familyDefault", L"modular", L"generatedPortrait", L"equippable", L"moogleMesh");
    if (entry.HasKey(L"moogleMesh")) {
        Require(outfit.player == player_roster::caitSith, "moogleMesh requires Cait Sith");
        outfit.moogleMeshPath = entry.GetNamedValue(L"moogleMesh").ValueType() == JsonValueType::Null
            ? std::string{} : AssetPath(entry, L"moogleMesh");
    }
    if (entry.HasKey(L"equippable")) result.equippable = entry.GetNamedBoolean(L"equippable");
    if (entry.HasKey(L"modular")) {
        const auto modular = entry.GetNamedValue(L"modular");
        result.modularResolved = true;
        result.modular.reset();
        if (modular.ValueType() != JsonValueType::Null) {
            result.modular = ReadModular(modular.GetObject(), outfit);
        }
    }
    if (entry.HasKey(L"displayName")) {
        const auto name = entry.GetNamedValue(L"displayName");
        result.displayName = name.ValueType() == JsonValueType::Null
            ? std::wstring{} : Text(entry, L"displayName", 63);
    }
    if (entry.HasKey(L"hidden")) {
        result.hidden = entry.GetNamedBoolean(L"hidden");
    }
    if (entry.HasKey(L"familyDefault")) {
        result.familyDefault = entry.GetNamedBoolean(L"familyDefault");
    }
    if (entry.HasKey(L"passives")) {
        result.passives = {};
        const auto value = entry.GetNamedValue(L"passives");
        if (value.ValueType() != JsonValueType::Null) {
            const auto passives = value.GetObject();
            CheckKeys(passives, L"regenOnBattleStart", L"autoLife", L"effects");
            result.passives.regenOnBattleStart = passives.HasKey(L"regenOnBattleStart") &&
                passives.GetNamedBoolean(L"regenOnBattleStart");
            result.passives.autoLife = passives.HasKey(L"autoLife") && passives.GetNamedBoolean(L"autoLife");
            if (passives.HasKey(L"effects")) {
                const auto list = passives.GetNamedArray(L"effects");
                for (const auto& entryValue : list) {
                    const std::wstring id(entryValue.GetString());
                    Require(std::any_of(std::begin(passiveDefinitions), std::end(passiveDefinitions),
                        [&](const auto& entry) { return id == entry.id; }), "unknown FIT passive");
                    Require(std::find(result.passives.effects.begin(), result.passives.effects.end(), id) ==
                        result.passives.effects.end(), "duplicate FIT passive");
                    result.passives.effects.push_back(id);
                }
            }
        }
    }
    if (entry.HasKey(L"family")) {
        const auto family = entry.GetNamedValue(L"family");
        if (!result.inferredFamilyKey.empty() && !entry.HasKey(L"familyDefault")) {
            result.familyDefault = false;
        }
        result.inferredFamilyKey.clear();
        result.family.clear();
        if (family.ValueType() != JsonValueType::Null) {
            result.family = Text(entry, L"family", 63);
            Require(result.family.find_first_of(L"\r\n\t") == std::wstring::npos &&
                    result.family.find_first_not_of(L' ') != std::wstring::npos,
                    "invalid FIT family label");
        }
    }
    if (entry.HasKey(L"beachwear")) {
        const auto beachwear = entry.GetNamedValue(L"beachwear");
        if (beachwear.ValueType() == JsonValueType::Null) {
            result.beachwear.reset();
        } else {
            result.beachwear = Integer(beachwear.GetNumber(), 1, 2);
        }
    }
    if (entry.HasKey(L"portrait")) {
        const auto portrait = entry.GetNamedValue(L"portrait");
        outfit.portraitPath = portrait.ValueType() == JsonValueType::Null
            ? std::string{} : AssetPath(entry, L"portrait");
    }
    if (entry.HasKey(L"portraitPose")) {
        if (entry.GetNamedValue(L"portraitPose").ValueType() == JsonValueType::Null) {
            outfit.portraitPose.clear();
        } else {
            auto pose = Text(entry, L"portraitPose", 255);
            Require(pose == L"reference" || pose == L"random" ||
                    (pose.size() > 4 && _wcsicmp(pose.c_str() + pose.size() - 4, L".tsv") == 0 &&
                     pose.find_first_of(L"/\\:\r\n\t") == pose.npos),
                    "portraitPose requires a bundled .tsv filename, reference, or random");
            outfit.portraitPose = std::move(pose);
        }
    }
    if (entry.HasKey(L"generatedPortrait")) {
        outfit.generatedPortraitPath = AssetPath(entry, L"generatedPortrait");
    }
    if (entry.HasKey(L"shopPortrait")) {
        const auto portrait = entry.GetNamedValue(L"shopPortrait");
        outfit.shopPortraitPath = portrait.ValueType() == JsonValueType::Null
            ? std::string{} : AssetPath(entry, L"shopPortrait");
    }
    if (entry.HasKey(L"acquisition")) {
        const auto acquisition = entry.GetNamedValue(L"acquisition");
        result.acquisition = {};
        if (acquisition.ValueType() != JsonValueType::Null) {
            const auto sources = acquisition.GetObject();
            CheckKeys(sources, L"chests", L"shops", L"quests");
            result.acquisition = {ReadSources(sources, L"chests", true), ReadShopOffers(sources),
                                  ReadSources(sources, L"quests")};
        }
    }
    if (entry.HasKey(L"description")) {
        result.description = Text(entry, L"description", 240);
    }
    if (entry.HasKey(L"rarity")) {
        const auto rarity = entry.GetNamedValue(L"rarity");
        if (rarity.ValueType() == JsonValueType::Null) {
            result.rarity.reset();
        } else {
            result.rarity = Integer(rarity.GetNumber(), 1, 5);
        }
    }
    if (entry.HasKey(L"stats")) {
        const auto value = entry.GetNamedValue(L"stats");
        if (value.ValueType() == JsonValueType::Null) {
            result.modifiers.fill({});
            result.statOverrides.fill(true);
        } else {
            for (const auto& item : value.GetObject()) {
                auto key = to_string(item.Key());
                // Existing sidecars may still use the old derived-stat names.
                if (key == "attack" || key == "magicAttack") {
                    const bool physical = key == "attack";
                    if (value.GetObject().HasKey(physical ? L"strength" : L"magic")) continue;
                    key = physical ? "strength" : "magic";
                }
                const auto stat = std::find_if(std::begin(stats), std::end(stats),
                    [&](const auto& candidate) { return key == candidate.key; });
                Require(stat != std::end(stats), "unknown stat");
                const auto delta = item.Value();
                auto& modifier = result.modifiers[stat - std::begin(stats)];
                result.statOverrides[stat - std::begin(stats)] = true;
                constexpr auto minPercent = (std::numeric_limits<int>::min)();
                constexpr auto maxPercent = (std::numeric_limits<int>::max)();
                if (delta.ValueType() == JsonValueType::Number) {
                    modifier = {Integer(delta.GetNumber(), minPercent, maxPercent)};
                    continue;
                }
                const auto numbers = delta.GetObject();
                CheckKeys(numbers, L"flat", L"percent");
                Require(numbers.HasKey(L"flat") || numbers.HasKey(L"percent"), "empty stat modifier");
                const auto field = numbers.HasKey(L"percent") ? L"percent" : L"flat";
                modifier = {Integer(numbers.GetNamedNumber(field), minPercent, maxPercent)};
            }
        }
    }
    if (entry.HasKey(L"materia")) {
        result.materia = ReadMateria(entry.GetNamedArray(L"materia"));
        result.materiaOverridden = true;
    }
    if (entry.HasKey(L"progression")) {
        result.progression.clear();
        const auto progression = entry.GetNamedValue(L"progression");
        if (progression.ValueType() != JsonValueType::Null) {
            const auto upgrades = progression.GetArray();
            Require(upgrades.Size() <= maxFitRank - 1, "maximum of four FIT rank upgrades");
            int previousAp = 0;
            for (const auto& value : upgrades) {
                const auto upgrade = value.GetObject();
                CheckKeys(upgrade, L"totalAp", L"materia");
                const int totalAp = Integer(upgrade.GetNamedNumber(L"totalAp"), 1,
                                            std::numeric_limits<int>::max());
                Require(totalAp > previousAp, "FIT rank AP thresholds must increase");
                RankUpgrade rank{totalAp, std::nullopt};
                if (upgrade.HasKey(L"materia")) {
                    rank.materia = ReadMateria(upgrade.GetNamedArray(L"materia"));
                }
                result.progression.push_back(std::move(rank));
                previousAp = totalAp;
            }
        }
    }
    Require(!result.family.empty() || result.progression.size() <= static_cast<std::size_t>(maxFitRank - result.rarity.value_or(1)),
            "FIT progression exceeds maximum rank for starting rarity");
}

JsonObject ReadProfile(const fs::path& path) {
    const auto size = fs::file_size(path);
    Require(size <= kMaxFileBytes, "sidecar exceeds 256 KiB");
    std::ifstream input(path, std::ios::binary);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    Require(static_cast<bool>(input.read(bytes.data(), bytes.size())), "could not read file");
    std::string_view json(bytes);
    if (json.substr(0, 3) == "\xef\xbb\xbf") json.remove_prefix(3);
    const hstring className{name_of<JsonObject>()};
    IJsonObjectStatics factory{nullptr};
    check_hresult(RoGetActivationFactory(static_cast<HSTRING>(get_abi(className)),
        guid_of<IJsonObjectStatics>(), put_abi(factory)));
    JsonObject file = factory.Parse(to_hstring(json));
    CheckKeys(file, L"$schema", L"schemaVersion", L"outfits", L"weapons", L"weaponSkins");
    Require(file.GetNamedNumber(L"schemaVersion") == 1, "schemaVersion must be 1");
    Require(file.HasKey(L"outfits") || file.HasKey(L"weapons") || file.HasKey(L"weaponSkins"),
            "expected outfits, weapons, or weaponSkins");
    Require(!file.HasKey(L"weapons") || !file.HasKey(L"weaponSkins"), "choose one weapon array per sidecar");
    return file;
}

void ReadLayer(const fs::path& path, std::vector<dresscode_catalog::Outfit>& outfits,
               std::vector<Effects>& effective, bool author, void (*log)(const char*)) {
    try {
        if (!fs::exists(path)) return;
        const auto file = ReadProfile(path);
        if (!file.HasKey(L"outfits")) return;
        auto nextOutfits = outfits;
        auto next = effective;
        std::vector<bool> seen(outfits.size());
        const auto entries = file.GetNamedArray(L"outfits");
        for (const auto& value : entries) {
            const auto entry = value.GetObject();
            const bool registration = entry.HasKey(L"registration");
            Require(registration != entry.HasKey(L"match"), "expected either registration or match");
            if (registration) {
                Require(author, "separate outfit profiles require match");
                auto outfit = ReadRegistration(entry.GetNamedObject(L"registration"));
                Require(std::none_of(nextOutfits.begin(), nextOutfits.end(), [&](const auto& existing) {
                    return outfit.player == existing.player && outfit.name == existing.name &&
                           ((!outfit.meshPath.empty() && outfit.meshPath == existing.meshPath) ||
                            (!outfit.actorPath.empty() && outfit.actorPath == existing.actorPath));
                }), "outfit is already registered; use match to extend it");
                Apply(entry, outfit, next.emplace_back());
                nextOutfits.push_back(std::move(outfit));
            } else {
                const auto index = Match(entry.GetNamedObject(L"match"), outfits);
                Require(!seen[index], "duplicate outfit entry");
                seen[index] = true;
                Apply(entry, nextOutfits[index], next[index]);
            }
        }
        outfits = std::move(nextOutfits);
        effective = std::move(next);
        const auto message = "Loaded FITS sidecar: " + to_string(path.wstring()) + "\r\n";
        log(message.c_str());
    } catch (const hresult_error& error) {
        const auto message = "Ignored FITS sidecar " + to_string(path.wstring()) +
            ": invalid JSON or field type (" + to_string(error.message()) + ")\r\n";
        log(message.c_str());
    } catch (const std::exception& error) {
        const auto message = "Ignored FITS sidecar " + to_string(path.wstring()) + ": " + error.what() + "\r\n";
        log(message.c_str());
    }
}

std::uint8_t WeaponPlayer(const JsonObject& object) {
    return ProfilePlayer(object, true);
}

JsonArray WeaponEntries(const JsonObject& file) {
    if (!file.HasKey(L"weapons") && !file.HasKey(L"weaponSkins")) return JsonArray{};
    const auto entries = file.GetNamedArray(file.HasKey(L"weapons") ? L"weapons" : L"weaponSkins");
    Require(entries.Size() <= 256, "weapons exceeds 256 entries");
    return entries;
}

void ApplyWeaponProfile(const JsonObject& entry, WeaponSkin& skin) {
    const auto player = skin.player;
    auto& profile = skin.profile;
    if (entry.HasKey(L"equippable")) skin.equippable = entry.GetNamedBoolean(L"equippable");
    Require(!skin.equippable || player < player_roster::weaponEquipmentCount,
            "guest weapon profiles support appearances only");
    if (entry.HasKey(L"family")) {
        skin.familyExplicit = true;
        skin.family.clear();
        if (entry.GetNamedValue(L"family").ValueType() != JsonValueType::Null) {
            skin.family = Text(entry, L"family", 63);
            Require(skin.family.find_first_not_of(L' ') != std::wstring::npos &&
                    skin.family.find_first_of(L"\r\n\t") == std::wstring::npos, "invalid weapon family label");
        }
    }
    if (entry.HasKey(L"familyDefault")) skin.familyDefault = entry.GetNamedBoolean(L"familyDefault");
    const auto valid = [player](std::string_view id, bool ability = false) {
        return std::any_of(std::begin(stock_weapons::weapons), std::end(stock_weapons::weapons),
            [&](const auto& weapon) {
                return weapon.player == player && id == (ability ? weapon.ability : weapon.id);
            });
    };
    const auto requirement = [&](const wchar_t* key) -> std::string {
        auto id = ReadSourceId(entry.GetNamedString(key));
        Require(id.find('/') == id.npos && _stricmp(id.c_str(), "None") != 0, "invalid weapon requirement");
        return id;
    };
    if (entry.HasKey(L"baseWeapon")) {
        profile.baseWeapon = to_string(Text(entry, L"baseWeapon", 128));
        Require(valid(profile.baseWeapon), "unknown baseWeapon for this character");
    }
    if (entry.HasKey(L"ability")) {
        profile.ability = to_string(Text(entry, L"ability", 128));
        Require(valid(profile.ability, true), "unknown weapon ability for this character");
    }
    if (entry.HasKey(L"attack")) profile.attack = Integer(entry.GetNamedNumber(L"attack"), 0, 9999);
    if (entry.HasKey(L"magicAttack")) profile.magicAttack = Integer(entry.GetNamedNumber(L"magicAttack"), 0, 9999);
    if (entry.HasKey(L"materiaSlots")) {
        const auto slots = entry.GetNamedObject(L"materiaSlots");
        CheckKeys(slots, L"linkedPairs", L"single");
        const auto pairs = Integer(slots.GetNamedNumber(L"linkedPairs"), 0, 3);
        const auto single = Integer(slots.GetNamedNumber(L"single"), 0, 6);
        Require(2 * pairs + single <= 6, "a weapon supports at most six regular Materia slots");
        profile.materiaSlots = MateriaLayout{static_cast<std::uint8_t>(pairs), static_cast<std::uint8_t>(single)};
    }
    if (entry.HasKey(L"skills")) {
        const auto skills = entry.GetNamedArray(L"skills");
        Require(skills.Size() && skills.Size() <= 10, "expected 1 to 10 weapon skills");
        profile.skills.clear();
        for (const auto& value : skills) {
            auto id = to_string(value.GetString());
            // All 49 stock weapons use the ten selectable WeaponUpgrade rows
            // <weapon>_00_0001 through <weapon>_09_0001. Other rows are automatic.
            const std::string_view row = id;
            Require(row.size() == 18 && valid(row.substr(0, 10)) && row.substr(10, 2) == "_0" &&
                    row[12] >= '0' && row[12] <= '9' && row.substr(13) == "_0001",
                    "unknown selectable weapon skill for this character");
            Require(std::find(profile.skills.begin(), profile.skills.end(), id) == profile.skills.end(),
                    "duplicate weapon skill row");
            profile.skills.push_back(std::move(id));
        }
    }
    if (entry.HasKey(L"requiredItem")) profile.requiredItem = requirement(L"requiredItem");
    if (entry.HasKey(L"requiredStoryFlag")) profile.requiredStoryFlag = requirement(L"requiredStoryFlag");
}

void ApplyWeaponOverrides(const fs::path& path, std::vector<WeaponSkin>& skins) {
    if (path.empty() || !fs::exists(path)) return;
    Require(fs::is_regular_file(path), "expected a regular weapon sidecar file");
    const Apartment apartment;
    const auto entries = WeaponEntries(ReadProfile(path));
    std::vector<bool> seen(skins.size());
    for (const auto& value : entries) {
        const auto entry = value.GetObject();
        CheckKeys(entry, L"match", L"baseWeapon", L"attack", L"magicAttack", L"ability",
                  L"skills", L"requiredItem", L"requiredStoryFlag", L"materiaSlots",
                  L"equippable", L"family", L"familyDefault");
        const auto match = entry.GetNamedObject(L"match");
        CheckKeys(match, L"character", L"id", L"mesh");
        const auto player = WeaponPlayer(match);
        const bool byId = match.HasKey(L"id");
        Require(byId != match.HasKey(L"mesh"), "weapon match requires exactly one id or mesh");
        const auto key = byId ? to_string(Text(match, L"id", 64)) : AssetPath(match, L"mesh");
        std::size_t selected = skins.size();
        for (std::size_t i = 0; i < skins.size(); ++i) {
            const auto& candidate = skins[i];
            if (candidate.player != player ||
                (byId ? candidate.id != key : _stricmp(candidate.mesh.c_str(), key.c_str()) != 0)) continue;
            Require(selected == skins.size(), "ambiguous weapon match");
            selected = i;
        }
        Require(selected != skins.size(), "weapon match was not found in this plugin");
        Require(!seen[selected], "duplicate weapon match");
        seen[selected] = true;
        ApplyWeaponProfile(entry, skins[selected]);
    }
}

}

WeaponOverrides LoadWeaponSkins(const fs::path& author, void (*log)(const char*)) {
    try {
        if (!fs::exists(author)) return std::vector<WeaponSkin>{};
        Require(fs::is_regular_file(author), "expected a regular weapon sidecar file");
        const Apartment apartment;
        std::vector<WeaponSkin> skins;
        const auto entries = WeaponEntries(ReadProfile(author));
        for (const auto& value : entries) {
            const auto entry = value.GetObject();
            CheckKeys(entry, L"id", L"character", L"name", L"mesh", L"baseMeshes", L"baseWeapon",
                      L"attack", L"magicAttack", L"ability", L"skills", L"requiredItem", L"requiredStoryFlag", L"materiaSlots",
                      L"equippable", L"family", L"familyDefault");
            const auto id = Text(entry, L"id", 64);
            Require(!id.empty() && std::all_of(id.begin(), id.end(), [](wchar_t ch) {
                return (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L'-' || ch == L'_';
            }), "invalid weapon skin id");
            WeaponSkin skin{WeaponPlayer(entry), to_string(id),
                            Text(entry, L"name", 255), AssetPath(entry, L"mesh"), {}};
            ApplyWeaponProfile(entry, skin);
            Require(!skin.name.empty(), "weapon skin name must not be empty");
            Require(std::none_of(skins.begin(), skins.end(), [&](const auto& other) {
                return other.player == skin.player && other.id == skin.id;
            }), "duplicate weapon skin id for this character");
            if (entry.HasKey(L"baseMeshes")) {
                const auto meshes = entry.GetNamedArray(L"baseMeshes");
                Require(meshes.Size() && meshes.Size() <= 32, "expected 1 to 32 base weapon mesh names");
                for (const auto& mesh : meshes) {
                    auto name = to_string(mesh.GetString());
                    Require(!name.empty() && name.size() <= 128 &&
                            std::all_of(name.begin(), name.end(), [](char ch) {
                        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                               (ch >= '0' && ch <= '9') || ch == '_';
                    }), "invalid base weapon mesh name");
                    skin.baseMeshes.push_back(std::move(name));
                }
            }
            skins.push_back(std::move(skin));
        }
        return skins;
    } catch (const hresult_error& error) {
        log(("Skipped weapons in " + author.u8string() + ": " + to_string(error.message()) + "\r\n").c_str());
    } catch (const std::exception& error) {
        log(("Skipped weapons in " + author.u8string() + ": " + error.what() + "\r\n").c_str());
    }
    return std::nullopt;
}

std::vector<WeaponSkin> ResolveWeaponSkins(const std::vector<dresscode_catalog::Weapon>& weapons,
                                         WeaponOverrides declared, const fs::path& player,
                                         void (*log)(const char*)) {
    if (!declared) return {};
    auto overrides = std::move(*declared);
    // Dresscode authors can use one name for a group and describe each finish separately.
    const auto finish = [](const std::string& description) -> std::wstring {
        const auto first = description.find_first_not_of(" \t\r\n");
        if (first == description.npos) return {};
        auto text = std::string_view(description).substr(first);
        text = text.substr(0, text.find_last_not_of(" \t\r\n.") + 1);
        if (text.size() <= 28 && text.find_first_of(".\r\n") == text.npos) {
            return to_hstring(text).c_str();
        }
        constexpr std::string_view colors[] = {
            "PURPLE", "BLUE", "RED", "GREEN", "ORANGE", "YELLOW", "WHITE", "BLACK", "PINK", "CYAN",
        };
        const auto sentence = text.substr(0, text.find('.'));
        const auto word = [&](std::string_view color) {
            const auto pos = sentence.find(color);
            return pos != sentence.npos && (pos == 0 || sentence[pos - 1] == ' ') &&
                (pos + color.size() == sentence.size() || sentence[pos + color.size()] == ' ');
        };
        const auto match = std::find_if(std::begin(colors), std::end(colors), word);
        if (match == std::end(colors)) return {};
        std::wstring label(match->begin(), match->end());
        for (auto it = label.begin() + 1; it != label.end(); ++it) *it += L'a' - L'A';
        return label;
    };
    std::map<std::pair<std::uint8_t, std::wstring>, unsigned> nameCounts;
    for (const auto& weapon : weapons) {
        auto name = std::wstring(to_hstring(weapon.name).c_str());
        const auto variants = std::count_if(weapons.begin(), weapons.end(), [&](const auto& entry) {
            return entry.player == weapon.player && entry.name == weapon.name;
        });
        const auto family = variants > 1 ? name : std::wstring{};
        const auto found = std::find_if(overrides.begin(), overrides.end(), [&](const auto& skin) {
            return skin.player == weapon.player && _stricmp(skin.mesh.c_str(), weapon.meshPath.c_str()) == 0;
        });
        if (found != overrides.end()) {
            if (!found->familyExplicit) found->family = family;
            continue;
        }
        if (variants > 1) {
            const auto label = finish(weapon.description);
            if (!label.empty()) name += L" (" + label + L")";
        }
        const auto ordinal = ++nameCounts[{weapon.player, name}];
        if (ordinal > 1) name += L" (" + std::to_wstring(ordinal) + L")";
        auto id = weapon.meshPath;
        for (auto& ch : id) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        overrides.push_back({weapon.player, std::move(id), std::move(name), weapon.meshPath, {}});
        overrides.back().family = family;
    }
    // Apply player/collection changes last, after Dresscode has supplied all
    // implicit registrations. A bad match must never bypass an unlock rule.
    try {
        if (!overrides.empty()) ApplyWeaponOverrides(player, overrides);
        // Legacy conversion recipes use "<pack> (WE0000_11)". A collection
        // can split the finishes across several generated containers.
        for (auto& skin : overrides) {
            if (skin.familyExplicit || !skin.family.empty() || skin.baseMeshes.size() != 1 ||
                skin.mesh.rfind("/Game/RetroFITS/RetroFITS_Weapon_", 0) != 0) continue;
            const auto suffix = L" (" + std::wstring(to_hstring(skin.baseMeshes.front()).c_str()) + L")";
            if (skin.name.size() > suffix.size() &&
                skin.name.compare(skin.name.size()-suffix.size(), suffix.size(), suffix) == 0) {
                skin.family = skin.name.substr(0, skin.name.size()-suffix.size());
                skin.familySource = ":stock-recipe";
            }
        }
        return overrides;
    } catch (const hresult_error& error) {
        if (log) log(("Skipped weapons in " + player.u8string() + ": " + to_string(error.message()) + "\r\n").c_str());
    } catch (const std::exception& error) {
        if (log) log(("Skipped weapons in " + player.u8string() + ": " + error.what() + "\r\n").c_str());
    }
    return {};
}

bool MenuOrder::Before(const MenuOrder& other, SortMode mode) const {
    if (isDefault != other.isDefault) return isDefault;
    if (favorite != other.favorite) return favorite;
    if (mode == SortMode::Rarity && rarity != other.rarity)
        return rarity && (!other.rarity || *rarity < *other.rarity);
    return CompareStringOrdinal(name.c_str(), -1, other.name.c_str(), -1, TRUE) == CSTR_LESS_THAN;
}

std::vector<FamilyRow> GroupVariants(const std::vector<dresscode_catalog::Outfit>& outfits,
                                    const std::vector<Effects>& effects,
                                    const std::vector<std::size_t>& candidates) {
    std::vector<FamilyRow> rows;
    for (const auto index : candidates) {
        const auto& effect = effects[index];
        if (effect.hidden) {
            continue;
        }
        if (!effect.family.empty()) {
            const auto row = std::find_if(rows.begin(), rows.end(), [&](const auto& candidate) {
                return effect.SameFamily(effects[candidate.variants.front()]) &&
                    outfits[candidate.variants.front()].player == outfits[index].player;
            });
            if (row != rows.end()) {
                row->variants.push_back(index);
                continue;
            }
        }
        rows.push_back({effect.family, {index}});
    }
    for (auto& row : rows) {
        if (row.variants.size() == 1) {
            row.family.clear();
        } else {
            const auto preferred = std::find_if(row.variants.begin(), row.variants.end(),
                [&](const auto index) { return effects[index].familyDefault; });
            if (preferred != row.variants.end()) {
                std::rotate(row.variants.begin(), preferred, preferred + 1);
            }
        }
    }
    return rows;
}

ResolvedProgression ResolveProgression(const Effects& effects, std::uint64_t totalAp) {
    int rank = effects.familyStartingRank.value_or(effects.rarity.value_or(1));
    const auto* materia = &effects.materia;
    for (const auto& upgrade : effects.progression) {
        if (rank == maxFitRank) {
            break;
        }
        if (totalAp < static_cast<std::uint64_t>(upgrade.totalAp)) {
            return {rank, *materia, upgrade.totalAp};
        }
        ++rank;
        if (upgrade.materia) {
            materia = &*upgrade.materia;
        }
    }
    return {rank, *materia, std::nullopt};
}

void ApplyDefaultProgression(Effects& effects) {
    constexpr int rankCosts[] = {500, 1000, 2000, 4000};
    int totalAp = 0;
    auto materia = effects.materia;
    for (int rank = effects.familyStartingRank.value_or(effects.rarity.value_or(1)); rank < maxFitRank; ++rank) {
        totalAp += rankCosts[rank - 1];
        // Advance one Materia per rank and preserve linked pairs and slot roles.
        const auto upgrade = std::find_if(materia.begin(), materia.end(), [](const auto& slot) {
            return std::any_of(std::begin(materia_catalog::entries), std::end(materia_catalog::entries),
                [&](const auto& entry) { return slot.id == entry.id && slot.level < entry.maxLevel; });
        });
        if (upgrade == materia.end()) {
            effects.progression.push_back({totalAp, std::nullopt});
        } else {
            ++upgrade->level;
            effects.progression.push_back({totalAp, materia});
        }
    }
}

std::vector<Effects> Load(const fs::path& author, const fs::path& player,
                          std::vector<dresscode_catalog::Outfit>& outfits,
                          void (*log)(const char*)) {
    std::vector<Effects> effects(outfits.size());
    for (std::size_t i = 0; i < outfits.size(); ++i) {
        if (!outfits[i].variantFamilyKey.empty()) {
            effects[i].family = to_hstring(outfits[i].variantFamily).c_str();
            effects[i].inferredFamilyKey = outfits[i].variantFamilyKey;
            effects[i].familyDefault = outfits[i].variantDefault;
        }
        const auto& text = outfits[i].description;
        if (!text.empty() && text.size() <= INT_MAX) {
            const auto bytes = static_cast<int>(text.size());
            const auto size = MultiByteToWideChar(CP_UTF8, 0, text.data(), bytes, nullptr, 0);
            effects[i].description.resize(size);
            if (size) {
                MultiByteToWideChar(CP_UTF8, 0, text.data(), bytes, effects[i].description.data(), size);
            }
        }
    }
    std::error_code error;
    if (fs::exists(author, error) || fs::exists(player, error)) {
        try {
            const Apartment apartment;
            ReadLayer(author, outfits, effects, true, log);
            ReadLayer(player, outfits, effects, false, log);
        } catch (const hresult_error&) {
            log("Could not initialize the Windows JSON parser for FITS sidecars\r\n");
        }
    }
    return effects;
}

std::size_t PortraitBase(std::size_t index, const std::vector<dresscode_catalog::Outfit>& outfits,
                         const std::vector<Effects>& effects) {
    const auto family = effects[index].familyBase;
    if (!family) return index;
    std::optional<std::size_t> firstVisible;
    std::optional<std::size_t> firstBase;
    for (auto i = *family; i < outfits.size(); ++i) {
        if (effects[i].familyBase != family || effects[i].hidden) continue;
        if (effects[i].familyDefault) return i;
        if (!firstVisible) firstVisible = i;
        if (!firstBase && outfits[i].variantParentAsset.empty()) firstBase = i;
    }
    return firstBase.value_or(firstVisible.value_or(index));
}

bool CanUseGeneratedPortrait(std::size_t index, const std::vector<dresscode_catalog::Outfit>& outfits,
                             const std::vector<Effects>& effects, bool captureVariants) {
    return captureVariants || !outfits[index].portraitPose.empty() || PortraitBase(index, outfits, effects) == index;
}

static void AppendPortraitJobs(const std::vector<dresscode_catalog::Outfit>& outfits,
                               const std::vector<Effects>& effects, bool captureVariants, bool regenerate,
                               JsonArray& jobs, JsonArray& unsupported) {
    for (std::size_t i = 0; i < outfits.size(); ++i) {
        const auto& outfit = outfits[i];
        const bool replaceGenerated = regenerate && outfit.portraitPath == outfit.generatedPortraitPath;
        if (effects[i].hidden || (!outfit.portraitPath.empty() && !replaceGenerated) ||
            !CanUseGeneratedPortrait(i, outfits, effects, captureVariants)) continue;
        JsonObject row;
        row.SetNamedValue(L"name", JsonValue::CreateStringValue(to_hstring(outfit.name)));
        if (outfit.player < std::size(characters)) {
            row.SetNamedValue(L"character", JsonValue::CreateStringValue(characters[outfit.player].profile));
        }
        row.SetNamedValue(L"asset", JsonValue::CreateStringValue(to_hstring(outfit.AppearanceAsset())));
        if (!outfit.portraitProfile.empty()) {
            row.SetNamedValue(L"profile", JsonValue::CreateStringValue(outfit.portraitProfile));
        }
        if (!outfit.actorPath.empty() || outfit.meshPath.empty()) {
            unsupported.Append(row);
            continue;
        }
        row.SetNamedValue(L"mesh", JsonValue::CreateStringValue(to_hstring(outfit.meshPath)));
        if (!outfit.portraitPose.empty()) {
            row.SetNamedValue(L"portraitPose", JsonValue::CreateStringValue(outfit.portraitPose));
        }
        jobs.Append(row);
    }
}

bool ExportPortraitDemo(const fs::path& root,
                        const std::vector<dresscode_catalog::Outfit>& outfits,
                        const std::vector<Effects>& effects,
                        const std::vector<dresscode_catalog::Outfit>& portraitOutfits,
                        const std::vector<Effects>& portraitEffects, bool captureVariants, bool regenerate) {
    const auto path = root / L".retrofits-portrait-demo.json";

    const Apartment apartment;
    JsonArray jobs;
    JsonArray unsupported;
    AppendPortraitJobs(outfits, effects, captureVariants, regenerate, jobs, unsupported);
    AppendPortraitJobs(portraitOutfits, portraitEffects, captureVariants, regenerate, jobs, unsupported);
    JsonObject manifest;
    manifest.SetNamedValue(L"outfits", jobs);
    manifest.SetNamedValue(L"unsupported", unsupported);
    const auto pending = root / L".retrofits-portrait-demo.tmp";
    std::ofstream output(pending, std::ios::binary);
    output << to_string(manifest.Stringify()) << '\n';
    output.close();
    if (!output || !MoveFileExW(pending.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        throw std::runtime_error("Could not export the portrait demo catalog");
    }
    return jobs.Size() != 0;
}

}
