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
    std::vector<WardrobeSetting> settings;
    std::vector<std::pair<std::string, int>> slots;
    std::vector<std::string> meshes, colors;
    std::string colorKey, colorSlot, controller;
};

struct Outfit {
    std::uint8_t player;
    std::string name;
    std::string description;
    std::string meshPath;
    std::string actorPath;
    std::string portraitPath;
    std::string shopPortraitPath;
    std::string variantFamily;
    std::string variantFamilyKey;
    bool variantDefault = false;
    std::string variantParentAsset;
    std::string variantParentName;
    std::shared_ptr<const Wardrobe> wardrobe;
    std::wstring portraitProfile;
    std::string generatedPortraitPath;
    bool portraitInherited = false;

    const std::string& AppearanceAsset() const {
        return actorPath.empty() ? meshPath : actorPath;
    }

    const std::string& ShopPortrait() const {
        return shopPortraitPath.empty() ? portraitPath : shopPortraitPath;
    }
};

// Reads the cooked registration directly and never instantiates its
// FF7RML-dependent Blueprint class. Weapon registrations yield no outfits.
std::vector<Outfit> Read(const std::vector<std::uint8_t>& package);
// Group cooked registrations collected from one plugin before applying profile overrides.
void GroupPluginVariants(std::vector<Outfit>& outfits, std::string_view plugin);
void ReadWardrobe(const std::vector<std::uint8_t>& package, Wardrobe& wardrobe);

}
