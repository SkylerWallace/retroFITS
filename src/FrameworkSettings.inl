// The paired module owns both the menu description and its INI transaction.
// Registration stores only pointers to static data. No INI work during attach.
namespace fitsSettings {
enum Preference : unsigned { Sort, Favorites, Loveless, Portraits, Unlock, Count };

int Read(int* values, uint32_t count) noexcept {
    FitsOptions options{};
    const int flags = ReadFitsFlags();
    if (!values || count != Count || flags < 0 || !ReadFitsPreferences(&options)) return 0;
    values[Sort] = options.sort;
    values[Favorites] = options.favoritesFirst;
    values[Loveless] = !!(flags & FitsLoveless);
    values[Portraits] = !!(flags & FitsForcePortraits);
    values[Unlock] = (flags & FitsUnlockModdedOutfits) ? 2 : (flags & FitsUnlockAppearances) ? 1 : 0;
    return 1;
}

int Flags(const int* values) {
    return (values[Loveless] ? FitsLoveless : 0) |
           (values[Portraits] ? FitsForcePortraits : 0) |
           (values[Unlock] == 2 ? FitsUnlockModdedOutfits : values[Unlock] == 1 ? FitsUnlockAppearances : 0);
}

int Save(const int* before, const int* after, uint32_t count) noexcept {
    if (!before || !after || count != Count) return 0;
    for (unsigned i = 0; i < Count; ++i) {
        const unsigned maxValue = i == Sort || i == Unlock ? 2u : 1u;
        if (unsigned(before[i]) > maxValue || unsigned(after[i]) > maxValue) return 0;
    }
    return SaveFitsSettings({before[Sort], before[Favorites]}, {after[Sort], after[Favorites]},
                            Flags(before), Flags(after));
}

int Clear(int choice, const wchar_t*, wchar_t*, uint32_t) noexcept {
    if (ScreenshotAction(0)) return 1;
    if (choice <= 0) return 0;
    return ScreenshotAction(choice) ? 1 : -1;
}

int Location(int choice, const wchar_t* folder, wchar_t* help, uint32_t capacity) noexcept {
    wchar_t path[144]{};
    const int pending = CacheLocation(choice, folder, path, 144);
    if (pending >= 0 && help && capacity)
        _snwprintf_s(help, capacity, _TRUNCATE, L"%ls%ls. Choose a local folder or restore the game folder.",
                     pending ? L"Next launch: " : L"Current: ", path);
    return pending;
}

int Open(int choice, const wchar_t*, wchar_t*, uint32_t) noexcept {
    return choice <= 0 || OpenCacheFolder(choice) ? 0 : -1;
}

constexpr const wchar_t* unlockModes[] = {L"Off", L"Appearance Only", L"Appearance & Stats"};
constexpr const wchar_t* toggle[] = {L"Off", L"On"};
constexpr const wchar_t* clear[] = {L"Cancel", L"On Restart", L"Recapture Now"};
constexpr const wchar_t* location[] = {L"Keep Current", L"Browse and Move Files", L"Browse and Leave Files",
                                      L"Default and Move Files", L"Default and Leave Files"};
constexpr const wchar_t* open[] = {L"Choose Folder", L"Converted Outfits", L"Generated Screenshots"};
constexpr RF_PageField fields[] = {
    {L"sort", L"Outfit Sort", L"Name sorts outfits and variants alphabetically. Dresscode keeps variants in their original slot order.",
     RF_PAGE_DROPDOWN, outfit_effects::sortNames, ARRAYSIZE(outfit_effects::sortNames), 0},
    {L"favoritesFirst", L"Favorites First", L"Show favorites before other outfits. Turning this off keeps your favorites.",
     RF_PAGE_TOGGLE, toggle, 2, 1},
    {L"loveless", L"Loveless Outfits Override", L"Keep selected outfits when characters enter the LOVELESS play.",
     RF_PAGE_TOGGLE, toggle, 2, 0},
    {L"forcePortraits", L"Force In-Game Portraits", L"Use in-game screenshots instead of Dresscode portraits.",
     RF_PAGE_TOGGLE | RF_PAGE_RESTART, toggle, 2, 0},
    {L"unlockModdedOutfits", L"Unlock All Modded Outfits",
     L"Appearance Only unlocks looks. Appearance & Stats also bypasses chest, shop, and quest requirements for equipment.",
     RF_PAGE_DROPDOWN | RF_PAGE_CONFIRM_NONDEFAULT, unlockModes, 3, 0},
    {L"clear", L"Clear In-Game Screenshot Cache",
     L"Rebuild generated portraits. Old files are removed on restart. Included artwork is kept.",
     RF_PAGE_DROPDOWN | RF_PAGE_RESTART | RF_PAGE_TITLE_LAST, clear, 3, 0, Clear, 0, 1u << 2},
    {L"location", L"Override Cache Location", L"Cache location unavailable",
     RF_PAGE_DROPDOWN | RF_PAGE_RESTART, location, 5, 0, Location, (1u << 1) | (1u << 2), 0},
    {L"openCache", L"Open Cache Folder", L"Open an active cache in File Explorer. Use Properties to check its size.",
     RF_PAGE_DROPDOWN, open, 3, 0, Open, 0, 0}
};
constexpr RF_SettingsPage page{
    sizeof(RF_SettingsPage), RF_SETTINGS_PAGE_V1, L"retrofits", L"retroFITS",
    L"Outfit and weapon appearances. Manage individual outfit packs from Mods. Choose a look in Materia & Equipment.",
    L"Skyler", L"" RETROFITS_VERSION, L"outfits", fields, Count, ARRAYSIZE(fields), Read, Save
};
}
