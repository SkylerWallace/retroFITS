# In-game portrait capture

## Embedded capture worker

The retroFITS build embeds a headless portrait worker with its UE4SS runtime
and the editor-free texture templates. Players install the retroFITS DLL.
The capture path uses Windows APIs and the bundled runtime.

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

Optional saved poses go in `%LOCALAPPDATA%/retroFITS/Portraits/Poses/<character>`
using rePoser's TSV or UUU pose format. The model's reference pose is the
fallback. The worker derives a unique package from a reusable texture
template for each outfit and publishes it when its sidecar is ready.
See [worker maintenance](headless/README.md).

## Manual portrait benchmark

Build retroFITS and run Rebirth in windowed or borderless mode. At launch,
retroFITS writes `End\Mods\.retrofits-portrait-demo.json` with the capture
queue and a list of unsupported Blueprint-driven outfits. Copy the catalog
for a manual benchmark and start the worker after automatic capture finishes.

Run the worker built by `Build.cmd` with explicit paths:

```powershell
Start-Process -FilePath '.\build\portrait-target\release\retrofits-portraits.exe' -Wait -PassThru -ArgumentList @(
    '--portrait-demo',
    '"E:\path\to\FINAL FANTASY VII REBIRTH"',
    '"D:\path\to\copied-portrait-catalog.json"',
    '"D:\path\to\Poses"',
    '"D:\path\to\portrait-demo-output"'
)
```

Keep the game in windowed or borderless mode without moving or resizing it while
the **Generating assets…** cover is visible. For each outfit, the demo randomly
picks a saved pose from that character's folder and uses the reference pose if
no compatible saved pose is available. The demo keeps the game's current quality settings, prestreams
textures, and captures at 2× viewport resolution before exporting a transparent
1024 × 1024 PNG.
The demo prepares up to eight models at a time by default. Use
`--batch-size=N` to change the number staged. It rotates each model toward the
shared camera using the face and shoulder landmarks, checks alignment before
capture, and reuses the camera and
lights for the capture pass. PNG export runs in the background after the worker
matches the completed color and depth files.
Staged models retain their physics-settle state. The bridge checks evaluated
frames, alignment, and physics readiness before shooting. It keeps the pose
and UI state through capture, then exports the depth target once the worker
reports that the matching color PNG has finished writing.
The default batch mode retires the group after its final shot. Append
`--conveyor` to replace each completed model as the queue advances.
Append `--half-refill` to stage eight models and replace four completed
models at a time. Staged models turn toward the portrait rig while hidden
and settle asynchronously while earlier outfits are captured. Supported models
run native physics for two seconds and freeze before the camera handoff.
The **Generating assets…** cover shows screenshots exported, elapsed time,
and estimated time remaining. Append `--show-models` for a visible
inspection run without the cover.
`benchmark.json` records the selected poses, skipped outfits, attachment,
covered duration, model loading, rig handoff, capture and PNG export times,
PNG paths, and errors. Capture time also has separate timers for the bridge
request, waiting for the matched files, and acknowledging the completed shot.
The file wait also records when color became ready and how long the depth
pass took to become available afterward.
By default, Rebirth saves only the portrait square in the color screenshot.
The engine renders the full viewport before saving the crop. rePoser uses
the matching region of the full depth pass. Append `--full-frame` to save the
full color screenshot and crop it during export.
To benchmark compositing separately
with a recorded color PNG and matching depth HDR, use
`--portrait-demo-replay COLOR_PNG DEPTH_HDR OUTPUT_DIRECTORY`.

### Customize startup portraits

Create `End/Mods/retroFITS-portraits.json` in the Rebirth installation:

```json
{
  "lighting": "cool_rim",
  "poseDirectory": "D:/Portrait Poses",
  "poses": {
    "tifa": "reference",
    "cloud": "random",
    "aerith": "My Portrait Pose.tsv"
  }
}
```

Lighting presets are `vanilla` (default), `soft`, `neutral`, `gold`,
`gold_bright`, `blue_daylight`, `amber_softbox`, `cool_rim`, and `side`.
The gold presets require the stock night LUT or the RetroFITSNightGrade asset.
Each character uses a random compatible saved pose by default. Use
`reference` for the reference pose or enter the exact filename, including its
extension, from that character's pose folder under
`%LOCALAPPDATA%/retroFITS/Portraits/Poses`. Omit `poseDirectory` to use that default,
or point it at an existing pose library. The pose files can be used directly.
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
