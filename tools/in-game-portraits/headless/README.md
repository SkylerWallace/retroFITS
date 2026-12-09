# Headless portrait worker

`Build.cmd` builds this Rust crate as a static library and links it into the
retroFITS DLL. Supply a compatible UE4SS runtime ZIP when building from
source. Set `RETROFITS_UE4SS_BUNDLE` to its absolute path or place it at
`build/retrofits-ue4ss.zip`. At the ZIP root, include `UE4SS.dll`,
`UE4SS-settings.ini`, `VTableLayout.ini`, `UE4SS_Signatures/`, `Mods/shared/`,
and the runtime notices. The tested Rebirth 1.005 bundle includes
`Mods/UE4SS1005Fix/dlls/main.dll` and the x64 files `vcruntime140.dll`,
`msvcp140_atomic_wait.dll`, and `msvcp140_codecvt_ids.dll` under `VC143/`.
The resulting DLL embeds the ZIP and needs no separate runtime download
when installed.

The verified archive is byte-for-byte identical to the local
`reposer-ue4ss.zip` build input. Its runtime identifies as UE4SS 3.0.1 Beta #0,
Git revision `c0a8d4c`. The archive SHA-256 is
`0bfd03956c40a589eec3959ec3204b02e1a59e198f18d06ffbbd69e18d698c02`.

The initial import came from rePoser at
`bc7383eaeffc1532808d8a261225a3f90b057987` with the tested portrait changes
from the local working tree. Both projects can build independently.

Add default poses to `data/poses/<character>` and rebuild to embed them.
Use `aerith`, `barret`, `cait`, `cloud`, `red`, `tifa`, or `yuffie` for
the folder name. Include the pose file and, if present, its
`<filename>.metadata.tsv` animation sidecar. Convert UUU exports to
component-space pose TSVs before adding them to the library. Thumbnails and
scene settings are excluded.

The bundled library also contains poses for Cid, Sephiroth, Vincent, and Zack.
Startup capture selects poses for characters supported by the FITS outfit catalog.

| Files | Update guidance |
| --- | --- |
| `src/bridge.rs`, `capture.rs`, `frame.rs`, `uuu_pose.rs` | Compare with the equivalent rePoser source files and port capture or pose fixes together. |
| `RetroFitsPortraitPose/Scripts/main.lua` | Bring over game bridge fixes. Preserve the extra `reference` pose handling in `batch_stage`. |
| `src/standalone.rs` | Bring over runtime compatibility changes. Keep the embedded bundle path. |
| `src/desktop*.rs`, `installation.rs`, `setup.rs`, `main.rs` | Small headless adapters. Preserve the retroFITS app-data paths and entry points. |
| `src/portrait_demo.rs`, `portrait_bank.rs`, `data/portrait-template/` | Preserve the editor-free worker, per-outfit package naming, and sidecar publication when porting improvements. The template contains cooked package metadata with the original pixel payload removed. |

Run `cargo test --locked` with the same bundle variable after porting changes,
then verify startup generation and portrait hover on the supported Steam build.
