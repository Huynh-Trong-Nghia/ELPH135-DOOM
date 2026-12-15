# Credits

**Copyright (C) 2026 Huỳnh Trọng Nghĩa and contributors.** The original code of this repository was written with the assistance of Claude (Anthropic), see below. Licensed under **GPL-2.0-only** ([LICENSE](LICENSE)); every third-party component keeps its own copyright notice and licence, listed here.

This port stands on a lot of other people's work. Keep this chain of credit intact if you fork or port further.

## People and projects

| Who | What | License |
|---|---|---|
| **id Software** (John Carmack, John Romero, Dave Taylor, Tom Hall, Adrian Carmack, Kevin Cloud, Bobby Prince, Sandy Petersen and the rest of the team) | DOOM (1993) and the source release (1997, GPL-2.0 since 1999) the engine descends from. The **game data (WAD files) is not open source** and is not part of this repository. | source: GPL-2.0 · data: proprietary |
| **ozkl** - [doomgeneric](https://github.com/ozkl/doomgeneric) | The portable engine layer this port is built on (fetched at commit `dcb7a8dbc7a16ce3dda29382ac9aae9d77d21284`, not copied into this repo). | GPL-2.0 |
| **Simon Howard and the Chocolate Doom contributors** | `engines/vanilla/deh/` is Chocolate Doom 2.3.0's DEHACKED implementation (plus the engine lineage doomgeneric inherits). | GPL-2.0-or-later |
| **CHDK project** - Canon Hack Development Kit | The firmware add-on that makes any of this possible (module system, file browser, camera APIs). This repository contains only a patch overlay for a CHDK tree. | GPL-2.0 |
| **reyalp and the CHDK community** - [chdkptp](https://app.assembla.com/spaces/chdkptp/wiki) | The PC tool the PTP mailbox bridge drives (`tools/elph135-bridge/` calls it as an external program). **Not included in this repository** and not modified; tested with **r1528**. | GPL-2.0 (as shown by the project's `COPYING`; check the copy you download) |
| **Dane Bentley** - original SD1000 / IXUS 70 DOOM port ([github.com/DaneBentley/sd1000-doom](https://github.com/DaneBentley/sd1000-doom), GPL-2.0; see `docs/PORTING-TECHNIQUE.md`) | The raw-buffer-blob technique, the launcher/blob callback ABI, `doomgeneric_chdk.c`, `chdk_syscalls.c`, `doom_printf.c` that this port started from. | GPL-2.0 |
| **PrBoom team** (Colin Phipps, Florian Schulze, Andrey Budko, Neil Stevens, Jess Haas and many contributors) on **TeamTNT's Boom** (Boom 2.02) and **Lee Killough's MBF**, with **DOS DOOM -> DosDoom** lineage | `engines/prboom/prboom/` is PrBoom 2.5.0, patched for the camera (`engines/prboom/PATCHES.md`); full credits in `engines/prboom/prboom/AUTHORS` and `COPYING`. | GPL-2.0-or-later |
| **xPack Project** - [xPack GNU Arm Embedded GCC](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack) | Toolchain used to build `DOOM.BIN` (not distributed here). | GPL / see upstream |
| **newlib** and **libgcc** | Statically linked into `DOOM.BIN` (C library and compiler runtime). | BSD-style / GPL with runtime-library exception |
| **Huỳnh Trọng Nghĩa** - camera owner, maintainer and tester | ELPH 135 / IXUS 145 port: probing on real hardware, launcher, input mapping, firmware dump and Ghidra export, the idea and testing of the Boom engine, the on-screen keyboard, RAM MAP and the safety net, bug reports. | GPL-2.0 |
| **Claude (Anthropic)** | AI pair-programming assistant for the SD1000 original and for the ELPH 135 work: audio driver and mixer, music synth, pause menu and Settings, the PrBoom camera layer and its fixes, Boom-engine sound, on-screen keyboard, RAM MAP, CPU fault trap and MPU guard, tests, documentation, the PTP mailbox (`doom_cb`-side protocol in `gui_doom.c`, [docs/reference/PTP-MAILBOX.md](docs/reference/PTP-MAILBOX.md)) and the web bridge `tools/elph135-bridge/`. | - |

> **Maintainer:** you may add your GitHub handle next to your name. See `docs/PUBLISHING-CHECKLIST.md`.
>
> The **CHDK** modules' structure follows CHDK's own game modules (`gui_snake.c` as the template). The on-screen keyboard follows the standard ANSI QWERTY layout (the maintainer's `Qwerty.svg` was the reference; the file is not included).

## Licence review (2026-12)
What was checked and what was not:
| Component | Result |
|---|---|
| **doomgeneric** (the zip supplied by the maintainer, `master`) | `LICENSE` is **GPL-2.0**; 177 source files carry GPL headers; the platform files (`doomgeneric_*.c`, `doom.h`, `config.h`, ...) have no header and fall under the repository's GPL `LICENSE`. One file, `doomgeneric_linuxvt.c` (Copyright (C) 2025 Techflash), is not used here: `engines/vanilla/build-blob.sh` leaves out all platform files except our own. The build pins commit `dcb7a8d...`; the supplied zip is `master`, so the licence was read from `master`, **not from the pinned commit**. |
| **sd1000-doom** (Dane Bentley) | repository page shows **GPL-2.0** and says the code is GPL-2.0 "same as doomgeneric and the original DOOM source". |
| **PrBoom 2.5.0**, **Chocolate Doom 2.3.0 DEHACKED**, **id Software DOOM source** | GPL-2.0 (or later): each source file keeps its own header in the tree. |
| **chdkptp** (reyalp and the CHDK community) | GPL-2.0 per a mirror of its `COPYING`; used as an external program only, **not distributed here**. |
| **CHDK** | GPL-2.0; only a patch overlay is here. **Tested on the camera: CHDK 1.6.1 and 1.7.0 (beta).** |
| **newlib / libgcc** linked into the blobs | BSD-style and GPL with the runtime-library exception (see upstream); not independently re-checked. |
| **Not checked** | the licence of every file in the PrBoom 2.5.0 tree (headers are kept as they are); the legal status of the game WADs, which are never included. This is a project note, **not legal advice**. |

## What is original in this repository

* `engines/vanilla/src/` - `doomgeneric_chdk.c` (platform layer, exit hook, WAD selection), `doom_audio.c` (mixer + sound module), `doom_music.c` (MUS sequencer and a simplified FM synth that reads the game's own GENMIDI patches),
  `doom_trap.c` (CPU fault trap, MPU guard page, fault decoder), `chdk_syscalls.c`, `doom_printf.c`, `doom_scanf.c`, linker script.
* `engines/prboom/platform/` - the camera layer for PrBoom (`pb_main.c`, `pb_video.c`, `pb_system.c`, `pb_alloc.c`, `pb_sound.c`, `pb_math.c`) and the small patches to PrBoom's own files (`PATCHES.md`).
* `launcher/modules/games/` - launcher `gui_doom.c`, `doom_menu_glue.h` (pause menu, Settings, remapping, hold times, shutter filter), `doom_osk.h` (on-screen keyboard), `doom_audio_glue.h`,
  `elph135_audio_v4.h` (a driver over Canon's own audio-playback API, found by reverse engineering firmware 1.00c), `gui_ramtest.c` / `ramtest_core.h` (RAM MAP).
* `doom_fe_draw.h` / `doom_fe_glue.h` / `doom_select.h` / `doom_wadcheck.h` - the DOOM front-end menu (its skull cursor and brick wall are generated by code; no third-party artwork is included).
* `launcher/tests/`, `engines/*/tests/`, `run-tests.sh` - PC test suites. `tools/repair_doom_wad.py`, `tools/check_pwad.py`, `tools/make_menu_bg.py`.

## Trademarks

DOOM is a trademark of id Software / ZeniMax Media. Canon, PowerShot, ELPH, IXUS and DryOS are trademarks of their owners. This project is not
affiliated with, endorsed by or sponsored by id Software, ZeniMax, Microsoft, Canon or the CHDK project.
