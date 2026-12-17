# Rebirth acquisition ID catalog

Stock PC build 1.005. IDs retain their original spelling and case. This catalog was extracted from the installed game’s IoStore packages. It covers the native treasure, shop, and side quest registries, including records shipped for testing.

| Registry | Records |
| --- | ---: |
| Field treasure placements | 387 across 32 location tables |
| Chest placements identified by their treasure spec | 342 |
| Resident treasure state entries | 396 |
| Shop IDs | 116 |
| Side quest IDs | 38 |

## Chests and other treasure placements

For a chest source, copy the Placement ID from the row, for example `obl1230_Treasure_1`. Reward IDs are listed in native order. The Rewards column uses the game’s English item names and shows conditional gil fallbacks for weapon chests.

The Type column distinguishes chest placements from pickups and other interactables based on the native treasure spec. The spec and resident save-state index are implementation details.

Location references came from IGN’s *Final Fantasy 7 Rebirth Guide*. The guide indexes are [Chest and Materia Locations](https://www.ign.com/wikis/final-fantasy-7-rebirth/Chest_and_Materia_Locations) and [All Cache Locations](https://www.ign.com/wikis/final-fantasy-7-rebirth/All_Cache_Locations).

The guides provided 158 matched locations. Unmatched rows may have guide coverage that has yet to be verified against the native placement ID.

The Cave of the Gi and Nibelheim guide entries list Mega-Potion where the candidate placements in PC 1.005 (`tr2550_013` and `obl2610_Treasure_After_1`) resolve to Mist Mega-Potion. Those entries are left blank pending confirmation.

### 0001-WORLD

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl0001_Treasure_Pirate_010` | Chest | `rwrWM_PirateTreasure_Dummy` | Potion |  |

### 0200-MIDLM

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr0200_001` | Chest | `rwrWM_Sea_003` | Pirate’s Relic γ | Meridian Ocean › Pirate King’s Grotto γ · Defeat Hueyacoatl at the back of the grotto |
| `tr0200_002` | Chest | `rwrWM_Sea_004` | Pirate’s Relic δ | Meridian Ocean › Pirate King’s Grotto δ · Defeat Sea Dragon at the back of the grotto |

### 0300-MIDLS

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr0300_001` | Chest | `rwrWM_Sea_001` | Pirate’s Relic α | Meridian Ocean › Gongaga › Pirate King’s Grotto α · Defeat Ogre Raider at the back of the grotto |
| `tr0300_002` | Chest | `rwrWM_Sea_002` | Pirate’s Relic β | Meridian Ocean › Junon Region › Pirate King’s Grotto β · Defeat Brineborn Demon at the back of the grotto |

### 1100-MIDGA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr1100_Quest03_1` | Other | `rwr1100_KeyItem_scrap1` | Rusted Sheet Metal |  |
| `tr1100_Quest03_2` | Other | `rwr1100_KeyItem_scrap2` | Rusted Sheet Metal, Corroded Nail |  |
| `tr1100_Quest03_3` | Other | `rwr1100_KeyItem_scrap3` | 2× Corroded Nail |  |
| `tr1100_Quest03_4` | Other | `rwr1100_KeyItem_scrap4` | Rusted Sheet Metal, 2× Corroded Nail |  |

### 1110-KALMT

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl1110_Treasure_1` | Chest | `rwr1110_treasure001_00` | Ether | Kalm › Village Overlook › Inn › 2F · Under the window in the inn’s south room |
| `obl1110_Treasure_2` | Chest | `rwr1110_treasure001_20` | 2× Antidote | Kalm › Village Overlook › Clock Tower Plaza › The Rusty Arrow · Up the stairs behind the bar |
| `obl1110_Treasure_3` | Chest | `rwr1110_treasure001_30` | Headband | Kalm › Village Center › Bailey Bazaar · By the boxes at the south end of the canal |
| `obl1110_Treasure_4` | Chest | `rwr1110_treasure001_10` | 3× sprigs of Laurel | Kalm › Air-Raid Shelter › Evacuation Passage · Just beyond the squeeze-through in the evacuation tunnel |

### 1200-GRASA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr1200_001` | Chest | `rwrWM_Gras01` | Beastman Armband |  |
| `tr1200_005` | Chest | `rwrWM_Gras05` | Sleek Saber or 1,500 gil if already owned | Grasslands › Abandoned Dock · North side of the main dock building |
| `tr1200_006` | Chest | `rwrWM_Gras06` | Hi-Caliber Rifle or 1,500 gil if already owned | Grasslands marshes · On a small peninsula east of the brick viaduct in the marshes |
| `tr1200_010` | Chest | `rwrWM_Gras010` | Mixed Potion |  |
| `tr1200_011` | Chest | `rwrWM_Gras011` | 3× Potion |  |
| `tr1200_012` | Chest | `rwrWM_Gras012` | Hi-Potion |  |
| `tr1200_013` | Chest | `rwrWM_Gras013` | Ether |  |
| `tr1200_014` | Chest | `rwrWM_Gras014` | Mist Potion |  |
| `tr1200_015` | Chest | `rwrWM_Gras015` | Hi-Potion |  |
| `tr1200_016` | Chest | `rwrWM_Gras016` | 5× Lea Titanium |  |
| `tr1200_017` | Chest | `rwrWM_Gras017` | 3× Grenade |  |
| `tr1200_018` | Chest | `rwrWM_Gras018` | Ether |  |
| `tr1200_019` | Chest | `rwrWM_Gras019` | 1,000 gil |  |
| `tr1200_020` | Chest | `rwrWM_Gras020` | Hi-Potion |  |
| `tr1200_022` | Chest | `rwrWM_Gras022` | Ruby |  |
| `tr1200_023` | Chest | `rwrWM_Gras023` | Hi-Ether |  |
| `tr1200_024` | Chest | `rwrWM_Gras024` | 3× Potion |  |
| `tr1200_025` | Chest | `rwrWM_Gras025` | Emerald |  |
| `tr1200_026` | Chest | `rwrWM_Gras026` | 3× Phoenix Down |  |
| `tr1200_027` | Other | `rwrWM_Gras027` | Precision Defense Focus Materia |  |
| `tr1200_028` | Other | `rwrWM_Gras028` | Item Master Materia |  |
| `tr1200_991` | Chest | `rwrCraft_Gras001_00` | Transmuter Chip: Armor Upgrades 1 |  |
| `tr1200_992` | Chest | `rwrCraft_Gras001_01` | Transmuter Chip: Windmill Gear |  |
| `tr1200_993` | Chest | `rwrCraft_Gras001_02` | Transmuter Chip: Cushion |  |
| `tr1200_001_Qst05` | Other | `rwrQuest_Gras05_2` | Cleansing Materia |  |

### 1210-CHOFA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl1210_Treasure_1` | Chest | `rwr1210_treasure001_00` | Moogle Medal | Grasslands › Bill’s Ranch · At the far end of the barn loft, up the ladder left of Chloe’s counter |
| `obl1210_Treasure_2` | Chest | `rwrWM_Gras07` | Timeless Rod or 1,500 gil if already owned | Grasslands › Bill’s Ranch · At the back of the barn, right of Chloe’s counter |
| `obl1210_Treasure_3` | Chest | `rwr1210_treasure003_00`, `rwr1210_treasure003_10` | Aureate Pinion<br>Potion | Grasslands › Bill’s Ranch · Along the fence behind the barn |

### 1230-MYTHM

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl1230_Treasure_1` | Chest | `rwr1230_treasure001_00`, `rwr1230_treasure001_10` | AP Up Materia<br>Fire Materia |  |
| `obl1230_Treasure_2` | Chest | `rwr1230_treasure002_00` | Sylph Gloves or 1,500 gil if already owned | Mythril Mine › Mythril Quarry › 1st Tier › Northern Quarry › Storage · South corner of the Crystalline Crab arena, beside the ladder down |
| `obl1230_Treasure_3` | Chest | `rwr1230_treasure003_00` | Ether | Mythril Mine › Mythril Quarry › 2nd Tier › Northern Quarry · South of the ladder landing, near the red-orange light |
| `obl1230_Treasure_4` | Chest | `rwr1230_treasure004_00` | 5× Iron Ore | Mythril Mine › Mythril Quarry › 2nd Tier › Minecart Channel · Beneath a pale wall lamp in the Archdragon clearing |
| `obl1230_Treasure_5` | Chest | `rwr1230_treasure005_00` | 3× Hi-Potion | Mythril Mine › Mythril Quarry › 2nd Tier › Central Gallery · At the foot of the broken lift across the bridge |
| `obl1230_Treasure_6` | Chest | `rwr1230_treasure006_00` | 3× Lea Titanium | Mythril Mine › Mythril Quarry › 2nd Tier › Central Gallery · On the lift platform below the walkway across the chasm |
| `obl1230_Treasure_7` | Chest | `rwr1230_treasure007_00` | Renegade’s Collar or 1,500 gil if already owned | Mythril Mine › Mythril Depths › Lower Layer › Subterranean Terrace · Near the rest spot where Barret and Red XIII resume control |
| `obl1230_Treasure_8` | Chest | `rwr1230_treasure008_00` | 5× Beast Bones | Mythril Mine › Mythril Depths › Upper Layer › Eastern Quarry · Near the Crawlers opposite the brightly lit opening |
| `obl1230_Treasure_9` | Chest | `rwr1230_treasure009_00` | Bulletproof Vest | Mythril Mine › Mythril Depths › Upper Layer › Eastern Quarry · Back left of the area where you move the minecart |
| `obl1230_Treasure_10` | Chest | `rwr1230_treasure010_00` | 1,000 gil | Mythril Mine › Mythril Depths › 2nd Tier › Workers’ Walkway · Climb the right-hand ladder to the balcony |
| `obl1230_Treasure_11` | Chest | `rwr1230_treasure011_00` | Hi-Ether | Mythril Mine › Mythril Depths › 2nd Tier › Workers’ Walkway · Climb the left-hand ladder and open the metal gate by the rest spot |
| `obl1230_Treasure_12` | Chest | `rwr1230_treasure012_00` | Lightning Materia |  |
| `obl1230_Treasure_13` | Chest | `rwr1230_treasure013_00` | Mythril Ore | Mythril Mine › Old Republic Tunnels › Tunnel No. 3 · Right of the doorway onto the metal structure after the Mythril Golem |
| `obl1230_Treasure_14` | Chest | `rwr1230_treasure014_00` | MP Up Materia |  |

### 1300-JUNOA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr1300_001` | Chest | `rwrWM_Junoa01` | Ruby |  |
| `tr1300_002` | Chest | `rwrWM_Junoa02` | 3× Phoenix Down |  |
| `tr1300_003` | Chest | `rwrWM_Junoa03` | 2× Hi-Potion |  |
| `tr1300_004` | Chest | `rwrWM_Junoa04` | 780 gil |  |
| `tr1300_005` | Chest | `rwrWM_Junoa05` | 2× Ether Onion |  |
| `tr1300_006` | Chest | `rwrWM_Junoa06` | 3× Mist Seeds |  |
| `tr1300_007` | Chest | `rwrWM_Junoa07` | 2× Grenade |  |
| `tr1300_008` | Chest | `rwrWM_Junoa08` | Mist Hi-Potion |  |
| `tr1300_009` | Chest | `rwrWM_Junoa09` | 3× Tourmaline |  |
| `tr1300_010` | Chest | `rwrWM_Junoa10` | Mythril Ore | Crow’s Nest › CAS Base Camp |
| `tr1300_011` | Chest | `rwrWM_Junoa11` | 3× Smelling Salts |  |
| `tr1300_012` | Chest | `rwrWM_Junoa12` | Hi-Ether |  |
| `tr1300_013` | Other | `rwrWM_Junoa13`, `rwrWM_Junoa13_10` | Level Boost Materia<br>Fire Materia |  |
| `tr1300_014` | Chest | `rwrWM_Junoa14` | Hi-Ether | Crow’s Nest › CAS Base Camp |
| `tr1300_015` | Chest | `rwrWM_Junoa15` | Warmage's Armband |  |
| `tr1300_016` | Chest | `rwrWM_Junoa16` | Salvation Badge |  |
| `tr1300_017` | Chest | `rwrWM_Junoa17` | 2× Hi-Potion |  |
| `tr1300_018` | Chest | `rwrWM_Junoa18` | 3× Hazardous Material |  |
| `tr1300_019` | Chest | `rwrWM_Junoa19` | 3× Antidote |  |
| `tr1300_020` | Chest | `rwrWM_Junoa20` | 980 gil |  |
| `tr1300_021` | Chest | `rwrWM_Junoa21` | Power Wristguards |  |
| `tr1300_022` | Chest | `rwrWM_Junoa22` | 10× Iron Ore |  |
| `tr1300_023` | Chest | `rwrWM_Junoa23` | Emerald |  |
| `obl1300_Treasure_010` | Other | `rwr2650_keyItem_qst34_Score1` | Sheet Music: On Our Way |  |
| `tr1300_017_Demo` | Chest | `rwrWM_Junoa01_Demo` | Precision Defense Focus Materia |  |
| `tr1300_018_Demo` | Chest | `rwrWM_Junoa02_Demo` | Whistlewind Scarf |  |
| `tr1300_022_Demo` | Chest | `rwrWM_Junoa03_Demo` | MP Up Materia Earrings |  |

### 1310-JNONV

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl1310_Treasure_1` | Chest | `rwr1310_treasure001_00` | Ether | Under Junon › Coastline › Dolphin Cove |
| `obl1310_Treasure_2` | Chest | `rwr1310_treasure002_00` | Empress’s Scepter or 2,500 gil if already owned | Under Junon › Settlement › Sea Dragon Square › Inn › 1F |
| `obl1310_Treasure_3` | Chest | `rwr1310_treasure003_00` | HP Up Materia |  |
| `obl1310_Treasure_4` | Chest | `rwr1310_treasure004_00` | Lightning Materia |  |

### 1350-JNONT

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl1350_Treasure_1` | Chest | `rwr1350_treasure001_00` | Hi-Ether | Junon › Aerodrome › Lower Level › Maintenance Passage |
| `obl1350_Treasure_10` | Chest | `rwr1350_treasure010_00` | 2,000 gil | Junon › Aerodrome › Hangar |
| `obl1350_Treasure_2` | Chest | `rwr1350_treasure002_00` | Survival Vest | Junon › Main Street › City Center › Larboard Passage |
| `obl1350_Treasure_3` | Chest | `rwr1350_treasure003_00` | Celeris | Junon › Main Street › Upper Levels › Barracks › Briefing Room |
| `obl1350_Treasure_4` | Chest | `rwr1350_treasure004_00` | 1,500 gil | Junon › Main Street › Lower Levels › Larboard Garrison › Storeroom |
| `obl1350_Treasure_5` | Chest | `rwr1350_treasure005_00` | Revival Earrings | Junon › Seaport Facilities › Section A › Weapons Depot |
| `obl1350_Treasure_6` | Chest | `rwr1350_treasure006_00` | Rune Blade or 2,500 gil if already owned | Junon › Main Street › City Center › Starboard Connecting Passage |
| `obl1350_Treasure_7` | Chest | `rwr1350_treasure007_00` | 3,000 gil | Junon › Seaport Facilities › Section H › Hangar |
| `obl1350_Treasure_8` | Chest | `rwr1350_treasure008_00` | 2× Phoenix Down | Junon › Seaport Facilities › Section H › Hangar |
| `obl1350_Treasure_9` | Chest | `rwr1350_treasure009_00` | 3× Armor-Piercing Grenade | Junon › Seaport Facilities › Section H › Hangar |

### 1360-FERRY

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl1360_Treasure_1` | Chest | `rwr1360_treasure001_00` | 2× Antidote | Shinra-8 › Economy Floor › 2nd-Class Cabins · Middle cabin on the south side, in its southwest corner |
| `obl1360_Treasure_2` | Chest | `rwr1360_treasure002_00` | Fortification Materia |  |
| `obl1360_Treasure_3` | Chest | `rwr1360_treasure003_00` | Celeris | Shinra-8 › Economy Floor › 2nd-Class Cabins · Available after the Queen’s Blood tournament |
| `obl1360_Treasure_4` | Chest | `rwr1360_treasure001_00` | 2× Antidote | Shinra-8 › Economy Floor › 2nd-Class Cabins · Northwest cabin, just inside the door beside two passengers |
| `obl1360_Treasure_5` | Chest | `rwr1360_treasure005_00` | Kaiser Knuckles or 2,500 gil if already owned | Shinra-8 › Cargo Deck › 1F › 1st Freight Room |
| `obl1360_Treasure_6` | Chest | `rwr1360_treasure006_00` | Mega-Potion | Shinra-8 › Cargo Deck › 1F › 3rd Freight Room |

### 2100-COSTA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2100_Treasure_001` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_002` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_003` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_004` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_005` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_006` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_007` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |
| `obl2100_Treasure_008` | Other | `rwr2110_key_qst14_Materials` | Refurbishment Material |  |

### 2110-COSTT

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2110_Treasure_010` | Other | `rwr2650_keyItem_qst34_Score2` | Sheet Music: Tifa's Theme |  |
| `obl2110_Treasure_020` | Chest | `rwr2650_keyItem_qst34_Score8` | Sheet Music: One-Winged Angel |  |

### 2200-CORLA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2200_001` | Chest | `rwrWM_Corla01` | Emerald |  |
| `tr2200_002` | Chest | `rwrWM_Corla02` | 2,000 gil |  |
| `tr2200_003` | Chest | `rwrWM_Corla03` | Ether |  |
| `tr2200_004` | Chest | `rwrWM_Corla04` | 2× Gold Dust |  |
| `tr2200_005` | Chest | `rwrWM_Corla05` | Ruby |  |
| `tr2200_006` | Chest | `rwrWM_Corla06` | Mixed Hi-Potion |  |
| `tr2200_007` | Chest | `rwrWM_Corla07` | 2× Phoenix Down |  |
| `tr2200_008` | Chest | `rwrWM_Corla08` | Mega-Potion | Desert Watermain · Northeast corner of the central building beside the fence |
| `tr2200_009` | Chest | `rwrWM_Corla09` | Ether Onion | Desert Watermain · Between the two pipes north of the building |
| `tr2200_010` | Chest | `rwrWM_Corla10` | Ether | Desert Watermain · At the far end of the western pipe |
| `tr2200_011` | Chest | `rwrWM_Corla11` | Mythril Ore | Smuggler’s Truck · On the east platform with the purple truck |
| `tr2200_012` | Chest | `rwrWM_Corla12` | Celeris | Smuggler’s Truck · At the rock wall below the first set of yellow handholds |
| `tr2200_013` | Chest | `rwrWM_Corla13` | Phoenix Down | Smuggler’s Truck · At the foot of the cliff below the second set of handholds |
| `tr2200_014` | Chest | `rwrWM_Corla14` | 3× Moogle Medal | Rustladen Reservoir · By the pipe stack inside the fenced enclosure |
| `tr2200_015` | Chest | `rwrWM_Corla15` | Mist Hi-Potion | Rustladen Reservoir · On top of the blue shipping container |
| `tr2200_016` | Chest | `rwrWM_Corla16` | Swallowsong Bracer | Rustladen Reservoir · North side of the freestanding shack |
| `tr2200_017` | Chest | `rwrWM_Corla17` | Ruby | Sandswept Modular Reactor · Inside the mouth of the large pipe north of the reactor |
| `tr2200_018` | Chest | `rwrWM_Corla18` | 3× Armor-Piercing Grenade | Sandswept Modular Reactor · Beside the pipe northwest of the reactor |
| `tr2200_019` | Chest | `rwrWM_Corla19` | Healing Carcanet |  |
| `tr2200_020` | Chest | `rwrWM_Corla20` | Emerald | Drainwater Drift · At the foot of the canyon’s north wall |
| `tr2200_021` | Chest | `rwrWM_Corla21` | 3× Gold Dust | Drainwater Drift · Past the fence gate below the overhead pipe, at the far end of the fence |
| `tr2200_022` | Chest | `rwrWM_Corla22` | Ice Materia Earrings | Sundappled Storehouses · By the northeast fence, near the Chimera and Sandspitter |
| `tr2200_023` | Chest | `rwrWM_Corla23` | Mythril Ore | Sundappled Storehouses · By the southern building at the far corner |
| `tr2200_024` | Chest | `rwrWM_Corla24` | 3,000 gil | Sundappled Storehouses · Near the two water tanks behind the northwest building |
| `tr2200_025` | Chest | `rwrWM_Corla25` | Circlet |  |
| `tr2200_026` | Chest | `rwrWM_Corla26` | Celeris |  |
| `tr2200_027` | Chest | `rwrWM_Corla27` | Molotov Cocktail |  |
| `obl2200_WorldStory_CStatue_01` | Other | `rwrWR_Corl_CactuarStatue_02` | Cactuar Statue II |  |
| `obl2200_WorldStory_CStatue_02` | Other | `rwrWR_Corl_CactuarStatue_03` | Cactuar Statue III |  |
| `obl2200_WorldStory_CStatue_03` | Other | `rwrWR_Corl_CactuarStatue_04` | Cactuar Statue IV |  |
| `obl2200_qst_17_Treasure_010` | Chest | `rwr2200_treasure020_00` | Amethyst Collar or 3,500 gil if already owned | Old South Corel Mine › Colliery No. 1 |
| `obl2200_qst_17_Treasure_020` | Chest | `rwr2200_treasure010_01` | 2,000 gil | Old South Corel Mine › Forkhead Gallery |
| `obl2200_qst_17_Treasure_030` | Chest | `rwr2200_treasure020_01` | 2× Mega-Potion | Old South Corel Mine › Central Colliery |
| `obl2200_qst_17_Treasure_040` | Chest | `rwr2200_treasure010_02` | Binding Materia |  |
| `obl2200_qst_17_Treasure_050` | Chest | `rwr2200_treasure020_02` | Elixir | Old South Corel Mine › Sharpturn Gallery |

### 2250-CORLM

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2250_Treasure_005` | Chest | `rwr2250_treasure005_00` | Wizard’s Rod or 3,500 gil if already owned | Mt. Corel › Foot › Ascent · On the river side of the first rest stop |
| `obl2250_Treasure_008` | Chest | `rwr2250_treasure008_00` | Enervation Materia |  |
| `obl2250_Treasure_010` | Chest | `rwr2250_treasure010_00` | MP Up Materia |  |
| `obl2250_Treasure_015` | Chest | `rwr2250_treasure015_00` | Ruby | Mt. Corel › Foot › First Trail |
| `obl2250_Treasure_020` | Chest | `rwr2250_treasure020_00` | 3× Gold Dust | Mt. Corel › Foot › Second Trail |
| `obl2250_Treasure_030` | Chest | `rwr2250_treasure030_00` | Mythril Ore | Mt. Corel › 350 m › Fourth Trail |
| `obl2250_Treasure_305` | Chest | `rwr2250_treasure305_00` | 1,700 gil | Coal Mines › Ground Level › Corel Reactor Gate |
| `obl2250_Treasure_308` | Chest | `rwr2250_treasure308_00` | Twin Viper or 2,500 gil if already owned | Coal Mines › Ground Level › Preparation Plant › 1F |
| `obl2250_Treasure_310` | Chest | `rwr2250_treasure310_00` | Hi-Ether | Coal Mines › 30 m › Preparation Plant › 2F |
| `obl2250_Treasure_320` | Chest | `rwr2250_treasure320_00` | Emerald | Coal Mines › 30 m › Preparation Plant › 2F |
| `obl2250_Treasure_330` | Chest | `rwr2250_treasure330_00` | 5× Zinc Ore | Coal Mines › 30 m › Preparation Plant › 2F |
| `obl2250_Treasure_340` | Chest | `rwr2250_treasure340_00` | 3× Exquisite Beast Hide | Coal Mines › 30 m › Railway Control Tower › 2F |
| `obl2250_Treasure_350` | Chest | `rwr2250_treasure350_00` | Illusionist’s Armband | Coal Mines › 30 m › Railway Control Tower › 2F |
| `obl2250_Treasure_360` | Chest | `rwr2250_treasure360_00` | Barrage Blaster or 2,500 gil if already owned | Coal Mines › 30 m › Railway Control Tower › 1F |
| `obl2250_Treasure_365` | Chest | `rwr2250_treasure365_00` | 3× Exquisite Beast Spine | Coal Mines › 30 m › Railway Control Tower › 1F |
| `obl2250_Treasure_368` | Chest | `rwr2250_treasure368_00` | Empowerment Materia |  |
| `obl2250_Treasure_370` | Chest | `rwr2250_treasure370_00` | Safety Bit | Coal Mines › Ground Level › Mining Railway › Mountain Track |
| `obl2250_Treasure_500` | Other | `rwr1210_KeyItem_Kaginawa` | Grappling Hook |  |

### 2260-CORLV

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2260_Treasure_010` | Other | `rwr2650_keyItem_qst34_Score3` | Sheet Music: Barret's Theme |  |
| `obl2260_Treasure_020` | Chest | `rwr2260_treasure010_00` | Elixir | North Corel › Settlement › Lookout › Ropeway Boarding › Clinic · South corner of the clinic roof |
| `obl2260_Treasure_030` | Chest | `rwr2260_treasure005_00` | Revival Materia |  |

### 2350-GOLDS

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2350_treasure010` | Chest | `rwr2350_treasure010_00` | Steadfast Block Materia |  |
| `obl2350_treasure030` | Chest | `rwr2350_treasure030_00`, `rwr2350_treasure030_10` | HP Up Materia<br>HP Up Materia |  |
| `obl2350_treasure040` | Chest | `rwr2350_treasure040_00` | Fire Materia |  |
| `obl2350_treasure050` | Chest | `rwr2350_treasure050_00` | Crystalline Cross or 5,500 gil if already owned | The Gold Saucer › Park › 1F › Utilidor |

### 2360-UNDRS

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2360_Treasure_010` | Unclassified | `rwr2360_treasure001_00`, `rwr2360_treasure001_10` | Steal Materia<br>Steal Materia |  |
| `obl2360_Treasure_020` | Chest | `rwr2360_treasure002_00` | 1,500 gil | The Dustbowl › Settlement › Ground Level › Corel Prison |
| `obl2360_Treasure_030` | Unclassified | `rwr2360_treasure003_00` | Poison Materia |  |
| `obl2360_Treasure_040` | Chest | `rwr2360_treasure004_00` | 2× Mega-Potion | The Dustbowl › Bandits’ Bluff › Lower Level › Blowhard Bolthole |
| `obl2360_Treasure_050` | Chest | `rwr2360_treasure005_00` | Umbral Blade or 3,500 gil if already owned | The Dustbowl › Settlement › Ground Level › Solemnitude Manor › 1F |
| `obl2360_Treasure_060` | Chest | `rwr2360_treasure006_00` | Vulcan Cannon or 3,500 gil if already owned | Corel Desert › Scrapyard Prison Cell |
| `obl2360_Treasure_070` | Other | `rwr2360_treasure007_00` | Sylkis Greens |  |
| `obl2360_Treasure_080` | Chest | `rwr2360_treasure008_00` | Mega-Potion | The Dustbowl › Bandits’ Bluff › Upper Level › Marauderlands |
| `obl2360_Treasure_090` | Unclassified | `rwr2360_treasure009_00` | HP Up Materia |  |
| `obl2360_Treasure_100` | Chest | `rwr2360_treasure010_00` | 4,000 gil | The Dustbowl › Settlement › Upper Level › Bail Jumper › 2F |

### 2400-GONGA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2400_001` | Chest | `rwrWM_Gonga01` | 3× Maiden's Kiss |  |
| `tr2400_002` | Chest | `rwrWM_Gonga02` | Mega-Potion |  |
| `tr2400_003` | Chest | `rwrWM_Gonga03` | 3× Ether |  |
| `tr2400_004` | Chest | `rwrWM_Gonga04` | Big Horn Bracelet |  |
| `tr2400_005` | Chest | `rwrWM_Gonga05` | 2× Phoenix Down |  |
| `tr2400_006` | Chest | `rwrWM_Gonga06` | Sapphire |  |
| `tr2400_007` | Chest | `rwrWM_Gonga07` | Mist Mega-Potion |  |
| `tr2400_008` | Chest | `rwrWM_Gonga08` | Phoenix Draft |  |
| `tr2400_009` | Chest | `rwrWM_Gonga09` | Poison Materia Earrings |  |
| `tr2400_010` | Chest | `rwrWM_Gonga10` | 3× Armor-Piercing Grenade |  |
| `tr2400_011` | Chest | `rwrWM_Gonga11` | Mythril Ore |  |
| `tr2400_012` | Chest | `rwrWM_Gonga12` | Sapphire |  |
| `tr2400_013` | Chest | `rwrWM_Gonga13` | 3,000 gil |  |
| `tr2400_014` | Chest | `rwrWM_Gonga14` | Protective Boots |  |
| `obl2400_Treasure_2` | Chest | `rwr2400_treasure002_00` | Resounding Megaphone or 3,500 gil if already owned | Gongaga Airstrip |
| `tr2400_015` | Chest | `rwrWM_Gonga15` | Emerald |  |
| `tr2400_016` | Chest | `rwrWM_Gonga16` | Remedy |  |
| `tr2400_WorldStory_01` | Chest | `rwr2400_WorldStory_01` | 3× Mist Mega-Potion | Cliffside Storehouse · Training Facility V-B, behind the VR challenge |
| `tr2400_WorldStory_02` | Chest | `rwr2400_WorldStory_02` | 2× Hi-Ether | Training Facility A-D, behind the VR challenge |
| `tr2400_WorldStory_03` | Chest | `rwr2400_WorldStory_03` | Elixir | Training Facility W-T, behind the VR challenge |
| `tr2400_WorldStory_04` | Chest | `rwr2400_WorldStory_04` | Lv. 3 Prayer Materia | Airstrip training facility, behind the VR challenge |
| `tr2400_017` | Other | `rwrWM_Gonga17` | Warding Materia |  |
| `tr2400_018` | Chest | `rwrWM_Gonga18` | 2× Maiden's Kiss |  |
| `tr2400_019` | Chest | `rwrWM_Gonga19` | 2× Mist Hi-Potion |  |
| `tr2400_020` | Chest | `rwrWM_Gonga20` | Ruby |  |
| `tr2400_021` | Chest | `rwrWM_Gonga21` | Elixir |  |
| `obl2400_Treasure_Quest22_memo_qst` | Other | `rwr2400_KeyItem_qst22_GuideMemo` | Draconite Map |  |
| `obl2400_Treasure_Quest22_01_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_02_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_03_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_04_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_05_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_06_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_07_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_08_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_09_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_10_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_11_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |
| `obl2400_Treasure_Quest22_12_qst` | Other | `rwr2400_KeyItem_qst22_Ore` | Draconite Ore |  |

### 2410-GONGV

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2410_Treasure_1` | Chest | `rwr2410_treasure001_00` | Red Megaphone or 2,500 gil if already owned | Gongaga › Gongaga Gorge › Flume · In the cave reached by swimming south from the village docks |
| `obl2410_Treasure_2` | Chest | `rwr2410_treasure002_00` | Bird of Prey or 3,500 gil if already owned | Gongaga › Felicia Commons › Cissnei’s House · Alcove in the back room of Cissnei’s house |
| `obl2410_Treasure_010` | Other | `rwr2650_keyItem_qst34_Score4` | Sheet Music: Cinco de Chocobo |  |

### 2420-GONGM

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2420_Treasure_1` | Chest | `rwr2420_treasure001_00` | Crystal Sword or 4,500 gil if already owned | Gongaga Reactor › B2 › Freight Corridor · Southeast side room beyond the rubble |
| `obl2420_Treasure_2` | Chest | `rwr2420_treasure002_00` | Sapphire | Gongaga Reactor › B3 › Reactor Control Room · Beyond the crawlspaces off the trench on B3 |
| `obl2420_Treasure_4` | Chest | `rwr2420_treasure004_00` | 3× Hazardous Material | Gongaga Reactor › B4 › Warehouse · Around the corner at the far end of the flooded warehouse |
| `obl2420_Treasure_5` | Chest | `rwr2420_treasure005_00` | Sage Armband | Gongaga Reactor › B4 › Coolant Control › B4 · On the bent metal platform behind the staircases |
| `obl2420_Treasure_6` | Chest | `rwr2420_treasure006_00` | Golden Collar or 4,500 gil if already owned | Gongaga Reactor › B3 › Coolant Control › B3 · Atop the red container beyond the vent |
| `obl2420_Treasure_7` | Chest | `rwr2420_treasure007_00` | Remedy | Gongaga Reactor › B4 › Connecting Passageway · Northwest corner of the room beyond the lit doorway |
| `obl2420_Treasure_7_2` | Chest | `rwr2420_treasure007_50` | Subversion Materia |  |
| `obl2420_Treasure_8` | Chest | `rwr2420_treasure008_00` | 10× Exquisite Beast Hide | Gongaga Reactor › Reactor › 1F › Loading Bay · Use Tifa’s grappling hook during the Chapter 9 return to the reactor |
| `obl2420_Treasure_9` | Chest | `rwr2420_treasure009_00` | Tiger Fangs or 4,500 gil if already owned | Gongaga Reactor › Reactor › B1 › Output Regulation › B1 |
| `obl2420_Treasure_10` | Chest | `rwr2420_treasure010_00` | 2× Mega-Potion | Gongaga Reactor › Reactor › B2 › Output Regulation › B2 |
| `obl2420_Treasure_11` | Chest | `rwr2420_treasure011_00` | Hi-Ether | Gongaga Reactor › B2 › Output Regulation › B2 |
| `obl2420_Treasure_12` | Chest | `rwr2420_treasure012_00` | 3× Hazardous Material | Gongaga Reactor › B1 › Output Regulation › B1 |
| `obl2420_Treasure_13` | Chest | `rwr2420_treasure013_00` | Sapphire | Gongaga Reactor › B1 › Output Regulation › B1 |

### 2500-CSMOA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2500_001` | Chest | `rwrWM_Csmoa01` | Hi-Ether |  |
| `tr2500_002` | Chest | `rwrWM_Csmoa02` | Cosmotite Ore |  |
| `tr2500_003` | Chest | `rwrWM_Csmoa03` | Giga-Potion |  |
| `tr2500_004` | Chest | `rwrWM_Csmoa04` | Backbone Bracelet |  |
| `tr2500_005` | Chest | `rwrWM_Csmoa05` | Ruby |  |
| `tr2500_006` | Chest | `rwrWM_Csmoa06` | 2× Phoenix Down |  |
| `tr2500_007` | Chest | `rwrWM_Csmoa07` | Remedy |  |
| `tr2500_008` | Chest | `rwrWM_Csmoa08` | Emerald |  |
| `tr2500_009` | Chest | `rwrWM_Csmoa09` | Elixir |  |
| `tr2500_010` | Chest | `rwrWM_Csmoa10` | 2× Celeris |  |
| `tr2500_011` | Chest | `rwrWM_Csmoa11` | 5,000 gil |  |
| `tr2500_012` | Chest | `rwrWM_Csmoa12` | 3× Gold Dust |  |
| `tr2500_013` | Chest | `rwrWM_Csmoa13` | 2× Giga-Potion |  |
| `tr2500_014` | Chest | `rwrWM_Csmoa14` | Sapphire |  |
| `tr2500_015` | Chest | `rwrWM_Csmoa15` | Cosmotite Ore |  |
| `tr2500_016` | Chest | `rwrWM_Csmoa16` | 3,000 gil |  |
| `obl2500_Treasure_010` | Other | `rwr2650_keyItem_qst34_Score5` | Sheet Music: Two Legs? Nothin' To It |  |

### 2510-CSMOC

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2510_001` | Chest | `rwr2510_treasure001_00` | 5,000 gil | Cosmo Canyon › Cliff of Observation › Lower Level › Cosmo Observatory › Observatory Treasury · Back-right of the side room, by the paintings and the vase with a cowboy hat |
| `tr2510_002` | Chest | `rwr2510_treasure002_00` | 5× Moogle Medal | Cosmo Canyon › Cliff of Observation › Lower Level › Cosmo Observatory › Observatory Treasury · Side room off the first stair landing, beside the grandfather clock |
| `tr2510_003` | Chest | `rwr2510_treasure003_00` | Cosmotite Ore | Cosmo Canyon › Cliff of Observation › Lower Level › Cosmo Observatory › Observatory Treasury |
| `tr2510_004` | Chest | `rwr2510_treasure004_00` | Crystal Megaphone or 4,500 gil if already owned | Cosmo Canyon › Cliff of Observation › Lower Level › Cosmo Observatory › Observatory Treasury |
| `tr2510_005` | Chest | `rwr2510_treasure005_00` | X-Potion | Cosmo Canyon › Cliff of Observation › Lower Level › Cosmo Observatory › Observatory Treasury |
| `tr2510_006` | Chest | `rwr2510_treasure006_00` | Chakra Materia |  |

### 2550-GIZOK

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2550_000` | Chest | `rwr2550_treasure000_00` | Hi-Ether | Cave of the Gi › Chamber of Deception › Cavern of Dread |
| `tr2550_001` | Chest | `rwr2550_treasure001_00` | Revival Earrings | Cave of the Gi › Chamber of Deception › Cavern of Fear |
| `tr2550_002` | Chest | `rwr2550_treasure002_00` | 5× Exquisite Beast Hide | Cave of the Gi › Chamber of Folly › Walk of Insolence |
| `tr2550_003` | Chest | `rwr2550_treasure003_00` | Calamitous Bazooka or 5,500 gil if already owned | Cave of the Gi › Chamber of Sacrifice › Gate of Anger · Past the stone arch at the southern end of the chasm |
| `tr2550_004` | Chest | `rwr2550_treasure004_00` | 3× Gold Needle | Cave of the Gi › Chamber of Sacrifice › Gate of Rancor · Beside the green climbing wall past the first chain gate |
| `tr2550_005` | Chest | `rwr2550_treasure005_00`, `rwr2550_treasure005_10` | Empowerment Materia<br>Empowerment Materia |  |
| `tr2550_006` | Chest | `rwr2550_treasure006_00` | 2,600 gil | Cave of the Gi › Chamber of Sacrifice · Gate of Grief, near the chain-operated bridges |
| `tr2550_007` | Chest | `rwr2550_treasure007_00` | Ether | Cave of the Gi › Chamber of Sacrifice › Gate of Anger · Climb down the southwest wall toward the Nidhoggs |
| `tr2550_008` | Chest | `rwr2550_treasure008_00` | Celestial Bangle | Cave of the Gi › Chamber of Deception › Ascent of Ridicule › Upper Flight |
| `tr2550_009` | Chest | `rwr2550_treasure009_00` | Timeworn Talisman | Cave of the Gi › Chamber of Folly › Ascent of Ridicule › Lower Flight |
| `tr2550_010` | Chest | `rwr2550_treasure010_00` | Cosmotite Ore | Cave of the Gi › Chamber of Observance › Ceremonial Altar |
| `tr2550_011` | Chest | `rwr2550_treasure011_00` | Phoenix Down | Cave of the Gi › Chamber of Observance › Shrine of Enmity |
| `tr2550_012` | Chest | `rwr2550_treasure012_00` | 5× Oregano |  |
| `tr2550_013` | Chest | `rwr2550_treasure013_00` | Mist Mega-Potion |  |
| `tr2550_014` | Chest | `rwr2550_treasure014_00` | 2× Giga-Potion | Cave of the Gi › Chamber of Sacrifice › Edge of Forfeiture · At the drop-off left of the stairs |
| `tr2550_015` | Chest | `rwr2550_treasure015_00`, `rwr2550_treasure015_10` | Fortification Materia<br>Fortification Materia |  |
| `tr2550_ex020` | Other | `rwr2550_Event01_00` | Mystic Collar or 5,500 gil if already owned |  |

### 2560-GIZOV

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2560_001` | Chest | `rwr2560_treasure001_00`, `rwrCmn_treasure_kari` | Ceremonial Staff or 4,500 gil if already owned<br>Potion | Village of the Gi › Outcasts’ Shore · Beside the stairs to the Path of Bewilderment, left of the rest point |

### 2600-NIBLA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `tr2600_001` | Chest | `rwrWM_Nibla01` | Celeris | Stowaway Cove · North side of the beach, behind six Junon crates |
| `tr2600_002` | Chest | `rwrWM_Nibla02` | Sapphire | Stowaway Cove · Back of the beach, behind four Junon crates |
| `tr2600_003` | Chest | `rwrWM_Nibla03` | Remedy | Stowaway Cove · In the open on the south side of the beach |
| `tr2600_004` | Chest | `rwrWM_Nibla04` | 3,300 gil | Nidhogg Grotto · Back of the grotto, in front of the crates |
| `tr2600_005` | Chest | `rwrWM_Nibla05` | Ruby | Nidhogg Grotto · Left side of the grotto, behind the Junon crates |
| `tr2600_006` | Chest | `rwrWM_Nibla06` | Valkyrian Bangle | Nidhogg Grotto · Right side of the grotto, behind the Junon crates |
| `tr2600_007` | Chest | `rwrWM_Nibla07` | Cosmotite Ore | Cliffs of Abjuration · Left of the fast-travel arrival point |
| `tr2600_008` | Chest | `rwrWM_Nibla08` | Giga-Potion | Cliffs of Abjuration · At the far end of the fast-travel ledge |
| `tr2600_009` | Chest | `rwrWM_Nibla09` | Mythril Ore | Cliffs of Abjuration · On a separate ledge below and north of the other two |
| `tr2600_010` | Chest | `rwrWM_Nibla10` | Emerald | Hraesvelgr Perch · West end of the ledge |
| `tr2600_011` | Chest | `rwrWM_Nibla11` | 5× Gold Dust | Hraesvelgr Perch · East end of the ledge |
| `tr2600_013` | Chest | `rwrWM_Nibla13`, `rwrWM_Nibla13_10` | Disempowerment Materia Earrings<br>Potion | Nibel Region · Available after Phenomenon Intel 1, Testing the Waters |
| `obl2600_Treasure_ChocoboHermit01` | Chest | `rwrWM_Nibla51` | Elixir | Chocobo Sage’s Manor |
| `obl2600_Treasure_ChocoboHermit02` | Chest | `rwrWM_Nibla52`, `rwrWM_Nibla52_10` | Level Boost Materia<br>Fire Materia |  |

### 2610-NIBLT

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2610_Treasure_After_1` | Chest | `rwr2610_treasure001_00` | Mist Mega-Potion |  |
| `obl2610_Treasure_010` | Other | `rwr2650_keyItem_qst34_Score6` | Sheet Music: Aerith's Theme |  |

### 2650-NIBLS

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2650_Treasure_1` | Chest | `rwr2650_treasure001_00` | Revival Earrings | Shinra Manor › Mako Research Facility › Section W › Freight Corridor |
| `obl2650_Treasure_2` | Chest | `rwr2650_treasure002_00` | Golden Megaphone or 5,500 gil if already owned | Shinra Manor › Mako Research Facility › Section W › Specimen Testing |
| `obl2650_Treasure_3` | Chest | `rwr2650_treasure003_00` | Giga-Potion | Shinra Manor › Mako Research Facility › Section N › Generator 1 · In a side room beyond the vent near Generator 1 |
| `obl2650_Treasure_4` | Chest | `rwr2650_treasure004_00` | Barrier Materia |  |
| `obl2650_Treasure_5` | Chest | `rwr2650_treasure005_00` | 1,700 gil | Shinra Manor › Mako Research Facility › Section E1 › Ventilation Control › 1F |
| `obl2650_Treasure_6` | Chest | `rwr2650_treasure006_00` | Dry Ether | Shinra Manor › Mako Research Facility › Section E2 › Ventilation Control › 2F |
| `obl2650_Treasure_7` | Chest | `rwr2650_treasure007_00`, `rwr2650_treasure007_10` | ATK⇔MATK Materia<br>Fire Materia |  |
| `obl2650_Treasure_8` | Chest | `rwr2650_treasure008_00` | Hades Armlet | Shinra Manor › Mako Research Facility › Section E5 › Materials Storage › 1F |
| `obl2650_Treasure_9` | Chest | `rwr2650_treasure009_00` | Giga-Potion | Shinra Manor › Mako Research Facility › Section S › Classified Equipment Storage · On the raised platform in the southern corner of the storage room |
| `obl2650_Treasure_10` | Chest | `rwr2650_treasure010_00` | Turbo Ether | Shinra Manor › B1 › Underground Cavern · Across from the rest spot in the underground cavern’s side room |
| `obl2650_Treasure_100` | Chest | `rwrNIBL_VRSimulator_01` | Plumose Rod or 5,500 gil if already owned | Shinra Manor Combat Simulator control room · Left-hand chest against the north wall |
| `obl2650_Treasure_101` | Chest | `rwrNIBL_VRSimulator_02`, `rwrNIBL_VRSimulator_02_10` | Enchanted Ring<br>Potion | Shinra Manor Combat Simulator control room · In front of the equipment racks on the west side |
| `obl2650_Treasure_102` | Chest | `rwrNIBL_VRSimulator_03` | X-Potion | Shinra Manor Combat Simulator control room · By the sealed specimen tank on the south side |
| `obl2650_Treasure_103` | Chest | `rwrNIBL_VRSimulator_04` | Turbo Ether | Shinra Manor Combat Simulator control room · Right-hand chest against the north wall |

### 2660-NIBLM

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl2660_Treasure_1` | Chest | `rwr2660_treasure001_00` | Mega-Potion |  |
| `obl2660_Treasure_2` | Chest | `rwr2660_treasure003_00` | Ether |  |
| `obl2660_Treasure_3` | Chest | `rwr2660_treasure005_00` | Elixir |  |
| `obl2660_Treasure_m1` | Chest | `rwr2660_treasure002_00` | Wind Materia |  |
| `obl2660_Treasure_m2` | Chest | `rwr2660_treasure004_00` | Magnify Materia |  |
| `obl2660_Treasure_01` | Chest | `rwr2660_treasure006_00` | Ether |  |
| `obl2660_Treasure_02` | Chest | `rwr2660_treasure007_00` | Mega-Potion |  |
| `obl2660_Treasure_03` | Chest | `rwr2660_treasure008_00` | 2× Mixed Hi-Potion |  |
| `obl2660_Treasure_04` | Chest | `rwr2660_treasure009_00` | Level Boost Materia |  |
| `obl2660_Treasure_05` | Chest | `rwr2660_treasure010_00` | HP Up Materia |  |
| `obl2660_Treasure_11` | Chest | `rwr2660_treasure011_00` | Mega-Potion |  |
| `obl2660_Treasure_12` | Chest | `rwr2660_treasure012_00` | Elixir |  |
| `obl2660_Treasure_13` | Chest | `rwr2660_treasure013_00` | Elixir |  |
| `obl2660_Treasure_m21` | Chest | `rwr2660_treasure021_00` | Empowerment Materia |  |
| `obl2660_Treasure_m22` | Chest | `rwr2660_treasure022_00` | Spare Change Materia |  |
| `obl2660_Treasure_m23` | Chest | `rwr2660_treasure023_00` | Precision Defense Focus Materia |  |
| `obl2660_Treasure_m24` | Chest | `rwr2660_treasure024_00` | Auto-Cast Materia |  |
| `obl2660_Treasure_m25` | Chest | `rwr2660_treasure025_00` | Comet Materia |  |
| `obl2660_Treasure_demo1` | Chest | `rwr2660_treasure900_00` | HP Up Materia |  |
| `obl2660_Treasure_demo2` | Chest | `rwr2660_treasure901_00` | Lightning and Wind Materia |  |
| `obl2660_Treasure_After_0` | Chest | `rwr2660_treasure100_00` | Crystal Gloves or 5,500 gil if already owned | Mt. Nibel › Northern Ridge › Foot › Garm Pass |
| `obl2660_Treasure_After_1` | Chest | `rwr2660_treasure101_00` | Elixir | Mt. Nibel › Northern Ridge › Foot · North side of the shore below Gunthra River Falls |
| `obl2660_Treasure_After_2` | Chest | `rwr2660_treasure102_00`, `rwr2660_treasure102_10` | HP⇔MP Materia<br>Fire Materia |  |
| `obl2660_Treasure_After_5` | Chest | `rwr2660_treasure105_00` | Cosmotite Ore | Mt. Nibel › Northern Ridge › 280 m › Mako Distribution Plant › Level 4 |
| `obl2660_Treasure_After_6` | Chest | `rwr2660_treasure106_00` | Hi-Ether | Mt. Nibel › Northern Ridge › 280 m › Mako Distribution Plant › Level 4 |
| `obl2660_Treasure_After_7` | Chest | `rwr2660_treasure107_00` | Giga-Potion | Mt. Nibel › Northern Ridge › 200 m › Reactor Passage |
| `obl2660_Treasure_After_3` | Chest | `rwr2660_treasure103_00` | Igneous Saber or 5,500 gil if already owned | Mt. Nibel › Northern Ridge › 160 m › Upper Level |
| `obl2660_Treasure_After_4` | Chest | `rwr2660_treasure104_00`, `rwr2660_treasure104_10` | Fortification Earrings<br>Potion | Mt. Nibel › Northern Ridge › 300 m › North Summit · On a ledge near the boards after climbing above the Sapphire chest |
| `obl2660_Treasure_After_10` | Chest | `rwr2660_treasure110_00` | Mythril Ore | Mt. Nibel › Northern Ridge › 160 m › Upper Level |
| `obl2660_Treasure_After_11` | Chest | `rwr2660_treasure111_00` | Warding Materia |  |
| `obl2660_Treasure_After_12` | Chest | `rwr2660_treasure112_00` | Sapphire | Mt. Nibel › Northern Ridge › 160 m › Upper Level |
| `obl2660_Treasure_After_13` | Chest | `rwr2660_treasure113_00` | Emerald | Mt. Nibel › Northern Ridge › 160 m › Upper Level |
| `obl2660_Treasure_After_14` | Chest | `rwr2660_treasure114_00` | X-Potion | Mt. Nibel › Northern Ridge › 300 m › North Summit |

### 3100-FOREA

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl3100_Treasure_1` | Chest | `rwr3100_treasure001_00` | 2× Mist Mega-Potion |  |
| `obl3100_Treasure_2` | Chest | `rwr3100_treasure002_00` | X-Potion |  |
| `obl3100_Treasure_3` | Chest | `rwr3100_treasure003_00` | Dry Ether |  |

### 3110-TEMPL

| Placement ID | Type | Reward IDs | Rewards | Location |
| --- | --- | --- | --- | --- |
| `obl3110_Treasure_1` | Chest | `rwr3110_treasure001_00` | 2× Giga-Potion |  |
| `obl3110_Treasure_2` | Chest | `rwr3110_treasure002_00` | 3× Armor-Piercing Grenade |  |
| `obl3110_Treasure_3` | Chest | `rwr3110_treasure003_00`, `rwr3110_treasure003_10` | Chakra Materia<br>Chakra Materia |  |
| `obl3110_Treasure_4` | Chest | `rwr3110_treasure004_00` | Slipstream Saber or 6,500 gil if already owned |  |
| `obl3110_Treasure_5` | Chest | `rwr3110_treasure005_00` | Hi-Ether |  |
| `obl3110_Treasure_6` | Chest | `rwr3110_treasure006_00` | X-Potion |  |
| `obl3110_Treasure_7` | Chest | `rwr3110_treasure007_00` | Potion |  |
| `obl3110_Treasure_8` | Chest | `rwr3110_treasure008_00`, `rwr3110_treasure008_10` | Whistlewind Scarf<br>Potion |  |
| `obl3110_Treasure_9` | Chest | `rwr3110_treasure009_00` | Potion |  |
| `obl3110_Treasure_10` | Chest | `rwr3110_treasure010_00` | Giga-Potion |  |
| `obl3110_Treasure_11` | Chest | `rwr3110_treasure011_00` | Mythril Ore |  |
| `obl3110_Treasure_12` | Chest | `rwr3110_treasure012_00` | Potion |  |
| `obl3110_Treasure_13` | Chest | `rwr3110_treasure013_00`, `rwr3110_treasure013_10` | Cetran Bangle<br>Potion |  |
| `obl3110_Treasure_14` | Chest | `rwr3110_treasure014_00`, `rwr3110_treasure014_10` | EXP Up Materia<br>Fire Materia |  |
| `obl3110_Treasure_15` | Chest | `rwr3110_treasure015_00` | Potion |  |
| `obl3110_Treasure_20` | Chest | `rwr3110_treasure020_00` | Járngreipr or 6,500 gil if already owned |  |
| `obl3110_Treasure_21` | Chest | `rwr3110_treasure021_00` | Cosmotite Ore |  |
| `obl3110_Treasure_22` | Chest | `rwr3110_treasure022_00` | Potion |  |
| `obl3110_Treasure_23` | Chest | `rwr3110_treasure023_00` | Astral Remnant |  |
| `obl3110_Treasure_24` | Chest | `rwr3110_treasure024_00` | 2× Giga-Potion |  |
| `obl3110_Treasure_30` | Chest | `rwr3110_treasure030_00` | Hi-Ether |  |
| `obl3110_Treasure_31` | Chest | `rwr3110_treasure031_00` | Gambanteinn or 6,500 gil if already owned |  |
| `obl3110_Treasure_32` | Chest | `rwr3110_treasure032_00` | Elixir |  |
| `obl3110_Treasure_33` | Chest | `rwr3110_treasure033_00` | Sapphire |  |
| `obl3110_Treasure_34` | Chest | `rwr3110_treasure034_00`, `rwr3110_treasure034_10` | Steadfast Block Materia<br>Steadfast Block Materia |  |
| `obl3110_Treasure_35` | Chest | `rwr3110_treasure035_00`, `rwr3110_treasure035_10` | Cetran Armband<br>Potion |  |
| `obl3110_Treasure_40` | Chest | `rwr3110_treasure040_00` | Battle Cry or 6,500 gil if already owned |  |
| `obl3110_Treasure_41` | Chest | `rwr3110_treasure041_00` | Potion |  |
| `obl3110_Treasure_42` | Chest | `rwr3110_treasure042_00` | Circlet |  |
| `obl3110_Treasure_43` | Chest | `rwr3110_treasure043_00`, `rwr3110_treasure043_10` | Revival Materia Earrings<br>Potion |  |
| `obl3110_Treasure_44` | Chest | `rwr3110_treasure044_00` | Mist Giga-Potion |  |
| `obl3110_Treasure_45` | Chest | `rwr3110_treasure045_00` | Potion |  |
| `obl3110_Treasure_50` | Chest | `rwr3110_treasure050_00`, `rwr3110_treasure050_10` | Subversion Materia<br>Subversion Materia |  |
| `obl3110_Treasure_51` | Chest | `rwr3110_treasure051_00` | Brísingamen or 6,500 gil if already owned |  |
| `obl3110_Treasure_52` | Chest | `rwr3110_treasure052_00`, `rwr3110_treasure052_10` | Cetran Armlet<br>Potion |  |
| `obl3110_Treasure_53` | Chest | `rwr3110_treasure053_00` | Astral Remnant |  |
| `obl3110_Treasure_54` | Chest | `rwr3110_treasure054_00` | Potion |  |
| `obl3110_Treasure_60` | Chest | `rwr3110_treasure060_00` | Potion |  |
| `obl3110_Treasure_61` | Chest | `rwr3110_treasure061_00`, `rwr3110_treasure061_10` | AP Up Materia<br>Fire Materia |  |
| `obl3110_Treasure_70` | Chest | `rwr3110_treasure070_00` | Fuma Shuriken or 6,500 gil if already owned |  |
| `obl3110_Treasure_71` | Chest | `rwr3110_treasure071_00`, `rwr3110_treasure071_10` | Cetran Bracer<br>Potion |  |
| `obl3110_Treasure_72` | Chest | `rwr3110_treasure072_00` | X-Potion |  |
| `obl3110_Treasure_73` | Chest | `rwr3110_treasure073_00` | Elixir |  |

### Resident entries without a field placement

These state entries have no matching row in the shipped field treasure tables. Their location, type, and availability are unverified.

| Placement ID |
| --- |
| `DummyTreasure` |
| `obl9960_TreasureTest_1` |
| `obl9960_TreasureTest_2` |
| `obl9960_TreasureTest_3` |
| `obl9960_TreasureTest_4` |
| `obl9960_TreasureTest_5` |
| `obl9960_TreasureTest_6` |
| `obl9960_TreasureTest_7` |
| `obl9960_TreasureTest_8` |

## Shops

Use the `ShopList` row key to identify an inventory. Several NPCs or vending machines can share that inventory. The seven Chadley IDs also appear in `ChadleyShopList`. Shop item and layout rows describe stock and presentation.

Source tables are under `DataObject/Resident`.

| Shop ID | Registry membership |
| --- | --- |
| `CAPTL_ITEM_000` | ShopList |
| `Chadley_Shop_Corel` | ShopList, ChadleyShopList |
| `Chadley_Shop_Cosmo` | ShopList, ChadleyShopList |
| `Chadley_Shop_Gongaga` | ShopList, ChadleyShopList |
| `Chadley_Shop_Grassrand` | ShopList, ChadleyShopList |
| `Chadley_Shop_Junon` | ShopList, ChadleyShopList |
| `Chadley_Shop_Nibel` | ShopList, ChadleyShopList |
| `Chadley_Shop_Sea` | ShopList, ChadleyShopList |
| `Chocobo_Shop` | ShopList |
| `Chocobo_Shop_DEMO` | ShopList |
| `CHOFA_ITEM_000` | ShopList |
| `CHOFA_ITEM_001` | ShopList |
| `CORLA_ITEM_000` | ShopList |
| `CORLM_ITEM_000` | ShopList |
| `CORLM_ITEM_001` | ShopList |
| `CORLM_ITEM_002` | ShopList |
| `CORLM_ITEM_003` | ShopList |
| `CORLM_ITEM_004` | ShopList |
| `CORLV_ITEM_000` | ShopList |
| `CORLV_ITEM_001` | ShopList |
| `CORLV_WEAPON_000` | ShopList |
| `COSMA_ITEM_000` | ShopList |
| `COSMA_ITEM_001` | ShopList |
| `COSMA_ITEM_002` | ShopList |
| `COSMA_ITEM_003` | ShopList |
| `COSMA_ITEM_004` | ShopList |
| `COSMA_WEAPON_000` | ShopList |
| `COSTA_ITEM_000` | ShopList |
| `COSTT_ITEM_000` | ShopList |
| `COSTT_ITEM_001` | ShopList |
| `COSTT_ITEM_002` | ShopList |
| `COSTT_ITEM_003` | ShopList |
| `COSTT_ITEM_004` | ShopList |
| `COSTT_ITEM_005` | ShopList |
| `COSTT_ITEM_006` | ShopList |
| `COSTT_ITEM_007` | ShopList |
| `COSTT_SPITEM_000` | ShopList |
| `COSTT_SPITEM_001` | ShopList |
| `COSTT_SPITEM_AERITH` | ShopList |
| `COSTT_SPITEM_CLOUD` | ShopList |
| `COSTT_SPITEM_TIFA` | ShopList |
| `COSTT_WEAPON_000` | ShopList |
| `FERRY_ITEM_000` | ShopList |
| `FERRY_ITEM_001` | ShopList |
| `FERRY_ITEM_002` | ShopList |
| `FERRY_ITEM_003` | ShopList |
| `FOREA_ITEM_000` | ShopList |
| `GIZOK_ITEM_000` | ShopList |
| `GIZOK_ITEM_001` | ShopList |
| `GIZOV_ITEM_000` | ShopList |
| `GOLDS_ITEM_000` | ShopList |
| `GOLDS_ITEM_001` | ShopList |
| `GOLDS_ITEM_002` | ShopList |
| `GOLDS_ITEM_003` | ShopList |
| `GONGA_ITEM_000` | ShopList |
| `GONGA_ITEM_001` | ShopList |
| `GONGM_ITEM_000` | ShopList |
| `GONGM_ITEM_001` | ShopList |
| `GONGM_ITEM_002` | ShopList |
| `GONGV_ITEM_000` | ShopList |
| `GONGV_ITEM_001` | ShopList |
| `GONGV_WEAPON_000` | ShopList |
| `GRASA_CARD_000` | ShopList |
| `GRASA_ITEM_000` | ShopList |
| `GS_SHOP_SQUARE1` | ShopList |
| `GS_SHOP_SQUARE2` | ShopList |
| `GS_SHOP_SQUARE3` | ShopList |
| `GS_SHOP_SQUARE4` | ShopList |
| `GS_SHOP_SQUARE5` | ShopList |
| `GS_SHOP_SQUARE6` | ShopList |
| `GS_SHOP_SQUARE7` | ShopList |
| `JNONT_ITEM_000` | ShopList |
| `JNONT_ITEM_001` | ShopList |
| `JNONT_ITEM_002` | ShopList |
| `JNONT_ITEM_003` | ShopList |
| `JNONT_ITEM_004` | ShopList |
| `JNONT_WEAPON_000` | ShopList |
| `JNONV_ITEM_000` | ShopList |
| `JNONV_WEAPON_000` | ShopList |
| `JUNOA_ITEM_000` | ShopList |
| `JUNOA_ITEM_001` | ShopList |
| `JUNOA_ITEM_002` | ShopList |
| `JUNOA_ITEM_003` | ShopList |
| `KALMT_ITEM_000` | ShopList |
| `KALMT_WEAPON_000` | ShopList |
| `Moogle_Shop` | ShopList |
| `MYTHM_ITEM_000` | ShopList |
| `MYTHM_ITEM_001` | ShopList |
| `MYTHM_ITEM_002` | ShopList |
| `MYTHM_ITEM_003` | ShopList |
| `NIBLA_ITEM_000` | ShopList |
| `NIBLM_ITEM_000` | ShopList |
| `NIBLM_ITEM_001` | ShopList |
| `NIBLM_ITEM_002` | ShopList |
| `NIBLM_ITEM_003` | ShopList |
| `NIBLM_ITEM_004` | ShopList |
| `NIBLS_ITEM_000` | ShopList |
| `NIBLS_ITEM_001` | ShopList |
| `NIBLS_ITEM_002` | ShopList |
| `NIBLT_ITEM_000` | ShopList |
| `NIBLT_ITEM_001` | ShopList |
| `ShopID_0000` | ShopList |
| `TEMPL_ITEM_000` | ShopList |
| `TEMPL_ITEM_001` | ShopList |
| `TEMPL_ITEM_002` | ShopList |
| `TEMPL_ITEM_003` | ShopList |
| `TEMPL_ITEM_004` | ShopList |
| `TEMPL_ITEM_005` | ShopList |
| `TEMPL_ITEM_006` | ShopList |
| `TEMPL_ITEM_007` | ShopList |
| `TEMPL_ITEM_008` | ShopList |
| `UNDRS_CARD_000` | ShopList |
| `UNDRS_ITEM_000` | ShopList |
| `UNDRS_ITEM_001` | ShopList |
| `UNDRS_ITEM_002` | ShopList |
| `UNDRS_WEAPON_000` | ShopList |

## Side quests

English titles are joined from the quest row's title key to `Text/US/Resident_TxtRes`. The two branch rows share the title and flags of their base quests. All 38 ID and flag pairs match the retroFITS runtime table.

Use the `Quest` row key. The `QuestClear` link identifies the reward definition. The completion and history flags below are stored by the native quest row and can differ. Branch rows stay separate, even when they refer to the same quest clear record. Main story progression and World Intel are tracked in their own systems.

Source tables are under `DataObject/Resident`.

| English title | Quest ID | Location ID | QuestClear ID | Completion flag | Clear history flag |
| --- | --- | --- | --- | --- | --- |
| Flowers from the Hill | `Quest01` | `1200-GRASA` | `qc_Quest01` | `stfStory_Quest01_End` | `stfStory_Quest01_HasCleared` |
| A Rare Card Lost | `Quest02` | `1200-GRASA` | `qc_Quest02` | `stfStory_Quest02_End` | `stfStory_Quest02_HasCleared` |
| Lifeline in Peril | `Quest03` | `1200-GRASA` | `qc_Quest03` | `stfStory_Quest03_End` | `stfStory_Quest03_HasCleared` |
| Lifeline in Peril | `Quest03_R` | `1200-GRASA` | `qc_Quest03` | `stfStory_Quest03_End` | `stfStory_Quest03_HasCleared` |
| Livestock's Bane | `Quest04` | `1200-GRASA` | `qc_Quest04` | `stfStory_Quest04_End` | `stfStory_Quest04_HasCleared` |
| Where the Wind Blows | `Quest05` | `1200-GRASA` | `qc_Quest05` | `stfStory_Quest05_End` | `stfStory_Quest05_HasCleared` |
| Where the Wind Blows | `Quest05_R` | `1200-GRASA` | `qc_Quest05` | `stfStory_Quest05_End` | `stfStory_Quest05_HasCleared` |
| Hustle and Grind | `Quest06` | `1200-GRASA` | `qc_Quest06` | `stfStory_Quest06_End` | `stfStory_Quest06_HasCleared` |
| Stuck in a Rut | `Quest07` | `1300-JUNOA` | `qc_Quest07` | `stfStory_Quest07_End` | `stfStory_Quest07_HasCleared` |
| When Words Won't Do | `Quest08` | `1300-JUNOA` | `qc_Quest08` | `stfStory_Quest08_End` | `stfStory_Quest08_HasCleared` |
| The Hardest Sell | `Quest09` | `1300-JUNOA` | `qc_Quest09` | `stfStory_Quest09_End` | `stfStory_Quest09_HasCleared` |
| Dreaming of Blue Skies | `Quest10` | `1300-JUNOA` | `qc_Quest10` | `stfStory_Quest10_End` | `stfStory_Quest10_HasCleared` |
| Calling All Frogs | `Quest11` | `1300-JUNOA` | `qc_Quest11` | `stfStory_Quest11_End` | `stfStory_Quest11_HasCleared` |
| Tides of War and Worry | `Quest12` | `1300-JUNOA` | `qc_Quest12` | `stfStory_Quest12_End` | `stfStory_Quest12_HasCleared` |
| Beneath Still Waters | `Quest13` | `1300-JUNOA` | `qc_Quest13` | `stfStory_Quest13_End` | `stfStory_Quest13_HasCleared` |
| The Saga of the Seaside Inn | `Quest14` | `2200-CORLA` | `qc_Quest14` | `stfStory_Quest14_End` | `stfStory_Quest14_HasCleared` |
| Rendezvous in Costa del Sol | `Quest15` | `2200-CORLA` | `qc_Quest15` | `stfStory_Quest15_End` | `stfStory_Quest15_HasCleared` |
| Bodybuilders in a Bind | `Quest16` | `2200-CORLA` | `qc_Quest16` | `stfStory_Quest16_End` | `stfStory_Quest16_HasCleared` |
| Trouble in Paradise | `Quest19` | `2200-CORLA` | `qc_Quest19` | `stfStory_Quest19_End` | `stfStory_Quest19_HasCleared` |
| Of Robed Men and Ransoms | `Quest17` | `2200-CORLA` | `qc_Quest17` | `stfStory_Quest17_End` | `stfStory_Quest17_HasCleared` |
| Missing: Mr. Birdie | `Quest18` | `2200-CORLA` | `qc_Quest18` | `stfStory_Quest18_End` | `stfStory_Quest18_HasCleared` |
| Sand and Circuses | `Quest21` | `2200-CORLA` | `qc_Quest21` | `stfStory_Quest21_End` | `stfStory_Quest21_HasCleared` |
| Gold Cup or Bust | `quest20` | `2200-CORLA` | `qc_Quest20` | `stfStory_Quest20_End` | `stfStory_Quest20_HasCleared` |
| Can't Stop Won't Stop | `Quest36` | `2200-CORLA` | `qc_Quest36` | `stfStory_Quest36_End` | `stfStory_Quest36_HasCleared` |
| The Pursuit of Perfection | `Quest22` | `2400-GONGA` | `qc_Quest22` | `stfStory_Quest22_End` | `stfStory_Quest22_HasCleared` |
| Teach Me, Great Warrior | `Quest23` | `2400-GONGA` | `qc_Quest23` | `stfStory_Quest23_End` | `stfStory_Quest23_HasCleared` |
| The Spice of Life | `Quest24` | `2400-GONGA` | `qc_Quest24` | `stfStory_Quest24_End` | `stfStory_Quest24_HasCleared` |
| O Chicken, Where Art Thou | `Quest25` | `2400-GONGA` | `qc_Quest25` | `stfStory_Quest25_End` | `stfStory_Quest25_HasCleared` |
| Woodland Vigil | `Quest26` | `2400-GONGA` | `qc_Quest26` | `stfStory_Quest26_End` | `stfStory_Quest26_HasCleared` |
| Escape from Endless Writer's Block | `Quest27` | `2400-GONGA` | `qc_Quest27` | `stfStory_Quest27_End` | `stfStory_Quest27_HasCleared` |
| Bonds of Trust | `Quest28` | `2500-CSMOA` | `qc_Quest28` | `stfStory_Quest28_End` | `stfStory_Quest28_HasCleared` |
| Absence of a Sign | `Quest29` | `2500-CSMOA` | `qc_Quest29` | `stfStory_Quest29_End` | `stfStory_Quest29_HasCleared` |
| From Whence Life Flows | `Quest30` | `2500-CSMOA` | `qc_Quest30` | `stfStory_Quest30_End` | `stfStory_Quest30_HasCleared` |
| Promises to Keep | `Quest31` | `2500-CSMOA` | `qc_Quest31` | `stfStory_Quest31_End` | `stfStory_Quest31_HasCleared` |
| Victim of Circumstance | `Quest32` | `2500-CSMOA` | `qc_Quest32` | `stfStory_Quest32_End` | `stfStory_Quest32_HasCleared` |
| Esoteric Secrets of the Elders | `Quest33` | `2600-NIBLA` | `qc_Quest33` | `stfStory_Quest33_End` | `stfStory_Quest33_HasCleared` |
| My White-Haired Angel | `Quest34` | `2600-NIBLA` | `qc_Quest34` | `stfStory_Quest34_End` | `stfStory_Quest34_HasCleared` |
| Lament of the Damned | `Quest35` | `2600-NIBLA` | `qc_Quest35` | `stfStory_Quest35_End` | `stfStory_Quest35_HasCleared` |

### QuestClear entries without a Quest reference

| QuestClear ID |
| --- |
| `qcDummy` |
