#!/bin/bash
# PC tests of the launcher (doom.flt / ramtest.flt logic). Needs only gcc + libm: no camera, no ARM toolchain, no WAD (wadcheck uses $WADDIR if you have WADs).
#   launcher/tests/run.sh            run everything
#   launcher/tests/run.sh menu       only the pause-menu / settings / on-screen-keyboard tests
# Binaries and pictures go to $OUT (default /tmp/doomtests), never into the source tree.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${OUT:-/tmp/doomtests}"; mkdir -p "$OUT"
CC="gcc -g -O1 -fsanitize=address,undefined -w -std=gnu11"
export ASAN_OPTIONS=detect_leaks=0
RC=0
run() { echo "=== $1"; shift; "$@" || RC=1; }
$CC -o "$OUT/menu_test" "$HERE/menu_test.c"
run "menu / settings / on-screen keyboard (menu_test)" "$OUT/menu_test"
if [ "${1:-}" = "menu" ]; then exit $RC; fi
$CC -o "$OUT/ramtest_test" "$HERE/ramtest_test.c"
$CC -o "$OUT/runguard_test" "$HERE/runguard_test.c"
$CC -o "$OUT/wadcheck_test" "$HERE/wadcheck_test.c"
$CC -o "$OUT/fe_test" "$HERE/fe_test.c"
gcc -O1 -w -std=gnu11 -fsanitize=address,undefined -o "$OUT/fe_render" "$HERE/fe_render.c"
gcc -O1 -w -std=gnu11 -fsanitize=address,undefined -o "$OUT/osk_render" "$HERE/osk_render.c"
gcc -O1 -w -std=gnu11 -fsanitize=address,undefined -o "$OUT/clock_render" "$HERE/clock_render.c"
run "RAM MAP core (ramtest_test)"            "$OUT/ramtest_test"
run "file handles / DOOMRAM.CFG / private stack (runguard_test)" "$OUT/runguard_test"
run "WAD checker (wadcheck_test)"            "$OUT/wadcheck_test"
run "front-end menu logic (fe_test)"         "$OUT/fe_test"
run "front-end pictures -> /tmp (fe_render)" "$OUT/fe_render"
run "on-screen keyboard picture (osk_render)" "$OUT/osk_render"
run "clock / battery picture (clock_render)" "$OUT/clock_render"
[ $RC = 0 ] && echo "ALL LAUNCHER TESTS PASSED" || echo "LAUNCHER TESTS FAILED"
exit $RC
