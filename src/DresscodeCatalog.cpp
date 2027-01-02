#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "DresscodeCatalog.h"
#include "PlayerRoster.h"
#include "Utf.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <string_view>

namespace dresscode_catalog {
namespace {

void Require(bool valid) {
    if (!valid) {
        throw std::runtime_error("Malformed Dresscode registration");
    }
}

std::string ToUtf8(const std::uint8_t* bytes, std::size_t count) {
    Require(count <= INT_MAX);
    std::wstring text(count, L'\0');
    std::memcpy(text.data(), bytes, count * 2);
    if (text.empty()) {
        return {};
    }
    const auto size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                                          static_cast<int>(count), nullptr, 0, nullptr, nullptr);
    Require(size > 0);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(count),
                        result.data(), size, nullptr, nullptr);
    return result;
}

struct Cursor {
    const std::vector<std::uint8_t>& data;
    std::size_t position, end;

    void Skip(std::size_t count) {
        Require(position <= end && count <= end - position);
        position += count;
    }

    template<class T>
    T Take() {
        const auto start = position;
        Skip(sizeof(T));
        T value;
        std::memcpy(&value, data.data() + start, sizeof(value));
        return value;
    }

    std::string String(std::size_t count, bool wide) {
        const auto start = position;
        Require(count <= (end - position) / (wide ? 2 : 1));
        Skip(count * (wide ? 2 : 1));
        return wide ? ToUtf8(data.data() + start, count)
                    : std::string(reinterpret_cast<const char*>(data.data() + start), count);
    }
};

std::vector<std::string> Names(Cursor names, std::size_t count) {
    Require(count <= (names.end - names.position) / 2);
    std::vector<std::string> result;
    result.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto first = names.Take<std::uint8_t>();
        const auto length = (static_cast<std::size_t>(first & 127) << 8) |
                            names.Take<std::uint8_t>();
        const bool wide = (first & 128) != 0;
        if (wide && (names.position & 1)) {
            names.Skip(1);
        }
        result.push_back(names.String(length, wide));
    }
    return result;
}

struct Tagged {
    Cursor bytes;
    const std::vector<std::string>& names;

    std::string_view Name(std::uint32_t* number = nullptr) {
        const auto index = bytes.Take<std::uint32_t>() & 0x3fffffffU;
        const auto suffix = bytes.Take<std::uint32_t>();
        if (number) {
            *number = suffix;
        }
        Require(index < names.size());
        return names[index];
    }

    std::string String() {
        const auto count = bytes.Take<std::int32_t>();
        if (!count) {
            return {};
        }
        const auto size = static_cast<std::size_t>(count < 0 ? -std::int64_t{count} : count);
        const auto value = bytes.String(size - 1, count < 0);
        bytes.Skip(count < 0 ? 2 : 1);
        return value;
    }

    std::string SoftPath() {
        std::uint32_t number{};
        const auto package = Name(&number);
        const auto subPath = String();
        if (package == "None" || package.empty()) {
            return {};
        }
        std::string path(package);
        if (number) {
            path += "_" + std::to_string(number - 1);
        }
        if (!subPath.empty()) {
            path += ":" + subPath;
        }
        return path;
    }
};

struct Tag {
    std::string_view name, type, inner, mapValue;
    std::size_t end;
    bool boolean = false;
};

Tag ReadTag(Tagged& tagged) {
    const auto name = tagged.Name();
    if (name == "None") {
        return {};
    }
    const auto type = tagged.Name();
    const auto size = tagged.bytes.Take<std::uint32_t>();
    tagged.bytes.Skip(4);
    std::string_view inner, mapValue;
    bool boolean = false;
    if (type == "StructProperty") {
        inner = tagged.Name();
        tagged.bytes.Skip(16);
    } else if (type == "ArrayProperty" || type == "SetProperty" ||
               type == "EnumProperty" || type == "ByteProperty") {
        inner = tagged.Name();
    } else if (type == "MapProperty") {
        inner = tagged.Name();
        mapValue = tagged.Name();
    } else if (type == "BoolProperty") {
        boolean = tagged.bytes.Take<std::uint8_t>() != 0;
    }
    const auto hasGuid = tagged.bytes.Take<std::uint8_t>();
    Require(hasGuid <= 1);
    tagged.bytes.Skip(hasGuid ? 16 : 0);
    Require(size <= tagged.bytes.end - tagged.bytes.position);
    return {name, type, inner, mapValue, tagged.bytes.position + size, boolean};
}

bool IsField(std::string_view tag, std::string_view name) {
    if (tag == name) {
        return true;
    }
    const auto tail = name.size();
    return tag.size() > tail + 1 && tag.substr(0, tail) == name && tag[tail] == '_' &&
           tag[tail + 1] >= '0' && tag[tail + 1] <= '9';
}

template<class Visit>
void Properties(Tagged& tagged, Visit visit) {
    while (tagged.bytes.position < tagged.bytes.end) {
        const auto tag = ReadTag(tagged);
        if (tag.name.empty()) {
            return;
        }
        Tagged value{{tagged.bytes.data, tagged.bytes.position, tag.end}, tagged.names};
        visit(tag, value);
        tagged.bytes.position = tag.end;
    }
}

std::uint8_t Player(std::string_view name) {
    const auto colon = name.rfind("::");
    const auto value = colon == name.npos ? name : name.substr(colon + 2);
    for (std::uint8_t player = 0; player < player_roster::outfitCount; ++player) {
        if (player_roster::characters[player].dresscode == value) return player;
    }
    return 0xff;
}

std::string_view TrimVariantName(std::string_view name) {
    constexpr std::string_view whitespace = " \t\r\n";
    const auto first = name.find_first_not_of(whitespace);
    if (first == name.npos) return {};
    return name.substr(first, name.find_last_not_of(whitespace) - first + 1);
}

std::wstring ModLabel(std::string_view name) {
    const auto label = TrimVariantName(name);
    if (label.empty() || label.size() > 1024 || label.find('\0') != label.npos) return {};
    return utf::Wide(label);
}

// Dresscode allows a string GroupKey in AdditionalData.CustomData to
// override the plugin's FriendlyName for an individual registration.
std::wstring ReadGroupKey(Tagged additional) {
    std::wstring group;
    try {
        Properties(additional, [&](Tag tag, Tagged map) {
            if (!IsField(tag.name, "CustomData") || tag.type != "MapProperty" ||
                tag.inner != "NameProperty" || tag.mapValue != "StructProperty") return;
            if (map.bytes.Take<std::uint32_t>() != 0) return;
            const auto count = map.bytes.Take<std::uint32_t>();
            Require(count <= 4096);
            for (unsigned i = 0; i < count; ++i) {
                const auto key = map.Name();
                bool isString = false;
                std::string text;
                Properties(map, [&](Tag field, Tagged value) {
                    if (key != "GroupKey") return;
                    if (IsField(field.name, "ConfigType") &&
                        (field.type == "ByteProperty" || field.type == "EnumProperty"))
                        isString = value.Name() == "UDE_ModConfigType::NewEnumerator3";
                    if (IsField(field.name, "DefaultString") && field.type == "StrProperty")
                        text = value.String();
                });
                if (isString) group = ModLabel(text);
            }
        });
    } catch (const std::exception&) {
        // Optional custom data should never prevent an outfit from loading.
        return {};
    }
    return group;
}

Outfit Entry(Tagged& entry) {
    Outfit outfit{};
    outfit.player = 0xff;
    Properties(entry, [&](Tag root, Tagged& value) {
        if (root.type != "StructProperty") {
            return;
        }
        if (IsField(root.name, "GeneralData")) {
            Properties(value, [&](Tag tag, Tagged& field) {
                if (tag.type == "StrProperty" && IsField(tag.name, "Name")) {
                    outfit.name = field.String();
                } else if (tag.type == "StrProperty" && IsField(tag.name, "Description")) {
                    outfit.description = field.String();
                } else if (IsField(tag.name, "PreviewImage") &&
                           (tag.inner == "SoftObjectPath" || tag.type == "SoftObjectProperty")) {
                    outfit.portraitPath = field.SoftPath();
                }
            });
        } else if (IsField(root.name, "AdditionalData")) {
            outfit.modName = ReadGroupKey(value);
        } else if (IsField(root.name, "SkeletalMeshData")) {
            Properties(value, [&](Tag tag, Tagged& field) {
                if ((tag.type == "NameProperty" || tag.type == "EnumProperty" ||
                     tag.type == "ByteProperty") && IsField(tag.name, "PlayerType")) {
                    outfit.player = Player(field.Name());
                } else if (tag.inner == "SoftObjectPath" || tag.type == "SoftObjectProperty") {
                    if (IsField(tag.name, "SkeletalMesh")) {
                        outfit.meshPath = field.SoftPath();
                    } else if (IsField(tag.name, "Actor")) {
                        outfit.actorPath = field.SoftPath();
                    }
                }
            });
        }
    });
    if (outfit.portraitPath == "/FF7RML/UI/Dresscode_TemplateIcon_Sprite.Dresscode_TemplateIcon_Sprite") {
        outfit.portraitPath.clear();
    }
    return outfit;
}

std::string PluginLabel(std::string_view asset) {
    const auto end = asset.find('/', 1);
    if (asset.empty() || asset.front() != '/' || end == asset.npos) return {};
    std::string label;
    for (std::size_t i = 1; i < end; ++i) {
        if (i > 1 && asset[i - 1] >= 'a' && asset[i - 1] <= 'z' &&
            asset[i] >= 'A' && asset[i] <= 'Z') {
            label += ' ';
        }
        label += asset[i] == '_' ? ' ' : asset[i];
    }
    return label;
}

std::string_view VariantNameStem(std::string_view name) {
    name = TrimVariantName(name);
    const auto qualifier = name.rfind(" (");
    return qualifier != name.npos && name.back() == ')' ? name.substr(0, qualifier) : std::string_view{};
}

std::string_view DashVariantStem(std::string_view name) {
    name = TrimVariantName(name);
    constexpr std::string_view separator = " - ";
    const auto dash = name.find(separator);
    return dash != name.npos && dash > 0 && name.size() > dash + separator.size()
        ? name.substr(0, dash) : std::string_view{};
}

bool IsNumberedVariation(std::string_view name) {
    constexpr std::string_view prefix = "Variation ";
    return name.size() > prefix.size() && name.substr(0, prefix.size()) == prefix &&
        std::all_of(name.begin() + prefix.size(), name.end(), [](char ch) {
            return ch >= '0' && ch <= '9';
        });
}

void SetVariantFamily(const std::vector<Outfit*>& entries, const std::string& label) {
    if (entries.size() < 2 || label.empty()) return;
    auto& anchor = *entries.front();
    anchor.variantDefault = true;
    for (auto* entry : entries) {
        entry->variantFamily = label;
        entry->variantFamilyKey = anchor.AppearanceAsset();
    }
}

// Cooked registrations can name their styles "Outfit - Style", even when
// the appearances use unrelated mesh and Blueprint package names.
void FindNamedVariantFamilies(const std::vector<Outfit*>& entries) {
    for (auto* candidate : entries) {
        if (!candidate->variantFamilyKey.empty()) continue;
        auto stemOf = DashVariantStem;
        auto stem = stemOf(candidate->name);
        if (stem.empty()) {
            stemOf = VariantNameStem;
            stem = stemOf(candidate->name);
        }
        if (stem.empty()) continue;
        std::vector<Outfit*> family;
        for (auto* entry : entries) {
            if (!entry->variantFamilyKey.empty()) continue;
            if (TrimVariantName(entry->name) == stem || stemOf(entry->name) == stem) {
                family.push_back(entry);
            }
        }
        if (family.size() < 2) continue;
        const auto base = std::find_if(family.begin(), family.end(), [&](const auto* entry) {
            return TrimVariantName(entry->name) == stem;
        });
        if (base != family.end()) std::rotate(family.begin(), base, base + 1);
        SetVariantFamily(family, std::string(stem));
    }
}

std::string_view MeshPackage(const Outfit& outfit) {
    const std::string_view mesh = outfit.meshPath;
    return mesh.substr(0, mesh.find('.'));
}

bool IsSiblingMeshOption(std::string_view base, std::string_view variant, std::string_view label) {
    label = TrimVariantName(label);
    if (label.compare(0, 5, "With ") != 0 && label.compare(0, 8, "Without ") != 0) return false;
    const auto baseLeaf = base.rfind('/');
    const auto variantLeaf = variant.rfind('/');
    if (baseLeaf == base.npos || variantLeaf == variant.npos ||
        base.substr(baseLeaf + 1) != variant.substr(variantLeaf + 1)) return false;
    const auto branch = base.rfind('/', baseLeaf - 1);
    if (branch == base.npos || branch <= base.find('/', 1) || variantLeaf <= branch) return false;
    // The stock mesh name can be reused throughout a pack. Also require a
    // nearby folder and an authored "With"/"Without" option label.
    return variant.substr(0, branch + 1) == base.substr(0, branch + 1);
}

void AttachMeshVariant(const std::vector<Outfit*>& entries, Outfit& base, Outfit& variant) {
    if (base.variantFamilyKey.empty()) {
        base.variantFamily = TrimVariantName(base.name);
        base.variantFamilyKey = base.AppearanceAsset();
        base.variantDefault = true;
    }
    const auto previous = variant.variantFamilyKey;
    for (auto* entry : entries) {
        if (entry == &variant || (!previous.empty() && entry->variantFamilyKey == previous)) {
            entry->variantFamily = base.variantFamily;
            entry->variantFamilyKey = base.variantFamilyKey;
            entry->variantDefault = false;
        }
    }
}

void FindNamedMeshVariants(const std::vector<Outfit*>& entries) {
    auto defaults = entries;
    std::stable_sort(defaults.begin(), defaults.end(), [](const auto* left, const auto* right) {
        return left->meshPath.size() < right->meshPath.size();
    });
    for (auto* candidate : defaults) {
        if (TrimVariantName(candidate->name).empty() || candidate->meshPath.empty() || !candidate->actorPath.empty()) {
            continue;
        }
        const auto package = MeshPackage(*candidate);
        for (auto* entry : entries) {
            if (entry == candidate || entry->name.empty() || !entry->actorPath.empty() ||
                (!candidate->variantFamilyKey.empty() && entry->variantFamilyKey == candidate->variantFamilyKey)) continue;
            const auto variant = MeshPackage(*entry);
            const bool suffix = variant.size() > package.size() + 1 && variant.substr(0, package.size()) == package &&
                (variant[package.size()] == '_' || variant[package.size()] == '-') &&
                variant.find('/', package.size()) == variant.npos;
            if ((suffix && (candidate->variantFamilyKey.empty() || entry->variantFamilyKey.empty())) ||
                IsSiblingMeshOption(package, variant, entry->name)) {
                AttachMeshVariant(entries, *candidate, *entry);
            }
        }
    }
}

void FindVariantFamilies(std::vector<Outfit>& outfits, std::size_t first) {
    const auto begin = outfits.begin() + first;
    for (std::uint8_t player = 0; player < player_roster::outfitCount; ++player) {
        std::vector<Outfit*> entries;
        for (auto it = begin; it != outfits.end(); ++it) {
            if (it->player == player) entries.push_back(&*it);
        }
        if (entries.size() < 2 || entries.front()->name.empty()) continue;
        auto& anchor = *entries.front();
        const bool distinctNames = std::any_of(entries.begin(), entries.end(), [&](const auto* entry) {
            return !entry->name.empty() && entry->name != anchor.name;
        });
        const std::string_view asset = anchor.AppearanceAsset();
        const auto slash = asset.rfind('/');
        const auto directory = asset.substr(0, slash + 1);
        const auto leaf = asset.substr(slash + 1);
        // Named colorways can also be separate copies of the same mesh in
        // subfolders beneath the default mesh's directory.
        const bool nestedCopies = slash != asset.npos && std::all_of(
            entries.begin() + 1, entries.end(), [&](const auto* entry) {
                if (!entry->actorPath.empty()) return false;
                const std::string_view path = entry->meshPath;
                const auto subfolderEnd = path.rfind('/');
                return subfolderEnd != path.npos && subfolderEnd > slash &&
                    path.substr(0, directory.size()) == directory && path.substr(subfolderEnd + 1) == leaf;
            });
        Outfit* parent = nullptr;
        bool hasSubvariants = false;
        for (auto* entry : entries) {
            if (!entry->name.empty()) {
                parent = entry;
            } else {
                hasSubvariants = true;
                entry->variantParentAsset = parent->AppearanceAsset();
                if (distinctNames) entry->variantParentName = parent->name;
            }
        }
        const auto stem = VariantNameStem(anchor.name);
        const bool sharedStem = !stem.empty() && std::all_of(entries.begin(), entries.end(),
            [&](const auto* entry) { return VariantNameStem(entry->name) == stem; });
        const bool numbered = std::all_of(entries.begin(), entries.end(),
            [](const auto* entry) { return IsNumberedVariation(entry->name); });
        if (distinctNames && !hasSubvariants && !nestedCopies && !sharedStem && !numbered) {
            FindNamedVariantFamilies(entries);
            // Dresscode packs can name every variation independently while
            // retaining the default mesh's package name as a common prefix.
            FindNamedMeshVariants(entries);
            continue;
        }
        const auto label = sharedStem ? std::string(stem) :
            distinctNames && !nestedCopies ? PluginLabel(asset) : anchor.name;
        SetVariantFamily(entries, label);
    }
}

void ReadEntries(Tagged& payload, Registrations& registrations) {
    bool auxiliary = false;
    bool weapon = false;
    std::vector<Outfit> entries;
    Properties(payload, [&](Tag tag, Tagged& value) {
        if (tag.name == "Mod Type") {
            auxiliary = true;
            // Dresscode serializes its Weapon enum entry under this cooked name.
            weapon = (tag.type == "ByteProperty" || tag.type == "EnumProperty") &&
                tag.inner == "E_ModType" && value.Name() == "E_ModType::NewEnumerator2";
        }
        if (tag.name != "Character Data" || tag.type != "ArrayProperty" ||
            tag.inner != "StructProperty") {
            return;
        }
        const auto count = value.bytes.Take<std::uint32_t>();
        Require(count <= 4096);
        const auto innerTag = ReadTag(value);
        Require(innerTag.type == "StructProperty");
        const auto first = entries.size();
        for (std::uint32_t i = 0; i < count; ++i) {
            auto outfit = Entry(value);
            if (outfit.player != 0xff && (!outfit.meshPath.empty() || !outfit.actorPath.empty())) {
                entries.push_back(std::move(outfit));
            }
        }
        FindVariantFamilies(entries, first);
    });
    if (weapon) {
        for (auto& entry : entries) {
            const auto name = TrimVariantName(entry.name);
            if (entry.player < player_roster::weaponAppearanceCount && !entry.meshPath.empty() && !name.empty()) {
                registrations.weapons.push_back({entry.player, std::string(name), std::move(entry.meshPath),
                                                  std::move(entry.description)});
            }
        }
    } else if (!auxiliary) {
        registrations.outfits.insert(registrations.outfits.end(), std::make_move_iterator(entries.begin()),
                                     std::make_move_iterator(entries.end()));
    }
}

} // namespace

void GroupPluginVariants(std::vector<Outfit>& outfits, std::string_view plugin) {
    for (std::uint8_t player = 0; player < player_roster::outfitCount; ++player) {
        std::vector<Outfit*> entries;
        for (auto& outfit : outfits) {
            if (outfit.player == player) entries.push_back(&outfit);
        }
        // Recognizable families stay separate, even when they share a plugin.
        FindNamedVariantFamilies(entries);
        FindNamedMeshVariants(entries);
        entries.erase(std::remove_if(entries.begin(), entries.end(), [](const auto* outfit) {
            return !outfit->variantFamilyKey.empty();
        }), entries.end());
        if (entries.size() < 2) continue;
        const auto& anchor = *entries.front();
        const auto label = PluginLabel(anchor.AppearanceAsset());
        SetVariantFamily(entries, label.empty() ? anchor.name : label);
    }
    const auto familyPrefix = std::string(plugin) + ':';
    for (auto& outfit : outfits) {
        if (!outfit.variantFamilyKey.empty()) {
            outfit.variantFamilyKey.insert(0, familyPrefix);
        }
    }
}

Registrations Read(const std::vector<std::uint8_t>& package) {
    constexpr std::uint64_t registrationClass = 0xbc84a4240bbde881;
    Cursor header{package, 24, package.size()};
    const auto namesOffset = header.Take<std::uint32_t>();
    const auto namesSize = header.Take<std::uint32_t>();
    header.Skip(4);
    const auto hashSize = header.Take<std::uint32_t>();
    header.Skip(4);
    const auto exports = header.Take<std::uint32_t>();
    const auto bundles = header.Take<std::uint32_t>();
    const auto graph = header.Take<std::uint32_t>();
    const auto graphSize = header.Take<std::uint32_t>();
    Require(namesOffset >= 64 && namesOffset <= package.size() &&
            namesSize <= package.size() - namesOffset && hashSize >= 8 && hashSize % 8 == 0 &&
            exports >= 64 && bundles >= exports && graph >= bundles && (bundles - exports) % 72 == 0 &&
            graph <= package.size() && graphSize <= package.size() - graph);
    const auto names = Names({package, namesOffset, std::size_t{namesOffset} + namesSize},
                             hashSize / 8 - 1);
    std::size_t offset = std::size_t{graph} + graphSize;
    Registrations registrations;
    for (std::size_t entry = exports; entry < bundles; entry += 72) {
        Cursor table{package, entry + 8, bundles};
        const auto length = table.Take<std::uint64_t>();
        table.Skip(16);
        const auto type = table.Take<std::uint64_t>();
        Require(length <= package.size() - offset);
        const auto end = offset + static_cast<std::size_t>(length);
        if (type == registrationClass) {
            Tagged payload{{package, offset, end}, names};
            ReadEntries(payload, registrations);
        }
        offset = end;
    }
    return registrations;
}

bool Wardrobe::TargetsMesh(std::string_view path) const {
    const auto dot = path.rfind('.');
    if (dot == path.npos) return false;
    return std::any_of(meshes.begin(), meshes.end(), [&](const Mesh& mesh) {
        return mesh.name == path.substr(dot + 1) &&
            (mesh.package.empty() || mesh.package == path.substr(0, dot));
    });
}

void ReadWardrobe(const std::vector<std::uint8_t>& package, Wardrobe& wardrobe) {
    try {
        Cursor header{package, 24, package.size()};
        const auto nameStart = header.Take<std::uint32_t>();
        const auto nameSize = header.Take<std::uint32_t>();
        header.Skip(4);
        const auto hashes = header.Take<std::uint32_t>();
        header.Skip(4);
        const auto exports = header.Take<std::uint32_t>();
        const auto bundles = header.Take<std::uint32_t>();
        const auto graph = header.Take<std::uint32_t>();
        const auto graphSize = header.Take<std::uint32_t>();
        Require(nameStart <= package.size() && nameSize <= package.size() - nameStart &&
                hashes >= 8 && hashes % 8 == 0 && exports <= bundles && bundles <= graph &&
                graph <= package.size() && graphSize <= package.size() - graph &&
                (bundles - exports) % 72 == 0);
        const auto names = Names({package, nameStart, std::size_t{nameStart} + nameSize}, hashes / 8 - 1);
        Tagged root{{package, 0, package.size()}, names};
        const auto packagePath = root.Name();
        const auto mountEnd = packagePath.find('/', 1);
        if (packagePath.empty() || packagePath.front() != '/' || mountEnd == packagePath.npos) return;
        const auto relativePath = packagePath.substr(mountEnd);
        // Match the metadata path constructed by RML's GetModConfigDA.
        const bool configPackage = relativePath == "/MetaData/DA_ModConfig" ||
                                   relativePath == "/Metadata/DA_ModConfig";
        const bool metadataPackage = relativePath == "/MetaData/DA_ModMetaData" ||
                                     relativePath == "/Metadata/DA_ModMetaData";
        const bool actorPackage = relativePath == "/ModActor";
        if (!configPackage && !metadataPackage && !actorPackage) return;
        const auto count = (bundles - exports) / 72;
        Require(count && count <= 4096 && std::size_t{graph - bundles} >= count * 16 + 8);
        const auto commands = graph - count * 16;
        std::size_t offset = std::size_t{graph} + graphSize;
        Wardrobe next = wardrobe;
        Cursor order{package, commands, graph};
        std::vector<bool> seen(count);
        while (order.position < order.end) {
            const auto index = order.Take<std::uint32_t>();
            const auto command = order.Take<std::uint32_t>();
            Require(index < count && command <= 1);
            if (!command) continue;
            Require(!seen[index]);
            seen[index] = true;
            Tagged entry{{package, exports + index * 72 + 8, bundles}, names};
            const auto size = entry.bytes.Take<std::uint64_t>();
            const auto name = entry.Name();
            Require(size <= package.size() - offset);
            Tagged payload{{package, offset, offset + static_cast<std::size_t>(size)}, names};
            offset = payload.bytes.end;
            if (metadataPackage && name == "DA_ModMetaData") {
                Properties(payload, [&](Tag tag, Tagged value) {
                    if (tag.name != "MetaData" || tag.type != "StructProperty") return;
                    Properties(value, [&](Tag field, Tagged item) {
                        if (!IsField(field.name, "FriendlyName") || field.type != "StrProperty") return;
                        next.modName = ModLabel(item.String());
                    });
                });
            } else if (configPackage && name == "DA_ModConfig") {
                Properties(payload, [&](Tag tag, Tagged value) {
                    if (tag.name != "ModConfiguration" || tag.type != "MapProperty" ||
                        tag.inner != "NameProperty") return;
                    Require(value.bytes.Take<std::uint32_t>() == 0);
                    const auto rows = value.bytes.Take<std::uint32_t>();
                    Require(rows > 0 && rows <= 64);
                    std::vector<WardrobeSetting> settings;
                    for (unsigned row = 0; row < rows; ++row) {
                        WardrobeSetting setting;
                        setting.key = value.Name();
                        Properties(value, [&](Tag field, Tagged item) {
                            if (IsField(field.name, "Label") && field.type == "StrProperty") {
                                setting.label = item.String();
                            } else if (IsField(field.name, "DefaultBool") && field.type == "BoolProperty") {
                                setting.hidden = field.boolean;
                            } else if (IsField(field.name, "DefaultInt") && field.type == "IntProperty") {
                                setting.number = item.bytes.Take<std::int32_t>();
                            }
                        });
                        settings.push_back(std::move(setting));
                    }
                    next.settings = std::move(settings);
                });
            } else if (actorPackage && name == "Default__ModActor_C") {
                next.controller = std::string(packagePath) + ".ModActor_C";
                Properties(payload, [&](Tag tag, Tagged value) {
                    // Older controllers prefix MeshPaths with the outfit name and
                    // compare full object paths instead of short mesh names.
                    constexpr std::string_view suffix = "MeshPaths";
                    const bool paths = tag.inner == "StrProperty" && tag.name.size() >= suffix.size() &&
                        tag.name.substr(tag.name.size() - suffix.size()) == suffix;
                    const bool namesOnly = tag.name == "WhitelistMeshNames" && tag.inner == "NameProperty";
                    const bool colors = tag.name == "ColorMaterials" && tag.inner == "SoftObjectProperty";
                    if (tag.type == "ArrayProperty" && (paths || namesOnly || colors)) {
                        const auto rows = value.bytes.Take<std::uint32_t>();
                        Require(rows <= 64);
                        if (colors) next.colors.clear();
                        else next.meshes.clear();
                        for (unsigned row = 0; row < rows; ++row) {
                            if (colors) next.colors.push_back(value.SoftPath());
                            else if (namesOnly) next.meshes.push_back({std::string(value.Name()), {}});
                            else {
                                const auto path = value.String();
                                const auto dot = path.rfind('.');
                                if (dot == path.npos || dot <= mountEnd + 1 || dot + 1 == path.size() ||
                                    path.compare(0, mountEnd + 1, packagePath.substr(0, mountEnd + 1)) != 0 ||
                                    path.find('\0') != path.npos) continue;
                                next.meshes.push_back({path.substr(dot + 1), path.substr(0, dot)});
                            }
                        }
                    } else if (tag.name == "SlotToggles" && tag.type == "MapProperty" &&
                               tag.mapValue == "IntProperty" &&
                               (tag.inner == "NameProperty" || tag.inner == "StrProperty")) {
                        Require(value.bytes.Take<std::uint32_t>() == 0);
                        const auto rows = value.bytes.Take<std::uint32_t>();
                        Require(rows <= 64);
                        next.slots.clear();
                        for (unsigned row = 0; row < rows; ++row) {
                            const auto key = tag.inner == "StrProperty" ? value.String() : std::string(value.Name());
                            next.slots.emplace_back(key, value.bytes.Take<std::int32_t>());
                        }
                        Require(value.bytes.position == value.bytes.end);
                    } else if (tag.type == "NameProperty") {
                        if (tag.name == "ColorConfigKey") next.colorKey = value.Name();
                        if (tag.name == "ColorSlotName") next.colorSlot = value.Name();
                    }
                });
            }
        }
        Require(std::all_of(seen.begin(), seen.end(), [](bool value) { return value; }));
        wardrobe = std::move(next);
    } catch (const std::exception&) {
        // Unknown or malformed wardrobe packages leave mesh discovery available.
    }
}

} // namespace dresscode_catalog
