# retroFITS Collection profile

Collection tooling accepts a local outfit plan through `--plan`. The plan
describes each outfit's cooked registration, effects, and acquisition rules.

`Mods/.retroprofiles` contains five loadable preview profiles for the
Kalm shop and the three weapon chests with both confirmed acquisition IDs
and matching downloaded plugins. To test them, install the corresponding
outfit plugins under `End/Mods` and copy the profile files into
`End/Mods/.retroprofiles`. The Kalm offers use the standard 1,000 gil
price. The profiles apply to the exact primary variants in the plan.
Other variants bundled by an outfit author can still appear in FITS.

Use a retroFITS build with rarity, display name, and variant visibility support.
The staged profiles include planned stat modifiers and native materia IDs.
Set a variant's `hidden` field to `false` to expose it for testing.

Stat and materia effects are still equipment previews. Max HP and Max MP
targets are listed in FITS Info.

Unresolved unlocks stay out of the loadable profiles because a missing
acquisition rule makes an imported outfit available immediately. Confirm
native shop and quest IDs, event hooks, and additive ports before including
those outfits in the Collection. The five staged profiles match their
planned registrations and acquisition IDs in the 1.005 catalog. Changing
room and Beachwear support are ready for in-game verification. Native
companion-card checkout remains a separate integration task.

The staged files are independent of local test profiles.

## Batch outfit portraits

### Export and render an installed outfit

`Portrait-Generate.cmd` chains the existing local Rebirth UModel exporter,
PSK importer, material preparation, and portrait renderer. Supply a Collection
key and an outfit-specific UUU pose. The installed game packs are read-only;
each run writes to `build/portrait-generation/<outfit>/<timestamp>/`.

```powershell
& .\profiles\collection\Portrait-Generate.cmd --outfit 459-tifa --pose 'D:\Portraits\Tifa.uuupose'
```

The tool resolves direct registered skeletal mesh paths from the local plan supplied through `--plan`.
Pass a directory to `--pose` to render every capture in it, reusing the single
export and prepared Blender model for all poses.
Metadata/actor registrations require the exact mesh package via `--package`.
The Tifa studio recipe can infer material rules for other Tifa outfits; review
the generated render report for UV mismatches and unconfigured materials.
Other characters need a compatible studio configuration. Use `--draft` for
a smaller preview or `--export-cache` to reuse a previously verified export.

Add `--beachwear` to also render a shop-style PNG in the run's `beachwear/`
directory. The normal portrait is kept intact. The separate clothing pass
uses the same pose, camera, and lights, with a translucent neutral silhouette
behind it. Review the material classification in the accompanying JSON,
particularly for outfits that combine body and clothing in one material.

For UUU captures, billboard rendering automatically estimates face yaw using
the two eye bones and nose bone. If the face is over 35 degrees from the
camera, the entire posed outfit rotates horizontally to a natural 15-degree
angle. The original pose file, facial expression, and local bone transforms
are unchanged. The render report records the correction. Set
`billboardStyle.autoFaceCamera` to `false` for intentionally profile-facing
shots, or use `cameraYaw` for a manual camera angle.

### Capture UUU poses in-game

`UUU-Capture.cmd` runs `uuu_capture_batch.py`, a Windows UI batch utility
for UUU v4.11.6. Equip the outfit manually, select its actor in the UUU
overlay, enable pose editing, and use the 2560 × 1440 overlay layout
from `uuu_capture_tifa.example.json`. Copy it to `uuu_capture_tifa.json`
and set `poseDirectory` to your local preset folder. Open both load and save dialogs once and
confirm they point at the configured UUU pose folder; close the dialogs.
Run the launcher, enter an outfit label, then switch to the game within
eight seconds. F12 (or switching away from the game) aborts the batch.

The default Tifa configuration captures every `.uuupose` in the Approved
folder (excluding temporary batch captures). Edit `uuu_capture_tifa.json`
or pass another `--config` file to change the directory, explicit list,
or calibrated coordinates. Use `"poses": "all"` for automatic discovery.
The tool loads each exact filename, waits for physics, saves under a unique
temporary name, checks the resulting skeleton and body rotation data, and
moves the new file into a timestamped `build/uuu-captures/<outfit>/` folder.
Original presets are not overwritten. Each run has a JSON capture report.

```powershell
& .\profiles\collection\UUU-Capture.cmd --plan
& .\profiles\collection\UUU-Capture.cmd --outfit ExampleJacket --limit 1 --min-bones 1500
& .\profiles\collection\UUU-Capture.cmd --outfit ExampleJacket --min-bones 1500 --settle 3
```

If the Pose Editor moves, supply `--editor-origin X Y` with the center of
the Load pose button in game-client pixels (for example `--editor-origin
1080 185`). This offsets both editor buttons for that run without moving
the centered file dialogs. Keep the overlay open and stationary during capture.

The capture utility checks foreground window, client size, and visible red
UUU buttons. If a guard fails, it stops rather than clicking an unknown UI.
Run the one-pose smoke test before a full batch. Wind and game physics can
still create variation; the settling delay is not a guarantee of stillness.

The [vanilla pose catalog](PortraitPoses.md) maps each reference portrait to
its sprite and candidate game animations.

Run `portrait_batch.py` in background Blender. It walks the planned outfits in
`ReleasePlan.json`, keys jobs by Nexus ID and character (for example,
`459-tifa`), and reports which exports and poses are missing. The reserve list
is outside the batch. All inputs and generated assets can live locally.

```powershell
$blender = 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe'
$script = './profiles/collection/portrait_batch.py'
$output = './build/collection-portraits'
& $blender -b --factory-startup --python-exit-code 1 --python $script -- plan --output $output
```

Save a local job config such as `build/portrait-jobs.json`. Paths in the config
are relative to its location. Export the exact outfit variant as a complete
character with its rig, hair, face, materials, and textures. For an actor
registration, assemble the Blueprint's mesh and materials first. Use a
`.blend` scene, `.glb`, `.gltf`, or `.fbx`. A Blender scene should have only
its subject's renderable geometry in the active view layer. Pack or retain
the source textures, including the hair and fabric alpha.

```json
{
  "profileRoot": "../profiles/collection",
  "outfits": {
    "459-tifa": {
      "model": "models/ExampleJacket.blend",
      "frame": 24,
      "sidecar": {"file": "Mods/.retroprofiles/ExampleJacket.json"}
    }
  }
}
```

Here, frame 24 is a posed frame in the source scene. Reuse the same pose
across compatible rigs by assigning a job's `"pose"` to a name in the
top-level `"poses"` object. Each preset has a `"rotations"` map from exact
bone names to local XYZ Euler angles in degrees and can specify an
`"armature"` object name. A job can supply both a frame and a preset to
apply rotations after the frame is evaluated. Review poses against bulky
outfits for clipping.

```powershell
$config = './build/portrait-jobs.json'
& $blender -b --factory-startup --python-exit-code 1 --python $script -- render --config $config --output $output --outfit 459-tifa --draft
& $blender -b --factory-startup --python-exit-code 1 --python $script -- render --config $config --output $output
```

The studio renders a soft key, fill, and rim light into a 1920 × 1080 RGBA
PNG. The transparent world provides the cutout directly. The default view
faces a character that looks along Blender's negative Y axis. Override
`"view"` with an XYZ direction from the model toward the camera. The
humanoid crop removes the lower 42% of posed height, aiming for a crop near
mid-thigh like FITS Info. Red XIII and Cait Sith default to full body.
`"crop"` overrides the fraction. Drafts go into `drafts/` and production
images into `png/`. The batch continues past missing or failed jobs and
reports an incomplete render with a nonzero exit status.
Set `"exposure"` in a job to adjust the studio exposure in stops.

### Calibrated character studio mode

For a prepared outfit `.blend`, set `"studio"` on the job to use a
character-specific master scene instead of the generated studio above.
This preserves the master camera, lighting, world, color management,
resolution, and pose. An optional `"uuuPose"` path imports a `.uuupose`
directly into the outfit's compatible rig using `portrait_uuu.py`. The
importer converts absolute Unreal parent-local transforms to Blender pose
offsets, retaining matching corrective and outfit-specific bones. Defaults
are `"uuuUnitScale": 1.0` for the tested centimetre-scale Rebirth exports
and `"uuuTree": 0`. Without a UUU pose, the master's saved pose is used.
The pipeline validates shared bone rest transforms and exact UV layouts
before reusing materials. Additional outfit bones remain in their rest pose;
review cloth/hair clipping and any reported missing texture maps.

The `studio` object specifies `template`, `sourceRig`, `sourceMesh`,
`targetRig`, `targetMesh`, and a `materials` object keyed by the imported
material names. Supported material rules are `reuse` (exact matching UVs),
`standard` (use the template's Rebirth shader with the outfit's C/N/Mg/O/Mr
maps), `hair` (copy the template hair graph with matching outfit maps),
and `skin` (retain the outfit maps and specify `normalGroup` for Unreal
normal conversion). For `reuse`, `standard`, and `hair`, specify a `template`
material name. Unconfigured materials are retained and reported. The master
scene and outfit source files are not overwritten.

The local `build/portrait-studio-test.json` contains a sample portrait recipe.
Calibrated studio drafts use half the template's native resolution; final
renders retain its native dimensions. Verify the game's intended aspect
ratio before cooking the resulting PNG.
Set an optional `"exposureOffset"` (in stops) within `studio` to compensate
for a darker outfit without moving or replacing the master lights.
Studio mode also detects degenerate imported custom normals (nearly all
pointing in one direction despite varied face geometry), clears that invalid
layer, and reports the correction. Valid custom normals are retained.
Set `"saveBlend": true` to save a reviewable studio scene alongside each PNG.
For a Tifa-style menu billboard, set `"billboardStyle"` in the studio job.
The default composition uses a 1024-square transparent canvas, head X
at 29% of the width, top margin 1.6%, and full subject height 118% of the
frame (lower legs cropped). Override `headX`, `topMargin`, `subjectHeight`,
`cameraElevation`, `look`, or `exposure` as needed. This mode uses a separate
directional key/fill/rim lighting arrangement; the source studio is unchanged.
For verified shared skin geometry with incorrect imported weights, set an
optional `"skinWeightRepair"` with `"joints"` (rest bone names), `"radius"`,
and `"tolerance"` in mesh units. Only matching skin vertices within the
specified joint regions receive the master skin weights; unmatched vertices
and clothing remain unchanged. Do not enable this for unrelated body meshes.

Import the production PNGs as UI `Texture2D` assets with alpha in the
game-compatible Unreal project and cook/package them in a mounted content
pack. Use the resulting object path as the job's `"cookedPortrait"`, such as
`/ExampleJacket/UI/T_FITS_459_tifa.T_FITS_459_tifa`. The batch stages the profiles
after this packaging step.

For a shop-specific texture, also set `"cookedShopPortrait"` to the cooked
object path. The stage command checks for the corresponding PNG under
`beachwear/` and writes `shopPortrait` to the same exact profile entry. The shop
texture places the gray mannequin and colored clothing in a framed photo.
Either field can be staged independently. `import_portrait_textures.py`
can import both sets into a game-compatible Unreal Editor project using
the local staging directory's `jobs.json`; the editor and cooking step
are required before deploying the profiles.

```powershell
& $blender -b --factory-startup --python-exit-code 1 --python $script -- stage --config $config --output $output
```

The staged copies appear under `sidecars/` with the same paths as their
source files. Each update uses the plan's exact registration or match by
default. If the plan lacks a verified identity, set `"sidecar.entry"` to the
source entry's character, name, and exact asset (or its registration's mesh
or actor). Point jobs at the intended outfit profiles and deploy the
staged copies alongside the cooked texture pack. Check the pose, crop, and
alpha in FITS Info before shipping.

## Public release requirement

Additive outfit plugins can use Vortex's normal `End/Mods` deployment.
Collection profiles go in `End/Mods/.retroprofiles`. Verify deployment,
duplicate suppression, outfit selection, and disabling in Vortex before
shipping. The stock conversion sources below use a separate deployment route.

The retroFITS DLL must perform stock-to-standalone conversion itself. Vortex
can download and unpack the original archives into separate source folders
for retroFITS. That keeps archive extraction in the existing Collection
install flow and lets the DLL work on the unpacked IoStore files without
mounting the original stock replacements.

The native conversion still needs to rewrite cooked package names, package
and export references, and container metadata into a unique namespace for
each outfit. It should reuse retroFITS' in-process game codecs and
compatibility cache, then register the resulting mesh with the Collection's
profile effects and acquisition rules. Failed conversions should identify
the affected outfit and leave the original files intact. The Collection
requires no separately installed conversion tools or redistributed models.

The DLL supports version-pinned stock conversion recipes. A recipe contains
rewritten asset paths, IDs, indexes, and package headers. The mesh, material,
texture, and other object payloads come from the player's original download.
The DLL checks both IoStore source files against their SHA-256 fingerprints,
rebuilds the container in the compatibility cache, and then applies its
usual 1.005 mesh preparation.

For a local test with an authorized conversion template, put the original
`.utoc` and `.ucas` under the plugin's `Content/Paks` directory as
`.rfutoc` and `.rfucas`. Keep the template's `.rfplugin` descriptor, `retroFITS.json`,
and `stockfit.rfmap` beside `Content`, with the whole plugin under
`End/Mods`. Use the original archive version listed in
`StockArchives.json`. retroFITS prepares the standalone copy in
`End/Mods/.retrocache` when the game initializes.

These templates unlock the outfits for private testing. Public Collection
packaging still needs Vortex deployment rules and resolved release
acquisition sources.

## Developer conversion prototype

`prepare_stock_fit.py` is a local preparation prototype for the compatible
stock replacements in `StockArchives.json`. Batch mode takes the Vortex
Rebirth downloads directory, verifies the exact archive versions by filename
and SHA-256, and writes one independent retroFITS plugin per outfit. It reads
descriptions, stats, materia, rarity, and acquisition from `ReleasePlan.json`.
The downloaded archives stay intact.

Run with Python 3.9 or later, 7-Zip, a local copy of the FFVII Rebirth Mesh
Patcher, and a local Oodle DLL. For example, from this directory in PowerShell:

```powershell
python prepare_stock_fit.py --downloads "$env:APPDATA/Vortex/downloads/finalfantasy7rebirth" `
  --output "./prepared/Mods" --mesh-patcher "C:/tools/mesh-patcher" `
  --oodle "C:/path/to/oo2core_7_win64.dll" --seven-zip "C:/Program Files/7-Zip/7z.exe" `
  --private-test
```

Keep the source replacements out of Vortex's game deployment while testing
their generated FITS. Copy the generated plugin folders to `End/Mods`
with Rebirth closed. A fresh output folder makes it possible to verify a new
batch before replacing an existing installation. The tool refuses to
overwrite a plugin. With `--private-test` omitted, it also refuses outfits
whose release acquisition has no resolved source.

Keep this prototype and its dependencies out of the public release. It
provides a reference for validating the native rewrite against the original
archives. Native beachwear checkout and affinity remain separate work.
## Build portraits from a Nexus archive

Copy `portrait-tools.example.json` to a local configuration file and fill in the paths. Paths can be absolute or relative to that file. Run the following from the repo.

```bat
profiles\collection\Build-OutfitPortrait.cmd --tools "D:\RebirthTools\portrait-tools.json" --archive "D:\Downloads\Outfit.zip" --outfit 459-tifa --silhouette
```

The command exports the selected mesh in isolation, fills missing texture dependencies from the local game, builds a Blender scene, renders the portraits, and cooks them into a standalone content plugin. The output is under `portrait-builds` by default. Each run has a separate folder with its PNGs, logs, and a `deploy/End` tree containing the cooked plugin and updated profile. Review the rendered files and merge that tree into the same game installation when ready. The original outfit must be deployed separately. The command leaves the game installation untouched during the build.

### Separate downloads

- **Python 3.11 or newer** runs the command. Set the `PYTHON` environment variable if the launcher should use a specific executable. [Python downloads](https://www.python.org/downloads/)
- **FFVII Rebirth 1.005** supplies the base model and texture dependencies. Set `gameEnd` to the game's `End` directory.
- **Blender 5.2**, a **Rebirth-compatible UModel** build (the workflow uses the Rebirth v5 exporter), and the **PSK importer and reader** are required for extraction and rendering. Each `pskImporterPaths` entry should be a folder that Python can import the corresponding package from. [Blender downloads](https://www.blender.org/download/)
- **7-Zip** is required for `.7z` and `.rar` sources. ZIP archives use Python's built-in reader. [7-Zip downloads](https://www.7-zip.org/)
- A **Rebirth-compatible Unreal Editor and End project** are required for cooking. The project must support Python texture import and the Alpakit `PackagePlugin` automation command for Rebirth Windows shipping DLC. Supply the editor executable, `RunUAT.bat`, and writable project path from that setup. Use `--preview-only` when you only need PNGs.

The project distributes the workflow scripts and pose presets. Users obtain the editor, game files, third-party binaries, and original outfit archives from their respective sources. Epic restricts Engine Tools distribution. Obtain permission for any publishing of generated portraits that use another author's artwork. [Unreal Engine EULA](https://www.unrealengine.com/eula/unreal?lang=en-US) · [Nexus Mods file submission guidelines](https://help.nexusmods.com/article/28-file-submission-guidelines)

### Supported archive inputs

- A verified 1.005 additive outfit in `ReleasePlan.json` with a known exact mesh registration. Use `--outfit <Nexus ID>-<character>` if the file name yields multiple matches or no match. For a known actor-based registration, supply the exact skeletal mesh package with `--package`.
- An original stock replacement listed in `StockArchives.json` with a matching SHA-256 and a corresponding `stockfit.rfmap`. The generated profile targets the standalone FIT from that recipe. Deploy its existing StockSources template and source archive separately.

Use one container set per run. For a multi-variant additive download, extract the intended variant into a single-set ZIP. Stock replacements require the original archive to preserve the recipe's fingerprint. Use `--character`, `--pose`, or `--output` to override those inputs. Arbitrary legacy archives, texture-only packs, and outfits without a verified registration are outside this workflow.

For an outfit that needs geometry repairs, run with `--preview-only --save-blend`. Open the posed scene in Blender to make the repair with the portrait camera and lights already in place. For example, closing a gap at the wrist may require a donor mesh and a seam adjustment.

### Resume after Blender edits

Keep the run's `resume.json`. Save the corrected scene over the posed file in the run's `renders` folder, or pass a separate copy with `--scene`.

```bat
profiles\collection\Build-OutfitPortrait.cmd --tools "D:\RebirthTools\portrait-tools.json" --resume "D:\Portraits\run\resume.json" --scene "D:\Portraits\Tifa-corrected.blend"
```

Resume renders the saved camera, pose, materials, and any added meshes. It uses the outfit identity and silhouette settings from the original run. Use `--silhouette` or `--no-silhouette` to override the shop pass, and repeat `--body-material` or `--silhouette-material` for added meshes. The scene's resolution and Cycles sample count are used unless overridden. The new renders, cooked pack, and profile go into a separate `resume-...` folder beside the manifest, or under `--output`. Use `--preview-only` to review the Blender edits before cooking.

## Render a portrait from a Blender model

`Render-Portrait.cmd` renders a textured, rigged `.blend` into a transparent PNG. Use a scene with one visible armature-bound mesh, or select it explicitly with `--mesh`. For an exported PSK mesh, prepare a Blender model first with the existing export and preparation workflow below.

```bat
profiles\collection\Render-Portrait.cmd --model "D:\Outfits\model.blend" --character yuffie --silhouette
```

The launcher uses Blender 5.2 by default. Set the `BLENDER` environment variable to your `blender.exe` path if it is installed elsewhere. Run the launcher with `--help` for the complete switch list.

| Switch | Behavior |
| --- | --- |
| `--character cloud\|barret\|tifa\|aerith\|red\|yuffie\|cait-sith` | Overrides detection from Rebirth character IDs in the mesh, rig, and material names. Required when those IDs are absent or conflict. |
| `--pose "file.uuupose"` | Uses a captured pose. Without a local default capture, the renderer uses the pose saved in the Blender scene. |
| `--output "folder"`, `--name "T_FITS_example"` | Sets the destination and filename stem. The default is `portraits` under the current directory. |
| `--silhouette` | Also renders a `_shop.png` silhouette. Use `--silhouette-opacity` or `--silhouette-color` to change its appearance. Repeat `--body-material` or `--silhouette-material` to classify custom skin or hair slots by their exact Blender material names. |
| `--face-camera` / `--no-face-camera` | Controls auto-facing. It is enabled by default for humanoid characters when no yaw is specified. |
| `--normalize-height` / `--no-normalize-height` | Uses the head bone as a screen-space anchor by default when available. Model bounds drive the crop when disabled. |
| `--vertical-offset 0.04`, `--scale 1.1`, `--yaw 20`, `--exposure 0.2` | Moves the subject up by 4% of the frame, enlarges it by 10%, sets the camera angle, or overrides exposure in stops. |
| `--texture-dir "exports"`, `--keep-hair-materials` | Supplies additional opacity and normal maps for the texture-driven hair shader or retains the model's authored hair materials. The shader keeps the outfit's RGB texture. |
| `--reset-bones "LvSkirt"` | Resets matching bones after applying the pose. Repeat for multiple patterns. Useful for cloth captured mid-swing. |
| `--resolution 512 --samples 12`, `--save-blend` | Sets preview quality or saves a posed Blender scene alongside the PNG. |

The command produces local assets for review. Use the texture cooking and profile workflow above to add the PNGs to Rebirth.
