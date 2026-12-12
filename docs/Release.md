# Standalone GitHub release

Build from the repository root with `Build.cmd` and upload the DLL directly as a GitHub release asset. Verify that an outfit missing artwork receives a portrait when the Steam 1.005 title menu opens, then check it in FITS.

For portrait changes, check a family with cached variant textures. The default queue should contain only its base outfit, and the variants should show the base portrait after publication. For changes to pose evaluation, check an outfit with animated hair or cloth and confirm the rotate, settle, and freeze sequence in the run log.

For loose outfit changes, test a stock body replacement in ~mods without an outfit conversion recipe. Confirm Rebirth reaches the title menu, the outfit appears as a separate FIT, and a restart reuses the converted archive.

Keep the asset filename `D3DCompiler_43.dll` so Rebirth loads it. Link to `docs/Install.txt` and `MeshCompatibility.LICENSE` in the release notes, and record the game version and build number used for verification. Verify that the downloaded DLL's SHA-256 matches the build.

Publish the Immersive Collection separately. Its Nexus Mods dependencies, sidecars, and portrait pack belong in the Collection distribution. The [Collection notes](../profiles/collection/README.md) describe its staging and packaging.

The default build ships without local stock conversion recipes. An authorized recipe bundle can be built locally with `Build.cmd --with-local-stock-recipes` and a resource script at `private/src/StockFitRecipes.rc`. Review the contents and distribution permissions of any recipe bundle before publishing a DLL that includes it.
