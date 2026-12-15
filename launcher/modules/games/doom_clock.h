// Clock / date / battery widget shown in BOTH menus (the DOOM front-end menu top right, the in-game pause menu bottom left).
// Drawn straight into the viewport with the front-end's colour primitives (fe_*), so this header is included after doom_fe_draw.h;
// the forward declarations in gui_doom.c let the menus above call it.
//   12:00           [battery icon: one proportional bar inside the outline] 100%
//                   01/01/2000
// get_localtime() and get_batt_perc() are both exported to modules by CHDK (modules/module_exportlist.c).
#ifndef DOOM_CLOCK_H
#define DOOM_CLOCK_H
#include "time.h"
extern unsigned long get_batt_perc();

typedef struct { int hh, mm, dd, mo, yy, pct; } clock_t_now;
static void clock_read(clock_t_now *c) {
    struct tm *t = get_localtime();
    unsigned long p = get_batt_perc();
    if (t) { c->hh = t->tm_hour; c->mm = t->tm_min; c->dd = t->tm_mday; c->mo = t->tm_mon + 1; c->yy = 1900 + t->tm_year; }
    else   { c->hh = 0; c->mm = 0; c->dd = 1; c->mo = 1; c->yy = 2000; }
    c->pct = p > 100 ? 100 : (int)p;
}
// changes whenever something the widget shows changes (the menus repaint only on change)
static unsigned clock_key(void) {
    clock_t_now c; clock_read(&c);
    return (unsigned)(c.hh * 60 + c.mm) ^ ((unsigned)c.pct << 11) ^ ((unsigned)(c.dd + c.mo * 32) << 18) ^ ((unsigned)c.yy << 3);
}
static void clock_put2(char *d, int v) { d[0] = (char)('0' + (v / 10) % 10); d[1] = (char)('0' + v % 10); }
// small text: a 5x7 pixel font (digits, '/' and '%' only - all the widget needs), every pixel 2 wide x 1 high, 11 px per character
static const unsigned char clock_f57[12][7] = {
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
    {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}, {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, {0x19,0x1A,0x02,0x04,0x08,0x0B,0x13} };
static void clock_small(int x, int y, const char *s, const fe_col_t *c) {
    for (; *s; s++, x += 11) {
        int g = (*s >= '0' && *s <= '9') ? *s - '0' : (*s == '/' ? 10 : (*s == '%' ? 11 : -1)), cy, cx;
        if (g < 0) continue;
        for (cy = 0; cy < 7; cy++) for (cx = 0; cx < 5; cx++) if (clock_f57[g][cy] & (0x10 >> cx)) fe_block(x + cx * 2, y + cy, 2, 1, c);
    }
}
static void clock_battery(int x, int y, int pct, const fe_col_t *c) {      // 26x8: body 24x8 with a 1 px outline + a 2x4 terminal
    // The charge is ONE bar INSIDE the body: interior x+4 .. x+19 (16 px wide, 4 high) with a 3 px margin left and right and 2 px above and below. Its width is pct/100 of
    // those 16 px and is clamped, so it can neither touch nor cross the outline at any charge level (the old three fixed bars of 6 px ended flush against the right edge from
    // 67 % up, which looked as if the bar spilled out of the icon). The outline is drawn last.
    int w;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    w = (pct * 16 + 50) / 100;
    if (pct > 0 && w < 1) w = 1;
    if (w > 16) w = 16;
    if (w > 0) fe_block(x + 4, y + 2, w, 4, c);
    fe_block(x, y, 24, 1, c); fe_block(x, y + 7, 24, 1, c); fe_block(x, y, 1, 8, c); fe_block(x + 23, y, 1, 8, c);
    fe_block(x + 24, y + 2, 2, 4, c);
}
// hx: horizontal scale of the big digits (3 in the front-end menu, 4 in the pause menu); x,y: top-left of the digits
static void clock_draw(int x, int y, int hx) {
    clock_t_now t; char hm[6], dt[11], pc[6]; int bx, n = 0;
    fe_col_t white = fe_rgb(255, 255, 255), shadow = fe_rgb(40, 0, 0), grey = fe_rgb(215, 215, 215);
    fe_col_t bc;
    clock_read(&t);
    bc = t.pct >= 34 ? fe_rgb(110, 230, 110) : (t.pct >= 8 ? fe_rgb(255, 190, 50) : fe_rgb(255, 80, 70));
    clock_put2(hm, t.hh); hm[2] = ':'; clock_put2(hm + 3, t.mm); hm[5] = 0;
    clock_put2(dt, t.dd); dt[2] = '/'; clock_put2(dt + 3, t.mo); dt[5] = '/';
    dt[6] = (char)('0' + (t.yy / 1000) % 10); dt[7] = (char)('0' + (t.yy / 100) % 10); dt[8] = (char)('0' + (t.yy / 10) % 10); dt[9] = (char)('0' + t.yy % 10); dt[10] = 0;
    if (t.pct >= 100) pc[n++] = '1';
    if (t.pct >= 10) pc[n++] = (char)('0' + (t.pct / 10) % 10);
    pc[n++] = (char)('0' + t.pct % 10); pc[n++] = '%'; pc[n] = 0;
    fe_text_shadow(x, y, hm, hx, 1, &white, &shadow);
    bx = x + 5 * 8 * hx + 6;
    clock_battery(bx, y + 3, t.pct, &bc);
    clock_small(bx + 31, y + 3, pc, &bc);
    clock_small(bx, y + 14, dt, &grey);
}
// pause menu: 'vp' is the viewport the panel was just drawn on
static void clock_draw_pause(unsigned char *vp) {
    fe_vp = vp; fe_vbw = VP_BW; fe_vh = VP_H;
    clock_draw(64, VP_H - 64, 4);
}
#endif
