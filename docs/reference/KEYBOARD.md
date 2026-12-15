# On-screen QWERTY keyboard (both engines)

A full keyboard drawn over the game picture, for everything the camera's few keys cannot do: type cheats, name a savegame, F-keys (F11 = gamma,
F2 save, F3 load ...), Tab, Pause, Ctrl/Shift/Alt combinations. The layout follows the 6 rows of `Qwerty.svg`: function row, number row, QWERTY, ASDF, ZXCV, Space + navigation.

## Opening and closing
* **Hold SET for 1 s** (default). A short SET press is still Use / OK (it fires when you release the key).
* **Remappable:** pause menu -> *Settings* -> *Remap keys* -> **On-screen keyboard**: any camera key, any hold time (instant .. 5 s). The saved line in `A/DOOMKEYS.CFG` is `OSK=SET@1000` (`OSK=NONE` = off).
* **From the menu:** pause menu (PLAYBACK) -> **On-screen keyboard** (third row of the main menu).
* **Close:** MENU (short press; holding MENU for 1.2 s is still "quit"), or the same key / hold that opened it - except when that key is one of the keys used inside the keyboard (arrows, SET, MENU, shutter).

## Using it
| camera key | in the keyboard |
|---|---|
| arrows | move the cursor (auto-repeat); up/down keep the column |
| SET | press the highlighted key |
| SHUTTER HALF | Backspace |
| SHUTTER FULL | Enter |
| MENU | close |

* **Shift / Ctrl / Alt are sticky:** SET on them lights them green; they go down with the NEXT key you press and are released with it.
* While the keyboard is open the game does not see the camera keys (anything held - walking, firing - is released when it opens) but the game keeps running. Use the **Pau** key to pause.
* Keys are sent as DOOM key codes, identical for DOOM.BIN and DOOMBOOM.BIN: ASCII for letters/digits/symbols, arrows 0xAC-0xAF, Esc 27, Enter 13, Tab 9, Backspace 127, F1-F10 0xBB-0xC4, F11/F12 0xD7/0xD8, Shift 0xB6, Ctrl 0x9D, Alt 0xB8, Pause 0xFF, Home/End/PgUp/PgDn/Ins/Del 0xC7/0xCF/0xC9/0xD1/0xD2/0xD3.

## Known cost
**CAM (owner's measurement):** while the keyboard is open the frame rate drops by **more than 60 %**; closing it restores the speed. Probable cause (the owner's hypothesis, **not measured**): the keyboard is drawn by the same CPU that runs DOOM - it is composited into every converted row of every frame (see *Drawing* below) - so the game gets less time per frame.

## Installing
It is part of the launcher `doom.flt` (not of the engine blobs): `launcher/install.sh <trunk>` copies `doom_osk.h` with the other launcher sources and adds the dependency to `modules/Makefile`. Rebuild `doom.flt` only; delete the old objects first ([../INSTALL.md](../INSTALL.md)).
**Always copy ALL launcher files of a release together** - a mix of an old `gui_doom.c` with a new `doom_osk.h` ends in `elf2flt unknown symbol: 'osk_draw'`.

## Drawing (why it does not flicker)
The viewport is the buffer the display is scanning while the launcher writes into it. Drawing the game picture and then the keyboard over it wrote every keyboard pixel twice per frame and
the panel flickered. Now `render_fb()` composites the keyboard into the scratch row it has just converted from the game picture (dimmed game + keys + labels, `osk_compose_row()` in doom_osk.h)
and copies that row to the viewport once, like every other row: each pixel is written ONCE per frame. The panel is redrawn with every game frame (cursor moves show at the next frame).
