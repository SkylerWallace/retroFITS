# retroFITS 1.0.0

Choose outfits from **Materia & Equipment → FITS** or visit a changing room. Preview variants and bonuses, then equip a look. Turn off modifiers per character to keep outfit changes cosmetic.

## Highlights

- Steam 1.004 and 1.005 automatically generate missing portraits for supported outfits at the title menu. Cached portraits are reused on restart.
- The LOVELESS outfits include portraits in FITS and changing rooms. Cloud carries his sheathed sword on his back when wearing Alphreid.
- Mods appear in Outfit Appearance and Weapon Appearance by default. Set `"equippable": true` in an [outfit](OutfitMetadata.md#appearance-or-equipment) or [weapon](WeaponProfiles.md) entry to add equipment. Existing stat or portrait profiles need this flag too. Unlock requirements still apply.
- Compatible profiles can add outfit AP, Materia, passives and unlocks through shops, chests and quests.
- **FITS → Outfit Appearance** lets each character wear an unlocked look or variant independently of the equipped FIT. **Match Equipped Outfit** clears the override. Shown/Hidden parts toggle in one press. Color and material choices still open a palette.
- Weapon Appearance lists owned vanilla and modded weapons for the selected character. Match Equipped Weapon restores the equipped model.
- [Weapon families](WeaponProfiles.md#weapon-variants) group finishes into a submenu. Each opted-in family has one inventory item with shared stats, skills and progression. Profiles can change attack, magic attack, skills, ability, Materia slots and unlock requirements. See the [weapon catalog](WeaponCatalog.md) for IDs.
- Supported loose body replacements in `~mods` can appear as separate FITS on 1.005 without a conversion recipe. Local recipes take priority.
- Shops show outfits offered by the installed profiles. Duplicate outfit registrations sharing a save key are skipped.
- The startup log identifies the mod version, detected game build and registered outfit count.

## Installing or updating

Close Rebirth. Extract the Nexus archive into the game directory or place the GitHub DLL in `End\Binaries\Win64`. Replace your previous retroFITS DLL. Keep your outfit packs and save data. If another mod owns that DLL filename, stop before replacing it.

Tested on Steam 1.004 and Steam 1.005 build 23447986. Epic 1.005 is unverified for this release. Custom outfits, weapon packs and the Immersive Collection are separate downloads.

See the [installation guide](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/docs/Install.txt) and [mesh converter license](https://github.com/SkylerWallace/retroFITS/blob/v1.0.0/MeshCompatibility.LICENSE).

Verified DLL SHA-256 `1676C6336D1D648E44BE0D8E3F88F32EF6D20A6FE7916DCBF9FB1CF357FCD39D`
