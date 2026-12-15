# Known limitations

Written to be honest about what is and is not proven. **PC** = covered by the PC tests (`./run-tests.sh`); **CAM** = seen working on a real camera; **NOT VERIFIED** = no real-camera evidence yet; **FIXED, PC** = a defect that was found and is fixed in the source, with only PC evidence (tests, build or a static check); **FIXED, CAM** = a defect that was found and is fixed, and the fix was seen working on the camera. A statement without one of these labels is background, not a verification claim.

## Verification status (ELPH 135, fw 1.00c)
| Feature | Status |
|---|---|
| Launcher, front-end menu, file choice, vanilla engine (DOOM / DOOM II, saves) | **CAM** (earlier sessions) |
| Vanilla sound effects and music | **CAM** (correct tune, see below) |
| Boom engine (PrBoom): starts, loads DOOM II in about 1 s, plays | **CAM** |
| CPU fault trap (crash -> error screen with PC, ADDR, INSN) | **CAM** (caught real crashes) |
| MPU guard page | **CAM**: works on the camera (`MPU guard: ON (top of arena)`; `A/DOOMGUARD.TEST` for a deliberate overrun). It is a safety net, **not a guarantee**: it cannot prevent every kind of memory error |
| On-screen keyboard (opens, types, no flicker) | **CAM**. **Known cost: while it is open the frame rate drops by more than 60 %**; closing it restores the speed. Probable cause (the owner's hypothesis, **not measured**): drawing the keyboard takes CPU time away from the engine - the launcher composites it into every converted row of every frame |
| RAM MAP (`ramtest.flt`, optional developer tool; scan, canaries, check, diff scan, arm RANGE with backup) | **CAM** (the measurements are in [reference/RAMMAP.md](reference/RAMMAP.md)) |
| Closing the files the engine leaves open (`launcher: ... leftover handles closed` in `A/DOOMLAST.TXT`) | **CAM**: 4-5 handles are left open per game and are closed. **NOT VERIFIED**: that the firmware's file table (84 slots) no longer fills up after many games in one power-on |
| `A/DOOMRAM.CFG` (more RAM for the Boom engine) | **CAM**: 23 MB is accepted and the game plays (48 MB too, with an earlier build that allowed it); a 40 MB slice ran Back To Saturn X (peak 5808 KB). 23 MB is the amount heavy PWADs need. **Recommendation: leave it at the default 8 MB.** Large values only cause a temporary `Incompatible JPEG` (below), but a small chance remains that they affect the card in a way nobody has foreseen. 24..40 MB is experimental |
| Private 64 KB engine stack, stack depth logged | **CAM** (Back To Saturn X, RAM slice 40 MB, `DOOMLAST.TXT`): `engine stack: size / deepest use / private stack on = 65536 9312 1`. The engine reached **9312 bytes, more than the 8192 of the CHDK task it used to run on**: the overflow was real. The ARM trampoline `call_on_stack` works |
| D-cache clean + invalidate around the engine run (`A/DOOMCACHE.OFF` turns it off) | built and in use on the camera; it was **not** the cause of the old exit crash (the stack was) |
| **Leaving the launcher after a Boom WAD (Back To Saturn X)** | **FIXED, CAM**: with the private stack the launcher gets control back (`blob returned; ... result = 0`, 5 leftover handles closed, CHDK heap `2796 -> 2796` KB) and the camera no longer crashes when the launcher is left. Tested with Back To Saturn X; the other WADs of the earlier crash list (10X10) were not re-tested in that session |
| `Incompatible JPEG` on photos near the one DOOM was started from, after leaving DOOM | **CAM, known quirk, harmless**: temporary, a power cycle clears it, the files are untouched; likelier with a higher *RAM for DOOM* (so: keep the default 8 MB unless a WAD needs more). The cause (DOOM overwriting memory Canon's JPEG decoder works in) is a **strong guess, not measured** - see below |
| Next / previous weapon on the Boom engine | **CAM** |
| Next / previous weapon on the vanilla engine | **CAM** (the weapon changes correctly; the code binds `key_nextweapon` / `key_prevweapon` to `]` / `[` in `doomgeneric_chdk.c`). Both launcher actions are unassigned by default |
| Boom engine sound effects and music | **CAM** (plays well; MIDI music lumps stay silent, see below) |
| CHDK versions | **CAM**: CHDK **1.6.1** and **1.7.0 (beta)** (owner's tests); the prebuilt `doom.flt` was built against CHDK trunk **r6358**; other builds **NOT VERIFIED** - `doom.flt` must match the CHDK core you boot |
| Merged pause menu, Settings screen, CPU-trap and MPU-guard switches, `DOOMSYS.CFG` | **CAM** (menu, on-screen keyboard and Settings reported working) |
| **Dim rows** in the menu: *Detail* (Boom engine) and *RAM for DOOM* (vanilla engine) are drawn grey because the running engine ignores them | **CAM** on both engines (owner: dimmed correctly, text readable); menu logic also **PC** (`menu_test.c`, `t_dim`) |
| `A/DOOM*.CFG` files (`DOOMKEYS / SND / PERF / AUTO / SYS / RAM / YIELD`) | **CAM**: all are created on the card |
| `A/DOOMTRAP.TEST` (deliberate crash to try the CPU fault trap) | **CAM** |
| DEHACKED on both engines (vanilla: Chocolate Doom 2.3.0 parser; Boom: PrBoom's DEH/BEX) | **CAM** |
| Up to **4 PWADs**; the fifth is refused with a *full* message | **CAM** |
| Savegames per WAD set (tag in the file name): a save is found again only with the same IWAD + PWADs, on both engines | **CAM** |
| CHDK's ALT button leaves the game at once | **CAM**, with two exceptions (see *Hardware / firmware*) |
| Cheats menu (pause menu) | **CAM**; a PWAD that changes the cheat codes can make the menu entries stop working (type the code on the on-screen keyboard) |
| Settings rows **RAM for DOOM** (writes `DOOMRAM.CFG`) and **Yield CPU to chdkptp** | **CAM**: the rows work; the yield switch shows its warning screen when turned ON and the value is kept in `DOOMYIELD.CFG`. **The default RAM stays 8 MB and 8 MB is the recommendation** (see the `DOOMRAM.CFG` row). PC tests: `menu_test.c` |
| **Autosaves in hidden slots** (vanilla 6 / 7, Boom 8 / 9) and the pause-menu row **Load autosave** (ABI v11) | **FIXED, CAM on both engines** (autosave, hidden slots and *Load autosave* all confirmed by the owner). History: (1) the first version used 8 / 9 on both engines and the level-start autosave landed in the player's first manual slot (a save/load request carries its slot in a 3-bit ticcmd field: 8 -> 0, 9 -> 1); fixed (vanilla 6 / 7; Boom `G_SaveGameHidden`). (2) *Load autosave* then loaded manual slot 1 on the Boom engine because `G_LoadGame()` wraps the slot like `G_SaveGame()`; fixed with `G_LoadGameHidden`. The vanilla engine loads by file name, which carries no slot number. Menu logic: **PC** (`menu_test.c`). *A card that ran an early build may have a manual slot 1 / 2 overwritten by an autosave.* |
| Boom engine: **Quit Game** (SET or Y on the on-screen keyboard) | **FIXED, CAM**: leaves normally and no longer crashes. The change: the use key means Yes on a Yes/No message and `exit(0)` became `I_SafeExit(0)` (which of the two cured the error screen was not isolated) |
| PTP mailbox (remote keys, key events, 8-bit video snapshot) and the web bridge `tools/elph135-bridge` (touch / keyboard control, live video) | **CAM**: every feature was tried on the camera and works. It **needs *Settings -> Yield CPU to chdkptp* ON** - **OFF by default, and the sleeps it adds can lower the game's frame rate**. Also PC tests (`tools/elph135-bridge/tests/test_bridge.py`). **Video performance: NOT benchmarked** - the owner's recording shows the page's status line at about 33 fps (game) and about 10 fps for the video stream, a single reading with the yield ON (see [media/README.md](media/README.md)); no systematic measurement of frame rate, latency or load |
| Clock, date and battery display in the menus | **CAM**: shown clearly. The layout is **not what the owner wants yet** (to be redesigned) |
| `prboom.cfg` is written and read back (settings kept); default gamma 0 | PC; **NOT VERIFIED** on a camera |
| Other camera models / firmware versions | **not supported** - see [PORTING.md](PORTING.md) |

## Hardware / firmware
* **Only the ELPH 135 / IXUS 145, firmware 1.00c.** The raw-buffer address (`0x02F95130` cached), the uncached-alias bit (`0x40000000`), the blob link address (`0x02FA0000`), the Canon audio-driver entry points,
  the vector-table layout used by the fault trap and the MPU layout used by the guard page are specific to this camera and firmware. Other firmware = different addresses.
* **Playback must show a still photo.** The raw buffer is only idle while a photo is displayed. Launching with a *video* selected corrupted the display (CAM). There is no check for it yet - the launcher cannot refuse politely.
* **Do not take pictures or change mode while the game runs.** The game uses memory that the camera needs for shooting. (RAM MAP's canaries show which memory the other modes touch.)
* **CHDK's ALT button leaves DOOM at once** (Playback or Help, as configured in CHDK; read from `conf.alt_mode_button`). No action can use that button; the menu key moves to the other key when needed. **Verified on the camera**, with two exceptions: (1) while the launcher is still starting the engine and loading the IWAD the button is not looked at, so the game does not stop until loading is over; (2) pressed in the **front-end menu** (before a game), it leaves as well but **without the `DOOM EXITED` message** that appears when it is pressed during a game.
  The press is noticed once per game frame (and every 30 ms in the menu): at a very low frame rate a press shorter than one frame can be missed. Only the *button* is observable: leaving ALT mode some other way (USB remote, script, shutdown logic) does not exit DOOM.
* Battery drain and heat: the CPU runs flat out and the speaker amplifier is on while sound plays. Auto power-off settings still apply.
* A crash with the CPU fault trap OFF (or in a place the trap does not cover) shows as a **DryOS panic** and a reboot. It does not touch the camera's flash, but the SD card can be left with half-written files; use a spare card.
* **The CPU has no FPU**: `float`/`double` code is software emulated (slow); the `softfp` libm of the toolchain must never be linked (it contains FPU instructions).
* **Fixed - crash right after leaving the launcher.** With some Boom WADs (10X10, Back To Saturn X; not with the vanilla engine) the game used to exit normally and a moment later the camera crashed in Canon's `CtrlSrv` task. Cause: the engine ran on the stack of the CHDK task (8 KB) and the Boom engine needs more (measured: 9312 bytes). It now runs on a private 64 KB stack and the crash is gone (**CAM**, Back To Saturn X). Keep `A/DOOMSTK.OFF` off the card. History and evidence: [history/EXIT-CRASH-AND-FILE-HANDLES.md](history/EXIT-CRASH-AND-FILE-HANDLES.md).
* **Known quirk - `Incompatible JPEG` after DOOM (temporary).** After you leave DOOM, flicking through photos can show `Incompatible JPEG` on the photos *around* the one DOOM was started from (the neighbouring pictures of that area). **Switch the camera off and on and it is gone**; the picture files on the card are never touched. The most likely cause is that DOOM has overwritten memory Canon's JPEG decoder uses (not measured; RAM MAP's canaries only prove that Canon does not *write* there while no JPEG is decoded). **The higher *RAM for DOOM* (`DOOMRAM.CFG`), the likelier it is**, so keep the default 8 MB unless a WAD needs more. Not a crash and no data is lost.

## CHDK coupling
* `doom.flt` is a CHDK **module** and must match the CHDK core you boot (build number / module interface). Developed against a trunk snapshot with `version.inc` `1.7.0`. If CHDK refuses the module, rebuild it from your tree. **No prebuilt binaries are shipped.**
* The CHDK build needs the execute bit on its helper tools; zip extractors on Windows may drop it (build in WSL/Linux).
* `modules/Makefile` needs the lines of `launcher/modules/Makefile.lines` (`launcher/install.sh` adds them; keep `games/simple_game.c` in the dependency if you rebase onto a newer trunk).
* No 64-bit integer math, `float` or libm in anything that runs inside a CHDK module (`elf2flt` cannot resolve `__aeabi_lmul` etc.); the engine blobs link newlib + libgcc soft-float only (PrBoom: its own `sqrt`/`atan2`).

## Game / engine
* **Memory:** DOOM's zone is fixed at **6 MB** inside the arena (default 8 MB slice minus blob, audio memory and private stack: **about 7.3 MB = 6.97 MiB for the Boom blob**, computed from the logged layout, `blob_end` `0x0307CE88`; the vanilla blob is smaller, so its arena is larger, but its figure was **not logged** with the current layout - older notes said ~7.4 MB). All 32 Doom 2 maps and all 36 Ultimate Doom maps
  load on the PC test with the same allocator (PC). Large community maps or heavy PWAD content may exceed 6 MB; the game then stops with a `Z_Malloc` message instead of hanging.
* **One IWAD plus up to 4 PWADs** (`-file`, from `A/DOOMPWAD.CFG` or the menu). No network game or multiplayer, no mouse (a PC can press keys and watch the picture through the USB mailbox bridge, see [reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md); that is remote control, not netplay). Other DOOM command-line options are not exposed.
* **ZDoom/GZDoom-only PWADs cannot run on either engine.** Tried for real on the PC harness with DOOM2.WAD: *Backrooms* (DECORATE, 661 PNG lumps, `TEXTURE1` with 1 texture replacing Doom 2's 428, maps without
  SEGS/SSECTORS/NODES, dozens of custom thing numbers, Boom/ZDoom specials, non-MUS music) -> `R_TextureNumForName: SW1BRCOM not found`; *Resident Doom* (UDMF `TEXTMAP`, ACS, `ZNODES`, 172 PNG graphics, 120 MB) -> `Bad V_DrawPatch`.
  Features that would be needed: PNG decoding, texture-list merging, a node builder, a DECORATE/ACS interpreter and UDMF - the last ones amount to writing a ZDoom-class engine, so the realistic answer is "use GZDoom on a PC".
  `tools/check_pwad.py` reports this before you copy the file to the card; the blob also warns (`PWAD needs GZDoom? ...`).
* **DEHACKED (vanilla engine):** Chocolate Doom 2.3.0's implementation is built in (`.deh`/`.bex` via `NAME.WAD` pairing, `A/DOOMDEH.CFG`, `DEHACKED` lumps). It is **vanilla DEHACKED only**: no MBF/Boom/MBF21 features, no DSDhacked
  (frames above 966), no MBF code pointers. A malformed patch stops with `Error parsing dehacked file` on the error screen; out-of-range entries are ignored with a warning. Costs ~23 KB of code and 7 KB of memory. Verified on the PC with *Cyberdreams* (initial bullets 50 -> 0, ammo caps, and an identical table fingerprint to glibc's parsing, using the blob's own `sscanf`) and **confirmed on the camera** (both engines)
  (a first build applied nothing there because of a stub `sscanf`; see `docs/history/FIX-EXIT-AND-WAD.md`). The Boom engine uses PrBoom's own DEH/BEX parser (more complete, Boom/MBF extensions included); it works on the camera too.
* **PWAD limits:** each added WAD costs a new lump table (~117 KB with Doom 2, the bump allocator never frees it) out of
  roughly 0.9 MB of spare arena, and PWAD lumps share the 6 MB zone, so large map packs can stop with `Couldn't realloc lumpinfo` / `Z_Malloc`. The PWAD must match the IWAD. On the camera four PWADs load and a fifth is refused with a *full* message, and a real community PWAD (Back To Saturn X) runs on the Boom engine;
  more variety of community PWADs is still untested.
* **WAD identification is by file name** (an engine rule). A renamed WAD is mis-detected. WADs with unusual names need `DOOMWAD.CFG` and a known name for the game type.
* The WAD is read from the card on demand (not loaded into RAM), so its size is not limited by RAM, but a slow or fragmented card makes level loads slower.
* **Shareware `DOOM1.WAD`** restrictions apply (episode 1 only). Freedoom WADs (`freedoom1.wad`, `freedoom2.wad`) are recognised by the engine but untested on the camera.
* **ENDOOM** screen is disabled (it ended in `exit()`); the in-game *Quit Game* now returns to LiveView cleanly (CAM). On the Boom engine Quit Game used to end at the launcher with `DOOM stopped (error)` when answered with Y on the on-screen keyboard, and SET did not confirm it; both changed and **verified on the camera** (see the table above).
* Rendering is 320x200 8-bit, converted to the camera's YUV viewport. The pixel packing of that viewport (`UYVYYY`) was assumed from the SD1000 and judged by eye on the camera (see B3 in the bug register); colour accuracy was never measured.
* **Frame rate is not benchmarked** in this repository. Expect it to be far from desktop DOOM; sound latency is about 250 ms by design.
* Save games, `default.cfg` and `DOOM*.CFG`/`DOOMAUD.TXT` are written to the card through CHDK's file API; behaviour with read-only or nearly full cards is not tested.

## Sound
* The Boom engine uses the same mixer design and the same music synth as the vanilla engine (`engines/prboom/platform/pb_sound.c`); stereo panning and pitch changes are not applied on either engine. **Boom sound verified on a camera** (plays well).
* MUS music plays on both engines; **MIDI music lumps** (some PWADs, e.g. BTSX) stay silent.
* Sound effects: 24 kHz mono 16-bit through Canon's own playback API; a first sound may stall briefly (codec power-up); the stream stops after 4 s of silence.
* **Music is a simplified 2-operator FM synth, not an OPL2 emulation**: no tremolo, vibrato, key scaling or pitch bend, so it resembles but does not match AdLib music (CAM: correct tune).
  The music load can slow the game on busy scenes; lowering `NVOICES` in `doom_music.c` helps. After the optimisation round, stutter is NOT VERIFIED.
* **12 kHz output plays at double speed** (firmware behaviour, cause unknown; B2 in the bug register). Use 24000 or 48000 (`DAG_RATE`).
* Audio is released on every exit path, but a firmware panic during playback cannot be ruled out. Audio driver code is firmware specific (`elph135_audio_v4.h`).

## Boom engine (PrBoom 2.5.0)
* No frame skip and no "low detail" mode (vanilla only); the launcher's *Display: FAST 2x* and *Music: LIGHT* apply to both.
* Memory: about 7.3 MB arena (see the *Memory* note above), of which the engine's own structures (BSP, textures, visplanes) take what the level needs; a very large level can stop with an allocation error (`DOOMLAST.TXT` shows `peak=`/`free=`).
* Compiled with `-fno-short-enums` (PrBoom assumes `sizeof(enum) == sizeof(int)`; the arm-none-eabi default is 1 byte and corrupted the renderer's settings). The build fails on purpose if that flag is missing.
* Not done: network/multiplayer, mouse/joystick, screenshots, demo recording UI, high-resolution modes, OpenGL, the original `ENDOOM`. Config in `prboom.cfg`; the translucency table `tranmap.dat` (64 KB) is built at the first start of a level.
* Limit-removing / Boom / MBF levels (e.g. BTSX) are the reason to use this engine. MBF21 and ZDoom extensions are not supported.

## Safety net (CPU fault trap, MPU guard)
* The trap catches a fault only when the game loop is armed, the code ran in SVC mode and the stack pointer lies near doom_main's stack: faults in other firmware tasks still end in the camera's own crash screen.
* It is installed only if the vector table has exactly the layout it knows; on another firmware it silently does nothing (the log says so).
* The MPU guard is **one 4 KB page** (the hardware minimum) at the top of the arena or after the blob's `.bss`. It guards a boundary, not individual heap blocks, not the task stack and not the code. DMA bypasses the MPU. There is no fault-address register: ADDR is reconstructed by decoding the faulting instruction (load/store/LDM only; unknown when the base register was `lr`).
* The switches in *Settings* apply when the game starts, not immediately.

## On-screen keyboard
* The panel is composed into the rows of the game picture, so it appears with the next game frame; with a very low frame rate the cursor feels slow. Designed for the 720x240 viewport.
* It sends DOOM key codes. Only keys the engine knows do something (F-keys, arrows, Esc, Enter, Tab, Pause, letters/digits; Ins/Del/Home/End/PgUp/PgDn are sent but most levels ignore them).
* Shift/Ctrl/Alt are sticky for one key. Holding a key for auto-repeat typing is not provided.

## RAM MAP
* A read/write test only proves an address is RAM: "unused" is an inference (idle-looking in two scans, untouched by the camera modes you tried). Arming writes to RAM that looks unused; a wrong guess can crash the camera. Nothing outside the 128 MB RAM window is touched.
* *Unchanged is not free*: a Diff scan cannot see Canon **reading** memory (code, constants). Only overwriting a range (*Arm RANGE*, original saved in `RAMBAK.BIN` first) and seeing that the camera survives tests that, and only for what you did meanwhile. The baseline of a Diff scan is valid for one power-on only.
* The checksum baseline and the range backup need free space on the card (a range of N MB needs N MB for `RAMBAK.BIN`).

## Input / menu
* The pause menu (PLAYBACK) and the *Settings* screen are described in [PLAYING.md](PLAYING.md) and [reference/PAUSE-MENU.md](reference/PAUSE-MENU.md).
* The camera has few buttons: one key = one action (plus an optional long-hold action). There is no key for strafe+turn at once besides combining buttons physically.
* The SHUTTER-HALF action is delayed by 150 ms **only while something is mapped to SHUTTER-FULL**, because pressing the shutter fully passes through half (see `dmn_keys_f`).
  A short action that shares a key with a long-hold action fires on key *release*.
* Opening the menu freezes game time; held keys are released, and keys still held when the menu closes only count after release.
* The WAD chooser quits the game, opens CHDK's browser, then waits for MENU before launching again (launching from the browser callback froze a camera in the GBC port).
  Unsaved game progress is lost; there is a confirmation step.
* The CHDK file browser lists everything on the card; only `*.WAD` (IWAD / PWAD) or `.DEH`/`.BEX` (DEH) is accepted, anything else is ignored with "Ignored: not a .WAD file".

## DOOM menu (front-end)
* Written for the ELPH 135 viewport: **720 x 240 pixels, UYVYYY (stride 1080)**. The code refuses to build for another colour format; `DOOMBG.BIN` is ignored if its size does not match. The layout assumes a **4:3 screen** (text cells
  are 16 px wide x 16 px tall so they look about right); on another screen shape the proportions will be off. The look was checked only in a PC render (`launcher/tests/fe_render.c`), not on the camera.
* Keys are read as CHDK "clicks" (on RELEASE), so a key acts when it is let go. Keys are ignored for 0.5 s after the menu appears so that the SET that started the module (or confirmed an exit) cannot press START.
* Leaving to the Games menu uses CHDK's own game-module exit (`gui_game_menu_kbd_process`) from the keyboard task; if the camera shows the wrong menu after EXIT, that call is the place to look.
* **The compatibility check is a heuristic**, not a guarantee: it reads the directory (and 24 sampled lumps for PNG), compares map styles (MAPxx vs ExMy), flags GZDoom-only lumps, maps without nodes, a replaced `TEXTURE1`, damaged directories.
  It cannot know about unknown thing numbers, Boom line specials, engine limits (visplanes, savegame size...) or memory use; those still end in the error screen. Scanning a big WAD takes a moment ("Checking files...").
* CHOOSE PWAD / CHOOSE DEH store **one** file each (several PWADs: edit `A/DOOMPWAD.CFG`, one name per line). Selecting a PWAD that does not match the IWAD is allowed (you see the verdict) but START is refused for fatal verdicts.
* The background must be a pre-converted `DOOMBG.BIN` (`tools/make_menu_bg.py`); the player's own picture replaces the generated title, so make sure it carries one if you want one.

## Build / reproducibility
* `DOOM.BIN` was verified to rebuild **bit-identically** from a clean checkout with xPack GCC 11.3.1 and doomgeneric commit `dcb7a8d` for an earlier release; not re-checked after the current changes. Other compiler versions give different binaries.
* The three binaries (`doom.flt`, `DOOM.BIN`, `DOOMBOOM.BIN`) must be rebuilt together whenever `doom_chdk_abi.h` changes (`DOOM_ABI_MAGIC`, now `0xD00D000B`).
* ARM946 has no unaligned access: read lump data byte-wise.

## Legal-ish limits of this repository
See [PUBLISHING-CHECKLIST.md](PUBLISHING-CHECKLIST.md): no game WADs (the one `.WAD` shipped is PrBoom's own `PRBOOM.WAD`), no Canon firmware dumps, GPL-2.0 obligations for binaries, trademark notes.
