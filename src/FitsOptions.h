#pragma once

struct FitsOptions {
    int byName, favoritesFirst;
};

inline constexpr int FitsLoveless = 1;
inline constexpr int FitsForcePortraits = 2;
inline constexpr int FitsUnlockModdedOutfits = 4;

inline bool ValidFitsOptions(FitsOptions options) {
    return unsigned(options.byName)<=1 && unsigned(options.favoritesFirst)<=1;
}
