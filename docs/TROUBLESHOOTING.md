# When something goes wrong

## 1. The log files (card root, keep them for bug reports)
| File | What it holds |
|---|---|
| `A/DOOMERR.TXT` | **Append-only history of every run**: header `==== DOOM stopped, result=N  date time ====`, the launcher's boot lines (`loading ... loaded N, entry=...`, `audio: ...`, `arena=... KB`, `CPU fault trap: ...`, `MPU guard: ...`), everything the engine printed, and the final error. Open the **last** block. |
| `A/DOOMLAST.TXT` | the last game event (level start, demo, music change, `peak=` / `free=` of the memory arena). Tells you *where* the game was when it stopped. When the launcher gets control back it **appends** its own lines (below). |
| `ROMLOG.LOG` | written by the *camera* (not by this program) after a crash of the firmware: the exception, the task, the registers and the last UI events. Needed for the "camera crashed after leaving DOOM" problem (section 3) |
| `A/DOOMAUD.TXT` | audio driver log (acquire / start / buffer callbacks / stalls) |

`result=` : `-1` = the blob returned an error or left with `exit()` / `I_Error` (the line before says why), `-3` = the CPU fault trap caught a crash.

The launcher's lines at the end of `A/DOOMLAST.TXT` (after every game, one line each):
* `launcher: blob returned; leftover handles closed / max open / untracked / result = L M U R` - `L` files the engine left open and the launcher closed (normally 4-5 with the Boom engine, see below), `M` most files open at once, `U` handles that could not be tracked (should be 0), `R` the result.
* `launcher: result / CHDK heap largest free block KB before / after = R B A` - `B` and `A` should be equal; a number that shrinks from game to game is a memory leak.
* `launcher: engine stack: size / deepest use in bytes (-1 = not measured) / private stack on = 65536 N 1` - how deep the engine really went on its private stack. **Read `N` against 8192**: that is the size of the CHDK task stack the engine used to run on; a Boom WAD that reaches 9312 bytes (Back To Saturn X, measured) would have overflowed it.
* `launcher: layout raw=... blob=... blob_end=... arena=...-... audio=... slice=NMB cachefix=C modcode=... heapblk=... stk=...-...` - where everything was in memory in that run.

## 2. Reading a crash: `DOOM crashed: data abort at PC=0300FEEC ADDR=17CDF3B8 INSN=E5933010`
* **PC** = the instruction that faulted; **ADDR** = the address it tried to touch (the ARM946E-S has no fault-address register, the trap decodes the instruction and recomputes it: `????????` when the base register was `lr`);
  **INSN** = the instruction word. `[MPU GUARD PAGE HIT]` = ADDR lies in the guard page (a real overrun); without it the pointer was simply garbage.
* Turn the PC into a function (the `.elf` is kept by the build scripts):
  ```bash
  arm-none-eabi-addr2line -f -e engines/prboom/build/obj/doomboom.elf 0300FEEC          # Boom engine
  arm-none-eabi-addr2line -f -e engines/vanilla/build/obj/doom_blob.elf 02FD8CFC       # vanilla
  ```
  Use the ELF that built the `.BIN` on the card (rebuild = new addresses). `.map` files sit next to the ELFs.
* `undefined instruction` in a library function usually means an instruction the CPU does not have (an FPU instruction: see section 4), or that the program counter jumped into data (stack/heap damage: compare with the previous lines of `DOOMERR.TXT`).
* No crash screen but a **camera crash / reboot**: the trap was OFF, not installed (`CPU fault trap: not installed (unknown vector layout)` on a new firmware), or the fault happened in another task.

## 3. Common messages
| Message | Meaning / fix |
|---|---|
| `No IWAD on the card` / `IWAD not found` | no WAD with a name the launcher knows in the root; choose one with CHOOSE WAD ([PLAYING.md](PLAYING.md)) |
| `W_GetNumForName: d_introa not found!` | the file *name* says Doom 1 but it is a Doom II WAD (or the reverse): the name decides the game |
| `R_TextureNumForName: ... not found`, `R_FlatNumForName: ... not found`, `PWAD needs GZDoom?` | a GZDoom/ZDoom mod (PNG graphics, DECORATE, ACS, UDMF): not supported by either engine |
| `Z_Malloc: failed` / `Couldn't realloc lumpinfo` | the level or the WAD set needs more memory than the zone (vanilla 6 MB) or arena (Boom ~7 MB) |
| `IWAD is damaged (truncated or corrupt file)` | re-copy the WAD; for Ultimate DOOM `tools/repair_doom_wad.py` (own copy only) |
| `CheckIWAD: IWAD ... not readable` | an old PrBoom build (its `access()` always failed): rebuild `DOOMBOOM.BIN` from this repository |
| `result=-1` immediately, no `ENTERED` line | ABI mismatch: `doom.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` come from different releases - rebuild and copy all three |
| `audio: OFF` / no sound | volume 0 (VIDEO key), music/effects level 0, firmware not the one the driver was written for (see `DOOMAUD.TXT`: the signature check refuses to run), or the IWAD has no `GENMIDI` lump (music only; the log says `no GENMIDI lump`) |
| game freezes the camera or the picture is garbled | start it from Playback showing a still **photo**: the game borrows the memory that is only idle then ([LIMITATIONS.md](LIMITATIONS.md)) |
| `MPU guard: not enabled (...)` | harmless: the reason is printed (trap off, region 7 in use, ...) |
| no sound only on the Boom engine | delete `prboom.cfg` (PrBoom's own settings: a line `sound_card 0` would switch the sound off) |
| after **many games in one power-on**: DOOM reads / writes no file (the background falls back to the default), then the camera cannot open photos or CHDK modules, the power button does nothing | the firmware has one table of 84 file slots and each game used to leave 4-5 of them taken. The launcher now closes them when the engine returns (`leftover handles closed` in `DOOMLAST.TXT`). If it still happens: remove the battery, and send the `launcher:` lines of `DOOMLAST.TXT` ([history/EXIT-CRASH-AND-FILE-HANDLES.md](history/EXIT-CRASH-AND-FILE-HANDLES.md)) |
| the camera crashes / switches off right after you leave DOOM (`ROMLOG.LOG`: `Task name: CtrlSrv`) | **fixed**: the Boom engine used about 9.3 KB of stack, more than the 8 KB of the CHDK task it was running on, and overwrote the neighbouring Canon task's stack. The engine now runs on a private 64 KB stack (`launcher: engine stack: ... = 65536 N 1`; `N` above 8192 = the old stack would have overflowed). Rebuild `doom.flt` from this tree. If you still see it: make sure `A/DOOMSTK.OFF` is not on the card, and send `ROMLOG.LOG`, the `launcher:` lines of `DOOMLAST.TXT` and the WAD names ([history/EXIT-CRASH-AND-FILE-HANDLES.md](history/EXIT-CRASH-AND-FILE-HANDLES.md)) |
| flicking through photos after DOOM shows **`Incompatible JPEG`** on the photos near the one you started DOOM from | **harmless and temporary**: DOOM most likely overwrote memory Canon's JPEG decoder works in. **Switch the camera off and on** and it is gone; the picture files are not touched. The higher *Settings -> RAM for DOOM* (`DOOMRAM.CFG`) is, the likelier it is: **go back to the recommended default 8 MB** (a small chance remains that large values affect the card in an unforeseen way). [LIMITATIONS.md](LIMITATIONS.md) |
| `chdkptp` / the web bridge hangs or says `no reply from chdkptp` while a game runs | the game gives Canon's PTP task no CPU. Turn on *Settings -> Yield CPU to chdkptp* (reads `DOOMYIELD.CFG`; **OFF by default**), or check that `A/DOOMMBX.OFF` is not on the card. Only one program can use the camera: close other chdkptp windows. [tools/elph135-bridge/README.md](../tools/elph135-bridge/README.md) |
| the game got slower after you turned on *Yield CPU to chdkptp* | expected: the launcher now sleeps 1 ms after every frame. Turn it OFF (immediate, no restart) when you do not use chdkptp; or raise the interval by hand in `DOOMYIELD.CFG` (e.g. `40` = at most 25 sleeps a second, `100` = at most 10, but PTP answers slower) |
| **Quit Game** (DOOM menu / F10) on the Boom engine: SET did nothing or cancelled it, and answering Y on the on-screen keyboard ended at the launcher menu with `DOOM stopped (error)` | two causes, both fixed in the engine: (1) PrBoom's Yes/No questions accept only the letter `y`; SET sends the *use* key (a space there), which means "cancel". The engine now turns the use key into `y` while such a question is on screen. (2) `M_QuitResponse` called libc `exit(0)` - newlib's exit handlers and stdio flush-all inside the blob, which this port avoids everywhere else (`I_SafeExit`, [../engines/prboom/PATCHES.md](../engines/prboom/PATCHES.md)); it now calls `I_SafeExit(0)` like every other leave. **The error itself was not reproduced on a camera** (no log of it): if it still happens after rebuilding `DOOMBOOM.BIN`, send the last block of `A/DOOMERR.TXT` (`DOOM called exit()`? `DOOM crashed: ...`? `result=`?) and `A/DOOMLAST.TXT` |
| a manual save slot (usually the first one or two) contains "LEVEL ..." / "AUTO ..." after you used autosaves, or *Load autosave* loaded a manual slot | an early build wrote and loaded the autosaves with slot numbers 8 / 9, which DOOM wraps to 0 / 1 (3-bit field of the ticcmd). Fixed in the source (vanilla uses hidden slots 6 / 7, Boom 8 / 9 through `G_SaveGameHidden` / `G_LoadGameHidden`); rebuild all three binaries. The overwritten manual saves cannot be recovered; save again over them. [LIMITATIONS.md](LIMITATIONS.md) |

## 4. Build errors
| Error | Cause / fix |
|---|---|
| `elf2flt unknown symbol: '__gnu_thumb1_case_shi'` | a big `switch` became a jump table the CHDK module loader cannot link: the object must be built with `-fno-jump-tables` - the rule in `launcher/modules/Makefile.lines` does it (run `launcher/install.sh` again) |
| `elf2flt unknown symbol: 'osk_draw'` (or any `osk_*`, `ea_*`) | files of **different releases** are mixed in `trunk/modules/games/`: copy the whole `launcher/modules/games/` again (`launcher/install.sh`), delete the objects, rebuild |
| `doom_cb_t has no member named ...` / the build script says the ABI headers differ | `launcher/modules/games/doom_chdk_abi.h` and `engines/vanilla/src/doom_chdk_abi.h` must be identical; they are, in the repository |
| `static declaration of 'strlwr' follows non-static declaration`, `undefined reference to _stat`/`access` | newlib extras: fixed in this repository (`pb_system.c`, `d_deh.c`); you see it only with an older copy |
| an FPU instruction in the image (the PrBoom script prints `WARNING: VFP instructions ...` with the function name) | the xPack `softfp` libm/libc contain FPU instructions the ARM946E-S cannot run. `pb_math.c` replaces `sqrt` / `atan2`; for any other function add a software version |
| `make` does not rebuild after you changed a header | delete `modules/.o/gui_doom.o`, `doom.elf`, `doom.flt` (dependency lines in `Makefile.lines` cover the known headers) |
| scripts fail with `^M` / `bad interpreter` / `permission denied` | the tree was checked out on Windows: use WSL, keep LF line endings (`.gitattributes`), `chmod +x` the scripts |

## 5. If it is a new bug - what to attach
`A/DOOMERR.TXT` (last block, or all), `A/DOOMLAST.TXT` (with its `launcher:` lines), the camera model and firmware, CHDK version, which engine, the WAD/PWAD names and sizes (not the files), what you pressed, which of the optional files are on the card (`DOOMRAM.CFG`, `DOOMSTK.OFF`, `DOOMCACHE.OFF`). For a crash also the `addr2line` result; if the *camera* crashed, `ROMLOG.LOG`.
**Never attach WADs or firmware dumps.**
