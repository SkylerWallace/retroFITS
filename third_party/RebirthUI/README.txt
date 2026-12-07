RebirthUI, the shared equipment-row framework for FINAL FANTASY VII REBIRTH mods, vendored for retroFITS.

Source: https://github.com/CaitGPT/RebirthUI, version 1.3.1, library 1.3.1 (stamped by Build.cmd).
1.3 finds everything it uses in the running game, with no per-build address tables. Proven in the game on 1.005
(Steam and Epic Games Store); it is built to work on 1.004 and later patches too, as long as the code it looks for
is still there, and stays off with a reason in RebirthUI.log if it can't find something.
It uses the address map's rebirth_addr 2.0.0 (third_party/rebirth_addr, MIT), compiled in its own namespace
(rui_addr), so it does not clash with retroFITS's copy in src/third_party/rebirth_addr.
When several mods carry RebirthUI, the newest copy runs for all of them.
Licence: MIT (LICENSE.txt in this folder). It covers the files in third_party/RebirthUI only.
Only the files the game build needs are here; the framework's tests are in its repository.
