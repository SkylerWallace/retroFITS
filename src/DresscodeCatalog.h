#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dresscode_catalog {

struct WardrobeSetting {
    std::string key, label;
    int number = 0;
    bool hidden = false;
};

struct Wardrobe {
    struct Mesh {
        std::string name;
        std::string package; // Empty for WhitelistMeshNames.
    };
    std::vector<WardrobeSetting> settings;
    std::vector<std::pair<std::string, int>> slots;
    std::vector<Mesh> meshes;
    std::vector<std::string> colors;
    std::string colorKey, colorSlot, controller;
    std::wstring modName;

    bool TargetsMesh(std::string_view path) const;
};

struct Outfit {
    std::uint8_t player;
    std::string name;
    std::string description;
    std::string meshPath;
    std::string actorPath;
    std::string portraitPath;
    std::string shopPortraitPath;
    std::wstring portraitPose;
    std::string variantFamily;
    std::string variantFamilyKey;
    bool variantDefault = false;
    std::string variantParentAsset;
    std::string variantParentName;
    std::shared_ptr<const Wardrobe> wardrobe;
    std::wstring portraitProfile;
    std::string generatedPortraitPath;
    bool portraitInherited = false;
    std::string moogleMeshPath;
    std::wstring modName;

    const std::string& AppearanceAsset() const {
        return actorPath.empty() ? meshPath : actorPath;
    }

    const std::string& ShopPortrait() const {
        return shopPortraitPath.empty() ? portraitPath : shopPortraitPath;
    }
};

struct Weapon {
    std::uint8_t player;
    std::string name;
    std::string meshPath;
    std::string description;
};

struct Registrations {
    std::vector<Outfit> outfits;
    std::vector<Weapon> weapons;
};

// Read the cooked metadata without loading its FF7RML Blueprint class.
Registrations Read(const std::vector<std::uint8_t>& package);
// Group cooked registrations collected from one plugin before applying profile overrides.
void GroupPluginVariants(std::vector<Outfit>& outfits, std::string_view plugin);
void ReadWardrobe(const std::vector<std::uint8_t>& package, Wardrobe& wardrobe);

}
