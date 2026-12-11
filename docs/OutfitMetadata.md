# Outfit profiles

Authors can ship a UTF-8 `retroFITS.json` outfit profile beside the outfit's
`.uplugin`. Collection profiles and player overrides can extend that
profile from `End\Mods\.retroprofiles\<PluginName>.json`. For example,
use `End\Mods\.retroprofiles\ExampleJacket.json` for `ExampleJacket.uplugin`.
Both files use [retroFITS.schema.json](../retroFITS.schema.json).

retroFITS applies the bundled profile first, then the matching file in
`.retroprofiles`.

## Choose how to register the outfit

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
      "description": "A jacket for magic-focused builds.",
      "rarity": 3,
      "stats": { "magic": { "percent": 10 }, "defense": { "percent": -5 } },
      "materia": [
        { "id": "M_SUP_002", "level": 2, "link": 1 },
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
      "portraitPose": "pose-tifa-crossed-arms.tsv"
    }
  ]
}
```

Use the full `.tsv` filename from the outfit character's folder in the
[bundled pose library](../tools/in-game-portraits/headless/data/poses),
`reference` for the model's reference pose, or `random` to use the character's
shuffled pose list. A player override replaces the author's selection. Omit
the field to inherit it or use `"portraitPose": null` to return to the
character setting in `End/Mods/retroFITS-portraits.json`. If the specified pose
is missing from the character's library, retroFITS uses the character setting
and records a `poseWarning` in the portrait run's `benchmark.json`.

Setting `portraitPose` on a variant gives that variant its own generated
portrait. Included artwork and explicit `portrait` assets still take priority.
If the outfit already has a generated portrait, create an empty
`End/Mods/.retrofits-regenerate-portraits` file before restarting the game to
apply the new pose.

## Portraits and effects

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
a confirmation dialog presents the same details. These values are a preview
until gameplay application is available. The metadata layer makes no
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

The equipment menu shows an **Enable Modifiers** or **Disable Modifiers**
prompt while FITS is focused. The setting applies to all outfits for the
current character. Saving the game records these settings in the local FITS
sidecar for that save snapshot, alongside shop ownership. Modifiers default
to enabled on a new game and on saves without modifier settings.

## Battle passives

`"passives": { "regenOnBattleStart": true, "autoLife": true }` declares the
planned Bandaged Coat effects. An override replaces the object as a whole.
Omit it to inherit or use `null` to clear both settings. The parser accepts
this metadata now. Applying these effects in battle is pending. See the
[battle status catalog](BattleStatusCatalog.md) for the native row IDs.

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

Set `"familyDefault": true` on one variant to display it first and use it
for the family preview when no member is currently equipped. If the preferred
variant is hidden or locked, the first available member is used. This setting
does not change the family's base stats, ownership key, or AP progression.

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

Unlocked, visible modded outfits appear for their character in the vanilla
changing room. Highlight a modded outfit to see its name and FITS Info.
The Beachwear list during the Costa del Sol story shows modded outfits
with a matching group for Cloud, Tifa, or Aerith.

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

Add a `modular` object to an outfit entry to choose which slots appear or give them custom labels. Each option specifies a stable `id`, a display `label`, and the cooked mesh's material slot name in `slot`. An option with no `materials` is a Shown/Hidden toggle. To offer a palette, give each material an `id`, a `label`, and its cooked object path in `asset`. Put the default material first. A mesh slot supplies its name and current material. A palette also needs the list of alternate materials.

The `modular.id` and option IDs identify saved selections in `retroFITS.ini`. Reuse these IDs across variants when they share the same choices. Keep material IDs stable when adding or reordering colors. A profile can use `"modular": null` to disable customization. The settings affect appearance and leave FIT ownership and equipment effects to the outfit's existing profile.

Use Confirm on a setting to open its choices, move through the list to preview, and use Back to restore the committed value. retroFITS applies appearance settings to the gameplay model as its field outfit finishes loading. The optional `competingController` property identifies a Blueprint actor from the same outfit mount whose tick would otherwise reapply the original pack's appearance. Omit it for packs without their own wardrobe controller.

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

## Weapon skins

retroFITS discovers skeletal meshes declared in cooked Dresscode Weapon registrations in `End/Mods`. It uses the registered character and display name and converts the mesh format to the running game version when needed. The pack author is responsible for supplying a compatible weapon rig, including the bone hierarchy and skin weights.

Compatible Tifa glove skins use the stock glove preview pose.

To correct joint ordering in a compatible rig, generate a recipe with [`prepare_weapon_rig.py`](../profiles/collection/prepare_weapon_rig.py). Supply the source archive and mesh paths, and a reference archive and mesh path. The tool matches shared bones by name and verifies their hierarchy. Install the recipe as `End/Mods/.rigrules/<plugin>.rfrig`, where `<plugin>` is the filename stem of the mod's `.uplugin` descriptor. retroFITS applies the recipe to matching mesh hashes in its generated cache. The [Collection recipe](../profiles/collection/Mods/.rigrules/Tifa_Feathered_Gloves.rfrig) covers both variants of the tested Feathered Gloves pack.

To register a skin directly or override a Dresscode entry for the same character and mesh, add `weaponSkins` to a content plugin's `retroFITS.json` beside its `.uplugin` descriptor. A weapon-only profile can omit `outfits`. Cook the skin as a distinct skeletal mesh under the plugin's own mount root and ship it in one IoStore container in `Content/Paks`.

```json
{
  "schemaVersion": 1,
  "weaponSkins": [
    {
      "id": "forged-edge",
      "character": "cloud",
      "name": "Forged Edge",
      "mesh": "/ForgedEdge/Weapons/SK_ForgedEdge.SK_ForgedEdge"
    }
  ]
}
```

Use a stable `id` per character and plugin. The selected skin follows that character when the game is saved. `mesh` is the cooked `SkeletalMesh` object path. If the mesh is intended for specific stock weapons, set `baseMeshes` to an array of their original skeletal mesh object names. A pack can include multiple skins for the same character or skins for different characters.

Open **Materia & Equipment** and choose **Weapon Appearance** after the equipment entries in the character's **Weapon** list. Highlight a skin to rotate its standalone 3D model in the pause menu. **Match Equipped Weapon** restores the game's weapon appearance.

On 1.005, a loose weapon replacement can also use a stock conversion recipe. Run `profiles/collection/prepare_stock_weapon.py` on its IoStore container or Vortex deployment folder and use `End/Mods/.stockweapons` as the output. The helper uses FFVII Rebirth Mesh Patcher and a local Oodle DLL. At startup retroFITS matches the recipe to the source archive and mounts its assets at separate paths. Each resulting skin is available with the stock weapon it was made for.
