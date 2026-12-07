RebirthUI, the shared equipment-row framework for FINAL FANTASY VII REBIRTH mods, vendored for retroFITS.

Source: https://github.com/CaitGPT/RebirthUI, version 1.3.0, library 1.3.0 (stamped by Build.cmd).
1.3.0 finds everything it uses in the running game: no per-build address tables, so it works on any build of the
game (Steam or Epic Games Store, 1.004, 1.005 and later patches, as long as the code it looks for is still there).
It uses the address map's rebirth_addr 2.0.0 (third_party/rebirth_addr, MIT), compiled in its own namespace
(rui_addr), so it does not clash with retroFITS's copy in src/third_party/rebirth_addr.
When several mods carry RebirthUI, the newest copy runs for all of them.
Licence: MIT (LICENSE.txt in this folder). It covers the files in third_party/RebirthUI only.
Only the files the game build needs are here; the framework's tests are in its repository.
