# In-game portrait capture

## Embedded capture worker

The retroFITS DLL links the portrait worker and contains the UE4SS runtime
and editor-free texture templates. It loads UE4SS within Rebirth and runs
capture and baking on threads owned by the DLL.

On startup, retroFITS refreshes the catalog and starts the worker after
outfit discovery if portraits are missing. It keeps included outfit
portraits, captures the base outfit once per family, and lets variants
without their own portrait inherit it. Generated artwork is stored in the
sidecar's `generatedPortrait` field so it can coexist with authored artwork.

Create an empty `End/Mods/.retrofits-capture-portrait-variants` file to also
capture variants missing their own portrait. For a test that ignores
included artwork, create an empty
`End/Mods/.retrofits-ignore-included-portraits` file. Remove that file to
restore the normal artwork priority on the next launch.

The worker waits for the title menu or a playable world before covering
the game. It rejects unlit silhouettes before publishing a portrait.
Completed packs live in `End/.retrocache/portraits` and mount after the
capture worker restores the game, in the same running session. Look for
`benchmark.json` and `bake.log` under
`%LOCALAPPDATA%/retroFITS/Portraits/<run>`.

The worker embeds default poses for Cloud, Barret, Tifa, Aerith, Red XIII,
Yuffie, and Cait Sith. It uses the model's reference pose when a character
lacks a compatible pose. The worker derives a unique package from a reusable texture
template for each outfit and publishes it when its sidecar is ready.
See [worker maintenance](headless/README.md).

## Capture timing

On a regeneration run, retroFITS writes the capture queue and a list of
unsupported Blueprint-driven outfits to `End/Mods/.retrofits-portrait-demo.json`.
The capture rig uses the current graphics settings, prestreams textures, and
captures at 2× viewport resolution for a transparent 1024 × 1024 output.

The worker stages eight models, then replaces four at a time. It aligns
staged models while hidden and freezes them after two seconds of physics
settling when supported. The progress cover shows screenshots exported,
elapsed time, and estimated time remaining.

`benchmark.json` records pose selection, artwork export, lighting, capture
and bake timings, and any errors. PNG export and baking run on background
threads inside Rebirth while the capture bridge prepares the next outfit.

### Customize startup portraits

Create `End/Mods/retroFITS-portraits.json` in the Rebirth installation:

```json
{
  "lighting": "cool_rim",
  "poses": {
    "tifa": "reference",
    "cloud": "random",
    "aerith": "rosy.tsv"
  }
}
```

Lighting presets are `vanilla` (default), `soft`, `neutral`, `gold`,
`gold_bright`, `blue_daylight`, `amber_softbox`, `cool_rim`, and `side`.
The gold presets require the stock night LUT or the RetroFITSNightGrade asset.
Each character uses a random bundled pose by default. Use
`reference` for the reference pose or enter the exact filename, including its
extension, from that character's folder in the [bundled library](headless/data/poses).
The character keys are `cloud`,
`barret`, `tifa`, `aerith`, `redXIII`, `yuffie`, and `caitSith`.
The benchmark records the lighting preset and selected saved pose for each capture.
If a saved pose does not match an outfit's skeleton, capture uses that
outfit's reference pose and records the incompatible filename in the benchmark.

To apply the settings to existing generated portraits, create an empty file
named `.retrofits-regenerate-portraits` in `End/Mods` before launching Rebirth.
The worker removes it after a successful batch. The normal priority for
author-supplied portraits and the variant capture preference still apply.

## Title-screen capture prototype

This development tool renders a separate outfit preview actor inside FFVII
Rebirth. It includes the title-screen cover, the matched color and depth
capture, and the Blender step that produces a transparent PNG. The original
workflow was tested on Rebirth 1.004 with the Rebirth build of UE4SS.

## Setup

1. Install the [Rebirth build of UE4SS](https://www.nexusmods.com/finalfantasy7rebirth/mods/267).
2. With Rebirth closed, copy the `RetroFitsPortraitPose` folder into
   `End\Binaries\Win64\ue4ss\Mods`. Back up any existing prototype first.
   Keep any pose TSV files you want to reuse.
3. Install the outfit you want to render. The example uses the Beach Babes Tifa
   mesh. Use your own mesh and a compatible animation for other outfits.
4. Launch the game and advance to the title menu with **Continue** and **Load Game**.
   Use windowed or borderless mode for the cover.

Commands can be entered in the Unreal console when available. The Lua script
also accepts one command at a time via `portrait-command.txt` next to
`main.lua`. Wait for it to be consumed before sending another. Check
`UE4SS.log` for confirmation or errors.

## Set up the preview

Run this for the Beach Babes idle pose used in the reference portrait.

```text
rfportrait_preset tifa-idle /BeachBabes/MetaData/tifa_beachbabe.tifa_beachbabe
```

For another outfit, run
`rfportrait_pose <mesh-path> <compatible-animation-path> <seconds> 2 0 stage`.
The saved Costa del Amor pose can also be used with
`rfportrait_cutscene_preset tifa-costa-hand-on-hip [mesh-path]` if you supply
your own `tifa-cutscene-bones.tsv` beside the Lua script. With Tifa in her
Shining Spirit cutscene mesh, `rfportrait_sample_tifa` writes a new snapshot
to that filename. Back up any previous snapshot before sampling.

[BeachBabes-Lighting.txt](BeachBabes-Lighting.txt) records the matched Gold
Saucer look. Its `full` night grade needs the stock
`1000-EASTC_night_HDR` volume texture or the optional local test asset at
`/RetroFITSNightGrade/GoldSaucerNight.GoldSaucerNight`. The stock texture
did not resolve at the 1.004 title screen in testing. The test asset and the
extracted game data are external to this folder. For a capture without that
dependency, leave the grade off and use the `soft` light preset.

## Capture and composite

Run the following in Windows PowerShell. Replace each placeholder with the
corresponding location on your computer. `-ScriptDirectory` is the installed
prototype's Scripts folder, and `-DepthDirectory` is the directory where the
game writes the HDR export. The tested install used `End\Binaries\Win64`.

```powershell
.\Capture-TitlePortrait.ps1 -ScriptDirectory '<installed mod Scripts>' `
  -LogPath '<ue4ss folder>\UE4SS.log' `
  -ScreenshotDirectory '<Rebirth Saved folder>\Screenshots\WindowsNoEditor' `
  -OutputDirectory '<output folder>' -Lighting soft -FieldOfView 25 -Scale 2 `
  -Depth -DepthDirectory '<Rebirth folder>\End\Binaries\Win64'
```

For the matched Gold Saucer grade, run the setup commands in
`BeachBabes-Lighting.txt` and substitute `-Lighting rig` in the command above.
The last line in that preset is the capture command issued by the cover script.

This captures a 5120 × 2880 pair when the game viewport is 2560 × 1440. The
cover may briefly change window focus. Close overlays and leave the title menu
idle until the capture finishes. Run `rfportrait_clear`,
`rfportrait_night_grade off`, and `rfportrait_light reset` after the capture.

With Blender installed, run the compositor on that output folder.

```powershell
blender -b --python-exit-code 1 --python .\Compose-Portrait.py -- '<output folder>'
```

The default crop produces a 1024 × 1024 `portrait.png`. Use `--left`, `--top`,
and `--size` to adjust the crop for other framing. The prototype also supports
a 4× main-camera color shot. The matched depth workflow uses 2×.
