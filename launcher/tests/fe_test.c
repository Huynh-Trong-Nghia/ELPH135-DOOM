// PC test of the front-end menu logic (doom_fe_glue.h) with a fake card in /tmp/fe and recorded drawing calls.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#define CARD "/tmp/fe"
static void mapp(const char *p, char *out, int n) { if ((p[0] == 'A' || p[0] == 'a') && p[1] == '/') p += 2; snprintf(out, n, CARD "/%s", p); }
static int fe_open(const char *p) { char b[512]; mapp(p, b, sizeof b); return open(b, O_RDONLY, 0); }
static int card_exists(const char *p) { int fd = fe_open(p); if (fd >= 0) close(fd); return fd >= 0; }
static int card_read(const char *p, char *buf, int max) { int fd = fe_open(p), r; if (fd < 0) return -1; r = (int)read(fd, buf, max); close(fd); return r; }
#define WC_OPEN(p)          fe_open(p)
#define WC_READ(fd, b, n)   read((fd), (b), (n))
#define WC_SEEK(fd, o, w)   lseek((fd), (o), (w))
#define WC_CLOSE(fd)        close(fd)
#define SEL_EXISTS(p)       card_exists(p)
#define SEL_READ(p, b, m)   card_read((p), (b), (m))
#include "../modules/games/doom_wadcheck.h"
#include "../modules/games/doom_select.h"
static int started, exited, browse = -1, cfgwrites;
static char lastcfg[32], lastcfgtext[32];
static void cfgw(const char *n, const char *t, int len) { char b[512]; FILE *f; mapp(n, b, sizeof b); f = fopen(b, "wb"); fwrite(t, 1, len, f); fclose(f); cfgwrites++; snprintf(lastcfg, sizeof lastcfg, "%s", n); snprintf(lastcfgtext, sizeof lastcfgtext, "%.*s", len, t); }
static char ui_item[8][40], ui_path[8][96], ui_status[8][96], ui_foot[96]; static int ui_sel, ui_enabled[8], ui_plevel[8], ui_slevel[8], ui_draws;
#define FE_CFG(n, t, l)       cfgw((n), (t), (l))
#define FE_START()            (started++)
#define FE_EXIT()             (exited++)
#define FE_BROWSE(k)          (browse = (k))
static int engine_flag = 0;
#define FE_ENGINE()           (engine_flag)
#define FE_ENGINE_TOGGLE()    (engine_flag ^= 1)
#define FE_UI_BEGIN()         do { int _i; for (_i = 0; _i < 8; _i++) { ui_path[_i][0] = 0; ui_status[_i][0] = 0; } ui_draws++; } while (0)
#define FE_UI_ITEM(r, l, s, e) do { snprintf(ui_item[r], 40, "%s", l); if (s) ui_sel = (r); ui_enabled[r] = (e); } while (0)
#define FE_UI_PATH(r, t, l)   do { snprintf(ui_path[r], 96, "%s", t); ui_plevel[r] = (l); } while (0)
#define FE_UI_STATUS(i, t, l) do { snprintf(ui_status[i], 96, "%s", t); ui_slevel[i] = (l); } while (0)
#define FE_UI_ERR(i, t)       ((void)0)
#define FE_UI_FOOT(t)         snprintf(ui_foot, 96, "%s", t)
#define FE_UI_END()           ((void)0)
#include "../modules/games/doom_fe_glue.h"

static int fails, total;
#define CHK(c, ...) do { total++; if (!(c)) { fails++; printf("  [FAIL] " __VA_ARGS__); printf("\n"); } } while (0)
static void put32(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f); }
static void mk(const char *name, const char *sig, const char **names, int n) {      // synthetic WAD (PLAYPAL gets 16 bytes of data, everything else is empty)
    char path[512]; FILE *f; int i, total = 0, pos = 12; mapp(name, path, sizeof path);
    for (i = 0; i < n; i++) if (!strcmp(names[i], "PLAYPAL")) total += 16;
    f = fopen(path, "wb"); fwrite(sig, 1, 4, f); put32(f, n); put32(f, 12 + total);
    for (i = 0; i < n; i++) if (!strcmp(names[i], "PLAYPAL")) { int k; for (k = 0; k < 16; k++) fputc(0, f); }
    for (i = 0; i < n; i++) { char b[8] = { 0 }; int sz = !strcmp(names[i], "PLAYPAL") ? 16 : 0; strncpy(b, names[i], 8); put32(f, sz ? pos : 0); put32(f, sz); fwrite(b, 1, 8, f); pos += sz; }
    fclose(f);
}
static void card_reset(void) { system("rm -rf " CARD "; mkdir -p " CARD "/WADS"); started = exited = 0; browse = -1; cfgwrites = 0; }
static void cfg(const char *n, const char *t) { cfgw(n, t, (int)strlen(t)); }
static void doom2(void) { const char *a[] = { "PLAYPAL", "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP", "F_END" }; mk("DOOM2.WAD", "IWAD", a, 13); }
static void doom1(void) { const char *a[] = { "PLAYPAL", "E1M1", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP", "F_END" }; mk("DOOM.WAD", "IWAD", a, 13); }
static void pwad_xx(const char *name) { const char *a[] = { "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP" }; mk(name, "PWAD", a, 11); }
static void pwad_gz(const char *name) { const char *a[] = { "DECORATE", "MAP01", "TEXTMAP" }; mk(name, "PWAD", a, 3); }
static void key(int k) { fe_key(k); if (fe.dirty) fe_draw(); }

int main(void) {
    printf("T1 empty card\n"); card_reset(); fe_init(); fe_draw();
    CHK(fe.level == WC_FATAL && !fe.s.iwad[0], "no IWAD -> fatal");
    CHK(strstr(ui_path[1], "(none found)") != NULL, "WAD line says none found ('%s')", ui_path[1]);
    key(FE_K_SET); CHK(!started && strstr(ui_status[0], "Cannot start") != NULL, "START refused with a reason ('%s')", ui_status[0]);
    CHK(!ui_enabled[0], "START greyed out");

    printf("T2 Doom 2 IWAD only\n"); card_reset(); doom2(); fe_init(); fe_draw();
    CHK(fe.level == WC_OK, "level ok (%d)", fe.level);
    CHK(!strcmp(ui_item[0], "START GAME") && !strcmp(ui_item[1], "CHOOSE WAD") && !strcmp(ui_item[2], "CHOOSE PWAD") && !strcmp(ui_item[3], "CHOOSE DEH") && !strcmp(ui_item[4], "EXIT"), "five items");
    CHK(!strcmp(ui_path[1], "A/DOOM2.WAD  (auto)"), "WAD path shown: '%s'", ui_path[1]);
    CHK(!strcmp(ui_path[2], "none") && !strcmp(ui_path[3], "none"), "PWAD/DEH none ('%s' '%s')", ui_path[2], ui_path[3]);
    CHK(strstr(ui_status[0], "Ready") != NULL, "status: '%s'", ui_status[0]);
    key(FE_K_SET); CHK(started == 1, "START starts");

    printf("T3 navigation\n"); fe_init(); fe_draw();
    key(FE_K_UP); CHK(ui_sel == 4, "UP from START wraps to EXIT"); key(FE_K_DOWN); CHK(ui_sel == 0, "DOWN wraps back");
    key(FE_K_DOWN); key(FE_K_SET); CHK(browse == 0, "SET on CHOOSE WAD asks for the IWAD browser (%d)", browse);
    key(FE_K_DOWN); key(FE_K_SET); CHK(browse == 1, "CHOOSE PWAD -> PWAD browser");
    key(FE_K_DOWN); key(FE_K_SET); CHK(browse == 2, "CHOOSE DEH -> DEH browser");
    exited = 0; key(FE_K_DOWN); key(FE_K_SET); CHK(exited == 1, "EXIT leaves"); exited = 0; key(FE_K_MENU); CHK(exited == 1, "MENU leaves too");

    printf("T4 a compatible PWAD, DEH auto-paired\n"); card_reset(); doom2(); pwad_xx("MYMAP.WAD"); cfg("DOOMPWAD.CFG", "MYMAP.WAD\n"); { FILE *f = fopen(CARD "/MYMAP.DEH", "w"); fputs("Patch File for DeHackEd v3.0\n", f); fclose(f); }
    fe_init(); fe_draw();
    CHK(fe.level == WC_OK && !strcmp(ui_path[2], "A/MYMAP.WAD") && strstr(ui_path[3], "A/MYMAP.DEH") && strstr(ui_path[3], "(paired)"), "pwad '%s' deh '%s' level %d", ui_path[2], ui_path[3], fe.level);

    printf("T5 PWAD/IWAD mismatch is refused\n"); card_reset(); doom1(); pwad_xx("MYMAP.WAD"); cfg("DOOMPWAD.CFG", "MYMAP.WAD\n"); fe_init(); fe_draw();
    CHK(fe.level == WC_FATAL, "MAPxx PWAD on an ExMy IWAD -> fatal (%d)", fe.level);
    { int i, found = 0; for (i = 0; i < 4; i++) if (strstr(ui_status[i], "DOOM2.WAD")) found = 1; CHK(found, "the reason names DOOM2.WAD ('%s')", ui_status[0]); }
    key(FE_K_SET); CHK(!started && fe.asking && strstr(ui_status[0], "Run anyway") != NULL && strstr(ui_status[0], "DOOM2.WAD") != NULL, "START asks, names the problem ('%s')", ui_status[0]);
    key(FE_K_DOWN); CHK(!started, "other key = no");
    key(FE_K_SET); key(FE_K_SET); CHK(started == 1, "SET = yes: a real problem is only a warning, the game starts"); started = 0;
    key(FE_K_DOWN); key(FE_K_DOWN); cfgwrites = 0; key(FE_K_LEFT);
    CHK(cfgwrites == 1 && !strcmp(lastcfg, "DOOMPWAD.CFG") && fe.s.npwad == 0 && fe.level == WC_OK, "LEFT on CHOOSE PWAD forgets it -> ok again (%s, level %d)", lastcfg, fe.level);
    key(FE_K_UP); key(FE_K_UP); key(FE_K_SET); CHK(started == 1, "now START works");

    printf("T6 GZDoom PWAD: warned, then asks for confirmation (not refused)\n"); card_reset(); doom2(); pwad_gz("GZ.WAD"); cfg("DOOMPWAD.CFG", "GZ.WAD\n"); fe_init(); fe_draw();
    CHK(fe.level == WC_WARN && fe.need_confirm && strstr(ui_status[0], "GZDoom") != NULL, "flagged as a warning: '%s' (level %d)", ui_status[0], fe.level);
    key(FE_K_SET); CHK(!started && fe.asking && strstr(ui_status[0], "Run anyway") != NULL, "START asks first ('%s')", ui_status[0]);
    key(FE_K_DOWN); CHK(!started && !fe.asking, "any other key answers no");
    key(FE_K_SET); CHK(!started && fe.asking, "asks again");
    key(FE_K_SET); CHK(started == 1 && !fe.asking, "SET answers yes -> the game starts");

    printf("T11 a PWAD chosen in the WAD slot is used as a PWAD on the IWAD found on the card\n"); card_reset(); doom2(); pwad_xx("NERVE.WAD"); cfg("DOOMWAD.CFG", "NERVE.WAD\n"); fe_init(); fe_draw();
    CHK(!strcmp(fe.s.iwad, "A/DOOM2.WAD") && fe.s.npwad == 1 && !strcmp(fe.s.pwad[0], "A/NERVE.WAD") && fe.level != WC_FATAL, "iwad '%s' npwad %d pwad0 '%s' level %d", fe.s.iwad, fe.s.npwad, fe.s.pwad[0], fe.level);
    key(FE_K_SET); CHK(started == 1, "starts without any question"); started = 0;

    printf("T12 VIDEO button = add another PWAD / DEH (multi-file)\n"); card_reset(); doom2(); fe_init(); fe_draw();
    key(FE_K_DOWN); key(FE_K_DOWN); browse = -1; key(FE_K_VIDEO); CHK(browse == 3, "VIDEO on CHOOSE PWAD -> add-PWAD browser (%d)", browse);
    key(FE_K_DOWN); browse = -1; key(FE_K_VIDEO); CHK(browse == 4, "VIDEO on CHOOSE DEH -> add-DEH browser (%d)", browse);
    key(FE_K_UP); key(FE_K_UP); browse = -1; key(FE_K_VIDEO); CHK(browse == -1 && strstr(fe.msg, "VIDEO:") != NULL, "VIDEO elsewhere only explains ('%s')", fe.msg);
    {   char out[400]; int r;
        r = sel_cfg_add("", 0, "A/P/E1A.WAD", 4, out, sizeof out);                               CHK(r > 0 && !strcmp(out, "A/P/E1A.WAD\n"), "add to an empty list");
        { char old[400]; strcpy(old, out); r = sel_cfg_add(old, (int)strlen(old), "A/P/E1B.WAD", 4, out, sizeof out); }
        CHK(r > 0 && !strcmp(out, "A/P/E1A.WAD\nA/P/E1B.WAD\n"), "second file appended after the first (load order kept): '%s'", out);
        { char old[400]; strcpy(old, out); r = sel_cfg_add(old, (int)strlen(old), "a/p/e1b.wad", 4, out, sizeof out); } CHK(r == -1, "duplicate (any case) refused (%d)", r);
        r = sel_cfg_add("1.WAD\n2.WAD\n3.WAD\n4.WAD\n", 20, "5.WAD", 4, out, sizeof out);       CHK(r == -2, "a full list refuses (%d)", r);
        r = sel_cfg_add("NONE\n", 5, "X.DEH", 6, out, sizeof out);                               CHK(r > 0 && !strcmp(out, "X.DEH\n"), "NONE / AUTO keywords dropped: '%s'", out);
        r = sel_cfg_add("\n", 1, "Y.WAD", 4, out, sizeof out);                                     CHK(r > 0 && !strcmp(out, "Y.WAD\n"), "'forgotten' (blank) list starts again");
    }

    printf("T13 VIDEO on START GAME switches the engine (Vanilla <-> Boom)\n"); card_reset(); doom2(); fe_init(); fe_draw(); engine_flag = 0;
    key(FE_K_VIDEO); CHK(engine_flag == 1 && browse == -1, "VIDEO on START GAME -> Boom engine (%d)", engine_flag);
    key(FE_K_VIDEO); CHK(engine_flag == 0, "again -> vanilla (%d)", engine_flag);
    key(FE_K_DOWN); engine_flag = 0; key(FE_K_VIDEO); CHK(engine_flag == 0, "VIDEO on another row does not switch the engine");

    printf("T7 chosen files, several PWADs, long paths, missing files\n"); card_reset(); doom2(); pwad_xx("A1.WAD"); pwad_xx("WADS/A2.WAD");
    cfg("DOOMWAD.CFG", "DOOM2.WAD\n"); cfg("DOOMPWAD.CFG", "WADS/A2.WAD\nA1.WAD\nGONE.WAD\n"); fe_init(); fe_draw();
    CHK(strstr(ui_path[1], "(chosen)") != NULL, "IWAD marked chosen ('%s')", ui_path[1]);
    CHK(strstr(ui_path[2], "A/WADS/A2.WAD") && strstr(ui_path[2], "+1 more"), "PWAD list: '%s'", ui_path[2]);
    { int i, found = 0; for (i = 0; i < 4; i++) if (strstr(ui_status[i], "GONE.WAD")) found = 1; CHK(found, "missing PWAD reported"); }
    cfg("DOOMPWAD.CFG", "WADS/A_VERY_LONG_FOLDER_NAME_FOR_TESTING/ANOTHER_LONG_FOLDER/THE_FILE_NAME.WAD\n"); fe_refresh();
    { char t[80]; fe_path_line(t, 80, "A/WADS/A_VERY_LONG_FOLDER_NAME_FOR_TESTING/ANOTHER_LONG_FOLDER/THE_FILE_NAME.WAD", 0); CHK(strlen(t) <= 30 && t[0] == '~' && strstr(t, "FILE_NAME.WAD"), "long path shortened from the left: '%s'", t); }

    printf("T8 DEH list\n"); card_reset(); doom2(); { FILE *f = fopen(CARD "/X.DEH", "w"); fputs("Patch File for DeHackEd v3.0\n", f); fclose(f); } cfg("DOOMDEH.CFG", "X.DEH\n"); fe_init(); fe_draw();
    CHK(strstr(ui_path[3], "A/X.DEH") && strstr(ui_path[3], "(chosen)"), "chosen DEH shown: '%s'", ui_path[3]);
    key(FE_K_DOWN); key(FE_K_DOWN); key(FE_K_DOWN); key(FE_K_LEFT); CHK(!strcmp(lastcfg, "DOOMDEH.CFG") && !strcmp(lastcfgtext, "AUTO\n") && fe.s.ndeh == 0, "LEFT on CHOOSE DEH writes AUTO (%s)", lastcfgtext);
    cfg("DOOMDEH.CFG", "NONE\n"); fe_refresh(); fe_draw(); CHK(strstr(ui_path[3], "off") != NULL, "NONE shown as off ('%s')", ui_path[3]);

    printf("T9 damaged IWAD\n"); card_reset(); { FILE *f = fopen(CARD "/DOOM2.WAD", "wb"); fwrite("IWAD", 1, 4, f); put32(f, 100); put32(f, 5000); fclose(f); } fe_init(); fe_draw();
    CHK(fe.level == WC_FATAL, "truncated IWAD is fatal"); key(FE_K_SET); CHK(!started && fe.asking, "asks first"); key(FE_K_SET); CHK(started == 1, "damaged IWAD: may still be tried after confirmation");

    printf("T10 last error of the previous run is shown\n"); card_reset(); doom2(); fe_init();
    { char l[3][72] = { "R_TextureNumForName: SW1BRCOM not found", "", "" }; fe_set_lasterr((const char (*)[72])l, 1); } fe_draw();
    CHK(strstr(ui_status[3], "Last run stopped") != NULL, "banner shown ('%s')", ui_status[3]);
    CHK(strstr(fe.lasterr[0], "SW1BRCOM") != NULL, "text kept");
    printf("%s: %d checks, %d failing\n", fails ? "FRONT-END TEST FAILED" : "ALL FRONT-END TESTS PASSED", total, fails);
    return fails != 0;
}
