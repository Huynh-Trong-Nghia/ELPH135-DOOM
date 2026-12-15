// w_merge.c - merge a PWAD's sprites and flats into the IWAD's (the job of Chocolate Doom's -merge / deutex -merge / "deusf -append").
//
// Why the port needs it: the DOOM engine finds sprites between S_START..S_END and flats between F_START..F_END, and looks the markers up by name,
// last one wins. A PWAD loaded with "-file" that carries its own S_START/S_END therefore HIDES every IWAD sprite it does not repeat (and the same for
// flats): Batman Doom (its install.txt says "merge missing sprites and flats to play": VANILLA.BAT runs deusf -append), BTSX, and most big total
// conversions. The result is missing sprites -> "R_DrawSpriteRange: bad texturecolumn" or a crash a few seconds after a level starts.
// Upstream doomgeneric ships without w_merge.c (FEATURE_WAD_MERGE off); this is a compact re-implementation of what it does.
//
// Result of W_MergeFile (lumps keep their wad_file/position/size, only the DIRECTORY ORDER changes):
//   [IWAD normal lumps][PWAD normal lumps][S_START][IWAD sprites not replaced][PWAD sprites][S_END][F_START][IWAD flats not replaced][PWAD flats][F_END]
// A PWAD sprite replaces an IWAD sprite lump when they share the 4-letter sprite name and a frame+rotation pair (rotation 0 = all rotations).
// A PWAD flat replaces the IWAD flat of the same name. Map lumps keep their relative order (they stay contiguous), so MAPxx/E?M? keep working.
// Memory: the temporary arrays live in the zone and are freed again (the camera's malloc never frees).
#include <string.h>
#include <ctype.h>
#include "doomtype.h"
#include "i_system.h"
#include "w_wad.h"
#include "w_merge.h"
#include "z_zone.h"

enum { C_NORMAL = 0, C_SPRITE, C_FLAT, C_SSTART, C_SEND, C_FSTART, C_FEND };

static int is_name(const char *n, const char *w) { return strncasecmp(n, w, 8) == 0; }

static void classify(unsigned lo, unsigned hi, unsigned char *cls) {
    int mode = 0;                                   // 0 outside, 1 in sprites, 2 in flats
    unsigned i;
    for (i = lo; i < hi; i++) {
        const char *n = lumpinfo[i].name;
        if (mode == 0) {
            if (is_name(n, "S_START") || is_name(n, "SS_START")) { cls[i] = C_SSTART; mode = 1; }
            else if (is_name(n, "F_START") || is_name(n, "FF_START")) { cls[i] = C_FSTART; mode = 2; }
            else cls[i] = C_NORMAL;
        } else if (mode == 1) {
            if (is_name(n, "S_END") || is_name(n, "SS_END")) { cls[i] = C_SEND; mode = 0; } else cls[i] = C_SPRITE;
        } else {
            if (is_name(n, "F_END") || is_name(n, "FF_END")) { cls[i] = C_FEND; mode = 0; } else cls[i] = C_FLAT;
        }
    }
}

static int rot_match(char a, char b) { return a == b || a == '0' || b == '0'; }

// do sprite lumps x and y define a common (frame, rotation)? names: SSSS F R [F R]
static int sprite_overlap(const char *x, const char *y) {
    int i, j;
    if (memcmp(x, y, 4) != 0) return 0;
    for (i = 4; i <= 6; i += 2) {
        if (i == 6 && !x[6]) break;
        for (j = 4; j <= 6; j += 2) {
            if (j == 6 && !y[6]) break;
            if (x[i] == y[j] && rot_match(x[i + 1], y[j + 1])) return 1;
        }
    }
    return 0;
}

void W_MergeFile(char *filename) {
    unsigned old = numlumps, n, i, j, m = 0;
    unsigned char *cls;
    unsigned *ord;
    lumpinfo_t *tmp;
    int ss_i = -1, se_i = -1, fs_i = -1, fe_i = -1, pw_sprites = 0, pw_flats = 0;

    if (W_AddFile(filename) == NULL) return;
    n = numlumps;
    cls = Z_Malloc(n, PU_STATIC, NULL);
    memset(cls, 0, n);
    classify(0, old, cls);                          // IWAD (everything loaded so far)
    classify(old, n, cls);                          // the PWAD just added
    for (i = old; i < n; i++) { if (cls[i] == C_SPRITE) pw_sprites++; else if (cls[i] == C_FLAT) pw_flats++; }
    if (!pw_sprites && !pw_flats) { Z_Free(cls); return; }      // nothing to merge: appended like -file

    // markers: prefer the earlier (IWAD) ones so the lump names stay the standard S_START/S_END/F_START/F_END
    for (i = 0; i < n; i++) {
        if (cls[i] == C_SSTART && ss_i < 0) ss_i = (int)i;
        if (cls[i] == C_SEND && se_i < 0) se_i = (int)i;
        if (cls[i] == C_FSTART && fs_i < 0) fs_i = (int)i;
        if (cls[i] == C_FEND && fe_i < 0) fe_i = (int)i;
    }
    ord = Z_Malloc(n * sizeof(unsigned), PU_STATIC, NULL);
    for (i = 0; i < n; i++) if (cls[i] == C_NORMAL) ord[m++] = i;         // IWAD normal lumps, then the PWAD's (directory order is kept)
    if (ss_i >= 0 && se_i >= 0) {
        ord[m++] = (unsigned)ss_i;
        for (i = 0; i < old; i++) if (cls[i] == C_SPRITE) {
            int replaced = 0;
            for (j = old; j < n && !replaced; j++) if (cls[j] == C_SPRITE && sprite_overlap(lumpinfo[i].name, lumpinfo[j].name)) replaced = 1;
            if (!replaced) ord[m++] = i;
        }
        for (i = old; i < n; i++) if (cls[i] == C_SPRITE) ord[m++] = i;
        ord[m++] = (unsigned)se_i;
    }
    if (fs_i >= 0 && fe_i >= 0) {
        ord[m++] = (unsigned)fs_i;
        for (i = 0; i < old; i++) if (cls[i] == C_FLAT) {
            int replaced = 0;
            for (j = old; j < n && !replaced; j++) if (cls[j] == C_FLAT && strncasecmp(lumpinfo[i].name, lumpinfo[j].name, 8) == 0) replaced = 1;
            if (!replaced) ord[m++] = i;
        }
        for (i = old; i < n; i++) if (cls[i] == C_FLAT) ord[m++] = i;
        ord[m++] = (unsigned)fe_i;
    }
    tmp = Z_Malloc(m * sizeof(lumpinfo_t), PU_STATIC, NULL);
    for (i = 0; i < m; i++) tmp[i] = lumpinfo[ord[i]];
    memcpy(lumpinfo, tmp, m * sizeof(lumpinfo_t));
    numlumps = m;                                   // lumps dropped (replaced IWAD sprites/flats and the PWAD's own markers) are simply gone
    Z_Free(tmp); Z_Free(ord); Z_Free(cls);
    W_GenerateHashTable();                          // the order changed (and 'next' links point into lumpinfo)
}

// NWT-style merging is not needed by this port: both entry points do the same merge.
void W_NWTMergeFile(char *filename, int flags) { (void)flags; W_MergeFile(filename); }
void W_NWTDashMerge(char *filename) { W_MergeFile(filename); }
