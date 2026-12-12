#pragma once

#include <array>
#include <cstdint>

namespace stock_weapons {

struct Weapon {
    std::uint8_t player;
    const char* id; // Shared Item and Equipment row name.
    std::int32_t uniqueId;
    const wchar_t* name;
    const char* mesh;
    const char* actor;
    const char* ability;
    const wchar_t* label;
};

// Resident Item and Equipment rows for the seven permanent party members.
// Each Blueprint imports the mesh listed here on Steam 1.004 and 1.005.
// Use the FITS player index, including 6 for Cait Sith (asset prefix WE0007).
inline constexpr std::array<Weapon, 49> weapons{{
    // Cloud
    {0, "W_TSW_0001", 1001, L"Buster Sword",
     "/Game/Character/Weapon/WE0000_00_Cloud_BusterSword/Model/WE0000_00.WE0000_00",
     "WE0000_00_Cloud_BusterSword", "PC0000_AtkBurst02", L"$Item_W_TSW_0001"},
    {0, "W_TSW_0101", 1002, L"Sleek Saber",
     "/Game/Character/Weapon/WE0000_11_Cloud_END2Weapon1/Model/WE0000_11.WE0000_11",
     "WE0000_11_Cloud_END2Weapon1", "PC0000_AtkBurst08", L"$Item_W_TSW_0101"},
    {0, "W_TSW_0102", 1003, L"Rune Blade",
     "/Game/Character/Weapon/WE0000_12_Cloud_END2Weapon2/Model/WE0000_12.WE0000_12",
     "WE0000_12_Cloud_END2Weapon2", "PC0000_AtkBurst07", L"$Item_W_TSW_0102"},
    {0, "W_TSW_0103", 1004, L"Umbral Blade",
     "/Game/Character/Weapon/WE0000_13_Cloud_END2Weapon3/Model/WE0000_13.WE0000_13",
     "WE0000_13_Cloud_END2Weapon3", "PC0000_AtkBurst09", L"$Item_W_TSW_0103"},
    {0, "W_TSW_0104", 1005, L"Crystal Sword",
     "/Game/Character/Weapon/WE0000_14_Cloud_END2Weapon4/Model/WE0000_14.WE0000_14",
     "WE0000_14_Cloud_END2Weapon4", "PC0000_AtkBurst04", L"$Item_W_TSW_0104"},
    {0, "W_TSW_0105", 1006, L"Igneous Saber",
     "/Game/Character/Weapon/WE0000_15_Cloud_END2Weapon5/Model/WE0000_15.WE0000_15",
     "WE0000_15_Cloud_END2Weapon5", "PC0000_AtkBurst05", L"$Item_W_TSW_0105"},
    {0, "W_TSW_0106", 1007, L"Slipstream Saber",
     "/Game/Character/Weapon/WE0000_16_Cloud_END2Weapon6/Model/WE0000_16.WE0000_16",
     "WE0000_16_Cloud_END2Weapon6", "PC0000_AtkBurst06", L"$Item_W_TSW_0106"},

    // Barret
    {1, "W_GUN_0001", 1008, L"Gatling Gun",
     "/Game/Character/Weapon/WE0001_00_Barret_GatlingGun/Model/WE0001_00.WE0001_00",
     "WE0001_00_Barret_GatlingGun", "PC0001_AtkBurst02_ATB_1", L"$Item_W_GUN_0001"},
    {1, "W_GUN_0101", 1009, L"Hi-Caliber Rifle",
     "/Game/Character/Weapon/WE0001_11_Barret_END2Weapon1/Model/WE0001_11.WE0001_11",
     "WE0001_11_Barret_END2Weapon1", "PC0001_AtkBurst08", L"$Item_W_GUN_0101"},
    {1, "W_GUN_0102", 1010, L"Barrage Blaster",
     "/Game/Character/Weapon/WE0001_12_Barret_END2Weapon2/Model/WE0001_12.WE0001_12",
     "WE0001_12_Barret_END2Weapon2", "PC0001_AtkBurst03", L"$Item_W_GUN_0102"},
    {1, "W_GUN_0103", 1011, L"Vulcan Cannon",
     "/Game/Character/Weapon/WE0001_13_Barret_END2Weapon3/Model/WE0001_13.WE0001_13",
     "WE0001_13_Barret_END2Weapon3", "PC0001_AtkBurst07", L"$Item_W_GUN_0103"},
    {1, "W_GUN_0104", 1012, L"Fafnir Rifle",
     "/Game/Character/Weapon/WE0001_14_Barret_END2Weapon4/Model/WE0001_14.WE0001_14",
     "WE0001_14_Barret_END2Weapon4", "PC0001_AtkBurst06_ATB_1", L"$Item_W_GUN_0104"},
    {1, "W_GUN_0105", 1013, L"Calamitous Bazooka",
     "/Game/Character/Weapon/WE0001_15_Barret_END2Weapon5/Model/WE0001_15.WE0001_15",
     "WE0001_15_Barret_END2Weapon5", "PC0001_AtkBurst05", L"$Item_W_GUN_0105"},
    {1, "W_GUN_0106", 1014, L"Battle Cry",
     "/Game/Character/Weapon/WE0001_16_Barret_END2Weapon6/Model/WE0001_16.WE0001_16",
     "WE0001_16_Barret_END2Weapon6", "PC0001_AtkBurst09", L"$Item_W_GUN_0106"},

    // Tifa
    {2, "W_GLV_0001", 1015, L"Leather Gloves",
     "/Game/Character/Weapon/WE0002_00_Tifa_LeatherGlove/Model/WE0002_00.WE0002_00",
     "WE0002_00_Tifa_LeatherGlove", "PC0002_AtkBurst02", L"$Item_W_GLV_0001"},
    {2, "W_GLV_0101", 1016, L"Sylph Gloves",
     "/Game/Character/Weapon/WE0002_11_Tifa_END2Weapon1/Model/WE0002_11.WE0002_11",
     "WE0002_11_Tifa_END2Weapon1", "PC0002_AtkBurst08", L"$Item_W_GLV_0101"},
    {2, "W_GLV_0102", 1017, L"Kaiser Knuckles",
     "/Game/Character/Weapon/WE0002_12_Tifa_END2Weapon2/Model/WE0002_12.WE0002_12",
     "WE0002_12_Tifa_END2Weapon2", "PC0002_AtkBurst03", L"$Item_W_GLV_0102"},
    {2, "W_GLV_0103", 1018, L"Dragon Claws",
     "/Game/Character/Weapon/WE0002_13_Tifa_END2Weapon3/Model/WE0002_13.WE0002_13",
     "WE0002_13_Tifa_END2Weapon3", "PC0002_AtkBurst04", L"$Item_W_GLV_0103"},
    {2, "W_GLV_0104", 1019, L"Tiger Fangs",
     "/Game/Character/Weapon/WE0002_14_Tifa_END2Weapon4/Model/WE0002_14.WE0002_14",
     "WE0002_14_Tifa_END2Weapon4", "PC0002_AtkBurst05", L"$Item_W_GLV_0104"},
    {2, "W_GLV_0105", 1020, L"Crystal Gloves",
     "/Game/Character/Weapon/WE0002_15_Tifa_END2Weapon5/Model/WE0002_15.WE0002_15",
     "WE0002_15_Tifa_END2Weapon5", "PC0002_AtkBurst09_Buff_1", L"$Item_W_GLV_0105"},
    {2, "W_GLV_0106", 1021, L"J\u00e1rngreipr",
     "/Game/Character/Weapon/WE0002_16_Tifa_END2Weapon6/Model/WE0002_16.WE0002_16",
     "WE0002_16_Tifa_END2Weapon6", "PC0002_AtkBurst06", L"$Item_W_GLV_0106"},

    // Aerith
    {3, "W_ROD_0001", 1022, L"Guard Stick",
     "/Game/Character/Weapon/WE0003_00_Aerith_GuardRod/Model/WE0003_00.WE0003_00",
     "WE0003_00_Aerith_GuardRod", "PC0003_AtkBurst02", L"$Item_W_ROD_0001"},
    {3, "W_ROD_0101", 1023, L"Timeless Rod",
     "/Game/Character/Weapon/WE0003_11_Aerith_END2Weapon1/Model/WE0003_11.WE0003_11",
     "WE0003_11_Aerith_END2Weapon1", "PC0003_AtkBurst07", L"$Item_W_ROD_0101"},
    {3, "W_ROD_0102", 1024, L"Empress's Scepter",
     "/Game/Character/Weapon/WE0003_12_Aerith_END2Weapon2/Model/WE0003_12.WE0003_12",
     "WE0003_12_Aerith_END2Weapon2", "PC0003_AtkBurst08", L"$Item_W_ROD_0102"},
    {3, "W_ROD_0103", 1025, L"Wizard's Rod",
     "/Game/Character/Weapon/WE0003_13_Aerith_END2Weapon3/Model/WE0003_13.WE0003_13",
     "WE0003_13_Aerith_END2Weapon3", "PC0003_AtkBurst04", L"$Item_W_ROD_0103"},
    {3, "W_ROD_0104", 1026, L"Ceremonial Staff",
     "/Game/Character/Weapon/WE0003_14_Aerith_END2Weapon4/Model/WE0003_14.WE0003_14",
     "WE0003_14_Aerith_END2Weapon4", "PC0003_AtkBurst06", L"$Item_W_ROD_0104"},
    {3, "W_ROD_0105", 1027, L"Plumose Rod",
     "/Game/Character/Weapon/WE0003_15_Aerith_END2Weapon5/Model/WE0003_15.WE0003_15",
     "WE0003_15_Aerith_END2Weapon5", "PC0003_AtkBurst05", L"$Item_W_ROD_0105"},
    {3, "W_ROD_0106", 1028, L"Gambanteinn",
     "/Game/Character/Weapon/WE0003_16_Aerith_END2Weapon6/Model/WE0003_16.WE0003_16",
     "WE0003_16_Aerith_END2Weapon6", "PC0003_AtkBurst09", L"$Item_W_ROD_0106"},

    // Red XIII
    {4, "W_CLR_0001", 1029, L"Mythril Collar",
     "/Game/Character/Weapon/WE0004_00_RedXIII_MythrilColor/Model/WE0004_00.WE0004_00",
     "WE0004_00_RedXIII_MythrilColor", "PC0004_AtkBurst02", L"$Item_W_CLR_0001"},
    {4, "W_CLR_0101", 1030, L"Renegade's Collar",
     "/Game/Character/Weapon/WE0004_11_RedXIII_END2Weapon1/Model/WE0004_11.WE0004_11",
     "WE0004_11_RedXIII_END2Weapon1", "PC0004_AtkBurst04", L"$Item_W_CLR_0101"},
    {4, "W_CLR_0102", 1031, L"Silver Collar",
     "/Game/Character/Weapon/WE0004_12_RedXIII_END2Weapon2/Model/WE0004_12.WE0004_12",
     "WE0004_12_RedXIII_END2Weapon2", "PC0004_AtkBurst05", L"$Item_W_CLR_0102"},
    {4, "W_CLR_0103", 1032, L"Amethyst Collar",
     "/Game/Character/Weapon/WE0004_13_RedXIII_END2Weapon3/Model/WE0004_13.WE0004_13",
     "WE0004_13_RedXIII_END2Weapon3", "PC0004_AtkBurst06", L"$Item_W_CLR_0103"},
    {4, "W_CLR_0104", 1033, L"Golden Collar",
     "/Game/Character/Weapon/WE0004_14_RedXIII_END2Weapon4/Model/WE0004_14.WE0004_14",
     "WE0004_14_RedXIII_END2Weapon4", "PC0004_AtkBurst07", L"$Item_W_CLR_0104"},
    {4, "W_CLR_0105", 1034, L"Mystic Collar",
     "/Game/Character/Weapon/WE0004_15_RedXIII_END2Weapon5/Model/WE0004_15.WE0004_15",
     "WE0004_15_RedXIII_END2Weapon5", "PC0004_AtkBurst08", L"$Item_W_CLR_0105"},
    {4, "W_CLR_0106", 1035, L"Br\u00edsingamen",
     "/Game/Character/Weapon/WE0004_16_RedXIII_END2Weapon6/Model/WE0004_16.WE0004_16",
     "WE0004_16_RedXIII_END2Weapon6", "PC0004_AtkBurst09", L"$Item_W_CLR_0106"},

    // Yuffie
    {5, "W_SHR_0001", 1036, L"4-Point Shuriken",
     "/Game/Character/Weapon/WE0005_00_Yuffie_Shuriken/Model/WE0005_00.WE0005_00",
     "WE0005_00_Yuffie_Shuriken", "PC0005_AtkBurst02_Multi_1", L"$Item_W_SHR_0001"},
    {5, "W_SHR_0101", 1037, L"Savage Dagger",
     "/Game/Character/Weapon/WE0005_11_Yuffie_END2Weapon1/Model/WE0005_11.WE0005_11",
     "WE0005_11_Yuffie_END2Weapon1", "PC0005_AtkBurst07", L"$Item_W_SHR_0101"},
    {5, "W_SHR_0102", 1038, L"Twin Viper",
     "/Game/Character/Weapon/WE0005_12_Yuffie_END2Weapon2/Model/WE0005_12.WE0005_12",
     "WE0005_12_Yuffie_END2Weapon2", "PC0005_AtkBurst05", L"$Item_W_SHR_0102"},
    {5, "W_SHR_0103", 1039, L"Bird of Prey",
     "/Game/Character/Weapon/WE0005_13_Yuffie_END2Weapon3/Model/WE0005_13.WE0005_13",
     "WE0005_13_Yuffie_END2Weapon3", "PC0005_AtkBurst08", L"$Item_W_SHR_0103"},
    {5, "W_SHR_0104", 1040, L"Crescent Sickle",
     "/Game/Character/Weapon/WE0005_14_Yuffie_END2Weapon4/Model/WE0005_14.WE0005_14",
     "WE0005_14_Yuffie_END2Weapon4", "PC0005_AtkBurst06", L"$Item_W_SHR_0104"},
    {5, "W_SHR_0105", 1041, L"Crystalline Cross",
     "/Game/Character/Weapon/WE0005_15_Yuffie_END2Weapon5/Model/WE0005_15.WE0005_15",
     "WE0005_15_Yuffie_END2Weapon5", "PC0005_AtkBurst03_UsedATB_1", L"$Item_W_SHR_0105"},
    {5, "W_SHR_0106", 1042, L"Fuma Shuriken",
     "/Game/Character/Weapon/WE0005_16_Yuffie_END2Weapon6/Model/WE0005_16.WE0005_16",
     "WE0005_16_Yuffie_END2Weapon6", "PC0005_AtkBurst09_UsedATB_1", L"$Item_W_SHR_0106"},

    // Cait Sith
    {6, "W_MGP_0001", 1043, L"Yellow Megaphone",
     "/Game/Character/Weapon/WE0007_00_CaitSith_Megaphone/Model/WE0007_00.WE0007_00",
     "WE0007_00_CaitSith_Megaphone", "PC0007_AtkBurst02", L"$Item_W_MGP_0001"},
    {6, "W_MGP_0101", 1044, L"Iron Megaphone",
     "/Game/Character/Weapon/WE0007_11_CaitSith_END2Weapon1/Model/WE0007_11.WE0007_11",
     "WE0007_11_CaitSith_END2Weapon1", "PC0007_AtkBurst03", L"$Item_W_MGP_0101"},
    {6, "W_MGP_0102", 1045, L"Red Megaphone",
     "/Game/Character/Weapon/WE0007_12_CaitSith_END2Weapon2/Model/WE0007_12.WE0007_12",
     "WE0007_12_CaitSith_END2Weapon2", "PC0007_AtkBurst08_0", L"$Item_W_MGP_0102"},
    {6, "W_MGP_0103", 1046, L"Resounding Megaphone",
     "/Game/Character/Weapon/WE0007_13_CaitSith_END2Weapon3/Model/WE0007_13.WE0007_13",
     "WE0007_13_CaitSith_END2Weapon3", "PC0007_AtkBurst04_0", L"$Item_W_MGP_0103"},
    {6, "W_MGP_0104", 1047, L"Crystal Megaphone",
     "/Game/Character/Weapon/WE0007_14_CaitSith_END2Weapon4/Model/WE0007_14.WE0007_14",
     "WE0007_14_CaitSith_END2Weapon4", "PC0007_AtkBurst06_0", L"$Item_W_MGP_0104"},
    {6, "W_MGP_0105", 1048, L"Golden Megaphone",
     "/Game/Character/Weapon/WE0007_15_CaitSith_END2Weapon5/Model/WE0007_15.WE0007_15",
     "WE0007_15_CaitSith_END2Weapon5", "PC0007_AtkBurst09_0", L"$Item_W_MGP_0105"},
    {6, "W_MGP_0106", 1049, L"Gjallarhorn",
     "/Game/Character/Weapon/WE0007_16_CaitSith_END2Weapon6/Model/WE0007_16.WE0007_16",
     "WE0007_16_CaitSith_END2Weapon6", "PC0007_AtkBurst07", L"$Item_W_MGP_0106"},
}};

} // namespace stock_weapons
