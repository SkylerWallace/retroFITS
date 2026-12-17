# Weapon profiles

Open **Materia & Equipment → Weapon → Weapon Appearance** to use a modded model. Select a family to preview its finishes. Back returns to the family list. Confirm a finish to use it, or choose **Match Equipped Weapon** to follow the equipped item. Vanilla models still require ownership.

Zack (`zack`) and Sephiroth (`sephiroth`) support Dresscode weapon skins and cosmetic profiles. Leave `equippable` off for both. If the game supplies an empty weapon list, retroFITS shows the equipped Buster Sword or Masamune alongside **Weapon Appearance**. Choose **Match Equipped Weapon** to restore the original model.

## What happens without a profile?

retroFITS reads cooked Dresscode registrations automatically. **Mods are appearance-only by default.** A bare mesh still needs a registration or a [stock conversion recipe](OutfitMetadata.md#weapons-and-appearances).

Set `"equippable": true` on one weapon entry to add an item to the regular Weapon list. Stats, skills, and unlock requirements alone leave the weapon cosmetic. Older profiles follow the same rule. An external profile can set `false` to turn off an author's opt-in. Unlocked equipment is granted when the character has their starter weapon. Omitted stats, skills, and progression come from that starter.

| `character` | Default weapon | `baseWeapon` |
| --- | --- | --- |
| `cloud` | Buster Sword | `W_TSW_0001` |
| `barret` | Gatling Gun | `W_GUN_0001` |
| `tifa` | Leather Gloves | `W_GLV_0001` |
| `aerith` | Guard Stick | `W_ROD_0001` |
| `redXIII` | Mythril Collar | `W_CLR_0001` |
| `yuffie` | 4-Point Shuriken | `W_SHR_0001` |
| `caitSith` | Yellow Megaphone | `W_MGP_0001` |

## Register a weapon

Put a UTF-8 `retroFITS.json` beside the plugin's `.uplugin` file. For a plugin registered entirely through this file, ship one cooked IoStore pack in `Content/Paks`. Give the skeletal mesh its own path under the plugin's mount root.

For example, `End/Mods/ExampleWeapon/retroFITS.json` beside `ExampleWeapon.uplugin` can contain this entry.

```json
{
  "schemaVersion": 1,
  "weapons": [
    {
      "id": "example-weapon",
      "character": "cloud",
      "name": "Example Weapon",
      "mesh": "/ExampleWeapon/Weapons/SK_ExampleWeapon.SK_ExampleWeapon",
      "equippable": true,
      "baseWeapon": "W_TSW_0001",
      "attack": 28,
      "magicAttack": 16,
      "materiaSlots": { "linkedPairs": 2, "single": 2 },
      "ability": "PC0000_AtkBurst08",
      "skills": ["W_TSW_0101_00_0001", "W_TSW_0101_01_0001"],
      "requiredItem": "W_TSW_0101"
    }
  ]
}
```

This example unlocks when Cloud owns the Sleek Saber. It uses the Buster Sword's progression, changes the starting attack values, teaches Firebolt Blade, and replaces the first two skill choices with ATB Charge Rate Up and Unrelenting Punisher. Remove `requiredItem` to make it available immediately.

Only `id`, `character`, `name`, and `mesh` are required for registration. A matching character and mesh replace the corresponding Dresscode registration. For a published Dresscode pack, a separate profile can customize the existing entry and preserve its saved identity.

| Field | How to use it |
| --- | --- |
| `id` | Choose a stable identifier unique to this plugin and character. Use 1–64 lowercase letters, digits, hyphens, or underscores. |
| `character` | Use the exact spelling in the starter table. |
| `name` | Supply a display name of up to 255 characters. |
| `equippable` | Boolean. Set to `true` to define an equipment item. Defaults to `false`. |
| `family` | Share a label of 1–63 characters across finishes belonging to one character. Set to `null` to separate an automatically grouped finish. |
| `familyDefault` | Set to `true` to put this finish first in the appearance submenu. The current selection takes preview priority. |
| `mesh` | Supply a cooked `SkeletalMesh` object path, including the object name after the dot. |
| `baseMeshes` | Optional original mesh names from older conversion recipes, such as `["WE0000_00"]`. All stock models for that character remain compatible. This list only limits other replacement models. |
| `baseWeapon` | Copy a stock weapon ID for the same character from the [catalog](WeaponCatalog.md#weapons-and-abilities). This selects the native progression template. |
| `attack`, `magicAttack` | Set absolute base values as integers from 0 through 9999. Omit either to inherit it. The template's level bonuses apply afterward. |
| `materiaSlots` | Optional fixed layout for regular Materia. Give both `linkedPairs` (0–3) and `single` (0–6). Each pair uses two slots. The total cannot exceed six. Omit this object to inherit the template's starting layout and level upgrades. |
| `ability` | Copy a [battle ability ID](weapon-catalog/Abilities.csv) for this character, including any suffix. Proficiency follows the selected ability. |
| `skills` | Supply 1–10 distinct [selectable skill IDs](weapon-catalog/Skills.csv) for this character. The array replaces the first entries of the template's unlock sequence in order. Later entries remain inherited. |
| `requiredItem` | Specify an inventory item ID that the player must possess. Checking possession consumes nothing. |
| `requiredStoryFlag` | Specify a native flag that must be set, such as `stfStory2250_CORLM_Ch07_Parent`. If both requirements are present, both must pass. |

The example gives six slots from level 1, arranged as two linked pairs and two singles. For three linked pairs use `"materiaSlots": { "linkedPairs": 3, "single": 0 }`. Two zeroes clear the regular slots. The summon slot and weapon skill slots are separate. An external override replaces the whole layout.

The first two skills unlock at weapon level 1. Each later position unlocks at the next level through level 9. A skill ID identifies the effect to copy. Its new position determines when it becomes available. A skill choice still requires an available skill slot. See [level progression](weapon-catalog/Progression.csv) for the stock bonuses and slot counts.

## Weapon variants

The following example gives Cloud one item called **Example Weapon** with two looks. Put the gameplay fields on the entry marked `equippable`. Both finishes use the same stats, skill choices, and level progression. Remove the opt-in for a purely cosmetic family.

```json
{
  "schemaVersion": 1,
  "weapons": [
    {
      "id": "example-weapon",
      "character": "cloud",
      "name": "Steel",
      "mesh": "/ExampleWeapon/Weapons/SK_Steel.SK_Steel",
      "family": "Example Weapon",
      "equippable": true,
      "attack": 28
    },
    {
      "id": "example-weapon-blue",
      "character": "cloud",
      "name": "Azure",
      "mesh": "/ExampleWeapon/Weapons/SK_Azure.SK_Azure",
      "family": "Example Weapon",
      "familyDefault": true
    }
  ]
}
```

- Dresscode finishes with the same name and character in a plugin group automatically. Converted stock recipes use the shared label before the generated `(WE0000_11)` suffix. Explicit family labels can group finishes across packs for the same character.
- Use one opt-in per family. If multiple entries opt in, the first registered one supplies the item identity, equipment model, gameplay fields, and unlock conditions. Changing `familyDefault` only affects browsing.
- An equipment family requires possession of its item. A finish can have additional item and story requirements. Cosmetic-only families evaluate each finish's own requirements. A single available finish appears directly in the list.
- The selected finish is saved by its original key. If an older equipped mod becomes cosmetic, retroFITS uses its look unless you already chose another appearance. The character's starter is the equipment fallback.

## Customize an installed weapon

Players and collections can add `End/Mods/.retroprofiles/ExampleWeapon.json` for `ExampleWeapon.uplugin`. Use the plugin filename without its extension, even when the containing folder has a different name. Each entry matches an existing weapon by character and either its registered `id` or its `mesh`. For a Dresscode weapon with no author profile, use the mesh path.

```json
{
  "schemaVersion": 1,
  "weapons": [
    {
      "match": { "character": "cloud", "id": "example-weapon" },
      "attack": 31,
      "requiredStoryFlag": "stfStory2250_CORLM_Ch07_Parent"
    }
  ]
}
```

This changes only the attack value and adds a story requirement. The Sleek Saber requirement from the author file still applies. A supplied `skills` array replaces the author's entire array. The rest of the progression comes from the template.

For a loose stock replacement on 1.005, find the generated plugin name in the recipe's mesh path. For example, `/Game/RetroFITS/RetroFITS_Weapon_0123456789abcdef/…` uses `.retroprofiles/RetroFITS_Weapon_0123456789abcdef.json`. Match the entry's character and ID from the recipe's `retroFITS.json`.

## Saves and compatibility

Rebirth builds the item list, equipment data, and skill index with the new weapons at startup. Restart after changing a pack or profile. Each modded weapon has its own inventory entry and skill choices. Its stats and available skills follow the character's weapon level. Wearing its skin alone keeps the current weapon's gameplay effects.

The party inventory has room for up to **76 extra weapons** across all characters. retroFITS reserves the first 52 slots for stock weapons and skips occupied slots. A character needs their starter weapon before receiving any extras. For optional unlocks, retroFITS checks both requirements in the field and remembers earned unlocks per save. Changing the requirements makes the game check them again.

The matching `.fits` sidecar stores the equipped weapon, appearance, and selected skill positions separately. Keep the plugin filename, weapon IDs, and skill order stable across updates. Back up `%LOCALAPPDATA%\retroFITS\ShopOwnership` with your saves before updating or downgrading. The game save uses the character's starter weapon as a fallback if you remove the mod. Older versions may skip sidecars that include the new `weaponItem` or `weaponSkills` fields.

## Validation

Use the [JSON schema](../retroFITS.schema.json). A file may include `outfits` alongside `weapons`. The older `weaponSkins` key remains an alias. Choose one weapon array per file, with up to 256 entries. The whole file must fit within 256 KiB.

If a weapon entry is invalid or a match is missing, ambiguous, or repeated, retroFITS skips that plugin's weapons and writes the reason to `%TEMP%\retroFITS.log`. This prevents a broken requirement from accidentally granting a locked weapon. Check the exact spelling and owner of every row ID. A valid-looking but nonexistent requirement may keep the weapon locked.
