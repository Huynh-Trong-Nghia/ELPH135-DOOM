# Images in the documentation

Photos taken by the maintainer on his Canon ELPH 135 (2026-12-19). They show **the launcher's own menus** and **DOOM II / Ultimate DOOM running on the camera**.

**DOOM game content (c) id Software / ZeniMax; DOOM is their trademark. The pictures are here only to show this project working. No WAD and no game file is included, and the pictures are not a way to obtain the game.** If a rights holder objects, they will be removed. The policy and its limits are rule 1b of [../PUBLISHING-CHECKLIST.md](../PUBLISHING-CHECKLIST.md).

| File | What it shows |
|---|---|
| `launcher-front-end-menu.jpg` | The launcher's front-end menu: *Start game [BOOM]*, a chosen IWAD, a PWAD and its paired DEH file; the checker warns that this PWAD uses DECORATE / PNG features of GZDoom (it could still run) and has ExMy maps. Clock, date and battery at the top. |
| `launcher-choose-wad.jpg` | The same menu with *Choose WAD* selected: *Ready: no compatibility problem found* for a plain `DOOM2.WAD`. |
| `doom2-menu.jpg` | DOOM II's main menu on the camera's screen. |
| `doom2-gameplay.jpg` | DOOM II in a level on the camera (Boom engine). |
| `ultimate-doom-menu.jpg` | Ultimate DOOM's main menu on the camera's screen. |
| `ultimate-doom-gameplay.jpg` | Ultimate DOOM in a level on the camera. |

## Rules for adding a photo
1. Only this project's screens and **DOOM II / Ultimate DOOM** as run by this project. **No third-party mod or PWAD content** (a photo of a PWAD such as D4V is not included: its authors were not asked), no extracted game assets.
2. Resize to about 1000 px wide, JPEG, about 150 KB or less.
3. **Strip the metadata**: a phone photo can carry a GPS position and the device name. Saving again with Pillow (`Image.open(f).convert('RGB').save(out, 'JPEG', quality=82)`, no `exif=`) or `exiftool -all=` removes it.
4. Check the picture for anything private, add a row above, and use it from the README with a relative path.
5. `.gitignore` allows `*.jpg` in this folder only.
