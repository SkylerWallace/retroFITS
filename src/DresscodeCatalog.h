#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dresscode_catalog {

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

}
