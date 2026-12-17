// The paired MCM and FITS shortcut share the existing per-installation INI.
constexpr struct FitsFlag {
    int bit;
    const wchar_t* key;
} fitsFlags[] = {
    {FitsLoveless, L"LovelessOverride"},
    {FitsForcePortraits, L"ForcePortraits"},
    {FitsUnlockModdedOutfits, L"UnlockModdedOutfits"},
    {FitsUnlockAppearances, L"UnlockAppearances"},
};

int ReadFitsFlags() noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        if (path.empty()) return -1;
        int flags = 0;
        for (const auto& flag : fitsFlags) {
            if (GetPrivateProfileIntW(L"OutfitMenu", flag.key, 0, path.c_str())) flags |= flag.bit;
        }
        return flags;
    } catch (...) { return -1; }
}

// Avoid reading the INI for each variant, shop product, or reward check.
int& LiveFitsFlags() {
    static int flags = ReadFitsFlags();
    return flags;
}

bool KeepLovelessOverride() {
    const int flags = LiveFitsFlags();
    return flags >= 0 && (flags & FitsLoveless);
}

bool UnlockAppearances() {
    const int flags = LiveFitsFlags();
    return flags >= 0 && (flags & (FitsUnlockModdedOutfits | FitsUnlockAppearances));
}

bool UnlockModdedOutfits() {
    const int flags = LiveFitsFlags();
    return flags >= 0 && (flags & FitsUnlockModdedOutfits);
}

FitsOptions LoadFitsPreferences(const wchar_t* path) {
    wchar_t sort[16]{};
    GetPrivateProfileStringW(L"OutfitMenu", L"Sort", L"Rarity", sort, ARRAYSIZE(sort), path);
    return {_wcsicmp(sort, L"Name") == 0,
            GetPrivateProfileIntW(L"OutfitMenu", L"FavoritesFirst", 1, path) != 0};
}

bool& FavoritesFirst() {
    static bool enabled = LoadFitsPreferences(modular_outfit::SettingsPath().c_str()).favoritesFirst != 0;
    return enabled;
}

int ReadFitsPreferences(FitsOptions* out) noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        if (!out || path.empty()) return 0;
        const auto values = LoadFitsPreferences(path.c_str());
        OutfitSortMode() = values.byName ? SortMode::Name : SortMode::Rarity;
        FavoritesFirst() = values.favoritesFirst != 0;
        *out = values;
        return 1;
    } catch (...) { return 0; }
}

int CommitFitsPreferences(FitsOptions before, FitsOptions next) noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        if (path.empty() || !ValidFitsOptions(before) || !ValidFitsOptions(next)) return 0;
        const auto flags = GetFileAttributesW(path.c_str());
        if (flags != INVALID_FILE_ATTRIBUTES &&
            (flags & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return 0;
        const auto disk = LoadFitsPreferences(path.c_str());
        if (disk.byName != before.byName || disk.favoritesFirst != before.favoritesFirst) return 0;
        const auto sort = [&](int name) {
            return WritePrivateProfileStringW(L"OutfitMenu", L"Sort", name ? L"Name" : L"Rarity", path.c_str());
        };
        const bool changeSort = before.byName != next.byName;
        if (changeSort && !sort(next.byName)) return 0;
        if (before.favoritesFirst != next.favoritesFirst &&
            !WritePrivateProfileStringW(L"OutfitMenu", L"FavoritesFirst",
                                        next.favoritesFirst ? L"1" : L"0", path.c_str())) {
            if (changeSort && !sort(before.byName)) Log("FITS sort rollback failed. Reopen Options.\r\n");
            return 0;
        }
        OutfitSortMode() = next.byName ? SortMode::Name : SortMode::Rarity;
        FavoritesFirst() = next.favoritesFirst != 0;
        Log("FITS menu preferences saved\r\n");
        return 1;
    } catch (...) { return 0; }
}

int SaveFitsSettings(FitsOptions before, FitsOptions next, int oldFlags, int flags) noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        constexpr int supported = FitsLoveless | FitsForcePortraits | FitsUnlockModdedOutfits | FitsUnlockAppearances;
        if ((flags & ~supported) || oldFlags < 0 || oldFlags != ReadFitsFlags()) return 0;
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES &&
            (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return 0;
        const auto write = [&](const FitsFlag& flag, int value) {
            return WritePrivateProfileStringW(L"OutfitMenu", flag.key, value & flag.bit ? L"1" : L"0", path.c_str());
        };
        const int changed = oldFlags ^ flags;
        int written = 0;
        for (const auto& flag : fitsFlags) {
            if (!(changed & flag.bit)) continue;
            if (!write(flag, flags)) break;
            written |= flag.bit;
        }
        if (written != changed || !CommitFitsPreferences(before, next)) {
            for (const auto& flag : fitsFlags) {
                if ((written & flag.bit) && !write(flag, oldFlags)) Log("FITS settings rollback failed.\r\n");
            }
            return 0;
        }
        LiveFitsFlags() = flags;
        return 1;
    } catch (...) { return 0; }
}
