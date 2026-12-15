# Contributing

Thanks for looking. This project is a hobby port to **one camera** (Canon IXUS 145 / ELPH 135, firmware 1.00c); the most useful contributions are: bug reports with logs, ports to other models ([docs/PORTING.md](docs/PORTING.md)), and honest hardware test reports.

## Before you change anything
```bash
./run-tests.sh            # only gcc is needed; must pass before and after
```
It covers the pause menu / Settings / keyboard logic (`launcher/tests/menu_test.c`), the front end, RAM MAP, the WAD checker, the real PrBoom engine on a PC and the PrBoom sound mixer. Add a test with every behaviour change (the menu tests are scripted key presses: see `t_settings()` for a pattern).

## Rules of the house
* **Never commit WADs, DOOM artwork, firmware dumps or Ghidra exports** of Canon's firmware ([docs/PUBLISHING-CHECKLIST.md](docs/PUBLISHING-CHECKLIST.md)). Addresses and function names you found are fine to document.
* **Do not claim what you did not see on a camera.** Every feature is marked in [docs/LIMITATIONS.md](docs/LIMITATIONS.md): PC-tested vs seen on hardware vs not verified. Update that table in the same pull request.
* The **ABI** (`doom_chdk_abi.h`) exists in two identical copies (`launcher/modules/games/` and `engines/vanilla/src/`). Change both, bump `DOOM_ABI_MAGIC`, say "rebuild all three binaries" in the changelog.
* Released audio driver headers (`elph135_audio_v4.h`) are **frozen**: add a new version instead of editing.
* No floating point and no 64-bit integer math inside CHDK modules; no FPU in the blobs (the PrBoom build script lists FPU instructions it finds).
* Keep the engines camera independent: everything camera specific belongs in `launcher/` and the `platform` files; list new camera-specific constants in `docs/PORTING.md`.
* Style: match the surrounding code (C, 4 spaces, short comments that say *why*). Scripts: bash, LF line endings (`.gitattributes` enforces it).

## Reporting a bug
Use the issue template. Attach `A/DOOMERR.TXT` (last block), `A/DOOMLAST.TXT`, firmware, CHDK version, engine, WAD names. For a crash include `addr2line` output ([docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)).

## Licence
GPL-2.0-only for new code in this repository; files that carry other GPL headers keep them ([CREDITS.md](CREDITS.md)). By contributing you agree your contribution is under the same terms.
