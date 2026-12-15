# DOOM.BIN - the vanilla engine (doomgeneric) for the ELPH 135

The original engine of this port: [doomgeneric](https://github.com/ozkl/doomgeneric) (Chocolate Doom's game code, platform independent) compiled into a flat blob that the launcher loads into the idle raw buffer and runs from the **cached** RAM alias.
It never touches the camera directly - everything goes through the callback table `src/doom_chdk_abi.h`.

## Build
```bash
engines/vanilla/fetch-doomgeneric.sh                  # once: clones doomgeneric at a pinned commit into build/ (network); the sources are not stored in this repository
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/vanilla/build-blob.sh      # -> engines/vanilla/DOOM.BIN  (+ build/obj/doom_blob.elf / .map for addr2line)
```
Install and run: [../../docs/INSTALL.md](../../docs/INSTALL.md), [../../docs/PLAYING.md](../../docs/PLAYING.md). The script refuses to build when `src/doom_chdk_abi.h` differs from the launcher's copy.

## Files
| File | What |
|---|---|
| `src/doomgeneric_chdk.c` | the doomgeneric platform hooks (`DG_*`), key mapping, `doom_main` (ABI check, MPU guard plan, WAD selection, trap, run loop), exit hook, autosave watcher (hidden slots 6 / 7, load request; the Boom engine uses 8 / 9, see `engines/prboom/README.md`), FPS/TPS counters |
| `src/chdk_syscalls.c` | newlib backend over the callback table: `_sbrk` from the arena, `_open/_read/_write/_close/_lseek/_fstat`, `_exit` |
| `src/doom_printf.c`, `src/doom_scanf.c` | small `printf` family and `sscanf` (newlib's would hang or are not usable here); `fprintf` prints to the on-screen log |
| `src/doom_audio.c` | sound effects mixer + doomgeneric sound module |
| `src/doom_music.c`, `doom_music_tables.h`, `gen_music_tables.py` | MUS sequencer and FM synth (shared with the Boom engine) |
| `src/doom_trap.c` | CPU fault trap + MPU guard page + fault decoder (shared with the Boom engine) |
| `src/doom_blob.ld` | linker script: load address `0x02FA0000`, header words, `_blob_end` |
| `src/w_merge.c`, `src/stub/` | doomgeneric additions the build needs (sprite/flat merging for PWADs, a tiny SDL_mixer header stub) |
| `deh/` | **Chocolate Doom 2.3.0's DEHACKED implementation** (GPL-2.0-or-later, one line changed, see `deh/README.md`); `fetch-doomgeneric.sh` switches it on in doomgeneric |
| `tests/` | PC tests (`run.sh`: sound path + `sscanf`; `exit/`: the real engine on a PC with a scripted key sequence, to reproduce `Z_Malloc` / `I_Error` / quit paths) |

## Differences to the Boom engine
Frame skip (`perf_maxms` window), *Detail: LOW* (half horizontal resolution), Chocolate Doom's DEHACKED (vanilla behaviour), 6 MB zone. It is the fastest engine on this CPU and the one to use for plain DOOM / DOOM II / TNT / Plutonia and vanilla PWADs.
Background: [../../docs/reference/AUDIO-DRIVER-VERSIONING.md](../../docs/reference/AUDIO-DRIVER-VERSIONING.md) (audio driver versioning), [../../docs/reference/AUDIO.md](../../docs/reference/AUDIO.md), history in [../../docs/history/](../../docs/history/).
