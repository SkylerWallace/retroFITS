# retroFITS 1.0.0

Change how your party looks without giving up your equipped gear. Open **Materia & Equipment**, select a character and choose **FITS → Outfit Appearance** or **Weapon → Weapon Appearance**.

## Highlights

- Steam 1.004 and 1.005 automatically generate missing portraits for supported outfits at the title menu. Cached portraits are reused on restart.
- The LOVELESS outfits include portraits in FITS and changing rooms. Cloud carries his sheathed sword on his back when wearing Alphreid.
- **Modded outfits and weapons are cosmetic by default.** Set `"equippable": true` in an [outfit](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/docs/OutfitMetadata.md#appearance-or-equipment) or [weapon](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/docs/WeaponProfiles.md) entry to add equipment. Existing stat or portrait profiles need this flag too. Unlock requirements still apply.
- Compatible profiles can add outfit AP, Materia, passives and unlocks through shops, chests and quests. Turn off modifiers per character to keep outfit changes cosmetic.
- **Outfit Appearance** lets you wear an unlocked look or variant while keeping your equipped FIT's bonuses, Materia and AP. **Match Equipped Outfit** clears the override. Toggle Shown/Hidden parts in one press or open a color or material palette.
- **Weapon → Weapon Appearance** opens the **Wpn. Appearance** list. Choose an unlocked look or an owned vanilla weapon. **Match Equipped Weapon** restores the equipped model.
- [Weapon families](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/docs/WeaponProfiles.md#weapon-variants) group finishes into a submenu. Each opted-in family has one inventory item with shared stats, skills and progression. Profiles can change attack, magic attack, skills, ability, Materia slots and unlock requirements. See the [weapon catalog](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/docs/WeaponCatalog.md) for IDs.
- Supported loose body replacements in `~mods` can appear as separate FITS on 1.005 without a conversion recipe. Local recipes take priority.
- Shops show outfits offered by the installed profiles. Duplicate outfit registrations sharing a save key are skipped.
- The startup log identifies the mod version, detected game build and registered outfit count.

## Installing or updating

Close Rebirth. Download `D3DCompiler_43.dll` from the release assets and place it in `End\Binaries\Win64` beside `ff7rebirth_.exe`. If you're updating retroFITS, replace the old DLL and keep your outfit packs and saves. If another mod uses that filename, stop before replacing it.

Tested on Steam 1.004 and Steam 1.005 build 23447986. Epic 1.005 is unverified for this release. Custom outfits, weapon packs and the Immersive Collection are separate downloads.

See the [installation guide](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/docs/Install.txt) and [mesh converter license](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/MeshCompatibility.LICENSE).

Verified DLL SHA-256 `E42EB4CA27378E474D1C14E8550C1D7D8F9F6A4ECABBA53B69A41CE55B656F49`
