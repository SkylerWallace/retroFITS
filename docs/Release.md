# Standalone GitHub release

Build from the repository root with `Build.cmd`. Upload the DLL directly as a GitHub release asset.

Keep the asset filename `D3DCompiler_43.dll` so Rebirth loads it. Link to `docs/Install.txt` and `MeshCompatibility.LICENSE` in the release notes, and record the tested game version and build number. Verify that the downloaded DLL's SHA-256 matches the build. Before publishing, smoke-test the release DLL on the supported game build by loading a save and opening FITS in Materia & Equipment.

Publish the Immersive Collection separately. Its Nexus Mods dependencies, sidecars, and portrait pack belong in the Collection distribution. The [Collection notes](../profiles/collection/README.md) describe its staging and packaging.

The default build ships without local stock conversion recipes. An authorized recipe bundle can be built locally with `Build.cmd --with-local-stock-recipes` and a resource script at `private/src/StockFitRecipes.rc`. Review the contents and distribution permissions of any recipe bundle before publishing a DLL that includes it.
