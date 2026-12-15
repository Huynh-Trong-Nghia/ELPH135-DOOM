// doom_osk.h - ON-SCREEN QWERTY KEYBOARD for both engines (vanilla DOOM.BIN and PrBoom DOOMBOOM.BIN), lives in the launcher (doom.flt).
// Included by gui_doom.c AFTER doom_menu_glue.h (dmn_push, dmn state) and doom_fe_draw.h (fe_* colour drawing on the viewport).
//
// OPEN / CLOSE: the remappable action "On-screen keyboard" (Remap keys; default = hold SET 1 s) or the row "On-screen keyboard" (third row) of the pause menu.
//               Close: MENU (short press), or the same key/hold that opened it - except when that key is one of the keys used inside the keyboard.
// INSIDE:       arrows = move the cursor (auto-repeat)     SET = press the key under the cursor     SHUTTER HALF = Backspace     SHUTTER FULL = Enter
//               Shift / Ctrl / Alt on screen are STICKY: they stay lit until the next key is sent, then they go away.
// While it is open the game does not see the camera keys (everything held is released first); the game itself keeps running.
// Keys are sent as DOOM key codes (same codes for both engines): letters/digits/symbols = ASCII, arrows 0xAC..0xAF, Esc 27, Enter 13, Tab 9, Backspace 127,
// F1..F10 = 0xBB.., F11/F12 = 0xD7/0xD8, Shift 0xB6, Ctrl 0x9D, Alt 0xB8, Pause 0xFF, Home/End/PgUp/PgDn/Ins/Del = 0xC7/0xCF/0xC9/0xD1/0xD2/0xD3.
// Layout: the 6 rows of Qwerty.svg (function row, number row, QWERTY, ASDF, ZXCV, space/navigation), 30 half-units (24 px) wide = the 720 px viewport.
#ifndef DOOM_OSK_H
#define DOOM_OSK_H

typedef struct { const char *lbl; unsigned char code, w, mod; } osk_key_t;   // w = width in half-units (24 px); mod: 0 = normal, 1 = Shift, 2 = Ctrl, 3 = Alt (sticky)
#define OSK_NROWS 6
#define OSK_HU    24         // pixels per half-unit
#define OSK_ROWH  22         // pixels per row

static const unsigned char osk_modcode[4] = { 0, 0x80 + 0x36, 0x80 + 0x1d, 0x80 + 0x38 };

static const osk_key_t osk_r0[] = { {"Esc", 27, 2, 0}, {"F1", 0xBB, 2, 0}, {"F2", 0xBC, 2, 0}, {"F3", 0xBD, 2, 0}, {"F4", 0xBE, 2, 0}, {"F5", 0xBF, 2, 0},
    {"F6", 0xC0, 2, 0}, {"F7", 0xC1, 2, 0}, {"F8", 0xC2, 2, 0}, {"F9", 0xC3, 2, 0}, {"F10", 0xC4, 2, 0}, {"F11", 0xD7, 2, 0}, {"F12", 0xD8, 2, 0},
    {"Pau", 0xFF, 2, 0}, {"Del", 0xD3, 2, 0}, {0, 0, 0, 0} };
static const osk_key_t osk_r1[] = { {"`", '`', 2, 0}, {"1", '1', 2, 0}, {"2", '2', 2, 0}, {"3", '3', 2, 0}, {"4", '4', 2, 0}, {"5", '5', 2, 0}, {"6", '6', 2, 0},
    {"7", '7', 2, 0}, {"8", '8', 2, 0}, {"9", '9', 2, 0}, {"0", '0', 2, 0}, {"-", '-', 2, 0}, {"=", '=', 2, 0}, {"Bksp", 127, 4, 0}, {0, 0, 0, 0} };
static const osk_key_t osk_r2[] = { {"Tab", 9, 3, 0}, {"Q", 'q', 2, 0}, {"W", 'w', 2, 0}, {"E", 'e', 2, 0}, {"R", 'r', 2, 0}, {"T", 't', 2, 0}, {"Y", 'y', 2, 0},
    {"U", 'u', 2, 0}, {"I", 'i', 2, 0}, {"O", 'o', 2, 0}, {"P", 'p', 2, 0}, {"[", '[', 2, 0}, {"]", ']', 2, 0}, {"\\", '\\', 3, 0}, {0, 0, 0, 0} };
static const osk_key_t osk_r3[] = { {"Ctrl", 0x80 + 0x1d, 3, 2}, {"A", 'a', 2, 0}, {"S", 's', 2, 0}, {"D", 'd', 2, 0}, {"F", 'f', 2, 0}, {"G", 'g', 2, 0}, {"H", 'h', 2, 0},
    {"J", 'j', 2, 0}, {"K", 'k', 2, 0}, {"L", 'l', 2, 0}, {";", ';', 2, 0}, {"'", '\'', 2, 0}, {"Enter", 13, 5, 0}, {0, 0, 0, 0} };
static const osk_key_t osk_r4[] = { {"Shift", 0x80 + 0x36, 4, 1}, {"Z", 'z', 2, 0}, {"X", 'x', 2, 0}, {"C", 'c', 2, 0}, {"V", 'v', 2, 0}, {"B", 'b', 2, 0}, {"N", 'n', 2, 0},
    {"M", 'm', 2, 0}, {",", ',', 2, 0}, {".", '.', 2, 0}, {"/", '/', 2, 0}, {"^", 0xAD, 2, 0}, {"Shift", 0x80 + 0x36, 4, 1}, {0, 0, 0, 0} };
static const osk_key_t osk_r5[] = { {"Alt", 0x80 + 0x38, 3, 3}, {"Space", ' ', 11, 0}, {"Ins", 0xD2, 2, 0}, {"Hom", 0xC7, 2, 0}, {"End", 0xCF, 2, 0}, {"PgU", 0xC9, 2, 0},
    {"PgD", 0xD1, 2, 0}, {"<", 0xAC, 2, 0}, {"v", 0xAF, 2, 0}, {">", 0xAE, 2, 0}, {0, 0, 0, 0} };
static const osk_key_t *const osk_rows[OSK_NROWS] = { osk_r0, osk_r1, osk_r2, osk_r3, osk_r4, osk_r5 };

static struct {
    int open, r, c, cx;                 // cursor row / column, preferred horizontal centre (px) kept while moving up and down
    unsigned char latch[4];             // sticky Shift / Ctrl / Alt (index 1..3)
    unsigned char rel[5]; int nrel;     // key-up events owed to the game (sent at the start of the next frame)
    unsigned prev; int rep_key; unsigned rep_next;
    unsigned menu_t0; unsigned tg_t0; int tg_fired;
} osk;

static int osk_is_open(void) { return osk.open; }
static void osk_reset(void) {              // called by dmn_init() at the start of every game: the module (and this state) stays loaded between games
    osk.open = 0; osk.nrel = 0; osk.prev = 0; osk.rep_key = -1; osk.menu_t0 = 0; osk.tg_t0 = 0; osk.tg_fired = 0;
    osk.latch[1] = osk.latch[2] = osk.latch[3] = 0; osk.r = 3; osk.c = 5; osk.cx = 0;
}
static int osk_rowlen(int r) { int n = 0; while (osk_rows[r][n].lbl) n++; return n; }
static int osk_keyx(int r, int c) { int i, x = 0; for (i = 0; i < c; i++) x += osk_rows[r][i].w; return x; }          // half-units
static int osk_center(int r, int c) { return (osk_keyx(r, c) * 2 + osk_rows[r][c].w) * (OSK_HU / 2); }                // px

static void osk_flush_rel(void) { int i; for (i = 0; i < osk.nrel; i++) dmn_push(0, osk.rel[i]); osk.nrel = 0; }

static void osk_send(int code) {           // one key: held modifiers go down first, everything is released at the start of the next frame
    int m, n = 0;
    osk_flush_rel();
    for (m = 1; m <= 3; m++) if (osk.latch[m]) dmn_push(1, osk_modcode[m]);
    dmn_push(1, code);
    osk.rel[n++] = (unsigned char)code;
    for (m = 3; m >= 1; m--) if (osk.latch[m]) { osk.rel[n++] = osk_modcode[m]; osk.latch[m] = 0; }
    osk.nrel = n;
}

static void osk_press(void) {              // SET on the key under the cursor
    const osk_key_t *k = &osk_rows[osk.r][osk.c];
    if (k->mod) { osk.latch[k->mod] ^= 1; }
    else osk_send(k->code);
    DMN_BLIP();
}

static void osk_move(int dx, int dy) {
    int n, c, best, bd, d;
    if (dx) {
        n = osk_rowlen(osk.r);
        osk.c = (osk.c + dx + n) % n;
        osk.cx = osk_center(osk.r, osk.c);
    }
    if (dy) {
        osk.r = (osk.r + dy + OSK_NROWS) % OSK_NROWS;
        n = osk_rowlen(osk.r); best = 0; bd = 100000;
        for (c = 0; c < n; c++) { d = osk_center(osk.r, c) - osk.cx; if (d < 0) d = -d; if (d < bd) { bd = d; best = c; } }
        osk.c = best;
    }
}

static void osk_open(unsigned mask) {
    int a;
    for (a = 0; a < DMN_NACT; a++) {       // let go of everything the game thinks is held (walking, firing ...)
        if (dmn_act[a].kind == DMN_HOLD && dmn.act_prev[a] && !dmn.act_pend[a]) { dmn_push(0, dmn_act[a].k1); if (dmn_act[a].k2) dmn_push(0, dmn_act[a].k2); }   // (pending = the press was never sent)
        dmn.act_prev[a] = 0; dmn.act_pend[a] = 0;
    }
    dmn.kblock |= mask;                    // keys down right now (e.g. the SET that opened this) count only after their release
    osk.open = 1; osk.prev = 0; osk.rep_key = -1; osk.menu_t0 = 0; osk.tg_t0 = 0; osk.tg_fired = 0; osk.nrel = 0;
    osk.latch[1] = osk.latch[2] = osk.latch[3] = 0;
    osk.r = 3; osk.c = 5; osk.cx = osk_center(osk.r, osk.c);                 // starts on G
}

static void osk_close(unsigned mask) {
    osk_flush_rel();
    osk.latch[1] = osk.latch[2] = osk.latch[3] = 0;
    dmn.kblock |= mask;
    osk.open = 0;
}

// one input step, called once per game frame (from dmn_begin_frame) while the keyboard is open
static void osk_frame(unsigned mask, unsigned now) {
    static const int nav[4] = { DMN_K_UP, DMN_K_DOWN, DMN_K_LEFT, DMN_K_RIGHT };
    unsigned pressed = mask & ~osk.prev, released = osk.prev & ~mask;
    int i, tk;
    osk_flush_rel();
    for (i = 0; i < 4; i++) if ((pressed >> nav[i]) & 1u) { osk.rep_key = nav[i]; osk.rep_next = now + DMN_REPEAT_MS0; }
    if (osk.rep_key >= 0) {
        if (!((mask >> osk.rep_key) & 1u)) osk.rep_key = -1;
        else if ((int)(now - osk.rep_next) >= 0) { pressed |= 1u << osk.rep_key; osk.rep_next = now + DMN_REPEAT_MS; }
    }
    osk.prev = mask;

    if ((pressed >> DMN_K_MENU) & 1u) osk.menu_t0 = now | 1u;               // MENU: a short press closes; holding it is the quit gesture of cb_should_quit()
    if (((released >> DMN_K_MENU) & 1u) && osk.menu_t0) {
        unsigned t0 = osk.menu_t0; osk.menu_t0 = 0;
        if ((unsigned)((now | 1u) - t0) < 1000u) { osk_close(mask); return; }
    }
    tk = dmn.act_key[A_OSK];               // the key that opens it also closes it (not when it is one of the keys used in here)
    if (tk >= 0 && tk != DMN_K_UP && tk != DMN_K_DOWN && tk != DMN_K_LEFT && tk != DMN_K_RIGHT && tk != DMN_K_SET && tk != DMN_K_MENU && tk != DMN_K_HALF && tk != DMN_K_FULL) {
        if ((mask >> tk) & 1u) {
            unsigned hms = dmn_hold_ms[dmn.act_hold[A_OSK]];
            if (!osk.tg_t0) osk.tg_t0 = now | 1u;
            if (!osk.tg_fired && (hms == 0 || (unsigned)((now | 1u) - osk.tg_t0) >= hms)) { osk.tg_fired = 1; osk_close(mask); return; }
        } else { osk.tg_t0 = 0; osk.tg_fired = 0; }
    }

    if ((pressed >> DMN_K_UP) & 1u)    osk_move(0, -1);
    if ((pressed >> DMN_K_DOWN) & 1u)  osk_move(0, +1);
    if ((pressed >> DMN_K_LEFT) & 1u)  osk_move(-1, 0);
    if ((pressed >> DMN_K_RIGHT) & 1u) osk_move(+1, 0);
    if ((pressed >> DMN_K_SET) & 1u)   osk_press();
    if ((pressed >> DMN_K_FULL) & 1u)  osk_send(13);                          // Enter
    if ((pressed >> DMN_K_HALF) & 1u)  osk_send(127);                         // Backspace
}

// ---- drawing: ONE WRITE PER PIXEL ----
// The viewport is the buffer the display is scanning while we write into it. Drawing the game picture first and the keyboard over it (two writes per pixel) made the
// keyboard area flicker. So the keyboard is composited into the scratch row that render_fb() has just converted from the game picture - dimmed game + keys + labels -
// and the row is copied to the viewport once, like every other row. render_fb() calls osk_panel_y() once per frame and osk_compose_row() for the rows below it.
#if COLOR_FMT == COLOR_FMT_UYVYYY
static fe_col_t osk_c_bg, osk_c_bgm, osk_c_cur, osk_c_on, osk_c_white, osk_c_black;
static int osk_c_init;
static int osk_panel_y(void) { return VP_H - OSK_NROWS * OSK_ROWH - 20; }     // first viewport row of the panel (a hint line, then 6 key rows)

static void osk_set(unsigned char *d, int x, const fe_col_t *c) {            // one pixel of a converted row (UYVYYY: 4 px = U Y0 V Y1 Y2 Y3)
    int rem = x & 3, base = (x >> 2) * 6;
    d[base] = (unsigned char)c->u; d[base + 2] = (unsigned char)c->v;
    d[base + (rem == 0 ? 1 : (rem == 1 ? 3 : (rem == 2 ? 4 : 5)))] = c->y;
}
static void osk_span(unsigned char *d, int x0, int x1, const fe_col_t *c) {
    int x;
    if (x0 < 0) x0 = 0;
    if (x1 > VP_W) x1 = VP_W;
    for (x = x0; x < x1; x++) osk_set(d, x, c);
}
static void osk_glyph_row(unsigned char *d, int x, int gy, const char *s, int hx, const fe_col_t *c) {   // pixel row gy (0..15) of s in the 8x16 font, font pixels hx wide
    while (*s) {
        unsigned char ch = (unsigned char)*s++; const unsigned char *gl; int cx, k;
        if (ch < 32 || ch > 126) ch = ' ';
        gl = font8x16_ascii[ch - 32];
        for (cx = 0; cx < 8; cx++)
            if (gl[gy] & (0x80 >> cx)) for (k = 0; k < hx; k++) { int px = x + cx * hx + k; if (px >= 0 && px < VP_W) osk_set(d, px, c); }
        x += 8 * hx;
    }
}
static void osk_compose_row(int r, unsigned char *d) {                          // d = viewport row r as the game picture converted it; r >= osk_panel_y()
    int y0 = osk_panel_y(), g, off, ri, c, n, x = 0;
    if (!osk_c_init) {
        osk_c_bg = fe_rgb(46, 50, 64); osk_c_bgm = fe_rgb(70, 76, 96); osk_c_cur = fe_rgb(255, 205, 50); osk_c_on = fe_rgb(60, 200, 100);
        osk_c_white = fe_rgb(255, 255, 255); osk_c_black = fe_rgb(0, 0, 0); osk_c_init = 1;
    }
    for (g = 0; g + 3 < VP_W; g += 4) {                                          // dim the picture under the panel (halve luma and chroma)
        unsigned char *q = d + (g >> 2) * 6;
        q[0] = (unsigned char)((signed char)q[0] / 2); q[2] = (unsigned char)((signed char)q[2] / 2);
        q[1] >>= 1; q[3] >>= 1; q[4] >>= 1; q[5] >>= 1;
    }
    off = r - y0;
    if (off >= 2 && off < 18) { osk_glyph_row(d, 8, off - 2, "ARROWS:move  SET:type  HALF:Bksp  FULL:Enter  MENU:close", 1, &osk_c_white); return; }
    off = r - (y0 + 20);
    if (off < 0) return;
    ri = off / OSK_ROWH; off -= ri * OSK_ROWH;
    if (ri >= OSK_NROWS || off >= OSK_ROWH - 2) return;                          // below the last row, or the 2-row gap between key rows
    n = osk_rowlen(ri);
    for (c = 0; c < n; c++) {
        const osk_key_t *k = &osk_rows[ri][c];
        const fe_col_t *fill = (ri == osk.r && c == osk.c) ? &osk_c_cur : ((k->mod && osk.latch[k->mod]) ? &osk_c_on : (k->lbl[1] ? &osk_c_bgm : &osk_c_bg));
        int w = k->w * OSK_HU;
        osk_span(d, x + 1, x + w - 1, fill);
        if (off >= 2 && off < 18) {
            const fe_col_t *ink = (fill == &osk_c_cur || fill == &osk_c_on) ? &osk_c_black : &osk_c_white;
            int len = 0, hx;
            while (k->lbl[len]) len++;
            hx = (len * 16 <= w - 4) ? 2 : 1;                                    // wide letters when they fit, narrow ones otherwise
            osk_glyph_row(d, x + (w - len * 8 * hx) / 2, off - 2, k->lbl, hx, ink);
        }
        x += w;
    }
}
#else
static int osk_panel_y(void) { return 100000; }                                  // no keyboard drawing for the other colour format
static void osk_compose_row(int r, unsigned char *d) { (void)r; (void)d; }
#endif

#endif
