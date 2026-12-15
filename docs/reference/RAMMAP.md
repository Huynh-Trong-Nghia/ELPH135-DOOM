# RAM MAP - a CHDK module that shows which RAM looks unused

Appears in the Games menu as **RAM MAP** (PLAY mode), like DOOM. Never touches the register window (0xC0000000+) or the ROM; only the 128 MB RAM window, through the uncached alias (what is really in the chips).
It has run on a real camera (measurements at the end of this page). Start with the read-only items; the two *Arm* items write RAM.

| item | does | writes? |
|---|---|---|
| Scan RAM | two passes over 2048 blocks of 64 KB: ZERO / FFFF / FILL / SPARSE / DATA, STABLE = same content in both passes. Map 64x32 (one row = 4 MB) + `A/RAMMAP.TXT`. **Also saves a checksum of every block as the baseline for Diff scan** (`A/RAMSUM.TXT`) | no |
| Diff scan | one pass, compared with the baseline of the last *Scan RAM*: which blocks changed while you used the camera. Map (red = changed, cyan = unchanged DATA, green = unchanged idle) + `A/RAMDIF.TXT` (the longest QUIET runs first, then the changed runs). Refuses a baseline from an older boot (the file carries the tick counter) | no |
| RAM size probe | compares 4 KB samples at address and address+8/16/32/64 MB: identical = the RAM wraps there (the physical RAM is smaller than the 128 MB window; CHDK's MAXRAMADDR and the MPU both say 128 MB) | no |
| Arm canaries | writes a pattern into 4/8/16/32 MB of idle-looking (ZERO / FFFF / FILL), stable blocks, outside the first 16 MB and the memory around this module and its stack, evenly spread over all candidates. Read back and verified; a block that does not hold it is restored and dropped. State -> `A/RAMARM.TXT` | **yes** |
| Arm RANGE | like Arm canaries, but for an address range you pick (UP/DOWN start in MB, LEFT/RIGHT size 1/2/4/8/16/32 MB), **DATA blocks included**; blocks that the Diff scan saw change are skipped. The original content goes to `A/RAMBAK.BIN` and is re-read and compared with the RAM BEFORE any word is overwritten (a block that changes while it is read is in use: nothing is written) | **yes** |
| Check canaries | which blocks still hold the pattern (green = nobody touched it, yellow = partly, red = overwritten) + `A/RAMCHK.TXT` | no |
| Disarm | canaries: puts the original fill word back into every intact block. A range: copies the original content back from `A/RAMBAK.BIN`. Blocks the camera wrote to are left alone | yes (restore) |

The classes: **ZERO** all words 0; **FFFF** all ones; **FILL** 63/64 of the words or more are one non-zero word (the boot-time test pattern, see below); **SPARSE** at least 15/16 zero; **DATA** the rest.
File formats: `A/RAMMAP.TXT` lines look like `02F30000-02F9FFFF FILL E1C3E1C3`; `A/RAMCHK.TXT` lines carry `INTACT` / `PARTLY-CHANGED` / `CHANGED` for the armed blocks and `-` for the blocks that were not armed.

## Typical sessions
**A. Which memory do the other camera modes use?** (canaries; idle RAM only)
1. **Scan RAM** (PLAY mode). 2. **Arm canaries** (8 MB). Leave the module, shoot, zoom, record, play, open the menus ... (the state lives in RAM and in `A/RAMARM.TXT`, not in the module).
3. Back in PLAY mode: **Check canaries**. Green = nobody touched it; red = something that runs in those modes owns it (see the EXMEM pools in [HARDWARE.md](HARDWARE.md)). 4. **Disarm** (or power-cycle: the RAM is volatile).

**B. Which memory stays untouched while I do what the game needs?** (diff, then a range; this is how the room for a bigger arena was found)
1. **Scan RAM** (new baseline), use the camera the way DOOM will run (PLAY mode: photos, zoom, a video, menus, LCD off / on), **Diff scan**. Red blocks were written by somebody: forget them. `A/RAMDIF.TXT` lists the longest unchanged runs of 16 MB or more.
2. *Unchanged is not free*: it can be code or constants that Canon only reads, and a diff cannot see that. The test is to overwrite it: **Arm RANGE** (start at a quiet run, 1 MB first), leave the module **without Disarm**, do what you want to know about (run DOOM; browse photos; play a video), come back, **Check**, **Disarm**.
   If the camera crashes, remove the battery, note the range (`A/RAMARM.TXT` still names it) and try another one; after a reboot the RAM is clean again (the backup is only needed to undo a range that survived).
DOOM itself only runs in PLAY mode, so what matters is whether Canon touches a block in PLAY mode (including while DOOM runs: SD card, sound, LCD, auto power-off), not in SHOOT or MOVIE mode.
Never written, in any mode: the first 16 MB, 4 MB around this module and around its stack, 0xC0000000+ and the ROM.

## What it cannot tell you
A read/write test shows that an address is RAM, never that it is "free". "Unused" is an inference: it looked idle, did not change, and survived what you did with the camera. A mode or an action you did not try may still use it.
Canon's DMA engines bypass the MPU and the cache; a block that Canon allocates later simply overwrites the pattern (that is what the check reports). Canon *reading* a block cannot be seen at all: only overwriting it and seeing whether the camera survives tests that.

## Risks
Arming writes to RAM that looks unused. If the guess is wrong the camera can crash or reboot (remove the battery for a moment and start again). Do not arm while shooting, recording or writing to the card.

## Install, tests
`launcher/install.sh <trunk>` copies `gui_ramtest.c` / `ramtest_core.h` and adds `$Oramtest.flt` and its rules to `modules/Makefile` (without touching your other projects); build, then copy `ramtest.flt` to `A/CHDK/MODULES/` ([../INSTALL.md](../INSTALL.md)).
PC tests: `launcher/tests/ramtest_test.c` (the core against a fake 128 MB RAM, ASan/UBSan; T6 baseline + diff + quiet runs, T7 range + backup mode, T8 tolerant FILL). The module was syntax-checked against the real CHDK headers, and every item has run on a camera.

## What the measurements showed (ELPH 135, fw 1.00c)
**The RAM**
* 128 MB of real RAM: the class map of the first 64 MB equals the second 64 MB in 57 % of the blocks, the chance level for these class frequencies is 54 % -> no mirror; the top 128 KB (07FE0000..) are ZERO / SPARSE as the end of a real RAM looks.
* Almost nothing is all-zero: **idle RAM holds the boot-time test pattern, a constant non-zero word**. Three words occur: `E1C3E1C3` and `1E3C1E3C` (bitwise complements of each other, they alternate every 1 MB = 16 blocks) and `1A1A1A1A` (only at 0x00700000 and 0x00740000). FILL = never written since the boot scrub, DATA = written at some time (stale data of earlier modes counts as DATA: DOOM runs happily in the 0x02FA0000 DATA region).
* About 0.1 % of the words of that pattern region differ from the pattern by exactly one bit (both directions, unevenly spread over the bit positions, 0 to 166 words per 64 KB block, one 1 MB piece with 2280). They were there before anything was written; after a canary overwrote them nothing changed, so it is not an ongoing decay. That is why FILL had to become tolerant (a 63/64 majority): the first version wanted every word identical and called 509 of 512 such blocks DATA.
* FILL is patchy (the largest contiguous FILL run of a scan was 18 blocks = 1.1 MB), so a big contiguous area can only come from DATA that is quiet.

**What the camera does to the memory above 16 MB** (Canon's buffers: [HARDWARE.md](HARDWARE.md))
* While you browse photos and play videos Canon rewrites the tail of its raw buffer: a 16 MB range armed at 0x03800000 was CHANGED after DOOM **plus** photos and a video. The backup of such a range shows why: the first 5.5 MB above 0x03800000 hold the **JPEG files Canon loaded for display** (Exif headers at 0x03AB00E6, 0x03B03106, 0x03D26106).
* After a **DOOM-only** session a 32 MB range (0x03800000-0x057FFFFF, 512 blocks) came back all INTACT; a Diff scan after a session without DOOM found **all 112 MB from 16 MB up unchanged**.
* The memory DOOM overwrites (blob 0x02FA0000 + about 5.8 MB of arena) is **not** written by Canon while you browse photos and zoom: an 8 MB range 0x02F00000-0x036FFFFF armed without DOOM stayed INTACT.
* DOOM's footprint seen by a Diff scan: it starts at the end of the blob (`blob_end`, logged in `A/DOOMLAST.TXT`: 0x0307CE88 for the Boom engine) and goes as far as the arena was used (`arena_used`); the audio memory shows up as one changed block.

**Checks that the tool itself is right**
* The checksums of the backed-up blocks in `RAMBAK.BIN`, recomputed on a PC, equal the ones the camera saved in `RAMSUM.TXT` (16 of 16, then 512 of 512); the classes in `RAMSUM.TXT` equal `RAMMAP.TXT`; the backup file has exactly N x (8 + 65536) bytes.
* Bugs found on the way: the first checksum (`rol5 ^ word`) cancelled to 0 for ANY block filled with one repeated word, so a diff could not see a changed fill word (replaced by a multiply-rotate hash, test T6); arming picked the FIRST 512 candidates instead of spreading them (integer step; fixed: exactly the requested number, evenly spaced).

**Canary / range tests so far**
| range | what ran in between | result |
|---|---|---|
| 512 FILL blocks, 32 MB spread over 0x01010000-0x072EFFFF | other camera modes | all INTACT |
| 128 FILL blocks, 8 MB spread over 0x01010000-0x07DAFFFF | other camera modes | all INTACT |
| 1 MB DATA at 0x03800000 | DOOM | INTACT (content: 7.97 bits/byte of entropy, no zero word, no text, no ARM code: noise-like data, not code or tables) |
| 16 MB at 0x03800000 | DOOM + videos + photo browsing | CHANGED |
| 32 MB 0x03800000-0x057FFFFF | DOOM only | all INTACT |
| 8 MB 0x02F00000-0x036FFFFF | no DOOM; photos browsed and zoomed | INTACT |

## Before raising `A/DOOMRAM.CFG` ([../PLAYING.md](../PLAYING.md))
The launcher accepts 8..40 MB, counted from the raw-buffer start 0x02F95130: up to 23 MB is inside the Canon buffer the game already lives in (CRAW, 23.58 MB); 24..40 MB is experimental (a 4.8 MB gap, then BJPEG_BUFF).
Test the part you are about to use: **Arm RANGE** over it (for 16 MB: start 56 MB, size 16 MB; for 23 MB: size 32 MB) -> leave without Disarm -> play a long session of the real WAD (sound, SD reads, several levels, LCD off/on, auto power-off) -> **Check**. All INTACT = nobody wrote there during that session. Then set the number, run, and read `A/DOOMLAST.TXT` (`RAM slice N MB`, `arena_used / free / peak`).
Raising the number only helps the Boom engine (its allocator uses the whole arena); the vanilla engine keeps its fixed 6 MB zone.
**A side effect seen with large values (camera, 2026-12):** after a game with a large slice (the measured run used 40 MB), flicking through photos in Playback showed **`Incompatible JPEG`** on the photos around the one DOOM was started from; the higher the value, the likelier it was. Switching the camera off and on cleared it and the files on the card were never affected. So "INTACT in a DOOM-only session" does not mean the range is free for Canon's *playback* afterwards: part of the range is probably the work area of Canon's JPEG decoder (cause not proven). Treat anything above 23 MB as "may need a power cycle after playing".
**Recommendation:** keep `DOOMRAM.CFG` at the default 8 MB. 23 MB is what the heaviest PWADs need and its measured effect is only the temporary `Incompatible JPEG`, but a small chance remains of an effect on the card that nobody foresaw.
