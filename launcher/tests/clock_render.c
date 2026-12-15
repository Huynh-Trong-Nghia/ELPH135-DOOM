// Renders the REAL clock / date / battery widget (doom_clock.h) for several charge levels on a PC -> /tmp/clock_*.ppm
//   gcc -w -std=gnu11 clock_render.c -o clock_render && ./clock_render
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#define COLOR_FMT 1
#define COLOR_FMT_UYVYYY 1
static unsigned char vpbuf[1080 * 240];
static unsigned char *vid_get_viewport_active_buffer(void) { return vpbuf; }
static int vid_get_viewport_byte_width(void) { return 1080; }
static int vid_get_viewport_height(void) { return 240; }
static void cfg_save(const char *n, const char *t, int l) { (void)n; (void)t; (void)l; }
#include "../modules/games/doom_font8x16.h"
static unsigned long g_batt = 100;
static unsigned long get_batt_perc(void) { return g_batt; }
static struct tm g_tm = { 0, 7, 20, 20, 10, 126 };
static struct tm *get_localtime(void) { return &g_tm; }
#define get_batt_perc_decl_skip
static unsigned clock_key(void); static void clock_draw(int x, int y, int hx);
#include "../modules/games/doom_fe_draw.h"
static int VP_BW = 1080, VP_H = 240, VP_W = 720;
#define time_h_skip
#include "../modules/games/doom_clock.h"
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
int main(void) {
    static const int lv[] = { 100, 90, 85, 70, 50, 20, 5 };
    int i, x, y;
    fe_vp = vpbuf; fe_vbw = 1080; fe_vh = 240;
    for (y = 0; y < 240; y++) for (x = 0; x < 720; x++) { fe_col_t c = fe_rgb(120, 40, 40); fe_px(x, y, &c); }          /* the red menu background */
    for (i = 0; i < 7; i++) { g_batt = lv[i]; clock_draw(20, 8 + i * 32, 3); }
    clock_draw(400, 8, 4);                                                                                          /* the pause-menu size, 100 % was set last */
    g_batt = 100; clock_draw(400, 60, 4); g_batt = 85; clock_draw(400, 110, 4);
    save("/tmp/clock_all.ppm");
    return 0;
}
