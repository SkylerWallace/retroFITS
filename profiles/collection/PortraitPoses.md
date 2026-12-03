# Vanilla portrait pose references

Each row describes the pose to reproduce for a Collection outfit. The sprite
suffix identifies the vanilla reference under
`Menu/Billboard/Common/U_Com_ChangeClothes_<suffix>_Sprite.uasset`.
The installed game indexes contain all 22 reference sprites. I exported their
textures and assembled the local reference sheet at
`build/pose-research/vanilla-portrait-reference.png`.
The motion packages listed here are leads found in the installed game indexes.
Selected frames are recorded below.

Player motion paths are relative to `End/Content/Motion/Player/` and omit
`.uasset`. Cutscene paths use the slash-separated paths from the local index.

| Character | Vanilla outfit | Sprite suffix | Pose to match | First clips or scenes to inspect |
| --- | --- | --- | --- | --- |
| Cloud | Ex-SOLDIER: First Class | `Cloud_01` | One hand over the shoulder holding the Buster Sword | `PC0000_Cloud/Battle00/B_Win01`. Match the sword and grip together. |
| Cloud | Ocean Chocobo | `Cloud_02` | Both hands on hips | Cloud's neutral menu and conversation idles. |
| Cloud | Wild Surf | `Cloud_03` | Both arms crossed | Cloud's neutral conversation idles. |
| Cloud | Midgar Infantry | `Cloud_05` | One hand on hip | Junon event `EV_JUNOE_8110`, uniform tracks `PC0000_08`. |
| Barret | Avalanche Cell Leader | `Barret_01` | Left hand on hip | Barret's neutral menu and conversation idles. |
| Barret | Junon Naval Crew | `Barret_02` | Left hand holding jaw | Junon events `EV_JUNOE_4011` and `EV_JUNOE_4500`, sailor tracks `PC0001_03`. |
| Tifa | Pride of Seventh Heaven | `Tifa_01` | Both arms crossed | `PC0002_Tifa/Neutral00/N_Idle08_1`. |
| Tifa | Majestic Glamour | `Tifa_02` | Both hands on hips | Tifa's neutral menu and conversation idles. |
| Tifa | Shining Spirit | `Tifa_03` | Hands touching | Tifa's neutral conversation idles. |
| Tifa | Midgar Infantry | `Tifa_04` | Saluting | Junon event `EV_JUNOE_4011`, uniform tracks `PC0002_06`. |
| Aerith | Independent Florist | `Aerirth_01` | Hands behind back | Aerith's neutral menu and conversation idles. |
| Aerith | Floral Delight | `Aerirth_02` | Hands held together | Aerith's neutral conversation idles. |
| Aerith | Pink Mermaid | `Aerirth_03` | Hands on hips, leaning forward, pout | Aerith's neutral conversation idles for the body. Check facial animation separately. |
| Aerith | Midgar Infantry | `Aerirth_04` | Salute with a one-eye wink and smile | Junon event `EV_JUNOE_4011`, uniform tracks `PC0003_06`. Also check `PC0003_Aerith/Facial00/F_Smile01` for a smile. The wink still needs a source. |
| Red XIII | Laboratory Escapee | `RedXIII_01` | Wide battle stance | `PC0004_RedXIII/Battle00/B_Idle01_0`, `B_Idle01_1`, and `B_Idle01_2`. |
| Red XIII | Hellhound | `RedXIII_02` | Less aggressive defensive stance | `PC0004_RedXIII/Battle00/B_Guard01_0`, `B_Guard01_1`, and `B_Guard01_2`. Compare with battle idle. |
| Yuffie | World's Greatest Materia Hunter | `Yuffie_01` | Catching her own punch | `PC0005_Yuffie/Battle00/B_Win01` and neutral gestures. |
| Yuffie | Summer Orange | `Yuffie_03` | Hands on hips | Yuffie's neutral menu and conversation idles. |
| Yuffie | Moogle Hat & Cape | `Yuffie_02` | Arms at sides, standing slightly sideways | Junon event `EV_JUNOE_2700`, Moogle tracks `PC0005_01`. |
| Yuffie | Wutai Pop Star | `Yuffie_04` | One hand outstretched, smiling | Gold Saucer event `EV_GOLDE_7575`, dance outfit tracks `PC0005_04`. Also check `PC0005_Yuffie/Facial00/F_Smile01`. |
| Cait Sith | Fortune-Teller Extraordinaire | `CaitSith_01` | Hands on hips | Cait Sith's neutral menu and conversation idles. Review the cat's pose separately from the moogle. |
| Cait Sith | Court Jester | `CaitSith_02` | One hand on hip, the other outstretched | `PC0007_CaitSith/Battle00/B_Win01` and neutral conversation idles. |

The neutral menu and conversation leads above correspond to
`Neutral00/N_MenuIdle01_1` and `Neutral00/N_TalkIdle01_1` through
`N_TalkIdle03_1` under each character's player motion directory.

## Frames previewed in Blender

| Reference | Blender action and frame | Local scene under `build/pose-research/` | What the frame gives us |
| --- | --- | --- | --- |
| Tifa Pride of Seventh Heaven | `N_Idle08_1`, 390 | `tifa-crossed-arms.blend` | Both forearms across the torso. Match the head angle and glove contact to the portrait. |
| Tifa Midgar Infantry | `EV_JUNOE_4011_PC0002_06_C0200`, 160 | `tifa-salute.blend` | Right-hand salute with left arm relaxed. |
| Aerith Midgar Infantry | `EV_JUNOE_4011_PC0003_06_C0200`, 168 | `aerith-salute.blend` | Right-hand salute. Still needs left hand on hip, body lean, wink, and smile. |
| Red XIII Laboratory Escapee | `B_Idle01_0`, 14 | `red-laboratory-escapee.blend` | Wide, lowered four-paw stance from the battle idle transition. |
| Red XIII Hellhound | `B_Guard01_1`, 6 | `red-hellhound.blend` | Lowered guard with more side profile and a raised tail. Preview uses the standard Red XIII mesh. |

These are pose previews with untextured meshes. The selected Blender action and
frame are already set in each scene. The exact portrait source animations
remain unidentified.

## Vanilla Tifa render baseline

The local baseline uses `PC0002_00_Tifa_Standard/Model/PC0002_00` with
`N_Idle08_1` at Blender frame 390. Import the PSA with UModel's companion
`.config` to honor its track-removal flags. For this PSK export, disable
imported vertex normals and smoothing groups so Blender computes smooth
normals. The imported normals produced visible patches on the shoulders
and thighs. Use Tifa's iris texture and the hair opacity map. The Blender
materials approximate the game shaders.

The packed scene, render settings, transparent PNG, and comparison with the
shipped texture are in `build/pose-research/` as
`Vanilla-Tifa-baseline.blend`, `vanilla-test-job.json`,
`Vanilla-Tifa-baseline.png`, and `Vanilla-Tifa-comparison.png`.

Export with the [Rebirth-specific UModel build](https://www.gildor.org/smf/index.php?topic=9160.0)
and review the clips on the character rig in Blender. The headless export
worked with PSK/PSA, followed by import into Blender using
[PSK/PSA Importer](https://github.com/DarklightGames/io_scene_psk_psa).
For each match, record
the source package, action name, frame rate, selected Blender frame, and any
prop or facial adjustments. Save the action on the outfit rig and use that frame
in the [portrait batch](README.md#batch-outfit-portraits). Review hand contact
and clipping after swapping outfits that share the rig.
