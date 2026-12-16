#!/bin/bash
# Installs the DOOM launcher (doom.flt) and the RAM MAP tool (ramtest.flt) into a CHDK source tree. Safe to run again.
#   launcher/install.sh ~/chdk/trunk
# It COPIES launcher/modules/games/* into <trunk>/modules/games/ and ADDS the few lines from launcher/modules/Makefile.lines to <trunk>/modules/Makefile
# (a backup Makefile.before-doom is kept the first time). Nothing else in CHDK is touched. Needs bash and python3.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; T="${1:?usage: launcher/install.sh /path/to/chdk/trunk}"
[ -f "$T/modules/Makefile" ] && [ -d "$T/modules/games" ] || { echo "ERROR: $T does not look like a CHDK trunk (no modules/Makefile or modules/games)" >&2; exit 1; }
cp "$HERE"/modules/games/*.c "$HERE"/modules/games/*.h "$T/modules/games/"
echo "copied $(ls "$HERE"/modules/games | wc -l) files to $T/modules/games/"
[ -f "$T/modules/Makefile.before-doom" ] || cp "$T/modules/Makefile" "$T/modules/Makefile.before-doom"
python3 - "$T/modules/Makefile" "$HERE/modules/Makefile.lines" << 'PYEOF'
import re, sys
mk, lines = sys.argv[1], sys.argv[2]
text = open(mk).read()
want = [l.rstrip("\n") for l in open(lines) if l.strip() and not l.startswith("#")]
want_comments = [l.rstrip("\n") for l in open(lines) if l.startswith("# A missing") or l.startswith("# CHDK libc")]
out = text.split("\n")
# 1. the module list: make sure $Odoom.flt and $Oramtest.flt are in it
for i, l in enumerate(out):
    if "$Otetris.flt" in l and "\\" in l:
        for tok, after in (("$Odoom.flt", "$Otetris.flt"), ("$Oramtest.flt", "$Odoom.flt")):
            if tok not in out[i]:
                out[i] = out[i].replace(after, after + " " + tok, 1)
        break
else:
    sys.exit("ERROR: could not find the module list ($Otetris.flt ... \\) in modules/Makefile: add $Odoom.flt $Oramtest.flt by hand (see launcher/modules/Makefile.lines)")
def has(prefix): return any(l.startswith(prefix) for l in out)
def insert_after(prefix, newline):
    for i, l in enumerate(out):
        if l.startswith(prefix):
            out.insert(i + 1, newline); return True
    return False
# 2. flt rules
for rule in ("$Odoom.flt: $Ogui_doom.o", "$Oramtest.flt: $Ogui_ramtest.o"):
    if rule not in out:
        if not (insert_after("$Otetris.flt:", rule) or insert_after("$Osnake.flt:", rule)):
            sys.exit("ERROR: no '$Otetris.flt:' rule to anchor on: add the rules by hand (see launcher/modules/Makefile.lines)")
# 3. dependency lines: replace CHDK's short doom dependency line by the full one, then add the rest
dep_doom = next(l for l in want if l.startswith("$Ogui_doom.o: games/"))
replaced = False
for i, l in enumerate(out):
    if l.startswith("$Ogui_doom.o: games/"):
        out[i] = dep_doom; replaced = True; break
anchor = "$Ogui_doom.o: games/"
tail = []
if not replaced: tail.append(dep_doom)
tail += [c for c in want_comments if c not in out]
for l in want:
    if l.startswith("$Ogui_doom.o: CFLAGS") or l.startswith("$Ogui_ramtest.o:"):
        if l not in out: tail.append(l)
if tail:
    idx = max((i for i, l in enumerate(out) if l.startswith("$Ogui_doom.o: games/")), default=None)
    if idx is None: idx = max(i for i, l in enumerate(out) if l.startswith("$O") and "gui_" in l and ".o:" in l)
    out[idx + 1:idx + 1] = tail
open(mk, "w").write("\n".join(out))
print("modules/Makefile updated (backup: modules/Makefile.before-doom)")
PYEOF
echo
echo "Next:  cd $T/modules && rm -f .o/gui_doom.o .o/doom.elf .o/doom.flt .o/gui_ramtest.o && make PLATFORM=ixus145_elph135 PLATFORMSUB=100c"
echo "(use your own PLATFORM / PLATFORMSUB for another camera: docs/PORTING.md). Then copy doom.flt and ramtest.flt to A/CHDK/MODULES/ on the card."
