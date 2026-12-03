# Standalone GitHub release

Build from the repository root with `Build.cmd`. Package these files at the root of a ZIP named `retroFITS-<version>-win64.zip`.

| File in ZIP | Source |
| --- | --- |
| `D3DCompiler_43.dll` | `build/D3DCompiler_43.dll` |
| `Install.txt` | `docs/Install.txt` |
| `MeshCompatibility.LICENSE` | `MeshCompatibility.LICENSE` |

Keep the DLL filename as listed so Rebirth loads it. Put the tested game version and build number in the release notes. Verify that the ZIP expands to those three files and that the extracted DLL's SHA-256 matches the build. Before publishing, smoke-test the exact packaged DLL on the supported game build by loading a save and opening FITS in Materia & Equipment.

Publish the Immersive Collection separately. Its Nexus Mods dependencies, sidecars, and portrait pack belong in the Collection distribution. The [Collection notes](../profiles/collection/README.md) describe its staging and packaging.

The default build ships without local stock conversion recipes. An authorized recipe bundle can be built locally with `Build.cmd --with-local-stock-recipes` and a resource script at `private/src/StockFitRecipes.rc`. Review the contents and distribution permissions of any recipe bundle before publishing a DLL that includes it.
