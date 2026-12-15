# v0.9.0-beta - prebuilt files (public beta)

| File | What | Goes to |
|---|---|---|
| `doom.flt` | the launcher module | `A/CHDK/MODULES/` |
| `ramtest.flt` | RAM MAP module - **optional, for developers; not needed to play** | `A/CHDK/MODULES/` |
| `DOOM.BIN` | vanilla engine (doomgeneric) | the card root (`A/`) |
| `DOOMBOOM.BIN` | Boom engine (PrBoom 2.5.0, patched) | the card root (`A/`) |
| `PRBOOM.WAD` | PrBoom's own data file (GPL); identical to `engines/prboom/data/PRBOOM.WAD` | the card root (`A/`), needed by the Boom engine |

`doom.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` share **ABI v11** (`DOOM_ABI_MAGIC = 0xD00D000B`) and must be used **together**. No game WAD is included (no IWAD, no PWAD): bring your own. `PRBOOM.WAD` is the Boom engine's own GPL data file, not a game.

**Built by the maintainer (Huỳnh Trọng Nghĩa)** against **CHDK trunk SVN revision r6358** with **xPack GCC 11.3.1-1.1**; tested on the camera with CHDK 1.6.1 and 1.7.0 (beta). What is and is not shown about these files:
* checked here: the SHA-256 sums below, that `doom.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` contain the ABI v11 magic, that `doom.flt` contains the strings of the newest menu change (dim rows), and that `ramtest.flt`, `DOOM.BIN` and `DOOMBOOM.BIN` are byte-identical to the first set built for this release;
* **not checked:** that the binaries are bit-for-bit what the sources in this repository produce (no reproducible-build check was made). The sources at this tag are the corresponding source for the GPL.

Verify: `sha256sum -c SHA256SUMS` (inside this folder).

```
24c2d866b0f30c58a3b8f66b21d9875397b090e36f5f488f6eb5a5d812264527  doom.flt
28599ff9b687e5682c5861ece278417095ecdb7a8216bf6b26c0850ad0f477cf  ramtest.flt
cda5be807dff41520f59311386b5af30239fb18054f1b6b00aa08a63d2ce0418  DOOM.BIN
83ed29c15cbeb3c09082040afbbb441ad6faf8b5dd6edb6f6aeb9262f8601d4d  DOOMBOOM.BIN
b431be3ddbd418aadc1cb34acff0f945f2e9cc593498ae0d7fa370844589b314  PRBOOM.WAD
```

This is a **public beta**: read [../../RELEASE-NOTES-v0.9.0-beta.md](../../RELEASE-NOTES-v0.9.0-beta.md) first. Install: [../../docs/INSTALL.md](../../docs/INSTALL.md).
