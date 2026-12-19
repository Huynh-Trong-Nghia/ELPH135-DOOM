# Publishing on GitHub - checklist

## Must do / must not do
1. **Never commit a game WAD** (the only `.WAD` in the repository is PrBoom's own `PRBOOM.WAD`, the Boom engine's GPL data file: `DOOM.WAD`, `DOOM2.WAD`, `DOOM1.WAD`, `PLUTONIA.WAD`, `TNT.WAD`, a repaired copy of any of them, Heretic/Hexen, ...).
   They are copyrighted. The `.gitignore` here excludes `*.wad`/`*.WAD`. A WAD committed once stays in git history even after deletion - if it happens, rewrite history
   (`git filter-repo`) before publishing. The shareware WAD is only distributable unmodified under id's shareware terms; the safest course is to link to an official source.
1b. **Game artwork: a deliberate exception, and its limits.** DOOM box art, title logos, screenshots and sprites are copyrighted by id Software / ZeniMax (the DOOM name and logo are trademarks).
   **Maintainer's decision (2026-12):** the README may show a few **photos of the camera running DOOM II and Ultimate DOOM** (menu and gameplay, `docs/images/`), as many source-port projects show screenshots of the game they run.
   This is a conscious acceptance of a small risk by the project owner, **not legal advice**: the photos stay small (about 1000 px), show the camera and its screen, carry the notice "DOOM game content (c) id Software" and are removed if a rights holder asks.
   **Still forbidden:** (a) any WAD (rule 1), (b) game assets as files - sprites, textures, sounds, music, extracted or converted pictures, and **`DOOMBG.BIN`** made from official art (the repository's own menu draws a generated brick wall and its own skull cursor),
   (c) pictures of **third-party mods / PWADs** (for example the D4V pictures) unless their authors allow it, (d) attaching game photos or video to the GitHub Release (the release carries the binaries and checksums only; videos are linked on YouTube),
   (e) pictures that show private information. `.gitignore` allows `*.jpg` only in `docs/images/`; every photo there must be resized and have its metadata stripped (`docs/images/README.md`).
2. **No Canon firmware dumps / ROM images / disassembly listings** in the repo. The sources only name firmware addresses and function behaviour that were found by reverse engineering;
   keep it that way (the reverse-engineering notes in `docs/` mention addresses, function behaviour and string names only; the firmware dump and its Ghidra export that were used for the analysis are NOT part of the repository).
3. **GPL-2.0 obligations:** keep `LICENSE`; keep copyright/credit lines (`CREDITS.md`); anyone who gets `DOOM.BIN`, `DOOMBOOM.BIN` or `doom.flt` must be able to get the matching
   source - publishing the source in the same repo/release satisfies that. State the doomgeneric commit (done in `fetch-doomgeneric.sh`), the PrBoom version (2.5.0, patched: `engines/prboom/PATCHES.md`) and the CHDK trunk base.
   New files you add should carry the same license (an `SPDX-License-Identifier: GPL-2.0-only` line is enough).
4. **Placeholders:** the maintainer name and the SD1000 URL are filled in `CREDITS.md`; add a contact/issue link in `README.md` once the repository exists. Confirm the original SD1000 author (Dane Bentley) is happy with the credit wording.
5. **Do not copy the CHDK source tree** into the repo (large, GPL, has its own history). Only the patch overlay is here; document the trunk revision you tested against when you know it
   (the supplied snapshot reported `BUILD_NUMBER 1.7.0`, `BUILD_SVNREV 0`).
6. **Do not commit the nested `.git` of doomgeneric.** The engine is fetched by `engines/vanilla/fetch-doomgeneric.sh` at a pinned commit (already done in this tree).
7. Remove personal data from logs/screenshots (card serial numbers, paths, photos from the camera).

## Recommended repository hygiene
* **Binaries:** the maintainer chose to keep the prebuilt files of each release in `releases/<tag>/` (with `SHA256SUMS` and a `README.md`; `.gitignore` has exceptions for that folder only) **and** to attach them to the GitHub Release. Cost: every release adds about 1.2 MB to the history; keep only released files there, never test builds. Put `DOOM.BIN`, `DOOMBOOM.BIN`, `doom.flt`, `ramtest.flt` in a **GitHub Release** (with SHA-256 sums and the CHDK / xPack versions, and a note which of the three must be used together: they share the ABI).
  Anyone can rebuild them (`docs/INSTALL.md`); `DOOM.BIN` was reproducible bit for bit with the pinned toolchain in an earlier release, check again with `cmp` before you claim it.
* Add `.gitattributes` (included) so shell scripts stay LF and binaries are not diffed.
* Suggested topics: `chdk`, `canon`, `doom`, `doomgeneric`, `embedded`, `arm`. Suggested first release notes: "PC-tested, and verified on a real ELPH 135 for everything marked **CAM**" with the list (including what is still **NOT VERIFIED**) from `docs/LIMITATIONS.md`.
* Enable GitHub Issues and add a bug template asking for: camera model + firmware, CHDK build, WAD name, what the screen said (`DOOM stopped (error)` lines), and `A/DOOMAUD.TXT`.
* CI is included: `.github/workflows/tests.yml` runs `./run-tests.sh` (needs gcc; python3 for the bridge test, which is skipped when it is missing). Building the blobs needs the xPack toolchain and network access (doomgeneric) - add it to CI only if you want release builds there.
* Mixed Vietnamese/English: the user guides exist in both languages (`docs/vi/`); the older notes (`docs/history/BUGS-AND-FIXES.md`, `docs/reference/AUDIO-DRIVER-VERSIONING.md`) are partly Vietnamese - kept as history.

## Risks to tell users up front
* Unofficial; no warranty; can panic the camera; use a spare SD card. Not for cameras other than the ELPH 135 / IXUS 145 fw 1.00c.
* Needs CHDK on the card, and a WAD the user is entitled to use.
* The project is not affiliated with id Software, ZeniMax, Canon or CHDK.

## Last checks before you push
* `./run-tests.sh` passes. `git status` shows no `*.wad`, `*.BIN`, `*.flt`, `*.elf`, `build/` folders (`.gitignore` covers them).
* Search for personal data and paths: `grep -rn "/home/\|/mnt/c/\|Users/" .` (the history documents contain a few example paths from the maintainer's machine: replace them or accept them).
* README status table and [LIMITATIONS.md](LIMITATIONS.md) say what was verified on hardware. Do not upgrade a claim without a log.
* `CREDITS.md` placeholders filled; the version of the ABI (`DOOM_ABI_MAGIC`) and `CHANGELOG.md` agree.

## Public beta `v0.9.0-beta` - what to do on GitHub
The repository text is ready (README banner, [../RELEASE-NOTES-v0.9.0-beta.md](../RELEASE-NOTES-v0.9.0-beta.md), changelog header, `CREDITS.md` with the maintainer's name). What only the maintainer can do:
1. **Placeholders:** `RELEASE-NOTES-v0.9.0-beta.md` is filled in (CHDK trunk r6358; SHA-256 of the four built files and of `PRBOOM.WAD`). **If you rebuild any file, recompute its SHA-256 and update the table** (`sha256sum doom.flt ramtest.flt DOOM.BIN DOOMBOOM.BIN engines/prboom/data/PRBOOM.WAD`). Optionally add the date, and your GitHub handle in `CREDITS.md`.
2. **Demo videos - decided: option (a).** Item 1b above says not to commit DOOM pictures to the repository **or a release**, so the maintainer's videos are hosted on YouTube and only linked ([Playing DOOM II on the Camera Canon Powershot ELPH 135](https://youtube.com/shorts/863WJGSsSmQ); [TestMBX – PTP Mailbox & Web Bridge Demo](https://youtu.be/uaXrbCgpZPU)); they appear in `README.md`, `README.vi.md`, `RELEASE-NOTES-v0.9.0-beta.md` and `docs/media/README.md`. Do not attach video or photos to the release (rule 1b (d)). Before adding any new recording, check frames and sound for private information (browser tabs, the `?t=` token in the address bar, taskbar, voices); keep large originals out of the repository.
3. **Build and check the assets** from the tag: `doom.flt`, `ramtest.flt`, `DOOM.BIN`, `DOOMBOOM.BIN` (all three of `doom.flt` / `DOOM.BIN` / `DOOMBOOM.BIN` from the same commit: ABI v11). `./run-tests.sh` must pass on the tag. Make `SHA256SUMS`.
4. **Tag and release:** `git tag -a v0.9.0-beta -m "Public beta"`; create the GitHub Release from it, title *v0.9.0-beta (public beta)*, tick **"Set as a pre-release"**, paste `RELEASE-NOTES-v0.9.0-beta.md` as the description, attach the assets and `SHA256SUMS`. Do not attach WADs, artwork, firmware, `PRIMARY.*` or Ghidra files.
5. **Repository settings:** description ("DOOM on a Canon IXUS 145 / ELPH 135 through CHDK - public beta"), topics (`chdk`, `canon`, `doom`, `prboom`, `doomgeneric`, `digic`, `reverse-engineering`), Issues on, the two issue templates in `.github/` already ask for the release, engine and logs. Optionally a pinned issue "Known issues in v0.9.0-beta" that links to `LIMITATIONS.md`.
6. **Last look:** `git status` shows no `*.wad` / `*.BIN` / `*.flt` outside `engines/prboom/data/PRBOOM.WAD` and `releases/`; the grep for personal data above. Known and accepted: the sample path `C:\Users\Admin\Music\chdkptp-r1528\...` in `tools/elph135-bridge/` (a default and examples; it contains no personal information, change it if you prefer).
7. **Tone:** keep the beta wording. Do not upgrade a claim without a log (`LIMITATIONS.md` labels: PC / CAM / NOT VERIFIED / FIXED, PC / FIXED, CAM).

## Notes from the first CI run
* If the repository is uploaded from Windows, git stores the shell scripts without the executable bit; `./script.sh` then fails on Linux (`Permission denied`, exit 126). The workflow and the test scripts call scripts through `bash`, so CI does not depend on it. To record the bit anyway: `git update-index --chmod=+x run-tests.sh launcher/install.sh launcher/tests/run.sh launcher/tools/*.sh engines/vanilla/*.sh engines/vanilla/tests/*.sh engines/prboom/*.sh engines/prboom/tests/*.sh` and commit.

