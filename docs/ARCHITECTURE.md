# Architecture

How the port works, where things live, and how to change them safely. Porting to another camera: [PORTING.md](PORTING.md) (the technique narrative: [PORTING-TECHNIQUE.md](PORTING-TECHNIQUE.md)). Bug history: [history/BUGS-AND-FIXES.md](history/BUGS-AND-FIXES.md), [history/DEVELOPMENT-LOG.md](history/DEVELOPMENT-LOG.md).

## 1. The picture
```
 SD card                      CHDK (on the camera)                              raw buffer (RAM, ~8 MB slice)
 DOOM.BIN / DOOMBOOM.BIN ->   doom.flt = launcher (gui_doom.c + *.h)  -copies-> 0x02FA0000  engine blob (text/data/bss)
 *.WAD, A/*.CFG                  | fills doom_cb_t, jumps to the blob          ... arena (heap; vanilla zone 6 MB inside) ...
                                 v                                            raw_top-64 KB  audio DMA memory (uncached alias)
              engine blob (doomgeneric | PrBoom 2.5.0) + newlib  -- calls back into the launcher: time, keys, video, files, audio, log
```
* The **launcher** (`launcher/modules/games/gui_doom.c`, a CHDK module) owns everything camera specific: raw-buffer discovery, loading the blob, cache maintenance, the YUV viewport, key polling, Canon's audio API, menus, the on-screen keyboard, the file browser, the exit screen.
* A **blob** is a flat binary linked at `0x02FA0000` (cached alias of the raw buffer; running cached is what makes it fast). It cannot call CHDK: it only uses the callback table `doom_cb_t` (`doom_chdk_abi.h`, magic `DOOM_ABI_MAGIC`, **current: v11 = `0xD00D000B`**; the version history is in the comment at the top of the header: v2 audio, v3 `audio_log`, v4 user sound levels, v5 WAD selection, v6 `autosave_min`, v7 `levelsave`, v8 performance, v9 `perf_maxms`, v10 safety switches, v11 `load_request` / `autosave_desc`).
  That keeps the engines free of CHDK symbol resolution (`elf2flt` cannot cope with a module that big).
* Word 0 of a blob = entry address, word 1 = end of blob incl. BSS (start of the arena). The launcher checks both before jumping. **Both engines use the same ABI**; the launcher loads `DOOM.BIN` or `DOOMBOOM.BIN` (`DOOMENG.CFG`).
* A **second module**, `ramtest.flt` (RAM MAP), is independent of the game.

## 2. Repository map
| Path | Role |
|---|---|
| `launcher/modules/games/gui_doom.c` | launcher: loading, video (`render_fb`), input glue, audio glue, exit screen, WAD browser; **CPU yield** (`yield_cfg()`, `game_yield()`, `A/DOOMYIELD.CFG`); **PTP mailbox** (`mbx_*`, [reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md)) |
| `.../doom_menu_glue.h` | **pure logic**: key table, remapping, hold times, pause-menu state machine incl. *Settings*, config files (`DOOMKEYS/SND/PERF/AUTO/SYS.CFG`, and `DOOMRAM.CFG` / `DOOMYIELD.CFG` through the *RAM for DOOM* and *Yield CPU to chdkptp* rows) |
| `.../doom_osk.h` | on-screen keyboard: state machine + row compositor |
| `.../doom_fe_glue.h`, `doom_fe_draw.h`, `doom_select.h`, `doom_wadcheck.h`, `doom_font8x16.h`, `doom_clock.h`, `doom_logview.h` | front-end menu logic / drawing / file selection (shared with the blobs) / WAD checker / font / clock + battery / log viewer |
| `.../doom_audio_glue.h`, `elph135_audio_v4.h` | stream, DMA buffers, volume over Canon's audio API (frozen versioned driver: never edit a released version, add `_v5`) |
| `.../doom_chdk_abi.h` | the ABI (identical copy in `engines/vanilla/src/`; the build scripts compare them) |
| `.../doom_runguard.h` | **pure logic**, PC-tested: bookkeeping of the file handles the engine opens (closed when it returns), the `A/DOOMRAM.CFG` parser, painting / measuring the private engine stack |
| `.../gui_ramtest.c`, `ramtest_core.h` | RAM MAP (UI / pure logic: scan, canaries, baseline + diff, range arming with backup) |
| `launcher/install.sh`, `modules/Makefile.lines` | installs the launcher into a CHDK tree |
| `tools/elph135-bridge/` | PC side of the mailbox: `bridge.py` (HTTP + chdkptp), `bridge.lua` / `mbx.lua` (run inside chdkptp), web page, simulator-based tests |
| `launcher/tests/` | PC tests of all of the above (`run.sh`) |
| `engines/vanilla/src/doomgeneric_chdk.c` | doomgeneric platform hooks (`DG_*`), key mapping, `doom_main`, exit hook, WAD selection |
| `.../chdk_syscalls.c`, `doom_printf.c`, `doom_scanf.c` | newlib backend over `doom_cb_t` (sbrk from the arena, file I/O via callbacks); tiny `printf` / `sscanf` (newlib's hang or are missing here) |
| `.../doom_audio.c` | vanilla sound: software mixer + doomgeneric `sound_module_t`, 16-bit mono PCM on request (`da_fill`) |
| `.../doom_music.c`, `doom_music_tables.h` | MUS sequencer + simplified FM synth using the game's GENMIDI; integer only; **shared by both engines** |
| `.../doom_trap.c` | CPU fault trap, MPU guard page, fault decoder; **shared by both engines** |
| `.../doom_blob.ld` | linker script (load address, word0/word1 header, `_blob_end`) |
| `engines/prboom/prboom/` | PrBoom 2.5.0 sources (patched, see `engines/prboom/PATCHES.md`) |
| `engines/prboom/platform/` | camera layer: `pb_main.c` (`doom_main`, exit hook, autosave), `pb_video.c`, `pb_system.c`, `pb_alloc.c`, `pb_sound.c`, `pb_math.c`, `config.h` |
| `engines/prboom/data/PRBOOM.WAD` | PrBoom's own data file (needed on the card) |
| `engines/*/tests/` | PC tests: the vanilla sound path; the PrBoom engine + platform layer + sound mixer on a PC |

## 3. Memory map (cached addresses on the ELPH 135, fw 1.00c)
| Region | Address | Notes |
|---|---|---|
| raw buffer start | ~`0x02F95130` | `hook_raw_image_addr() & ~0x40000000`; read at run time |
| blob | `0x02FA0000` ... `_blob_end` | vanilla ~0.43 MB, Boom ~0.65 MB of code and data (with `.bss` the Boom blob ends at `0x0307CE88`, 884 KB, as logged in `A/DOOMLAST.TXT`); `doom_blob.ld` and `BLOB_ADDR` in `gui_doom.c` must agree |
| arena | `_blob_end` ... private stack | `cb.arena_size` (default slice 8 MB: **about 7.3 MB = 6.97 MiB for the Boom blob**, computed from the logged layout - slice end minus 64 KB audio memory minus 64 KB private stack, page aligned, minus `blob_end` `0x0307CE88`; the vanilla blob is about 0.2 MB smaller, so its arena is larger, but its figure was **not logged** with the current layout); newlib `_sbrk` / the PrBoom allocator serve from it; with the MPU guard on, the allocator sees the arena minus 4-8 KB |
| private engine stack | `arena_top - 0x10000` ... `arena_top` | 64 KB, cached; the engine runs on it (`call_on_stack`), painted before the run, the deepest point is measured after. `A/DOOMSTK.OFF` = run on the CHDK task's own stack as before |
| audio memory | `raw_top - 0x10000` | 64 KB through the **uncached** alias (`address \| 0x40000000`) for DMA |

`raw_top` = raw buffer start + the RAM slice. The slice is `RAW_SIZE` = 8 MB, or the number in `A/DOOMRAM.CFG` (8..40 MB; up to 23 MB stays inside Canon's CRAW buffer, see [reference/HARDWARE.md](reference/HARDWARE.md)). The Boom allocator uses the whole arena; the vanilla blob keeps its fixed 6 MB zone.
A measured map of the whole RAM: [reference/RAMMAP.md](reference/RAMMAP.md).

## 4. Boot / run / exit
1. `gui_doom_init()` -> `gui_set_mode(GUI_MODE_DOOM)`; `gui_doom_draw()` runs once per CHDK GUI tick (front-end menu, then `run_game()` -> `launch()`).
2. `launch()`: locate the raw buffer, read `A/DOOMRAM.CFG` (`ram_cfg()`), read the chosen `.BIN` to `BLOB_ADDR`, validate words 0/1, set up audio memory, carve the private stack from the top of the arena and paint it, `dmn_init()` (loads every config file), fill `doom_cb_t` (including `sys_trap_off`, `sys_guard_mode`), clean + invalidate the D-cache and invalidate the I-cache, call `doom_main(&cb)` on the private stack.
3. `doom_main` (both engines): zero BSS, check the ABI magic, plan the MPU guard (shrinks the arena), pick the files, install the CPU fault trap, enable the guard, `setjmp`, run the engine. Each tick the blob calls `get_key` (-> `dmn_getkey`, which may enter the modal pause menu or the keyboard), `draw_frame`, `sleep_ms`, `audio_pump`.
4. Leaving: hold-MENU, pause menu *Exit ...*, in-game *Quit Game*, or any `exit()` / `I_Error`. All end in `doom_main` returning normally: `_exit()` -> `doom_exit_hook()` -> `longjmp` ([history/FIX-EXIT-AND-WAD.md](history/FIX-EXIT-AND-WAD.md)); then the audio is shut down and the trap removed.
   **Never make `_exit` spin** - a busy loop in the GUI task panics DryOS.
5. Back in the launcher, **first thing**: clean + invalidate the D-cache, then `close_leaked()` (the engines never close their WADs; see [history/EXIT-CRASH-AND-FILE-HANDLES.md](history/EXIT-CRASH-AND-FILE-HANDLES.md)), measure the stack depth, append the `launcher:` lines to `A/DOOMLAST.TXT`; then `dag_stop()` (releases Canon audio), then the exit screen or the front-end menu with the last engine messages.
   The old crash at this step (with some Boom WADs the camera crashed right after the launcher was left) was a stack overflow of the engine on the CHDK task's 8 KB stack and is fixed by the private stack of step 2 ([LIMITATIONS.md](LIMITATIONS.md), [history/EXIT-CRASH-AND-FILE-HANDLES.md](history/EXIT-CRASH-AND-FILE-HANDLES.md)).

### 4a. CPU yield and the PTP mailbox (launcher only, no ABI change)
The engine runs inside CHDK's `SpyTask` (priority 0x19); Canon's PTP task (`PTPSessionTASK`, 0x1f) only gets the CPU when `SpyTask` sleeps. `cb_draw()` therefore ends with `game_yield()`: `msleep(1)` at most once every `g_yield_ms` milliseconds. `g_yield_ms` comes from `A/DOOMYIELD.CFG` (`yield_cfg()` in `launch()`; **missing = 0 = OFF**) and is changed live by the Settings row through the `DMN_SET_YIELD` macro.
While a game runs, `mbx_init()` creates a 4 KB mailbox at `BLOB_ADDR - 0x1000` (inside the idle raw buffer; written only through the uncached alias) and the key callback becomes `mbx_getkey()`: physical keys first (`dmn_getkey`, unchanged), then the host's commands as ordinary DOOM key events. A host sets `vid_ms` to receive 8-bit frame snapshots. Everything is released by `mbx_exit()` when the engine returns; `A/DOOMMBX.OFF` disables it. Protocol: [reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md); PC side: `tools/elph135-bridge/`.

## 5. Subsystems
### 5.1 Input and the pause menu (`doom_menu_glue.h`)
* Physical keys: bit i of `DMN_KEYS()` = `dmn_phys_name[i]`. Actions `dmn_act[]` = label, config token, kind (`HOLD`, `TAP`, `LAUNCH`), DOOM key codes, default key. 16 actions; `A_VOL` has a hard-coded id (`DMN_ACT_VOL_ID`, checked at compile time); **new actions go after `A_OSK`**.
* `dmn_begin_frame()` turns key state into DOOM events; actions with a **hold time** fire when `DMN_ELAPSED(now, kt0[key]) >= hold`; a short action on a key that also has a long one is deferred to release. While the on-screen keyboard is open it owns the keys (`osk_frame`).
* Menu screens: `S_TOP`, `S_SETTINGS` (-> `S_REMAP`, `S_SOUND`, `S_PERF`), `S_CHEATS`, `S_CONFIRM`, ... **Adding a row:** `dmn_nrows`, `dmn_row_text`, `dmn_activate`, `dmn_adjust`, `dmn_back`, title/footer, and a test in `launcher/tests/menu_test.c`. Row width limit 42 chars.
* The menu is a modal loop *inside* `dmn_getkey`, so the blob is frozen for free. Details: [reference/PAUSE-MENU.md](reference/PAUSE-MENU.md).

### 5.2 The CHDK ALT button

CHDK's keyboard task (`core/kbd_process.c`) intercepts `conf.alt_mode_button`: on press it calls `kbd_key_release_all()` (firmware sees nothing) and on release toggles ALT mode via
`gui_set_alt_mode_state()`; the GUI task applies that later (`gui_activate_alt_mode`, which also unloads modules). The blob blocks the GUI task, so the launcher must leave by itself:
`alt_down()` polls `kbd_is_key_pressed(conf.alt_mode_button)` (physical state, `kbd_new_state`, not cleared by CHDK) from `cb_should_quit()` and from the modal menu loop; `g_alt_seen` latches it so
the pending WAD-browser request is dropped; the exit screen is shown exactly as after Quit Game. `gui_current_alt_state` and `kbd_blocked` are `static` in CHDK's core - a module cannot read them. The options this camera offers
(`CAM_ALT_BUTTON_OPTIONS` in `platform_camera.h`) are `KEY_PLAYBACK` and `KEY_HELP`, hence `alt_phys()`. `dmn_alt_fix()` keeps the key table consistent with it.


### 5.3 The DOOM front-end menu (before the game)

| File | Role |
|---|---|
| `doom_wadcheck.h` | pure C: `wc_scan()` reads a WAD (header, whole directory, TEXTURE1 count, PNG sample, node presence per map), `wc_judge_iwad()` / `wc_judge()` / `wc_judge_deh()` give a verdict (OK / WARN / FATAL + short lines) |
| `doom_select.h` | pure C: `sel_resolve()` = which IWAD / PWADs / DEH files load, from `DOOMWAD.CFG`, `DOOMPWAD.CFG`, `DOOMDEH.CFG`, the default IWAD search and NAME.WAD -> NAME.DEH pairing. **Shared by the launcher and the blob** |
| `doom_fe_glue.h` | pure C: the menu state machine (`fe_key`, `fe_refresh`, `fe_draw` through `FE_UI_*` hooks), tested by `launcher/tests/fe_test.c` with a fake card |
| `doom_fe_draw.h` | camera side: card access, colour drawing in the viewport (`fe_text`, `fe_dim`, skull, brick wall, `DOOMBG.BIN`), the `FE_*` hooks; `launcher/tests/fe_render.c` includes it with stubs to render PNG-able screens on a PC |
| `gui_doom.c` | driver: states (0 menu / 1 game / 2 leaving), key queue, file browser, `run_game()`, the exits |

Flow: `gui_doom_draw()` (GUI task) pops keys queued by `gui_doom_kbd_process()` / `gui_doom_menu_btn()` (keyboard task), runs `fe_key()`, and acts on the request flags: `g_fe_browse_req` -> `libfselect->file_select()`
(result in `on_file_selected()`, then `fe_refresh()`), `g_fe_start_req` -> `run_game()` -> `launch()` with the resolved selection placed in `doom_cb_t` (added in ABI v5: `sel_iwad`, `sel_pwad[]`, `sel_deh[]`; the blob uses it, or resolves
the selection itself if the launcher passes nothing), `g_fe_exit_req` -> `g_leave_req` (the keyboard task calls `gui_game_menu_kbd_process()`). When the blob returns, `run_game()` decides: ALT -> "DOOM Exited." screen;
`g_exit_to == 2` -> Games menu; anything else -> back to the menu with the last engine messages (`remember_lasterr()`). The key-ignore window (`g_fe_ignore_until`) swallows the SET release that started the module.
To change the look, edit `doom_fe_draw.h` and check it with `launcher/tests/fe_render.c` (`python3 -c "from PIL import Image; Image.open('/tmp/fe_ok.ppm').resize((720,540)).save('/tmp/fe_ok.png')"`).
**Background format** (`tools/make_menu_bg.py`): 16-byte header `DBG1`, width, height, stride (u16 LE) + 6 reserved, then `height*stride` bytes of raw viewport (UYVYYY, signed chroma).


### 5.4 DEHACKED (vanilla engine)

`fetch-doomgeneric.sh` switches `FEATURE_DEHACKED` on in the fetched engine (upstream doomgeneric `#undef`s it and omits the files); `build-blob.sh` copies `engines/vanilla/deh/*` (Chocolate Doom 2.3.0's `deh_*.c`, one one-line change in `deh_io.c`:
doomgeneric's `lumpinfo` is an array of structs, not of pointers) next to the engine and compiles them. The engine already calls `DEH_ParseCommandLine()` (the `-deh` option), loads `DEHACKED` lumps of the PWADs and
applies `DEH_String` replacements. `pick_dehs()` (`doomgeneric_chdk.c`) builds the `-deh` list: `A/DOOMDEH.CFG` (`AUTO` / `NONE` keywords), then `NAME.DEH`/`NAME.BEX` next to each PWAD. The launcher's browser flow is shared with
IWAD/PWAD selection through `g_pick_kind` (0/1/2).

### 5.5 WAD selection and the error path

`pick_iwad()` returns a path for the engine's `-iwad`. The engine decides the game type from the **basename** (`d_iwad.c`), so names matter. Paths starting with `A/` are passed through unchanged by
`cb_open` in the launcher; every other path is flattened to `A/<basename>`. Anything that ends in `exit()` is caught by the hook; the last log lines are kept in a ring (`g_last`) and shown on the exit screen.


### 5.6 Sound
Both engines use the same design: the engine-side code (`doom_audio.c` / `pb_sound.c`) mixes 8-bit DMX effects into 16-bit mono PCM **on request** (`da_fill` / `pb_fill`) and runs the shared FM music synth (`doom_music.c`); the **launcher** owns the Canon audio driver, the DMA buffers and the hardware volume,
and calls the producer from inside `audio_pump()`. The engine pumps from its sleep loop and once per frame, so no interrupt context and no locking are involved. Levels: `snd_sfx_scale`, `snd_music_scale` (menu), speaker volume (hardware). Details: [reference/AUDIO.md](reference/AUDIO.md).

### 5.7 Safety net
`doom_trap.c`: CPU fault trap (replaces Canon's undefined / prefetch / data-abort handlers while the game loop runs), fault decoder (PC, ADDR, INSN), optional MPU guard page (ARM946E-S region 7). Switches in *Settings*, passed in the ABI (`sys_trap_off`, `sys_guard_mode`). [reference/MPU-GUARD.md](reference/MPU-GUARD.md).

### 5.8 On-screen keyboard and the display path
`render_fb()` converts each 8-bit game row to the viewport's UYVYYY once, then copies it to the viewport; rows under the keyboard panel are first composed in a scratch row by `osk_compose_row()` (dimmed game + keys + labels) - one write per pixel. [reference/KEYBOARD.md](reference/KEYBOARD.md).

### 5.9 The Boom engine layer
PrBoom's own `i_*` files are replaced by `engines/prboom/platform/*`: `I_FinishUpdate` -> `draw_frame` (+ audio top-up), `I_StartTic` -> `get_key` events, `I_uSleep` -> `sleep_ms` (+ audio pump), `pb_alloc.c` = zone/malloc over the arena, `pb_main.c` = `doom_main`, exit hook, trap, autosave watcher. The engine sources are patched minimally (`engines/prboom/PATCHES.md`):
newlib/ABI workarounds (config reader/writer, `access`, `strlwr`, enum size), the draw-function fallback, next/previous weapon, default gamma and volumes.

## 6. Testing
* `./run-tests.sh` - needs gcc only: launcher (pause menu / settings / keyboard / front-end / RAM MAP / file handles + `DOOMRAM.CFG` + private stack / WAD checker / pictures), the real PrBoom engine + platform layer built for a PC, the PrBoom mixer. `--with-vanilla` adds the vanilla audio path and `sscanf` (fetches doomgeneric).
* **Run the real vanilla engine on a PC:** compile the doomgeneric sources + `doomgeneric_chdk.c` + `engines/vanilla/tests/exit/host_doom.c` with
  `-DNORMALUNIX -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -Wl,--wrap=exit -Wl,--defsym=__bss_end=__bss_start`, omit doomgeneric's platform files and `chdk_syscalls.c` / `doom_printf.c` / `doom_audio.c` / `doom_music.c`.
  Put a WAD in `A/`. `host_doom.c` uses a bump allocator the size of the camera's arena and a scripted key sequence, so you can reproduce `Z_Malloc` / `I_Error` / quit behaviour.
* On the camera, keep `A/DOOMERR.TXT`, `DOOMLAST.TXT`, `DOOMAUD.TXT` for reports ([TROUBLESHOOTING.md](TROUBLESHOOTING.md)). The launcher logs `DOOM BLOB ENTERED` / `BOOM ENGINE ... ENTERED` before touching the WAD; if you never see it, the jump failed.

## 7. Platform traps (all learned the hard way)

* No 64-bit math, `float`, libm, `malloc` or unaligned access in the launcher module; CHDK `sprintf` has no bounds check (keep lines < 200 chars).
* Never write black to clear an OSD layer - use the transparent colour. Do not call the CHDK file browser from inside a blob callback; do it from `gui_doom_draw()`.
* D-cache must be cleaned and I-cache invalidated after writing the blob; DMA memory must be accessed through the uncached alias.
* Keys that double as CHDK's ALT button can be intercepted below your handler.
* The raw buffer is only valid while a *photo* is being viewed.
* **All files of the camera share one table of 84 slots.** Whatever the engine opens through `cb_open` must be closed when it returns, or after enough games Canon cannot open photos or modules and the power button stops working. The launcher tracks the handles and closes the leftovers.
* **CHDK's `dcache_clean_all()` only cleans.** Use clean + invalidate (`dcache_flush_all()`) when memory changes owner.
* **A CHDK module can only call exported symbols.** `core_get_free_memory()` is not one (`elf2flt unknown symbol` at `make`). Check a build without a toolchain: compile to an object, `nm -u`, compare with `modules/exportlist.inc`.
* **Never run the engine on a stack of unknown size.** CHDK's task has 8 KB, Canon's `CtrlSrv` 7 KB, and PrBoom with a Boom WAD was measured at **9312 bytes** - an overflow into a neighbouring Canon task, which crashed the camera after the game. The launcher runs the engine on a private 64 KB stack and logs the deepest use.
* Touching `doom_chdk_abi.h`: rebuild **all three** (`doom.flt`, `DOOM.BIN`, `DOOMBOOM.BIN`), bump the magic.

* **Replaced libc pieces must really work.** The blob supplies its own `printf` family (`doom_printf.c`), `sscanf` (`doom_scanf.c`), `malloc` and syscalls. A stub that "returns 0" silently disables anything that parses text:
  the old `sscanf` stub made DEHACKED patches load and do nothing, and the PC harness (glibc) could not show it. When you test engine behaviour on a PC, link the blob's own replacements (see `tests/exit/`: glibc routes
  `sscanf` through the symbol `__isoc99_sscanf`, so define that name) and keep `engines/vanilla/tests/scanf_test.c` green.

* **Enums are 1 byte on arm-none-eabi** (`-fshort-enums` is the default): PrBoom writes ints through `(int*)&enum_var` in its config table; the Boom build uses `-fno-short-enums` plus a compile-time check (`pb_check_enum_is_int` in `m_misc.c`).
* **No FPU**: the `softfp` multilibs of the toolchain contain FPU instructions (libm `sqrt`); `engines/prboom/platform/pb_math.c` provides the two libm functions PrBoom uses and the build prints any FPU instruction left in the image.
* **`fprintf` in the blob prints to the log, not to a file** (`doom_printf.c` ignores the `FILE*`): anything that must reach the card is formatted with `vsnprintf` and written with `fwrite` (`pb_cfg_printf` in `m_misc.c`).
* **newlib's `fscanf`, `access`, `stat` are not usable** in the blob: the Boom port parses its config by hand (`pb_cfg_scan`) and provides `access()` / `_stat()` over the launcher's file callbacks.
* **The viewport is the buffer the display is scanning**: write every pixel once per frame (the keyboard is composited into the converted row, never drawn over a finished picture - that flickered).

## 8. Release recipe
1. Build with xPack 11.3.1: `launcher/install.sh` + `make` (`doom.flt`, `ramtest.flt`), `engines/vanilla/build-blob.sh`, `engines/prboom/build-blob-prboom.sh`; run `./run-tests.sh`.
2. Publish the three binaries as a **GitHub Release** asset (not in the git tree) with SHA-256 sums and the CHDK / doomgeneric / toolchain versions; list what was verified on hardware (copy the table from [LIMITATIONS.md](LIMITATIONS.md)).
3. Update [../CHANGELOG.md](../CHANGELOG.md) and go through [PUBLISHING-CHECKLIST.md](PUBLISHING-CHECKLIST.md).
