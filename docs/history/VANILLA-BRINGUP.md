> **Historical bring-up notes** (the first port of the vanilla engine to this camera, written before the pixel format and several constants were confirmed - statements such as "UNCONFIRMED" are out of date). Current documentation: [../README.md](../README.md).

# DOOM on the Canon ELPH135 / IXUS145 - port from the SD1000 build

Same technique as the original SD1000 port (see `CREDITS.md` for the project and author):
a standalone doomgeneric blob loaded into the idle PLAY-mode raw image buffer by a tiny CHDK
launcher module, running from the CACHED alias for speed. See that project's README/PORT-NOTES
for the full background on *why* this architecture (elf2flt can't handle a module this size).

This repo is just the parts that differ per-camera: the blob's link address and the launcher.
`doomgeneric_chdk.c`, `chdk_syscalls.c`, `doom_printf.c`, `doom_chdk_abi.h` are copied over
byte-for-byte unchanged - the whole point of the callback-table ABI is that the blob never
touches camera specifics.

## What's confirmed on this camera (via `doom_probe.c`, run on real hardware)

| | SD1000 | ELPH135 |
|---|---|---|
| raw buffer uncached-alias bit | `0x10000000` | `0x40000000` |
| raw cached addr (`hook_raw_image_addr() & ~mask`) | ~0x00E706A0 | ~0x02F95130 |
| PLAY viewport size | 720x240 | 360x240 |
| viewport geometry access | hardcoded addr (guessed) | real `vid_get_viewport_*()` functions |
| viewport pixel packing | UYVYYY (proven) | **UNCONFIRMED - assumed UYVYYY** |

Buffer size: probe confirmed >=48MB clean (only tested up to 16MB in the last probe run for
speed - no need to push further, DOOM needs a few MB at most). `RAW_SIZE` in the launcher is
set to a conservative 8MB, same as SD1000, which was already proven far more than enough.

## What's NOT yet confirmed: viewport pixel format

The SD1000 viewport packs 4 pixels into 6 bytes as `[U, Y0, V, Y1, Y2, Y3]` (DryOS convention
on that camera). `gui_doom.c` defaults to the same assumption for the ELPH135
(`COLOR_FMT_UYVYYY`), with a build-time switch to `COLOR_FMT_YUYV` (2px/4bytes, `[Y,U,Y,V]`)
as the fallback guess, in case this camera's video pipeline differs.

**This can only be confirmed on real hardware.** Geometry (width/height/stride) is *not* a
guess anymore - it's read at runtime via `vid_get_viewport_width/height/byte_width()`, real
exported functions on this platform. Only the byte *order* within each pixel group is unknown.

### How to tell which one is right, first boot
- Recognizable picture, but colors look plausible-but-off (skin tones greenish, sky wrong hue,
  but shapes/edges are crisp and stable) → packing is probably right, palette math might need a
  tweak, not a big deal.
- Picture is stable but colors look swapped/shifted in a regular pattern (e.g. vertical color
  bands, or everything tinted one wrong hue uniformly) → flip `COLOR_FMT` to
  `COLOR_FMT_YUYV`, rebuild, retest.
- Static/noise/torn image → not a packing issue, means `VP_BW` (stride) or the active-buffer
  pointer itself is wrong; stop and recheck the probe output rather than iterating on COLOR_FMT.

If you still have the doom_probe.c v2 output (the 16-byte hex dump of the live viewport buffer
plus known on-screen content at that moment), send it over - it's enough to solve the packing
without another boot cycle.

## Build

```
./build-blob.sh          # produces DOOM.BIN (needs XPACK= or arm-none-eabi-gcc on PATH)
```

Then, inside your CHDK trunk checkout (copy `../launcher/modules/*` over `modules/`):
- `modules/games/gui_doom.c` and `modules/games/doom_chdk_abi.h` are in place.
- `modules/Makefile` builds `doom.flt` (the old `doom_pr.flt` probe module is no longer part of the build).
- Build the whole core for `PLATFORM=ixus145_elph135 PLATFORMSUB=100c` (the `.flt` must match
  the core revision on your card, same rule as the SD1000 port).

## Deploy

1. `DOOM.BIN` -> card root.
2. `doom.flt` -> `CHDK/MODULES/` on the card.
3. Standard shareware `DOOM1.WAD` -> card root (must be the real shareware WAD - a repacked
   one missing the STBAR lump crashed the SD1000 build's status bar init; same engine here).
4. Boot in PLAYBACK mode, ALT mode, MENU > Games > DOOM.

Expect the same "DOOM BLOB ENTERED" proof-of-execution log first, before any WAD loading.

## Known risks carried over from SD1000, still apply here
- Raw buffer only idle in PLAY mode - don't shoot mid-game.
- I-cache invalidation isn't exported to modules; the `mcr p15,0,r0,c7,c5,0` inline asm trick
  is reused as-is (ARMv5 CP15, ARM-only instruction, `naked`+`target("arm")` wrapper).
- Key mapping copied verbatim from SD1000 (KEY_ZOOM_IN/OUT, KEY_SHOOT_FULL/HALF, etc. are
  generic CHDK enums) - untested on ELPH135 hardware, verify feel once it boots.
