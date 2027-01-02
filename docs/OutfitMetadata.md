# Outfit profiles

Authors can ship a UTF-8 `retroFITS.json` outfit profile beside the outfit's
`.uplugin`. Collection profiles and player overrides can extend that
profile from `End\Mods\.retroprofiles\<PluginName>.json`. For example,
use `End\Mods\.retroprofiles\ExampleJacket.json` for `ExampleJacket.uplugin`.
Both files use [retroFITS.schema.json](../retroFITS.schema.json).

retroFITS applies the bundled profile first, then the matching file in
`.retroprofiles`.

## Player overrides in reLink

Use **Options > Mods > retroFITS > Outfit Editor**, then pick a character
and an equippable FIT. This requires the matching builds with the V2
settings API. Older hosts retain the original preferences page.

- **Stats** has 12 percentage sliders from -90% to +100%. An authored
  value outside this range remains available as the default.
- **Materia** groups eight searchable slots into four pairs. **Linked** affects
  only the two slots above it. For example, put Magnify in slot 1, put Fire
  in slot 2, and turn on **Linked**. Reset the switch to inherit the FIT's
  pairing again. A rank-specific switch overrides the general setting.
  Choose a non-summon Materia and level, **Empty** to remove it, or the
  default to follow the authored rank. Each rank must have unique Materia.
  Empty slots keep their numbers. A pair activates only at ranks where
  both partners are present. Native Materia compatibility still applies.
  Pair **Elemental (Weapon)** with Fire to add fire damage to attacks,
  or **Elemental (Armor)** with Fire to reduce, nullify, or absorb fire
  damage at levels 1, 2, and 3 respectively. Turn on **Linked** in either case.
  An Elemental pair on real equipment takes priority on that side only.
- **Combat Passives** includes opening statuses and the documented
  [accessory effects](PlayerPassiveCatalog.md#outfit-editor-coverage).
- **Rarity & Progression** sets the starting rank from Common (1) to
  Legendary (5). Default preserves the authored starting rank, including
  family and mastered presets. Maximum Rank keeps the original number of
  upgrades by default. Select No upgrades or a cap through rank 5 to
  customize it. A cap below the starting rank leaves the FIT at its start.
  Each AP setting is the **additional** cost from the previous rank.
  A Rare FIT with costs of 25 and 50 reaches rank 4 at 25 AP and rank 5
  at 75 AP. Searchable cost presets range from 1 to 50,000 AP. Added
  steps use 500, 1,000, 2,000, and 4,000 AP by step unless overridden.
  Earned AP is preserved and evaluated against the new thresholds.
- **Rank N Materia** inside Rarity & Progression overrides the general
  Materia and links for that rank only. Higher ranks resume their own
  loadouts. Changing rarity or cap hides unreachable ranks and preserves
  their settings until reset. Inventory and the family's shared AP are
  unchanged.

Stats, Materia, links, and combat passives apply without restarting, including
resets and rank-specific Materia. Battle-start statuses trigger in the next
battle. Restart for rarity, maximum rank, and AP costs. Until then the current
rank plan determines which Materia are active.

Changes apply across saves and reLink loadouts. Only the equipped FIT supplies effects. Appearance
overrides remain cosmetic. Infantry helmet variants share a definition.
Imported FITs use stable outfit keys under the character.

Reset a row to inherit the profile again. Reset All inside a category
clears only that category, including its submenus. At the selected FIT
it clears all categories for that FIT. The bundled profile and `.retroprofiles` still
supply the defaults. Overrides are saved atomically in `retroFITS.outfits`
beside `retroFITS.ini` in `End/Binaries/Win64`. The editor leaves deployed
files and save slots untouched.

## Appearance or equipment

Modded outfits appear in **FITS → Outfit Appearance** and ordinary changing rooms by default. Set `"equippable": true` beside `match` or `registration` to include the outfit in the FITS equipment list and enable **Equip FIT** in changing rooms. Set the flag on each variant you want available as equipment. The appearance menu keeps all unlocked, visible variants. Vanilla outfits are unchanged.

An omitted flag inherits the previous layer, or defaults to false. An external profile can set `false` to disable the author's opt-in. Portraits, stats, and acquisition rules alone leave a mod cosmetic. Existing unlocks still apply. When a previously equipped mod becomes cosmetic, its appearance is retained if available and there is no separate override. The current equipment supplies all gameplay effects.

## Choose how to register the outfit

Zack and Sephiroth support Dresscode outfits and direct `mesh` or `actor` registrations. Use `zack` or `sephiroth` in `registration` and `match`. Their outfits are available in Materia & Equipment when the character is selectable. The guest characters use the main menu only. They also support cosmetic [weapon profiles](WeaponProfiles.md).

- **DressCode** uses the cooked DressCode registration. retroFITS reads it automatically, including its preview image and description.
- **Both** use the same cooked DressCode registration plus a profile entry with `match`. DressCode reads its registration and retroFITS adds the profile settings. The same pack can be installed for either loader.
- **retroFITS** uses a profile entry with `registration`. Ship the `.uplugin` and one cooked IoStore pack under `Content/Paks` with the mesh or actor and any portrait assets.

Tifa's jacket and portrait can be registered directly in a retroFITS-only profile.

```json
{
  "schemaVersion": 1,
  "outfits": [
    {
      "registration": {
        "character": "tifa",
        "name": "Example Jacket",
        "mesh": "/ExampleJacket/Models/SK_Jacket.SK_Jacket"
      },
      "portrait": "/ExampleJacket/UI/T_Jacket.T_Jacket",
      "description": "A jacket for magic-focused builds."
    }
  ]
}
```

Use `actor` with a cooked `EndPlayerCharacter` Blueprint when the outfit supplies its body and material pack through the Blueprint. When you specify both paths, retroFITS uses the actor. Use an Unreal object path, including the object name after the dot, for each asset. The first segment is typically the `.uplugin` filename stem.

A dual-support profile can add FITS effects to Tifa's existing `Example Jacket` registration.

```json
{
  "schemaVersion": 1,
  "outfits": [
    {
      "match": { "character": "tifa", "name": "Example Jacket" },
      "equippable": true,
      "description": "A jacket for magic-focused builds.",
      "rarity": 3,
      "stats": { "magic": { "percent": 10 }, "defense": { "percent": -5 } },
      "materia": [
        { "id": "M_SUP_002", "level": 2, "link": 1, "slot": "armor" },
        { "id": "M_MAG_004", "level": 2, "link": 1 }
      ]
    }
  ]
}
```

Match the name in the DressCode registration, before any suffix retroFITS
adds to disambiguate display names. When multiple outfits register the same
name for one character, add `"asset"` with the exact registered mesh or
Blueprint asset path. The matcher uses the original registration for both
legacy and current packs.

## Cait Sith and his moogle

Add `moogleMesh` beside `match` or `registration` to pair an outfit with a cooked skeletal mesh using Rebirth's `PC0008_00_Skeleton`. Use Cait's own mesh or actor for the outfit itself. The moogle follows the visible outfit, including temporary previews and **Match Equipped Outfit**. It has no separate picker entry or save key.

```json
{
  "schemaVersion": 1,
  "outfits": [
    {
      "match": { "character": "caitSith", "name": "Example Jacket" },
      "moogleMesh": "/ExampleJacket/Model/SK_Moogle.SK_Moogle"
    }
  ]
}
```

Omit the field to inherit an existing pairing. Set it to `null` to clear one. A missing or incompatible companion mesh falls back to the native moogle.

## Complete outfit sidecar example

Save this as `retroFITS.json` beside `ExampleJacket.uplugin`. It registers
Tifa's Example Jacket, selects a pose for its generated portrait, and sets its
starting rarity, stat modifiers, Materia, AP upgrades, and shop price.

```json
{
  "schemaVersion": 1,
  "outfits": [
    {
      "registration": {
        "character": "tifa",
        "name": "Example Jacket",
        "mesh": "/ExampleJacket/Models/SK_Jacket.SK_Jacket"
      },
      "equippable": true,
      "portraitPose": "Tifa-HandsOnHips-1.tsv",
      "description": "A lightweight jacket for magic-focused builds.",
      "rarity": 3,
      "stats": {
        "magic": { "percent": 10 },
        "defense": { "percent": -5 }
      },
      "materia": [
        { "id": "M_MAG_004", "level": 2 }
      ],
      "progression": [
        { "totalAp": 300, "materia": [{ "id": "M_MAG_004", "level": 3 }] },
        { "totalAp": 600 }
      ],
      "acquisition": {
        "shops": [
          { "id": "KALMT_WEAPON_000", "gil": 1500 }
        ]
      }
    }
  ]
}
```

Replace `mesh` with your outfit's cooked Unreal object path. Leave `portrait`
unset to use the generated portrait. Omit `acquisition` to make the outfit
available immediately. [Available portrait poses](#available-portrait-poses)

To override an existing outfit as a player, save the file as
`End/Mods/.retroprofiles/ExampleJacket.json` and replace the `registration`
block with `"match": { "character": "tifa", "name": "Example Jacket" }`.
Use the outfit's original registered name and the `.uplugin` filename stem for
the override filename.

## Generated portrait poses

Set `portraitPose` in an outfit entry in the author's `retroFITS.json` or in
`End/Mods/.retroprofiles/<PluginName>.json`. For an author entry that uses
`registration`, put `portraitPose` beside `registration`. This player override
gives Tifa's Example Jacket its own pose:

```json
{
  "schemaVersion": 1,
  "outfits": [
    {
      "match": { "character": "tifa", "name": "Example Jacket" },
      "portraitPose": "Tifa-ArmsCrossed-1.tsv"
    }
  ]
}
```

Use the full `.tsv` filename for a specific pose, `reference` for the model's
reference pose, or `random` to use the character's shuffled pose list. A player
override replaces the author's selection. Omit
the field to inherit it or use `"portraitPose": null` to return to the
character setting in `End/Mods/retroFITS-portraits.json`. If the specified pose
is missing from the character's library, retroFITS uses the character setting
and records a `poseWarning` in the portrait run's `benchmark.json`.

Setting `portraitPose` on a variant gives that variant its own generated
portrait. Included artwork and explicit `portrait` assets still take priority.
If the outfit already has a generated portrait, create an empty
`End/Mods/.retrofits-regenerate-portraits` file before restarting the game to
apply the new pose.

Vincent and Cid support portrait capture only. Register the outfit's cooked
skeletal mesh in the author's sidecar with the key `vincent` or `cid`.

### Available portrait poses

Expand a character to see their pose filenames and default outfit screenshots.
Copy the filename, including `.tsv`, into `portraitPose`. Select a preview to
open the larger image.

<details>
<summary>Aerith</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Aerith-ArmsCrossed-1.tsv` | <a href="images/portrait-poses/Aerith-ArmsCrossed-1.webp"><img src="images/portrait-poses/Aerith-ArmsCrossed-1.webp" alt="Aerith ArmsCrossed 1" width="144"></a> |
| `Aerith-Excited-1.tsv` | <a href="images/portrait-poses/Aerith-Excited-1.webp"><img src="images/portrait-poses/Aerith-Excited-1.webp" alt="Aerith Excited 1" width="144"></a> |
| `Aerith-Excited-2.tsv` | <a href="images/portrait-poses/Aerith-Excited-2.webp"><img src="images/portrait-poses/Aerith-Excited-2.webp" alt="Aerith Excited 2" width="144"></a> |
| `Aerith-FingerUp-1.tsv` | <a href="images/portrait-poses/Aerith-FingerUp-1.webp"><img src="images/portrait-poses/Aerith-FingerUp-1.webp" alt="Aerith FingerUp 1" width="144"></a> |
| `Aerith-HandOnHip-1.tsv` | <a href="images/portrait-poses/Aerith-HandOnHip-1.webp"><img src="images/portrait-poses/Aerith-HandOnHip-1.webp" alt="Aerith HandOnHip 1" width="144"></a> |
| `Aerith-HandOnHip-2.tsv` | <a href="images/portrait-poses/Aerith-HandOnHip-2.webp"><img src="images/portrait-poses/Aerith-HandOnHip-2.webp" alt="Aerith HandOnHip 2" width="144"></a> |
| `Aerith-HandsBehindBack-1.tsv` | <a href="images/portrait-poses/Aerith-HandsBehindBack-1.webp"><img src="images/portrait-poses/Aerith-HandsBehindBack-1.webp" alt="Aerith HandsBehindBack 1" width="144"></a> |
| `Aerith-HandsUp-1.tsv` | <a href="images/portrait-poses/Aerith-HandsUp-1.webp"><img src="images/portrait-poses/Aerith-HandsUp-1.webp" alt="Aerith HandsUp 1" width="144"></a> |
| `Aerith-HoldingHands-1.tsv` | <a href="images/portrait-poses/Aerith-HoldingHands-1.webp"><img src="images/portrait-poses/Aerith-HoldingHands-1.webp" alt="Aerith HoldingHands 1" width="144"></a> |
| `Aerith-LeanForward-1.tsv` | <a href="images/portrait-poses/Aerith-LeanForward-1.webp"><img src="images/portrait-poses/Aerith-LeanForward-1.webp" alt="Aerith LeanForward 1" width="144"></a> |
| `Aerith-LookingUp-1.tsv` | <a href="images/portrait-poses/Aerith-LookingUp-1.webp"><img src="images/portrait-poses/Aerith-LookingUp-1.webp" alt="Aerith LookingUp 1" width="144"></a> |
| `Aerith-LookingUpSmiling-1.tsv` | <a href="images/portrait-poses/Aerith-LookingUpSmiling-1.webp"><img src="images/portrait-poses/Aerith-LookingUpSmiling-1.webp" alt="Aerith LookingUpSmiling 1" width="144"></a> |
| `Aerith-Pouting-1.tsv` | <a href="images/portrait-poses/Aerith-Pouting-1.webp"><img src="images/portrait-poses/Aerith-Pouting-1.webp" alt="Aerith Pouting 1" width="144"></a> |
| `Aerith-Praying-1.tsv` | <a href="images/portrait-poses/Aerith-Praying-1.webp"><img src="images/portrait-poses/Aerith-Praying-1.webp" alt="Aerith Praying 1" width="144"></a> |
| `Aerith-Salute-1.tsv` | <a href="images/portrait-poses/Aerith-Salute-1.webp"><img src="images/portrait-poses/Aerith-Salute-1.webp" alt="Aerith Salute 1" width="144"></a> |

</details>

<details>
<summary>Barret</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Barret-ArmsDown-1.tsv` | <a href="images/portrait-poses/Barret-ArmsDown-1.webp"><img src="images/portrait-poses/Barret-ArmsDown-1.webp" alt="Barret ArmsDown 1" width="144"></a> |
| `Barret-ArmsForwardWideStance-1.tsv` | <a href="images/portrait-poses/Barret-ArmsForwardWideStance-1.webp"><img src="images/portrait-poses/Barret-ArmsForwardWideStance-1.webp" alt="Barret ArmsForwardWideStance 1" width="144"></a> |
| `Barret-BentKnees-1.tsv` | <a href="images/portrait-poses/Barret-BentKnees-1.webp"><img src="images/portrait-poses/Barret-BentKnees-1.webp" alt="Barret BentKnees 1" width="144"></a> |
| `Barret-HandHeldOut-1.tsv` | <a href="images/portrait-poses/Barret-HandHeldOut-1.webp"><img src="images/portrait-poses/Barret-HandHeldOut-1.webp" alt="Barret HandHeldOut 1" width="144"></a> |
| `Barret-MidStride-1.tsv` | <a href="images/portrait-poses/Barret-MidStride-1.webp"><img src="images/portrait-poses/Barret-MidStride-1.webp" alt="Barret MidStride 1" width="144"></a> |
| `Barret-ReachingAcrossChest-1.tsv` | <a href="images/portrait-poses/Barret-ReachingAcrossChest-1.webp"><img src="images/portrait-poses/Barret-ReachingAcrossChest-1.webp" alt="Barret ReachingAcrossChest 1" width="144"></a> |
| `Barret-SteppingForward-1.tsv` | <a href="images/portrait-poses/Barret-SteppingForward-1.webp"><img src="images/portrait-poses/Barret-SteppingForward-1.webp" alt="Barret SteppingForward 1" width="144"></a> |

</details>

<details>
<summary>Cait Sith</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `CaitSith-ArmsSpread-1.tsv` | <a href="images/portrait-poses/CaitSith-ArmsSpread-1.webp"><img src="images/portrait-poses/CaitSith-ArmsSpread-1.webp" alt="CaitSith ArmsSpread 1" width="144"></a> |
| `CaitSith-BowingArmsSpread-1.tsv` | <a href="images/portrait-poses/CaitSith-BowingArmsSpread-1.webp"><img src="images/portrait-poses/CaitSith-BowingArmsSpread-1.webp" alt="CaitSith BowingArmsSpread 1" width="144"></a> |
| `CaitSith-LeaningBack-1.tsv` | <a href="images/portrait-poses/CaitSith-LeaningBack-1.webp"><img src="images/portrait-poses/CaitSith-LeaningBack-1.webp" alt="CaitSith LeaningBack 1" width="144"></a> |
| `CaitSith-OneArmRaised-1.tsv` | <a href="images/portrait-poses/CaitSith-OneArmRaised-1.webp"><img src="images/portrait-poses/CaitSith-OneArmRaised-1.webp" alt="CaitSith OneArmRaised 1" width="144"></a> |
| `CaitSith-PalmsUp-1.tsv` | <a href="images/portrait-poses/CaitSith-PalmsUp-1.webp"><img src="images/portrait-poses/CaitSith-PalmsUp-1.webp" alt="CaitSith PalmsUp 1" width="144"></a> |
| `CaitSith-ReachingForward-1.tsv` | <a href="images/portrait-poses/CaitSith-ReachingForward-1.webp"><img src="images/portrait-poses/CaitSith-ReachingForward-1.webp" alt="CaitSith ReachingForward 1" width="144"></a> |
| `CaitSith-Shrugging-1.tsv` | <a href="images/portrait-poses/CaitSith-Shrugging-1.webp"><img src="images/portrait-poses/CaitSith-Shrugging-1.webp" alt="CaitSith Shrugging 1" width="144"></a> |

</details>

<details>
<summary>Cid</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Cid-ArmsDown-1.tsv` | <a href="images/portrait-poses/Cid-ArmsDown-1.webp"><img src="images/portrait-poses/Cid-ArmsDown-1.webp" alt="Cid ArmsDown 1" width="144"></a> |
| `Cid-HandsOnHips-1.tsv` | <a href="images/portrait-poses/Cid-HandsOnHips-1.webp"><img src="images/portrait-poses/Cid-HandsOnHips-1.webp" alt="Cid HandsOnHips 1" width="144"></a> |
| `Cid-OneHandRaised-1.tsv` | <a href="images/portrait-poses/Cid-OneHandRaised-1.webp"><img src="images/portrait-poses/Cid-OneHandRaised-1.webp" alt="Cid OneHandRaised 1" width="144"></a> |
| `Cid-PalmsUp-1.tsv` | <a href="images/portrait-poses/Cid-PalmsUp-1.webp"><img src="images/portrait-poses/Cid-PalmsUp-1.webp" alt="Cid PalmsUp 1" width="144"></a> |

</details>

<details>
<summary>Cloud</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Cloud-ArmsCrossed-1.tsv` | <a href="images/portrait-poses/Cloud-ArmsCrossed-1.webp"><img src="images/portrait-poses/Cloud-ArmsCrossed-1.webp" alt="Cloud ArmsCrossed 1" width="144"></a> |
| `Cloud-ArmsCrossed-2.tsv` | <a href="images/portrait-poses/Cloud-ArmsCrossed-2.webp"><img src="images/portrait-poses/Cloud-ArmsCrossed-2.webp" alt="Cloud ArmsCrossed 2" width="144"></a> |
| `Cloud-ArmsCrossed-3.tsv` | <a href="images/portrait-poses/Cloud-ArmsCrossed-3.webp"><img src="images/portrait-poses/Cloud-ArmsCrossed-3.webp" alt="Cloud ArmsCrossed 3" width="144"></a> |
| `Cloud-Determined-1.tsv` | <a href="images/portrait-poses/Cloud-Determined-1.webp"><img src="images/portrait-poses/Cloud-Determined-1.webp" alt="Cloud Determined 1" width="144"></a> |
| `Cloud-GrabbingSword-1.tsv` | <a href="images/portrait-poses/Cloud-GrabbingSword-1.webp"><img src="images/portrait-poses/Cloud-GrabbingSword-1.webp" alt="Cloud GrabbingSword 1" width="144"></a> |
| `Cloud-HandOnHip-1.tsv` | <a href="images/portrait-poses/Cloud-HandOnHip-1.webp"><img src="images/portrait-poses/Cloud-HandOnHip-1.webp" alt="Cloud HandOnHip 1" width="144"></a> |
| `Cloud-HandOnHip-2.tsv` | <a href="images/portrait-poses/Cloud-HandOnHip-2.webp"><img src="images/portrait-poses/Cloud-HandOnHip-2.webp" alt="Cloud HandOnHip 2" width="144"></a> |
| `Cloud-HandsOnHips-1.tsv` | <a href="images/portrait-poses/Cloud-HandsOnHips-1.webp"><img src="images/portrait-poses/Cloud-HandsOnHips-1.webp" alt="Cloud HandsOnHips 1" width="144"></a> |
| `Cloud-HandsOnHips-2.tsv` | <a href="images/portrait-poses/Cloud-HandsOnHips-2.webp"><img src="images/portrait-poses/Cloud-HandsOnHips-2.webp" alt="Cloud HandsOnHips 2" width="144"></a> |
| `Cloud-HoldingArm-1.tsv` | <a href="images/portrait-poses/Cloud-HoldingArm-1.webp"><img src="images/portrait-poses/Cloud-HoldingArm-1.webp" alt="Cloud HoldingArm 1" width="144"></a> |
| `Cloud-HoldingArm-2.tsv` | <a href="images/portrait-poses/Cloud-HoldingArm-2.webp"><img src="images/portrait-poses/Cloud-HoldingArm-2.webp" alt="Cloud HoldingArm 2" width="144"></a> |
| `Cloud-LookingForward-1.tsv` | <a href="images/portrait-poses/Cloud-LookingForward-1.webp"><img src="images/portrait-poses/Cloud-LookingForward-1.webp" alt="Cloud LookingForward 1" width="144"></a> |
| `Cloud-LookingUp-1.tsv` | <a href="images/portrait-poses/Cloud-LookingUp-1.webp"><img src="images/portrait-poses/Cloud-LookingUp-1.webp" alt="Cloud LookingUp 1" width="144"></a> |
| `Cloud-RubbingHead-1.tsv` | <a href="images/portrait-poses/Cloud-RubbingHead-1.webp"><img src="images/portrait-poses/Cloud-RubbingHead-1.webp" alt="Cloud RubbingHead 1" width="144"></a> |
| `Cloud-SideLook-1.tsv` | <a href="images/portrait-poses/Cloud-SideLook-1.webp"><img src="images/portrait-poses/Cloud-SideLook-1.webp" alt="Cloud SideLook 1" width="144"></a> |

</details>

<details>
<summary>Red XIII</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `RedXIII-FrontPawExtended-1.tsv` | <a href="images/portrait-poses/RedXIII-FrontPawExtended-1.webp"><img src="images/portrait-poses/RedXIII-FrontPawExtended-1.webp" alt="RedXIII FrontPawExtended 1" width="144"></a> |
| `RedXIII-Howl-1.tsv` | <a href="images/portrait-poses/RedXIII-Howl-1.webp"><img src="images/portrait-poses/RedXIII-Howl-1.webp" alt="RedXIII Howl 1" width="144"></a> |
| `RedXIII-LowLunge-1.tsv` | <a href="images/portrait-poses/RedXIII-LowLunge-1.webp"><img src="images/portrait-poses/RedXIII-LowLunge-1.webp" alt="RedXIII LowLunge 1" width="144"></a> |
| `RedXIII-LowStance-1.tsv` | <a href="images/portrait-poses/RedXIII-LowStance-1.webp"><img src="images/portrait-poses/RedXIII-LowStance-1.webp" alt="RedXIII LowStance 1" width="144"></a> |
| `RedXIII-LowStance-2.tsv` | <a href="images/portrait-poses/RedXIII-LowStance-2.webp"><img src="images/portrait-poses/RedXIII-LowStance-2.webp" alt="RedXIII LowStance 2" width="144"></a> |
| `RedXIII-WideStance-1.tsv` | <a href="images/portrait-poses/RedXIII-WideStance-1.webp"><img src="images/portrait-poses/RedXIII-WideStance-1.webp" alt="RedXIII WideStance 1" width="144"></a> |

</details>

<details>
<summary>Sephiroth</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Sephiroth-ArmOut-1.tsv` | <a href="images/portrait-poses/Sephiroth-ArmOut-1.webp"><img src="images/portrait-poses/Sephiroth-ArmOut-1.webp" alt="Sephiroth ArmOut 1" width="144"></a> |
| `Sephiroth-ArmsDown-1.tsv` | <a href="images/portrait-poses/Sephiroth-ArmsDown-1.webp"><img src="images/portrait-poses/Sephiroth-ArmsDown-1.webp" alt="Sephiroth ArmsDown 1" width="144"></a> |
| `Sephiroth-ArmsDown-2.tsv` | <a href="images/portrait-poses/Sephiroth-ArmsDown-2.webp"><img src="images/portrait-poses/Sephiroth-ArmsDown-2.webp" alt="Sephiroth ArmsDown 2" width="144"></a> |

</details>

<details>
<summary>Tifa</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Tifa-ArmsBehindBackSideways-1.tsv` | <a href="images/portrait-poses/Tifa-ArmsBehindBackSideways-1.webp"><img src="images/portrait-poses/Tifa-ArmsBehindBackSideways-1.webp" alt="Tifa ArmsBehindBackSideways 1" width="144"></a> |
| `Tifa-ArmsBehindBackSideways-2.tsv` | <a href="images/portrait-poses/Tifa-ArmsBehindBackSideways-2.webp"><img src="images/portrait-poses/Tifa-ArmsBehindBackSideways-2.webp" alt="Tifa ArmsBehindBackSideways 2" width="144"></a> |
| `Tifa-ArmsBehindBackSmile-1.tsv` | <a href="images/portrait-poses/Tifa-ArmsBehindBackSmile-1.webp"><img src="images/portrait-poses/Tifa-ArmsBehindBackSmile-1.webp" alt="Tifa ArmsBehindBackSmile 1" width="144"></a> |
| `Tifa-ArmsCinched-1.tsv` | <a href="images/portrait-poses/Tifa-ArmsCinched-1.webp"><img src="images/portrait-poses/Tifa-ArmsCinched-1.webp" alt="Tifa ArmsCinched 1" width="144"></a> |
| `Tifa-ArmsCrossed-1.tsv` | <a href="images/portrait-poses/Tifa-ArmsCrossed-1.webp"><img src="images/portrait-poses/Tifa-ArmsCrossed-1.webp" alt="Tifa ArmsCrossed 1" width="144"></a> |
| `Tifa-ArmsDown-1.tsv` | <a href="images/portrait-poses/Tifa-ArmsDown-1.webp"><img src="images/portrait-poses/Tifa-ArmsDown-1.webp" alt="Tifa ArmsDown 1" width="144"></a> |
| `Tifa-ArmsOutstretched-1.tsv` | <a href="images/portrait-poses/Tifa-ArmsOutstretched-1.webp"><img src="images/portrait-poses/Tifa-ArmsOutstretched-1.webp" alt="Tifa ArmsOutstretched 1" width="144"></a> |
| `Tifa-BattleIdle-1.tsv` | <a href="images/portrait-poses/Tifa-BattleIdle-1.webp"><img src="images/portrait-poses/Tifa-BattleIdle-1.webp" alt="Tifa BattleIdle 1" width="144"></a> |
| `Tifa-BattleIdle-2.tsv` | <a href="images/portrait-poses/Tifa-BattleIdle-2.webp"><img src="images/portrait-poses/Tifa-BattleIdle-2.webp" alt="Tifa BattleIdle 2" width="144"></a> |
| `Tifa-Clapping-1.tsv` | <a href="images/portrait-poses/Tifa-Clapping-1.webp"><img src="images/portrait-poses/Tifa-Clapping-1.webp" alt="Tifa Clapping 1" width="144"></a> |
| `Tifa-HandOnHip-1.tsv` | <a href="images/portrait-poses/Tifa-HandOnHip-1.webp"><img src="images/portrait-poses/Tifa-HandOnHip-1.webp" alt="Tifa HandOnHip 1" width="144"></a> |
| `Tifa-HandsOnHips-1.tsv` | <a href="images/portrait-poses/Tifa-HandsOnHips-1.webp"><img src="images/portrait-poses/Tifa-HandsOnHips-1.webp" alt="Tifa HandsOnHips 1" width="144"></a> |
| `Tifa-HandsOnHips-2.tsv` | <a href="images/portrait-poses/Tifa-HandsOnHips-2.webp"><img src="images/portrait-poses/Tifa-HandsOnHips-2.webp" alt="Tifa HandsOnHips 2" width="144"></a> |
| `Tifa-HandsOnSkirt-1.tsv` | <a href="images/portrait-poses/Tifa-HandsOnSkirt-1.webp"><img src="images/portrait-poses/Tifa-HandsOnSkirt-1.webp" alt="Tifa HandsOnSkirt 1" width="144"></a> |
| `Tifa-HandToChest-1.tsv` | <a href="images/portrait-poses/Tifa-HandToChest-1.webp"><img src="images/portrait-poses/Tifa-HandToChest-1.webp" alt="Tifa HandToChest 1" width="144"></a> |
| `Tifa-LeanForward-1.tsv` | <a href="images/portrait-poses/Tifa-LeanForward-1.webp"><img src="images/portrait-poses/Tifa-LeanForward-1.webp" alt="Tifa LeanForward 1" width="144"></a> |
| `Tifa-ReachingToArm-1.tsv` | <a href="images/portrait-poses/Tifa-ReachingToArm-1.webp"><img src="images/portrait-poses/Tifa-ReachingToArm-1.webp" alt="Tifa ReachingToArm 1" width="144"></a> |
| `Tifa-SideGlance-1.tsv` | <a href="images/portrait-poses/Tifa-SideGlance-1.webp"><img src="images/portrait-poses/Tifa-SideGlance-1.webp" alt="Tifa SideGlance 1" width="144"></a> |
| `Tifa-SidewaysSmile-1.tsv` | <a href="images/portrait-poses/Tifa-SidewaysSmile-1.webp"><img src="images/portrait-poses/Tifa-SidewaysSmile-1.webp" alt="Tifa SidewaysSmile 1" width="144"></a> |
| `Tifa-ThumbsUp-1.tsv` | <a href="images/portrait-poses/Tifa-ThumbsUp-1.webp"><img src="images/portrait-poses/Tifa-ThumbsUp-1.webp" alt="Tifa ThumbsUp 1" width="144"></a> |

</details>

<details>
<summary>Vincent</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Vincent-ArmsDown-1.tsv` | <a href="images/portrait-poses/Vincent-ArmsDown-1.webp"><img src="images/portrait-poses/Vincent-ArmsDown-1.webp" alt="Vincent ArmsDown 1" width="144"></a> |

</details>

<details>
<summary>Yuffie</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Yuffie-ArmsDown-1.tsv` | <a href="images/portrait-poses/Yuffie-ArmsDown-1.webp"><img src="images/portrait-poses/Yuffie-ArmsDown-1.webp" alt="Yuffie ArmsDown 1" width="144"></a> |
| `Yuffie-FistRaised-1.tsv` | <a href="images/portrait-poses/Yuffie-FistRaised-1.webp"><img src="images/portrait-poses/Yuffie-FistRaised-1.webp" alt="Yuffie FistRaised 1" width="144"></a> |
| `Yuffie-HandOnHip-1.tsv` | <a href="images/portrait-poses/Yuffie-HandOnHip-1.webp"><img src="images/portrait-poses/Yuffie-HandOnHip-1.webp" alt="Yuffie HandOnHip 1" width="144"></a> |
| `Yuffie-MidStride-1.tsv` | <a href="images/portrait-poses/Yuffie-MidStride-1.webp"><img src="images/portrait-poses/Yuffie-MidStride-1.webp" alt="Yuffie MidStride 1" width="144"></a> |
| `Yuffie-PalmsUp-1.tsv` | <a href="images/portrait-poses/Yuffie-PalmsUp-1.webp"><img src="images/portrait-poses/Yuffie-PalmsUp-1.webp" alt="Yuffie PalmsUp 1" width="144"></a> |
| `Yuffie-Shrugging-1.tsv` | <a href="images/portrait-poses/Yuffie-Shrugging-1.webp"><img src="images/portrait-poses/Yuffie-Shrugging-1.webp" alt="Yuffie Shrugging 1" width="144"></a> |
| `Yuffie-Shrugging-2.tsv` | <a href="images/portrait-poses/Yuffie-Shrugging-2.webp"><img src="images/portrait-poses/Yuffie-Shrugging-2.webp" alt="Yuffie Shrugging 2" width="144"></a> |

</details>

<details>
<summary>Zack</summary>

| Pose filename | Default outfit screenshot |
| --- | --- |
| `Zack-ArmsDown-1.tsv` | <a href="images/portrait-poses/Zack-ArmsDown-1.webp"><img src="images/portrait-poses/Zack-ArmsDown-1.webp" alt="Zack ArmsDown 1" width="144"></a> |
| `Zack-HandsOnHips-1.tsv` | <a href="images/portrait-poses/Zack-HandsOnHips-1.webp"><img src="images/portrait-poses/Zack-HandsOnHips-1.webp" alt="Zack HandsOnHips 1" width="144"></a> |
| `Zack-HandsOnHips-2.tsv` | <a href="images/portrait-poses/Zack-HandsOnHips-2.webp"><img src="images/portrait-poses/Zack-HandsOnHips-2.webp" alt="Zack HandsOnHips 2" width="144"></a> |

</details>

## Portraits and effects

To capture custom artwork, you can use rePoser, a Windows tool for posing
characters and capturing in-game portraits in FINAL FANTASY VII REBIRTH.
[rePoser guide](https://github.com/SkylerWallace/rePoser/blob/main/rePoser.md)

For `portrait`, use the cooked object path of a `Texture2D` or `PaperSprite`. When the field is omitted, retroFITS uses the DressCode registration's preview image or the previous profile layer's portrait. Use `"portrait": null` to hide it. Player overrides use `match` for both kinds of registration and can also override or clear portraits. If an outfit supports both loaders, set the preview image in the DressCode registration to make it available in DressCode.

An optional `shopPortrait` uses the same cooked asset path format for the shop
detail preview only. When absent, null, or unavailable, the normal `portrait`
is used; if neither can be loaded, the native shop icon is retained. Omitting
the key in a player override preserves the author's setting, while
`"shopPortrait": null` clears it. Equipment and changing-room previews still
use `portrait` exclusively.

FITS use the whole-number percentage written in the profile. Five-point
increments are a balancing guideline. The preview applies the percentage to
the current stat and rounds the resulting stat to the nearest whole number.
The `maxHP` and `maxMP` modifiers appear in FITS Info.
Use `strength` and `magic` for offensive modifiers. The older `attack` and
`magicAttack` keys map to those stats when the corresponding new key is absent.

Set `displayName` to override the picker and shop label. Keep using the
original cooked name and asset in `match`. Set `hidden` to `true` for
variants you want to omit from the picker and shops. Player overrides can
restore an entry with `"hidden": false` and restore its default label with
`"displayName": null`.

Earlier profiles can still use a bare number or a `flat` field. The loader
interprets those numbers as percentages. When both fields are present,
`percent` takes precedence. A player override replaces the specified stat.
Use zero to clear one stat or `"stats": null` to clear all stats. The player
materia array replaces the author's entire array. An empty array clears it.
An empty description clears the description. Omitted fields inherit, including the description from a DressCode registration.
Restart the game after changing files. Invalid layers are ignored as a unit
and reported in `%TEMP%\retroFITS.log`.

Set `rarity` to an integer from 1 to 5 for Common, Uncommon, Rare, Epic,
or Legendary. FITS Info shows the rarity name and five stars filled up to
that rank, including when modifiers are disabled. Omit the field to inherit
the prior value or use `"rarity": null` in an override to clear it. Outfits
without a rarity value have no rarity display.

Highlight any FIT to open the detail panel. Vanilla outfits use their
changing-room portraits. FITS Info lists the signed modifiers and fixed
materia. The Attributes panel shows projected values in the game's comparison
colors. The filled stars in FITS Info indicate each fixed materia's level. If the panel is unavailable,
a confirmation dialog presents the same details. Equip the FIT and enable
modifiers to apply its effects. The metadata layer makes no
changes to vanilla inventory, materia slots, or saved games. Existing pack files and their compatibility
caches remain independent from the metadata.

Use the native `Resident/Materia` row ID for fixed materia. For example,
`M_MAG_004` is Fire Materia. The earlier `Fire` example still resolves to the
same row. The text panel uses the game's localized names, descriptions,
and level limits where it recognizes an ID.

To link materia, give exactly two entries the same `link` number from 1
through 4. Omit `link` for an unlinked slot. A player replacing the materia
array can define new pairs. Link assignments are visible in FITS Info and
part of the outfit preview. Alternate vanilla FITS have built-in presets,
including Barret's linked rank 2 pair.

Only Elemental (`M_SUP_002`) accepts `slot`. Set it to `"weapon"` (the
default) or `"armor"` on the support Materia. The partner can be Fire,
Ice, Lightning, Wind, Fire and Ice, or Lightning and Wind. Either order
works. The same rules apply in a rank's `materia` array. The FIT uses a
temporary pair during stat calculation and leaves equipped sockets alone.

The equipment menu shows an **Enable Modifiers** or **Disable Modifiers**
prompt while FITS is focused. The setting applies to all outfits for the
current character. Saving the game records these settings in the local FITS
sidecar for that save snapshot, alongside shop ownership. Modifiers default
to enabled on a new game and on saves without modifier settings.

## Battle passives

Set `"passives": { "regenOnBattleStart": true, "autoLife": true }` to grant
Regen and Auto-Life at the start of each battle. Auto-Life revives the wearer
once per battle. An override replaces the entire `passives` object. Omit it
to inherit the existing settings or use `null` to clear them. See the
[battle status catalog](BattleStatusCatalog.md) for the native row IDs.

Use `"passives": {"effects": ["protectiveBoots", "tarotCards", "chocokingsCape"]}`
for a set of accessory effects. See the `passives.effects` enumeration in
[the schema](../retroFITS.schema.json) for accepted IDs.

## Outfit families

Give variants of the same character the same `family` string to define a
group. For example, two registrations can share `"family": "Infantry Uniform"`
and use `displayName` values of `Helmet On` and `Helmet Off`. The family label
is case-sensitive. The first imported member supplies the family's base stats,
Materia, and starting rank. Other variants inherit unspecified stats and
Materia. Set `stats` to `null` to clear all inherited stat modifiers or
`materia` to `[]` to remove inherited Materia. Acquisition stays per variant.
The family shares one AP total and uses the progression defined on its base
entry. A progression field on another family member has no effect.

Set `"familyDefault": true` on one variant to use it for the family
preview when no member is currently equipped. If the preferred
variant is hidden or locked, the first available member is used. This setting
does not change the family's base stats, ownership key, or AP progression.

All sort modes use the same Dresscode group names. The menu checks the
string `GroupKey` in `AdditionalData.CustomData`, the `FriendlyName` in
`DA_ModMetaData`, the plugin descriptor's `FriendlyName`, and the plugin
filename without its extension, in that order. Underscores are preserved.
Explicit profile families, including `"family": null`, and standalone
`displayName` overrides take priority. Inside a group, each variant keeps
its own name. **Outfit Sort → Dresscode** preserves the cooked **Character
Data** array order even when a later slot supplies the preview.

Only unlocked, visible candidates can form a group. If just one variant is
available, it stays a standalone row. Player overrides can omit `family` to
inherit it or set it to `null` to remove the outfit from its family. In
Materia & Equipment, select the family to open its variant list. Back
returns to the family row. The submenu is pending in-game verification.

## AP progression

`progression` defines successive upgrades after the starting rank. Common,
Uncommon, Rare, Epic, and Legendary start at ranks 1 through 5 respectively.
An outfit without rarity starts at rank 1 for progression. Each array entry
adds one rank, up to rank 5. Each `totalAp` is a positive cumulative threshold
and must be greater than the previous threshold.

An imported FIT without defined progression shows **AP MAX** and keeps its
starting rank. It still banks battle AP in the retroFITS save sidecar. If a
profile later defines progression for the same outfit or family identity,
its saved AP counts toward the new ranks. Built-in FITs can define their
schedule in code. A rank-up without a Materia list carries forward the
previous list.

For a Common outfit, this example defines rank 2 at 100 AP, rank 3 at 300 AP,
and rank 4 at 600 AP.

```json
"progression": [
  { "totalAp": 100, "materia": [{ "id": "M_MAG_004", "level": 2 }] },
  { "totalAp": 300 },
  { "totalAp": 600, "materia": [] }
]
```

A rank's `materia` replaces the entire active list. Omit it to carry forward
the previous list or use `[]` to remove all Materia. The top-level `materia`
applies at the starting rank. Stats and rarity stay fixed as rank increases.
Player overrides can replace the progression array or clear it with `null`.
If an override changes rarity, the resulting progression must still fit
within rank 5. FITS Info derives the stars and Materia preview from AP in
the local retroFITS save sidecar. Imported FIT progress uses the same
character and asset identity as shop ownership, so an unavailable pack's AP
can be restored when the same outfit returns. Copy the sidecar with the save
to carry FIT AP to another installation. The sidecar key uses the native
save name and snapshot hash. Older snapshot-only sidecars remain readable.
FITS earn AP from the native battle reward. Applying rank-specific Materia
upgrades to live effects is pending.

## Changing rooms and Beachwear

Ordinary changing rooms show unlocked, visible outfits. Confirm a portrait
to choose a variant, use it as an appearance, or customize its modular parts.
Only variants with `"equippable": true` can be equipped as FITS.
During the Costa del Sol story the Beachwear list requires both
`"equippable": true` and a matching group for Cloud, Tifa, or Aerith.

Set `"beachwear": 1` or `"beachwear": 2` on a `match` or
`registration` entry to give the outfit a Costa del Sol matching group.
Give Cloud's outfit and the corresponding Tifa or Aerith outfit the same
number to make them a match. Omit the field to inherit it from the author's
profile or set it to `null` in a player override to clear the group.

| Group | Cloud | Tifa | Aerith |
| --- | --- | --- | --- |
| 1 | Ocean Chocobo | Majestic Glamour | Floral Delight |
| 2 | Wild Surf | Shining Spirit | Pink Mermaid |

Selecting modded Beachwear uses the corresponding vanilla outfit for
the story's matching check. The custom appearance is stored in the retroFITS
sidecar for the save slot.

## Modular appearance

FITS reads authored wardrobe settings from the installed outfit's cooked RML configuration and companion Blueprint defaults. Supported settings include material-slot toggles and palettes for meshes listed by the author. FITS applies those choices directly, and palettes follow the pack's order.

For automatic visibility controls, use matching keys in `DA_ModConfig.ModConfiguration` and the `ModActor` default `SlotToggles` map. Both `Name` and `String` keys are supported. Each value is a zero-based material index on the target mesh. FITS accepts short names in `WhitelistMeshNames` or full object paths in a string array ending in `MeshPaths` (for example, `JacketMeshPaths`). Full paths must belong to the outfit plugin. Both `MetaData/DA_ModConfig` and `Metadata/DA_ModConfig` are recognized. Variants listed by the same controller share saved settings.

Add a `modular` object to an outfit entry to choose which slots appear or give them custom labels. Each option specifies a stable `id`, a display `label`, and the cooked mesh's material slot name in `slot`. An option with no `materials` is a Shown/Hidden toggle. To offer a palette, give each material an `id`, a `label`, and its cooked object path in `asset`. Put the default material first. A mesh slot supplies its name and current material. A palette also needs the list of alternate materials.

The `modular.id` and option IDs identify saved selections in `retroFITS.ini`. Reuse these IDs across variants when they share the same choices. Keep material IDs stable when adding or reordering colors. A profile can use `"modular": null` to disable customization. The settings affect appearance and leave FIT ownership and equipment effects to the outfit's existing profile.

Both **FITS** and **Outfit Appearance** use the same families, variants, and modular settings. Confirm a Shown/Hidden row to toggle the part in place. Confirm a palette to open its choices, move through the list to preview, and use Back to restore the committed value. These settings apply to the visible model. An appearance override leaves the equipped FIT's progression, Materia, and modifiers intact. **Match Equipped Outfit** clears the override for that character.

retroFITS applies appearance settings to the gameplay model as its field outfit finishes loading. The optional `competingController` property identifies a Blueprint actor from the same outfit mount whose tick would otherwise reapply the original pack's appearance. Omit it for packs without their own wardrobe controller.

Each mapping requires a supported native binding and the specified mesh slot. An unresolved binding disables modular controls for that game build.

## Acquisition

Add an optional `acquisition` object to an outfit entry. IDs come from [the acquisition catalog](AcquisitionCatalog.md). Use the chest’s Placement ID from the catalog. The legacy location/placement form is also accepted when the location matches. retroFITS resolves both forms to the same chest when the profile loads. All sources are alternatives for the same FIT. A player override replaces the complete acquisition object. Omit it to inherit the existing rules. Use `null` or an empty object to make the FIT immediately available.

```json
{
  "acquisition": {
    "chests": [
      "obl1230_Treasure_1"
    ],
    "shops": [
      { "id": "KALMT_WEAPON_000", "gil": 1500 }
    ],
    "quests": [
      "Quest01",
      "Quest02"
    ]
  }
}
```

Quest eligibility is checked when the FITS list opens or switches characters. This includes quests completed before the mod was installed when their native completion or history flag is set. When a quest completion unlocks a FIT for the first time, retroFITS queues an “Obtained … FIT” pickup notification with its artwork. Chest eligibility reads the game’s saved opened state, so chests opened before installing retroFITS also qualify.

At configured gil shops, FITS appear under **Buy → All Products** alongside the regular stock. Select an outfit to buy one copy through the shop’s checkout. A shop ID written as a string uses a price of 1,000 gil. Use `id` and `gil` to set a different price. Each shop ID can appear once per outfit.

A purchased FIT becomes available in Materia & Equipment for its character. Any acquisition source unlocks the same FIT, and acquired FITS are removed from shop offers. Shop ownership follows the game save and is stored locally in `%LOCALAPPDATA%\retroFITS\ShopOwnership`.

<a id="weapon-skins"></a>

## Weapons and appearances

retroFITS discovers skeletal meshes declared in cooked Dresscode Weapon registrations in `End/Mods`. It uses the registered character and display name and converts the mesh format to the running game version when needed. The pack author is responsible for supplying a compatible weapon rig, including the bone hierarchy and skin weights.

Compatible Tifa glove skins use the stock glove preview pose.

To correct joint ordering in a compatible rig, generate a recipe with [`prepare_weapon_rig.py`](../profiles/collection/prepare_weapon_rig.py). Supply the source archive and mesh paths, and a reference archive and mesh path. The tool matches shared bones by name and verifies their hierarchy. Install the recipe as `End/Mods/.rigrules/<plugin>.rfrig`, where `<plugin>` is the filename stem of the mod's `.uplugin` descriptor. retroFITS applies the recipe to matching mesh hashes in its generated cache. A single recipe can cover multiple mesh variants in the same plugin.

For weapons, see [weapon profiles](WeaponProfiles.md) and the [weapon skill and ability catalog](WeaponCatalog.md). Use `weapons` to register equipment or customize a Dresscode entry for the same character and mesh. Existing `weaponSkins` profiles still work. A weapon-only profile can omit `outfits`.

```json
{
  "schemaVersion": 1,
  "weapons": [
    {
      "id": "example-weapon",
      "character": "cloud",
      "name": "Example Weapon",
      "equippable": true,
      "mesh": "/ExampleWeapon/Weapons/SK_ExampleWeapon.SK_ExampleWeapon"
    }
  ]
}
```

This example inherits the Buster Sword's progression. Use a stable `id` per character and plugin. The equipped weapon and the selected appearance are saved separately.

In **Materia & Equipment**, choose **Weapon** to equip an item. Choose **Weapon Appearance** after the equipment entries to change only the model. **Match Equipped Weapon** restores the equipped item's own appearance.

On 1.005, a loose weapon replacement can also use a stock conversion recipe. Run `profiles/collection/prepare_stock_weapon.py` on its IoStore container or Vortex deployment folder and use `End/Mods/.stockweapons` as the output. The helper uses FFVII Rebirth Mesh Patcher and a local Oodle DLL. At startup retroFITS matches the recipe to the source archive and mounts its assets at separate paths. Each recipe specifies compatible stock meshes for the appearance picker.
