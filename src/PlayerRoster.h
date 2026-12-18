#pragma once

#include <cstdint>
#include <string_view>

namespace player_roster {

// Indexed by Rebirth's EPlayerType, which differs from the PC model numbers.
inline constexpr std::uint8_t tifa = 2, caitSith = 6, zack = 7, sephiroth = 8;
// Guest weapons support appearance changes but have no regular inventory slots.
inline constexpr int weaponEquipmentCount = 7;
inline constexpr int outfitCount = 9;
inline constexpr int weaponAppearanceCount = outfitCount;

struct Character {
    const wchar_t* profile;
    std::string_view dresscode;
    const char* menu;
    std::wstring_view model;
};

inline constexpr Character characters[] = {
    {L"cloud",     "CLOUD",     "Cloud",     L"pc0000"},
    {L"barret",    "BARRET",    "Barret",    L"pc0001"},
    {L"tifa",      "TIFA",      "Tifa",      L"pc0002"},
    {L"aerith",    "AERITH",    "Aerith",    L"pc0003"},
    {L"redXIII",   "REDXIII",   "RedXIII",   L"pc0004"},
    {L"yuffie",    "YUFFIE",    "Yuffie",    L"pc0005"},
    {L"caitSith",  "CAITSITH",  "CaitSith",  L"pc0007"},
    {L"zack",      "ZACK",      "Zack",      L"pc0009"},
    {L"sephiroth", "SEPHIROTH", "Sephiroth", L"pc0010"},
    // Portrait capture only.
    {L"vincent", {}, nullptr, {}},
    {L"cid",     {}, nullptr, {}},
};

constexpr bool IsGuest(std::uint8_t player) {
    return player == zack || player == sephiroth;
}

} // namespace player_roster
