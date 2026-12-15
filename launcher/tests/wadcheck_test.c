// PC test for doom_wadcheck.h on real WADs (optional: files are looked up in $WADDIR; missing files are skipped) plus synthetic ones.
//   WADDIR=/path/with/wads gcc launcher/tests/wadcheck_test.c -o wt && ./wt
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../modules/games/doom_wadcheck.h"
static int fails, total, skipped;
#define CHK(c, ...) do { total++; if (!(c)) { fails++; printf("  [FAIL] " __VA_ARGS__); printf("\n"); } } while (0)
static char dir[256] = ".";
static const char *P(const char *f) { static char b[4][512]; static int i; i = (i + 1) & 3; snprintf(b[i], sizeof b[i], "%s/%s", dir, f); return b[i]; }
static int have(const char *f) { FILE *x = fopen(P(f), "rb"); if (x) fclose(x); else skipped++; return x != 0; }
static void put32(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f); }
// synthetic WAD: names[] with sizes (data = zeros, or a PNG signature when name starts with '!')
static void mk(const char *path, const char *sig, const char **names, int n) {
    FILE *f = fopen(path, "wb"); int i, off = 12; fwrite(sig, 1, 4, f); put32(f, n); put32(f, 12);
    for (i = 0; i < n; i++) { int big = (names[i][0] == '!') || !strncmp(names[i], "PLAYPAL", 7) ? 16 : 0; if (names[i][0] == '!') { fwrite("\x89PNG\r\n\x1a\n", 1, 8, f); } else { int k; for (k = 0; k < big; k++) fputc(0, f); } if (names[i][0] == '!') big = 8; off += big; }
    // rewrite directory properly
    fclose(f); f = fopen(path, "wb"); fwrite(sig, 1, 4, f); put32(f, n);
    { int total = 0; for (i = 0; i < n; i++) total += (names[i][0] == '!') ? 8 : (!strncmp(names[i], "PLAYPAL", 7) ? 16 : 0); put32(f, 12 + total); }
    for (i = 0; i < n; i++) { if (names[i][0] == '!') fwrite("\x89PNG\r\n\x1a\n", 1, 8, f); else if (!strncmp(names[i], "PLAYPAL", 7)) { int k; for (k = 0; k < 16; k++) fputc(0, f); } }
    { int pos = 12; for (i = 0; i < n; i++) { const char *nm = names[i] + (names[i][0] == '!'); char b[8] = { 0 }; int sz = (names[i][0] == '!') ? 8 : (!strncmp(names[i], "PLAYPAL", 7) ? 16 : 0); strncpy(b, nm, 8); put32(f, sz ? pos : 0); put32(f, sz); fwrite(b, 1, 8, f); pos += sz; } }
    fclose(f);
}
static void show(const char *what, const wc_verdict_t *v) { int i; printf("  %-34s -> %s", what, v->level == WC_OK ? "OK" : v->level == WC_WARN ? "WARN" : "FATAL"); for (i = 0; i < v->nlines; i++) printf("\n        %s", v->line[i]); printf("\n"); }
int main(void) {
    wc_info_t d2, d1, cy, br, rs, bad, t; wc_verdict_t v;
    const char *e = getenv("WADDIR"); if (e) snprintf(dir, sizeof dir, "%s", e);
    printf("real files (WADDIR=%s)\n", dir);
    if (have("Doom2.wad") && have("DOOM.WAD")) {
        wc_scan(P("Doom2.wad"), &d2); wc_scan(P("DOOM.WAD"), &d1);
        CHK(d2.ok && d2.is_iwad && d2.maps_xx == 32 && d2.maps_exmy == 0 && d2.tex1 == 428 && d2.bad_dir == 0, "Doom2.wad: %d MAPxx, tex1 %d, bad %d", d2.maps_xx, d2.tex1, d2.bad_dir);
        CHK(d1.ok && d1.maps_exmy == 36 && d1.maps_xx == 0 && d1.bad_dir == 0, "DOOM.WAD: %d ExMy, bad %d", d1.maps_exmy, d1.bad_dir);
        wc_judge_iwad(&d2, &v); show("Doom2.wad as IWAD", &v); CHK(v.level == WC_OK, "Doom2 IWAD ok");
        wc_judge_iwad(&d1, &v); show("DOOM.WAD (repaired) as IWAD", &v); CHK(v.level == WC_OK, "DOOM IWAD ok");
        if (have("DOOM3.WAD")) { wc_scan(P("DOOM3.WAD"), &bad); wc_judge_iwad(&bad, &v); show("DOOM3.WAD (damaged) as IWAD", &v); CHK(v.level == WC_FATAL && bad.bad_dir >= 90, "damaged directory detected (%d bad)", bad.bad_dir); }
        if (have("Cyber110.wad")) { wc_scan(P("Cyber110.wad"), &cy); wc_judge(&d2, &cy, &v); show("Cyber110 on Doom2", &v); CHK(v.level != WC_FATAL, "Cyberdreams runs on Doom2"); wc_judge(&d1, &cy, &v); show("Cyber110 on DOOM.WAD (Doom 1)", &v); CHK(v.level == WC_FATAL, "Cyberdreams on a Doom 1 IWAD is refused"); }
        if (have("Backrooms.wad")) { wc_scan(P("Backrooms.wad"), &br); wc_judge(&d2, &br, &v); show("Backrooms on Doom2", &v); CHK(v.level == WC_WARN && v.confirm && (br.flags & WCF_PNG) && (br.flags & WCF_DECORATE), "Backrooms warned + confirm (flags %x)", br.flags); }
        if (have("Resident Doom.wad")) { wc_scan(P("Resident Doom.wad"), &rs); wc_judge(&d2, &rs, &v); show("Resident Doom on Doom2", &v); CHK(v.level == WC_WARN && v.confirm && (rs.flags & WCF_UDMF), "Resident Doom warned + confirm (flags %x)", rs.flags); }
    }
    printf("synthetic files\n");
    { const char *a[] = { "PLAYPAL", "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP", "F_END" };
      mk("/tmp/wc_iwad2.wad", "IWAD", a, 13); wc_scan("/tmp/wc_iwad2.wad", &t); CHK(t.ok && t.maps_xx == 1 && !(t.flags & WCF_NOMAPS_NODES) && t.has_fend && t.has_playpal, "synthetic Doom2-style IWAD scans clean (%u)", t.flags); wc_judge_iwad(&t, &v); CHK(v.level == WC_OK, "...and passes"); }
    { const char *a[] = { "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SECTORS", "MAP02", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SECTORS" };
      mk("/tmp/wc_nonodes.wad", "PWAD", a, 12); wc_scan("/tmp/wc_nonodes.wad", &t); wc_judge(0, &t, &v); show("PWAD without nodes", &v); CHK((t.flags & WCF_NOMAPS_NODES) && v.level == WC_FATAL, "maps without nodes detected"); }
    { const char *a[] = { "E1M1", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP" };
      mk("/tmp/wc_e1.wad", "PWAD", a, 11); wc_scan("/tmp/wc_e1.wad", &t); CHK(t.maps_exmy == 1 && !(t.flags & WCF_NOMAPS_NODES), "ExMy PWAD scans clean"); }
    { const char *a[] = { "PLAYPAL", "MAP01", "TEXTMAP", "ENDMAP" }; mk("/tmp/wc_udmf.wad", "PWAD", a, 4); wc_scan("/tmp/wc_udmf.wad", &t); wc_judge(0, &t, &v); CHK(v.level == WC_WARN && v.confirm && (t.flags & WCF_UDMF) && !(t.flags & WCF_NOMAPS_NODES), "UDMF flagged (warn+confirm), not mistaken for 'no nodes'"); }
    { const char *a[] = { "DECORATE" }; mk("/tmp/wc_dec.wad", "PWAD", a, 1); wc_scan("/tmp/wc_dec.wad", &t); wc_judge(0, &t, &v); CHK(v.level == WC_WARN && v.confirm, "DECORATE flagged (warn+confirm)"); }
    { const char *a[] = { "PLAYPAL" }; mk("/tmp/wc_pal.wad", "PWAD", a, 1); wc_scan("/tmp/wc_pal.wad", &t); wc_judge(0, &t, &v); CHK(v.level == WC_OK, "a resource-only PWAD is fine"); wc_judge_iwad(&t, &v); CHK(v.level == WC_FATAL, "...but is not an IWAD"); }
    CHK(wc_scan("/nonexistent/x.wad", &t) < 0 && !t.ok, "missing file");
    { FILE *f = fopen("/tmp/wc_text.deh", "w"); fputs("Patch File for DeHackEd v3.0\nDoom version = 21\n", f); fclose(f); wc_judge_deh("/tmp/wc_text.deh", &v); CHK(v.level == WC_OK, "text DEH ok");
      f = fopen("/tmp/wc_bin.deh", "wb"); { int i; for (i = 0; i < 200; i++) fputc(i % 7, f); } fclose(f); wc_judge_deh("/tmp/wc_bin.deh", &v); CHK(v.level == WC_WARN, "binary DEH warned");
      wc_judge_deh("/tmp/wc_none.deh", &v); CHK(v.level == WC_FATAL, "missing DEH"); }
    printf("%s: %d checks, %d failing (%d real files skipped)\n", fails ? "WADCHECK TEST FAILED" : "ALL WADCHECK TESTS PASSED", total, fails, skipped);
    return fails != 0;
}
