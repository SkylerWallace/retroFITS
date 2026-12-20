# retroFITS 2.0.1

Both fixes were verified in game on the local build. The public DLL and ZIP match candidate 1 by SHA-256.

# retroFITS 2.0.0 single-DLL release checks

The reissued ZIP matches candidate 2 byte for byte. The standalone DLL and
the only file in the ZIP have the same SHA-256. The manifest and three
license resources match their source files.

| File | SHA-256 |
| --- | --- |
| D3DCompiler_43.dll | `A04B5AA2412882A82B31287BA178FDD4418E204FC32616FF8AA18C15EF3EC584` |
| retroFITS.zip | `5896AEB4B8839045516AF71B5E5F692014DFB0E5ADFA9D1CD8607222841531D3` |

All nine import checks passed, along with the cache, roster, save state,
weapon, preferences, and portrait tests. Steam 1.005 (build 23447986)
reached the title screen with the reissued reFramework 1.1.0 DLL. The
framework started retroFITS from `End/Mods/retroFITS` with no external
manifest. This run did not cover gameplay, Steam 1.004, or Epic.

# retroFITS 1.3.0 release checks

Candidate 1 was built from `fb853e4` with the 1.3.0 version and packaging updates. The final package uses the tested DLL without recompilation. All three ZIP entries matched their source files.

| File | SHA-256 |
| --- | --- |
| D3DCompiler_43.dll | `314F88C602BFB3CF8F957BCDD7D521B1A2046CA6D3DEBB56E72B90C6FDD068F8` |
| retroFITS-1.3.0.zip | `0FD281A03AF2F101EFC2FECA9CC404E308EBB5C386F1111416FDDCB3C22E757B` |

All nine import checks passed. All 34 isolated Windows startups reached the portrait input guard with both screenshot hooks installed. Each Steam version passed nine standalone launches and eight with a second test DLL using the default filename. Steam 1.004 verified 212 of 212 runtime bindings and Steam 1.005 (build 23447986) verified 234 of 234.

Cache, roster, save state, weapon profiles, weapon registration, inventory fixtures, and six portrait tests passed. The startup runs ended before gameplay. Epic and Steam Deck remain unverified.

## Pending gameplay checks for 1.3.0

- [ ] Check all four mask and cape combinations on Cloud and all four helmet and cape combinations on Barret. Verify each Songstress's tiara at different camera distances and confirm the remaining jewelry stays visible. Check both lists, changing rooms, and saved choices after restart.
- [ ] Verify scripted costumes during the Chapter 12 play and restored appearances afterward. Test Pause on keyboard and controller during and outside the play. See the [LOVELESS checklist](#loveless).

The earlier Shader Injector and local D3D12 wrapper conflict remains unresolved.

# retroFITS 1.2.0 release checks

## Release files and startup tests

The standalone GitHub DLL and the Nexus ZIP match candidate 6 byte for byte. The ZIP contains the same DLL, the installation guide, and the mesh converter license.

| File | SHA-256 |
| --- | --- |
| D3DCompiler_43.dll | `64646BBB2928BCCCC75D1E68F8905BA9F2FB14982F84FA632C65B6FAD14E3CE9` |
| retroFITS-1.2.0.zip | `EC90BFF11EE41A92DBC8B90791EBC6D4ECDB6FA7AB92470ABA4FFE22915DB8CE` |

All 34 isolated Steam startups verified the runtime bindings and installed the portrait hooks. Each test stopped after the portrait input guard installed. For the paired tests, a second test DLL occupied the default filename and recorded its own startup.

| Steam version | Each filename alone | Alternate filenames with a second DLL | Runtime bindings per run |
| --- | --- | --- | --- |
| 1.004 | 9/9 | 8/8 | 212/212 |
| 1.005 (build 23447986) | 9/9 | 8/8 | 234/234 |

The release passed all nine import tests, the cache, roster, save state, and weapon tests, and all six portrait tests. The inventory tests used fixtures. Gameplay checks still pending are listed below.

## Outfit lists

- [ ] On Steam 1.004 and 1.005, use a save with Hellhound unlocked, no custom outfits, and no Elemental pair on Red XIII's armor. With modifiers enabled, highlight Hellhound in FITS without confirming. Alternate between Standard and Hellhound, then cancel. Equip Hellhound and verify fire resistance. Switch to Standard and select Hellhound as a Dress only. Verify that the appearance changes without granting fire resistance.
- [ ] On Steam 1.004 and 1.005, compare short, exact-fit, and long names in FITS, Outfit Appearance, and variant lists. Check a favorite, a localized name, and an imported name longer than 63 characters. Verify normal text size and three literal periods on overflowing names.
- [ ] Highlight a long name with the keyboard and controller. After half a second, only the highlighted name should scroll. Check both ends of the scroll, move the highlight and verify the previous name resets immediately. Mouse hover alone should have no effect.
- [ ] Sort, favorite, scroll through recycled rows, and change characters while a name scrolls. Check clipping at different resolutions and verify stock equipment labels after closing FITS.

## Cait Sith and his moogle

- [x] Verify the separate companion spawn call on both Steam layouts. Check the seven Ever Crisis pairings against the installed catalogs and compare the cooked meshes with the 215-bone moogle skeleton.
- [ ] Preview two paired outfits, cancel, then confirm one in FITS and another in a changing room. Check mounted movement, battle summons, save reload, and return to an unpaired outfit. Both models should follow the visible outfit without changing the equipped FIT's effects.

## Changing rooms

- [ ] Compare a high-resolution Dresscode texture and a sprite portrait with FITS Info. Scroll away and back, reorder the grid, switch characters, and exit. Check shared textures and single-level PNGs.
- [ ] On Steam 1.004 and 1.005, confirm an appearance-only outfit, change the equipped FIT, save and reload, then choose Match Equipped Outfit. Verify stats, Materia, and AP stay with the equipped FIT.
- [ ] Check mixed variant groups, helmet choices, modular toggles, multi-page palettes, Cancel, and character changes. Confirm that modifier settings apply only to the selected character.
- [ ] Verify the bottom-right guide on keyboard, Xbox, and PlayStation inputs. Sort and toggle favorites, including a portrait that stays in place. Check star placement, scrolling, focus, equipped markers, and persistence in the main menu.
- [ ] Verify Costa del Sol story restrictions, matching groups, and the field model after leaving the booth.

## Build and compatibility

- [x] Verified private candidate 4's version, ZIP contents, and checksums. Roster checks covered rapid highlight changes, losing focus, and restarting the ticker. All nine import names, save-state checks, and six portrait tests passed.
- [x] Verified private candidate 3's DLL version, ZIP contents, and checksums. All nine import names, roster checks including name fitting and hover timing, save-state checks, and six portrait tests passed.
- [x] Verified private candidate 2's version, ZIP contents, and all nine import names. Roster checks covered shared portrait textures, tile reuse, scrolling, and reordering. Save-state checks and six portrait tests passed.
- [x] Built private candidate 1 from the staged 1.2.0 files without the separate Cait Sith preview edits. Verified the DLL version and all three ZIP entries. All nine import names, cache, roster, save state, weapon fixtures, and six portrait tests passed. Weapon inventory checks used fixtures only.
- [x] Verified a unique changing-room input handler and callback slot and the native button guide lookup in both Steam executables by static inspection.
- [ ] Check gameplay on both versions with a wrapped pack, a converted outfit, and a duplicate plugin. Verify generated portraits and variants in FITS.
- [x] Check game startup under the eight alternate DLL filenames on both versions.
- [ ] Verify a resolution on an affected installation before claiming a fix for the third-party startup crash.

## Cache and startup results from earlier private builds

These results cover the 1.1.1 candidates built before the changing-room changes. Candidate numbers below refer to those builds.

- [x] Run `tests\OutfitCache.cmd` for the 1.004 and 1.005 conversion targets. Verify cache hits, partial entries, damaged index and header data, a blocked cache directory, locked publication, rollback, wrapped packs, and unrelated files. The test uses a substitute for game decoding and mesh conversion.
- [x] Validate the archive structure of 189 existing cached containers across two installations in read-only mode. Independently verify 490 uncompressed skeletal mesh hashes against their IoStore tables.
- [x] Exercise the native mount routine with a simulated loader on both conversion targets. A locked directory, write failure, or invalid output made no request to mount the source. A rejected prepared mount made no second request. A compatible native pack reached the loader unchanged.
- [x] Build private candidate 1, verify the three ZIP entries, and check the DLL imports under all nine supported filenames. The roster, save state, weapon fixtures, and six portrait tests passed. The weapon inventory test used fixtures only.
- [x] Verify that a second source with the same plugin name or container ID logs both paths once. Repeated scans of a single path produce no warnings.
- [x] Run private candidate 1 once on Steam 1.005 (build 23447986) with existing caches. All 91 mount requests succeeded, including 38 cached mounts. The game registered 279 playable outfit entries. No duplicate warnings or cache rebuilds occurred.
- [x] Check normal plugins and loose replacements in that session. The candidate included separate preview changes. Cait Sith changed outfits but his Moogle did not. Track that issue separately from pack loading.
- [x] Build private candidate 3 without the separate preview changes. Check the ZIP, DLL version, imports under nine filenames, both conversion targets, 189 cached containers, roster, save state, weapon profile fixtures, and six portrait tests. Exercise discovery index damage, source rewrites with the same size and write time, and reuse of a decoded archive block.
- [x] Check early mounting on Steam 1.004 and 1.005 with `D3DCompiler_43.dll`. On repeat launches, discovery hits preceded the native mount calls. Repeat requests reused previously prepared packs. Duplicate plugin and container warnings on 1.004 did not block mounting.
- [x] Measure process start to outfit registration in isolated copies with populated shader and conversion caches. Compare candidate 3 with commit `6233205`. On Steam 1.005 (build 23447986), three alternating pairs retained 91 accepted pack requests and 279 playable entries. Median repeat time fell from 14.259 s to 9.247 s. Building the index took 13.870 s through registration.
- [x] On Steam 1.004, two controls and two indexed launches retained 107 playable entries. Median repeat time fell from 10.544 s to 7.147 s. The first index launch took 10.217 s. The game sometimes submitted a second pass of mount requests with either build.
- [x] Compare candidate 4 with candidate 3 on Steam 1.005. With 279 entries, three fresh-cache pairs reduced median startup through registration from 22.815 s to 18.851 s. Repeat registration took 9.517 s and 9.480 s respectively. All 117 final archive files matched byte for byte. Candidate 4 avoided writing 21 intermediate archives, saving 1.49 GB for this collection.
- [x] Reproduce the reported stack overflow signature on Steam 1.004 with Shader Injector 2.2.1 and a local D3D12 wrapper. Candidates 3 and 4 both failed during repeated pipeline-library calls. The local wrapper differed from the reporter’s binary. Removing it in a test copy allowed registration to complete. The conflict remains unresolved.
- [x] Check candidate 5’s temporary lock retry, persistent lock handling, and rollback. Pass the full suite, including 62 inventory record checks on in-memory copies, six portrait tests, and nine import tests. Verify fresh and repeat startup on Steam 1.005 and on Steam 1.004 with Shader Injector and the system D3D12 runtime. Candidate 5 retained 279 and 107 entries respectively. All 117 and 72 final files matched candidate 3.
- [x] Recheck Steam 1.004 after a slower launch. Following one warmup, candidate 4 and candidate 5 each ran twice on the same populated cache. Both registered all 107 outfits. Median registration took 10.841 s and 13.133 s respectively. The longer startup occurred with both builds.
- [x] Candidate 6 migrated 22 legacy stock packs. One Steam 1.005 upgrade exited with a worker-thread access violation before registration. Both subsequent cached launches succeeded. The cause remains unknown. Candidate 7 defers retirement of intermediate files until outfit registration.
- [x] Candidate 7 passed simulated upgrades, interrupted cleanup safeguards, sharing violations, changes to tracked files, unknown neighbors, hard links, damaged records, mod updates, removal and return, and game-version isolation. All nine import names, roster, save state, weapon fixtures, 62 in-memory save records, and six portrait tests passed.
- [x] Upgrade two copies of the candidate 3 cache on Steam 1.005, one with the index and one without. Each migrated 22 packs, retired 21 redundant archives, and reclaimed 1,486,693,676 bytes with zero conversions. Both repeat starts performed no further migration or cleanup. All four launches retained 91 accepted pack requests, 279 playable entries, and 31 weapon appearances in 16 groups. Both outputs matched the reference hashes for 117 final archives and preserved 2,405 profile and portrait files byte for byte.
- [x] On Steam 1.004 with Shader Injector and the system D3D12 runtime, candidate 7 registered 107 outfits on fresh and repeat starts. All 72 archive files matched candidate 5. No 1.005 migrations ran. All six candidate 7 game starts exited cleanly. These checks do not establish a fix for either crash.

---

# retroFITS 1.1.0 release checks

The standalone DLL and Nexus ZIP match candidate 1 byte for byte. GitHub distributes the DLL. The ZIP includes the same DLL, the updated installation guide, and the mesh converter license.

| File | SHA-256 |
| --- | --- |
| D3DCompiler_43.dll | `994FFD07BA49059B1D39035673B5FFCA2D46687093F4E9CC9F18CD769A97CD63` |
| retroFITS-1.1.0.zip | `48C4FDA1CD31FEB52ECB966BFE0F4C6DCF299AEA6BEA3B0D34CBF1E63DD3D7AD` |

## Outfit menus and regression tests

- [x] Loaded a Chapter 13 save manually on Steam 1.004 and 1.005 (build 23447986) with a diagnostic build. Checked the native button guide, both sort modes, the default outfit position, pinning, unpinning, and full-detail portrait requests.
- [x] Confirmed on 1.005 that the selected sort mode and a starred variant group survived a restart. Removed the test favorites and restored the original preferences. The menu tests used keyboard input. Physical controllers remain unverified.
- [x] Passed outfit roster, save state, weapon profile, registration, and inventory tests, including 62 in-memory records from 31 saves. All six portrait worker tests passed in release mode.
- [x] Verified both DLL version fields, the standalone build's path and embedded portrait checks, all three ZIP entries, and the final SHA-256 sums.

## Alternate DLL filenames

The following checks used the 1.1.0 release DLL. All 34 isolated startups verified the expected runtime bindings and installed the portrait hooks.

On Windows, `tests\RebirthImports.cmd` passed for `D3DCompiler_43.dll`, `d3d9.dll`, `d3d11.dll`, `dxgi.dll`, `dsound.dll`, `winmm.dll`, `xinput1_3.dll`, `hid.dll`, and `dwmapi.dll`. It checks loading and representative graphics, audio, timer, and input calls in a separate process per filename.

| Isolated Steam startup | Each name alone | Alternate names with a second DLL | Runtime bindings per run |
| --- | --- | --- | --- |
| 1.004 | 9/9 | 8/8 | 209/209 |
| 1.005 | 9/9 | 8/8 | 231/231 |

The second DLL was a test fixture named `D3DCompiler_43.dll` that exported `D3DDisassemble` and recorded process attachment. Both DLLs initialized on all 16 paired runs. Tests ran from an isolated copy of each Steam executable and stopped after the portrait input guard installed. Full gameplay with alternate filenames, compatibility with specific third-party mods, Steam Deck, and Epic remain unverified.

# retroFITS 1.0.0 release checks

The 1.0.0 release uses the RC15 DLL tested on Steam 1.004 and 1.005. GitHub uses the standalone DLL. The ZIP is for the separate Nexus Mods upload.

| File | SHA-256 |
| --- | --- |
| retroFITS-1.0.0.zip | `85155F5B9B6155EDC0220720E8948A91EAEDF147AE87417E0E370B0D0CE050D1` |
| D3DCompiler_43.dll | `E42EB4CA27378E474D1C14E8550C1D7D8F9F6A4ECABBA53B69A41CE55B656F49` |

## Steam 1.004 verification

Use the Steam library entry for app 2909400 with the 1.004 depot active. Confirm the game version in the startup log. The executable SHA-256 is `76BD4D539878A8759433F1CD7C7B47D5E3ABDA0EF41572A664D2D606A9F09DC8`.

- [x] RC4 started through Steam Play with 209 of 209 bindings verified. Equipment, save, battle, shop, and changing-room hooks installed. Registered 106 playable entries.
- [x] With profiles and cached portraits parked, the default launch generated both missing portraits without any flags. Each test outfit received a 1024 × 1024 PNG and a profile. FITS Info loaded both, and three Tifa variants inherited the base portrait.
- [x] The player verified field equip, save, and reload. The recorded equipped outfit matched the new save snapshot.
- [x] A second Steam Play launch registered all 106 entries and queued zero portraits. Both PNGs kept their original hashes and modification times.

## Steam 1.005 in-game sign-off

The player confirmed the following on RC1, Steam build 23447986, after upgrading from 0.4.0.

- [x] Load an existing save and browse FITS for several characters.
- [x] Equip a modded outfit and confirm its field appearance.
- [x] Complete a battle and verify FIT AP progression.
- [x] Save to a spare slot and reload.
- [x] Confirm that the equipped outfit and AP persist.

## Changes after sign-off

- [x] RC2 removed the Battle Square test catalog and reduced diagnostic logging. A local C++ test with simulated shops verified that unlisted outfits stay hidden and checked authored offers, family grouping, sold-out state, Companion Cards, chapter limits, and unreadable save data. The Battle Square change has not been checked in a live shop.
- [x] RC2 launched on Steam 1.005 with the same mod installation as RC1. Both runs verified 231 runtime bindings and registered 138 playable entries. The game used 14 local outfit recipes and eight weapon replacements.
- [x] RC3 remapped 41 local Cargo paths in diagnostic strings. Its machine code matches RC2 byte for byte. The only other differences are the two build timestamps.
- [x] RC4 enabled automatic missing portrait generation on Steam 1.004 and checks that generated artwork can be used on the current game version.
- [x] Launched the RC4 DLL from the ZIP through Steam Play on 1.005 after restoring the normal installation. All 231 bindings verified and 138 playable entries registered, including support for the installed set of 14 loose outfits and eight weapon replacements.

## LOVELESS

- [ ] Before the Chapter 12 date, confirm distinct Outfit Appearance overrides for the cast. Check them in the field and in the menu. During the play, check Alphreid and the scripted mask change, Rosa, Varvados, the other cast members, and the song. Look for `LOVELESS using scripted costume` in the log. After the play, verify that the original appearances and modular settings return without reselecting them.
- [ ] During a non-interactive shot, tap Pause once on keyboard and once on controller in separate trials. Verify the pause screen stays open until dismissed. Repeat outside LOVELESS.

- [x] On Steam 1.005, the diagnostic build loaded the embedded Cloud portrait in FITS Info. It reproduced the missing back attachment in both the equipment menu and the field.
- [x] RC5 replaced the visibility workaround with an upper-spine attachment. RC6 has identical executable code and removes Blender metadata from the five portraits. Their compressed pixels and color information match the approved renders. Red XIII and Cait Sith keep the native portraits.
- [x] A local simulation exercised the RC6 attachment logic with the 1.004 and 1.005 layouts for both menu and field actors. The test covered retries, a missing spine, a working back bone, a different parent, a different outfit, 180 attached frames, and a draw and return to the back.
- [x] The installed RC6 DLL matched the package checksum. Steam Play launched 1.005 with 231 of 231 bindings verified and 138 playable outfits registered. No VanillaPortraits.json override was present.
- [x] The player verified Alphreid on Steam 1.005 in the menu and field. FITS Info loaded the embedded Cloud portrait. The sword followed Cloud's hand during a field attack and returned to his back afterward.
- [ ] Additional coverage includes the changing room, combat transitions, switching outfits, and checking the other four embedded portraits in both menus.

## Weapons and appearances

- [x] Replaced RC7's shared slots with independent item, equipment, and upgrade definitions before Rebirth builds the skill index. The initial attempt registered the items too late for the skill list. RC8 failed the live unlock check and was superseded by RC9.
- [x] Steam 1.005 registered 26 additional items and 260 additional selectable skills for a total of 750. The test weapon profile showed three linked pairs. ATB Charge Rate Up was assigned to the separate item in slot 127. The three existing Buster Sword choices in slot 1 stayed unchanged. Removed the temporary profile.
- [x] RC9 on Steam 1.005 verified 231 runtime bindings and all 26 item ID lookups with the normal profiles. The inventory and upgrade arrays passed validation.
- [x] RC9 on Steam 1.004 through Steam Play verified 209 runtime bindings and three additional item ID lookups. Two unconditional grants were in the load buffer. The third weapon unlocked in the field once the game confirmed ownership of the Buster Sword. The player verified three linked pairs, Firebolt Blade, ATB Charge Rate Up, LOVELESS portraits, and the Alphreid field attachment. The selected skill occupied slot 125 on the third weapon. Buster Sword remained unchanged.
- [x] Restored the original Steam folder names and parked depot DLL. Removed the temporary weapon test pack. Verified all 34 Steam files and 18 FITS sidecar files against the pre-weapon backup.
- [x] Verified all 49 native progression templates against the game tables, including ability help and slot layouts. Cross-checked 49 abilities, 490 selectable skill rows, and 441 progression rows in the published catalogs.
- [x] Exercised grant and extraction in memory on both records of 31 existing saves. Tested the 76-item capacity, duplicate grants, independent loadouts, stock fallback, per-save unlocks, sidecar matching after item ID reassignment, and restoration of all original inventory bytes.
- [x] Tested outfit and weapon appearances in the same sidecar, clearing an override, handling legacy saves, preview cancellation, party separation, helmet states, and distinct variants.
- [x] RC10 on Steam 1.005 registered 138 outfit entries and passed 26 weapon ID lookups. The Outfit Appearance preview showed Tifa's selected model and the equipped FIT's name separately. The player verified the menu and the log recorded direct Shown/Hidden toggles. Selecting the currently equipped FIT by name keeps that look through later equipment changes.
- [x] RC10 on Steam 1.004 verified 209 bindings, registered 106 outfit entries, and passed two weapon ID lookups. The player confirmed an appearance, changed the underlying FIT, checked the field, and selected Match Equipped Outfit. Logged both appearance changes and the field actor rebuilds.
- [x] After both RC10 runs, the Steam and FITS save directories still matched the pre-weapon backup. The appearance settings confirmed in the 1.005 test remain in retroFITS.ini.

## Equipment opt-in and weapon variants

- [x] Verified cosmetics by default with no profiles, registration-only profiles, legacy profiles, and stat or unlock fields. Tested per-entry author and player settings, explicit opt-out, invalid values, same-name Dresscode variants, generated recipes, standalone overrides, single unlocked finishes, distinct owners, and keeping one shared equipment item when several finishes opt in.
- [x] Validated five complete outfit examples and three complete weapon examples against the JSON schema. Re-ran save state, profile, native item, extracted table, and inventory tests, including all 62 in-memory save records.
- [x] RC11 on Steam 1.005 verified 231 bindings. One temporary opt-in yielded one item and 26 appearances across 11 groups. Cloud's list had eight weapons, including a single entry for the test family. The log recorded four-finish and six-finish submenus. The player verified the new behavior and the temporary weapon override was removed.

- [x] RC11 on Steam 1.004 verified 209 bindings and registered 106 outfit entries. A temporary opt-in added one modded outfit to Cloud's regular FITS list. The other modded outfits remained available through Outfit Appearance. With no weapon opt-ins, both weapon looks registered and no new inventory items were created. Appearance confirmation and Match Equipped Outfit both triggered field rebuilds. All Steam and FITS save files matched their backups afterward.

## Picker highlights and headers

- [x] RC12 on Steam 1.005 verified 231 runtime bindings. The player confirmed that the blue background and white text follow keyboard or controller selection in the modular outfit picker, including toggles and the color submenu.
- [x] RC13 on Steam 1.005 verified 231 runtime bindings. The player confirmed the title fix. Cloud and Barret both showed the full Weapon Appearance title beside F3. The title stayed visible in Cloud's four-finish submenu. Back and Match Equipped Weapon both restored Weapon in the inventory.
- [x] Only the focused row stayed blue when entering and leaving Cloud's finish submenu and wrapping between the first and last rows of Barret's appearance list with the keyboard.
- [x] RC15 on Steam 1.005 verified 231 runtime bindings. The Wpn. Appearance header left room before the F3 prompt at 2560 × 1440. The menu row still reads Weapon Appearance. An isolated test checked both labels and the title changes on Back, confirmation, and reset.
- [x] RC15 launched on Steam 1.004 with 209 of 209 bindings verified, 106 outfit entries, and two additional weapon appearances. The player confirmed the Wpn. Appearance header, return to Weapon, and the modular outfit highlight. Restored Steam 1.005 with RC15 and the original DLL in the parked depot. Both executable and DLL checksums matched. All 34 Steam files and 18 FITS sidecars were unchanged.
- [ ] Check mouse selection in Weapon Appearance. During an automated test, a click on the second row confirmed the highlighted first row. Verify whether moving the pointer before clicking changes the result.

## Offline verification

- [x] Default standalone build, version metadata, ZIP contents, and extracted file hashes.
- [x] File deployment in isolated directories, including clean install, 0.4.0 upgrade, removal, and reinstall.
- [x] Synthetic save tests covering matching snapshots in different slots, AP, ownership, modifier flags, equipment, weapon skins, reset, legacy fallback, and corrupt-file write protection.
- [x] Re-ran the save, weapon profile, registration, inventory, and six portrait worker tests for RC15. Inventory checks also passed on 62 in-memory records from 31 saves.
- [x] Offline automatic conversion of 14 loose archives. All 433 packages had unique remapped IDs and matching dependencies.
- [x] Verified that packaging rejects a mismatched candidate checksum.

## Additional coverage

These scenarios go beyond the five confirmed gameplay checks. Avoid overwriting occupied save slots.

- [ ] Open FITS, switch characters, scroll, preview, cancel, and equip a variant. Check Cloud's Infantry Helmet On, field appearance, travel, and a cutscene. Check keyboard, mouse, and controller.
- [ ] Record FIT AP before a fight, compare the gain to the reward, and check a rank-up. Confirm a passive, stats, and linked Materia. Disable modifiers and switch away to check for lingering effects.
- [ ] Additional coverage includes combat, ability proficiency, and level changes with a modded weapon. Live save and reload of the new weapon and outfit appearance selections remains untested. Use an expendable test save when available.
- [ ] Check manual saves, autosave after restart, earlier saves, identical-state slots, and New Game defaults.
- [ ] Load with an equipped pack absent. Reinstall and reload the original save to verify selection and AP. Check launch after uninstall and reinstall.
- [ ] Check one chest, shop, and quest, including prior completion and duplicate rewards after reload. Verify booth changes and story locks lifting after Junon and Costa del Amor.
- [ ] Check recovery after a portrait capture failure.
- [ ] Test a loose body replacement without a recipe and confirm cache reuse on restart. Check an updated pack and duplicate registrations.
- [ ] Test vanilla-only startup, Vortex deployment, and coexistence with Dresscode, Reunion, and FFVIIHook. Check safe refusal of unsupported builds.
- [x] Mark Epic 1.005 as unverified for this release.

## Publication

- [x] Review Nexus copy, credits, compatibility notes, and screenshots. Use main-menu.png as the cover, followed by fits-menu.png, changing-booth.png, and beachwear-exchange.png from docs/screenshots. The old store-menu.png shows the removed test catalog.
- [x] The staged 1.0.0 ZIP and standalone DLL match RC15 byte for byte. The ZIP contains the DLL, installation guide, and mesh converter license.
- [x] Launched RC11 on Steam 1.004 using the temporary folder switch. Removed the temporary outfit override. Restored Steam 1.005 with RC11 installed and the previous DLL in the parked 1.004 depot. Verified both executable hashes.
- [x] Approved for GitHub as v1.0.0 with D3DCompiler_43.dll as the only attached file. The author will publish on Nexus Mods separately.
