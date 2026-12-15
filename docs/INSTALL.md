# Installing and building

Vietnamese: [vi/CAI-DAT.md](vi/CAI-DAT.md). Target: **Canon IXUS 145 / ELPH 135, firmware 1.00c**. For any other camera read [PORTING.md](PORTING.md) first - the addresses in the code are specific to this firmware.

## 0. What you need
*Prebuilt files of the public beta are in [`../releases/v0.9.0-beta/`](../releases/v0.9.0-beta/README.md) (SHA-256 sums included); everything below is for building your own or for a different CHDK build.*

| | |
|---|---|
| Camera | IXUS 145 / PowerShot ELPH 135 running **CHDK** (it must boot CHDK from the card), a **spare SD card** (a crash can leave half-written files) |
| A WAD you may use | `DOOM.WAD`, `DOOM2.WAD`, `DOOM1.WAD` (shareware), `TNT.WAD`, `PLUTONIA.WAD`, Freedoom... (not included, not downloadable from here) |
| Build machine | Linux or **WSL** (a Windows-extracted CHDK tree loses the execute bits of its helper tools), `bash`, `python3`, `git`, `make`, `gcc` |
| Toolchain | **xPack GNU Arm Embedded GCC 11.3.1-1.1** (`arm-none-eabi-gcc`) - other versions build but give different binaries |
| CHDK sources | a CHDK trunk that already builds for `ixus145_elph135` / `100c` (the module interface of `doom.flt` must match the CHDK core you boot). **Tested on the camera with CHDK 1.6.1 and 1.7.0 (beta)**; the files of the first public beta were built against CHDK trunk r6358; other builds are not verified |

## 1. The launcher modules (`doom.flt`, `ramtest.flt`)
```bash
launcher/install.sh ~/chdk/trunk
```
This copies `launcher/modules/games/*` into `<trunk>/modules/games/` and **adds** the module entries to `<trunk>/modules/Makefile` (a backup `Makefile.before-doom` is made once; the script is safe to run again; the rest of your Makefile - other projects - is untouched).
To do it by hand see `launcher/modules/Makefile.lines`.
Then (delete the old objects so that nothing stale is linked - `make` does not always notice a changed header):
```bash
cd ~/chdk/trunk/modules
rm -f .o/gui_doom.o .o/doom.elf .o/doom.flt .o/gui_ramtest.o .o/ramtest.elf .o/ramtest.flt
make PLATFORM=ixus145_elph135 PLATFORMSUB=100c
```
Results: `.o/doom.flt` and `.o/ramtest.flt` (a full CHDK build also puts them into `bin/CHDK/MODULES/`).
Check the ELPH 135 audio driver headers before building if you copied the files from several places: `launcher/tools/check_elph135_audio.sh ~/chdk/trunk/modules`.

## 2. The engine blobs
Both need the xPack toolchain: `export XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1`.
```bash
engines/vanilla/fetch-doomgeneric.sh                 # once: clones doomgeneric at the pinned commit (network)
engines/vanilla/build-blob.sh                        # -> engines/vanilla/DOOM.BIN
engines/prboom/build-blob-prboom.sh                  # -> engines/prboom/DOOMBOOM.BIN  (also lists any FPU instruction left in the image: there must be none)
```
`DOOM.BIN` and `DOOMBOOM.BIN` share `doom_chdk_abi.h` with the launcher (`DOOM_ABI_MAGIC`, now `0xD00D000B`): the scripts refuse to build when the launcher's copy differs, and a blob with another ABI returns at once (`DOOM stopped, result=-1` in `A/DOOMERR.TXT` and no `ENTERED` line).
**Whenever the ABI changes (any release note says so) rebuild all three: `doom.flt`, `DOOM.BIN`, `DOOMBOOM.BIN`.**

## 3. The SD card
```
A/                                   (the card root, as CHDK sees it)
  CHDK/MODULES/doom.flt              launcher            (from step 1)
  CHDK/MODULES/ramtest.flt           RAM MAP (optional)
  DOOM.BIN                           vanilla engine      (from step 2)
  DOOMBOOM.BIN                       Boom/MBF engine     (optional)
  PRBOOM.WAD                         PrBoom's own data   <- engines/prboom/data/PRBOOM.WAD (needed for DOOMBOOM.BIN)
  DOOM2.WAD, DOOM.WAD, ...           your IWADs (root, or any folder: the front-end menu has a file browser)
  *.WAD, *.DEH, *.BEX                optional PWADs and DEHACKED patches
```
Files the program creates (you may delete them to reset): `DOOMKEYS.CFG` (key map), `DOOMSND.CFG` (sound levels), `DOOMPERF.CFG` (performance), `DOOMAUTO.CFG` (autosave / level save),
`DOOMSYS.CFG` (CPU fault trap + MPU guard), `DOOMRAM.CFG` (RAM for DOOM) and `DOOMYIELD.CFG` (CPU yield for chdkptp), both written by *pause menu -> Settings*, `DOOMENG.CFG` (engine choice), `DOOMWAD.CFG` / `DOOMPWAD.CFG` / `DOOMDEH.CFG` (selected files), `prboom.cfg` and `tranmap.dat` (PrBoom's config and translucency table),
savegames, the logs `DOOMERR.TXT`, `DOOMLAST.TXT`, `DOOMAUD.TXT` (see [TROUBLESHOOTING.md](TROUBLESHOOTING.md)), and RAM MAP's files `RAMMAP.TXT`, `RAMSUM.TXT` (baseline), `RAMDIF.TXT`, `RAMARM.TXT`, `RAMCHK.TXT`, `RAMBAK.BIN` (backup of an armed range; as large as the range) ([reference/RAMMAP.md](reference/RAMMAP.md)).
Optional files **you** create (all are off / default when absent):
* `DOOMRAM.CFG` - one number, 8..40: MB of RAM the game may use, counted from the start of the raw buffer. Default 8. More helps only the Boom engine and only for big WADs; 24 and above is experimental. **Recommended: leave it at 8** (23 MB is only for the heaviest PWADs; see [PLAYING.md](PLAYING.md)). You can also set it in *pause menu -> Settings -> RAM for DOOM*; high values can make photos show `Incompatible JPEG` after DOOM until a power cycle (harmless). Test the memory first with RAM MAP ([PLAYING.md](PLAYING.md), [reference/RAMMAP.md](reference/RAMMAP.md)).
* `DOOMYIELD.CFG` - one number, 0..999 ms; `0` or no file = **OFF** (default). Lets `chdkptp` / the web bridge talk to the camera while a game runs, at the price of some frame rate. Normally switched in *Settings -> Yield CPU to chdkptp* (which asks first); see [PLAYING.md](PLAYING.md).
* `DOOMMBX.OFF` (empty file) - no remote-control mailbox at all ([reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md)).
* `DOOMSTK.OFF` (empty file) - run the engine on the CHDK task's own stack instead of the private 64 KB stack (for comparison when hunting a crash).
* `DOOMCACHE.OFF` (empty file) - skip the D-cache clean + invalidate around the engine run.
* `DOOMTRAP.TEST`, `DOOMGUARD.TEST` - the safety-net tests of the first start (step 4 below).

## 4. First start - checklist
1. Put the camera in **Playback and show a photo** (not a video): the game borrows the memory that holds the raw image, which is only idle while a still photo is displayed.
2. Enter CHDK's ALT mode (your usual CHDK button), open *Games* -> **DOOM**. You get the DOOM front-end menu (clock + battery at the top).
3. Highlight **START GAME**; press **VIDEO** to switch the engine (`START GAME [BOOM]` = PrBoom). Press SET.
4. If the picture colours look wrong, see the `COLOR_FMT` note in `launcher/modules/games/gui_doom.c`; if there is no sound, check the volume (VIDEO key in the game) and `A/DOOMAUD.TXT`.
5. **Test the safety net** (do this once, it costs a minute): put an empty file `A/DOOMTRAP.TEST` on the card and start a game: the blob deliberately executes an illegal instruction (vanilla: right at start-up; PrBoom: about 3 seconds into a level). You must see
   `DOOM crashed: undefined instruction at PC=...` and the launcher menu - **not** a DryOS panic. Delete the file afterwards.
   (With *Settings -> CPU fault trap: OFF* the same test ends in a camera crash: that is the proof the trap was doing its job.)
6. Optional: *Settings -> MPU guard* and `A/DOOMGUARD.TEST` do the same for a memory overrun ([reference/MPU-GUARD.md](reference/MPU-GUARD.md)).

## 5. Updating
* New release with the same ABI: rebuild what changed (step 1 and/or 2), copy the new files over the old ones.
* Changed ABI: rebuild all three binaries, copy all three. A stale blob (or a stale launcher) makes the game return at once with `result=-1`.
* Your settings files survive updates (new settings fall back to safe defaults when a file lacks them).

## 6. Uninstall
Delete the files from the card. Nothing is written to the camera's flash; CHDK itself is not modified.
