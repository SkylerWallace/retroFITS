# In-game portrait capture

On Steam 1.004 and 1.005, retroFITS finds outfits missing portraits and generates their artwork when the title menu opens after the opening prompt. It prestreams outfit textures, applies a saved pose, and uses face and chest landmarks to aim the camera. The square crop uses rePoser's character-specific framing anchored to the head. The worker captures a 2048 × 2048 color image and publishes a transparent 1024 × 1024 texture.

While portraits are generating, the black **Generating assets…** screen shows a spinner, progress bar, portrait count, and estimated time remaining. Rebirth ignores keyboard, mouse, and controller input during the batch. Controls resume when the cover closes.

retroFITS keeps author-supplied portraits. By default it captures the base outfit once per family. Variants without authored artwork or an individual pose inherit the base portrait on startup and when it is refreshed, even if an earlier test generated individual textures for the variants.

Create an empty `End/Mods/.retrofits-capture-portrait-variants` to opt into individual variant portraits. To test generated artwork for an outfit that includes its own image, use `End/Mods/.retrofits-ignore-included-portraits` and remove that marker when finished.

## Capture and publication

The default preset captures color through Rebirth's viewport and uses a separate depth pass for transparency. retroFITS suppresses the screenshot success popup for its own captures. Each raw color PNG is written to the portrait's work folder and removed after successful publication. Manual screenshots stay in Rebirth's screenshot folder. If the game build lacks a verified filename hook, retroFITS copies the raw PNG from Rebirth's screenshot folder and removes only its work copy.

For a saved pose with a compatible animation clip, the worker evaluates the saved frame, disables secondary physics, turns the model to camera, enables simulation with world wind disabled, and freezes it after two seconds. It combines the settled body pose with the saved facial animation when available. Poses without a compatible clip use their stored bone transforms.

The worker preloads up to eight models and refills four slots at a time. PNG export and cooking continue in the background while the game prepares subsequent outfits. A failed capture leaves any previous portrait available.

Portrait packs live in `End/.retrocache/portraits`. The running game attaches the cooked texture to the outfit even if that texture already existed in its mounted cache. Under `%LOCALAPPDATA%/retroFITS/Portraits/<run>`, `benchmark.json` records the queue, unsupported Blueprint-driven outfits, selected poses, and stage, render, export, and bake timings. `bake.log` records publication results.

Steam 1.004 automatically writes PNGs to `End/.retrocache/native-portraits` and records the generated artwork in `End/Mods/.retroprofiles`. If the cached artwork is missing, retroFITS queues a replacement on the next launch.

## Customize startup portraits

Create `End/Mods/retroFITS-portraits.json` in the Rebirth installation:

```json
{
  "lighting": "cool_rim",
  "poses": {
    "tifa": "reference",
    "cloud": "random",
    "aerith": "Aerith-HandOnHip-2.tsv"
  }
}
```

Startup capture uses the [bundled rePoser Default preset](headless/data/Default.lighting.json)
when `lighting` is omitted or set to `default`. Other lighting presets are
`vanilla`, `soft`, `neutral`, `gold`,
`gold_bright`, `blue_daylight`, `amber_softbox`, `cool_rim`, and `side`.
The Gold presets apply the original exposure, white balance, vignette, and night color grade using the stock Gold Saucer LUT or an installed RetroFITSNightGrade asset.
By default, startup capture shuffles each character's bundled poses and uses
each pose once before repeating the shuffled order. Use
`reference` for the reference pose or enter the exact filename, including its
extension. Existing settings using the earlier filenames still work.
[Available portrait poses](../../docs/OutfitMetadata.md#available-portrait-poses)
The character keys are `cloud`,
`barret`, `tifa`, `aerith`, `redXIII`, `yuffie`, `caitSith`, `vincent`, `cid`,
`sephiroth`, and `zack`.
Use [`portraitPose` in the outfit sidecar](../../docs/OutfitMetadata.md#generated-portrait-poses)
to override the character setting for one outfit.
The benchmark records the lighting preset and selected saved pose for each capture.
If a saved pose does not match an outfit's skeleton, capture uses that
outfit's reference pose and records the incompatible filename in the benchmark.

To update the framing or settings of existing generated portraits, create an empty file
named `.retrofits-regenerate-portraits` in `End/Mods` before launching Rebirth.
The worker removes it after a successful batch. The normal priority for
author-supplied portraits and the variant capture preference still apply.
