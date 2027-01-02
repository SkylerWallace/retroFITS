![retroFITS banner](.github/assets/banner.png)

# retroFITS

[![Download for Windows](https://img.shields.io/badge/Download-Windows%20x64-0078D4?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/SkylerWallace/retroFITS/releases/latest/download/retroFITS.zip)

retroFITS adds outfit and weapon customization to FINAL FANTASY VII REBIRTH. Open **Materia & Equipment**, select a party member, and choose [**FITS → Outfit Appearance**](#outfit-appearance) or [**Weapon → Weapon Appearance**](#weapon-appearance) to browse unlocked looks.

<img src="docs/screenshots/main-menu.png" alt="FITS in the Materia &amp; Equipment menu" width="640">

## Install

**[reLink](https://github.com/SkylerWallace/reFramework/releases/latest) is required.** Install the latest version before retroFITS.

1. Close Rebirth. If you're upgrading, remove the old retroFITS package first. Keep your settings and outfit packs.
2. Install reLink. Its `D3DCompiler_43.dll` belongs in `End\Binaries\Win64`.
3. Install `retroFITS.zip` with Vortex or extract it into the game folder that contains `End`. The ZIP contains only `End\Mods\retroFITS\D3DCompiler_43.dll`. Keep both DLLs in their own folders.
4. Launch Rebirth and open **Options → Mods → retroFITS** for settings and the **Outfit Editor**.

**Upgrading from standalone 1.2.0** — A renamed copy such as `d3d9.dll` can prevent reLink from loading outfit packs. Close the game and uninstall the old package through your mod manager. For manual installs, run [DisableStandaloneFits.ps1](tools/DisableStandaloneFits.ps1) with `-GameRoot "path to the game folder"` to check alternate DLL names. Add `-Disable` to rename verified matches reversibly. Other mods use the same names, so check the hash before moving a DLL manually.

**Upgrading from the previous layout** — Close the game and move the old `End\Binaries\Win64\reFramework\Mods\retroFITS` folder outside the game before installing. For Vortex, uninstall the old package through Vortex and deploy the new one. Keep the framework DLL and `retroFITS.ini` beside the game executable. Duplicate mod IDs block startup of both copies.

In the Default profile, retroFITS starts before outfit packs on the first launch and after updates. If you turned off **retroFITS**, it stays off. Remove packs that require conversion before disabling or uninstalling the loader.

See the [installation and troubleshooting guide](docs/Install.txt) for updates, removal, and outfit pack layout.

## Compatibility

- **Shader Injector 2.2.1 and Async Shader Compile 0.7.0** — This combination can crash during startup. Shader Injector 3.0.0 is expected to fix the issue. On older versions, try [building the outfit cache with Shader Injector disabled](docs/Install.txt) before enabling it again.
- **Game versions** — Tested on Steam for Windows **1.004** and **1.005** (build **23447986**). The same DLL includes support for Epic Games Store **1.005**, which has not been verified for this release.
- **Dresscode** — retroFITS reads Dresscode outfit registrations, including meshes, Blueprint appearances, portraits, and variants, directly from supported packs. Dresscode with Reunion Mod Loader and FFVIIHook can also run alongside retroFITS on 1.005. [Dresscode](https://www.nexusmods.com/finalfantasy7rebirth/mods/1062) · [Reunion Mod Loader](https://www.nexusmods.com/finalfantasy7rebirth/mods/1061)
- **Selectable outfit mods** — Install supported IoStore plugins in `End\Mods` through Vortex or manually. These include Dresscode outfit plugins and outfits supplied with retroFITS profiles. retroFITS converts supported meshes when the source pack and game use different mesh formats, then caches the compatible copy. [Outfit mod formats and layout](#outfit-mods)
- **Stock replacements** — On 1.005 retroFITS automatically imports compatible loose body and weapon meshes from `End\Content\Paks\~mods` as separate appearances. Other loose packs use the game's normal loading path. Packaged replacements go in `End\Mods\Replacements`. [Installation and troubleshooting](docs/Install.txt)

## Features

**Modded outfits and weapons are appearance-only by default.** Add `"equippable": true` to an [outfit](docs/OutfitMetadata.md#appearance-or-equipment) or [weapon](docs/WeaponProfiles.md) entry in the author or player sidecar to add it to the equipment list. Existing unlock requirements still apply. Vanilla gear is unchanged.

<details>
<summary>Guest characters and the Chapter 1 flashback (story spoilers)</summary>

**Zack and Sephiroth** can use **FITS → Outfit Appearance** and **Weapon → Weapon Appearance** when selectable in **Materia & Equipment**. retroFITS does not add either character to the party.

While exploring as Zack in the opening or later interludes, press **Menu** and select **Materia & Equipment**. Where Menu normally opens Pause, hold **Shift** or **LB** while pressing Menu to open Pause instead. Battles and cutscenes retain their usual pause and skip controls.

| Character | Default FIT | Rarity | Starting rank | Weapon |
| --- | --- | --- | --- | --- |
| Zack | SOLDIER: First Class | Epic | Five stars, AP MAX | Buster Sword |
| Sephiroth | Shinra's Hero | Legendary | Five stars, AP MAX | Masamune |

Guest weapon skins are cosmetic. The equipped sword stays visible even when the game offers no replacements. Zack can use Cloud's unlocked modded weapon appearances. If a pack supplies a matching Zack version, it takes priority. Each character saves their own selection. Cloud's equipment stats and abilities stay with Cloud.

Zack's materia, armor, and accessory stay locked. The equipment list and orbit display **Genji Armor** and **Divine Slayer** as a nod to Crisis Core. These names have no effect on stats or inventory.

During the Nibelheim flashback, Cloud's clean **SOLDIER: First Class** uniform is Epic with **AP MAX**. The dirtied uniform shares **EX SOLDIER**'s rank, AP, and effects. Flashback battles leave **EX SOLDIER**'s AP unchanged.

</details>

### Outfit Appearance

Choose **FITS → Outfit Appearance** to wear an unlocked outfit or variant while keeping the equipped FIT's stats, Materia, passives, and AP. Select the current outfit by name to keep that look through later equipment changes. **Match Equipped Outfit** follows whatever you equip next.

Long names in **FITS** and **Outfit Appearance** end in `...`. Highlight a row with your keyboard or controller for half a second to scroll the full name from right to left. Moving the highlight restores the shortened name.

In **FITS**, **Outfit Appearance**, and changing rooms, use the sort shortcut or choose **Options → Mods → retroFITS → Outfit Sort**. The default outfit stays first. Your choice is saved in `retroFITS.ini`.

- **Rarity** (default) runs from Common to Legendary, then unrated outfits, with names in alphabetical order within each group.
- **Name** sorts outfit labels and variants alphabetically.
- **Dresscode** lists outfits alphabetically and keeps Dresscode variants in the author's **Character Data** slot order.

All three modes use the same outfit names. Dresscode groups use the author's **GroupKey** or the mod's **Friendly Name**. Open a group to see individual variant names. Explicit retroFITS profile names take priority.

Highlight an outfit or variant group and use **Favorite** to pin it just below the default outfit. Starred outfits follow the selected sort order. Use **Unfavorite** to unpin one. Favorites are shared between both lists and saved across sessions.

| Action | Keyboard (default) | Xbox | PlayStation |
| --- | --- | --- | --- |
| Switch sort order | R | Y | Triangle |
| Favorite or unfavorite | X | RB | R1 |

For modular outfits, confirm a **Shown** or **Hidden** row to toggle that part immediately. Color and material options open a palette. These controls work in both **FITS** and **Outfit Appearance**.

The vanilla LOVELESS outfits have these visibility settings. Select the outfit in either list or choose **Customize** in a changing room. Each part starts shown, and `retroFITS.ini` remembers your choices separately for each character.

| Outfit | Parts you can show or hide |
| --- | --- |
| Cloud · Alphreid | Cape, Mask |
| Barret · Dragon King Varvados | Helmet, Cape |
| Tifa, Aerith, and Yuffie · Loveless Songstress | Tiara |

<a href="docs/screenshots/modular-outfit.png"><img src="docs/screenshots/modular-outfit.png" alt="Tifa's Outfit Appearance menu with variants, visibility toggles, and a color palette option beside the outfit preview" width="560"></a>

### Weapon Appearance

Choose **Weapon → Weapon Appearance** to preview unlocked looks, including vanilla weapons you own. Select a weapon family to browse its finishes. Your equipped weapon keeps its stats and skills. **Match Equipped Weapon** restores its original look.

<a href="docs/screenshots/weapon-appearance.png"><img src="docs/screenshots/weapon-appearance.png" alt="Barret's Weapon Appearance menu with a red finish highlighted and a preview of his gun-arm" width="560"></a>

If a profile makes a weapon family equippable, all its finishes share one item in the **Weapon** list. By default, its stats, skills, and progression come from the character's starter weapon, such as Buster Sword for Cloud. Authors can set attack, magic attack, the ability, skills, and linked or single Materia slots. See the [weapon profile guide](docs/WeaponProfiles.md) and the [skills, abilities, and progression catalog](docs/WeaponCatalog.md).

### FITS Info and unlocks

Highlight a FIT to see its description, AP progression, and any stat changes, Materia, or passives in **FITS Info**. In Materia & Equipment, press **I** to scroll up and **K** to scroll down. You can also use the right stick or the mouse wheel over the panel. The Changing Booth keeps Page Up and Page Down. The Attributes panel previews stat changes in the game's comparison colors. Use the **Enable Modifiers** or **Disable Modifiers** prompt while FITS is focused to control outfit effects for that character. Saving the game records each character's setting with that save.

<img src="docs/screenshots/fits-menu.png" alt="The FITS outfit list and FITS Info panel" width="560">

On both Steam versions, retroFITS generates missing portraits for supported outfits at the title menu. It keeps included artwork and reuses cached portraits on later launches.

Open **Options → Mods → retroFITS** to enable the mod and adjust its settings. In free roam, **hold Pause** (Menu on Xbox or Esc on keyboard) to open live settings. Choose **Outfit Editor**, a character, and an outfit to change stats, Materia, and combat passives.

In **Outfit Editor**, switch character tabs with **Q** and **E**. In Options, you can also click a tab or use **LB** and **RB**. In live settings, use **LT** and **RT**. Finish or cancel the current edit before switching. Older versions of reLink show a character list.

<a href="docs/screenshots/live-mods.png"><img src="docs/screenshots/live-mods.png" alt="Live retroFITS settings in Costa del Sol with Outfit Editor at the bottom" width="640"></a>

In **Outfit Editor → Materia**, put an elemental spell and **Elemental (Weapon)** or **Elemental (Armor)** in the same pair, then turn on **Linked**. Weapon adds elemental damage to attacks. Armor reduces, nullifies, or absorbs matching damage as Elemental levels up. A link on your actual equipment takes priority on that side.

- **Loveless Outfits Override** keeps selected appearances when the play starts. It defaults to Off.
- **Unlock All Modded Outfits** is a dropdown. **Off** (default) follows normal unlock rules. **Appearance Only** lets you use locked looks while keeping the stats of your equipped FIT. **Appearance & Stats** also lets you equip those FITs without meeting chest, shop, or quest requirements. Confirm either unlock mode to apply it across saves. Returning to Off preserves your purchases.
- **Force In-Game Portraits** replaces included Dresscode portraits with generated screenshots for supported outfits after restarting the game.
- **Clear In-Game Screenshot Cache** schedules cleanup at the next launch. From the title screen, **Recapture Now** starts a fresh batch immediately. Mounted files stay available until restart. The in-game menu offers **On Restart** only.
- **Override Cache Location** lets you move the files or leave them in place when changing folders. The switch happens on the next game launch. Choose a writable local folder for the dedicated `retroFITS-Cache` subfolder. **Keep Current** cancels a pending change. The default locations are `End\.retrocache` and `End\Mods\.retrocache`.
- **Open Cache Folder** opens the active **Converted Outfits** or **Generated Screenshots** folder in File Explorer. Use Properties to check its size. The mod never scans for a size total.

Some FITS unlock through chests, shops, or quests. Outfit mods without acquisition requirements are available immediately. The LOVELESS outfits unlock after the play. retroFITS includes portraits for Cloud, Barret, Tifa, Aerith, and Yuffie. Red XIII and Cait Sith use their in-game artwork.

### Changing rooms

Confirm a portrait in the changing room to open its actions. For a group, choose a variant first. The grid includes unlocked appearance-only outfits alongside equippable FITS.

- **Equip FIT** changes the equipped outfit and its effects. **Use as Appearance** changes the look while keeping the equipped FIT's stats, Materia, passives, and AP. **Match Equipped Outfit** clears the override. A pinned appearance stays in place when you change equipment.
- **Customize** opens supported visibility and material settings. Confirm a part to show or hide it, or choose a color from its palette.
- The bottom-right guide shows the same shortcuts as the main menu. Sort with **R / Y / Triangle** and toggle favorites with **X / RB / R1**. A gold star appears at the top right of a favorite portrait. These preferences are shared across both menus.
- **Enable Modifiers** and **Disable Modifiers** affect the selected character.

During the Costa del Sol story, the booth keeps the game's Beachwear restrictions. Only equippable modded outfits with a matching Beachwear group join the stock choices for the affinity check. Appearance overrides are unavailable during this sequence.

<img src="docs/screenshots/beachwear-exchange.png" alt="Beachwear Exchange in Costa del Sol" width="560">

<img src="docs/screenshots/changing-booth.png" alt="Outfit selection at a changing booth" width="560">

### Other changes

- Changing FITS via Main Menu is disabled during Seventh Infantry in Chapter 5 and Costa del Amor in Chapter 6.
- In the Main Menu, the Attributes panel has been compacted into a two-column layout to make room for FITS.
  - Bonus: scrollable list UI displays up to 10 items at a time without scrolling compared to the stock 7.

## Outfit mods

Install outfit downloads through Vortex or extract each supported plugin into `End\Mods`. Keep its `.uplugin`, `Content\Paks` folder, and any supplied `retroFITS.json` together. See the [Immersive Collection profiles](profiles/collection/) for the associated Nexus Mods collection setup.

retroFITS reads existing DressCode registrations, including their portraits. Outfit authors can ship a `retroFITS.json` outfit profile to register an outfit or define its description, portraits, rarity, stats, Materia, and acquisition rules. Collection and player profiles go in `End\Mods\.retroprofiles`. Supported older IoStore meshes are converted at startup and cached in `End\Mods\.retrocache`.

Leave original loose archives in place. Automatic import on 1.005 uses the archive filename as the FIT name. An optional local recipe can supply authored metadata.

- [Outfit profile format and installation](docs/OutfitMetadata.md)
- [Chest, shop, and quest IDs](docs/AcquisitionCatalog.md)

## Build

Install Visual Studio 2022 or Visual Studio Build Tools with the **Desktop development with C++** workload and a Windows SDK, plus Rust with the Windows MSVC toolchain. Run `Build.cmd` from Command Prompt. The build uses the static MSVC runtime and produces `build\D3DCompiler_43.dll` with the [native portrait worker](tools/in-game-portraits/headless/README.md).

Runtime source lives in `src/`, user and author documentation in `docs/`, and Collection profiles and tooling in `profiles/collection/`. Keep local builds, research, and release archives in the ignored `build/` directory. See [Release packaging](docs/Release.md) for instructions on preparing `retroFITS.zip`.

The mesh converter includes code from [FFVII-Rebirth-Mesh-Patcher](https://github.com/nikolaybutnik/FFVII-Rebirth-Mesh-Patcher). See [MeshCompatibility.LICENSE](MeshCompatibility.LICENSE).
