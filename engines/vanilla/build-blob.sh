#!/bin/bash
# Build the standalone DOOM blob (DOOM.BIN) for the Canon PowerShot ELPH135 (IXUS 145).
# Same technique as the SD1000 port: flat binary linked to run from the camera's raw image
# buffer (cached alias, 0x02FA0000 here), loaded and jumped to by a tiny CHDK launcher module
# (chdk/trunk/modules/games/gui_doom.c -> doom.flt). Sidesteps CHDK's elf2flt entirely.
#
# Toolchain: xPack arm-none-eabi-gcc 11.3.1 (no install, just extract):
#   https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/tag/v11.3.1-1.1
# Either put its bin/ on PATH or set XPACK=/path/to/xpack-arm-none-eabi-gcc-11.3.1-1.1/
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
if [ -n "$XPACK" ]; then export PATH="${XPACK%/}/bin:$PATH"; fi
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc not found (set XPACK= or add to PATH)"; exit 1; }
TC="$(dirname "$(command -v arm-none-eabi-gcc)")/.."

SRC="$HERE/build/doomgeneric/doomgeneric"
[ -d "$SRC" ] || bash "$HERE/fetch-doomgeneric.sh"       # pinned upstream commit, see that script
# the launcher module (modules/games/) keeps its own copy of the ABI header: both sides MUST be identical (a stale copy = "no member named ..." or a silent layout mismatch)
if ! cmp -s "$HERE/src/doom_chdk_abi.h" "$HERE/../../launcher/modules/games/doom_chdk_abi.h"; then
  echo "ERROR: engines/vanilla/src/doom_chdk_abi.h and launcher/modules/games/doom_chdk_abi.h differ - copy one over the other" >&2; exit 1
fi
cp "$HERE"/src/doom_chdk_abi.h "$HERE"/src/doomgeneric_chdk.c "$HERE"/src/chdk_syscalls.c "$HERE"/src/doom_printf.c "$HERE"/src/doom_scanf.c "$HERE"/src/doom_blob.ld "$HERE"/src/doom_audio.c "$HERE"/src/doom_music.c "$HERE"/src/doom_music.h "$HERE"/src/doom_music_tables.h "$HERE"/src/w_merge.c "$HERE"/src/doom_trap.c "$SRC/"
# PWAD sprite/flat merging (Batman Doom, BTSX ... need it): enable the engine feature; w_merge.c above provides the missing code. Idempotent.
sed -i 's/^#undef FEATURE_WAD_MERGE/#define FEATURE_WAD_MERGE 1/' "$SRC/doomfeatures.h"
# sound effects: FEATURE_SOUND makes doomgeneric's i_sound.c use DG_sound_module (doom_audio.c);
# its '#include <SDL_mixer.h>' is satisfied by an EMPTY stub header (we use our own mixer)
STUB="$HERE/src/stub"
cp "$HERE/../../launcher/modules/games/doom_select.h" "$SRC/"      # selection logic shared with the launcher
cp "$HERE"/deh/*.c "$HERE"/deh/*.h "$SRC/"      # DEHACKED engine (Chocolate Doom 2.3.0, see deh/README.md)
cd "$SRC"

OUT="$HERE/build/obj"; rm -rf "$OUT"; mkdir -p "$OUT"
CF="-c -march=armv5te -mtune=arm946e-s -Os -fno-strict-aliasing -fcommon -DNORMALUNIX -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -DFEATURE_SOUND -I$STUB"
# NOTE zsh users: run this with bash. $CF must word-split.
for c in $(ls *.c | grep -vE "doomgeneric_(xlib|sdl|sosox?|emscripten|fb|kitty|curses|allegro|linuxvt|win)\.c|i_allegro|i_sdl"); do
  X=""; [ "$c" = "i_system.c" ] && X="-DI_Error=engine_I_Error_unused"      # our own I_Error lives in doomgeneric_chdk.c (see there)
  arm-none-eabi-gcc $CF $X -o "$OUT/${c%.c}.o" "$c"
done

LIBC="$TC/arm-none-eabi/lib/arm/v5te/softfp/libc.a"
LIBGCC="$(ls "$TC"/lib/gcc/arm-none-eabi/*/arm/v5te/softfp/libgcc.a | head -1)"
arm-none-eabi-gcc -nostartfiles -nostdlib -Wl,-T,doom_blob.ld -Wl,-Map,"$OUT/doom_blob.map" \
  -o "$OUT/doom_blob.elf" -Wl,--start-group "$OUT"/*.o "$LIBC" "$LIBGCC" -Wl,--end-group
arm-none-eabi-objcopy -O binary "$OUT/doom_blob.elf" "$HERE/DOOM.BIN"
echo "built DOOM.BIN:"; ls -la "$HERE/DOOM.BIN"
arm-none-eabi-nm "$OUT/doom_blob.elf" | grep -iE " doom_main$|__bss_start|__bss_end|_blob_end"
