#pragma once

namespace outfit_effects {
enum class SortMode { Rarity, Name, Dresscode };
inline constexpr const wchar_t* sortNames[] = {L"Rarity", L"Name", L"Dresscode"};

constexpr SortMode NextSort(SortMode mode) {
    return mode == SortMode::Rarity ? SortMode::Name :
           mode == SortMode::Name ? SortMode::Dresscode : SortMode::Rarity;
}
}

struct FitsOptions {
    int sort, favoritesFirst;
};

inline constexpr int FitsLoveless = 1;
inline constexpr int FitsForcePortraits = 2;
inline constexpr int FitsUnlockModdedOutfits = 4;
inline constexpr int FitsUnlockAppearances = 16;

inline bool ValidFitsOptions(FitsOptions options) {
    return unsigned(options.sort) <= unsigned(outfit_effects::SortMode::Dresscode) &&
           unsigned(options.favoritesFirst) <= 1;
}
