// doom_fe_draw.h - camera side of the front-end menu: reading the card, drawing in colour straight into the viewport, the FE_* hooks of doom_fe_glue.h.
// Included by gui_doom.c (needs: cfg_save(), the viewport functions vid_get_viewport_*(), g_fe_* request flags are defined here). A PC harness
// (launcher/tests/fe_render.c) includes it with stubs to render the screens into pictures without a camera.
#ifndef DOOM_FE_DRAW_H
#define DOOM_FE_DRAW_H
// ====================================================================================================================
// FRONT-END MENU - shown before the game starts (and again whenever the game is left "to the DOOM menu").
// The logic is in doom_fe_glue.h (pure C, tested on a PC); this part is the camera side: reading the card, drawing in colour
// straight into the viewport (UYVYYY, 4 pixels per 6 bytes, signed chroma) and the file browser.
// ====================================================================================================================
static int card_open(const char *p) {                               // "A/..." as is, a bare name lives in the card root
    char full[96]; int k = 0, q = 0;
    if (!((p[0] == 'A' || p[0] == 'a') && p[1] == '/')) { full[q++] = 'A'; full[q++] = '/'; }
    while (p[k] && q < 94) full[q++] = p[k++];
    full[q] = 0;
    return open(full, O_RDONLY, 0777);
}
static int card_exists(const char *p) { int fd = card_open(p); if (fd >= 0) close(fd); return fd >= 0; }
static int card_read(const char *p, char *buf, int max) { int fd = card_open(p), r; if (fd < 0) return -1; r = read(fd, buf, max); close(fd); return r; }
#define WC_OPEN(p)          card_open(p)
#define WC_READ(fd, b, n)   read((fd), (b), (n))
#define WC_SEEK(fd, o, w)   lseek((fd), (o), (w))
#define WC_CLOSE(fd)        close(fd)
#define SEL_EXISTS(p)       card_exists(p)
#define SEL_READ(p, b, m)   card_read((p), (b), (m))
#include "doom_wadcheck.h"
#include "doom_select.h"

#if COLOR_FMT == COLOR_FMT_UYVYYY
typedef struct { unsigned char y; signed char u, v; } fe_col_t;
static fe_col_t fe_rgb(int r, int g, int b) {                      // same conversion as the game palette (cb_setpal)
    fe_col_t c; int y = (77 * r + 150 * g + 29 * b) >> 8, u = ((b - y) * 144) >> 8, v = ((r - y) * 183) >> 8;
    if (y < 0) y = 0; else if (y > 255) y = 255;
    if (u < -128) u = -128; else if (u > 127) u = 127;
    if (v < -128) v = -128; else if (v > 127) v = 127;
    c.y = (unsigned char)y; c.u = (signed char)u; c.v = (signed char)v; return c;
}
static unsigned char *fe_vp; static int fe_vbw, fe_vh;
static void fe_px(int x, int y, const fe_col_t *c) {
    int rem = x & 3, base = (x >> 2) * 6; unsigned char *g;
    if (x < 0 || y < 0 || y >= fe_vh || base + 5 >= fe_vbw) return;
    g = fe_vp + y * fe_vbw + base;
    g[0] = (unsigned char)c->u; g[2] = (unsigned char)c->v;
    g[rem == 0 ? 1 : (rem == 1 ? 3 : (rem == 2 ? 4 : 5))] = c->y;
}
static void fe_block(int x, int y, int w, int h, const fe_col_t *c) { int i, j; for (j = 0; j < h; j++) for (i = 0; i < w; i++) fe_px(x + i, y + j, c); }
// text: 8x16 font, every font pixel becomes an hx*vy block (the viewport is 720x240 on a 4:3 screen: pixels are about twice as tall as wide, so hx = 2*vy looks natural)
static void fe_text(int x, int y, const char *s, int hx, int vy, const fe_col_t *c) {
    while (*s) {
        unsigned char ch = (unsigned char)*s++; const unsigned char *gl; int cy, cx;
        if (ch < 32 || ch > 126) ch = ' ';
        gl = font8x16_ascii[ch - 32];
        for (cy = 0; cy < 16; cy++) for (cx = 0; cx < 8; cx++) if (gl[cy] & (0x80 >> cx)) fe_block(x + cx * hx, y + cy * vy, hx, vy, c);
        x += 8 * hx;
    }
}
static void fe_text_shadow(int x, int y, const char *s, int hx, int vy, const fe_col_t *c, const fe_col_t *sh) { fe_text(x + (hx > 2 ? hx : 2), y + (vy > 1 ? vy : 1), s, hx, vy, sh); fe_text(x, y, s, hx, vy, c); }
static void fe_dim(int x0, int y0, int x1, int y1) {               // darken a rectangle (halve luma and chroma) so text stays readable on any picture
    int x, y;
    for (y = y0; y < y1 && y < fe_vh; y++) {
        unsigned char *row = fe_vp + y * fe_vbw;
        for (x = x0 & ~3; x < x1; x += 4) {
            int base = (x >> 2) * 6;
            if (x < 0 || base + 5 >= fe_vbw) continue;
            row[base] = (unsigned char)((signed char)row[base] / 2); row[base + 2] = (unsigned char)((signed char)row[base + 2] / 2);
            row[base + 1] >>= 1; row[base + 3] >>= 1; row[base + 4] >>= 1; row[base + 5] >>= 1;
        }
    }
}
// background: A/DOOMBG.BIN (made by tools/make_menu_bg.py from any picture) or, if it is missing or does not fit, a generated brick wall
static int fe_bg_file(void) {
    unsigned char h[16]; int fd, left, r; unsigned char *dst;
    fd = open("A/DOOMBG.BIN", O_RDONLY, 0777);
    if (fd < 0) return 0;
    if (read(fd, h, 16) != 16 || h[0] != 'D' || h[1] != 'B' || h[2] != 'G' || h[3] != '1' ||
        (h[4] | (h[5] << 8)) * 6 / 4 != fe_vbw || (h[6] | (h[7] << 8)) != fe_vh || (h[8] | (h[9] << 8)) != fe_vbw) { close(fd); return 0; }
    left = fe_vbw * fe_vh; dst = fe_vp;
    while (left > 0 && (r = read(fd, dst, left > 65536 ? 65536 : left)) > 0) { dst += r; left -= r; }
    close(fd);
    return left == 0;
}
static void fe_bg_proc(void) {                                      // red brick wall, darker towards the edges
    int x, y;
    for (y = 0; y < fe_vh; y++) {
        int band = y / 20, off = (band & 1) * 30, mortar_h = (y % 20) < 2;
        for (x = 0; x + 3 < fe_vbw / 6 * 4; x += 4) {
            int bx = (x + off) / 60, mort = mortar_h || ((x + off) % 60) < 4;
            int hsh = (band * 31 + bx * 17 + (band ^ bx) * 7) & 15;
            int edge = x < 120 ? x : (x > 600 ? 720 - x : 120), shade = 60 + (edge >> 1) + (hsh << 1);      // 60..~150
            int rr = mort ? 30 : shade * 2, gg = mort ? 4 : shade / 6, bb = 0;
            fe_col_t c; unsigned char *g = fe_vp + y * fe_vbw + (x >> 2) * 6;
            if (rr > 255) rr = 255;
            if (y < 30) rr = rr * (y + 8) / 38;                                                             // darker at the very top
            c = fe_rgb(rr, gg, bb);
            g[0] = (unsigned char)c.u; g[1] = c.y; g[2] = (unsigned char)c.v; g[3] = c.y; g[4] = c.y; g[5] = c.y;
        }
    }
}
// a small skull as menu cursor (own pixel art; two frames: jaw closed / teeth apart)
static const char *const fe_skull[11] = {
    "..########..", ".##########.", "############", "##..####..##", "##..####..##", "############",
    "############", ".####..####.", "..########..", "...######...", "...#.##.#..." };
static void fe_draw_skull(int x, int y, int frame) {
    fe_col_t bone = fe_rgb(240, 230, 195); int r, c;
    for (r = 0; r < 11; r++) {
        const char *row = fe_skull[r];
        if (r == 10 && !frame) row = "...######...";
        for (c = 0; c < 12; c++) if (row[c] == '#') fe_block(x + c * 3, y + r, 3, 1, &bone);
    }
}
// ---- the FE_UI_* hooks of doom_fe_glue.h ----
static int  fe_skull_frame = 0;
static const int fe_item_y[5] = { 40, 56, 88, 120, 152 };            // rows 1..3 have a path line (16 px) under them
static char fe_st_text[4][72]; static int fe_st_level[4], fe_st_n;
static char fe_err_text[3][72]; static int fe_err_n;
static char fe_foot_text[48];
static fe_col_t fe_level_col(int level) { return level == 2 ? fe_rgb(255, 80, 70) : (level == 1 ? fe_rgb(255, 175, 40) : fe_rgb(150, 225, 150)); }
static void fe_ui_begin(void) {
    fe_col_t gold = fe_rgb(255, 205, 50), shadow = fe_rgb(110, 0, 0);
    fe_vp = (unsigned char *)vid_get_viewport_active_buffer(); fe_vbw = vid_get_viewport_byte_width(); fe_vh = vid_get_viewport_height();
    fe_st_n = 0; fe_err_n = 0; fe_foot_text[0] = 0;
    if (!fe_vp) return;
    if (fe_bg_file()) fe_dim(16, 36, 704, 236);                  // the player's own picture: it brings its own title, keep it
    else { fe_bg_proc(); fe_dim(16, 36, 704, 236); fe_text_shadow(264, 2, "DOOM", 6, 2, &gold, &shadow); }
    fe_skull_frame ^= 1;
}
static void fe_ui_item(int row, const char *label, int selected, int enabled) {
    fe_col_t c = !enabled ? fe_rgb(110, 90, 90) : (selected ? fe_rgb(255, 225, 90) : fe_rgb(225, 150, 110)), sh = fe_rgb(60, 0, 0);
    if (!fe_vp) return;
    fe_text_shadow(70, fe_item_y[row], label, 3, 1, &c, &sh);
    if (selected) fe_draw_skull(24, fe_item_y[row] + 3, fe_skull_frame);
}
static void fe_ui_path(int row, const char *text, int level) {
    fe_col_t c = level == 2 ? fe_rgb(255, 120, 110) : fe_rgb(200, 200, 200);
    if (fe_vp) fe_text(94, fe_item_y[row] + 16, text, 2, 1, &c);
}
static void fe_ui_status(int i, const char *text, int level) {
    int k = 0;
    if (i < 0 || i > 3) return;
    while (text[k] && k < 71) { fe_st_text[i][k] = text[k]; k++; }
    fe_st_text[i][k] = 0; fe_st_level[i] = level; if (i + 1 > fe_st_n) fe_st_n = i + 1;
}
static void fe_ui_err(int i, const char *text) {
    int k = 0;
    if (i < 0 || i > 2) return;
    while (text[k] && k < 71) { fe_err_text[i][k] = text[k]; k++; }
    fe_err_text[i][k] = 0; if (i + 1 > fe_err_n) fe_err_n = i + 1;
}
static void fe_ui_foot(const char *text) { int k = 0; while (text[k] && k < 47) { fe_foot_text[k] = text[k]; k++; } fe_foot_text[k] = 0; }
// greedy word wrap of 's' into lines of at most 'w' characters; draws at most 'maxlines' lines starting at y, returns lines used
static int fe_wrap_draw(int x, int y, const char *s, int w, int maxlines, const fe_col_t *c) {
    int n = 0;
    while (*s && n < maxlines) {
        char line[48]; int len = 0, last_sp = -1, k;
        while (s[len] && len < w) { if (s[len] == ' ') last_sp = len; len++; }
        if (s[len] && last_sp > 0) len = last_sp;                    // break at the last blank when the line is full
        for (k = 0; k < len && k < 47; k++) line[k] = s[k];
        line[k] = 0;
        fe_text(x, y + n * 16, line, 2, 1, c);
        s += len; while (*s == ' ') s++;
        n++;
    }
    return n;
}
static void fe_ui_end(void) {
    int y = 176, i, used;
    if (!fe_vp) return;
    if (fe_err_n) {                                                   // the engine stopped last time: say why (most useful thing on the screen)
        fe_col_t w = fe_rgb(255, 175, 40), e = fe_rgb(255, 120, 110);
        fe_text(24, y, "Last run stopped:", 2, 1, &w); y += 16;
        for (i = 0; i < fe_err_n && y < 224; i++) { used = fe_wrap_draw(24, y, fe_err_text[i], 42, (224 - y) / 16, &e); y += 16 * used; }
    } else {
        for (i = 0; i < fe_st_n && i < 3 && y < 224; i++) {
            fe_col_t c = fe_level_col(fe_st_level[i]);
            used = fe_wrap_draw(24, y, fe_st_text[i], 42, (224 - y) / 16, &c); y += 16 * used;
        }
    }
    { fe_col_t f = fe_rgb(170, 140, 120); fe_text(24, 224, fe_foot_text, 2, 1, &f); }
    clock_draw(462, 8, 3);                                            // time, date, battery (doom_clock.h)
}
#define FE_CFG(n, t, l)          cfg_save((n), (t), (l))
#define FE_START()               (g_fe_start_req = 1)
#define FE_EXIT()                (g_fe_exit_req = 1)
#define FE_BROWSE(k)             (g_fe_browse_req = (k))
#define FE_UI_BEGIN()            fe_ui_begin()
#define FE_UI_ITEM(r, l, s, e)   fe_ui_item((r), (l), (s), (e))
#define FE_UI_PATH(r, t, lv)     fe_ui_path((r), (t), (lv))
#define FE_UI_STATUS(i, t, lv)   fe_ui_status((i), (t), (lv))
#define FE_UI_ERR(i, t)          fe_ui_err((i), (t))
#define FE_UI_FOOT(t)            fe_ui_foot(t)
#define FE_UI_END()              fe_ui_end()
#else
#error "the DOOM front-end menu is written for the UYVYYY viewport of the ELPH 135 / IXUS 145"
#endif
static int g_fe_start_req = 0, g_fe_exit_req = 0, g_fe_browse_req = -1;
#include "doom_fe_glue.h"
#endif
