# How to play

Vietnamese: [vi/HUONG-DAN-CHOI.md](vi/HUONG-DAN-CHOI.md). Installation: [INSTALL.md](INSTALL.md). If something fails: [TROUBLESHOOTING.md](TROUBLESHOOTING.md).

## 1. Starting
Camera in **Playback showing a still photo** (not a video) -> CHDK ALT mode -> **Games -> DOOM**. The launcher opens its own menu *before* the game ("DOOM menu"): clock, date and battery at the top.

### The DOOM menu (before the game)
| Item | What it does |
|---|---|
| **START GAME** | starts the game with the files listed under the other items. Greyed out, with the reason shown, if the file check found a fatal problem. **Press VIDEO on this row to switch the engine**: `START GAME` = vanilla DOOM, `START GAME [BOOM]` = Boom/MBF (PrBoom). Remembered in `DOOMENG.CFG`. |
| **CHOOSE WAD** | CHDK's file browser: pick the IWAD (`DOOM2.WAD`, `DOOM.WAD`...). Shown as `(auto)` or `(chosen)`. LEFT forgets the choice. |
| **CHOOSE PWAD** | pick a patch WAD (maps, mods), loaded on top of the IWAD |
| **CHOOSE DEH** | pick a DEHACKED patch (`.deh` / `.bex`); `(paired)` = `NAME.DEH` next to the PWAD was found automatically |
| **EXIT** (or MENU) | back to CHDK's Games menu |

Every time the selection changes the launcher checks the files and prints a verdict at the bottom: *Ready*, a warning, or the reason it cannot start (`PWAD has MAPxx maps: use DOOM2.WAD as the IWAD`, `PWAD needs GZDoom, cannot run`, `IWAD is damaged`...). After an engine error you come back here and the error is printed (`Last run stopped: ...`).
A custom background: `python3 tools/make_menu_bg.py picture.jpg` -> `DOOMBG.BIN` in the card root (only use pictures you have the right to use).

### Which engine?
| | Vanilla (`DOOM.BIN`) | Boom / MBF (`DOOMBOOM.BIN`) |
|---|---|---|
| levels | vanilla / limit-removing | **plus Boom 2.02 / MBF** (e.g. BTSX) |
| DEHACKED | yes | yes (also BEX) |
| load time of DOOM II | several seconds | about 1 s |
| *Detail: LOW* (performance setting) | yes | no (vanilla only) |
| sound and music | yes | yes |
| both | save games, autosaves, keyboard, remapping, cheats menu | |

Neither runs **GZDoom/ZDoom mods** (DECORATE, ACS, UDMF, PNG graphics): the checker says so before you start.

## 2. Default controls
| Camera key | Action | | Camera key | Action |
|---|---|---|---|---|
| UP / DOWN | forward / back | | SHUTTER FULL | fire |
| ZOOM-OUT / ZOOM-IN | turn left / right | | SHUTTER HALF | run |
| LEFT / RIGHT | strafe left / right | | MENU | Esc (DOOM's own menu); **hold 1.2 s = leave the game** |
| SET | use / open / OK (also sends Enter in menus) | | PLAYBACK | **pause menu** |
| **SET, hold 1 s** | **on-screen keyboard** | | VIDEO | speaker volume 5...0 |
| *unassigned* | next / previous weapon, automap (Tab) | | HELP | free |

All of it can be changed: **pause menu -> Settings -> Remap keys** (one key can carry a short action and a long-hold action, e.g. SET = use, SET held = keyboard).
**CHDK's ALT button leaves the game at once** (Playback or Help, as you configured CHDK). Because it is Playback by default, the launcher moves the pause-menu key to HELP automatically when that is the case and tells you once.
*Next weapon* / *Previous weapon* are unassigned by default (by design: the camera has no spare key). They are **tap actions of the launcher**: when you press the key you gave them, the launcher sends the character `]` (next) or `[` (previous) to the engine, and what happens next depends on the engine - the **vanilla** engine binds those two characters to its own weapon-cycle keys (`doomgeneric_chdk.c`); the **Boom** engine (PrBoom 2.5.0) has no such keys, so `g_game.c` is patched to turn them into a weapon change ([../engines/prboom/PATCHES.md](../engines/prboom/PATCHES.md)). Camera status: **CAM on both engines**. Give the actions a key you do not need in Remap keys (for example HELP, or a long hold of another key), or select weapons with the number keys of the on-screen keyboard (1-7).

## 3. The pause menu (PLAYBACK)
The game is frozen while it is open; music keeps playing. UP/DOWN move, SET selects, LEFT/RIGHT change values, MENU goes back (closes from the top level).
```
Resume game
Cheats                  IDDQD, IDKFA, IDFA, no clip, automap, chainsaw, berserk, invulnerable, invisible, suit, light amp, map, level warp
On-screen keyboard      opens the keyboard (section 4)
Settings  >             Remap keys > · Sound settings > · Performance settings >
                        Timed autosave: OFF / 2 / 5 / 10 / 15 min     Level-start save: ON / OFF
                        CPU fault trap: ON / OFF                       MPU guard: OFF / TOP of arena / after .bss
                        RAM for DOOM: 8 ... 40 MB                      Yield CPU to chdkptp: OFF / ON (asks first)
                        Back
Load autosave           load the level-start save or the timed autosave (hidden slots) - asks first
Exit to DOOM menu       back to the DOOM menu (choose other files) - asks first
Exit to Games menu      leave to CHDK - asks first
```
* **Remap keys** - SET on an action, press the new key within 6 s. RIGHT clears an action. **LEFT cycles a hold time** (instant, 0.5 ... 5 s). A key used by another action is taken from it; the key of "Open this menu" cannot be taken (you cannot lock yourself out). Saved in `DOOMKEYS.CFG`.
* **Sound settings** - speaker volume 0-5 (0 = amplifier off), effects level 0-10, music level 0-10, test sound. Saved in `DOOMSND.CFG`. The VIDEO key still changes the speaker volume in the game.
* **Performance settings** - *Detail* LOW/HIGH (vanilla only), *Display* FAST 2x (half the pixels, black bars) / FULL width, *Music* LIGHT (5 voices) / FULL (9 voices), *FPS counter*. Saved in `DOOMPERF.CFG`.
  **Rows that do nothing for the engine you are running are drawn dim** (grey) and their text says so: *Detail* on the Boom engine (`(vanilla engine only)`) and *RAM for DOOM* on the vanilla engine (`(Boom engine only)`). You can still change a dim row; the value is saved for the other engine and the footer says so.
* **Timed autosave** - every N minutes of game time into a **hidden slot** ("AUTO ..."; vanilla slot 7, Boom slot 9); **Level-start save** - one second after every level starts into another hidden slot ("LEVEL ..."; vanilla 6, Boom 8). Only when it is safe (in a level, alive, not paused, menu closed). The Load / Save screens of DOOM do **not** show these two slots, so all of their manual slots (6 on the vanilla engine, 8 on Boom) stay free: load them from **pause menu -> Load autosave**. `DOOMAUTO.CFG`.
* **CPU fault trap / MPU guard** - safety switches, applied the next time DOOM starts: [reference/MPU-GUARD.md](reference/MPU-GUARD.md). Leave the trap ON. `DOOMSYS.CFG`.
* **RAM for DOOM** - **recommended: leave it at the default 8 MB.** How many MB of RAM, counted from the start of Canon's raw buffer, the game may use: **8 ... 40, default 8**. LEFT / RIGHT / SET change it in 1 MB steps (it wraps). Stored in `DOOMRAM.CFG` and applied **the next time DOOM starts**; the row says `(next start)` until then, and `(experimental)` above 23 MB. More RAM helps only the Boom engine and only for big WADs; the vanilla engine ignores it (fixed 6 MB zone). Up to **23 MB** the game stays inside the Canon buffer it already uses; **24 ... 40 MB is experimental**. See also section 6.
  > **Note - photos in Playback after DOOM.** The higher the value, the more likely it is that after you leave DOOM the photos around the one you started DOOM from show **`Incompatible JPEG`** when you flick through them (DOOM has most likely overwritten memory that Canon's JPEG decoder uses). It is **temporary**: switch the camera off and on and the photos display again. The picture files on the card are never touched. If it bothers you, lower the value (or leave it at 8). 23 MB is what the heaviest PWADs need and it only affects those picture headers temporarily, but a small chance remains that a large value affects the memory card in a way nobody has foreseen - so **use more than 8 MB only for a WAD that really needs it, and go back to 8 afterwards.** More: [TROUBLESHOOTING.md](TROUBLESHOOTING.md), [LIMITATIONS.md](LIMITATIONS.md).
* **Yield CPU to chdkptp: OFF / ON** - **OFF by default.** It lets a PC running `chdkptp` (or the WiFi/web bridge in [`tools/elph135-bridge`](../tools/elph135-bridge/README.md)) talk to the camera **while a game is running**. DOOM runs inside CHDK's `SpyTask`; Canon's USB/PTP task has a lower priority and gets the CPU only when `SpyTask` sleeps, so without sleeps `chdkptp` hangs as soon as the game loop starts. ON makes the launcher sleep 1 ms after every frame (a short pause from the frame callback). It takes effect **at once** (no restart) and is stored in `DOOMYIELD.CFG` (`0` = OFF; you may put any value 1 ... 999 ms there by hand, the menu itself uses 1 = after every frame).
  Choosing ON opens a **warning screen** and asks for confirmation: **No - keep it OFF** (the cursor starts here; MENU also means No) or **Yes - turn it ON**. Turning it OFF again needs no confirmation.
  > **Warning - this can reduce game performance.** Every pause takes time away from the game (one sleep per frame), so the frame rate can drop, most on busy levels. Keep it OFF unless you really are using chdkptp or the bridge during play. The remote-control mailbox itself ([reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md)) costs nothing while nobody is connected.

**Quit Game (DOOM's own menu / F10) and other Yes-No questions.** On the Boom engine **SET (the "use" key) answers Yes** while a question is on screen, as does Y on the on-screen keyboard; MENU / Esc and N answer No. (Before, SET cancelled Quit Game because PrBoom only accepts the letter Y.) After Yes the game returns to the DOOM menu; if it ever shows `DOOM stopped (error)` instead, send `A/DOOMERR.TXT` ([TROUBLESHOOTING.md](TROUBLESHOOTING.md)).

## 4. The on-screen keyboard
**Hold SET 1 s** (or pause menu -> *On-screen keyboard*). A QWERTY panel covers the lower half of the screen; the game keeps running behind it.
| Camera key | In the keyboard |
|---|---|
| arrows | move the cursor (auto-repeat) |
| SET | type the highlighted key |
| SHUTTER HALF / FULL | Backspace / Enter |
| MENU (short press) | close |
Shift, Ctrl and Alt are **sticky**: SET lights them green and they go with the next key only. Function row F1-F12 (F2 save, F3 load, F11 gamma), Esc, Tab, Pause, Ins/Del/Home/End/PgUp/PgDn, arrows.
The key that opens it can be changed in Remap keys (action *On-screen keyboard*). More: [reference/KEYBOARD.md](reference/KEYBOARD.md).

## 5. Game files
* **IWAD**: `DOOM2.WAD`, `DOOM.WAD`, `DOOM1.WAD` (shareware), `PLUTONIA.WAD`, `TNT.WAD`, Freedoom (`FREEDOOM2.WAD`/`FREEDOOM1.WAD`, untested). **The file name decides which game the engine thinks it is**: a Doom II WAD renamed `DOOM1.WAD` stops with `d_introa not found`. Without a choice the first existing of those names in the card root is used (`DOOMWAD.CFG` otherwise).
* **PWAD**: up to 4, `DOOMPWAD.CFG`. Check on a PC first: `python3 tools/check_pwad.py MYMAP.WAD --iwad DOOM2.WAD`. A PWAD must belong to its IWAD (a Doom II map pack needs `DOOM2.WAD`). Big map packs can run out of the 6 MB zone (vanilla) or the ~7 MB arena (Boom) - see [LIMITATIONS.md](LIMITATIONS.md).
* **DEHACKED**: `NAME.DEH` / `NAME.BEX` beside `NAME.WAD` are loaded automatically; others via CHOOSE DEH (`DOOMDEH.CFG`, up to 6; `NONE` = off).
* A damaged *Ultimate Doom* file can be repaired with `tools/repair_doom_wad.py` (own copy only). WADs are copyrighted: they are not part of this repository.

## 6. Boom engine notes
* Settings are saved in `prboom.cfg` in the card root when you leave normally (delete it to reset). Default gamma is 0 (original brightness); **F11** on the keyboard cycles gamma 0-4.
* Next/previous weapon on this engine come from the patch described in section 2 (**CAM**); the order is: fist, chainsaw, pistol, shotgun, super shotgun, chaingun, rockets, plasma, BFG, skipping weapons you do not have or cannot fire.
* Sound: effects and FM music from `GENMIDI`. MIDI music lumps of some PWADs stay silent; stereo panning and pitch changes are not applied.
* The first start of a level may take a few seconds longer while the translucency table `tranmap.dat` is built (then cached).
* **More memory for big WADs (advanced):** the Boom engine's arena is ~7 MB by default. A file `DOOMRAM.CFG` in the card root with a number (8..40) gives the game that many MB of RAM, counted from the start of the raw buffer: `16` gives an arena of about 15 MB. The log line `RAM slice N MB` and `arena_used / free / peak` in `A/DOOMLAST.TXT` show what you got and what the WAD really needed.
  Up to 23 MB is inside the Canon buffer the game already uses; 24..40 is experimental. You can set the number without editing a file: **pause menu -> Settings -> RAM for DOOM** writes `DOOMRAM.CFG` for you (applied at the next start). Large values can make photos show `Incompatible JPEG` after DOOM until you power-cycle the camera (harmless, see the note in section 3). **Test the memory first** with RAM MAP's *Arm RANGE* and a long session ([reference/RAMMAP.md](reference/RAMMAP.md)); the vanilla engine ignores the setting (fixed 6 MB zone).

## 7. Tips
* Use a **spare SD card**; keep a copy of your WADs elsewhere.
* Battery: the speaker and the FM music cost CPU. *Performance -> Music: LIGHT* and *Display: FAST 2x* help on a weak frame rate.
* Something odd? Look at `A/DOOMERR.TXT` and `A/DOOMLAST.TXT`: [TROUBLESHOOTING.md](TROUBLESHOOTING.md). The old crash right after leaving the launcher with some Boom WADs is fixed (the engine overflowed CHDK's small task stack; it now runs on a private 64 KB stack). One cosmetic quirk is left: after DOOM, photos near the one you started from can show `Incompatible JPEG` until the camera is switched off and on - [LIMITATIONS.md](LIMITATIONS.md).

## 8. Playing from a PC or phone (chdkptp bridge)
Optional. With **Settings -> Yield CPU to chdkptp: ON** (read the warning in section 3 first) a PC can press keys and, since the video step, watch the game picture through a small RAM mailbox the launcher keeps while a game runs ([reference/PTP-MAILBOX.md](reference/PTP-MAILBOX.md)).
The ready-made front end is [`tools/elph135-bridge`](../tools/elph135-bridge/README.md): `bridge.py` starts `chdkptp`, serves a web page (touch buttons or keyboard, live picture) on your network and keeps the camera safe if the link drops (keys are released after 1.5 s without the page, after 3 s by the launcher's own watchdog). Start a game first, then the bridge. `A/DOOMMBX.OFF` (empty file) removes the mailbox completely.
**Status:** **CAM** - remote keys, events, the 8-bit video snapshot and the web page with live video were all tested on the camera and work; PC tests with a fake memory and a simulator exist as well ([LIMITATIONS.md](LIMITATIONS.md)).

## 9. Things to know (seen on the camera)
* **The on-screen keyboard slows the game down a lot** (the frame rate falls by more than 60 % while it is open); close it and the speed returns. Probable cause (the owner's hypothesis, **not measured**): drawing the keyboard takes CPU time away from DOOM.
* **CHDK's ALT button** leaves DOOM at once, except while the launcher is still starting the engine and loading the IWAD (it is not looked at then, so the game only stops when loading ends). Pressed in the front-end menu (before a game) it also leaves, but without the `DOOM EXITED` message you get when leaving from a game.
* **Cheats menu:** it works, but a PWAD that changes the cheat codes can make the menu's entries stop working; type that PWAD's own code on the on-screen keyboard instead.
* **Clock, date and battery** are shown in the menus; their layout is still going to be reworked.
* **`Incompatible JPEG`** on photos after DOOM and the **RAM recommendation (8 MB)** - see the RAM for DOOM note in section 3.
