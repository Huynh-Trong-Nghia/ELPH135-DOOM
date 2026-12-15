# DEHACKED support

These files are copies of Chocolate Doom 2.3.0's DEHACKED implementation (one change: `deh_io.c` line 123 reads `lumpinfo[lumpnum].name`, doomgeneric stores `lumpinfo` as an array of structs)
(`src/deh_*.c`, `src/deh_*.h`, `src/doom/deh_*.c`; https://github.com/chocolate-doom/chocolate-doom, tag `chocolate-doom-2.3.0`),
(C) 2005-2014 Simon Howard and contributors, GPL-2.0-or-later.

The doomgeneric engine this port is built on is a Chocolate Doom derivative that already contains every call into this code, but upstream doomgeneric
compiles it out (`#undef FEATURE_DEHACKED`) and does not ship the files. `fetch-doomgeneric.sh` flips that switch after fetching the engine and `build-blob.sh`
copies these files next to the engine sources before compiling.

What it gives the port: `.deh` / `.bex` patches (Thing, Frame, Sprite, Sound, Ammo, Weapon, Pointer, Text, Misc, Cheat, BEX `[STRINGS]` `[CODEPTR]` `[PARS]`), and DEHACKED
lumps inside WADs. Patches come from `-deh` (see `A/DOOMDEH.CFG` and the automatic `<pwad name>.deh/.bex` pairing in `doomgeneric_chdk.c`) and from `DEHACKED` lumps of the loaded WADs.
