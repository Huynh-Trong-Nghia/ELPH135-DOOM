#!/bin/bash
# PHASE 0 of the PrBoom port: build PrBoom 2.5.0 (software renderer only) on a PC with a fake platform and a memory-accounting malloc, to measure how much RAM a Boom/MBF
# engine needs for BTSX etc. before spending any time on the camera port.
#   usage: ./build-phase0.sh /path/to/prboom-2.5.0        (unpacked prboom-2_5_0.tar.gz)
#   run:   PB_FRAMES=300 DOOMWADDIR=<prboom-2.5.0>/data ./prb_host -iwad DOOM2.WAD -file e1a.wad e1b.wad -deh e1.deh -warp 1 -skill 3
#          PB_CAP_KB=7000 limits the heap (the engine then purges its cache, like on the camera); PB_TRACE=1 lists the big allocations; the end of the run prints the zone per purge tag.
set -e
P="${1:?path to prboom-2.5.0}"; SRC="$P/src"; HERE="$(cd "$(dirname "$0")" && pwd)"; B="${B:-/tmp/pbphase0}"; mkdir -p "$B/o"; cd "$B"
cp "$P/config.h" config.h
sed -i 's/^#define GL_DOOM 1/\/* #undef GL_DOOM *\//; s/^#define HAVE_LIBPNG 1/\/* #undef HAVE_LIBPNG *\//; s/^#define I386_ASM 1/\/* #undef I386_ASM *\//; s/^#define HAVE_IPv6 1/\/* #undef HAVE_IPv6 *\//; s/^#define HIGHRES 1/\/* #undef HIGHRES *\//; s/^#define HAVE_SCHED_SETAFFINITY 1/\/* #undef HAVE_SCHED_SETAFFINITY *\//' config.h
CF="-Os -w -std=gnu89 -DHAVE_CONFIG_H -I. -I$HERE/fake -I$SRC"
for f in am_map d_deh d_items d_main doomdef doomstat dstrings f_finale f_wipe g_game hu_lib hu_stuff info lprintf m_argv m_bbox m_cheat m_menu m_misc m_random md5 p_ceilng p_checksum p_doors p_enemy p_floor p_genlin p_inter p_lights p_map p_maputl p_mobj p_plats p_pspr p_saveg p_setup p_sight p_spec p_switch p_telept p_tick p_user r_bsp r_data r_demo r_draw r_filter r_fps r_main r_patch r_plane r_segs r_sky r_things s_sound sounds st_lib st_stuff tables v_video version w_wad wi_stuff z_bmalloc w_memcache d_client; do gcc $CF -c "$SRC/$f.c" -o "o/$f.o"; done
for f in i_main i_system; do gcc $CF -I"$SRC/SDL" -c "$SRC/SDL/$f.c" -o "o/$f.o"; done
cp "$SRC/z_zone.c" z_zone_dbg.c; sed -n '/^void Z_PBStats/,$p' "$HERE/z_zone_dbg.c" >> z_zone_dbg.c; gcc $CF -c z_zone_dbg.c -o o/z_zone.o
gcc $CF -c "$HERE/pb_host.c" -o o/pb_host.o; gcc -O1 -w -c "$HERE/pb_mem.c" -o o/pb_mem.o
gcc -o prb_host o/*.o -lm -Wl,--wrap=malloc -Wl,--wrap=free -Wl,--wrap=realloc -Wl,--wrap=calloc
echo "built $B/prb_host"
