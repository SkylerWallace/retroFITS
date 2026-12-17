# Weapon catalog

Use these IDs in the [weapon sidecar](WeaponProfiles.md). Each of the seven permanent party members has seven stock weapons. Pick IDs for the **same character** throughout an entry.

| Sidecar field | What to copy | Example for Cloud |
| --- | --- | --- |
| `baseWeapon` | The equipment row for a stock weapon | `W_TSW_0001` for Buster Sword |
| `ability` | The battle command taught by a weapon | `PC0000_AtkBurst02` for Focused Thrust |
| `skills` | An array of selectable upgrade rows | `["W_TSW_0001_06_0001"]` for Reprieve |

**Looking for a particular effect?** Open [Skills.csv](weapon-catalog/Skills.csv), filter by owner and skill name, then copy the full **Skill ID**. For example, Cloud can take Weapon Ability Damage Up from two separate rows on the Buster Sword. The game unlocks `W_TSW_0001_00_0001` at weapon level 1 and `W_TSW_0001_07_0001` at level 7.

## Weapons and abilities

An ability is a battle command. Its proficiency bonus rewards a particular action. [Abilities.csv](weapon-catalog/Abilities.csv) lists all 49 commands, bonus conditions, and learning counters. Copy the entire ability ID, including suffixes such as `_ATB_1` or `_0`.

The last two columns show the weapon's own ATK and MATK at levels 1 and 9. They exclude equipped skills and character stats. Level 1 is a data baseline. Some weapons first become available much later.

### Cloud

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| Buster Sword | `W_TSW_0001` | Focused Thrust | `PC0000_AtkBurst02` | 22 / 22 | 126 / 126 |
| Sleek Saber | `W_TSW_0101` | Firebolt Blade | `PC0000_AtkBurst08` | 32 / 24 | 145 / 107 |
| Rune Blade | `W_TSW_0102` | Disorder | `PC0000_AtkBurst07` | 19 / 56 | 63 / 189 |
| Umbral Blade | `W_TSW_0103` | Prime Mode | `PC0000_AtkBurst09` | 41 / 41 | 113 / 113 |
| Crystal Sword | `W_TSW_0104` | Infinity's End | `PC0000_AtkBurst04` | 54 / 74 | 107 / 145 |
| Igneous Saber | `W_TSW_0105` | Blade Burst | `PC0000_AtkBurst05` | 116 / 39 | 189 / 63 |
| Slipstream Saber | `W_TSW_0106` | Counterstance | `PC0000_AtkBurst06` | 86 / 99 | 120 / 139 |

### Barret

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| Gatling Gun | `W_GUN_0001` | Focused Shot | `PC0001_AtkBurst02_ATB_1` | 19 / 19 | 107 / 107 |
| Hi-Caliber Rifle | `W_GUN_0101` | Bonus Round | `PC0001_AtkBurst08` | 36 / 12 | 161 / 54 |
| Barrage Blaster | `W_GUN_0102` | Lifesaver | `PC0001_AtkBurst03` | 33 / 30 | 112 / 102 |
| Vulcan Cannon | `W_GUN_0103` | Charging Uppercut | `PC0001_AtkBurst07` | 33 / 44 | 91 / 123 |
| Fafnir Rifle | `W_GUN_0104` | Point Blank | `PC0001_AtkBurst06_ATB_1` | 38 / 73 | 75 / 145 |
| Calamitous Bazooka | `W_GUN_0105` | Smackdown | `PC0001_AtkBurst05` | 72 / 59 | 118 / 96 |
| Battle Cry | `W_GUN_0106` | Turbulent Spirit | `PC0001_AtkBurst09` | 88 / 65 | 123 / 91 |

### Tifa

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| Leather Gloves | `W_GLV_0001` | Divekick | `PC0002_AtkBurst02` | 26 / 18 | 151 / 101 |
| Sylph Gloves | `W_GLV_0101` | Reverse Gale | `PC0002_AtkBurst08` | 32 / 25 | 144 / 111 |
| Kaiser Knuckles | `W_GLV_0102` | Overpower | `PC0002_AtkBurst03` | 67 / 15 | 227 / 50 |
| Dragon Claws | `W_GLV_0103` | Starshower | `PC0002_AtkBurst04` | 62 / 31 | 174 / 86 |
| Tiger Fangs | `W_GLV_0104` | Chi Trap | `PC0002_AtkBurst05` | 58 / 46 | 113 / 91 |
| Crystal Gloves | `W_GLV_0105` | Unfettered Fury | `PC0002_AtkBurst09_Buff_1` | 46 / 92 | 76 / 151 |
| Járngreipr | `W_GLV_0106` | True Strike | `PC0002_AtkBurst06` | 86 / 58 | 121 / 81 |

### Aerith

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| Guard Stick | `W_ROD_0001` | Arcane Ward | `PC0003_AtkBurst02` | 18 / 26 | 101 / 151 |
| Timeless Rod | `W_ROD_0101` | Chrono Aegis | `PC0003_AtkBurst07` | 20 / 37 | 91 / 166 |
| Empress's Scepter | `W_ROD_0102` | Radiant Ward | `PC0003_AtkBurst08` | 36 / 31 | 121 / 106 |
| Wizard's Rod | `W_ROD_0103` | Lustrous Shield | `PC0003_AtkBurst04` | 31 / 46 | 86 / 129 |
| Ceremonial Staff | `W_ROD_0104` | ATB Ward | `PC0003_AtkBurst06` | 56 / 92 | 111 / 181 |
| Plumose Rod | `W_ROD_0105` | Ray of Judgment | `PC0003_AtkBurst05` | 43 / 125 | 71 / 204 |
| Gambanteinn | `W_ROD_0106` | Noble Sacrifice | `PC0003_AtkBurst09` | 58 / 86 | 81 / 121 |

### Red XIII

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| Mythril Collar | `W_CLR_0001` | Stardust Ray | `PC0004_AtkBurst02` | 24 / 20 | 139 / 113 |
| Renegade's Collar | `W_CLR_0101` | Crescent Claw | `PC0004_AtkBurst04` | 37 / 20 | 166 / 91 |
| Silver Collar | `W_CLR_0102` | Chilling Roar | `PC0004_AtkBurst05` | 37 / 37 | 125 / 125 |
| Amethyst Collar | `W_CLR_0103` | Supernal Fervor | `PC0004_AtkBurst06` | 35 / 55 | 97 / 153 |
| Golden Collar | `W_CLR_0104` | Watcher's Respite | `PC0004_AtkBurst07` | 106 / 29 | 208 / 57 |
| Mystic Collar | `W_CLR_0105` | Watcher's Spirit | `PC0004_AtkBurst08` | 97 / 59 | 159 / 96 |
| Brísingamen | `W_CLR_0106` | Reaper Touch | `PC0004_AtkBurst09` | 79 / 97 | 111 / 136 |

### Yuffie

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| 4-Point Shuriken | `W_SHR_0001` | Elemental Ninjutsu | `PC0005_AtkBurst02_Multi_1` | 39 / 39 | 113 / 113 |
| Savage Dagger | `W_SHR_0101` | Blindside | `PC0005_AtkBurst07` | 33 / 45 | 96 / 130 |
| Twin Viper | `W_SHR_0102` | Windstorm | `PC0005_AtkBurst05` | 49 / 36 | 130 / 96 |
| Bird of Prey | `W_SHR_0103` | Doppelgänger | `PC0005_AtkBurst08` | 59 / 49 | 125 / 102 |
| Crescent Sickle | `W_SHR_0104` | Shooting Star | `PC0005_AtkBurst06` | 40 / 78 | 79 / 153 |
| Crystalline Cross | `W_SHR_0105` | Banishment | `PC0005_AtkBurst03_UsedATB_1` | 104 / 35 | 170 / 57 |
| Fuma Shuriken | `W_SHR_0106` | Purification | `PC0005_AtkBurst09_UsedATB_1` | 77 / 77 | 108 / 108 |

### Cait Sith

| Weapon | `baseWeapon` | Ability | `ability` | Lv. 1 ATK / MATK | Lv. 9 ATK / MATK |
| --- | --- | --- | --- | ---: | ---: |
| Yellow Megaphone | `W_MGP_0001` | Roll o' the Dice | `PC0007_AtkBurst02` | 62 / 46 | 145 / 107 |
| Iron Megaphone | `W_MGP_0101` | Fortune Telling | `PC0007_AtkBurst03` | 53 / 53 | 123 / 123 |
| Red Megaphone | `W_MGP_0102` | Moogle Kaboom | `PC0007_AtkBurst08_0` | 76 / 46 | 159 / 96 |
| Resounding Megaphone | `W_MGP_0103` | Moogle Mine | `PC0007_AtkBurst04_0` | 95 / 50 | 174 / 91 |
| Crystal Megaphone | `W_MGP_0104` | Moogle Magic | `PC0007_AtkBurst06_0` | 73 / 66 | 130 / 118 |
| Golden Megaphone | `W_MGP_0105` | Moogle Knuckle | `PC0007_AtkBurst09_0` | 60 / 86 | 101 / 145 |
| Gjallarhorn | `W_MGP_0106` | Lady Luck | `PC0007_AtkBurst07` | 136 / 34 | 217 / 54 |

## Weapon skills

Weapon skills occupy slots. The table lists all 76 distinct skill names with one example row each. The owner column shows the character who can use **that example**. [Skills.csv](weapon-catalog/Skills.csv) includes every owner and all 490 selectable rows, including repeated skills. Some effects share a numeric effect type but have different behavior. Always use the full row ID in the sidecar.

| Skill | Effect | Example owner | Example skill ID |
| --- | --- | --- | --- |
| Ability Critical Hit Rate Up | Critical hit rate for weapon abilities +10%. | Cloud | `W_TSW_0104_02_0001` |
| Altruistic Buff Up | Buffs applied last 25% longer. | Cloud | `W_TSW_0105_05_0001` |
| Altruistic Recovery Boost | Healing allies restores 10% more HP. | Tifa | `W_GLV_0104_03_0001` |
| ATB Charge Rate Up | ATB charge rate during actions +10%. | Cloud | `W_TSW_0101_00_0001` |
| ATB Limit | Spending ATB charges the limit gauge. | Barret | `W_GUN_0106_09_0001` |
| ATK Up | Attack +20. | Cloud | `W_TSW_0101_04_0001` |
| Bloodsucker | Defeating a foe restores 5% HP. | Cloud | `W_TSW_0103_05_0001` |
| Brave Thief | A successful steal grants Bravery. | Yuffie | `W_SHR_0001_02_0001` |
| Concentration | 50% chance to start a fight with Unbridled Strength. | Tifa | `W_GLV_0102_01_0001` |
| Critical Hit Damage Up | Critical damage +10%. | Cloud | `W_TSW_0104_01_0001` |
| Critical Hit Rate Up | Critical hit rate +5%. | Cloud | `W_TSW_0104_00_0001` |
| Debuff Extension | Debuffs applied last 25% longer. | Cloud | `W_TSW_0105_08_0001` |
| DEF Up | Defense +50. | Cloud | `W_TSW_0103_07_0001` |
| Enduring Vengeance | Vengeance Mode lasts 20% longer. | Red XIII | `W_CLR_0001_03_0001` |
| Enduring Ward | Wards last 25% longer. | Aerith | `W_ROD_0001_05_0001` |
| Enhanced Attack | Damage from basic attacks +5%. | Cloud | `W_TSW_0106_01_0001` |
| Enhanced Counterspin | Strengthens Counterspin. | Red XIII | `W_CLR_0001_01_0001` |
| Enhanced Elements | Increases the bonus damage from Elemental materia. | Barret | `W_GUN_0104_06_0001` |
| Enhanced Limit Breaks | Damage from limit breaks +10%. | Cloud | `W_TSW_0001_09_0001` |
| Enhanced Magic Guard | Blocking reduces incoming magic damage by an extra 5%. | Cloud | `W_TSW_0105_06_0001` |
| Enhanced Overcharge | Overcharge damage +15%. | Barret | `W_GUN_0001_02_0001` |
| Enhanced Physical Guard | Blocking reduces incoming physical damage by an extra 5%. | Cloud | `W_TSW_0001_04_0001` |
| Enhanced Techniques | Damage from unique abilities +15%. | Tifa | `W_GLV_0101_01_0001` |
| Enhanced Tempest | Tempest damage +15%. | Aerith | `W_ROD_0001_02_0001` |
| Fire Damage Up | Fire damage +10%. | Aerith | `W_ROD_0101_00_0001` |
| Formidable Counter | Counter damage in Punisher Mode +15%. | Cloud | `W_TSW_0103_01_0001` |
| Full-Power Magic | At full MP, attacks that cost MP deal 10% more damage. | Cloud | `W_TSW_0102_07_0001` |
| Hunter's Precision | Damage against separate enemy parts +5%. | Cloud | `W_TSW_0102_02_0001` |
| Ice Damage Up | Ice damage +10%. | Aerith | `W_ROD_0101_06_0001` |
| Invigorating Vengeance | Entering Vengeance Mode restores HP. | Red XIII | `W_CLR_0001_00_0001` |
| Lightning Damage Up | Lightning damage +10%. | Aerith | `W_ROD_0102_00_0001` |
| Limit Gauge Charge Rate Up | Limit charge rate +10%. | Cloud | `W_TSW_0105_09_0001` |
| Limit Gauge Guard | Limit charge rate on a successful block +10%. | Cloud | `W_TSW_0103_08_0001` |
| Limit Gauge Stagger | Limit charge rate when staggering a foe +10%. | Cloud | `W_TSW_0105_03_0001` |
| Lucky Jockey | Riding the moogle grants 100 luck. | Cait Sith | `W_MGP_0001_02_0001` |
| Martial Arts Mastery | Unbridled Strength lasts 50% longer. | Tifa | `W_GLV_0001_00_0001` |
| Massive Recharge | Restores more energy when recharging Overcharge. | Barret | `W_GUN_0001_05_0001` |
| MATK Up | Magic attack +20. | Cloud | `W_TSW_0101_02_0001` |
| Max HP Up | Max HP +200. | Cloud | `W_TSW_0001_01_0001` |
| Max MP Up | Max MP +3. | Cloud | `W_TSW_0001_05_0001` |
| Moogle Decoy | Enemies target the moogle more often. | Cait Sith | `W_MGP_0001_00_0001` |
| Moogle Sentinel | The moogle takes 15% less damage. | Cait Sith | `W_MGP_0001_01_0001` |
| Moogle Vanguard | The moogle deals 10% more damage. | Cait Sith | `W_MGP_0001_03_0001` |
| MP Limit | Spending MP charges the limit gauge. | Tifa | `W_GLV_0105_09_0001` |
| MP Recovery Rate Up | Speeds up MP regeneration in battle. | Cloud | `W_TSW_0001_03_0001` |
| Not-So-Fleeting Familiar | Fleeting Familiar lasts 25% longer. | Aerith | `W_ROD_0001_01_0001` |
| Offensive MP Saver | Offensive spells cost 10% less MP. | Barret | `W_GUN_0103_07_0001` |
| Opening ATB Bonus | Start battle with some ATB. | Barret | `W_GUN_0101_07_0001` |
| Overcharge Protection | Overcharge grants Protect. | Barret | `W_GUN_0001_07_0001` |
| Overload Overcharge | Shortens the time to charge Overcharge. | Barret | `W_GUN_0101_05_0001` |
| Powerful Punisher | Strong attack damage in Punisher Mode +10%. | Cloud | `W_TSW_0001_02_0001` |
| Precision Defense ATB | A perfectly timed block restores ATB. | Yuffie | `W_SHR_0101_02_0001` |
| Reprieve | Survive one lethal hit per battle if above 1 HP. Instant death still applies. | Cloud | `W_TSW_0001_06_0001` |
| Restorative MP Saver | Healing spells cost 10% less MP. | Cloud | `W_TSW_0103_04_0001` |
| Selfish Buff Up | Buffs received last 25% longer. | Cloud | `W_TSW_0101_07_0001` |
| Selfish Recovery Boost | Healing received restores 25% more HP. | Barret | `W_GUN_0102_03_0001` |
| Shuriken Mastery | The throwing star stays airborne 25 seconds longer. | Yuffie | `W_SHR_0001_05_0001` |
| Siphon Fang HP Up | HP absorbed by Siphon Fang +30%. | Red XIII | `W_CLR_0001_05_0001` |
| Spiritual Harvest | MP absorbed by Soul Drain +25%. | Aerith | `W_ROD_0001_03_0001` |
| Stagger Recovery | Staggering a foe restores some HP and MP. | Cloud | `W_TSW_0102_04_0001` |
| Stagger Siphon | Unique abilities restore HP when they damage a staggered foe. | Barret | `W_GUN_0105_05_0001` |
| Staggering Charge | Staggering a foe reloads more of the Overcharge gauge. | Barret | `W_GUN_0101_00_0001` |
| Stalwart Punisher | Defense in Punisher Mode +10%. | Cloud | `W_TSW_0103_06_0001` |
| Steadfast Concentration | Revival triggers Concentration. | Tifa | `W_GLV_0101_03_0001` |
| Synergy Damage Up | Damage from synergy abilities and synergy skills +10%. | Cloud | `W_TSW_0102_03_0001` |
| Timely Triage | A perfectly timed block grants Regen. | Yuffie | `W_SHR_0101_03_0001` |
| Trade-Off | Heavy hits received restore MP. | Cloud | `W_TSW_0102_09_0001` |
| Unflinching Overcharge | Reduces interruptions during Overcharge. | Barret | `W_GUN_0001_00_0001` |
| Unrelenting Punisher | Adds slashes to strong attacks in Punisher Mode. | Cloud | `W_TSW_0101_01_0001` |
| Utterly Unbridled Strength | Unbridled Strength boosts attack by 5% at chi level 1 and 10% at chi level 2. | Tifa | `W_GLV_0001_01_0001` |
| Vengeful Guardian | Successful blocks build Vengeance faster. | Red XIII | `W_CLR_0102_00_0001` |
| Vengeful Revenant | Revival adds to the Vengeance Gauge. | Red XIII | `W_CLR_0101_02_0001` |
| Ward Shift Mastery | Reduces the Ward Shift cooldown by 2 seconds. | Aerith | `W_ROD_0101_04_0001` |
| Weapon Ability ATB Recovery | Using a weapon ability restores 5% ATB. | Cloud | `W_TSW_0101_03_0001` |
| Weapon Ability Damage Up | Damage from weapon abilities +5%. | Cloud | `W_TSW_0001_00_0001` |
| Wind Damage Up | Wind damage +10%. | Aerith | `W_ROD_0001_00_0001` |

## Stock weapon progression

Each stock weapon starts with two skills and gains one per level. Slots determine how many can be active together. The table describes the original game rows. See [WeaponProfiles.md](WeaponProfiles.md) for how custom lists are applied.

| Weapon level | Skills available | Equipped skill slots | Buster Sword ATK / MATK | Buster Sword new skills |
| ---: | ---: | ---: | ---: | --- |
| 1 | 2 | 1 | 22 / 22 | Weapon Ability Damage Up / Max HP Up |
| 2 | 3 | 1 | 30 / 30 | Powerful Punisher |
| 3 | 4 | 1 | 37 / 37 | MP Recovery Rate Up |
| 4 | 5 | 2 | 45 / 45 | Enhanced Physical Guard |
| 5 | 6 | 2 | 58 / 58 | Max MP Up |
| 6 | 7 | 3 | 73 / 73 | Reprieve |
| 7 | 8 | 3 | 88 / 88 | Weapon Ability Damage Up |
| 8 | 9 | 4 | 105 / 105 | Max HP Up |
| 9 | 10 | 4 | 126 / 126 | Enhanced Limit Breaks |

[Progression.csv](weapon-catalog/Progression.csv) lists all nine levels for every weapon. Materia socket totals include linked sockets. For example, a weapon with six sockets and three linked pairs has all six linked. Materia sockets and equipped skill slots are separate counts.

## Data and scope

The IDs and English names come from the Steam 1.005 game tables `Item`, `Equipment`, `BattleAbility`, `WeaponUpgrade`, `SkillEffectTextInfo`, and the US text resources. These catalogs cover the seven permanent party members. The lists exclude equipment for guests and transformations.

- Each skill ID refers to a selectable upgrade node. The parent core supplies the unlock level. The [raw upgrade table](PlayerWeaponUpgradeEffects.csv) also includes automatic upgrades, which are excluded from the skill list.
- The skill CSV includes the internal effect type, raw parameter, and optional name references for comparison. The raw parameter can represent a flat amount, a percentage, a duration, or an internal value. A blank cell means the row has no entry in that field. Use the effect summary for the player-facing meaning.
- ATK, MATK, and materia layouts are calculated from base equipment and cumulative automatic upgrade rows. The skill slot counts come from each weapon's slot limits. These are stock data values, independent of the player's current save.

The Final Fantasy Wiki explains [how weapon skills work](https://finalfantasy.fandom.com/wiki/Final_Fantasy_VII_Rebirth_weapon_skills) and provides a [Buster Sword upgrade table](https://finalfantasy.fandom.com/wiki/Buster_Sword_%28VII_Rebirth%29) for comparison. Some guides abbreviate the English names. For instance, the level 2 Buster Sword skill appears here under its game text label, **Powerful Punisher**.
