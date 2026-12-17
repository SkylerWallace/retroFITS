# Standalone Nexus Mods and GitHub release

Run `tests\OutfitCache.cmd`, `tests\OutfitRoster.cmd`, `tests\SaveState.cmd`, `tests\WeaponProfiles.cmd`, and `cargo test --release --locked --manifest-path tools/in-game-portraits/headless/Cargo.toml --target-dir build/portrait-target` from the repository root. In PowerShell 7, use `tools\PackageRelease.ps1 -Candidate 1` to build the standalone DLL and verify that `retroFITS.zip` contains only `End/Mods/retroFITS/D3DCompiler_43.dll`. The DLL embeds `reFramework.json` and the mesh converter, rebirth_addr, and reFramework licenses. Verify the current reFramework build discovers the client with no separate manifest installed. The script keeps each candidate in its own folder under `build/releases`. Use a new candidate number for any rebuild.

Run `tests\RebirthImports.cmd` against the freshly built DLL. It tests each supported filename separately with the game's named and numbered imports. Check startup on Steam 1.004 and 1.005 with each filename and confirm the address map and portrait hooks in `%TEMP%\retroFITS.log`.

Use the [release checklist](ReleaseChecks.md) and update the [Nexus description](Nexus.bbcode) with actual compatibility results. Promote the verified candidate without recompiling. Use its candidate number and recorded DLL checksum in `tools\PackageRelease.ps1 -Candidate <number> -Final -TestedHash <hash>`. Check the final ZIP and standalone DLL against `build/releases/2.0.0/SHA256SUMS.txt`.

After publication approval, upload retroFITS.zip to Nexus and publish both retroFITS.zip and the standalone DLL on GitHub. Use the section of the [release notes](ReleaseNotes.md) that matches the GitHub tag. Keep the candidates private.

Check the installation guide, author examples, release notes, and Nexus description for references to specific third-party outfits or weapons. Use generic examples such as `ExampleJacket` and `ExampleWeapon`. Keep vanilla names when they identify game data.

Verify that an outfit missing artwork receives a portrait at the title menu on both Steam 1.004 and 1.005, then check it in FITS.

Check the LOVELESS portraits with no VanillaPortraits.json installed. Try Alphreid in FITS, in a changing room, and in the field. Check movement, drawing, and sheathing in combat, then switch outfits.

Check all four cape and mask combinations on Alphreid and all four helmet and cape combinations on Dragon King Varvados. Toggle each Songstress tiara independently and check that the other jewelry stays visible as the camera pulls back. Test both outfit lists and changing room **Customize**, then restart and check the saved settings.

For portrait changes, check a family with cached variant textures. The default queue should contain only its base outfit, and the variants should show the base portrait after publication. For changes to pose evaluation, check an outfit with animated hair or cloth and confirm the rotate, settle, and freeze sequence in the run log.

For loose outfit changes, test a stock body replacement in ~mods without an outfit conversion recipe. Confirm Rebirth reaches the title menu, the outfit appears as a separate FIT, and a restart reuses the converted archive.

Keep the asset filename `D3DCompiler_43.dll` so Rebirth loads it. Link to `docs/Install.txt` and `MeshCompatibility.LICENSE` in the release notes, and record the game version and build number used for verification. Verify that the downloaded DLL's SHA-256 matches the build.

Publish the Immersive Collection separately. Its Nexus Mods dependencies, sidecars, and portrait pack belong in the Collection distribution. The [Collection notes](../profiles/collection/README.md) describe its staging and packaging.

The default build ships without local stock conversion recipes. An authorized recipe bundle can be built locally with `Build.cmd --with-local-stock-recipes` and a resource script at `private/src/StockFitRecipes.rc`. Review the contents and distribution permissions of any recipe bundle before publishing a DLL that includes it.
