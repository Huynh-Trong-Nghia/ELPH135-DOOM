#!/bin/bash
# PC test of the VANILLA engine's sound path and its sscanf (needs gcc + libm and network access once: doomgeneric is fetched, it is not stored in this repository).
# The launcher tests are in launcher/tests/run.sh.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${OUT:-/tmp/doomtests}"; mkdir -p "$OUT"
DG="$HERE/../build/doomgeneric/doomgeneric"
[ -d "$DG" ] || bash "$HERE/../fetch-doomgeneric.sh"
export ASAN_OPTIONS=detect_leaks=0
gcc -g -O1 -fsanitize=address,undefined -w -std=gnu11 -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
    -DNORMALUNIX -DCMAP256 -DFEATURE_SOUND -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 \
    -I"$HERE/../src" -I"$HERE/../src/stub" -I"$DG" \
    "$HERE/host_test.c" "$HERE/../src/doom_audio.c" "$HERE/../src/doom_music.c" -o "$OUT/host_test" -lm
gcc -g -O1 -fsanitize=address,undefined -w -std=gnu11 -o "$OUT/scanf_test" "$HERE/scanf_test.c"
RC=0
"$OUT/host_test" "$@" || RC=1
if [ $# -eq 0 ]; then "$OUT/scanf_test" || RC=1; fi
exit $RC
