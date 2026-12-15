#!/bin/bash
# Fetch the doomgeneric engine at the exact commit this port was built and tested against.
# (The engine is NOT stored in this repository; build-blob.sh and tests/run.sh call this when build/doomgeneric is missing.)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="$HERE/build/doomgeneric"
PIN=dcb7a8dbc7a16ce3dda29382ac9aae9d77d21284      # ozkl/doomgeneric, "boolean fix", 2026-04-12
[ -d "$DEST/doomgeneric" ] && exit 0      # already fetched (delete build/ to refetch)
mkdir -p "$HERE/build"
git clone https://github.com/ozkl/doomgeneric "$DEST"
git -C "$DEST" checkout --quiet "$PIN"
# Enable DEHACKED support: the engine code is all there (Chocolate Doom), upstream only switches the feature off and omits the deh_*.c
# files; the port adds Chocolate Doom 2.3.0's own (see deh/README.md). Idempotent.
sed -i 's/^#undef FEATURE_DEHACKED/#define FEATURE_DEHACKED 1/' "$DEST/doomgeneric/doomfeatures.h"
sed -i 's/^#undef FEATURE_WAD_MERGE/#define FEATURE_WAD_MERGE 1/' "$DEST/doomgeneric/doomfeatures.h"      # PWAD sprite/flat merge (src/w_merge.c)
echo "doomgeneric @ $PIN ready in $DEST (FEATURE_DEHACKED enabled)"
