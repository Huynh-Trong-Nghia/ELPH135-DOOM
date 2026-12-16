#!/bin/bash
# Runs every PC test that needs no camera, no ARM toolchain and no WAD:  ./run-tests.sh
# (the vanilla-engine sound test also needs network access once to fetch doomgeneric: ./run-tests.sh --with-vanilla)
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"; RC=0
bash "$ROOT/launcher/tests/run.sh" || RC=1
echo "=== autosave slots must fit DOOM's 3-bit save-slot field (vanilla) and stay out of the menu"
V=$(grep -E '^#define SLOT_(LEVEL|TIMED) ' "$ROOT/engines/vanilla/src/doomgeneric_chdk.c" | awk '{print $3}' | tr '\n' ' ')
for s in $V; do if [ "$s" -gt 7 ] || [ "$s" -lt 6 ]; then echo "FAIL: vanilla autosave slot $s must be 6 or 7 (0..5 are shown by the menu, above 7 wraps)"; RC=1; fi; done
grep -q "G_SaveGameHidden(SLOT_LEVEL" "$ROOT/engines/prboom/platform/pb_main.c" && grep -q "G_SaveGameHidden(SLOT_TIMED" "$ROOT/engines/prboom/platform/pb_main.c" || { echo "FAIL: PrBoom autosaves must use G_SaveGameHidden (G_SaveGame wraps slots above 7)"; RC=1; }
grep -q "G_LoadGameHidden(" "$ROOT/engines/prboom/platform/pb_main.c" || { echo "FAIL: PrBoom must load the autosaves with G_LoadGameHidden (G_LoadGame wraps slots above 7)"; RC=1; }
echo "vanilla autosave slots: $V (ok)"
echo "=== PTP bridge (tools/elph135-bridge, simulated camera)"
if command -v python3 >/dev/null; then python3 "$ROOT/tools/elph135-bridge/tests/test_bridge.py" || RC=1; else echo "python3 not found: bridge test skipped"; fi
echo "=== PrBoom: engine + platform layer on a PC"
bash "$ROOT/engines/prboom/tests/build_host_pb.sh" || RC=1
OUT="${OUT:-/tmp/doomtests}"; mkdir -p "$OUT"
PB="$ROOT/engines/prboom"
gcc -w -std=gnu99 -fsanitize=address,undefined -DHAVE_CONFIG_H -I"$PB/prboom" -I"$PB/platform" -I"$ROOT/engines/vanilla/src" -o "$OUT/pb_sound_test" \
    "$PB/tests/pb_sound_test.c" "$PB/platform/pb_sound.c" "$PB/prboom/sounds.c" "$ROOT/engines/vanilla/src/doom_music.c"
echo "=== PrBoom: sound mixer (pb_sound_test)"; ASAN_OPTIONS=detect_leaks=0 "$OUT/pb_sound_test" || RC=1
echo "=== PrBoom: memory allocator (alloc_test)"
gcc -g -O1 -fsanitize=address,undefined -w -std=gnu99 -I"$ROOT/engines/vanilla/src" -Dmalloc=my_malloc -Dfree=my_free -Drealloc=my_realloc -Dcalloc=my_calloc -c "$PB/platform/pb_alloc.c" -o "$OUT/pb_alloc.o"
gcc -g -O1 -fsanitize=address,undefined -w -std=gnu99 -I"$ROOT/engines/vanilla/src" -o "$OUT/alloc_test" "$PB/tests/alloc_test.c" "$OUT/pb_alloc.o"
ASAN_OPTIONS=detect_leaks=0 "$OUT/alloc_test" || RC=1
if [ "${1:-}" = "--with-vanilla" ]; then echo "=== vanilla engine"; bash "$ROOT/engines/vanilla/tests/run.sh" || RC=1; fi
[ $RC = 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED"
exit $RC
