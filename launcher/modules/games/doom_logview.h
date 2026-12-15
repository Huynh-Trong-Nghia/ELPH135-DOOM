// Full-screen scrollable text screen of the DOOM front-end ("info screen"): shows EVERYTHING, wrapped to the whole width, instead of the three
// small lines under the menu.   Mode 1 (RIGHT in the menu, and automatically after a run that stopped with an error):
//     FILES (full paths), COMPATIBILITY CHECK (every result), LAST RUN LOG (every console line of the last run, newest at the bottom)
// Mode 2 (START GAME with a problem found): the problems in full + "SET: run anyway / MENU: cancel".
// Keys: UP/DOWN scroll a line, LEFT/RIGHT a page, SET/MENU close (mode 2: SET = run anyway, MENU = cancel). Included after doom_fe_draw.h.
#ifndef DOOM_LOGVIEW_H
#define DOOM_LOGVIEW_H

#define VW_COLS  86            // characters per line (8 px each)
#define VW_ROWS  12            // visible lines
#define VW_MAXL  420           // wrapped lines kept (the newest are kept when there are more)
static int  g_view = 0;                                    // 0 off, 1 info/log, 2 "run anyway?" question
static int  g_view_top = 0, g_view_dirty = 0, vw_n = 0;
static const char *vw_p[VW_MAXL]; static unsigned char vw_len[VW_MAXL], vw_lvl[VW_MAXL], vw_head[VW_MAXL];

static int vw_has(const char *p, int n, const char *w) {
    int i, k;
    for (i = 0; i + 1 <= n; i++) { for (k = 0; w[k] && i + k < n && p[i + k] == w[k]; k++) ; if (!w[k]) return 1; }
    return 0;
}
static int vw_level(const char *p, int n) {
    if (vw_has(p, n, "rror") || vw_has(p, n, "crashed") || vw_has(p, n, "FAIL") || vw_has(p, n, "not found") || vw_has(p, n, "Cannot") || vw_has(p, n, "cannot") || vw_has(p, n, "stopped")) return 2;
    if (vw_has(p, n, "WARN") || vw_has(p, n, "arning") || vw_has(p, n, "may need") || vw_has(p, n, "Attempt")) return 1;
    return 0;
}
// add one logical line (wrapped at word boundaries when possible); the oldest wrapped lines are dropped when the table is full
static void vw_add(const char *p, int n, int level, int head) {
    if (n == 0) { n = 1; p = " "; }
    while (n > 0) {
        int len = n > VW_COLS ? VW_COLS : n;
        if (n > VW_COLS) { int k; for (k = len; k > VW_COLS / 2; k--) if (p[k - 1] == ' ') { len = k; break; } }
        if (vw_n == VW_MAXL) { int i; for (i = 1; i < VW_MAXL; i++) { vw_p[i - 1] = vw_p[i]; vw_len[i - 1] = vw_len[i]; vw_lvl[i - 1] = vw_lvl[i]; vw_head[i - 1] = vw_head[i]; } vw_n--; }
        vw_p[vw_n] = p; vw_len[vw_n] = (unsigned char)len; vw_lvl[vw_n] = (unsigned char)(level < 0 ? vw_level(p, len) : level); vw_head[vw_n] = (unsigned char)head; vw_n++;
        p += len; n -= len;
    }
}
static char vw_pool[1600]; static int vw_pn = 0;                                       // text of the lines assembled from two strings (reset at every view_open)
static void vw_add_text(const char *label_a, const char *label_b, int level) {      // "<label_a><label_b>" as one logical line
    int n = 0, a = vw_pn;
    if (vw_pn + 200 > (int)sizeof vw_pool) return;
    while (label_a && *label_a && n < 190) vw_pool[vw_pn + n++] = *label_a++;
    while (label_b && *label_b && n < 190) vw_pool[vw_pn + n++] = *label_b++;
    vw_pn += n; vw_add(vw_pool + a, n, level, 0);
}
#define VW_LIT(s, lvl, head) vw_add((s), (int)strlen(s), (lvl), (head))
static void view_open(int mode, int to_bottom) {
    int i;
    g_view = mode; vw_n = 0; vw_pn = 0;
    if (mode == 2) {
        VW_LIT("A problem was found. START GAME anyway?", 1, 1);
        for (i = 0; i < fe.nstatus; i++) vw_add(fe.status[i], (int)strlen(fe.status[i]), fe.status_level[i], 0);
        VW_LIT(" ", 0, 0);
        VW_LIT("SET: run anyway      MENU: cancel      (UP/DOWN: scroll)", 0, 1);
    } else {
        VW_LIT("FILES", 0, 1);
        if (fe.s.iwad[0]) vw_add_text("IWAD: ", fe.s.iwad, 0); else VW_LIT("IWAD: none found", 2, 0);
        for (i = 0; i < fe.s.npwad; i++) vw_add_text("PWAD: ", fe.s.pwad[i], 0);
        for (i = 0; i < fe.s.ndeh; i++) vw_add_text("DEH:  ", fe.s.deh[i], 0);
        VW_LIT(" ", 0, 0);
        VW_LIT("COMPATIBILITY CHECK", 0, 1);
        if (fe.nstatus == 0) VW_LIT("nothing to report", 0, 0);
        for (i = 0; i < fe.nstatus; i++) vw_add(fe.status[i], (int)strlen(fe.status[i]), fe.status_level[i], 0);
        if (g_full_n > 0) {                                                                 // every console line of the last run
            int s0 = 0, e;
            VW_LIT(" ", 0, 0);
            VW_LIT("LAST RUN LOG (also in A/DOOMERR.TXT after an error)", 0, 1);
            for (e = 0; e <= g_full_n; e++) if (e == g_full_n || g_full[e] == '\n') { if (e > s0) vw_add(g_full + s0, e - s0, -1, 0); s0 = e + 1; }
        }
    }
    g_view_top = to_bottom ? (vw_n > VW_ROWS ? vw_n - VW_ROWS : 0) : 0;
    g_view_dirty = 1;
}
static void view_scroll(int d) {
    int mx = vw_n > VW_ROWS ? vw_n - VW_ROWS : 0, t = g_view_top + d;
    if (t < 0) t = 0;
    if (t > mx) t = mx;
    if (t != g_view_top) { g_view_top = t; g_view_dirty = 1; }
}
static void view_draw(void) {
    fe_col_t bg = fe_rgb(12, 12, 18), ink = fe_rgb(215, 215, 215), warn = fe_rgb(255, 190, 60), err = fe_rgb(255, 110, 100), head = fe_rgb(120, 200, 255), foot = fe_rgb(150, 150, 150);
    char line[VW_COLS + 2], hdr[48]; int i, y = 20, k, q = 0;
    fe_vp = (unsigned char *)vid_get_viewport_active_buffer(); fe_vbw = vid_get_viewport_byte_width(); fe_vh = vid_get_viewport_height();
    g_view_dirty = 0;
    if (!fe_vp) return;
    fe_block(0, 0, 720, 240, &bg);
    { const char *t = g_view == 2 ? "PROBLEM FOUND" : "INFO / LOG"; while (*t) hdr[q++] = *t++; hdr[q++] = ' '; hdr[q++] = '('; }
    { unsigned a = (unsigned)g_view_top + 1, b = (unsigned)(g_view_top + VW_ROWS < vw_n ? g_view_top + VW_ROWS : vw_n), n = (unsigned)vw_n, d[4]; int z;
      unsigned v[3]; v[0] = a; v[1] = b; v[2] = n;
      for (z = 0; z < 3; z++) { int c = 0; unsigned x = v[z]; if (!x) d[c++] = 0; while (x) { d[c++] = x % 10; x /= 10; } while (c) hdr[q++] = (char)('0' + d[--c]); hdr[q++] = z == 0 ? '-' : (z == 1 ? '/' : ')'); } }
    hdr[q] = 0;
    fe_text(8, 2, hdr, 1, 1, &head);
    for (i = g_view_top; i < vw_n && i < g_view_top + VW_ROWS; i++, y += 16) {
        const fe_col_t *c = vw_head[i] ? &head : (vw_lvl[i] == 2 ? &err : (vw_lvl[i] == 1 ? &warn : &ink));
        for (k = 0; k < vw_len[i] && k < VW_COLS; k++) line[k] = vw_p[i][k];
        line[k] = 0; fe_text(8, y, line, 1, 1, c);
    }
    if (vw_n > VW_ROWS) {                                                                   // scroll bar
        int h = 192 * VW_ROWS / vw_n, top = 20 + 192 * g_view_top / vw_n; fe_col_t sb = fe_rgb(90, 90, 110);
        if (h < 6) h = 6;
        fe_block(714, top, 4, h, &sb);
    }
    fe_text(8, 224, g_view == 2 ? "SET: run anyway   MENU: cancel   UP/DOWN: scroll" : "UP/DOWN scroll   LEFT/RIGHT page   SET/MENU: close", 1, 1, &foot);
}
// returns 1 when the key was used by the viewer (mode 2: SET and other non-scroll keys are NOT used, they answer the question)
static int view_key(int k) {
    if (k == FE_K_UP) { view_scroll(-1); return 1; }
    if (k == FE_K_DOWN) { view_scroll(1); return 1; }
    if (k == FE_K_LEFT) { view_scroll(-VW_ROWS + 1); return 1; }
    if (k == FE_K_RIGHT) { view_scroll(VW_ROWS - 1); return 1; }
    if (g_view == 1) { g_view = 0; fe.dirty = 1; return 1; }                                // SET / MENU: close
    return 0;
}
#endif
