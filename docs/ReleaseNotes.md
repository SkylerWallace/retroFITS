# retroFITS 2.0.2

## Installation and compatibility

Shader Injector 2.2.1 can crash at startup with Async Shader Compile 0.7.0. reLink warns about this combination under **Options → Mods → Compatibility**. Shader Injector 3.0.0 is expected to fix the conflict. On older versions, try the [temporary workaround](https://github.com/SkylerWallace/retroFITS/blob/main/docs/Install.txt). Disable only Shader Injector, let retroFITS finish preparing outfits at the title menu, quit normally, and re-enable Shader Injector. Keep the same profile and cache. You may need to repeat this after adding or updating outfit packs.

# retroFITS 2.0.1

## Fixes

- Glavenus Armor now returns to its saved color when you hover back to Original or cancel a Monochromatic preview.
- Tifa’s hands stay visible when you equip a different FIT and select Pride of Seventh Heaven under Outfit Appearance.

## Install

**With [reFramework](https://github.com/SkylerWallace/reFramework/releases/latest)** — Download [retroFITS.zip](https://github.com/SkylerWallace/retroFITS/releases/download/v2.0.1/retroFITS.zip). Install with Vortex or extract into your FINAL FANTASY VII REBIRTH game folder. The only file is `End\Mods\retroFITS\D3DCompiler_43.dll`. It embeds the manifest and licenses. Use the current reFramework 1.1.0 download or later. If your framework ZIP included a separate notices file, download it again for embedded manifest support. Leave reFramework's DLL in `End\Binaries\Win64`.

**Standalone** — Download only [D3DCompiler_43.dll](https://github.com/SkylerWallace/retroFITS/releases/download/v2.0.1/D3DCompiler_43.dll) and place it beside `ff7rebirth_.exe`. Use one installation method at a time.

Close the game and remove your previous retroFITS loader before switching methods. Keep your settings and outfit packs. See the [installation guide](https://github.com/SkylerWallace/retroFITS/blob/v2.0.1/docs/Install.txt) and [mesh compatibility license](https://github.com/SkylerWallace/retroFITS/blob/v2.0.1/MeshCompatibility.LICENSE).

# retroFITS 1.3.0

## Customize LOVELESS outfits

After the play, select a LOVELESS outfit in **FITS** or **Outfit Appearance**, or choose **Customize** in a changing room. Confirm a part to switch between **Shown** and **Hidden**.

- **Cloud · Alphreid** — Toggle the mask and cape independently.
- **Barret · Dragon King Varvados** — Toggle the helmet and cape independently.
- **Tifa, Aerith, and Yuffie · Loveless Songstress** — Hide or show each character's tiara separately while keeping the other jewelry visible.

All parts start visible. retroFITS saves your choices per character in `retroFITS.ini`.

## Chapter 12

During the LOVELESS performance, retroFITS now leaves stage costumes and scripted changes to the game. Your selected appearances and accessory settings stay saved for the return to the field.

## Installing or updating

Close Rebirth and replace your existing retroFITS DLL using the same filename. For a new install, place `D3DCompiler_43.dll` beside `ff7rebirth_.exe` in `End\Binaries\Win64`. Keep only one copy of retroFITS. You can leave your profiles and cache in place.

All nine supported DLL filenames passed startup checks on Steam for Windows 1.004 and 1.005 (build 23447986). In-game verification of the new LOVELESS controls and Chapter 12 behavior is pending. Epic 1.005 and Steam Deck remain unverified.

**Known startup conflict** — Shader Injector combined with a game-local D3D12 wrapper can cause a fatal error. If affected, try disabling the wrapper through your mod manager. Leave Windows system files alone.

[Installation guide](https://github.com/SkylerWallace/retroFITS/blob/v1.3.0/docs/Install.txt) · [Verification details](https://github.com/SkylerWallace/retroFITS/blob/v1.3.0/docs/ReleaseChecks.md) · [Mesh converter license](https://github.com/SkylerWallace/retroFITS/blob/v1.3.0/MeshCompatibility.LICENSE)

# retroFITS 1.2.0

## Outfit lists

Names that exceed the width of a **FITS** or **Outfit Appearance** row now end in `...`. Highlight a row with your keyboard or controller for half a second to scroll the full name from right to left. Moving the highlight immediately restores the shortened name.

## Changing rooms

Confirm a portrait in an ordinary changing room to choose a variant, equip a FIT, or change just your appearance. **Use as Appearance** keeps your equipped FIT's stats, Materia, passives, and AP. **Match Equipped Outfit** clears the override.

- Open **Customize** to toggle parts or choose colors and materials on supported outfits. You can also enable or disable modifiers for the selected character.
- Changing rooms now request full texture detail for nearby outfit portraits, including Dresscode artwork that could appear blurry in the booth.
- Use the bottom-right shortcuts to sort by name or rarity (**R / Y / Triangle**) and toggle favorites (**X / RB / R1**). A star marks favorite portraits. Changing rooms share these preferences with the main menu.
- The Costa del Sol story booth keeps its Beachwear requirements and matching groups.

## Cait Sith and his moogle

Outfit packs can now pair Cait Sith's outfit with a matching moogle. Select the outfit once to change both models. If the pack has no pairing or the model is incompatible, the original moogle returns.

Mod authors can add [`moogleMesh` to an outfit profile](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/docs/OutfitMetadata.md#cait-sith-and-his-moogle). Outfit packs and companion models are separate downloads.

## Cache and startup

- Rebirth 1.005 now builds new stock recipe packs and converts their meshes in one pass. Existing working caches stay usable. On systems with four or more logical processors, up to two workers check large chunks while the archive is written.
- On NTFS, 1.005 upgrades can reclaim space by moving eligible finished stock conversions into the new cache format. Both game versions remove unchanged tracked copies after a replacement is ready or the source is missing for two consecutive startups. Profiles and portraits stay in place. The startup log reports the bytes reclaimed.
- When Windows briefly locks a generated cache folder, retroFITS retries the rename before skipping the pack.
- On NTFS, repeat launches reuse outfit registrations and loose archive hashes for unchanged files. Changes to profiles still apply on the next launch.
- Rebirth 1.005 loads generated portrait packs as outfits need them. Archive inspection reuses decompressed data on both game builds.
- The startup log includes elapsed time, cache use, and the five slowest packs.
- retroFITS checks each cached outfit pack before using it. A missing file, bad index, or damaged container header triggers a rebuild of just that entry.
- If retroFITS identifies a required conversion and cannot save or mount it, the affected pack is skipped. Your source packs and profiles stay in place.
- `%TEMP%\retroFITS.log` now records the plugin, archive, cache status, conversion, and mount result. Duplicate plugin names and IoStore container IDs produce warnings with both paths. Load order is unchanged.

## Installing or updating

Close Rebirth and replace your existing retroFITS DLL using the same filename. For a new install, place `D3DCompiler_43.dll` beside `ff7rebirth_.exe` in `End\Binaries\Win64`. Keep only one copy of retroFITS. You can leave the cache and profiles in place.

Startup passed with all nine supported DLL filenames on Steam for Windows 1.004 and 1.005 (build 23447986). Gameplay checks for the new menus and moogle pairings are pending. Epic 1.005 and Steam Deck remain unverified.

[Installation guide](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/docs/Install.txt) · [Verification details](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/docs/ReleaseChecks.md) · [Mesh converter license](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/MeshCompatibility.LICENSE)

DLL SHA-256 `64646BBB2928BCCCC75D1E68F8905BA9F2FB14982F84FA632C65B6FAD14E3CE9`

---

# retroFITS 1.1.0

Pin your favorite outfits and switch between rarity and name in **Materia & Equipment → FITS** and **Outfit Appearance**. Both lists remember your choices across saves and restarts.

| Action | Keyboard (default) | Xbox | PlayStation |
| --- | --- | --- | --- |
| Switch sort order | R | Y | Triangle |
| Favorite or unfavorite | X | RB | R1 |

Your character's default outfit stays first, followed by starred outfits and variant groups. Rarity sorting runs from Common to Legendary, then unrated outfits. Each group is alphabetical. The button guide shows the available actions as you browse.

## Also new in 1.1.0

- Outfit previews request the highest available texture detail to reduce blur on modded portraits.
- More wardrobe controls are recognized, including parts that use material indices. Confirming a variant keeps it selected while you adjust its options.
- On 1.005, compatible loose weapon replacements in `~mods` appear as separate choices in **Weapon Appearance**.
- Windows users can choose from eight alternate DLL filenames if another mod already uses the default.

<details>
<summary>Guest characters (story spoilers)</summary>

Zack and Sephiroth can change outfits and weapon appearances when selectable in **Materia & Equipment**. Zack can use Cloud's unlocked modded weapon looks. A matching Zack version takes priority, and each character saves their own choice.

While exploring as Zack, press **Menu** and select **Materia & Equipment**. If Menu previously opened Pause, hold **Shift** or **LB** while pressing Menu to pause.

</details>

## Installing or updating

Close Rebirth. Download **D3DCompiler_43.dll** below and place it in `End\Binaries\Win64` beside `ff7rebirth_.exe`. To update, replace your existing retroFITS DLL and keep your packs and saves.

**If another mod uses that filename**, leave it in place. Rename the downloaded retroFITS DLL to `d3d9.dll` if available, or choose an unused name from the [installation guide](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/docs/Install.txt). Keep only one copy of retroFITS.

Tested on Steam for Windows 1.004 and 1.005 (build 23447986). Epic 1.005 and Steam Deck are unverified for this release. Outfit and weapon packs are separate downloads.

[Verification details](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/docs/ReleaseChecks.md) · [Mesh converter license](https://github.com/SkylerWallace/retroFITS/blob/v1.2.0/MeshCompatibility.LICENSE)

DLL SHA-256 `994FFD07BA49059B1D39035673B5FFCA2D46687093F4E9CC9F18CD769A97CD63`
