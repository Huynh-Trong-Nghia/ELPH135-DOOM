# The pause menu (PLAYBACK): Settings, Cheats, Remap keys, Sound, Performance

Code: `launcher/modules/games/doom_menu_glue.h` (all the logic, tested on a PC) + the drawing and CHDK glue in `gui_doom.c`. Tests: `launcher/tests/menu_test.c` (`launcher/tests/run.sh menu`).
For the player's view see [../PLAYING.md](../PLAYING.md); the menu *before* the game (WAD / PWAD / DEH choice) is the front-end menu (`doom_fe_glue.h`, `doom_select.h`, `doom_wadcheck.h`).

## Structure
```
Resume game
Cheats
On-screen keyboard
Settings
 |- Remap keys      >  16 actions, key / hold time per action
 |- Sound settings  >  speaker volume, effects level, music level, test sound
 |- Performance settings > Detail (vanilla), Display FAST 2x / FULL, Music LIGHT / FULL, FPS counter
 |- Timed autosave: OFF / 2 / 5 / 10 / 15 min
 |- Level-start save: ON / OFF
 |- CPU fault trap: ON / OFF           (DOOMSYS.CFG)  applied when DOOM starts
 |- MPU guard: OFF / TOP of arena / after .bss  (DOOMSYS.CFG)  applied when DOOM starts
 |- RAM for DOOM: 8 ... 40 MB           (DOOMRAM.CFG)  applied when DOOM starts
 |- Yield CPU to chdkptp: OFF / ON      (DOOMYIELD.CFG)  applied at once; ON asks first (warning screen)
 `- Back
Load autosave           the two hidden autosave slots (level start, timed); each load asks first
Exit to DOOM menu        asks first
Exit to Games menu       asks first
```
**PLAYBACK** (default, changeable) opens it; the game is frozen while it is open (game time is paused, nothing "catches up" afterwards); music keeps playing. UP/DOWN move, LEFT/RIGHT change a value (hold = auto-repeat),
SET selects / toggles / cycles, **MENU goes back one level** (closes from the top). Pressing the open-menu key again closes it from any screen. Sub-screens return to *their* row in Settings; *Back* and MENU in Settings return to the main menu on the Settings row.

### Settings rows
| Row | Values | Stored in | Notes |
|---|---|---|---|
| Timed autosave | OFF, every 2 / 5 / 10 / 15 min | `DOOMAUTO.CFG` | game minutes; saved in a **hidden slot** ("AUTO ..."; vanilla 7, Boom 9), not in a slot of the Load / Save screens |
| Level-start save | ON / OFF | `DOOMAUTO.CFG` | one second after a level starts; a **hidden slot** ("LEVEL ..."; vanilla 6, Boom 8) |
| CPU fault trap | ON (default) / OFF | `DOOMSYS.CFG` (`TRAP=ON/OFF`) | passed to the blob in the ABI field `sys_trap_off`; read once at start |
| MPU guard | OFF (default) / TOP of arena / after .bss | `DOOMSYS.CFG` (`GUARD=OFF/TOP/LOW`) | field `sys_guard_mode`; it needs the trap (the row says `(needs trap)` if the trap is OFF) |
| RAM for DOOM | 8 ... 40 MB, 1 MB steps, wraps (default 8) | `DOOMRAM.CFG` (one decimal number) | `launch()` reads it at the next start (`ram_cfg()` -> `ramcfg_parse`, [../ARCHITECTURE.md](../ARCHITECTURE.md)). The row shows the chosen value, `(next start)` while it differs from the running game, `(experimental)` above 23 MB; going above 23 MB says `Over 23 MB: Playback may glitch` (see `Incompatible JPEG`, [../LIMITATIONS.md](../LIMITATIONS.md)) |
| Yield CPU to chdkptp | OFF (default) / ON (1 ms) | `DOOMYIELD.CFG` (decimal ms, `0` = OFF) | applied **at once** through `DMN_SET_YIELD`: the launcher sleeps 1 ms from `cb_draw()` at most every N ms (N = 1: after every frame; the camera's tick has a 10 ms resolution, so two frames inside one tick sleep once) so Canon's PTP task can run. OFF -> ON goes through the **YIELD CPU TO CHDKPTP?** screen; ON -> OFF is immediate. A value other than 40 written by hand is kept and shown (`ON (100 ms)`) |
The two safety rows only say "Takes effect when DOOM starts": the blob reads them once. A damaged `DOOMSYS.CFG` keeps the safe defaults (trap on, guard off). Details: [MPU-GUARD.md](MPU-GUARD.md).

### The "Yield CPU to chdkptp" warning screen

Reached only by choosing the row while it is OFF (state `S_YIELD` in `doom_menu_glue.h`). Six lines of warning (it can slow the game down; what it is for; keep it OFF if you do not use chdkptp) and two choices:
`No - keep it OFF` (the cursor starts here, so a stray SET never enables it; MENU also means No) and `Yes - turn it ON`. Yes sets the interval (1 ms = after every frame, or the value kept from `DOOMYIELD.CFG`), applies it at once and saves it; No changes and writes nothing. Tests: `launcher/tests/menu_test.c`, `t_ram_yield()`.

### Remap keys
16 actions: Move forward / backward, Turn left / right, Strafe left / right, Fire, Use/open/OK (also sends Enter), Run, DOOM menu (Esc), Next / Previous weapon (tap actions, unassigned), **Open this menu** (default PLAYBACK),
**Volume** 5-4-3-2-1-0 (default VIDEO), **Automap (Tab)** (unassigned) and **On-screen keyboard** (default SET held 1 s). Physical keys: UP DOWN LEFT RIGHT SET MENU SHUTTER-HALF SHUTTER-FULL ZOOM-IN ZOOM-OUT PLAYBACK HELP VIDEO.
* SET on an action, then press the new key within 6 s (no press = cancelled). RIGHT clears an action. LEFT on the row cycles the hold time: instant / 0.5 / 0.75 / 1 / 1.25 / 1.5 / 1.75 / 2 / 3 / 5 s; one key can carry a short action and a long-hold action (a short action then fires on release).
  "Reset all to defaults" restores everything.
* A key already used by another action is **taken from it** (that action becomes unassigned, you are told). The key of **"Open this menu" is protected** (and the volume key); you can never lock yourself out.
* CHDK's own ALT button (Playback or Help, as configured in CHDK) is marked `(CHDK ALT!)`: CHDK may swallow it or leave the game; "Open this menu" moves to HELP automatically when PLAYBACK is the ALT button.
* Saved on close in `A/DOOMKEYS.CFG` (`FIRE=SHUTTER-FULL`, `MENU=PLAYBACK`, `OSK=SET@1000`, `FWD=NONE` ...). A damaged file cannot lock you out: unknown names are ignored, duplicates resolved, the menu key restored. Actions missing from an older file get their defaults.
* Hard exit is always **hold MENU 1.2 s** (fixed, independent of the mapping).

### Cheats
Typed into the game as key presses, so the engine's own cheat parser does the work (nothing is patched; the game prints its usual message): IDDQD, IDKFA, IDFA, IDSPISPOPD (no clip, Doom 1), IDDT (automap), chainsaw, berserk, invulnerability, invisibility, radiation suit, light amp, computer map, **level warp** (IDCLEV, episode 1-4, map 1-9).
Most toggle (send again to switch off). They only act inside a level. Typing takes about a second.

### Sound settings
Speaker volume 0-5 (5 = maximum, the camera's hardware level, applied live, plays a test sound, 0 = amplifier off), effects level and music level 0-10 (multiplied on top of the engine's own sliders; music level 0 stops the music and lets the stream and amplifier shut down),
test sound. Levels in `DOOMSND.CFG`, speaker volume in `DOOMVOL.CFG`. The VIDEO key (volume action) still works in the game and plays a test sound.

## How it works
* `dmn_getkey()` is the engines' key callback: physical key bits (`DMN_KEYS()`) -> edge detection per action -> DOOM key events. Hold actions press/release; tap actions press now and release next frame (the engines only see a key that stays down across a tic boundary); launcher actions open the menu, the keyboard, or cycle the volume.
* The menu is a **modal loop inside that callback** (`dmn_menu_modal`): the blob cannot run, so the game is frozen for free. `cb_ticks()` subtracts the time spent there; audio keeps being pumped so music continues. The panel is drawn into the YUV viewport; the frozen game frame is repainted under it, only when the content changed.
* On opening, every held DOOM key is released (no stuck keys). **On closing, keys still held count as already seen** - otherwise the key that closed the menu would reopen it, or send Esc / "use" into the game.
* ABI (`doom_chdk_abi.h`, v11 `0xD00D000B`): `snd_sfx_scale`, `snd_music_scale` (launcher -> mixer), `snd_blip` (blob -> launcher: play a test sound), `sys_trap_off`, `sys_guard_mode` (launcher -> blob, read once), and since v11 `load_request` (launcher -> blob: 1 = load the level-start save, 2 = the timed one) and `autosave_desc[2][24]` (blob -> launcher: what the two hidden slots contain).
  Next/previous weapon: the vanilla blob binds `key_nextweapon = ']'`, `key_prevweapon = '['`; the Boom engine has no such keys, so `g_game.c` (patched, see `engines/prboom/PATCHES.md`) turns `]` / `[` into a weapon change.
* The on-screen keyboard (`doom_osk.h`) takes over the camera keys while it is open; its drawing is composited into the converted rows of the game picture ([KEYBOARD.md](KEYBOARD.md)).

## Verification
Logic: 178 checks in `launcher/tests/menu_test.c` (menu structure, remap, hold times, settings, persistence, keyboard) under ASan/UBSan. What was and was not seen on a camera: [../LIMITATIONS.md](../LIMITATIONS.md).

### Load autosave (hidden slots)
Autosaves no longer use DOOM's own save slots: the **level-start save** and the **timed autosave** go to two hidden slots: **vanilla 6 and 7, Boom 8 and 9**. The Load / Save screens show slots 0..5 (vanilla) or 0..7 (Boom), so every manual slot stays free. (Why not 8 / 9 on both: a save request travels in a 3-bit field of the ticcmd, so the vanilla engine can only address 0..7 - a first version used 8 / 9 and the autosaves landed on manual slots 1 and 2 of both engines; the Boom engine now saves with `G_SaveGameHidden()` and loads with `G_LoadGameHidden()`, which do not have the limit - `G_LoadGame()` wraps the slot too: the first test showed "Load autosave" loading manual slot 1. The vanilla engine loads by file name, which carries no slot number.) the files carry the same WAD-set tag as other saves, so a save of another WAD set is never offered.
The main-menu row **Load autosave** opens a screen with two rows, `Level-start save: LEVEL MAP05` and `Timed autosave:   AUTO MAP05` (`(none)` when there is no file of this WAD set); the text is the description the engine reads back from the files (`doom_cb_t.autosave_desc`, ABI v11). SET on a row with a save asks **Yes, load it / No** (loading throws away the progress since the last save); Yes sets `doom_cb_t.load_request` (1 = level start, 2 = timed), closes the menu, and the engine loads the file at its next frame (`autosave_watch()` in both engines) or shows `NO AUTOSAVE` if the file vanished. State `S_AUTOLOAD` in `doom_menu_glue.h`; tests: `menu_test.c`, `t_autoload()`.

### Rows that do not apply to the running engine (dim rows)
The launcher knows which engine is running (`g_engine`, `DMN_ENGINE()`), and the menu draws a row **dim** (grey text, `DMN_UI_ROW_DIM`) when that engine ignores it; the row's text also says so. The check is `dmn_row_dim()` in `doom_menu_glue.h`:
| Row | Vanilla (`DOOM.BIN`) | Boom (`DOOMBOOM.BIN`) | Why |
|---|---|---|---|
| Performance > **Detail** | normal | **dim**, text `(vanilla engine only)` | the Boom engine has no low-detail mode (`perf_detail_low` is read only by `doomgeneric_chdk.c`) |
| Settings > **RAM for DOOM** | **dim**, text `(Boom engine only)` | normal | the vanilla engine keeps its fixed 6 MB zone |
Every other row applies to both engines (checked in the sources: music LIGHT, FPS counter, the sound levels, autosaves, trap / guard and the CPU yield are used by both `pb_*.c` and `doomgeneric_chdk.c`; *Display* is done by the launcher). A dim row can still be changed - the files are shared, so the value is used the next time the other engine runs - and the footer says `Saved - used by the vanilla / Boom engine only`. Test: `menu_test.c`, `t_dim()`. **CAM:** on both engines the two rows are dimmed correctly and the text is readable (grey levels `0x60` normal, `0x98` selected).
