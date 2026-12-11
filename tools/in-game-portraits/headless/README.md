# Native portrait worker

`Build.cmd` builds this Rust crate as a static library and links it into the retroFITS DLL with `src/NativePortrait.cpp`. The C++ code resolves Unreal calls by reflection and stages each outfit on the game thread. Rust selects the pose and lighting, composites the render passes, and publishes the finished portrait on a background thread.

Steam 1.005 uses native capture automatically. Capture begins when the title menu appears after the opening prompt. The worker applies the configured pose and prestreams textures, then uses the face and chest landmarks to aim the camera. The 2048 × 2048 render becomes a transparent 1024 × 1024 portrait.

Add bundled poses to `data/poses/<character>` and rebuild. Use `Character-PoseDescription-Number.tsv`, for example `Tifa-HandsOnHips-1.tsv`. Start numbering at `1` for each description. Give any supplied metadata sidecar the same filename followed by `.metadata.tsv`. Convert UUU exports to component-space pose TSVs before adding them.

Run `cargo test --locked --manifest-path tools/in-game-portraits/headless/Cargo.toml` from the repository root. Check title-menu generation and portrait display on Steam 1.005. The run's `benchmark.json` records the lighting preset, pose, render scale, and output.
