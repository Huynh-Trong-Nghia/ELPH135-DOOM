// Renders the front-end's real drawing code (doom_fe_draw.h) on a PC into /tmp/fe_*.ppm so the layout can be inspected without a camera, and checks
// that something sensible was drawn.   gcc launcher/tests/fe_render.c -o fer && ./fer   (convert: python3 -c "from PIL import Image; Image.open('/tmp/fe_ok.ppm').resize((720,540)).save('/tmp/fe_ok.png')")
// Put a DOOMBG.BIN (tools/make_menu_bg.py) in /tmp/fe to see a background picture instead of the generated brick wall.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#define COLOR_FMT 1
#define COLOR_FMT_UYVYYY 1
static unsigned char vpbuf[1080 * 240];
static unsigned char *vid_get_viewport_active_buffer(void) { return vpbuf; }
static int vid_get_viewport_byte_width(void) { return 1080; }
static int vid_get_viewport_height(void) { return 240; }
static void cfg_save(const char *n, const char *t, int l) { char b[256]; FILE *f; snprintf(b, sizeof b, "/tmp/fe/%s", n); f = fopen(b, "wb"); fwrite(t, 1, l, f); fclose(f); }
#include "../modules/games/doom_font8x16.h"
#define open(p, f, m) fe_posix_open(p, f, m)
static int fe_posix_open(const char *p, int f, int m) { char b[512]; if ((p[0] == 'A' || p[0] == 'a') && p[1] == '/') p += 2; snprintf(b, sizeof b, "/tmp/fe/%s", p); return (open)(b, f, m); }

#include <time.h>
static unsigned clock_key(void); static void clock_draw(int x, int y, int hx);       // doom_clock.h (included after doom_fe_draw.h, as in gui_doom.c)
#include "../modules/games/doom_fe_draw.h"
static int VP_BW = 1080, VP_H = 240;
static struct tm fake_t = { 0, 0, 12, 1, 0, 100 };
struct tm *get_localtime(void) { return &fake_t; }
unsigned long get_batt_perc(void) { return 100; }
#include "../modules/games/doom_clock.h"
static char g_full[12288]; static int g_full_n = 0;
#include "../modules/games/doom_logview.h"
static void save(const char *name) {
    FILE *f = fopen(name, "wb"); int x, y; fprintf(f, "P6\n720 240\n255\n");
    for (y = 0; y < 240; y++) for (x = 0; x < 720; x++) {
        const unsigned char *g = vpbuf + y * 1080 + (x >> 2) * 6; int u = (signed char)g[0], v = (signed char)g[2], yy = g[(x & 3) == 0 ? 1 : (x & 3) == 1 ? 3 : (x & 3) == 2 ? 4 : 5];
        int r = yy + (v * 256) / 183, b = yy + (u * 256) / 144, gg = (int)((yy * 256 - 77 * r - 29 * b) / 150);
        r = r < 0 ? 0 : r > 255 ? 255 : r; gg = gg < 0 ? 0 : gg > 255 ? 255 : gg; b = b < 0 ? 0 : b > 255 ? 255 : b;
        fputc(r, f); fputc(gg, f); fputc(b, f);
    }
    fclose(f);
}
static void put32(FILE *f, int v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc((v >> 24) & 255, f); }
static void mk(const char *name, const char *sig, const char **names, int n) {
    char path[512]; FILE *f; int i, total = 0, pos = 12; snprintf(path, sizeof path, "/tmp/fe/%s", name);
    for (i = 0; i < n; i++) if (!strcmp(names[i], "PLAYPAL")) total += 16;
    f = fopen(path, "wb"); fwrite(sig, 1, 4, f); put32(f, n); put32(f, 12 + total);
    for (i = 0; i < n; i++) if (!strcmp(names[i], "PLAYPAL")) { int k; for (k = 0; k < 16; k++) fputc(0, f); }
    for (i = 0; i < n; i++) { char b[8] = { 0 }; int sz = !strcmp(names[i], "PLAYPAL") ? 16 : 0; strncpy(b, names[i], 8); put32(f, sz ? pos : 0); put32(f, sz); fwrite(b, 1, 8, f); pos += sz; }
    fclose(f);
}
int main(int argc, char **argv) {
    const char *d2[] = { "PLAYPAL", "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP", "F_END" };
    const char *d1[] = { "PLAYPAL", "E1M1", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP", "F_END" };
    const char *px[] = { "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP" };
    system("rm -rf /tmp/fe; mkdir -p /tmp/fe/WADS");
    mk("DOOM2.WAD", "IWAD", d2, 13); mk("WADS/CYBER110.WAD", "PWAD", px, 11);
    { FILE *f = fopen("/tmp/fe/WADS/CYBER110.DEH", "w"); fputs("Patch File for DeHackEd v3.0\n", f); fclose(f); }
    cfg_save("DOOMPWAD.CFG", "WADS/CYBER110.WAD\n", 18);
    { FILE *s = fopen("/tmp/DOOMBG.BIN", "rb"); if (s) { FILE *d = fopen("/tmp/fe/DOOMBG.BIN", "wb"); int c; while ((c = fgetc(s)) != EOF) fputc(c, d); fclose(d); fclose(s); } }
    fe_init(); fe_draw(); save("/tmp/fe_ok.ppm");
    fe_key(FE_K_DOWN); fe_key(FE_K_DOWN); fe_draw(); save("/tmp/fe_pwad_sel.ppm");
    mk("DOOM.WAD", "IWAD", d1, 13); cfg_save("DOOMWAD.CFG", "DOOM.WAD\n", 9); fe_refresh(); fe.item = 0; fe_draw(); save("/tmp/fe_fatal.ppm");
    fe_key(FE_K_SET); fe_draw(); save("/tmp/fe_refused.ppm");
    cfg_save("DOOMWAD.CFG", "DOOM2.WAD\n", 10); fe_refresh();
    { char l[3][72] = { "R_TextureNumForName: SW1BRCOM not found", "PWAD needs GZDoom? Backrooms. DECORATE PNG", "" }; fe_set_lasterr((const char (*)[72])l, 2); } fe_draw(); save("/tmp/fe_err.ppm");
    { int bright = 0, x, y; for (y = 0; y < 240; y++) for (x = 0; x < 720; x += 4) if (vpbuf[y * 1080 + (x >> 2) * 6 + 1] > 200) bright++;
      printf("%s: %d bright text pixels drawn\n", bright > 300 ? "FRONT-END RENDER OK" : "FRONT-END RENDER FAILED", bright); {   // info screen: FILES + CHECK + a long run log with errors, opened at the end (as after a failed run), and the "run anyway?" screen
        const char *log = "DOOM LAUNCHER (elph135)\nloading A/DOOM.BIN ...\nloaded 431684, entry=0x02fa0040\naudio: ready vol=3/5\narena=7344 KB\nflush + JUMP ->\nDOOM BLOB ENTERED\nCPU fault trap: ON\nsavegames: d6b1sv?.dsg\nPWAD:\nA/PWAD/REKKR.WAD\nWARNING: The loaded WAD file contains modified sprites or floor textures. You may want to use the -merge command line option instead of -file.\nR_InitTextures: PNAMES lump is damaged, patch 77 of texture SW1BRCOM refers to a lump that does not exist and this message is long on purpose to wrap\nDOOM crashed: data abort at PC=02FA8C14 (see DOOMLAST.TXT; bad savegame/WAD?)\nDOOM exit\n";
        int n = (int)strlen(log); memcpy(g_full, log, n); g_full_n = n;
        fe.nstatus = 0; fe_status("PWAD has MAPxx maps: use DOOM2.WAD as the IWAD (this one is DOOM.WAD, episodes ExMy only)", 2); fe_status("PWAD may need GZDoom (could still run): DECORATE PNG", 1);
        view_open(1, 1); view_draw(); save("/tmp/fe_view_log.ppm");
        view_open(2, 0); view_draw(); save("/tmp/fe_view_ask.ppm");
    }
    return bright > 300 ? 0 : 1; }
}
