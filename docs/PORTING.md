# Porting to another camera model

Vietnamese: [vi/HUONG-DAN-PORT.md](vi/HUONG-DAN-PORT.md). How the original SD1000 -> ELPH 135 port was done (a narrative of the technique): [PORTING-TECHNIQUE.md](PORTING-TECHNIQUE.md). How the pieces fit: [ARCHITECTURE.md](ARCHITECTURE.md).

**Honest scope.** Everything here was written for, and measured on, **one camera: IXUS 145 / ELPH 135, firmware 1.00c (DIGIC 4+, ARM946E-S)**. The engines (doomgeneric, PrBoom), the mixer, the music synth and the menus are camera independent.
What is *not* are about ten constants and one driver, listed below. A camera of the same CPU family (ARM946E-S, ARMv5TE: DIGIC III / 4 / 4+) is a realistic target; other DIGIC generations have a different CPU/cache/MPU set-up and are a new port, not a tweak.

## 0. Prerequisites
* A **CHDK port for the target** that you can build and boot (`platform/<camera>/sub/<fw>/`), with working `kbd_*`, `vid_get_viewport_*`, `hook_raw_image_addr()` and a sane `MAXRAMADDR` in its `makefile.inc`.
* The **firmware dump** (`PRIMARY.BIN`, CHDK can write it) loaded in Ghidra / IDA at `ROMBASEADDR` - you will look up four things in it (sections 2.D, 2.E, 2.F).
* The same xPack toolchain; `launcher/tests/` and `run-tests.sh` must pass before you change anything (they are your safety net).

## 1. Order of work (do not skip ahead - each step is testable on its own)
1. **Silent, no safety net:** build the launcher + the vanilla blob with `audio_present = 0` and *Settings -> CPU fault trap: OFF*. Goal: the menu appears, a level runs, keys work. Needs sections 2.A-2.C only.
2. **CPU fault trap** (2.E): so that every later experiment ends in an error screen instead of a camera crash.
3. **Memory map** (2.A): use **RAM MAP** (`ramtest.flt`) to confirm the raw buffer is really idle in Playback and how large it is.
4. **Audio** (2.D), the hardest part. Sound is optional: the game is complete without it.
5. **MPU guard** (2.F) and the PrBoom engine (it needs only what the vanilla blob needs, plus ~0.7 MB more RAM).

## 2. What to change
Paths are relative to the repository root. `grep -rn "ELPH135\|elph135\|0x02FA0000"` finds most of them.

### 2.A Memory (launcher + linker script) - must agree with each other
| File | Symbol | Meaning | How to get the value |
|---|---|---|---|
| `launcher/modules/games/gui_doom.c` | `RAW_UNCACHED_BIT` (`0x40000000`) | address bit that selects the uncached alias of the RAM (SD1000/DIGIC III: `0x10000000`) | firmware MPU set-up: the region whose base is `0x40000000` and size = RAM size is the alias (see [reference/HARDWARE.md](reference/HARDWARE.md)); CHDK's `camera_info`/`RAW_UNCACHED...` in the platform |
| same | `BLOB_ADDR` (`0x02FA0000`) | where the blob is linked and loaded, cached alias, a little *above* the start of the raw buffer | `hook_raw_image_addr() & ~RAW_UNCACHED_BIT` (here `0x02F95130`) + a margin; the buffer must be idle in Playback |
| same | `MBX_ADDR` (= `BLOB_ADDR - 0x1000`) | the optional PTP mailbox ([reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md)); follows `BLOB_ADDR` automatically, it only needs the 4 KB below the blob to be unused and the raw buffer to start below it (`mbx_init()` checks) | with `A/DOOMMBX.OFF` you can ignore it on a first port |
| same | `RAW_SIZE` (`0x800000`) | bytes you may use from the buffer (blob + arena + audio) | measure with RAM MAP; never more than the buffer holds |
| `engines/vanilla/src/doom_blob.ld` | `. = 0x02FA0000;` | link address - **must equal `BLOB_ADDR`** | same |
| `launcher/modules/games/ramtest_core.h` / `gui_ramtest.c` | `RT_TOP` (`0x08000000`), `RT_RD`/`RT_WR` (`| 0x40000000`), `protect_setup()` (first 16 MB) | size of the RAM window the tool may touch, alias bit, the area it never writes | `MAXRAMADDR + 1` from the platform `makefile.inc`; Canon's own data lives low - keep the protected area |
| `engines/vanilla/src/doom_trap.c` | `DABT_RAM_LIMIT` | PC values above this are not decoded | same RAM size |

### 2.B CPU and caches
| File | Symbol | What |
|---|---|---|
| `launcher/modules/games/gui_doom.c` | `icache_invalidate_all()` (`target("arm")`, CP15 `c7,c5,0`) | invalidates the instruction cache after the blob is copied; correct for ARM946E-S. `dcache_clean_all()` comes from CHDK. Other CPUs: different cache maintenance |
| `engines/*/build-*.sh` | `-march=armv5te -mtune=arm946e-s`, no FPU | the CPU has **no FPU**: never link the `softfp` libm (`engines/prboom/platform/pb_math.c` supplies `sqrt`/`atan2`; the PrBoom script lists any FPU instruction left in the image) |

### 2.C Display, keys, battery
| File | Symbol | What |
|---|---|---|
| `gui_doom.c` | `#if COLOR_FMT == COLOR_FMT_UYVYYY` (conversion, `conv_row_*`, `render_fb`) | the viewport pixel format. This camera: UYVYYY (4 px = 6 bytes), 360x240 logical, 720x240 real. **Another format (YUYV, 16-bit...) needs its own `conv_row` and `fe_px`** (`doom_fe_draw.h`) |
| `doom_fe_draw.h`, `doom_osk.h`, `doom_clock.h`, `doom_menu_glue.h` | fixed 720x240 coordinates (`fe_item_y`, `OSK_HU`, panel sizes) | all menus are laid out for a 720x240 viewport. A different size needs these constants scaled |
| `gui_doom.c` | physical key table (`dmn_phys_name[]`, the `kbd_is_key_pressed(KEY_...)` read in `DMN_KEYS()`), `alt_phys()` | which CHDK keys exist (UP DOWN LEFT RIGHT SET MENU HALF FULL ZIN ZOUT PLAYBACK HELP VIDEO here). Remove keys the camera lacks, add others; `CAM_ALT_BUTTON_OPTIONS` of the platform decides which key CHDK uses as ALT |
| `doom_menu_glue.h` | `dmn_act[].def` | default key per action |
| `doom_clock.h` | `get_batt_perc()`, `get_localtime()` | CHDK API: portable |

### 2.D Audio driver - the firmware-specific part
`launcher/modules/games/elph135_audio_v4.h` calls **Canon's own audio-playback functions at fixed ROM addresses** (fw 100c): the same call sequence Canon's play routine uses
(`acquire -> set_format -> set_volume -> queue buffers -> start -> (callbacks) -> mark_stop -> stop -> release`), RAM context addresses (`EA_CTX`, `EA_ASIFCTX`), the DMA channel block (`EA_DMA5`) and a format table (`EA_FMT_TAB`).
Every function has a *signature check* (`EA_SIGS`: the first instruction words): the driver **refuses to run** on a firmware that does not match - a port cannot call garbage.
To port: copy the header as `<camera>_audio_v1.h` (never edit a released version, see its comments), find in the new firmware (strings `AudioIC`, `SoundDevice`, `ASIF`) Canon's *play a WAV/beep* routine and follow it instruction for instruction, replace the addresses and signatures,
test with a stand-alone beep first (the launcher logs everything to `A/DOOMAUD.TXT`). **If you skip this step: `audio_present = 0` and the whole game, both engines, runs silently.** `launcher/tools/check_elph135_audio.sh` shows how the version checks are done.
The sample path (24 kHz mono s16, `audio_rate`) is in `gui_doom.c` / `doom_audio_glue.h`; check the codec supports your rate (the driver reads the format table).

### 2.E CPU fault trap (`engines/vanilla/src/doom_trap.c`, shared by both blobs)
| Symbol | Meaning | How to get it |
|---|---|---|
| `CANON_UNDEF_H`, `CANON_PREF_H`, `CANON_DABT_H` | addresses of Canon's undefined / prefetch / data-abort handlers | the vector table: in this firmware 8 x `ldr pc,[pc,#0x14]` plus 6 handler pointers, copied from ROM (`0xFF82043C`) to RAM address 0. The pointers sit at RAM `0x20` (undef), `0x28` (prefetch), `0x2C` (data abort); find the table by its `VEC_INSN` words at the start of the boot code |
| `VEC_INSN` (`0xE59FF014`) | the expected instruction in each vector | read the vectors on your camera |
The trap installs **only if the vector table has exactly the layout it expects** (it logs `not installed (unknown vector layout)` otherwise), so a wrong constant is safe: you simply have no trap. Tell it apart with the `A/DOOMTRAP.TEST` self-test.

### 2.F MPU guard page (`doom_trap.c`, `mpu_guard_enable()`)
Needs an ARM946E-S MPU set up like this camera's: region 2 = RAM `0x35` (`0x00000000`, 128 MB), region 7 never used by Canon, 4 KB minimum region (`GUARD_REG = 0x17`), extended access-permission registers at `c5,c0,2/3`.
It checks all of that at run time and refuses otherwise (`MPU guard: not enabled (...)`). Verify on your firmware by scanning for `MCR p15,0,Rd,c6,cN,0` as in [reference/MPU-GUARD.md](reference/MPU-GUARD.md); adapt `rd_reg2() != 0x35u` and the `0x08000000` limit.
Optional: the engines run fine without it.

### 2.G Performance defaults and texts
`doom_menu_glue.h` (`dmn_init`): performance defaults "measured best on the ELPH 135" (low detail, FAST 2x, full music); `gui_doom.c`/headers: the strings `ELPH135`/`DOOM LAUNCHER (elph135)`. Cosmetic.

## 3. What you do NOT change
Both engines and their camera layers' logic (`engines/*/platform`, `engines/vanilla/src/doomgeneric_chdk.c`), the ABI (`doom_chdk_abi.h`), the mixer (`doom_audio.c`, `pb_sound.c`), the music synth (`doom_music.c`), the menus' logic (`doom_menu_glue.h`), the keyboard (`doom_osk.h`), the file checks, `tools/`.
All of them are exercised by `./run-tests.sh` on a PC; run it after each change.

## 4. Verification checklist for a new camera
1. `./run-tests.sh` passes. `launcher/install.sh` + `make` give `doom.flt` without `elf2flt unknown symbol` (if you see one: [TROUBLESHOOTING.md](TROUBLESHOOTING.md)).
2. *Playback of a photo -> Games -> DOOM*: menu, clock, battery visible; colours right.
3. RAM MAP: the scan runs; blocks at `BLOB_ADDR..+RAW_SIZE` are DATA/FILL, **not** something Canon rewrites while you stay in Playback (arm canaries there, wait a minute: they stay INTACT).
4. A level starts, keys work, `FPS counter` plausible, leaving works (MENU hold, pause menu exit), the camera returns to normal.
5. `A/DOOMTRAP.TEST` ends in the launcher with `DOOM crashed: undefined instruction`; with the trap OFF it crashes the camera (proof the trap does something).
6. Audio: `A/DOOMAUD.TXT` clean, a test sound in *Sound settings*, no camera freeze when leaving (audio released on every exit path).
7. Keep firmware identity checks: refuse to run when the firmware version is not the one you measured.

## 5. When you finish a port
Please open an issue or a pull request with: camera, firmware, the constants above, what works (use the checklist), and your `RAMMAP.TXT`. Keep a new camera's audio driver in its own header (`<camera>_audio_v1.h`) instead of editing the ELPH 135 one.
