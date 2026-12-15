# Porting DOOM to another CHDK camera - technique guide

A practical guide to the raw-buffer-blob technique used to run DOOM on Canon point-and-shoots
via CHDK, written up from porting the original SD1000 build to the Canon ELPH135/IXUS145.
The technique generalizes to any CHDK-supported DIGIC III/IV body - this document is the
"how" and "what to watch for," independent of which two cameras you're between.

## Credits & license

- **Original SD1000/IXUS70 port**: [Dane Bentley](https://github.com/DaneBentley)
  ([DaneBentley/sd1000-doom](https://github.com/DaneBentley)), with Claude (Anthropic) as an
  AI pair-programming collaborator - both are listed as contributors on the source repo.
- **DOOM engine**: [doomgeneric](https://github.com/ozkl/doomgeneric) by ozkl, itself based on
  id Software's original DOOM source release.
- **License**: GPL-2.0, inherited from doomgeneric and the original DOOM source. Any port
  built from this lineage carries the same license - see the `LICENSE` file in the SD1000
  repo. `DOOM1.WAD` (or any other WAD) is never part of the source distribution; it's
  copyrighted separately by id Software and must be obtained independently (the shareware
  episode is freely distributable from official mirrors).
- **This ELPH135 port**: adapted from the above by the camera's owner, with Claude assisting
  on the platform-specific pieces (probing, launcher rewrite, input mapping, bug fixes) the
  same way as the original.

If you port this further, keep this chain of credit intact and keep the GPL-2.0 license -
that's not optional, it's the license terms.

## Why this works at all

CHDK modules are capped around 100KB and CHDK's `elf2flt` tool chokes on anything linked
against newlib, which rules out DOOM as a normal CHDK module (a compiled doomgeneric binary
is 400-500KB). The workaround: don't make DOOM a CHDK module. Make it a **standalone flat
binary** that a tiny, normal-sized CHDK module loads and jumps to directly, bypassing
`elf2flt` entirely for the actual game code.

That still needs somewhere to load ~500KB of code + a few MB of working memory. Camera RAM
free to CHDK is usually under 1MB. The trick: **every CHDK-supported camera has a multi-MB
raw sensor image buffer that sits completely idle whenever you're in PLAYBACK mode and not
actively shooting.** `hook_raw_image_addr()` (a function CHDK already exposes) hands you its
address. Borrow it, run the game from there, give it back when you're done. Nothing about
Canon's firmware or CHDK core is modified - it's memory squatting, not patching.

## The reusable architecture

Four pieces, three of which need ZERO changes when porting to a new camera:

1. **The blob** - doomgeneric compiled for ARMv5TE (or whatever the target's ARM variant is),
   linked as a flat binary via a custom linker script (`doom_blob.ld`) at a fixed address
   inside the raw buffer. Entry point and blob-end address are written as the first two words
   so the launcher can sanity-check them before jumping.
2. **The glue** (`doomgeneric_chdk.c`, `chdk_syscalls.c`, `doom_printf.c`, `doom_chdk_abi.h`) -
   implements doomgeneric's platform hooks (`DG_Init`, `DG_DrawFrame`, `DG_GetKey`, etc.) in
   terms of a small callback-table ABI, plus a newlib syscall shim (malloc-over-a-fixed-arena,
   file I/O, a hand-rolled printf because newlib's `vfprintf` hung on this class of hardware).
   **Camera-agnostic. Copy byte-for-byte, no changes needed.**
3. **The launcher** (`gui_doom.c`) - a normal small CHDK module. Reads the blob off the card
   into the raw buffer, fills the callback table (screen blit, key polling, file I/O, timing),
   cleans D-cache/invalidates I-cache, jumps to the blob's entry point. **This is the one file
   that's genuinely camera-specific** - buffer address, uncached-alias bit, viewport geometry,
   and button mapping all live here.
4. **The linker script** (`doom_blob.ld`) - one number changes per camera: the load address.

## Step-by-step: porting to a new camera

### 1. Probe before you assume anything

Do not hand-copy constants from a previous port and hope. Write a small standalone CHDK probe
module (see `doom_probe.c` in the SD1000/ELPH135 repos for a working template) that boots,
calls the handful of functions below, and prints the results on screen. Confirm on real
hardware before writing a single line of the real launcher:

- `hook_raw_image_addr()` - the raw buffer address, and which bit is the cached/uncached alias
  toggle. This bit is NOT the same across DIGIC generations - it was `0x10000000` on the
  SD1000 (DIGIC III) and `0x40000000` on the ELPH135 (DIGIC 4+). Get this wrong and you jump
  into nothing; the camera hangs, worst case is pulling the battery.
- How much of the raw buffer is actually safely writable. Write-test it (a simple pattern
  write + read-back loop across the region) rather than assuming a round number - the SD1000
  had 8MB, don't assume every camera does.
- Viewport geometry: does the platform export real `vid_get_viewport_width/height/
  byte_width()` functions, or do you need to hardcode a guessed address (older/simpler
  platforms may not export these - check `platform/<cam>/kbd.c` and the video headers for
  what's actually available before deciding).
- The physical button set: read `platform/<cam>/kbd.c` directly for the real `KEY_*` symbols
  wired up on that body. They differ meaningfully between cameras (the ELPH135 has no
  `KEY_DISPLAY` or `KEY_PRINT` that the SD1000 had, but does have `KEY_HELP`/`KEY_VIDEO` that
  the SD1000 didn't expose in the same way) - never assume a previous port's button set
  transfers over.

### 2. Confirm the viewport pixel format on real hardware, iteratively

Geometry (width/height/stride) can often be read at runtime, but the pixel **packing** (which
byte is Y, which is U/V, how many pixels share a group) generally can't be introspected - you
have to guess a reasonable default (start with whatever the previous port used, e.g. UYVYYY -
4 pixels packed into 6 bytes) and confirm/correct it by actually looking at the screen on
first boot. Build a color-format toggle behind a compile-time `#define` so you can flip it and
rebuild fast rather than reverse-engineering it blind.

### 3. Derive real pixel width from the byte stride, don't trust a `width()` function blindly

On the ELPH135, `vid_get_viewport_width()` returned 360, but the actual displayable width was
720 - the function was reporting a "macropixel" count (each unit = 2 real pixels under this
platform's YUV packing), not real pixels. Symptom: the image only filled the left half of the
screen. Fix: compute real pixel width from the measured byte stride under your confirmed
packing format (`real_width = (byte_stride / bytes_per_group) * pixels_per_group`) instead of
trusting the width accessor directly. Cheap to add, saves a very confusing bug.

### 4. Never write "black" to clear an overlay layer - use the platform's transparent color

If your launcher draws boot/debug text onto CHDK's bitmap/OSD overlay layer and you need to
clear it before gameplay starts, look up the platform's actual `COLOR_TRANSPARENT` constant
(commonly `0x00` in CHDK's palette headers) and clear to *that*, not `COLOR_BLACK`. Black is
frequently an OPAQUE color in these palette schemes and will paint over and hide the video
layer underneath it - confirmed the hard way (text cleared fine, but a solid black rectangle
stayed put over the live game).

### 5. Input event timing: know which DOOM actions are edge-triggered vs. state-polled

This one cost real debugging time and is worth understanding structurally, not just as a
one-off fix. DOOM's input model has two different sampling behaviors:

- **State-polled actions** (movement, strafe, turning, firing, weapon-select, use/open) are
  read once per game tic from a `gamekeydown[]`-style state array. A real, physically-held
  button naturally stays "down" across several tics, so this just works. But if YOU are
  synthesizing a press+release pair in software (e.g. mapping one physical button to cycle
  through several logical DOOM keys, or splitting one button into "short tap" vs "long hold"
  actions), and you deliver both the press and its release within the same input-polling
  burst, the once-per-tic sample can miss it entirely - the key was "down" for zero tics as
  far as the game ever observed. Symptom: the action silently never happens, no error, no
  crash, just nothing - easy to mistake for the button not being read at all.
- **Event-driven actions** (menu navigation/confirm, in this codebase also whatever your
  automap-toggle key does) fire immediately off the raw keydown event and don't care about
  tic sampling - so this class of bug only shows up for gameplay actions, not menus, which is
  a useful diagnostic signal if you're not sure which category something falls into.

Fix pattern used throughout this port: track a "burst id" that increments every time your
`get_key()` callback is about to report "no more events right now." When synthesizing a
press, don't queue its matching release immediately - only make the release available once
the burst id has moved past the burst the press was sent in. Guarantees at least one full
tic sees the key down, at the cost of the release landing one tic later than a real button
would (imperceptible in practice).

### 6. Some physical buttons are watched by the camera's OS below where your code can intercept them

Buttons that double as CHDK's own ALT-mode entry/exit trigger (commonly Playback and/or Help,
configurable in CHDK's own settings) can be watched by a layer BELOW your module's input
handling - even a no-op override on your GUI mode's menu-button hook won't stop the
underlying firmware from also reacting to the same physical keypress. Confirmed on hardware:
using such a key as the in-game quit button caused the stock Canon firmware to start
processing subsequent button presses in parallel with the game (arrow keys triggering a
native "delete this photo?" prompt mid-game), and extended play afterward led to the camera
powering itself off. Treat any key that's also configurable as the camera's own ALT-mode
toggle as **off-limits** for anything in-game, not just as the quit key - avoid it entirely,
document it clearly, and pick your quit key from buttons that are pure input-matrix entries
with no OS-level special meaning.

### 7. The raw-buffer technique is scoped to viewing a still photo, not a video clip

The raw buffer's availability and format in PLAYBACK mode is tied to viewing a still image
(it backs histogram/raw-preview functionality for photos). If the currently-browsed file in
PLAYBACK mode is a video clip instead, the same physical buffer is likely serving a different
purpose (video decode/thumbnailing) with different size/format assumptions, breaking every
constant you probed. Confirmed on hardware: launching while a video file was the active
playback item corrupted the display; launching while a photo was active did not. Document
this as a hard precondition ("browse to a photo before launching") rather than trying to
paper over it - and if you want to fix it properly, look for a way to query the current
playback file's type before running the launcher and refuse with a clear message if it's a
video (a genuinely open item on this port - no confirmed API for that check found yet).

## Case study: SD1000 -> ELPH135, what actually changed

| | SD1000 (IXUS70, DIGIC III) | ELPH135 (IXUS145, DIGIC 4+) |
|---|---|---|
| Raw buffer uncached-alias bit | `0x10000000` | `0x40000000` |
| Blob load address (cached) | `0x00E80000` | `0x02FA0000` |
| Raw buffer safe size used | 8MB | 8MB (>=48MB confirmed clean, used a conservative slice) |
| PLAY-mode viewport | 720x240 | 360 "macropixel" width -> 720 real, x240 |
| Viewport geometry access | hardcoded guessed address | real `vid_get_viewport_*()` functions |
| Viewport pixel packing | UYVYYY (confirmed) | UYVYYY (assumed same, unconfirmed independently) |
| Available buttons | has `KEY_DISPLAY`, `KEY_PRINT` | no `KEY_DISPLAY`/`KEY_PRINT`; has `KEY_HELP`, `KEY_VIDEO` |
| doomgeneric/newlib glue | - | unchanged, copied as-is |

Everything in the "unchanged" category above is exactly the point of having built this once -
the second port was substantially faster than the first because the architecture, not just
the DOOM binary, was reusable.

## If you're starting a NEW port from scratch

1. Get CHDK building for your target camera at all (a working `PLATFORM=<cam>` build with
   stock modules) before touching any of this.
2. Write and run the probe module first. Do not skip this. Every hardcoded constant in the
   launcher traces back to something the probe should have confirmed on real hardware.
3. Copy the four camera-agnostic glue files unchanged.
4. Write the launcher from a copy of the most similar existing port (closest DIGIC generation
   if you have a choice), replacing every camera-specific constant with your probed values,
   not the old port's values.
5. Update the linker script's load address to match your probed cached raw buffer address
   (with some headroom margin, as done in both existing ports).
6. Build, boot, iterate. Expect the color format and the exact viewport geometry interpretation
   to need at least one round of on-hardware correction - that's normal, not a sign something's
   fundamentally wrong.
