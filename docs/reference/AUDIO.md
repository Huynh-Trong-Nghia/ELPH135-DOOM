# DOOM sound effects and music on the ELPH 135 (fw 100c)

> **Maintenance note (documentation audit, 2026-12):** this page was brought in line with the code. What changed since it was first written: the ABI is now **v11** (`DOOM_ABI_MAGIC = 0xD00D000B`; the audio block itself dates from ABI v2), the launcher uses the frozen driver **`elph135_audio_v4.h`**, and the **Boom engine has its own mixer with the same design** (`engines/prboom/platform/pb_sound.c`, 32 channels, same music synth). The design notes of the first versions are kept at the end under *History*. Paths: `launcher/` = `launcher/modules/games/`, `vanilla/` = `engines/vanilla/src/`.

Replaces `docs/history/AUDIO-WIP.md` (the SD1000 research). Sound effects **and background music**.

## Architecture
- **Engine side** (it knows nothing about the camera):
  - vanilla blob: `vanilla/doom_audio.c` - software mixer (**8 channels**, linear interpolation, mono s16, 24000 Hz) + doomgeneric's `sound_module_t`;
  - Boom blob: `engines/prboom/platform/pb_sound.c` - the same 8-bit DMX mixer design with **32 channels**, 24000 Hz mono;
  - both: the same music synth `vanilla/doom_music.c` (tables from `vanilla/gen_music_tables.py`).
- **Launcher** (`launcher/gui_doom.c` + `launcher/doom_audio_glue.h` + `launcher/elph135_audio_v4.h`): owns Canon's audio API, the DMA memory (64 KB block at the top of the raw buffer, uncached alias; 4 buffers x 2048 frames x 2 bytes = 16 KB used), the hardware volume and the failure policy.
- **ABI:** the audio block lives at the end of `doom_cb_t` (introduced with ABI v2; user levels and `snd_blip` with v4; current ABI v11, `0xD00D000B`). **Rebuild `doom.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` together** whenever `doom_chdk_abi.h` changes.
- **Driver versioning:** `doom_audio_glue.h` is pinned to `elph135_audio_v4.h` with an `#error`; the policy for newer drivers (`_v5.h`, ...) is in [AUDIO-DRIVER-VERSIONING.md](AUDIO-DRIVER-VERSIONING.md). Before building run `launcher/tools/check_elph135_audio.sh <chdk>/modules --int64`.

## Music (`vanilla/doom_music.c`)
- MUS sequencer + a small FM synth with **9 voices** (`NVOICES`) driven by the WAD's own `GENMIDI` OPL patches, mixed into the same stream. The Performance setting *Music: LIGHT* uses 5 voices (`perf_music_light`, ABI v8). The synth runs at half the output rate (`DM_DECIM 2`).
- **Approximation, not an OPL2 emulator**: no tremolo/vibrato/key-scaling/pitch-bend, so it sounds like DOOM's AdLib music but not identical. Pause cuts held notes. Tables are tuned for 24000 Hz (rescaled for other rates).
- MIDI music lumps of some PWADs stay silent (only MUS is played).
- Music keeps the stream (and the speaker amp) on for as long as it plays - more battery than effects only.
- Cost: measured on a PC (scenario S17); on the camera `A/DOOMAUD.TXT` has `cpu[...]` lines every 20 s (refills, mixer+music ms vs wall ms). If the game slows down, use *Music: LIGHT* or lower `NVOICES`.

## Volume
- **Hardware level 0..5, default 5 (max)** (`DAG_VOL_DEFAULT`). The key assigned to the *Volume 5..0* action - **VIDEO** by default, changeable in Remap keys - cycles 5>4>3>2>1>0>5, shows `VOL n/5` for 1.5 s, plays a pistol blip (`snd_blip`) and saves the level in `A/DOOMVOL.CFG`. Level 0 = the amp is never woken.
- **User levels** (*pause menu -> Settings -> Sound settings*): effects and music, 0..10 each, **default 10 / 10 = 100 %** (scale 256), saved in `A/DOOMSND.CFG` (ABI v4: `snd_sfx_scale`, `snd_music_scale`).
- **The engine's own sliders** (DOOM's Options > Sound Volume / Music Volume) still work. Boom: `prboom.cfg` defaults are 15 / 15 (set by this port). Vanilla: the defaults come from doomgeneric's configuration, which is fetched at build time and is **not in this tree - not verified here** (the first version of this page said "effects start at 15, music at 8").

## Behaviour
- The stream starts at the first sound (the first sound may stall a moment: codec power-up) and stops after 4 s of silence (`DA_IDLE_STOP_MS` 4000, 0 = never) to save battery / avoid amp hiss.
- Underrun (level load) -> automatic restart. Stall / acquire failure -> that sound is dropped; 3 failures in a row (`DAG_MAX_FAILS`) -> silent for the session; a stream that ran 10 s without trouble clears the count (`DAG_STABLE_MS`). Audio can never hang the game and is released on every exit path including `I_Error`.
- Log: `A/DOOMAUD.TXT` (fresh each run, capped at 48 KB = `LOGCAP` 49152, written only at start/stop/error and in the 20 s `cpu[...]` lines). **Send it back when reporting a sound problem.**

## Tuning (`launcher/doom_audio_glue.h`)
- `DAG_RATE` **24000** Hz. 48000 is also valid. **Do not use 12000: it plays at double speed** (firmware behaviour, cause unknown; B2 in [../history/BUGS-AND-FIXES.md](../history/BUGS-AND-FIXES.md); see [../LIMITATIONS.md](../LIMITATIONS.md)).
- `DAG_BUF_FRAMES` 2048 (85 ms per buffer, ~250 ms sound latency; `DAG_NBUF` 4). The PC test showed no underruns up to 150 ms per game frame, and constant restarts at 200 ms. If the game runs below ~6 fps, lowering it to 1024 only helps when frames are fast.

## Build / test
```
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/vanilla/build-blob.sh          # DOOM.BIN, compiled with -DFEATURE_SOUND -I src/stub
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/prboom/build-blob-prboom.sh    # DOOMBOOM.BIN
./run-tests.sh                      # Boom mixer test (engines/prboom/tests/pb_sound_test.c) and the launcher tests
./run-tests.sh --with-vanilla       # + the vanilla sound path: engines/vanilla/tests/host_test.c, 19 scenarios, fake firmware (needs network once to fetch doomgeneric)
```
Launcher side: `launcher/install.sh <trunk>` copies `launcher/modules/games/*` (including `doom_audio_glue.h`, `elph135_audio_v4.h`, `doom_chdk_abi.h`) into the CHDK trunk and patches `modules/Makefile`; build `doom.flt`. See [../INSTALL.md](../INSTALL.md).

## Verification status
Taken from [../LIMITATIONS.md](../LIMITATIONS.md) (the single place where the status is kept):
- Vanilla sound effects and music: **CAM** (correct tune).
- Boom sound effects and music: **CAM** (plays well). Not applied on the Boom engine: stereo panning, pitch changes; MIDI lumps stay silent.
- First-sound delay, real frame time with 9 voices and battery cost: **not benchmarked** (see the `cpu[...]` lines in `A/DOOMAUD.TXT`).
- PC: 19 scenarios (S1-S19) for the vanilla path, the Boom mixer test.

## History (kept for the record; the numbers above are the current ones)
- **First version (ABI v2, `0xD00D0002`):** driver `elph135_audio.h`, effects only, 8 channels; a "NOT verified on hardware yet" list (whether sound is audible at all, real frame time, first-sound delay, whether the OSD text clears). Nothing was ARM-compiled in that session (no toolchain); sources were syntax-checked with host gcc and the logic run on a PC. Later camera sessions answered these: sound is audible and the tune is right.
- **v3**: fixed a false "STALL" that killed audio after ~15 s; the music synth runs at half rate (`DM_DECIM`, 3x cheaper on PC) with 32-bit math and silent-modulator skipping; **ABI v3 adds `audio_log`**. `A/DOOMAUD.TXT` got the `cpu[...]` lines every 20 s (healthy = well under 50 %; if high, lower `NVOICES` or set `-DDM_DECIM=3`).
- **Root cause of the dropout (from a real camera log):** `ea_pump()` sampled the clock, refilled (slow once music was on), and Canon's buffer-complete callback stamped a LATER time meanwhile; `now - last_cb` wrapped to ~4.29e9 ms -> bogus STALL, 3 in a row = audio disabled for the session. Fixed with `ea_since()` (clamped) and a fresh clock. Regression test: host_test scenario 18. The same bug existed in AudioTestElph135's header.
- **v4 driver**: the frozen, versioned file `elph135_audio_v4.h`, identical to the one in AudioTestElph135 (it never gets overwritten by other projects; a newer driver becomes `_v5.h`, see [AUDIO-DRIVER-VERSIONING.md](AUDIO-DRIVER-VERSIONING.md), formerly `docs/COMPAT.md`). Adds the firmware format table reader and the effective-rate report. All known bugs, causes and fixes: [../history/BUGS-AND-FIXES.md](../history/BUGS-AND-FIXES.md) (patches in [../history/vanilla/patches/](../history/vanilla/patches/)).
- **ABI v4** added the user sound levels and `snd_blip`; the menu is described in [PAUSE-MENU.md](PAUSE-MENU.md) (this was `MENU.md` once).
- **Boom engine sound** (`pb_sound.c`) was added later with the same design; it was PC-tested first and is now **CAM**.
