#!/bin/bash
# Build DOOMBOOM.BIN: the Boom / MBF engine (PrBoom 2.5.0) for the Canon PowerShot ELPH135 (IXUS 145), same blob contract as DOOM.BIN (loaded and jumped to by the same launcher).
# Same toolchain and flags as ../vanilla/build-blob.sh (xPack arm-none-eabi-gcc 11.3.1; run with bash).
#   XPACK=/path/to/xpack-arm-none-eabi-gcc-11.3.1-1.1  ./build-blob-prboom.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; V="$HERE/../vanilla/src"
if [ -n "$XPACK" ]; then export PATH="${XPACK%/}/bin:$PATH"; fi
command -v arm-none-eabi-gcc >/dev/null || { echo "arm-none-eabi-gcc not found (set XPACK= or add to PATH)"; exit 1; }
TC="$(dirname "$(command -v arm-none-eabi-gcc)")/.."
if ! cmp -s "$V/doom_chdk_abi.h" "$HERE/../../launcher/modules/games/doom_chdk_abi.h"; then echo "ERROR: the two doom_chdk_abi.h copies differ" >&2; exit 1; fi
B="$HERE/build"; rm -rf "$B"; mkdir -p "$B/obj"
cp "$HERE"/prboom/*.c "$HERE"/prboom/*.h "$HERE"/prboom/*.inl "$B/"                              # PrBoom 2.5.0 core (patched, see PATCHES.md)
cp "$HERE"/platform/*.c "$HERE"/platform/config.h "$B/"                     # camera platform layer + allocator + entry
cp "$V"/doom_chdk_abi.h "$V"/chdk_syscalls.c "$V"/doom_printf.c "$V"/doom_scanf.c "$V"/doom_trap.c "$V"/doom_blob.ld "$V"/doom_music.c "$V"/doom_music.h "$V"/doom_music_tables.h "$B/"     # shared with the vanilla blob (music = FM synth for the MUS songs)
cd "$B"
# -fno-short-enums: arm-none-eabi defaults to 1-byte enums (AAPCS "smallest"), PrBoom assumes sizeof(enum)==sizeof(int): the config table writes ints through
# (int*)&enumvar (filter_*, sprite_edges, patch_edges, precache, automapmode, default_compatibility_level) and clobbered the neighbouring bytes (drawvars filters = 0).
# ld may print "uses 32-bit enums yet the output is to use variable-size enums" for the newlib/libgcc objects: harmless, none of them share enums with us.
CF="-c -march=armv5te -mtune=arm946e-s -Os -fno-strict-aliasing -fcommon -fno-short-enums -std=gnu89 -w -DHAVE_CONFIG_H -DPB_ALLOC -I."
for c in $(ls *.c); do
  X=""; [ "$c" = "chdk_syscalls.c" ] && X="-std=gnu99"
  arm-none-eabi-gcc $CF $X -o "obj/${c%.c}.o" "$c"
done
LIBC="$TC/arm-none-eabi/lib/arm/v5te/softfp/libc.a"; LIBM="$TC/arm-none-eabi/lib/arm/v5te/softfp/libm.a"
LIBGCC="$(ls "$TC"/lib/gcc/arm-none-eabi/*/arm/v5te/softfp/libgcc.a | head -1)"
arm-none-eabi-gcc -nostartfiles -nostdlib -Wl,-T,doom_blob.ld -Wl,-Map,obj/doomboom.map -o obj/doomboom.elf -Wl,--start-group obj/*.o "$LIBM" "$LIBC" "$LIBGCC" -Wl,--end-group
arm-none-eabi-objcopy -O binary obj/doomboom.elf "$HERE/DOOMBOOM.BIN"
# The ARM946E-S has NO VFP/FPU. The softfp multilibs of libc/libm/libgcc may contain VFP instructions (e.g. libm's sqrt) that end as "undefined instruction" on the camera.
# List every VFP instruction that is still in the image, with the function it is in (empty = good).
VFPHITS="$(arm-none-eabi-objdump -d obj/doomboom.elf | awk '/^[0-9a-f]+ <.*>:/{fn=$2} /\t(v(sqrt|add|sub|mul|div|mov|ldr|str|cvt|cmp|abs|neg|push|pop|ldm|stm|msr|mrs|nmul|mla|mls)[a-z0-9.]*|fmrx|fmxr)\t/{print fn ": " $0}' | head -20)"
if [ -n "$VFPHITS" ]; then echo "WARNING: VFP instructions in the image (they will fault on the camera):"; echo "$VFPHITS"; else echo "no VFP instructions in the image: OK"; fi
echo "built DOOMBOOM.BIN:"; ls -la "$HERE/DOOMBOOM.BIN"; arm-none-eabi-size obj/doomboom.elf
arm-none-eabi-nm obj/doomboom.elf | grep -iE " doom_main$|__bss_start|__bss_end|_blob_end"
echo "copy DOOMBOOM.BIN to the card root next to DOOM.BIN, and data/PRBOOM.WAD to the card root"
