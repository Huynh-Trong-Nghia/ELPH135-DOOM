---
name: Bug report
about: Something crashes, looks wrong or does not work on the camera
labels: bug
---

**Camera / firmware:** (e.g. IXUS 145, 1.00c - other models are not supported yet)
**CHDK version / build:**
**Release or commit of this project:**
**Engine:** vanilla (`DOOM.BIN`) / Boom (`DOOMBOOM.BIN`)
**IWAD / PWAD / DEH names and sizes (do NOT attach WADs):**

**What happened / what you expected:**

**Steps:**

**Logs** (card root; paste the last block of `A/DOOMERR.TXT`, attach the files):
- `A/DOOMERR.TXT`
- `A/DOOMLAST.TXT` (with its `launcher:` lines)
- `ROMLOG.LOG` (only if the *camera* crashed or switched off)
- which of `DOOMRAM.CFG`, `DOOMYIELD.CFG`, `DOOMMBX.OFF`, `DOOMSTK.OFF`, `DOOMCACHE.OFF` are on the card
- `A/DOOMAUD.TXT` (sound problems)
- for a crash: output of `arm-none-eabi-addr2line -f -e <the .elf that built your .BIN> <PC>`

**Settings that may matter:** Settings -> CPU fault trap / MPU guard, performance options, keys remapped?
