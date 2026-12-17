#pragma once

#include "OutfitEffects.h"

namespace loveless {

// Chapt_0012_121..125 and the pre-play checkpoints share the date
// interval. 12130 starts the return to the colosseum.
constexpr bool UseScriptedCostume(bool menu, bool stageActor, int progress, bool keepOverride = false) {
    return !keepOverride && !menu && stageActor && progress >= 12120 && progress < 12130;
}

struct Outfit {
    const char* spec;
    std::uint8_t player;
    outfit_effects::ModularOutfit profile;
    // The tiara shares the Acc material with jewelry. In the reference pose
    // there's a gap between them, at a different height for each character.
    int accessorySection = -1;
    float tiaraHeight = 0;
};

inline outfit_effects::ModularOption Toggle(const wchar_t* name, const char* slot) {
    outfit_effects::ModularOption option;
    option.id = option.label = name;
    option.slot = slot;
    return option;
}

inline constexpr char maskless[] = "PC0000_17_Cloud_LovelessNoMask";
inline constexpr char masklessCape[] = "PC0000_17_Cloak";
inline const auto cloudCape = Toggle(L"Cape", "PC0000_11_Cloak");
inline const auto cloudMask = Toggle(L"Mask", ""); // Uses the maskless mesh.

inline const Outfit outfits[] = {
    {"PC0000_11_Cloud_Loveless", 0, {L"Loveless.Cloud", {}, {cloudCape, cloudMask}}},
    {"PC0001_04_Barret_Loveless", 1, {L"Loveless.Barret", {}, {
        Toggle(L"Helmet", "PC0001_04_BodyA"), Toggle(L"Cape", "PC0001_04_Mantle")}}},
    {"PC0002_10_Tifa_Loveless", 2, {L"Loveless.Tifa", {}, {Toggle(L"Tiara", "PC0002_10_Acc")}}, 10, 160},
    {"PC0003_09_Aerith_Loveless", 3, {L"Loveless.Aerith", {}, {Toggle(L"Tiara", "PC0003_09_Acc")}}, 5, 158},
    {"PC0005_08_Yuffie_Loveless", 5, {L"Loveless.Yuffie", {}, {Toggle(L"Tiara", "PC0005_08_Acc")}}, 7, 152},
};

inline const char* CapeSlot(bool noMask) {
    return noMask ? masklessCape : cloudCape.slot.c_str();
}

} // namespace loveless
