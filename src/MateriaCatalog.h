#pragma once

#include <cstdint>

namespace materia_catalog {

struct Entry {
    const wchar_t* id;
    const wchar_t* name;
    const wchar_t* description;
    std::uint8_t type;
    std::uint8_t maxLevel;
    const wchar_t* searchName; // English item names from docs/PlayerMateriaEffects.csv
};

// Rebirth 1.005 Resident/Materia and Resident/Item row join.
// Store localization keys so the stock text widget uses the player's language.
inline constexpr Entry entries[] = {
    {L"M_MAG_001", L"$Item_M_MAG_001", L"$Item_M_MAG_001_help", 0, 4, L"Healing"},
    {L"M_MAG_002", L"$Item_M_MAG_002", L"$Item_M_MAG_002_help", 0, 3, L"Cleansing"},
    {L"M_MAG_003", L"$Item_M_MAG_003", L"$Item_M_MAG_003_help", 0, 2, L"Revival"},
    {L"M_MAG_004", L"$Item_M_MAG_004", L"$Item_M_MAG_004_help", 0, 3, L"Fire"},
    {L"M_MAG_005", L"$Item_M_MAG_005", L"$Item_M_MAG_005_help", 0, 3, L"Ice"},
    {L"M_MAG_006", L"$Item_M_MAG_006", L"$Item_M_MAG_006_help", 0, 3, L"Lightning"},
    {L"M_MAG_007", L"$Item_M_MAG_007", L"$Item_M_MAG_007_help", 0, 3, L"Wind"},
    {L"M_MAG_008", L"$Item_M_MAG_008", L"$Item_M_MAG_008_help", 0, 3, L"Poison"},
    {L"M_MAG_009", L"$Item_M_MAG_009", L"$Item_M_MAG_009_help", 0, 3, L"Binding"},
    {L"M_MAG_010", L"$Item_M_MAG_010", L"$Item_M_MAG_010_help", 0, 3, L"Time"},
    {L"M_MAG_011", L"$Item_M_MAG_011", L"$Item_M_MAG_011_help", 0, 3, L"Barrier"},
    {L"M_MAG_012", L"$Item_M_MAG_012", L"$Item_M_MAG_012_help", 0, 2, L"Subversion"},
    {L"M_MAG_101", L"$Item_M_MAG_101", L"$Item_M_MAG_101_help", 0, 3, L"Petrify"},
    {L"M_MAG_102", L"$Item_M_MAG_102", L"$Item_M_MAG_102_help", 0, 3, L"Gravity"},
    {L"M_MAG_103", L"$Item_M_MAG_103", L"$Item_M_MAG_103_help", 0, 2, L"Comet"},
    {L"M_MAG_104", L"$Item_M_MAG_104", L"$Item_M_MAG_104_help", 0, 2, L"Empowerment"},
    {L"M_MAG_105", L"$Item_M_MAG_105", L"$Item_M_MAG_105_help", 0, 2, L"Fortification"},
    {L"M_MAG_106", L"$Item_M_MAG_106", L"$Item_M_MAG_106_help", 0, 2, L"Disempowerment"},
    {L"M_MAG_107", L"$Item_M_MAG_107", L"$Item_M_MAG_107_help", 0, 2, L"Enervation"},
    {L"M_MAG_108", L"$Item_M_MAG_108", L"$Item_M_MAG_108_help", 0, 3, L"Fire and Ice"},
    {L"M_MAG_109", L"$Item_M_MAG_109", L"$Item_M_MAG_109_help", 0, 3, L"Lightning and Wind"},
    {L"M_MAG_110", L"$Item_M_MAG_110", L"$Item_M_MAG_110_help", 0, 3, L"Poison and Petrify"},
    {L"M_MAG_111", L"$Item_M_MAG_111", L"$Item_M_MAG_111_help", 0, 1, L"Reraise"},
    {L"M_SUP_001", L"$Item_M_SUP_001", L"$Item_M_SUP_001_help", 1, 3, L"Magnify"},
    {L"M_SUP_002", L"$Item_M_SUP_002", L"$Item_M_SUP_002_help", 1, 3, L"Elemental"},
    {L"M_SUP_003", L"$Item_M_SUP_003", L"$Item_M_SUP_003_help", 1, 3, L"Warding"},
    {L"M_SUP_004", L"$Item_M_SUP_004", L"$Item_M_SUP_004_help", 1, 3, L"HP Absorption"},
    {L"M_SUP_005", L"$Item_M_SUP_005", L"$Item_M_SUP_005_help", 1, 3, L"MP Absorption"},
    {L"M_SUP_006", L"$Item_M_SUP_006", L"$Item_M_SUP_006_help", 1, 1, L"Synergy"},
    {L"M_SUP_007", L"$Item_M_SUP_007", L"$Item_M_SUP_007_help", 1, 1, L"AP Up"},
    {L"M_SUP_101", L"$Item_M_SUP_101", L"$Item_M_SUP_101_help", 1, 5, L"Magic Focus"},
    {L"M_SUP_102", L"$Item_M_SUP_102", L"$Item_M_SUP_102_help", 1, 3, L"Magic Efficiency"},
    {L"M_SUP_103", L"$Item_M_SUP_103", L"$Item_M_SUP_103_help", 1, 5, L"Swiftcast"},
    {L"M_SUP_104", L"$Item_M_SUP_104", L"$Item_M_SUP_104_help", 1, 2, L"Auto-Cast"},
    {L"M_SUP_105", L"$Item_M_SUP_105", L"$Item_M_SUP_105_help", 1, 1, L"Level Boost"},
    {L"M_COM_001", L"$Item_M_COM_001", L"$Item_M_COM_001_help", 2, 2, L"Steal"},
    {L"M_COM_002", L"$Item_M_COM_002", L"$Item_M_COM_002_help", 2, 2, L"Assess"},
    {L"M_COM_003", L"$Item_M_COM_003", L"$Item_M_COM_003_help", 2, 5, L"Enemy Skill"},
    {L"M_COM_004", L"$Item_M_COM_004", L"$Item_M_COM_004_help", 2, 5, L"Chakra"},
    {L"M_COM_005", L"$Item_M_COM_005", L"$Item_M_COM_005_help", 2, 5, L"Prayer"},
    {L"M_COM_006", L"$Item_M_COM_006", L"$Item_M_COM_006_help", 2, 5, L"ATB Boost"},
    {L"M_COM_101", L"$Item_M_COM_101", L"$Item_M_COM_101_help", 2, 1, L"Morph"},
    {L"M_COM_102", L"$Item_M_COM_102", L"$Item_M_COM_102_help", 2, 1, L"Spare Change"},
    {L"M_COM_103", L"$Item_M_COM_103", L"$Item_M_COM_103_help", 2, 3, L"Item Economizer"},
    {L"M_COM_104", L"$Item_M_COM_104", L"$Item_M_COM_104_help", 2, 1, L"Limit Siphon"},
    {L"M_COM_105", L"$Item_M_COM_105", L"$Item_M_COM_105_help", 2, 1, L"Jump"},
    {L"M_COM_106", L"$Item_M_COM_106", L"$Item_M_COM_106_help", 2, 5, L"Darkside"},
    {L"M_COM_107", L"$Item_M_COM_107", L"$Item_M_COM_107_help", 2, 3, L"Gambler"},
    {L"M_IND_001", L"$Item_M_IND_001", L"$Item_M_IND_001_help", 3, 5, L"HP Up"},
    {L"M_IND_002", L"$Item_M_IND_002", L"$Item_M_IND_002_help", 3, 5, L"MP Up"},
    {L"M_IND_003", L"$Item_M_IND_003", L"$Item_M_IND_003_help", 3, 5, L"Magic Up"},
    {L"M_IND_004", L"$Item_M_IND_004", L"$Item_M_IND_004_help", 3, 5, L"Luck Up"},
    {L"M_IND_005", L"$Item_M_IND_005", L"$Item_M_IND_005_help", 3, 1, L"Gil Up"},
    {L"M_IND_006", L"$Item_M_IND_006", L"$Item_M_IND_006_help", 3, 1, L"EXP Up"},
    {L"M_IND_007", L"$Item_M_IND_007", L"$Item_M_IND_007_help", 3, 3, L"Item Master"},
    {L"M_IND_008", L"$Item_M_IND_008", L"$Item_M_IND_008_help", 3, 3, L"ATB Stagger"},
    {L"M_IND_009", L"$Item_M_IND_009", L"$Item_M_IND_009_help", 3, 3, L"First Strike"},
    {L"M_IND_010", L"$Item_M_IND_010", L"$Item_M_IND_010_help", 3, 3, L"Steadfast Block"},
    {L"M_IND_011", L"$Item_M_IND_011", L"$Item_M_IND_011_help", 3, 3, L"Skill Master"},
    {L"M_IND_014", L"$Item_M_IND_014", L"$Item_M_IND_014_help", 3, 3, L"ATB Assist"},
    {L"M_IND_016", L"$Item_M_IND_016", L"$Item_M_IND_016_help", 3, 3, L"Provoke"},
    {L"M_IND_101", L"$Item_M_IND_101", L"$Item_M_IND_101_help", 3, 1, L""},
    {L"M_IND_102", L"$Item_M_IND_102", L"$Item_M_IND_102_help", 3, 1, L""},
    {L"M_IND_103", L"$Item_M_IND_103", L"$Item_M_IND_103_help", 3, 1, L""},
    {L"M_IND_104", L"$Item_M_IND_104", L"$Item_M_IND_104_help", 3, 1, L"Limit Support"},
    {L"M_IND_105", L"$Item_M_IND_105", L"$Item_M_IND_105_help", 3, 5, L"Speed Up"},
    {L"M_IND_106", L"$Item_M_IND_106", L"$Item_M_IND_106_help", 3, 5, L"Strength Up"},
    {L"M_IND_107", L"$Item_M_IND_107", L"$Item_M_IND_107_help", 3, 5, L"Spirit Up"},
    {L"M_IND_108", L"$Item_M_IND_108", L"$Item_M_IND_108_help", 3, 5, L"Vitality Up"},
    {L"M_IND_109", L"$Item_M_IND_109", L"$Item_M_IND_109_help", 3, 1, L"Auto-Unique Ability"},
    {L"M_IND_110", L"$Item_M_IND_110", L"$Item_M_IND_110_help", 3, 2, L"Auto-Weapon Ability"},
    {L"M_IND_111", L"$Item_M_IND_111", L"$Item_M_IND_111_help", 3, 3, L"Precision Defense Focus"},
    {L"M_IND_112", L"$Item_M_IND_112", L"$Item_M_IND_112_help", 3, 1, L"Synergy Support"},
    {L"M_SUM_001", L"$Item_M_SUM_001", L"$Item_M_SUM_001_help", 4, 1, L"Chocobo & Moogle"},
    {L"M_SUM_002", L"$Item_M_SUM_002", L"$Item_M_SUM_002_help", 4, 1, L"Shiva"},
    {L"M_SUM_003", L"$Item_M_SUM_003", L"$Item_M_SUM_003_help", 4, 1, L"Ifrit"},
    {L"M_SUM_004", L"$Item_M_SUM_004", L"$Item_M_SUM_004_help", 4, 1, L"Leviathan"},
    {L"M_SUM_010", L"$Item_M_SUM_010", L"$Item_M_SUM_010_help", 4, 1, L"Ramuh"},
    {L"M_SUM_101", L"$Item_M_SUM_101", L"$Item_M_SUM_101_help", 4, 4, L"Titan"},
    {L"M_SUM_102", L"$Item_M_SUM_102", L"$Item_M_SUM_102_help", 4, 4, L"Phoenix"},
    {L"M_SUM_103", L"$Item_M_SUM_103", L"$Item_M_SUM_103_help", 4, 4, L"Alexander"},
    {L"M_SUM_104", L"$Item_M_SUM_104", L"$Item_M_SUM_104_help", 4, 4, L"Kujata"},
    {L"M_SUM_105", L"$Item_M_SUM_105", L"$Item_M_SUM_105_help", 4, 4, L"Bahamut Arisen"},
    {L"M_SUM_106", L"$Item_M_SUM_106", L"$Item_M_SUM_106_help", 4, 4, L"Odin"},
    {L"M_SUM_107", L"$Item_M_SUM_107", L"$Item_M_SUM_107_help", 4, 1, L"Gilgamesh"},
    {L"M_SUM_108", L"$Item_M_SUM_108", L"$Item_M_SUM_108_help", 4, 1, L"Posh Chocobo"},
    {L"M_SUM_109", L"$Item_M_SUM_109", L"$Item_M_SUM_109_help", 4, 1, L"Magic Pot"},
    {L"M_SUM_110", L"$Item_M_SUM_110", L"$Item_M_SUM_110_help", 4, 1, L"Moogle Trio"},
};

} // namespace materia_catalog
