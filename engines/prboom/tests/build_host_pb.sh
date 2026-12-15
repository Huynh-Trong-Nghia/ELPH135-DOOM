#!/bin/bash
# Build the PrBoom blob's platform + engine for the PC (gcc, no ARM): usage  ./build_host_pb.sh  -> /tmp/hostpb/host_pb
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; P="$HERE/.."; V="$P/../vanilla/src"; B=/tmp/hostpb; rm -rf "$B"; mkdir -p "$B"; cd "$B"
cp "$P"/prboom/*.c "$P"/prboom/*.h "$P"/prboom/*.inl "$P"/platform/config.h "$P"/platform/pb_main.c "$P"/platform/pb_system.c "$P"/platform/pb_video.c "$P"/platform/pb_sound.c "$V/doom_chdk_abi.h" "$V/doom_trap.c" "$V/doom_music.c" "$V/doom_music.h" "$V/doom_music_tables.h" "$HERE/host_pb.c" .
cat > host_glue.c <<'EOG'
// PC replacements for what the camera blob gets from its own allocator / syscall shim
void trap_stub_undef(void) {} void trap_stub_pref(void) {} void trap_stub_dabt(void) {}
unsigned g_sv_tag; void pb_alloc_init(char *b, unsigned s) {} unsigned arena_used_kb(void) { return 0; } unsigned arena_free_kb(void) { return 0; } unsigned pb_peak_kb(void) { return 0; }
EOG
CF="-O1 -g -w -std=gnu89 -DHAVE_CONFIG_H -I. ${EXTRA:-}"
for c in *.c; do gcc $CF -c "$c" -o "${c%.c}.o"; done
gcc -o host_pb *.o -lm -Wl,--defsym=__bss_end=__bss_start ${LDEXTRA:-}
echo "built $B/host_pb"
