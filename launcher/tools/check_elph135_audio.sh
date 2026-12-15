#!/bin/bash
# check_elph135_audio.sh - run BEFORE building CHDK modules that use the ELPH135 audio driver.
# Catches, in seconds and with a readable message, the problems that otherwise show up as
#   "elf2flt unknown symbol: 'ea_since' / '__aeabi_lmul' ..."  at the very end of the build.
#
#   usage:  launcher/tools/check_elph135_audio.sh [path/to/chdk/trunk/modules]      (default: current dir)
#           add  --int64  to also compile the modules as 32-bit and look for 64-bit helper calls (needs gcc)
#
# Checks (exit code 1 on any ERROR):
#   1. every  #include "elph135_audio*.h"  in games/ resolves to a file that exists in games/
#   2. every ea_*() function a client file calls is defined by the header it includes (an old header = missing helper)
#   3. a versioned header really declares the version its file name says (ELPH135_AUDIO_VERSION)
#   4. WARN if a project still includes the legacy unversioned elph135_audio.h (frozen: may lack fixes)
#   5. [--int64] module code must not need libgcc's 64-bit helpers (__muldi3 & co; = __aeabi_lmul/uldivmod on ARM)
set -u
INT64=0; DIR=.
for a in "$@"; do case "$a" in --int64) INT64=1;; *) DIR="$a";; esac; done
G="$DIR/games"
[ -d "$G" ] || { echo "ERROR: $G not found (run from chdk/trunk/modules or pass that path)"; exit 2; }
err=0; warn=0
E() { echo "ERROR: $*"; err=$((err+1)); }
W() { echo "WARN : $*"; warn=$((warn+1)); }

echo "== elph135 audio driver headers in $G"
for h in "$G"/elph135_audio*.h; do
  [ -e "$h" ] || continue
  b=$(basename "$h"); v=$(grep -m1 -E '^#define ELPH135_AUDIO_VERSION' "$h" | awk '{print $3}')
  echo "   $b  version=${v:-none}  md5=$(md5sum "$h" | cut -c1-8)"
  case "$b" in
    elph135_audio_v*.h)
      want=${b#elph135_audio_v}; want=${want%.h}
      [ "${v:-}" = "$want" ] || E "$b declares ELPH135_AUDIO_VERSION='${v:-none}' but its name says $want (corrupted copy or hand-edited: released headers must never be edited)";;
    elph135_audio.h)
      W "legacy unversioned $b present: frozen, may lack fixes. Projects should include elph135_audio_vN.h";;
  esac
done

echo "== clients"
clients=$(grep -l -E 'elph135_audio' "$G"/*.c "$G"/*.h 2>/dev/null | grep -v '/elph135_audio' || true)
[ -n "$clients" ] || echo "   (no source includes the audio driver)"
for c in $clients; do
  incs=$(grep -h -o -E '#include +"elph135_audio[a-z0-9_]*\.h"' "$c" | sed -E 's/.*"(.*)"/\1/' | sort -u)
  [ -n "$incs" ] || continue
  for inc in $incs; do
    if [ ! -e "$G/$inc" ]; then E "$(basename "$c") includes \"$inc\" but $G/$inc does not exist -> copy it from the project that ships it"; continue; fi
    [ "$inc" = "elph135_audio.h" ] && W "$(basename "$c") uses the legacy unversioned header"
    # functions the client calls (ea_xxx( ) that this header (or the client itself) must define
    used=$(grep -h -o -E '\bea_[a-z0-9_]+ *\(' "$c" | sed -E 's/ *\($//' | sort -u)
    for f in $used; do
      if ! grep -q -E "^[a-z].*[ *]${f} *\(" "$G/$inc" && ! grep -q -E "^[a-z].*[ *]${f} *\(" "$c"; then
        E "$(basename "$c") calls $f() but $inc does not define it (stale header? -> would become 'elf2flt unknown symbol: $f')"
      fi
    done
    echo "   $(basename "$c") -> $inc : ok"
  done
done

if [ "$INT64" = 1 ]; then
  echo "== 64-bit helper scan (32-bit compile of each client, looking for libgcc 64-bit calls)"
  TR="$DIR/.."
  for c in $clients; do
    case "$c" in *.c) ;; *) continue;; esac
    tmp="$G/_chk_$(basename "$c")"; sed 's/, target("arm")//g' "$c" > "$tmp"
    if gcc -m32 -O2 -S -o /tmp/_chk.s -nostdinc -ffreestanding -w -std=gnu99 -DOPT_ARCHITECTURE=0 \
         -I"$DIR" -I"$TR/include" -I"$TR/include/std" -I"$TR/core" $(for d in "$TR"/platform/*elph135*; do echo -I"$d" -I"$d/sub/100c"; done) \
         -I"$TR/platform/generic" -I"$TR/lib/libc" -I"$(gcc -print-file-name=include)" "$tmp" 2>/tmp/_chk.err; then
      n=$(grep -c -E '__muldi3|__udivdi3|__divdi3|__umoddi3|__moddi3' /tmp/_chk.s)
      [ "$n" = 0 ] && echo "   $(basename "$c"): ok" || E "$(basename "$c") needs 64-bit libgcc helpers ($n refs): use 32-bit math only in module code"
    else W "$(basename "$c"): could not compile for the scan (see /tmp/_chk.err) - scan skipped"; fi
    rm -f "$tmp"
  done
fi

echo "== result: $err error(s), $warn warning(s)"
[ "$err" = 0 ]
