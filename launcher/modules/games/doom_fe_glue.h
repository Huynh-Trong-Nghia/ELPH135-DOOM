// doom_fe_glue.h - the FRONT-END menu shown before the game starts (pure logic, no CHDK includes; gui_doom.c draws it and feeds it keys,
// launcher/tests/fe_test.c drives it on a PC). It looks like DOOM's pause menu and lets the player choose the WAD, PWAD and DEH file BEFORE the
// game starts, with the chosen path printed under each item and a compatibility verdict (doom_wadcheck.h) so that an incompatible
// WAD/PWAD pair is refused here instead of stopping the engine (or the camera) later.
//
//   items: 0 START GAME   1 CHOOSE WAD   2 CHOOSE PWAD   3 CHOOSE DEH   4 EXIT (back to CHDK's Games menu)
//   keys:  UP/DOWN move, SET select, LEFT forget the chosen file of the current item (back to automatic), MENU = EXIT
//
// Hooks the platform provides (all of SEL_*, WC_* of doom_select.h / doom_wadcheck.h plus):
//   FE_CFG(name, text, len)          write a .CFG file in the card root
//   FE_START()                       the player pressed START GAME and the verdict allows it (launcher then starts the blob)
//   FE_EXIT()                        leave to the Games menu
//   FE_BROWSE(kind)                  open the file browser: 0 = IWAD, 1 = PWAD, 2 = DEH, 3 = ADD a PWAD, 4 = ADD a DEH (launcher calls fe_refresh() after a choice)
//   FE_UI_BEGIN() FE_UI_ITEM(row, label, selected, enabled) FE_UI_PATH(row, text, level) FE_UI_STATUS(i, text, level)
//   FE_UI_ERR(i, text)               one line of the engine's last messages (after a run that stopped)
//   FE_UI_FOOT(text) FE_UI_END()     drawing
#ifndef DOOM_FE_GLUE_H
#define DOOM_FE_GLUE_H

#define FE_K_UP    1
#define FE_K_DOWN  2
#define FE_K_LEFT  3
#define FE_K_RIGHT 4
#define FE_K_SET   5
#define FE_K_MENU  6
#ifndef FE_ENGINE
#define FE_ENGINE()        0         // 0 = vanilla engine (DOOM.BIN), 1 = Boom/MBF engine (DOOMBOOM.BIN, PrBoom): the launcher defines these
#define FE_ENGINE_TOGGLE() ((void)0)
#endif
#define FE_K_VIDEO 7           // VIDEO button: ADD a file to the PWAD / DEH list (SET replaces the list with one file)

#define FE_NITEMS 5
#define FE_MAXST  12

typedef struct {
    int       item;                    // selected row
    sel_t     s;                       // what would be loaded
    wc_info_t iw, pw[SEL_MAX_PWAD];
    int       level;                   // worst verdict over everything: WC_OK / WC_WARN / WC_FATAL
    char      status[FE_MAXST][128]; int status_level[FE_MAXST]; int nstatus;    // ALL check results are kept (the main screen shows 3, the info screen all)
    char      lasterr[3][72]; int nlasterr;       // what the engine said when the previous run stopped
    char      msg[72];                 // transient message ("Cannot start: ...")
    int       msg_level;               // colour of msg: WC_FATAL (red) or WC_WARN (amber, used for the confirmation question)
    int       need_confirm;            // some PWAD may need GZDoom: START GAME asks "run it anyway?" first
    int       asking;                  // 1 while that question is on screen (SET = yes, anything else = no)
    int       dirty;
} fe_t;
static fe_t fe;

static void fe_status(const char *t, int level) {
    int i = 0;
    if (fe.nstatus >= FE_MAXST) return;
    while (t[i] && i < 126) { fe.status[fe.nstatus][i] = t[i]; i++; }
    fe.status[fe.nstatus][i] = 0; fe.status_level[fe.nstatus] = level; fe.nstatus++;
}
static void fe_cat(char *d, int max, const char *a) { int n = 0; while (d[n]) n++; while (*a && n < max - 1) d[n++] = *a++; d[n] = 0; }

// Re-resolve the selection from the .CFG files / card, scan the files and judge them.
static void fe_refresh(void) {
    int i; wc_verdict_t v; char t[80];
    fe.nstatus = 0; fe.level = WC_OK; fe.msg[0] = 0; fe.msg_level = WC_FATAL; fe.need_confirm = 0; fe.asking = 0;
    sel_resolve(&fe.s);
    // A PWAD (NERVE.WAD, a map pack ...) chosen in the WAD slot cannot be an IWAD and the engine stops with an error: use it as a PWAD instead,
    // on top of an IWAD found on the card (DOOM2.WAD ...), and say so.
    if (fe.s.iwad[0] && fe.s.iwad_src == SEL_SRC_CHOSEN) {
        wc_info_t tw; wc_scan(fe.s.iwad, &tw);
        if (tw.ok && !tw.is_iwad) {
            int k, j;
            for (k = 0; sel_iwad_names[k]; k++) {
                char full[SEL_PATH]; wc_info_t cand;
                sel_full(full, sel_iwad_names[k]);
                if (!SEL_EXISTS(full) || sel_streq(full, fe.s.iwad)) continue;
                wc_scan(full, &cand);
                if (!cand.ok || !cand.is_iwad) continue;
                if (fe.s.npwad < SEL_MAX_PWAD) {                                   // the chosen file becomes the first PWAD
                    for (j = fe.s.npwad; j > 0; j--) { int c; for (c = 0; (fe.s.pwad[j][c] = fe.s.pwad[j - 1][c]) != 0; c++) ; }
                    { int c; for (c = 0; (fe.s.pwad[0][c] = fe.s.iwad[c]) != 0; c++) ; }
                    fe.s.npwad++;
                }
                { int c; for (c = 0; (fe.s.iwad[c] = full[c]) != 0; c++) ; }
                fe.s.iwad_src = SEL_SRC_AUTO;
                sel_note(&fe.s, "Chosen WAD is a PWAD: used as PWAD on IWAD ", sel_iwad_names[k]);
                break;
            }
        }
    }
    for (i = 0; i < fe.s.nnote; i++) fe_status(fe.s.note[i], WC_WARN);
    if (fe.s.nnote && fe.level < WC_WARN) fe.level = WC_WARN;
    if (!fe.s.iwad[0]) { fe_status("No IWAD found: put DOOM2.WAD / DOOM.WAD / DOOM1.WAD on the card or choose one", WC_FATAL); fe.level = WC_FATAL; fe.iw.ok = 0; }
    else {
        wc_scan(fe.s.iwad, &fe.iw);
        wc_judge_iwad(&fe.iw, &v);
        if (v.nlines) fe_status(v.line[0], v.level);
        if (v.level > fe.level) fe.level = v.level;
    }
    for (i = 0; i < fe.s.npwad; i++) {
        int k;
        wc_scan(fe.s.pwad[i], &fe.pw[i]);
        wc_judge(fe.s.iwad[0] ? &fe.iw : 0, &fe.pw[i], &v);
        if (v.confirm) fe.need_confirm = 1;
        for (k = 0; k < v.nlines; k++) fe_status(v.line[k], v.level);
        if (v.level > fe.level) fe.level = v.level;
    }
    for (i = 0; i < fe.s.ndeh; i++) {
        wc_judge_deh(fe.s.deh[i], &v);
        if (v.nlines) fe_status(v.line[0], v.level);
        if (v.level > fe.level) fe.level = v.level;
    }
    if (fe.level == WC_OK) fe_status("Ready: no compatibility problem found", WC_OK);
    fe.dirty = 1;
}

static void fe_init(void) { fe.item = 0; fe.nlasterr = 0; fe.msg[0] = 0; fe.msg_level = WC_FATAL; fe.asking = 0; fe_refresh(); }

static void fe_set_lasterr(const char lines[][72], int n) {          // lines of the engine's last messages (shown on the screen)
    int i, k;
    fe.nlasterr = n > 3 ? 3 : n;
    for (i = 0; i < fe.nlasterr; i++) { for (k = 0; lines[i][k] && k < 71; k++) fe.lasterr[i][k] = lines[i][k]; fe.lasterr[i][k] = 0; }
    fe.dirty = 1;
}

static void fe_path_line(char *out, int max, const char *path, const char *tag) {   // shorten from the left: "~/long/folder/NAME.WAD"
    int n = 0, take, i, q = 0;
    while (path[n]) n++;
    take = n > 30 ? 29 : n;
    out[0] = 0;
    if (n > 30) out[q++] = '~';
    for (i = n - take; i < n && q < max - 1; i++) out[q++] = path[i];
    out[q] = 0;
    if (tag) { fe_cat(out, max, "  "); fe_cat(out, max, tag); }
}

static void fe_draw(void) {
    static const char *const label[FE_NITEMS] = { "START GAME", "CHOOSE WAD", "CHOOSE PWAD", "CHOOSE DEH", "EXIT" };
    char t[80]; int i;
    FE_UI_BEGIN();
    for (i = 0; i < FE_NITEMS; i++) FE_UI_ITEM(i, (i == 0 && FE_ENGINE()) ? "START GAME [BOOM]" : label[i], i == fe.item, i != 0 || fe.s.iwad[0] != 0);
    // chosen files, printed under their item
    if (fe.s.iwad[0]) fe_path_line(t, 80, fe.s.iwad, fe.s.iwad_src == SEL_SRC_CHOSEN ? "(chosen)" : "(auto)"); else { t[0] = 0; fe_cat(t, 80, "(none found)"); }
    FE_UI_PATH(1, t, fe.s.iwad[0] ? WC_OK : WC_FATAL);
    if (fe.s.npwad == 0) { t[0] = 0; fe_cat(t, 80, "none"); }
    else { fe_path_line(t, 80, fe.s.pwad[0], 0); if (fe.s.npwad > 1) { char n[16]; n[0] = ' '; n[1] = '+'; n[2] = (char)('0' + fe.s.npwad - 1); n[3] = 0; fe_cat(t, 80, n); fe_cat(t, 80, " more"); } }
    FE_UI_PATH(2, t, WC_OK);
    if (fe.s.deh_off) { t[0] = 0; fe_cat(t, 80, "off (DOOMDEH.CFG says NONE)"); }
    else if (fe.s.ndeh == 0) { t[0] = 0; fe_cat(t, 80, "none"); }
    else { fe_path_line(t, 80, fe.s.deh[0], fe.s.deh_src == SEL_SRC_CHOSEN ? "(chosen)" : "(paired)"); if (fe.s.ndeh > 1) { char n[16]; n[0] = ' '; n[1] = '+'; n[2] = (char)('0' + fe.s.ndeh - 1); n[3] = 0; fe_cat(t, 80, n); } }
    FE_UI_PATH(3, t, WC_OK);
    // verdict / messages
    if (fe.msg[0]) FE_UI_STATUS(0, fe.msg, fe.msg_level);
    else for (i = 0; i < fe.nstatus && i < 3; i++) FE_UI_STATUS(i, fe.status[i], fe.status_level[i]);
    if (fe.nlasterr && !fe.msg[0]) { FE_UI_STATUS(3, "Last run stopped (RIGHT: full log):", WC_WARN); for (i = 0; i < fe.nlasterr; i++) FE_UI_ERR(i, fe.lasterr[i]); }
    FE_UI_FOOT((fe.item == 2 || fe.item == 3) ? "SET:new VIDEO:add LEFT:clear RIGHT:info" : (fe.item == 0 ? "SET:start VIDEO:engine RIGHT:info" : "UP/DN SET:select LEFT:forget RIGHT:info"));
    FE_UI_END();
    fe.dirty = 0;
}

static void fe_forget_current(void) {
    if (fe.item == 1) FE_CFG("DOOMWAD.CFG", "\n", 1);               // empty file = automatic
    else if (fe.item == 2) FE_CFG("DOOMPWAD.CFG", "\n", 1);
    else if (fe.item == 3) FE_CFG("DOOMDEH.CFG", "AUTO\n", 5);
    else return;
    fe_refresh();
}

static void fe_key(int k) {
    if (fe.asking) {                                               // "PWAD may need GZDoom - run anyway?" : SET = yes, any other key = no
        fe.asking = 0; fe.msg[0] = 0; fe.dirty = 1;
        if (k == FE_K_SET) FE_START();
        return;
    }
    if (k == FE_K_UP)   { fe.item = (fe.item + FE_NITEMS - 1) % FE_NITEMS; fe.msg[0] = 0; fe.dirty = 1; }
    else if (k == FE_K_DOWN) { fe.item = (fe.item + 1) % FE_NITEMS; fe.msg[0] = 0; fe.dirty = 1; }
    else if (k == FE_K_LEFT) fe_forget_current();
    else if (k == FE_K_VIDEO) {                                    // VIDEO: START GAME = switch engine (Vanilla / Boom-MBF), PWAD / DEH rows = ADD another file
        if (fe.item == 0) { FE_ENGINE_TOGGLE(); fe.msg[0] = 0; fe.dirty = 1; }
        else if (fe.item == 2) FE_BROWSE(3);
        else if (fe.item == 3) FE_BROWSE(4);
        else { fe.msg[0] = 0; fe_cat(fe.msg, 72, "VIDEO: engine (START GAME) / add a file (PWAD, DEH rows)"); fe.msg_level = WC_WARN; fe.dirty = 1; }
    }
    else if (k == FE_K_MENU) FE_EXIT();
    else if (k == FE_K_SET) {
        if (fe.item == 0) {
            if (!fe.s.iwad[0]) {                                       // the only hard stop: no IWAD at all, there is nothing to start
                fe.msg[0] = 0; fe.msg_level = WC_FATAL; fe_cat(fe.msg, 72, "Cannot start: no IWAD (DOOM2.WAD / DOOM.WAD) chosen or found");
                fe.dirty = 1;
            } else if (fe.level == WC_FATAL) {                         // a real problem: say what it is, but let the player decide
                int i; fe.msg[0] = 0; fe.msg_level = WC_WARN; fe_cat(fe.msg, 72, "Run anyway? SET=yes, other=no. ");
                for (i = 0; i < fe.nstatus; i++) if (fe.status_level[i] == WC_FATAL) { fe_cat(fe.msg, 72, fe.status[i]); break; }
                fe.asking = 1; fe.dirty = 1;
            } else if (fe.need_confirm) {                              // GZDoom PWAD: warn, but let the player decide
                fe.msg[0] = 0; fe_cat(fe.msg, 72, "PWAD may need GZDoom. Run anyway? SET=yes, other=no");
                fe.msg_level = WC_WARN; fe.asking = 1; fe.dirty = 1;
            } else FE_START();
        } else if (fe.item >= 1 && fe.item <= 3) FE_BROWSE(fe.item - 1);
        else FE_EXIT();
    }
}
#endif
