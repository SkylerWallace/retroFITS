// The paired MCM and FITS shortcut share the existing per-installation INI.
int ReadFitsFlags() noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        if (path.empty()) return -1;
        return (GetPrivateProfileIntW(L"OutfitMenu", L"LovelessOverride", 0, path.c_str()) ? 1 : 0) |
               (GetPrivateProfileIntW(L"OutfitMenu", L"ForcePortraits", 0, path.c_str()) ? 2 : 0);
    } catch (...) { return -1; }
}

bool& KeepLovelessOverride() {
    static bool enabled = [] {
        const auto flags = ReadFitsFlags();
        return flags >= 0 && (flags & 1);
    }();
    return enabled;
}

RF_FitsOptions LoadFitsPreferences(const wchar_t* path) {
    wchar_t sort[16]{};
    GetPrivateProfileStringW(L"OutfitMenu", L"Sort", L"Rarity", sort, ARRAYSIZE(sort), path);
    return {_wcsicmp(sort, L"Name") == 0,
            GetPrivateProfileIntW(L"OutfitMenu", L"FavoritesFirst", 1, path) != 0};
}

bool& FavoritesFirst() {
    static bool enabled = LoadFitsPreferences(modular_outfit::SettingsPath().c_str()).favoritesFirst != 0;
    return enabled;
}

int ReadFitsPreferences(RF_FitsOptions* out) noexcept {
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

int CommitFitsPreferences(RF_FitsOptions before, RF_FitsOptions next) noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        if (path.empty() || !RF_ValidFitsOptions(before) || !RF_ValidFitsOptions(next)) return 0;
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

int SaveFitsSettings(RF_FitsOptions before, RF_FitsOptions next, int oldFlags, int flags) noexcept {
    try {
        const auto path = modular_outfit::SettingsPath();
        if (unsigned(flags) > 3 || oldFlags != ReadFitsFlags() || oldFlags < 0) return 0;
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES &&
            (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return 0;
        const auto write = [&](int bit, int value) {
            return !((oldFlags ^ flags) & bit) || WritePrivateProfileStringW(L"OutfitMenu",
                bit == 1 ? L"LovelessOverride" : L"ForcePortraits", value & bit ? L"1" : L"0", path.c_str());
        };
        if (!write(1, flags)) return 0;
        const bool portraitsSaved = write(2, flags);
        if (!portraitsSaved || !CommitFitsPreferences(before, next)) {
            if (!write(1, oldFlags) || (portraitsSaved && !write(2, oldFlags)))
                Log("FITS settings rollback failed.\r\n");
            return 0;
        }
        KeepLovelessOverride() = (flags & 1) != 0;
        return 1;
    } catch (...) { return 0; }
}
