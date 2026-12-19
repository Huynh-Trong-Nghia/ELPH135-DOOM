# DOOM on a Canon IXUS 145 / ELPH 135 (CHDK)

> ## Public Beta - `v0.9.0-beta`
> Published **as it is**, as open source (GPL-2.0). The core works and much of it was seen working on a real camera, but there are **known bugs**, the launcher and menus are **not polished**, some features were **never tried on a camera**, and the code and docs are still being finished. Expect rough edges. What works, what does not and what is unproven: [release notes](RELEASE-NOTES-v0.9.0-beta.md) and [docs/LIMITATIONS.md](docs/LIMITATIONS.md). Maintainer, camera owner and tester: **Huỳnh Trọng Nghĩa**. **Videos of it running on the camera: [DOOM II on the camera](https://youtube.com/shorts/863WJGSsSmQ), [TestMBX – PTP Mailbox & Web Bridge Demo](https://youtu.be/uaXrbCgpZPU)** ([details](docs/media/README.md)).

Play **DOOM, DOOM II and community WADs on the camera itself** - on the live-view screen, with the camera's buttons, its speaker and an on-screen keyboard.
Runs as a [CHDK](https://chdk.fandom.com/wiki/CHDK) game module; two engines to choose from:

| Engine | File | Plays | Notes |
|---|---|---|---|
| **Vanilla DOOM** ([doomgeneric](https://github.com/ozkl/doomgeneric)) | `DOOM.BIN` | DOOM, Ultimate DOOM, DOOM II, TNT, Plutonia, vanilla PWADs, DEHACKED | frame skip, low detail, fastest on this CPU |
| **Boom / MBF** ([PrBoom 2.5.0](https://prboom.sourceforge.net/)) | `DOOMBOOM.BIN` | everything above **plus Boom 2.02 / MBF levels** (generalized linedefs, deep water, translucency, friction, wind...) | loads DOOM II in about 1 s; no frame skip, no low detail |

> **Status - read this first.** Unofficial, no warranty, can crash the camera (use a spare SD card). Written for **one camera: Canon IXUS 145 / PowerShot ELPH 135, firmware 1.00c** (tested with CHDK **1.6.1** and **1.7.0 beta**)
> (DIGIC 4+, ARM946E-S). Most of the launcher and the Boom engine are covered by PC tests; what has been seen working on the real camera (**CAM**) and what has not (**NOT VERIFIED**) is tabulated in [docs/LIMITATIONS.md](docs/LIMITATIONS.md).
> **Fixed:** the crash right after leaving the launcher with some Boom WADs (a stack overflow; the engine now runs on a private stack, confirmed on the camera). **Known problems:** after DOOM, photos can show `Incompatible JPEG` until you switch the camera off and on (harmless; **keep *RAM for DOOM* at the default 8 MB**); the on-screen keyboard cuts the frame rate by more than 60 % while open; the ALT button is ignored while the engine loads - [docs/LIMITATIONS.md](docs/LIMITATIONS.md).
> Other models: see [docs/PORTING.md](docs/PORTING.md). Not affiliated with id Software, ZeniMax, Canon or the CHDK project. **No game WADs are included** (no DOOM / DOOM II / Freedoom IWAD, no PWADs): bring your own. The only `.WAD` file shipped is **`PRBOOM.WAD`**, the Boom engine's own GPL data file - it is not a game.

## What you get
* Both engines behind one launcher (`doom.flt`): front-end menu (choose IWAD / PWADs / DEH, compatibility check), pause menu, saves (manual, plus a timed autosave and a level-start save that live in hidden slots - the pause-menu row *Load autosave* loads them).
* **Sound effects and music** on both engines (Canon's own audio API; software mixer; FM-synth music from the game's GENMIDI).
* **On-screen QWERTY keyboard** (hold SET 1 s, or pause menu): type cheats, name saves, F-keys, Ctrl/Shift/Alt - [docs/reference/KEYBOARD.md](docs/reference/KEYBOARD.md).
* Remappable buttons (any action on any key, long-hold actions), next/previous weapon, automap.
* **Safety net:** a CPU fault trap turns a crash into an error screen ("DOOM crashed: ... at PC=...") instead of a DryOS panic; an optional MPU guard page catches heap overruns - both switchable in *pause menu -> Settings* ([docs/reference/MPU-GUARD.md](docs/reference/MPU-GUARD.md)).
* **RAM MAP** (`ramtest.flt`, **optional, for developers - not needed to play**): a second CHDK module that maps which parts of the camera's 128 MB RAM look unused, shows which parts change while you use the camera, and tests a range by overwriting it with a backup ([docs/reference/RAMMAP.md](docs/reference/RAMMAP.md)). `A/DOOMRAM.CFG` gives the Boom engine a larger arena ([docs/PLAYING.md](docs/PLAYING.md)); it is set in *Settings -> RAM for DOOM*.
* **Remote control from a PC (optional):** *Settings -> Yield CPU to chdkptp* (off by default, **may lower the frame rate**, asks for confirmation) lets `chdkptp` and the web bridge in [`tools/elph135-bridge`](tools/elph135-bridge/README.md) press keys and watch the game over USB through a RAM mailbox ([docs/reference/PTP-MAILBOX.md](docs/reference/PTP-MAILBOX.md)). The bridge needs this switch ON. *Tried on the camera (keys, events, 8-bit video, web page): works; the video performance has not been benchmarked.*
* Clock, date and battery in the menus; FPS / TPS counter; performance options (detail, FAST 2x display, light music).

## What the launcher looks like
Photos taken on the camera. First the launcher's front-end menu (plain, not polished yet):

<img src="docs/images/launcher-front-end-menu.jpg" width="49%" alt="The launcher's front-end menu on a Canon ELPH 135: start the Boom engine, choose a WAD, a PWAD and a DEH file"> <img src="docs/images/launcher-choose-wad.jpg" width="49%" alt="The launcher's WAD checker: no compatibility problem found for DOOM2.WAD">

And the games running on the camera: DOOM II (left) and Ultimate DOOM (right), menu and gameplay:

<img src="docs/images/doom2-menu.jpg" width="49%" alt="DOOM II main menu on the camera's screen"> <img src="docs/images/ultimate-doom-menu.jpg" width="49%" alt="Ultimate DOOM main menu on the camera's screen">
<img src="docs/images/doom2-gameplay.jpg" width="49%" alt="DOOM II in a level on a Canon ELPH 135"> <img src="docs/images/ultimate-doom-gameplay.jpg" width="49%" alt="Ultimate DOOM in a level on a Canon ELPH 135">

*DOOM game content (c) id Software / ZeniMax; DOOM is their trademark. The photos only show this project working; no game file is included (see [docs/images/README.md](docs/images/README.md)).* Videos: the links at the top and [docs/media/README.md](docs/media/README.md).

## Quick start (details: [docs/INSTALL.md](docs/INSTALL.md))
```bash
# 1. CHDK trunk that already builds for your camera (ixus145_elph135, fw 100c); xPack GCC 11.3.1 for the engines
launcher/install.sh ~/chdk/trunk                   # copies the module sources, adds a few lines to modules/Makefile (backup kept)
cd ~/chdk/trunk/modules && make PLATFORM=ixus145_elph135 PLATFORMSUB=100c          # -> doom.flt (REQUIRED, the launcher) and ramtest.flt (optional, developers only)
engines/vanilla/fetch-doomgeneric.sh               # once (network)
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/vanilla/build-blob.sh           # -> engines/vanilla/DOOM.BIN
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/prboom/build-blob-prboom.sh     # -> engines/prboom/DOOMBOOM.BIN
```
**Prebuilt files** for this release are in [`releases/v0.9.0-beta/`](releases/v0.9.0-beta/README.md) (built against CHDK trunk r6358, ABI v11; use `doom.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` together; check `SHA256SUMS`); or build your own as above. Copy to the SD card:
* **`doom.flt` -> `A/CHDK/MODULES/` - required** (the launcher; without it nothing starts);
* `DOOM.BIN` (vanilla engine) -> the card root; for the Boom engine also `DOOMBOOM.BIN` and `engines/prboom/data/PRBOOM.WAD` (the engine's own data file) -> the card root;
* **your own** WAD(s) -> the card (no game WAD is included);
* `ramtest.flt` -> `A/CHDK/MODULES/` - **optional, for developers**: the RAM MAP tool. Normal players do not need it; the game does not use it.

In CHDK's *Games* menu choose **DOOM**.

## Controls (defaults - every action can be moved in *pause menu -> Settings -> Remap keys*)
| Camera key | Action | | Camera key | Action |
|---|---|---|---|---|
| UP / DOWN | forward / back | | SHUTTER FULL | fire |
| ZOOM-OUT / ZOOM-IN | turn left / right | | SHUTTER HALF | run |
| LEFT / RIGHT | strafe left / right | | MENU | Esc (DOOM's own menu); hold 1.2 s = leave the game |
| SET | use / open / OK | | PLAYBACK | **pause menu** |
| SET, hold 1 s | **on-screen keyboard** | | VIDEO | volume |

Full guide: [docs/PLAYING.md](docs/PLAYING.md) (Vietnamese: [docs/vi/HUONG-DAN-CHOI.md](docs/vi/HUONG-DAN-CHOI.md)).

## Repository layout
```
launcher/            the CHDK side: doom.flt (launcher, menus, keyboard, audio glue) and ramtest.flt (RAM MAP)
  install.sh           copies it into a CHDK tree and patches modules/Makefile (safe to repeat)
  modules/games/       sources; modules/Makefile.lines = the lines install.sh adds
  tests/               PC tests of everything above (no camera needed)
engines/
  vanilla/             DOOM.BIN: doomgeneric platform layer, audio mixer, music synth, CPU fault trap, build script
  prboom/              DOOMBOOM.BIN: PrBoom 2.5.0 (patched) + the camera platform layer, build script, data/PRBOOM.WAD
tools/               check_pwad.py, make_menu_bg.py, repair_doom_wad.py; elph135-bridge/ (PC web bridge for the PTP mailbox)
releases/            the prebuilt files of each tagged release (releases/v0.9.0-beta/: doom.flt, ramtest.flt, DOOM.BIN, DOOMBOOM.BIN, PRBOOM.WAD, SHA256SUMS)
RELEASE-NOTES-v0.9.0-beta.md   what the public beta contains, what is broken, what is unproven
docs/                guides (INSTALL, PLAYING, PORTING, TROUBLESHOOTING), ARCHITECTURE, LIMITATIONS, reference/, history/, vi/ (Vietnamese)
run-tests.sh         runs every PC test that needs only gcc
```

## Documentation
| | English | Tiếng Việt |
|---|---|---|
| Install & build | [docs/INSTALL.md](docs/INSTALL.md) | [docs/vi/CAI-DAT.md](docs/vi/CAI-DAT.md) |
| How to play | [docs/PLAYING.md](docs/PLAYING.md) | [docs/vi/HUONG-DAN-CHOI.md](docs/vi/HUONG-DAN-CHOI.md) |
| Port to another camera | [docs/PORTING.md](docs/PORTING.md) | [docs/vi/HUONG-DAN-PORT.md](docs/vi/HUONG-DAN-PORT.md) |
| When something goes wrong | [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | |
| How it works | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | |
| Known limits | [docs/LIMITATIONS.md](docs/LIMITATIONS.md) | |
| Index of everything | [docs/README.md](docs/README.md) | [README.vi.md](README.vi.md) |

## Testing
`./run-tests.sh` runs the launcher tests (pause menu, settings, keyboard, front-end, RAM MAP, file handles / `DOOMRAM.CFG` / private stack, WAD checker, pictures of the screens, the PTP bridge with a simulated camera), builds the real PrBoom engine on a PC and tests its sound mixer; only `gcc` is needed.
`./run-tests.sh --with-vanilla` adds the vanilla engine's sound path (fetches doomgeneric once).

## Legal
* **Copyright (C) 2026 Huỳnh Trọng Nghĩa and contributors.** Original code written with the assistance of Claude (Anthropic); third-party components keep their own notices ([CREDITS.md](CREDITS.md)).
* **Maintainer's request (not a licence condition):** this is a hobby project, published as open source for the community; the maintainer asks that it is used and shared **non-commercially**. The licence itself (GPL-2.0, which this code must use because it builds on GPL engines) does **not** forbid commercial use, but it does require the matching source for any binary you distribute.
* GPL-2.0-only for this repository's code ([LICENSE](LICENSE)); engines keep their own GPL headers ([CREDITS.md](CREDITS.md)). Binaries you build or share must come with the matching source.
* **Never commit or share WADs, game asset files, or Canon firmware dumps** ([docs/PUBLISHING-CHECKLIST.md](docs/PUBLISHING-CHECKLIST.md)). The only game pictures here are a few small **photos of the camera running DOOM II and Ultimate DOOM** (`docs/images/`, shown by the maintainer's decision; they will be removed if a rights holder asks). DOOM is a trademark of id Software / ZeniMax.
