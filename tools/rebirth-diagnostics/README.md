# Rebirth Diagnostics

Use this optional PowerShell script to collect a mod inventory when reporting a crash on Steam 1.004 or 1.005. It writes a local text report without changing the game files, clearing the shader cache, or uploading anything.

## Collect a report

1. Close the game. Leave the mods and shader cache as they were when the crash occurred. Save any crash logs separately before launching again.
2. [Download Rebirth-Diagnostics.ps1](https://raw.githubusercontent.com/SkylerWallace/retroFITS/main/tools/rebirth-diagnostics/Rebirth-Diagnostics.ps1) to a writable folder such as Downloads. If the browser shows the script, use **Save link as** and keep the `.ps1` extension.
3. [Review the script](Rebirth-Diagnostics.ps1). If you're comfortable running it, right-click the file and choose **Run with PowerShell**. On Windows 11, look under **Show more options**. Administrator access is unnecessary.
4. Check the detected game version. Open `Rebirth-Diagnostics.txt` beside the script. Later reports have numbered filenames.
5. Review the report for filenames or mod names you prefer to keep private. Redact those lines before sharing the text file.

If PowerShell is blocked, leave your security settings in place. You can share a list of your Win64 DLLs, ASI plugins, shader mods, game version, GPU, and driver version instead.

## Choose a game folder

The script checks for a game beside it, then searches Steam libraries. If you play a separate copy of 1.004, Steam might point to 1.005. Open PowerShell in the script folder and substitute the folder containing `End` in this command.

```powershell
.\Rebirth-Diagnostics.ps1 -GameRoot 'D:\Games\FINAL FANTASY VII REBIRTH-1.004'
```

## Read the results

The quick scan checks stock paths and sizes, hashes executable files, and fingerprints shader files. It includes relative mod paths, DLL and ASI versions when available, and display adapter names and driver versions. Use `-NoGpu` to omit the adapter details. Adapters labeled `registry` can include previously installed devices.

- **Added** means the path was absent from the stock inventory. For an unknown game executable, the script only reports additions absent from both known inventories.
- **Modified** means the size or checked hash differs from the matching Steam version. Use `-FullScan` to check same-size changes in stock archives. This can read about 159 GiB.
- **Missing** means the scan did not find an expected stock file. The script skips this check if it encounters links or inaccessible folders.

Files on disk may be inactive. The report excludes common backups, generated caches, logs, saves, and unrelated file types. A listing alone does not establish which mods loaded or caused a crash.
