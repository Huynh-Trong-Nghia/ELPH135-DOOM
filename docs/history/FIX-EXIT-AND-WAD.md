# Fix: DryOS Panic on "Quit Game" and on Doom2 / DOOM3 WAD

## Cause
DOOM ends with exit(); newlib exit() -> _exit() was `for(;;){}` -> the blob spun inside the camera's GUI task -> panic.
* Quit Game: I_Quit runs the atexit list; D_Endoom (show_endoom=1) ends in exit(0) BEFORE the audio-release handler ran.
* Doom2.wad passed as "DOOM1.WAD": DOOM picks the game from the file NAME -> treated as Doom 1 shareware ->
  "W_GetNumForName: d_introa not found!" -> I_Error -> exit -> spin.
* DOOM3.WAD: directory damaged from lump 2211 (95 garbage entries, F_END missing) -> "F_END not found!" -> exit -> spin.

## Changes
* chdk_syscalls.c: _exit() -> doom_exit_hook(code)
* doomgeneric_chdk.c: exit hook with setjmp/longjmp back into doom_main (audio always released); show_endoom=0;
  WAD chosen by real name (A/DOOMWAD.CFG first line, else DOOM2.WAD, DOOM.WAD, DOOM1.WAD, PLUTONIA.WAD, TNT.WAD,
  FREEDOOM2.WAD, FREEDOOM1.WAD); clear message if none exists.
* modules/games/gui_doom.c: exit screen shows "DOOM stopped (error)." + last 6 DOOM messages (e.g. the missing lump).
* modules/Makefile: removed the dead doom_probe rule (source file is not in the tree).

## WAD files on the card root (name matters!)
* Doom2.wad  -> DOOM2.WAD            * an Ultimate Doom WAD -> DOOM.WAD (WADs are NOT part of this repository)
* DOOM1.WAD (shareware) still works. With several present, DOOM2.WAD wins; force one with DOOMWAD.CFG
  (a text file containing just the file name, e.g. `DOOM.WAD`).
* tools/repair_doom_wad.py rebuilds the directory of a damaged WAD (needs Doom2.wad as reference).

## Tested (PC, real engine, camera-sized allocator): Quit Game, all 32 Doom 2 maps, all 36 Ultimate Doom maps,
corrupt WAD, missing WAD. NOT tested on a real camera. prebuilt/doom.flt was built against the trunk.zip tree: rebuild
it from your own CHDK checkout if your core differs.

## (replaced) in-game menu "Choose WAD file..." - the choosers now live in the DOOM menu before the game, see the last section
Open the DOOM menu (PLAYBACK by default) -> "Choose WAD file..." -> confirm "Yes, quit and browse".
The game closes and the CHDK file browser opens (starts in A/ or the last folder). Pick any *.WAD (sub folders work).
The full path is written to A/DOOMWAD.CFG, the screen shows "WAD: <name> / Press MENU to start DOOM"; press MENU to launch it.
(The browser needs CHDK's own GUI loop, which the running game blocks - so the game is closed first. The launch after the
choice waits for a MENU press, exactly like the GBC launcher, because launching from inside the browser callback froze a camera.)
Cancelling the browser keeps the old choice.

## NEW: PWAD
Menu: *Choose PWAD file...* (same browser flow, writes `A/DOOMPWAD.CFG`) and *Clear PWAD*. The blob passes up to 4 PWADs to the engine with `-file`. DEHACKED lumps are ignored. See README "PWAD files".

## FIX: DEHACKED loaded but changed nothing on the camera
Symptom (reported on a real camera): the patch is listed as loaded, yet *Cyberdreams* still starts with 50 bullets. Cause: the blob's `sscanf` (`doom_printf.c`) was a stub that returned 0 -
the DEHACKED reader uses `sscanf` to recognise every section header (`%19s`, `Thing %i`, `Frame %i`, `Ammo %i`, ...), so no section of any patch was applied. The PC harness had used glibc's real `sscanf`,
which hid the bug. Fix: a real, small `sscanf` in `src/doom_scanf.c` (checked against glibc with 657 differential cases: `host_test/scanf_test.c`), plus a start-up self-test that logs
`WARNING: sscanf self-test failed` if it ever regresses. With the stub linked into the PC harness the DEH-sensitive tables (mobjinfo/states/weaponinfo) are identical to "no patch"; with the new `sscanf` they are
identical to glibc's and the player starts MAP01 with 0 bullets / cap 49. Side effect (good): numeric values in `default.cfg` were parsed with the same stub (`ParseIntParameter` left its result uninitialised) and are now read correctly.
Not verified on the camera yet.

## NEW: DEHACKED
Chocolate Doom's DEHACKED engine is compiled in (`engines/vanilla/deh/`). `NAME.DEH`/`NAME.BEX` beside a PWAD load automatically; `A/DOOMDEH.CFG` and the menu rows *Choose DEH file...* / *Clear DEH* add or reset files. See README "DEHACKED patches". Delete A/DOOMWAD.CFG to go back to automatic selection.
Files: modules/games/gui_doom.c (browser flow, full-path open), doom_menu_glue.h (menu rows), doomgeneric_chdk.c
(DOOMWAD.CFG may hold a full A/... path). PC menu test: launcher/tests/menu_test.c (all pass); doom.flt rebuilt from trunk.zip.
Not tested on a real camera.

## NEW: Automap key, shutter fix, hold times (Remap Keys)
* New action "Automap (Tab)" (DOOM's map key). No default key (HELP is either CHDK's ALT button or the menu key): assign it in Remap Keys, e.g. SET with a 1 s hold.
* SHUTTER-FULL fix: pressing the shutter fully always passes through "half". SHUTTER-HALF is now reported only after it
  has been held 150 ms without FULL (only when something is mapped to FULL). So Fire on FULL no longer triggers Run first, and
  the key capture in Remap Keys records SHUTTER-FULL (capture waits 450 ms for FULL after a half press). If HALF was already
  held on purpose, pressing FULL on top keeps it (run + fire). After a shot, HALF is ignored until both are released.
* Hold time: in Remap Keys, LEFT on a row cycles 0 (instant) / 0.5 / 0.75 / 1 / 1.25 / 1.5 / 1.75 / 2 / 3 / 5 s, wrapping
  back to instant. The action fires after the key has been held that long. RIGHT clears the key (and its hold time).
  One key can carry a short and a long action (e.g. SET: Use on a short press, Map after 1 s): the short one then fires
  when the key is RELEASED (as a tap), unless the long one fired. The menu key and the volume key are always instant and never shared.
* DOOMKEYS.CFG: `TOKEN=KEY` or `TOKEN=KEY@milliseconds`, e.g. `MAP=SET@1000`.
* PC tests: launcher/tests/menu_test.c (T16-T19 new) all pass. Not tested on a real camera.

## NEW: CHDK ALT button leaves DOOM
* CHDK keeps the user's ALT button in `conf.alt_mode_button` (this camera offers only Playback or Help). CHDK's keyboard task swallows that button and toggles ALT mode on
  release; the ALT state itself is applied by the GUI task, which is blocked while the blob runs. `kbd_is_key_pressed()` reads the *physical* key state, so the launcher
  sees the press and leaves DOOM at once (`alt_down()` in `gui_doom.c`; also polled inside the modal menu). The ending is the same as Quit Game: the "DOOM Exited." screen is drawn, and CHDK then leaves ALT mode by itself (the camera redraws on MENU / photo change).
* The default ALT button (Playback) is also the default DOOM menu key, so `dmn_alt_fix()` moves "Open this menu" to the other key (HELP) and un-assigns any other action on
  the ALT button, with a one-time note in the menu. Same after "Reset all to defaults".
* Not detectable from a module: CHDK's private ALT state (`gui_current_alt_state`, `kbd_blocked`). Leaving ALT by other means (USB remote, scripts) will not exit DOOM.
* PC tests: `menu_test.c` T20. Not verified on a real camera.

## NEW: DOOM menu before the game, new pause-menu exits
* A menu styled like DOOM's pause menu opens before the game: START GAME / CHOOSE WAD / CHOOSE PWAD / CHOOSE DEH / EXIT, the chosen path under each item, a compatibility verdict (`doom_wadcheck.h`) that refuses
  fatal combinations (MAPxx PWAD on a Doom 1 IWAD, GZDoom-only PWAD, damaged WAD...), and the engine's last error when a run failed. LEFT forgets the chosen file. Background: `A/DOOMBG.BIN` (`tools/make_menu_bg.py`) or a generated brick wall.
* The pause menu lost the file rows and gained **Exit to DOOM menu** and **Exit to Games menu** (both confirm). Quit Game, hold-MENU and engine errors now return to the DOOM menu; ALT still ends with "DOOM Exited.".
* ABI v5 (`DOOM_ABI_MAGIC` 0xD00D0005): the launcher passes the resolved IWAD/PWAD/DEH list to the blob; the blob falls back to resolving it itself. Selection logic is shared (`doom_select.h`).
* PC tests: `fe_test.c` (35 checks), `wadcheck_test.c` (21 checks, real WADs via `WADDIR`), `fe_render.c`; menu_test updated. NOT verified on a real camera.
