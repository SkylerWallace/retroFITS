# Rebirth 1.005 player passive and effect catalog

The CSVs are keyed by native rows from the installed PC 1.005 game. They retain native effect parameters so the equipment or Materia can serve as a control in a runtime test.

| Catalog | Coverage |
| --- | --- |
| [Equipment effects](PlayerEquipmentEffects.csv) | All 223 Equipment rows, including 99 accessory rows. Includes skill effect types, raw parameters, associated names, and status and attribute resistance arrays. |
| [Skill effect text](PlayerSkillEffects.csv) | All 145 SkillEffectTextInfo rows and their English labels where available. |
| [Weapon upgrades](PlayerWeaponUpgradeEffects.csv) | All 1,298 WeaponUpgrade rows with effect types, out of 3,338 rows scanned. |
| [Materia](PlayerMateriaEffects.csv) | All 88 Materia rows, including passive, support, magic, command, and summon Materia. |
| [Battle statuses](BattleStatusCatalog.md) | The complete normal, special-status, and special-state tables. Includes enemy and scripted rows. |

Equipment and upgrade data came from the resident tables in `pakchunk3-WindowsNoEditor.utoc`. English labels come from the installed US resident text. Blank fields indicate an absent array, field, or matching localization. An equipment row may still supply base stats or other fields outside the exported effect arrays. Raw arrays can have different lengths and carry effect-specific parameters. Treat numeric type IDs, Materia row keys, and status row keys as separate namespaces. Rows marked by their names as tests or lacking localization can exist in the data without being available to players.

This is a table inventory. Runtime verification is still needed for effect units, condition checks, stacking, and the exact resistance index-to-status mapping. Encounter scripts, character-specific behavior, and passives implemented entirely in code may use additional paths.

## Outfit Editor coverage

**Combat Passives** covers 76 of the 99 accessory rows in this catalog.
The remaining 23 have no exported effect type or resistance array.
Hermes Shoes and Revival Earrings share the existing Haste and Auto-Life
controls. The other 74 use native accessory records, including the
unnamed Limit Overrider record and 25 Materia earrings. The Star Pendant
and White Cape use the existing Poison Immunity and Toad Immunity IDs.
Each checkbox requests the whole effect set for its accessory. Ordinary
base stats are configured separately under Stats.

Run `tests/Preferences.cmd` to check catalog coverage, unique source
assignments, schema IDs, and editor persistence. Registration alone cannot
verify individual triggers, stacking, resistances, or earring abilities.
Use the following in-game checks before claiming combat parity.

## Candidates for FIT testing

| Effect | Native control or identifier | What to verify |
| --- | --- | --- |
| Regen at battle start | `BSC_Regeneration` | **Verified.** Regen applied in two consecutive battles and stopped after switching to a different FIT. |
| Auto-Life | `BSC_Reraise`. Revival Earrings `E_ACC_0008` reference it through type 129. | **Verified.** Auto-Life revived the wearer on the first KO only and returned in the next battle. The FIT grants a fresh battle status and has no equipped earring to consume. |
| Haste at battle start | Hermes Shoes `E_ACC_0232`, type 128, `BSC_Haste` | Check the icon on entry and compare ATB fill while Haste is active. |
| Other opening buffs | Type 128 and status references such as `BSC_Brave`, `BSC_Faith`, `BSC_Protes`, and `BSC_Shell` | Compare the status and the corresponding damage or defense behavior. |
| Reprieve | Weapon upgrade `W_TSW_0001_06_0001`, type 128, `BSC_LastLeave` | Test survival at 1 HP under eligible damage. Auto-Life has its own KO-and-revive behavior. |
| Slow and Stop immunity | Protective Boots `E_ACC_0019`. Raw resistance entries 5 and 6 have value 100. | Run Slow and Stop as separate controls to confirm which index belongs to each effect. |
| Instant-death immunity | Safety Bit `E_ACC_0215`. Also compare Jeweled Ring `E_ACC_0209`. | Identify the exact resistance field with a known instant-death attack. Both items populate multiple resistance entries. |
| Toad immunity | White Cape `E_ACC_0210` is the targeted resistance control. Enfeeblement Ring `E_ACC_0016` grants `BSC_Toad` through type 130. | Compare the same Toad source with and without the resistance. Use a hostile cast to test ordinary resistance behavior. |
| Broad status resistance | Ribbon `E_ACC_1002` combines resistance arrays with type 136, Stoic Caster. | Check individual statuses and isolate the casting-interruption effect in a separate test. |
| Extend debuffs inflicted on enemies | Tarot Cards `E_ACC_0021`, type 82, raw value 30. Malboro Orb combines types 82 and 85. | Time the same debuff on the same susceptible foe with the control and FIT. Test the inflicted and received duration effects independently. |
| Reduce incoming debuff duration | Otherworldly Crystal `E_ACC_0022`, type 85, raw value 40 | Apply the same enemy debuff and compare how long it lasts. |
| Opening ATB | Chocoking's Cape `E_ACC_0233`, type 122, raw value 1500. First Strike Materia is `M_IND_009`. | FIT First Strike already reached a full opening bar at level 3. Trace the cape for the accessory route and test stacking separately. |
| Limit Booster | Limit Booster `E_ACC_0245`, type 146, raw value 500, label *Limit Tester* | Verify how the opening Limit gauge changes in-game and when the effect is applied. Keep it distinct from type 131 *Limit Overrider*, type 112 charge-rate changes, and type 10 Limit Level changes. |
| Accessory-granted Materia | Type 100. Fire Materia Earrings `E_ACC_0253` reference `M_MAG_004`. | Compare the equipped earring's spell level and refresh behavior with existing FIT-granted Materia. |

## Runtime test paths

1. **Opening statuses.** Use the verified native battle-start status list and compare against Hermes Shoes first. Confirm exactly one application per encounter and repeat after switching outfits or disabling modifiers.
2. **Resistance and duration.** Start with Protective Boots and Tarot Cards. Trace the equipment accumulator and preserve the distinction between defensive resistance and the wearer's outgoing effects. The game must have the passive in place before the relevant status check.
3. **Opening resources.** Use Chocoking's Cape for ATB and trace Limit Booster separately. Effects that initialize a gauge and effects that change its charge rate have different test conditions.
4. **Conditional effects.** For effects triggered by blocking, staggering, stealing, skill use, or KO, load the passive for the encounter and exercise its trigger. Test the trigger once, repeat it where appropriate, and confirm outfit removal clears it.
