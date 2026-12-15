# DOOMBOOM.BIN - the Boom / MBF engine (PrBoom 2.5.0) for the ELPH 135

A second engine blob next to the vanilla `DOOM.BIN`: **same launcher, same menus, same safety net, same saves**. It plays Boom 2.02 and MBF levels (generalized linedefs, deep water, translucency, friction, wind, ...) that the vanilla engine cannot, and loads DOOM II in about a second.
Sources: `prboom/` (PrBoom 2.5.0, GPL-2.0, **patched** - see [PATCHES.md](PATCHES.md)) and `platform/` (the camera layer, ours).

## Build and install
```bash
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/prboom/build-blob-prboom.sh     # -> engines/prboom/DOOMBOOM.BIN
```
Needs bash and the xPack toolchain (same as the vanilla blob; it also copies the shared files `doom_chdk_abi.h`, `chdk_syscalls.c`, `doom_printf.c`, `doom_scanf.c`, `doom_trap.c`, `doom_music.*` from `engines/vanilla/src/`).
After linking it **lists every FPU instruction left in the image** - there must be none (the CPU has no FPU). Then copy to the card root: `DOOMBOOM.BIN` and **`data/PRBOOM.WAD`** (the engine's own data: fonts, HUD graphics, gamma tables; it refuses to start without it).
In the DOOM menu highlight **START GAME** and press **VIDEO**: `START GAME [BOOM]` (stored in `A/DOOMENG.CFG`). Full instructions: [../../docs/INSTALL.md](../../docs/INSTALL.md), playing: [../../docs/PLAYING.md](../../docs/PLAYING.md).

## What it does
* 8-bit 320x200 video through the launcher (FULL / FAST 2x display), keys and the on-screen keyboard (the launcher's key codes are translated to PrBoom's bindings; **next / previous weapon** are provided by a small patch).
* IWAD + PWAD + DEH/BEX loading (PrBoom's own parser), savegames per WAD set (`d<tag>svN.dsg`), **timed autosave** and **level-start save** like the vanilla engine, but in different hidden slots (table below), FPS counter (TPS / MAX; SKIP stays 0).
* **Sound effects and music** (`platform/pb_sound.c`: the same 8-bit DMX mixer design and the same MUS FM synth `doom_music.c` as the vanilla blob; 24 kHz mono; the launcher's volume / level menu applies). Not applied: stereo panning, pitch changes; MIDI music lumps stay silent.
* The shared **CPU fault trap** and optional **MPU guard page** (*Settings*), `A/DOOMLAST.TXT` breadcrumbs (with `peak=`: the highest memory use), `A/DOOMERR.TXT`, the info screen.
* PrBoom's settings are kept in `prboom.cfg` (card root; written when you leave normally). Defaults changed for the camera: gamma 0 (original brightness), sound and music volume 15 (the launcher's levels scale the overall loudness).

## Autosave slots (hidden from the Load / Save screens)
| Engine | Load / Save screens show | Level-start save | Timed autosave | How it is written / loaded |
|---|---|---:|---:|---|
| Vanilla (`DOOM.BIN`) | slots 0..5 | **6** | **7** | `G_SaveGame()` (slots must fit DOOM's 3-bit ticcmd field, so 0..7); loaded by file name |
| Boom (`DOOMBOOM.BIN`) | slots 0..7 | **8** | **9** | `G_SaveGameHidden()` / `G_LoadGameHidden()` (`g_game.c`; `G_SaveGame` / `G_LoadGame` would wrap 8 -> 0, 9 -> 1) |
The pause-menu row **Load autosave** hides the difference: it asks the running engine (`doom_cb_t.load_request`) and shows what the engine reads back (`autosave_desc`). Source: `SLOT_LEVEL` / `SLOT_TIMED` in `platform/pb_main.c` and in `engines/vanilla/src/doomgeneric_chdk.c`; `./run-tests.sh` checks the numbers.

## Differences to the vanilla engine
* No *Detail: LOW* (PrBoom 2.5.0 has no low-detail mode) and no frame skip: if the CPU cannot keep up the game slows down - measure with the FPS counter.
* The first start of a level builds the translucency table `tranmap.dat` (64 KB): a few seconds once, then cached.
* Memory is tight (about 7.3 MB arena = 6.97 MiB with the default 8 MB slice, see [../../docs/ARCHITECTURE.md](../../docs/ARCHITECTURE.md); a big level can stop with an allocation error; watch `peak=` / `free=` in `DOOMLAST.TXT`). On a slow card the engine re-reads lumps whenever it purges its cache.
* Not provided: network play, mouse/joystick, high resolutions, OpenGL, ENDOOM screen, MBF21 / ZDoom extensions.

## Tests (PC, no camera)
`./run-tests.sh` (repository root) builds this engine **with the real platform layer** against a fake launcher (`tests/host_pb.c`, ASan) and runs the mixer test (`tests/pb_sound_test.c`) and the allocator test (`tests/alloc_test.c`).
`experiments/phase0/` holds the first feasibility experiments (kept for the record; results in [../../docs/history/PRBOOM-PHASE0-RESULTS.md](../../docs/history/PRBOOM-PHASE0-RESULTS.md)).

## Layout
`prboom/` engine sources (patched) · `platform/` camera layer (`pb_main.c`, `pb_video.c`, `pb_system.c`, `pb_alloc.c`, `pb_sound.c`, `pb_math.c`, `config.h`) · `data/PRBOOM.WAD` · `build-blob-prboom.sh` · `tests/` · `PATCHES.md` (every change to PrBoom's own files, and why).
