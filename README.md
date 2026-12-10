![retroFITS banner](.github/assets/banner.png)

# retroFITS

[![Download for Windows](https://img.shields.io/badge/Download-Windows%20x64-0078D4?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/SkylerWallace/retroFITS/releases/latest/download/D3DCompiler_43.dll)

retroFITS adds an outfit system to FINAL FANTASY VII REBIRTH. Open **Materia & Equipment**, select a party member, and choose **FITS** below Accessories to browse vanilla and modded outfits.

<img src="docs/screenshots/main-menu.png" alt="FITS in the Materia &amp; Equipment menu" width="640">

## Install

The standalone DLL supports **Rebirth 1.004 and 1.005 on Steam for Windows**, and **1.005 on the Epic Games Store**. No separate mod loader is required.

1. Copy `D3DCompiler_43.dll` to `End\Binaries\Win64`, next to `ff7rebirth_.exe`. If another mod already uses that filename, keep its DLL in place.

See the [installation and troubleshooting guide](docs/Install.txt) for updates, removal, and outfit pack layout.

## Compatibility

- **Game versions** — FINAL FANTASY VII REBIRTH **1.004** and **1.005** (build **23447986**) on Steam for Windows, and **1.005** on the Epic Games Store. All three use the same DLL.
- **Dresscode** — retroFITS reads Dresscode outfit registrations, including meshes, Blueprint appearances, portraits, and variants, directly from supported packs. Dresscode with Reunion Mod Loader and FFVIIHook can also run alongside retroFITS on 1.005. [Dresscode](https://www.nexusmods.com/finalfantasy7rebirth/mods/1062) · [Reunion Mod Loader](https://www.nexusmods.com/finalfantasy7rebirth/mods/1061)
- **Selectable outfit mods** — Install supported IoStore plugins in `End\Mods` through Vortex or manually. These include Dresscode outfit plugins and outfits supplied with retroFITS profiles. retroFITS converts supported meshes when the source pack and game use different mesh formats, then caches the compatible copy. [Outfit mod formats and layout](#outfit-mods)
- **Stock outfit replacements** — Loose packs in `End\Content\Paks\~mods` replace existing outfits through the game's normal loading path. On 1.005, retroFITS also supports packaged replacements in `End\Mods\Replacements`. Builds with matching stock outfit recipes can register supported loose archives as separate FITS on 1.005. [Installation and troubleshooting](docs/Install.txt)

## Features

With a compatible weapon skin pack installed, open a character's **Weapon** list in **Materia & Equipment** and choose **Weapon Appearance**. Highlight a skin to see the weapon rotate in the 3D menu scene. Confirm to use it or choose **Match Equipped Weapon** to follow the equipped weapon again. [Weapon skin pack format](docs/OutfitMetadata.md#weapon-skins)

Highlight a FIT to see its description, AP progression, and any stat changes, Materia, or passives in **FITS Info**. Scroll longer descriptions with the right stick, Page Up and Page Down, or the mouse wheel over the panel. The Attributes panel previews stat changes in the game's comparison colors. Use the **Enable Modifiers** or **Disable Modifiers** prompt while FITS is focused to control outfit effects for that character. Saving the game records each character's setting with that save.

<img src="docs/screenshots/fits-menu.png" alt="The FITS outfit list and FITS Info panel" width="560">

Some FITS unlock through chests, shops, or quests. Outfit mods without acquisition requirements are available immediately. The LOVELESS outfits become available after completing the play.

<img src="docs/screenshots/store-menu.png" alt="Outfits listed in the shop menu" width="560">

Unlocked modded outfits also appear in vanilla changing rooms with **FITS Info**. During the Costa del Sol story, outfits configured for Beachwear can participate in the game's matching-outfit affinity check.

<img src="docs/screenshots/beachwear-exchange.png" alt="Outfits listed in the shop menu" width="560">

<img src="docs/screenshots/changing-booth.png" alt="Outfits listed in the shop menu" width="560">

### Other changes

- Changing FITS via Main Menu is disabled during Seventh Infantry in Chapter 5 and Costa del Amor in Chapter 6.
- All vanilla and modded outfits (including variants) are available through changing rooms.
- In the Main Menu, the Attributes panel has been compacted into a two-column layout to make room for FITS.
  - Bonus: scrollable list UI displays up to 10 items at a time without scrolling compared to the stock 7.

## Outfit mods

Install outfit downloads through Vortex or extract each supported plugin into `End\Mods`. Keep its `.uplugin`, `Content\Paks` folder, and any supplied `retroFITS.json` together. See the [Immersive Collection profiles](profiles/collection/) for the associated Nexus Mods collection setup.

retroFITS reads existing DressCode registrations, including their portraits. Outfit authors can ship a `retroFITS.json` outfit profile to register an outfit or define its description, portraits, rarity, stats, Materia, and acquisition rules. Collection and player profiles go in `End\Mods\.retroprofiles`. Supported older IoStore meshes are converted at startup and cached in `End\Mods\.retrocache`.

Loose packs in `End\Content\Paks\~mods` use Rebirth's normal loading path. A build with approved stock outfit recipes can register the corresponding original loose archives as separate selectable FITS at launch.

- [Outfit profile format and installation](docs/OutfitMetadata.md)
- [Chest, shop, and quest IDs](docs/AcquisitionCatalog.md)

## Build

Install Visual Studio 2022 or Visual Studio Build Tools with the **Desktop development with C++** workload and a Windows SDK, plus Rust with the Windows MSVC toolchain. Provide the compatible UE4SS runtime ZIP described in the [portrait worker build instructions](tools/in-game-portraits/headless/README.md), then run `Build.cmd` from Command Prompt. The build uses the static MSVC runtime and produces `build\D3DCompiler_43.dll`.

Runtime source lives in `src/`, user and author documentation in `docs/`, and Collection profiles and tooling in `profiles/collection/`. Keep local builds, research, and release archives in the ignored `build/` directory. See [Release packaging](docs/Release.md) for the standalone ZIP contents.

The mesh converter includes code from [FFVII-Rebirth-Mesh-Patcher](https://github.com/nikolaybutnik/FFVII-Rebirth-Mesh-Patcher). See [MeshCompatibility.LICENSE](MeshCompatibility.LICENSE).
