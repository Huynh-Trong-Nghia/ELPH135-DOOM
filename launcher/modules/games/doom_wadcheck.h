// doom_wadcheck.h - "will this WAD / PWAD combination run on the vanilla DOOM engine of this port?"
// Pure C, no CHDK includes: the front-end menu (gui_doom.c) uses it on the camera before the game starts, the PC test (launcher/tests/wadcheck_test.c)
// runs it on real files. File access goes through four macros (defaults: POSIX open/read/lseek/close).
//
//   wc_scan(path, &info)          read header + lump directory (+ a few samples) of one WAD
//   wc_judge(&iwad, &pwad, ...)   compare a PWAD with the IWAD it is meant for -> severity + one-line reasons
//   wc_judge_iwad(&iwad, ...)     sanity of the IWAD alone
//
// Severity: WC_OK / WC_WARN (may run, expect trouble) / WC_FATAL (will stop with an error or garbage - the front-end refuses to start).
#ifndef DOOM_WADCHECK_H
#define DOOM_WADCHECK_H

#ifndef WC_OPEN
#include <fcntl.h>
#include <unistd.h>
#define WC_OPEN(p)          open((p), O_RDONLY, 0)
#define WC_READ(fd, b, n)   read((fd), (b), (n))
#define WC_SEEK(fd, o, w)   lseek((fd), (o), (w))
#define WC_CLOSE(fd)        close(fd)
#endif

#define WC_OK    0
#define WC_WARN  1
#define WC_FATAL 2

#define WCF_UDMF     0x01     // TEXTMAP: UDMF map (ZDoom)
#define WCF_ACS      0x02     // BEHAVIOR / SCRIPTS: ACS (Hexen format map)
#define WCF_DECORATE 0x04     // DECORATE / ZSCRIPT: ZDoom actors
#define WCF_ZNODES   0x08     // ZNODES / XNODES
#define WCF_PNG      0x10     // PNG graphics inside the WAD
#define WCF_MAPINFO  0x20     // MAPINFO / ZMAPINFO / UMAPINFO
#define WCF_DEH      0x40     // DEHACKED lump (loaded by the port)
#define WCF_NOMAPS_NODES 0x80 // some map has no SEGS/SSECTORS/NODES (needs a node builder: ZDoom builds them on load)

typedef struct {
    int      ok;              // header parsed
    int      is_iwad;         // header says IWAD
    int      nlumps;
    long     size;            // file size in bytes
    int      bad_dir;         // directory entries with a non-printable name or data outside the file
    int      maps_xx;         // MAPnn markers (Doom 2 style)
    int      maps_exmy;       // ExMy markers (Doom 1 style)
    int      tex1;            // entries in TEXTURE1, -1 if none
    int      has_playpal;
    int      has_fend;        // F_END present (a truncated or damaged IWAD usually loses it)
    unsigned flags;
} wc_info_t;

static int wc_le32(const unsigned char *p) { return (int)((unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24)); }
static int wc_is(const unsigned char *e, const char *n) { int k; for (k = 0; k < 8; k++) { if (!n[k]) return e[k] == 0; if (e[k] != (unsigned char)n[k]) return 0; } return 1; }
static int wc_isdig(int c) { return c >= '0' && c <= '9'; }

// Returns 0 on success (info->ok = 1), -1 if the file cannot be opened or is not a WAD.
static int wc_scan(const char *path, wc_info_t *w) {
    unsigned char h[12], de[16 * 16], ent[16], mg[4];
    int fd, n, off, i, k, samples;
    int in_map = 0, m_things = 0, m_seg = 0, m_ss = 0, m_nodes = 0, m_udmf = 0, m_after = 0;     // node check of the map being read
    long sz;
    w->ok = 0; w->is_iwad = 0; w->nlumps = 0; w->size = 0; w->bad_dir = 0; w->maps_xx = 0; w->maps_exmy = 0; w->tex1 = -1;
    w->has_playpal = 0; w->has_fend = 0; w->flags = 0;
    fd = WC_OPEN(path);
    if (fd < 0) return -1;
    sz = WC_SEEK(fd, 0, 2);
    WC_SEEK(fd, 0, 0);
    if (WC_READ(fd, h, 12) != 12 || (h[0] != 'P' && h[0] != 'I') || h[1] != 'W' || h[2] != 'A' || h[3] != 'D') { WC_CLOSE(fd); return -1; }
    n = wc_le32(h + 4); off = wc_le32(h + 8);
    if (n <= 0 || n > 65536 || off < 12 || (sz > 0 && (long)off + (long)n * 16 > sz)) { w->ok = 1; w->is_iwad = (h[0] == 'I'); w->nlumps = n; w->size = sz; w->bad_dir = n > 0 ? n : 1; WC_CLOSE(fd); return 0; }
    w->ok = 1; w->is_iwad = (h[0] == 'I'); w->nlumps = n; w->size = sz;
    for (i = 0; i < n; i += 16) {
        int cnt = n - i < 16 ? n - i : 16;
        if (WC_SEEK(fd, off + i * 16, 0) < 0 || WC_READ(fd, de, cnt * 16) != cnt * 16) { w->bad_dir += n - i; break; }
        for (k = 0; k < cnt; k++) {
            const unsigned char *e = de + k * 16, *nm = e + 8;
            int p = wc_le32(e), s = wc_le32(e + 4), j, bad = 0;
            for (j = 0; j < 8 && nm[j]; j++) if (nm[j] < 32 || nm[j] > 126) bad = 1;          // (some WADs have names with a blank)
            if (nm[0] == 0) bad = 1;
            if (p < 0 || s < 0 || (sz > 0 && (long)p + s > sz)) bad = 1;
            if (bad) { w->bad_dir++; continue; }
            if (in_map) {                                                // lumps following a map marker
                if (wc_is(nm, "THINGS")) m_things = 1; else if (wc_is(nm, "SEGS")) m_seg = 1; else if (wc_is(nm, "SSECTORS")) m_ss = 1;
                else if (wc_is(nm, "NODES")) m_nodes = 1; else if (wc_is(nm, "TEXTMAP") || wc_is(nm, "BEHAVIOR")) m_udmf = 1;
                if (++m_after >= 10) { if (m_things && !m_udmf && !(m_seg && m_ss && m_nodes)) w->flags |= WCF_NOMAPS_NODES; in_map = 0; }
            }            if ((nm[0] == 'M' && nm[1] == 'A' && nm[2] == 'P' && wc_isdig(nm[3]) && wc_isdig(nm[4]) && nm[5] == 0) ||
                (nm[0] == 'E' && wc_isdig(nm[1]) && nm[2] == 'M' && wc_isdig(nm[3]) && nm[4] == 0)) {
                if (in_map && m_things && !m_udmf && !(m_seg && m_ss && m_nodes)) w->flags |= WCF_NOMAPS_NODES;   // previous map ended without nodes
                in_map = 1; m_things = m_seg = m_ss = m_nodes = m_udmf = m_after = 0;
                if (nm[0] == 'M') w->maps_xx++; else w->maps_exmy++;
            }
            if (wc_is(nm, "TEXTMAP"))  w->flags |= WCF_UDMF;
            if (wc_is(nm, "BEHAVIOR") || wc_is(nm, "SCRIPTS")) w->flags |= WCF_ACS;
            if (wc_is(nm, "DECORATE") || wc_is(nm, "ZSCRIPT")) w->flags |= WCF_DECORATE;
            if (wc_is(nm, "ZNODES") || wc_is(nm, "XNODES"))    w->flags |= WCF_ZNODES;
            if (wc_is(nm, "MAPINFO") || wc_is(nm, "ZMAPINFO") || wc_is(nm, "UMAPINFO")) w->flags |= WCF_MAPINFO;
            if (wc_is(nm, "DEHACKED")) w->flags |= WCF_DEH;
            if (wc_is(nm, "PLAYPAL"))  w->has_playpal = 1;
            if (wc_is(nm, "F_END") || wc_is(nm, "FF_END")) w->has_fend = 1;
            if (wc_is(nm, "TEXTURE1") && s >= 4) {                       // texture count = first int of the lump
                unsigned char tc[4]; long here = off + (long)i * 16;
                if (WC_SEEK(fd, p, 0) >= 0 && WC_READ(fd, tc, 4) == 4) w->tex1 = wc_le32(tc);
                WC_SEEK(fd, here, 0);                                       // the chunk is already in 'de': position is irrelevant, next loop seeks
            }
        }
    }
    if (in_map && m_things && !m_udmf && !(m_seg && m_ss && m_nodes)) w->flags |= WCF_NOMAPS_NODES;
    // PNG graphics: ZDoom WADs often store sprites/HUD as PNG; sample 24 evenly spread lumps
    for (i = 0, samples = 0; i < 24 && n > 24 && !(w->flags & WCF_PNG); i++) {
        int ix = (int)(((long)i * (n - 1)) / 23), p, s;
        if (WC_SEEK(fd, off + ix * 16, 0) < 0 || WC_READ(fd, ent, 16) != 16) break;
        p = wc_le32(ent); s = wc_le32(ent + 4);
        if (s > 8 && p > 12 && WC_SEEK(fd, p, 0) >= 0 && WC_READ(fd, mg, 4) == 4 && mg[0] == 0x89 && mg[1] == 'P' && mg[2] == 'N' && mg[3] == 'G') w->flags |= WCF_PNG;
    }
    WC_CLOSE(fd);
    return 0;
}

// ---- verdicts -------------------------------------------------------------------------------------------------------------------------
// A verdict carries up to 3 short lines (<= 70 chars each) so that the front-end can print them under the menu.
typedef struct { int level; int nlines; char line[3][128]; int confirm; } wc_verdict_t;   // confirm: 1 = may run, but the player must say yes first (PWAD made for GZDoom)

static void wc_put(wc_verdict_t *v, int level, const char *a, const char *b) {
    int i = 0, k = 0;
    if (level > v->level) v->level = level;
    if (v->nlines >= 3) return;
    while (a && *a && i < 126) v->line[v->nlines][i++] = *a++;
    while (b && b[k] && i < 126) v->line[v->nlines][i++] = b[k++];
    v->line[v->nlines][i] = 0; v->nlines++;
}
static void wc_zflags(char *out, unsigned f) {      // " UDMF ACS DECORATE ZNODES PNG"
    static const struct { unsigned bit; const char *t; } z[] = { { WCF_UDMF, "UDMF " }, { WCF_ACS, "ACS " }, { WCF_DECORATE, "DECORATE " }, { WCF_ZNODES, "ZNODES " }, { WCF_PNG, "PNG " } };
    int i, k, q = 0;
    for (i = 0; i < 5; i++) if (f & z[i].bit) for (k = 0; z[i].t[k]; k++) out[q++] = z[i].t[k];
    out[q] = 0;
}

static void wc_judge_iwad(const wc_info_t *iw, wc_verdict_t *v) {
    v->level = WC_OK; v->nlines = 0; v->confirm = 0;
    if (!iw->ok) { wc_put(v, WC_FATAL, "IWAD not found or not a WAD file", 0); return; }
    if (!iw->is_iwad) wc_put(v, WC_FATAL, "This is a PWAD (patch): choose an IWAD such as DOOM2.WAD", 0);
    if (iw->bad_dir > 0) { wc_put(v, WC_FATAL, "IWAD is damaged (truncated or corrupt file)", 0); return; }
    if (iw->maps_xx + iw->maps_exmy == 0) wc_put(v, WC_FATAL, "IWAD has no maps: not a playable game", 0);
    else if (!iw->has_playpal) wc_put(v, WC_FATAL, "IWAD has no PLAYPAL: not a DOOM IWAD", 0);
    else if (!iw->has_fend) wc_put(v, WC_FATAL, "IWAD is damaged: F_END is missing", 0);
}

static void wc_judge(const wc_info_t *iw, const wc_info_t *pw, wc_verdict_t *v) {
    char z[48];
    v->level = WC_OK; v->nlines = 0; v->confirm = 0;
    if (!pw->ok) { wc_put(v, WC_FATAL, "PWAD not found or not a WAD file", 0); return; }
    if (pw->bad_dir > 0) { wc_put(v, WC_FATAL, "PWAD is damaged (truncated or corrupt file)", 0); return; }
    if (pw->is_iwad) wc_put(v, WC_WARN, "This PWAD is really an IWAD: it duplicates the game", 0);
    if (pw->flags & (WCF_UDMF | WCF_ACS | WCF_DECORATE | WCF_ZNODES | WCF_PNG)) {
        wc_zflags(z, pw->flags);
        // NOT fatal: many "GZDoom" mods (REKKR, DOOM 4 Vanilla ...) only carry optional ZDoom lumps and run fine on a vanilla engine.
        // The player is warned and asked to confirm (v->confirm) instead of being refused.
        wc_put(v, WC_WARN, "PWAD may need GZDoom (could still run): ", z);
        v->confirm = 1;
    }
    if (pw->flags & WCF_NOMAPS_NODES) wc_put(v, WC_FATAL, "PWAD maps have no BSP nodes (needs a node builder)", 0);
    if (iw && iw->ok) {
        if (pw->maps_xx > 0 && iw->maps_xx == 0 && iw->maps_exmy > 0) wc_put(v, WC_FATAL, "PWAD has MAPxx maps: use DOOM2.WAD as the IWAD", 0);
        else if (pw->maps_exmy > 0 && iw->maps_exmy == 0 && iw->maps_xx > 0) wc_put(v, WC_FATAL, "PWAD has ExMy maps: use DOOM.WAD or DOOM1.WAD", 0);
        if (pw->tex1 >= 0 && iw->tex1 > 0 && pw->tex1 < iw->tex1) wc_put(v, WC_WARN, "PWAD replaces the texture list: some may be missing", 0);
    }
}

// DEHACKED file: cheap look at the first bytes (a patch is text).
static int wc_judge_deh(const char *path, wc_verdict_t *v) {
    unsigned char b[256]; int fd, n, i, bin = 0;
    v->level = WC_OK; v->nlines = 0; v->confirm = 0;
    fd = WC_OPEN(path);
    if (fd < 0) { wc_put(v, WC_FATAL, "DEH patch file not found", 0); return WC_FATAL; }
    n = (int)WC_READ(fd, b, sizeof b); WC_CLOSE(fd);
    if (n <= 0) { wc_put(v, WC_WARN, "DEH patch file is empty", 0); return WC_WARN; }
    for (i = 0; i < n; i++) if (b[i] < 9 || (b[i] > 13 && b[i] < 32 && b[i] != 26)) bin++;
    if (bin * 10 > n) wc_put(v, WC_WARN, "DEH patch does not look like text (binary?)", 0);
    return v->level;
}

#endif
