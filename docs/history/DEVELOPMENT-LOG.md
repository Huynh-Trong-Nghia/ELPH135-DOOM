# Changes this round (source only - DOOM.BIN and doom.flt MUST be rebuilt)

Rebuild: blob with `engines/vanilla/build-blob.sh` (arm-none-eabi-gcc), module `doom.flt` from your CHDK tree (modules/games).
`prebuilt/` is NOT updated and does not contain these fixes.

1. File browser hang: gui_doom.c - on_file_selected() clears OSD, drops queued keys, ignores keys 600 ms; gui_doom_draw() clears OSD after browse.
2. "DOOM Exited.": DOOM-menu EXIT/MENU and pause-menu "Exit to Games menu" now call show_exited_screen().
3. Speed: doomgeneric_chdk.c - frame skip (FRAMESKIP_MS=55, never 2 in a row, via screenvisible).
4. START GAME never refuses any more: GZDoom PWADs and every other detected problem (PWAD/IWAD mismatch, damaged WAD, no BSP nodes...) show the problem and ask "Run anyway? SET=yes, other=no". Only 'no IWAD at all' still stops (nothing to start). doom_wadcheck.h / doom_fe_glue.h. Tests updated (launcher/tests/fe_test.c, wadcheck_test.c).
5. Panic (Batman/BTSX): NOT root-caused. Added breadcrumb A/DOOMLAST.TXT (last game event). After a panic send A/DOOMLAST.TXT and A/DOOMAUD.TXT.

Verified on PC only: fe_test, menu_test, wadcheck_test pass; doomgeneric_chdk.c compiles; Batman/BTSX .deh load clean under ASAN.
Not verified: gui_doom.c compile in CHDK, anything on a real camera.

## Round 2 (tested with the real DOOM2.WAD, Batman Doom and BTSX E1/E2 on a PC build of the real engine)
* **Batman Doom crash FOUND AND FIXED.** Batman (like BTSX and most total conversions) carries its own S_START/S_END and F_START/F_END. Loaded with "-file", those markers hide
  every IWAD sprite/flat it does not repeat; its install.txt says sprites/flats must be merged (VANILLA.BAT = deusf -append). Before: `R_DrawSpriteRange: bad texturecolumn` after ~110 frames on the PC build.
  After: 4000+ frames in MAP01 with no error. New file `src/w_merge.c` (upstream doomgeneric ships without it), enabled by `FEATURE_WAD_MERGE` (build-blob.sh and fetch-doomgeneric.sh do the sed),
  and PWADs are now passed with `-merge` instead of `-file` (PWADs without sprites/flats behave exactly as before). Temporary arrays live in the zone and are freed (the camera malloc never frees).
* **BTSX: not reproduced.** BTSX E1 (a+b) and E2 (a+b) run 6000 frames on the PC build with every sfx and every music lump forced, under ASAN: no memory error. (BTSX music is MIDI: silently not played.)
  Remaining suspects are camera-only: arena exhaustion (PC build peaks 6.9-7.0 MB of the ~7.2 MB arena) or stack depth. The breadcrumb now records both:
  A/DOOMLAST.TXT line = last event + `arena_used=..K free=..K stack_max=..` (stack_max = deepest stack seen, bytes), and `MALLOC FAILED` is written to it before the crash.
  After a BTSX panic, send A/DOOMLAST.TXT and the on-screen `arena=... KB` line.

## Round 3: clock / date / battery in both menus
* New `modules/games/doom_clock.h`: big HH:MM, battery icon + %, date DD/MM/YYYY (get_localtime() and get_batt_perc(), both exported to modules by CHDK).
  Battery colour: green >= 34 %, amber 8-33 %, red below. Small text uses its own 5x7 font (the 8x16 font squeezed made "2" look like "8").
* DOOM front-end menu: top right (`fe_ui_end`). Pause menu: bottom left above the footer, hidden on screens whose rows would overlap it (long remap list).
* Both menus repaint when the minute, date or battery % changes (they normally repaint only on change).
* `gui_doom.c` changed (forward declarations, include, hash/dirty hooks); `doom_fe_draw.h` calls `clock_draw`. `launcher/tests/fe_render.c` updated and renders the real screen with the widget.
* Not compiled with the CHDK toolchain (not available here); the widget itself compiles and was rendered on the PC. The camera clock must be set (it shows 01/01/2000 otherwise).

## Round 4: NERVE.WAD
* NERVE.WAD ("No Rest for the Living") is a PWAD, not an IWAD: use DOOM2.WAD as WAD and NERVE.WAD as PWAD. On the PC build (real DOOM2.WAD): 3000 frames in MAP01, ASAN clean, with sound.
  Chosen as IWAD the engine stops with "W_GetNumForName: PNAMES not found!" (clean error on the PC build; the camera panic could NOT be reproduced).
* Front-end: a PWAD chosen in the WAD slot is now used as a PWAD on the IWAD found on the card, with a note on screen (fe_test T11).
* New crumbs in A/DOOMLAST.TXT from the LAUNCHER ("launcher: jump to blob ..." / "launcher: blob returned, result=N") and from the blob ("blob entered", and on exit() the last
  console message = the I_Error text). If a panic still happens, the last line says whether it died before the blob, inside it, or after it returned.

## Round 5: errors should end as "DOOM stopped", not as a DryOS panic
* **Savegames are now per WAD set** (chdk_syscalls.c `sv_map`, tag from doomgeneric_chdk.c `savetag`): doomsavN.dsg becomes d<tag>svN.dsg, tag = 12-bit hash of IWAD/PWAD/DEH names+sizes
  (logged: "savegames: d6b1sv?.dsg"). A DOOM 2 save can no longer be loaded in Ultimate DOOM (the engine trusts the save: garbage state indexes = wild pointer = panic).
  Old doomsavN.dsg files are not seen any more: rename one to d<tag>svN.dsg to keep it.
* `-nogui` is passed to the engine: I_Error no longer calls ZenityErrorBox (system()/popen/malloc) on the camera.
* The exit hook stays armed until the error path has finished (a second exit() while unwinding can no longer spin forever = watchdog power-off).
* NOT possible here: catching a real CPU fault (data abort) and returning to the launcher. That needs the camera's exception vectors (not in the CHDK tree for this model) and cannot be tested without hardware.

## Round 6: CPU fault trap (engines/vanilla/src/doom_trap.c) - from the firmware dump PRIMARY_ixus145_100c.BIN (base 0xFF810000 confirmed)
What the firmware does (read from the binary): the vector table at 0xFF82043C is copied at boot to RAM address 0 (writable). Pointers at RAM 0x20 (undef -> 0xFF82065C),
0x28 (prefetch abort -> 0xFF820670) and 0x2C (data abort -> 0xFF820688). Canon's handler saves r0-r12 + PC at RAM 0xF4A0, switches to SVC mode on a private stack
(0x60E000) and jumps to 0xFF820CC4 (the panic/reboot path) - that is the "sap nguon".
What the blob does now: while the game runs, those 3 pointers point to our stubs. A stub takes over only if (armed) AND (faulting mode = SVC) AND (task SP within 16 KB of doom_main's
stack = it is our task); otherwise it jumps to Canon's original handler with all registers restored, i.e. exactly the old behaviour. When it takes over it switches to SVC mode, re-enables IRQ
as before, longjmp()s into doom_main, which logs "DOOM crashed: data abort at PC=XXXXXXXX (...)", writes the same line to A/DOOMLAST.TXT and returns an error: "DOOM stopped".
The PC can be looked up in build/obj/doom_blob.map. Pointers are restored on every exit path (trap_remove). Installed only if the vector table has exactly the layout above.
A/DOOMTRAP.OFF on the card disables it ("CPU fault trap: OFF" in the log).
NOT verified: no ARM assembler/compiler here - the assembly in doom_trap.c has never been assembled, and nothing was run on a camera. The decision logic (trap_decide) is unit-tested on the PC.
Known limits: a stack overflow (SP outside the window), a fault inside another firmware task, or a fault with interrupts/locks held inside firmware code called by the game may still end in the old crash.

## Round 7: full error screen + log file (the CPU fault trap was confirmed working on the camera: REKKR on DOOM2, DOOM2 save on Ultimate DOOM, BTSX level start -> back to the launcher)
* **A/DOOMERR.TXT**: after every run that ends with an error, appended: `==== DOOM stopped, result=N  DD/MM/YYYY HH:MM ====` + EVERY console line of the run (the launcher keeps up to 12 KB of them,
  not just the last 6). Started over when it passes 60 KB. (A/DOOMLAST.TXT is still the one-line "last event" breadcrumb.)
* **Info screen** (new `doom_logview.h`): full width (86 columns), 12 lines, scrollable, colour-coded (red errors, amber warnings, blue headings), scroll bar and "lines a-b/total".
  - It opens by itself at the END of the log when the DOOM menu comes back after an error.
  - RIGHT in the DOOM menu opens it any time: FILES (full paths), COMPATIBILITY CHECK (every result, no 70-character cut any more) and the LAST RUN LOG.
  - START GAME with a problem (e.g. REKKR on DOOM2) now shows the problems in full on this screen with "SET: run anyway / MENU: cancel" (UP/DOWN scroll) instead of one truncated line.
  - Keys: UP/DOWN one line, LEFT/RIGHT a page, SET/MENU close.
* Check results are no longer cut at 70 characters (126) and up to 12 are kept (the menu still shows the first 3; the footer now reads "UP/DN SET:select LEFT:forget RIGHT:info").
* Rendered on a PC (`launcher/tests/fe_render.c` -> /tmp/fe_view_log.ppm and fe_view_ask.ppm); fe/menu/wadcheck tests pass. gui_doom.c itself was not compiled here.

## Round 8: Batman Doom - cannot switch away from the fist
Cause (found by running the real engine with Batman's DEH on the PC and printing weaponinfo[]): batman.deh contains "Frame 966 / Next frame = 0". The DEHACKED engine (deh/deh_frame.c, from Chocolate Doom)
deliberately simulates a bug of the original DOS DeHackEd: editing the LAST frame overwrites weaponinfo[0] (the fist): downstate 3 -> 0. The fist then "lowers" into S_NULL: Batman holds nothing and
can never change weapon. Chocolate's own source comment names exactly this case. Fix: that emulation is now OFF (deh/deh_frame.c; build with -DDEH_VANILLA_FRAME_OVERFLOW to get the authentic bug back).
Verified on the PC build (real DOOM2.WAD + batman.wad + batman.deh): fist, pistol, shotgun, chaingun, rocket launcher, plasma and chainsaw/SSG all switch correctly in-game; weaponinfo[0].downstate stays 3.
Note: Batman rewrites the BFG's frames (frame 82 = a static frame, BFG deselect frame 600); that is Batman's own data (the BFG slot is not meant to be used), not touched.

## Round 9: BTSX E1 - "R_FlatNumForName: ROCKF3D not found" + "undefined instruction at PC=02FD8CFC"
* The engine error itself is real: BTSX E1 is TWO files (btsx_e1a.wad AND btsx_e1b.wad, see btsx_e1.txt); the flat ROCKF3D lives in E1B. Loading only E1A stops with that I_Error
  (same on the PC build: 110 frames, then the error). With both files (A/DOOMPWAD.CFG, one file name per line) the PC build runs 1500+ frames. BTSX E2 likewise needs btsx_e2a + btsx_e2b.
* The crash AFTER that message was a bug of ours: the engine's I_Error ends with fflush(stderr) (newlib flush-all), the shutdown list and exit() -> newlib cleanup, and on the camera that path
  hit an undefined instruction (the trap from round 6 caught it: that is why you saw a code instead of a power-off; before it, this was the "panic as soon as BTSX starts").
  New: our own `I_Error` in doomgeneric_chdk.c (message through our formatter, then straight into the exit hook = longjmp back to doom_main; audio is shut down by doom_main afterwards).
  build-blob.sh compiles i_system.c with -DI_Error=engine_I_Error_unused so the engine's version is not linked. PC build: BTSX E1A alone, NERVE as IWAD -> clean "stopped" return.
* If it still crashes: DOOMERR.TXT gives PC=XXXXXXXX; `arm-none-eabi-addr2line -f -e build/obj/doom_blob.elf 0xXXXXXXXX` names the function.

## Round 10: multi-file selection with the VIDEO button
* In the DOOM menu, on CHOOSE PWAD / CHOOSE DEH: **SET** = pick ONE file (replaces the list, as before), **VIDEO** = open the browser and ADD the chosen file to the list
  (A/DOOMPWAD.CFG up to 4 PWADs, A/DOOMDEH.CFG up to 6 DEH/BEX; the load order is the order you added them: btsx_e1a first, then btsx_e1b).
  LEFT clears the list of the highlighted item. A green "Added. RIGHT shows all the files" confirms; "Already in the list" / "List is full: LEFT clears it" refuse. RIGHT (info screen) lists every file.
  VIDEO on another row only explains itself. Footer on those two rows: "SET:new VIDEO:add LEFT:clear RIGHT:info".
* Code: `sel_cfg_add()` in doom_select.h (pure, tested in launcher/tests/fe_test.c T12, 53 checks pass), FE_K_VIDEO in doom_fe_glue.h, KEY_VIDEO mapped in gui_doom.c, browser kinds 3/4 in on_file_selected().
  KEY_VIDEO is 0x2000 in this camera's kbd.c (platform/ixus145_elph135).
* Not compiled with the CHDK toolchain here; tested on the PC only.

## Round 11: AUTOSAVE
* Pause menu (PLAYBACK key by default) has a new row **"Autosave: OFF / every 2 / 5 / 10 / 15 min"** (row 5 of 7; SET or LEFT/RIGHT cycle it; saved at once in A/DOOMAUTO.CFG = `AUTOSAVE=<minutes>`; applied live, no restart).
* When on, the blob (doomgeneric_chdk.c `autosave_watch`) saves with DOOM's own `G_SaveGame()` into **slot 5 = the 6th slot** of the Load/Save screens, description "AUTO MAP05" / "AUTO E1M3":
  3 seconds after every level start, then every N minutes of game time. Only when safe: in a level, real game (no demo, no netgame), not paused, DOOM's own menu closed, player alive, no game action pending.
  Afterwards the on-screen "game saved." line is replaced by "AUTOSAVED". The file name carries the WAD-set tag (round 5), so every IWAD/PWAD set has its own autosave.
  Note: the 6th slot is reserved when autosave is on (a manual save there is overwritten at the next autosave).
* To load: DOOM's own Load Game screen -> the 6th slot. (Not added: "save when leaving DOOM" and "continue" on the front-end.)
* ABI v6 (`doom_cb_t.autosave_min`, DOOM_ABI_MAGIC 0xD00D0006): rebuild BOTH doom.flt and DOOM.BIN (a stale blob is refused with "ABI mismatch").
* PC test (real engine, DOOM2.WAD, 1 min interval): saves at level start and at 2100 tics; loading the file with G_LoadGame resumes the level (leveltime 2207, health 100). menu_test.c T-AUTO and the updated exit-row tests pass.

## Round 11b: build fix
* `modules/games/doom_chdk_abi.h` (the launcher's copy of the ABI) was not updated with `autosave_min` / magic 0xD00D0006 -> "doom_cb_t has no member named autosave_min". Both copies are identical again.
  build-blob.sh now stops with an error when the two copies differ. The 3 -Wmisleading-indentation warnings (doom_clock.h, doom_logview.h) are fixed; modules/Makefile lists all gui_doom.c headers as dependencies.

## Round 12: TWO separate save features (names changed to avoid confusion)
Pause menu rows (8 now): Resume / Remap keys / Cheats / Sound settings / **Timed autosave: OFF|every 2|5|10|15 min** / **Level-start save: ON|OFF** / Exit to DOOM menu / Exit to Games menu.
* **Timed autosave** (as before, but NO LONGER also saves at level start): every N minutes of game time -> slot 5 = the 6th slot, description "AUTO MAP05", message "AUTOSAVED".
* **Level-start save** (new): 1 second after every level starts (also when you retry a level after dying) -> slot 4 = the 5th slot, description "LEVEL MAP05", message "LEVEL SAVED".
  A level that is only RESUMED from a savegame never counts as a start, so loading never overwrites the level-start save. Default OFF.
* Both settings are in A/DOOMAUTO.CFG (`AUTOSAVE=<min>` and `LEVELSAVE=0/1`), applied live. SET (or LEFT/RIGHT) changes the highlighted row. Each IWAD/PWAD set has its own slots (WAD-set tag in the file name).
* ABI v7 (`doom_cb_t.levelsave`, magic 0xD00D0007), BOTH copies of doom_chdk_abi.h updated and identical; rebuild DOOM.BIN and doom.flt.
* PC test (real engine, DOOM2.WAD): slot 4 "LEVEL MAP01" at leveltime 36, slot 5 "AUTO MAP01" at leveltime 1990; loading the timed save did not touch slot 4. menu_test (8 rows, independence, persistence) 0 failing.

## Round 13: PERFORMANCE mode (menu row "Performance settings" -> screen PERFORMANCE; saved in A/DOOMPERF.CFG)
Pause menu is now 9 rows: Resume / Remap / Cheats / Sound / **Performance settings** / Timed autosave / Level-start save / Exit to DOOM menu / Exit to Games menu.
Screen PERFORMANCE (SET or LEFT/RIGHT toggle the row):
* **Detail: HIGH / LOW** - DOOM's own low detail (half horizontal resolution): the biggest single saving. PC build, same level, 4000 frames: 1.25 s -> 0.32 s of engine time.
* **Display: FULL width / FAST 2x** - FAST draws 640 px (exact 2x, 40 px black bars each side): a viewport group is 2 DOOM pixels instead of 4.
* **Music: FULL (9 voices) / LIGHT (5 voices)** - fewer FM voices (DM_SetLight in doom_music.c).
* **FPS counter: OFF / ON** - top-left: `FPS` = pictures drawn per second, `TPS` = game tics per second (35 = full game speed; lower = the GAME itself is slowed), `SKIP` = pictures skipped per second by the frame skip.
  USE THIS FIRST: send me FPS/TPS/SKIP for a few situations (title, empty room, big fight, with and without music) and we will know where the CPU goes.
Always on (no setting, output byte-identical): **faster picture conversion** (render_fb): a DOOM row is converted ONCE into a cached scratch row and copied with memcpy (word stores) to every viewport row showing it
(40 of the 240 rows are copies), chroma is packed (one load per pixel), and the viewport is no longer written byte by byte. Verified against the old algorithm: 0 differing bytes of 259200.
* ABI v8 (+ perf_detail_low, perf_music_light, perf_gametic, perf_skipped): BOTH doom_chdk_abi.h copies updated; rebuild DOOM.BIN and doom.flt.
* Tests: menu_test (T-PERF, 9 rows, all earlier tests adjusted) passes; conversion equivalence test; real engine + real audio under ASAN with light music / low detail, also toggled every 300 frames during play (DOOM2 and Batman): no error.
* NOT measured on the camera: how much each option saves there. That is what the FPS counter is for.
* Round 13b build fix: `g_disp_fast` / `g_show_fps` were declared after render_fb()/cb_draw() used them ("undeclared"); moved up. FAST display falls back to FULL when the viewport is narrower than 640 px.

## Round 14: performance defaults + game speed (TPS) diagnosis
1. **Defaults** (when A/DOOMPERF.CFG does not exist): Detail LOW, Display FAST 2x, Music FULL, FPS counter off. A saved DOOMPERF.CFG still overrides (menu_test updated).
2. **Why TPS can read 30-34 without the game being slow, and what is really lost** - measured with the REAL engine on the PC, simulating a game-loop pass of N ms (host_test_exit harness, steady state, DETAIL low):
   pass 29 ms -> 34.9-35.1 tics/s; 40 ms -> 35.0; 60 ms -> 35.0; 90 ms -> 35.0; 130 ms -> 35.0; 200 ms -> 28.3 (tics ARE lost beyond about 140 ms per pass).
   DOOM's loop runs several tics in one pass to catch up (the backlog limit is 63 tics), so game speed is exact until a single pass takes longer than ~4 tics (140 ms).
   A one-second window that counts the engine's tic counter between two samples can only read 34 or 36 around a true 35, and readings in the low 30s need real passes > 140 ms (hitches).
3. **FPS counter now shows `FPS n  TPS x.y  SKIP n  MAX ms`**: TPS = average of the last 4 seconds, rounded to 0.1 (35.0 = full speed; tested: steady 35 -> 34.9-35.0, a real slowdown to 28 -> 28.1);
   MAX = the longest game-loop pass of the last second (ABI v9: doom_cb_t.perf_maxms, measured in the blob). MAX above ~140 means a hitch long enough to lose game time.
   If TPS stays under 35 send me TPS and MAX for: the title screen, an empty room, a big fight, a new level loading. MAX tells hitches (SD reads, lump loading) from sustained load.
4. ABI v9 (both doom_chdk_abi.h identical); rebuild DOOM.BIN and doom.flt.

## Round 15: static RAM cut + CPU fault trap + the BOOM engine (engines/prboom/, see its README.md)
* **DOOMBOOM.BIN** = PrBoom 2.5.0 (Boom 2.02 / MBF) as a second blob, built by `engines/prboom/build-blob-prboom.sh`; the launcher loads it when `START GAME [BOOM]` is selected (VIDEO on START GAME toggles, A/DOOMENG.CFG).
  Needs `data/PRBOOM.WAD` in the card root. First version: NO sound/music yet, no low detail, no frame skip (see the README).
* **Static RAM cut**: MAX_SCREENWIDTH/HEIGHT 2048x1536 -> 320x200 (static tables -120 KB on x86-64, visplanes 16 KB -> 2.6 KB each), stack frames cut (PATH_MAX 4096 -> 128, P_SetMobjState table to the heap, R_InitTranMap tables static),
  message buffer 2048 -> 384. Largest stack frame now 2.9 KB (was 18.8 KB). A real allocator with free() for the Boom blob (platform/pb_alloc.c, stress-tested).
* **CPU fault trap in the Boom blob**: same doom_trap.c as the vanilla blob, installed by platform/pb_main.c. New **self-test**: an empty `A/DOOMTRAP.TEST` makes the blob execute an undefined instruction ~3 s into a level,
  so you can confirm on the camera that a fault ends as "DOOM crashed: undefined instruction at PC=..." and not as a crash (both engines: trap_selftest() is in doom_trap.c; the vanilla blob does not call it yet).
* Fixed in PrBoom: sky drawing read one element before an array (found by ASAN).
* PC tests: allocator stress test, host_pb (real engine + platform) on DOOM2 / Batman / BTSX E1 / E2 with ASAN, autosave + level-start save in the Boom blob, fe_test T13 (engine switch).

# Round 16 (2026-12-05): exit crash confirmed fixed, RAM / CPU-yield menu rows, PTP mailbox merged
* **Exit crash resolved.** `A/DOOMLAST.TXT` of a Back To Saturn X session on the camera (RAM slice 40 MB): `engine stack ... = 65536 9312 1`, `result = 0`, 5 leftover handles closed, CHDK heap unchanged (2796 KB), no crash when the launcher is left. 9312 bytes is more than the 8192-byte CHDK task stack the engine used to run on: the stack-overflow hypothesis is confirmed ([EXIT-CRASH-AND-FILE-HANDLES.md](EXIT-CRASH-AND-FILE-HANDLES.md), section 3).
* **New quirk found in the same session:** after leaving DOOM, photos near the one DOOM was started from show `Incompatible JPEG` while flicking through them; a power cycle clears it, files untouched, likelier with a higher RAM slice. Probably DOOM overwrote memory Canon's JPEG decoder works in; documented, not investigated further.
* **A contributed patch** (CPU yield for chdkptp, PTP mailbox v2 with video snapshot, PC bridge) was merged into `gui_doom.c` by applying its cumulative diff to the current tree (7 of 8 hunks applied with small offsets; the hunk that calls `yield_cfg()` in `launch()` was placed by hand after `ram_cfg()`). The yield default was changed from 40 ms to **OFF**.
* **Two new Settings rows**, written in English like the rest of the menu: *RAM for DOOM* (`DOOMRAM.CFG`) and *Yield CPU to chdkptp* (`DOOMYIELD.CFG`, with a warning screen and a confirmation). `menu_test.c`: new `t_ram_yield()`. Launcher macros added in `gui_doom.c`: `DMN_RAM_MB`, `DMN_YIELD_GET`, `DMN_SET_YIELD`.
* The bridge was copied to `tools/elph135-bridge/` (English README added, the original kept as `README.vi.md`), its test is part of `./run-tests.sh`, and docs were synchronised (guides EN + VI, reference, limitations, troubleshooting, changelog).
* Not verified: `doom.flt` was not built with the CHDK toolchain in this round, the new rows and the mailbox have not run on a camera.
* **Round 16, second part (2026-12-06).** (1) Autosaves moved to the hidden slots 8 (level start) / 9 (timed) in both engines, so no manual slot is lost (PrBoom's Load / Save screens show 0..7, doomgeneric's 0..5; `savegamestrings` has 10 entries, and `sv_map` accepts one digit); pause-menu row *Load autosave* + ABI v11 (`load_request`, `autosave_desc`). (2) *Yield CPU to chdkptp* ON = 1 ms (after every frame) instead of 40 ms. (3) Boom Quit Game: SET did nothing and Y from the on-screen keyboard ended with an error. Reading the source: `M_Responder` lets only `y`, `n`, space and Esc through a Y/N message and `M_QuitResponse` accepts only `y`, while the launcher's USE key reaches PrBoom as a space (`pb_video.c map_key`) = cancel; and `M_QuitResponse` called libc `exit(0)` although this port leaves everywhere else through `I_SafeExit`. Both fixed in source; the error was not reproduced (no log), so the cause of the error screen is the libc `exit()` path by elimination, not by observation.
* **Round 16, third part (2026-12-10).** The owner tested the previous round on the camera. **Verified (CAM):** DEHACKED on both engines, 4 PWADs + the "full" message for the fifth, per-WAD-set saves on both engines, Boom sound, next / previous weapon, ALT button, cheats menu, config files, `DOOMTRAP.TEST`, MPU guard (works, not a guarantee), the Settings rows with the yield warning screen, the PTP mailbox with every feature, the web bridge with live video (`TestMBX.mp4`), and **Quit Game** (leaves normally, no crash). **Found:** (1) the autosaves landed in the first manual slot on BOTH engines. Cause: `G_SaveGame()` carries the slot in the 3-bit `BTS_SAVEMASK` field of the ticcmd, so slot 8 -> 0, 9 -> 1 (the same wrap exists in the vanilla engine). Fix: vanilla uses the hidden slots 6 / 7 (fit in 3 bits, not shown by its 6-slot menu), Boom saves through the new `G_SaveGameHidden()` into 8 / 9; `run-tests.sh` now checks both. The first version is a lesson in not trusting a number range without reading how it travels. (2) The on-screen keyboard costs more than 60 % of the frame rate while open. (3) ALT is ignored while the engine starts / the IWAD loads, and at the front-end menu it leaves without the `DOOM EXITED` message. (4) A PWAD that changes cheat codes defeats the cheats menu. (5) Clock / date / battery layout is not what the owner wants. **Decision:** RAM for DOOM stays at the default 8 MB and 8 MB is the documented recommendation (23 MB: only a temporary `Incompatible JPEG`, but an unforeseen effect on the card cannot be excluded).
* **Round 16, fourth part (2026-12-11).** The saving fix worked on the camera (the autosave is in the hidden slot and listed by *Load autosave*), but *Load autosave* loaded manual slot 1: `G_LoadGame(slot, false)` queues the load through the same 3-bit `BTS_SAVEMASK` ticcmd field, so slot 8 -> 0. I fixed the save path and forgot the load path, and even wrote in PATCHES.md that loading "never had the limit" without reading `G_LoadGame`. Added `G_LoadGameHidden()` (sets `savegameslot`, `gameaction = ga_loadgame` directly) and a check in `run-tests.sh`. The vanilla engine loads with `G_LoadGame(filename)`, so it was not affected in theory; not confirmed on the camera.
* **Round 16, fifth part (2026-12-12): documentation audit.** Docs checked against the code (ABI header, `gui_doom.c`, `doom_menu_glue.h`, the engines, build scripts) and against each other, EN against VI. Found and fixed: `AUDIO.md` (driver name, ABI v2 vs v11, channel counts, 12 kHz claim contradicting LIMITATIONS, test counts and paths, moved/renamed files, stale "not verified" list - rewritten, the old facts kept under *History*); `ARCHITECTURE.md` still said ABI v10; arena size quoted as 7.1 / 7.2 / 7.3 / 7.4 MB in five places (now one derived figure with its source); weapon actions described as if both engines behaved alike; CHANGELOG statuses (Boom sound, autosave); `PUBLISHING-CHECKLIST` release-note advice; VI guides missing items present in EN (`DOOMBG.BIN`, Freedoom note, `MBX_ADDR` row, audio check tool); status labels unified (**PC / CAM / NOT VERIFIED / FIXED, PC / FIXED, CAM**). Found but **not** changed (code, out of scope): stale comments in `doom_menu_glue.h` (autosave "slot 6" / "slot 5" at the top) and `engines/vanilla/tests/host_test.c` (names `elph135_audio.h`).
* **Round 16, sixth part (2026-12-13).** The owner confirmed on the camera: autosave and *Load autosave* work on the vanilla engine, and next / previous weapon change the weapon on the vanilla engine. Hypothesis for the on-screen keyboard frame-rate drop (> 60 %): drawing the keyboard uses the CPU time DOOM needs (not measured). A sweep of **code comments** was made for statements that no longer match the code: autosave slot numbers in `doom_chdk_abi.h` (both copies), `doom_menu_glue.h`, `pb_main.c`; the old driver name `elph135_audio.h` in `doom_audio.c`, `doom_audio_glue.h`, `host_test.c`; the menu list in `gui_doom.c` / `doom_menu_glue.h`; "colour packing NOT yet confirmed" in `gui_doom.c`; "at the end of the PLAY menu" in `doom_osk.h`; an unexplained `PORT-NOTES.md` in `doom_blob.ld`; a duplicated comment line. Only comments changed (checked by comparing the code with comments stripped before and after). Left alone on purpose: `elph135_audio_v4.h` (a frozen, byte-identical driver whose comments still name `docs/COMPAT.md`, `HANDOFF-AUDIO-ELPH135.md` and `elph135_audio.h` - see [../reference/AUDIO-DRIVER-VERSIONING.md](../reference/AUDIO-DRIVER-VERSIONING.md)) and the upstream PrBoom / Chocolate Doom sources.
* **Round 16, seventh part (2026-12-13): public beta preparation.** The owner confirmed that the Boom engine loads the autosaves from the right (hidden) slot. The project owner / camera tester is named in `CREDITS.md`: Huỳnh Trọng Nghĩa. Repository prepared for **`v0.9.0-beta`** (README beta banner, `RELEASE-NOTES-v0.9.0-beta.md`, changelog header, publishing checklist). No code was changed for the release.
* **Round 16, eighth part (2026-12-13): licence and credits.** Copyright line added (Huỳnh Trọng Nghĩa and contributors); licence review in `CREDITS.md` (doomgeneric `master` zip, sd1000-doom, chdkptp); the maintainer asked for "open source, non-commercial": the licence stays GPL-2.0-only (a non-commercial condition cannot be added to GPL code) and the wish is stated as a **request**, not a licence term. CHDK 1.6.1 and 1.7.0 beta recorded as tested. Release notes moved to the repository root.
* **Round 16, ninth part (2026-12-13): release assets.** The four built files of `v0.9.0-beta` (`doom.flt` 57,156 B, `ramtest.flt` 15,756 B, `DOOM.BIN` 441,660 B, `DOOMBOOM.BIN` 678,428 B) were built by the owner against CHDK trunk r6358; their SHA-256 sums and that of `PRBOOM.WAD` are in `RELEASE-NOTES-v0.9.0-beta.md`. A byte search found the ABI v11 magic `0xD00D000B` in `doom.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` (and no v10 magic); `ramtest.flt` does not use the ABI. This shows they were built from the current headers, not that they equal the source in this zip.
* **Round 16, tenth part (2026-12-13): dim menu rows.** The owner noticed that some Settings rows do nothing on the other engine (Detail LOW exists only in the vanilla engine). Checked every ABI setting against the two engines: `perf_detail_low` is read only by `doomgeneric_chdk.c` (the Boom platform layer ignores it, as does `perf_skipped` / `perf_maxms`), and `DOOMRAM.CFG` only matters to the Boom engine; everything else is used by both. The launcher already knows the running engine (`g_engine`), so the menu now draws those two rows dim and says why in their text. A test-harness lesson: keys scheduled in a second batch after `frames_until()` were not seen; queue a whole key script, then run the frames once.
* **Round 16, eleventh part (2026-12-13): dim rows confirmed, release files rebuilt, media.** The owner confirmed on the camera that the two dim rows are dimmed correctly on both engines and readable. He rebuilt the files: `ramtest.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` are byte-identical to the first set (same SHA-256); only `doom.flt` changed (57,564 B, SHA-256 `24c2d866b0f30c58a3b8f66b21d9875397b090e36f5f488f6eb5a5d812264527`, it contains the new dim-row strings). `RELEASE-NOTES-v0.9.0-beta.md` and `SHA256SUMS` were updated. The 73 MB test video `TestMBX.mp4` (84 s, 1280x720) was looked at: the laptop shows the web bridge page (*camera connected, game running*, status line about 33 fps / video about 10 fps) while the camera in front shows the same game on its own screen. A small copy (about 8 MB) and three stills were made; `docs/media/` documents them, with a privacy checklist (browser tabs, the `?t=` token in the URL, taskbar, audio).
* **Round 16, twelfth part (2026-12-13): releases folder.** The maintainer asked to keep the release builds in the repository: `releases/v0.9.0-beta/` (+ `releases/README.md`), with `.gitignore` exceptions and `.gitattributes` entries. **A conflict found and resolved:** my previous round put three DOOM photos in `docs/media/`, but the checklist's own rule 1b forbids DOOM pictures in the repository or a release, and `.gitignore` excludes `*.jpg` (the pictures would have silently not been committed and the links would have broken). The pictures were removed from the tree and `docs/media/README.md` now only describes them; where they go is the maintainer's decision (checklist step 2).
* **Round 16, thirteenth part (2026-12-13): documentation review fixes (docs only).** Release notes: `ramtest.flt` described as an optional developer module (RAM MAP, its two *Arm* items write RAM); "No WADs are included" replaced by a wording that separates the games' IWAD/PWAD files (not included) from `PRBOOM.WAD` (the Boom engine's own GPL data file, included); the web bridge's need for *Settings -> Yield CPU to chdkptp* (OFF by default, may lower the frame rate) stated in the release notes, README and LIMITATIONS; mailbox and live video: tried on the camera, video performance not benchmarked (one reading in one recording). Also: the PTP mailbox doc no longer calls the code a "contributed patch", the bridge's latency figure is labelled an estimate, a broken link label in the release notes was fixed. A consistency matrix across README, README.vi, RELEASE-NOTES, LIMITATIONS and `releases/` was checked. No source file and no binary was changed (the release checksums still verify).
* **Round 16, fourteenth part (2026-12-13): videos.** The maintainer published two demo videos on YouTube ([Playing DOOM II on the Camera Canon Powershot ELPH 135](https://youtube.com/shorts/863WJGSsSmQ), [TestMBX](https://youtu.be/uaXrbCgpZPU)) and asked for them in the media page: option (a) of the publishing checklist. Links added to `docs/media/README.md`, both READMEs and the release notes; no video or still is stored in the repository or attached to the release. The YouTube pages could not be opened from this environment (rate limit), so the descriptions come from the titles and the maintainer's words; the 33 fps / 10 fps reading is from the local copy of the TestMBX file.
* **Round 16, fifteenth part (2026-12-13): showcase wording (docs only).** The TestMBX video is described as DOOM running directly on the camera, its picture sent over USB PTP (the mailbox, read with `chdkptp`) to a computer and shown in a web browser; displayed under the name "TestMBX – PTP Mailbox & Web Bridge Demo" (the YouTube title stays *TestMBX*). Quick Start: `doom.flt` required, `ramtest.flt` optional for developers. ESP32-S3: mentioned only in the mailbox protocol notes as a future host idea, now stated as such; nothing about the video involves one. Left alone because code is out of scope: two source comments in `gui_doom.c` that name an ESP32 as a possible PTP host.
* **Round 16, sixteenth part (2026-12-15): first CI run failed.** On GitHub the `pc-tests` job stopped at `./run-tests.sh: Permission denied` (exit code 126): the repository was uploaded from Windows, where git does not record the executable bit, so every `.sh` file was stored as mode 100644. Reproduced here by removing the bit (`chmod a-x`). Fix: the workflow runs `bash ./run-tests.sh`, and the scripts that call other scripts do so through `bash` (`run-tests.sh` twice, `engines/vanilla/build-blob.sh`, `engines/vanilla/tests/run.sh`), so nothing depends on the bit any more; with the bit removed the whole suite passes. The bit can still be set in git with `git update-index --chmod=+x`.

