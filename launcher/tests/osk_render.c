// Renders the REAL on-screen keyboard drawing code (doom_osk.h + doom_fe_draw.h primitives) on a PC into /tmp/osk_*.ppm, to check the layout without a camera.
//   gcc -w -std=gnu11 launcher/tests/osk_render.c -o osk_render && ./osk_render   (then: python3 -c "from PIL import Image; Image.open('/tmp/osk_cursor.ppm').resize((720,540)).save('/tmp/osk_cursor.png')")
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
static void cfg_save(const char *n, const char *t, int l) { (void)n; (void)t; (void)l; }
#include "../modules/games/doom_font8x16.h"
static unsigned clock_key(void); static void clock_draw(int x, int y, int hx);
#include "../modules/games/doom_fe_draw.h"
static int VP_BW = 1080, VP_H = 240, VP_W = 720;
// minimal stand-ins for what doom_osk.h needs from doom_menu_glue.h
enum { DMN_K_UP, DMN_K_DOWN, DMN_K_LEFT, DMN_K_RIGHT, DMN_K_SET, DMN_K_MENU, DMN_K_HALF, DMN_K_FULL };
enum { A_OSK, DMN_NACT };
enum { DMN_HOLD, DMN_TAP, DMN_LAUNCH };
typedef struct { unsigned char kind, k1, k2; } dmn_act_t;
static const dmn_act_t dmn_act[DMN_NACT] = { { DMN_LAUNCH, 0, 0 } };
static struct { signed char act_key[DMN_NACT]; unsigned char act_prev[DMN_NACT], act_hold[DMN_NACT], act_pend[DMN_NACT]; unsigned kblock; } dmn;
static const unsigned short dmn_hold_ms[2] = { 0, 500 };
static void dmn_push(int p, int k) { (void)p; (void)k; }
static unsigned clock_key(void) { return 0; } static void clock_draw(int x, int y, int hx) { (void)x; (void)y; (void)hx; }
#define DMN_BLIP() ((void)0)
#define DMN_REPEAT_MS0 400u
#define DMN_REPEAT_MS 110u
#include "../modules/games/doom_osk.h"
// stand-in for render_fb(): every viewport row is first "converted from the game picture" into a row buffer; rows under the keyboard panel are composed in a second scratch row
// (dimmed game + keys) and copied ONCE - exactly what gui_doom.c does.
static void background(void) {
    int x, y, oy = osk_is_open() ? osk_panel_y() : VP_H + 1;
    unsigned char row[1080 + 8], row2[1080 + 8];
    fe_vp = row; fe_vbw = 1080; fe_vh = 1;
    for (y = 0; y < 240; y++) {
        for (x = 0; x < 720; x++) {
            fe_col_t c = y < 70 ? fe_rgb(60, 80, 160) : (y < 170 ? fe_rgb(150 + ((x / 24 + y / 12) & 1) * 20, 70, 50) : fe_rgb(90, 90, 90));
            fe_px(x, 0, &c);
        }
        if (y >= oy) { memcpy(row2, row, 1080); osk_compose_row(y, row2); memcpy(vpbuf + y * 1080, row2, 1080); }
        else memcpy(vpbuf + y * 1080, row, 1080);
    }
}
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
    int dark = 0, x, y;
    osk_reset(); osk.open = 1;
    background(); save("/tmp/osk_cursor.ppm");
    osk.r = 4; osk.c = 0; osk_press(); osk.r = 2; osk.c = 8; osk.latch[2] = 1;                 // Shift latched, cursor on I
    background(); save("/tmp/osk_shift.ppm");
    for (y = 150; y < 240; y++) for (x = 0; x < 720; x += 4) if (vpbuf[y * 1080 + (x >> 2) * 6 + 1] < 60) dark++;
    printf("keyboard drawn: %d dark groups in the lower area (%s)\n", dark, dark > 1000 ? "ok" : "FAIL");
    return dark > 1000 ? 0 : 1;
}
