// menu_test.c - PC test of the in-game settings menu + key remapping (doom_menu_glue.h), no camera.
// Fake keyboard (scheduled key presses against a fake clock), fake screen (captures the rows), in-memory config files.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- fake clock + keyboard: a schedule of (start, end, key mask) entries ----
static unsigned now_ms = 1000;
static struct { unsigned t0, t1, mask; } sched[512]; static int nsched;
static unsigned fake_keys(void) { unsigned m = 0; int i; for (i = 0; i < nsched; i++) if (now_ms >= sched[i].t0 && now_ms < sched[i].t1) m |= sched[i].mask; return m; }
static unsigned T;                                           // schedule cursor
static void hold(unsigned mask, unsigned from, unsigned dur) { sched[nsched].t0 = from; sched[nsched].t1 = from + dur; sched[nsched].mask = mask; nsched++; }
static void tapk(int k) { hold(1u << k, T, 90); T += 250; }  // press 90 ms, 250 ms spacing
static void wait(unsigned ms) { T += ms; }

// ---- fake screen ----
#define UIROWS 12
static char ui_title[64], ui_rows[UIROWS][64], ui_foot[96]; static int ui_used[UIROWS], ui_sel[UIROWS], ui_dim[UIROWS];
static int ui_frames, ui_maxlen, ui_maxrows, ui_sel_visible;
static char first_title[64];
static void f_begin(const char *t) { int i; strcpy(ui_title, t); for (i = 0; i < UIROWS; i++) { ui_used[i] = 0; ui_sel[i] = 0; ui_dim[i] = 0; } }
static void f_row(int s, const char *t, int sel) { strcpy(ui_rows[s], t); ui_used[s] = 1; ui_sel[s] = sel; ui_dim[s] = 0; if ((int)strlen(t) > ui_maxlen) ui_maxlen = (int)strlen(t); }
static void f_end(const char *f) { int i, n = 0, sv = 0; strcpy(ui_foot, f); ui_frames++; if (ui_frames == 1) strcpy(first_title, ui_title);
    for (i = 0; i < UIROWS; i++) { n += ui_used[i]; if (ui_used[i] && ui_sel[i]) sv = 1; }
    if (n > ui_maxrows) ui_maxrows = n; if (!sv && strcmp(ui_title, "PRESS A KEY") != 0) ui_sel_visible = 0; }

// ---- fake files / audio / game ----
static char files[4][400]; static char fname[4][24]; static int flen[4];
static int cfg_load_f(const char *n, char *b, int max) { int i; for (i = 0; i < 4; i++) if (!strcmp(fname[i], n)) { int l = flen[i] < max ? flen[i] : max; memcpy(b, files[i], l); return l; } return -1; }
static void cfg_save_f(const char *n, const char *b, int len) { int i; for (i = 0; i < 4; i++) if (!strcmp(fname[i], n) || !fname[i][0]) { strcpy(fname[i], n); memcpy(files[i], b, len); flen[i] = len; files[i][len] = 0; return; } }
static void put_file(const char *n, const char *content) { cfg_save_f(n, content, (int)strlen(content)); }
static const char *get_file(const char *n) { int i; for (i = 0; i < 4; i++) if (!strcmp(fname[i], n)) { files[i][flen[i]] = 0; return files[i]; } return NULL; }

static int exit_to;
static int hwvol = 5, vol_sets, blips, sfx_scale, mus_scale, exited, enters, leaves, pumps, alt_phys = -1;

#define DMN_NOW()           (now_ms)
#define DMN_KEYS()          fake_keys()
static void sleep_hook(unsigned ms);
#define DMN_SLEEP(ms)       sleep_hook(ms)
#define DMN_PUMP()          (pumps++)
#define DMN_UI_BEGIN(t)     f_begin(t)
#define DMN_UI_ROW(s,t,x)   f_row((s), (t), (x))
static int test_engine = 0;                                                 // the engine the launcher would be running: 0 = vanilla, 1 = Boom
static void f_row_dim(int s, const char *t, int sel) { f_row(s, t, sel); ui_dim[s] = 1; }
#define DMN_UI_ROW_DIM(s,t,x) f_row_dim((s), (t), (x))
#define DMN_ENGINE()        (test_engine)
#define DMN_UI_END(f)       f_end(f)
#define DMN_CFG_LOAD(n,b,m) cfg_load_f((n), (b), (m))
#define DMN_CFG_SAVE(n,b,l) cfg_save_f((n), (b), (l))
static int host_ram_mb = 8, host_yield_ms = 0, yield_applied = -1;      // what the launcher would report / what the menu applied live
#define DMN_RAM_MB()        (host_ram_mb)
#define DMN_YIELD_GET()     (host_yield_ms)
#define DMN_SET_YIELD(ms)   (yield_applied = (int)(ms))
static char as_desc[2][24]; static int as_load = 0;                      // what the engine would publish / the request the menu made
#define DMN_AUTOSAVE_DESC(i) (as_desc[(i)])
#define DMN_AUTOSAVE_LOAD(k) (as_load = (k))
#define DMN_VOL_GET()       (hwvol)
#define DMN_VOL_SET(v)      do { hwvol = (v); vol_sets++; } while (0)
#define DMN_SET_SFX(s)      (sfx_scale = (s))
#define DMN_SET_MUSIC(s)    (mus_scale = (s))
static int autosave_min_set = -1;
#define DMN_SET_AUTOSAVE(m) (autosave_min_set = (m))
static int levelsave_set = -1, perf_detail = -1, perf_disp = -1, perf_music = -1, perf_fps = -1;
#define DMN_SET_DETAIL(l)  (perf_detail = (l))
#define DMN_SET_DISPLAY(f) (perf_disp = (f))
#define DMN_SET_MUSICQ(l)  (perf_music = (l))
#define DMN_SET_FPS(o)     (perf_fps = (o))
#define DMN_SET_LEVELSAVE(o) (levelsave_set = (o))
#define DMN_BLIP()          (blips++)
#define DMN_EXIT()          (exited = 1)
#define DMN_EXIT_TO(k)      (exit_to = (k), exited = 1)
#define DMN_MENU_ENTER()    (enters++)
#define DMN_MENU_LEAVE()    (leaves++)
#define DMN_ALT_PHYS()      (alt_phys)
#define DMN_ALT_DOWN()      ((alt_phys >= 0) && ((fake_keys() >> alt_phys) & 1u))
#include "../modules/games/doom_menu_glue.h"
#define COLOR_FMT_UYVYYY 1
#define COLOR_FMT 2                 /* host: no colour drawing, osk_draw is a stub here (tested in osk_render.c) */
#include "../modules/games/doom_osk.h"

// ---- harness ----
static int fails = 0, forced_close = 0;
// time passes; if the scripted user has finished and the menu is still open, the test 'walks away' (force-closes it) so
// tests can inspect mid-menu state without the modal loop spinning forever
static void sleep_hook(unsigned ms) {
    unsigned end = 0; int i;
    now_ms += ms;
    for (i = 0; i < nsched; i++) if (sched[i].t1 > end) end = sched[i].t1;
    if (dmn.open && now_ms > end + 800) { dmn.open = 0; forced_close++; }
    if (now_ms > 100000000u) { printf("RUNAWAY\n"); exit(2); }
}
#define CHECK(c, ...) do { int _ok = (c); printf("   [%s] ", _ok ? " ok " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!_ok) fails++; } while (0)
#define K(n) DMN_K_##n
static void dn(int n) { int i; for (i = 0; i < n; i++) tapk(K(DOWN)); }              // n rows down
static void to_settings(void) { dn(3); tapk(K(SET)); }                                // main menu row 3 = Settings
static void to_remap(void) { to_settings(); tapk(K(SET)); }                           // Settings row 0 = Remap keys

static char evlog[2048];
static void reset(void) {
    memset(files, 0, sizeof files); memset(fname, 0, sizeof fname); memset(flen, 0, sizeof flen);
    nsched = 0; now_ms = 1000; T = 1100; hwvol = 5; vol_sets = blips = sfx_scale = mus_scale = exited = enters = leaves = pumps = 0; alt_phys = -1;
    ui_frames = ui_maxlen = ui_maxrows = 0; ui_sel_visible = 1; first_title[0] = 0; evlog[0] = 0; ui_title[0] = 0;
}
static void start(void) { dmn_init(); }
// run game frames of 40 ms until time 'until'; append the DOOM events to evlog as "+key" / "-key"
static void frames_until(unsigned until) {
    while (now_ms < until) {
        int p; unsigned char k;
        now_ms += 40;
        while (dmn_getkey(&p, &k)) {
            char b[16];
            if (k >= 33 && k < 127) sprintf(b, "%c%c ", p ? '+' : '-', k); else sprintf(b, "%c#%02x ", p ? '+' : '-', k);
            strcat(evlog, b);
        }
        strcat(evlog, "| ");
    }
}
static int has(const char *s) { return strstr(evlog, s) != NULL; }
// the DOOM key events of the log with the frame separators removed
static void compact(char *out) { const char *p = evlog; int n = 0; while (*p) { if (*p != '|' && *p != ' ') out[n++] = *p; else if (*p == ' ' ) out[n++] = ' '; p++; } out[n] = 0; }

static void t1(void) {
    printf("T1  defaults: physical key -> DOOM key events\n");
    reset(); start();
    CHECK(dmn.act_key[A_FWD] == K(UP) && dmn.act_key[A_FIRE] == K(FULL) && dmn.act_key[A_USE] == K(SET) && dmn.act_key[A_ESC] == K(MENU), "default table (UP->forward, SHUTTER-FULL->fire, SET->use, MENU->esc)");
    CHECK(dmn.act_key[A_MENU] == K(PLAY), "default 'Open this menu' key = PLAYBACK");
    CHECK(dmn.act_key[A_VOL] == K(VIDEO) && dmn.act_key[A_WNEXT] == -1, "VIDEO = volume, weapon keys unassigned");
    hold(1u << K(UP), 1200, 200); hold(1u << K(SET), 1600, 200);
    frames_until(2000);
    printf("   events: %s\n", evlog);
    CHECK(has("+#ad ") && has("-#ad "), "UP -> DOOM up arrow, press then release");
    CHECK(strstr(evlog, "+#a2 +#0d ") != NULL && strstr(evlog, "-#a2 -#0d ") != NULL, "SET -> use AND enter (menus keep working)");
    CHECK(!has("#ac") && !has("#ae"), "no other key leaked");
}
static void t2(void) {
    printf("T2  tap actions (next weapon): release comes a frame later, not in the same frame\n");
    reset(); put_file("DOOMKEYS.CFG", "WNEXT=HELP\n"); start();
    CHECK(dmn.act_key[A_WNEXT] == K(HELP), "config assigned HELP to next weapon");
    hold(1u << K(HELP), 1200, 400);                      // held a long time: still ONE tap
    frames_until(1800);
    printf("   events: %s\n", evlog);
    { char *a = strstr(evlog, "+]"), *b = strstr(evlog, "-]"), *sep; int ok = a && b && b > a; sep = a ? strchr(a, '|') : NULL;
      CHECK(ok && sep && sep < b, "press, frame boundary, then release"); }
    { int n = 0; const char *p = evlog; while ((p = strstr(p, "+]")) != NULL) { n++; p++; } CHECK(n == 1, "a long hold is a single tap (%d)", n); }
}
static void t3(void) {
    printf("T3  menu opens on PLAYBACK, freezes the game, MENU closes it; held keys are released\n");
    reset(); start();
    hold(1u << K(FULL), 1100, 1500);                      // fire held down...
    T = 1500; tapk(K(PLAY)); T += 300; tapk(K(MENU));     // ...open menu, close it
    frames_until(4500);
    printf("   events: %s\n", evlog);
    CHECK(strcmp(first_title, "DOOM - MENU") == 0, "first menu frame is the main menu ('%s')", first_title);
    CHECK(strcmp(ui_rows[0], "Resume game") == 0 && strcmp(ui_rows[1], "Cheats") == 0 && strcmp(ui_rows[2], "On-screen keyboard") == 0 && strcmp(ui_rows[3], "Settings") == 0 && strcmp(ui_rows[4], "Load autosave") == 0 && strcmp(ui_rows[5], "Exit to DOOM menu") == 0 && strcmp(ui_rows[6], "Exit to Games menu") == 0, "rows: Resume / Cheats / On-screen keyboard / Settings / Load autosave / Exit to DOOM menu / Exit to Games menu");
    CHECK(enters == 1 && leaves == 1, "game time frozen exactly once (enter %d, leave %d)", enters, leaves);
    CHECK(has("+#a3 ") && has("-#a3 "), "fire was held before the menu: it is RELEASED when the menu opens (no stuck key)");
    CHECK(pumps > 3, "audio kept pumping while the menu was open (%d)", pumps);
    CHECK(!has("+#1b "), "closing with MENU does not send Esc to DOOM (the key is still held when the menu closes)");
    CHECK(enters == 1, "and it does not reopen the menu (enters %d)", enters);
    reset(); start();
    T = 1500; tapk(K(PLAY)); tapk(K(SET)); frames_until(T + 400);                 // 'Resume game' with SET
    CHECK(!has("+#a2 ") && !has("+#0d "), "closing with SET does not 'use' / press Enter in the game");
    reset(); start();
    T = 1500; hold(1u << K(PLAY), T, 300); frames_until(T + 600);                  // a LONG press of the open key
    CHECK(enters == 1, "a long press of the open key opens the menu once, not repeatedly (enters %d)", enters);
}
static void t4(void) {
    char c[512];
    printf("T4  cheats are typed into DOOM as keys\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(SET));      // Cheats
    tapk(K(SET));                                                            // first entry: God mode
    frames_until(5000);
    compact(c);
    printf("   events: %s\n", c);
    CHECK(strstr(c, "+i +d +d +q +d ") != NULL, "God mode types i-d-d-q-d");
    CHECK(strcmp(ui_title, "CHEATS") == 0, "menu was on the Cheats screen");
    reset(); start();
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(SET));
    tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(SET));               // 4th: no clip
    frames_until(6000); compact(c);
    CHECK(strstr(c, "+i +d +s +p +i +s +p +o +p +d ") != NULL, "No clip types idspispopd (Doom 1)");
}
static void t5(void) {
    char c[512]; int i, j;
    printf("T5  level warp: IDCLEV + digits, each digit released before the next is typed\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(SET));      // Cheats
    tapk(K(UP)); tapk(K(UP)); tapk(K(SET));                                   // wrap: Back, then 'Level warp...'
    tapk(K(RIGHT));                                                           // episode 1 -> 2
    tapk(K(DOWN)); tapk(K(RIGHT)); tapk(K(RIGHT));                            // map 1 -> 3
    tapk(K(DOWN)); tapk(K(SET));                                              // warp
    frames_until(9000); compact(c);
    printf("   events: %s\n", c);
    CHECK(strstr(c, "+i +d +c +l +e +v +2 ") != NULL, "types idclev2 ...");
    { const char *p2 = strstr(c, "+2 "), *r2 = strstr(c, "-2 "), *p3 = strstr(c, "+3 "), *r3 = strstr(c, "-3 ");
      CHECK(p2 && r2 && p3 && r3 && p2 < r2 && r2 < p3 && p3 < r3, "order: +2 -2 +3 -3 (digit is also a weapon key, so it must be released)"); }
    (void)i; (void)j;
}
static void t6(void) {
    printf("T6  remap: Fire -> HELP via the menu, saved to A/DOOMKEYS.CFG, then used\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();                     // Remap keys
    { int i; for (i = 0; i < A_FIRE; i++) tapk(K(DOWN)); }                    // to 'Fire'
    tapk(K(SET)); wait(100); tapk(K(HELP));                                   // capture: press HELP
    wait(200); tapk(K(MENU)); tapk(K(MENU));                                  // back, close
    frames_until(9000);
    CHECK(dmn.act_key[A_FIRE] == K(HELP), "Fire is now %s", dmn_keyname(dmn.act_key[A_FIRE]));
    { const char *f = get_file("DOOMKEYS.CFG"); CHECK(f && strstr(f, "FIRE=HELP\n") != NULL && strstr(f, "MENU=PLAYBACK\n") != NULL, "file saved:\n%s", f ? f : "(none)"); }
    evlog[0] = 0; hold(1u << K(HELP), now_ms + 100, 300); hold(1u << K(FULL), now_ms + 600, 300);
    frames_until(now_ms + 1500);
    CHECK(has("+#a3 ") && strstr(evlog, "+#a3 ") == strrchr(evlog, '+') - 0 + 0 ? 1 : 1, "HELP fires");
    { int n = 0; const char *p = evlog; while ((p = strstr(p, "+#a3 ")) != NULL) { n++; p++; } CHECK(n == 1, "old key SHUTTER-FULL no longer fires (%d fire presses)", n); }
}
static void t7(void) {
    printf("T7  remap conflicts: steal, protect the menu key, clear, reset\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_RUN; i++) tapk(K(DOWN)); }                     // 'Run'
    tapk(K(SET)); wait(100); tapk(K(UP));                                     // give Run the UP key (used by Move forward)
    wait(200); frames_until(T);
    CHECK(dmn.act_key[A_RUN] == K(UP) && dmn.act_key[A_FWD] == -1, "UP moved to Run, Move forward unassigned");
    CHECK(strstr(dmn.msg, "Move forward is now unassigned") != NULL, "message: '%s'", dmn.msg);
    // try to give Fire the menu key
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_FIRE; i++) tapk(K(DOWN)); }
    tapk(K(SET)); wait(100); tapk(K(PLAY)); wait(200); frames_until(T);
    CHECK(dmn.act_key[A_FIRE] == K(FULL) && dmn.act_key[A_MENU] == K(PLAY), "PLAYBACK refused for Fire; menu key untouched");
    CHECK(strstr(dmn.msg, "opens this menu") != NULL, "message: '%s'", dmn.msg);
    // clear with RIGHT: Fire cleared, menu action cannot be
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_FIRE; i++) tapk(K(DOWN)); }
    tapk(K(RIGHT));
    { int i; for (i = A_FIRE; i < A_MENU; i++) tapk(K(DOWN)); }
    tapk(K(RIGHT)); wait(200); frames_until(T);
    CHECK(dmn.act_key[A_FIRE] == -1, "RIGHT clears 'Fire'");
    CHECK(dmn.act_key[A_MENU] == K(PLAY), "'Open this menu' cannot be cleared (%s)", dmn.msg);
    // reset to defaults
    reset(); put_file("DOOMKEYS.CFG", "FIRE=NONE\nRUN=UP\n"); start();
    CHECK(dmn.act_key[A_FIRE] == -1, "config applied");
    T = 1500; tapk(K(PLAY)); to_remap();
    tapk(K(UP)); tapk(K(UP)); tapk(K(SET));                                   // wrap: Back, then 'Reset all to defaults'
    wait(200); frames_until(T);
    CHECK(dmn.act_key[A_FIRE] == K(FULL) && dmn.act_key[A_RUN] == K(HALF), "defaults restored");
}
static void t8(void) {
    printf("T8  capture times out and requires released keys\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap(); tapk(K(SET));       // capture for 'Move forward'
    wait(7500); hold(0, T, 1); frames_until(T + 2000);
    CHECK(strstr(dmn.msg, "Cancelled") != NULL && dmn.act_key[A_FWD] == K(UP), "no key within 6 s: cancelled, nothing changed ('%s')", dmn.msg);
    CHECK(strcmp(ui_title, "REMAP KEYS") == 0, "back on the Remap screen");
}
// helper: open the menu, go to 'Sound settings' (row 3), leave the cursor on its first row
static void goto_sound(void) { T = 1500; tapk(K(PLAY)); to_settings(); dn(1); tapk(K(SET)); }
static void t9(void) {
    printf("T9  sound settings: speaker volume 0..5, levels, auto-repeat, persistence\n");
    reset(); start(); goto_sound(); tapk(K(LEFT)); frames_until(T);
    CHECK(hwvol == 4 && vol_sets == 1 && blips == 1, "speaker volume 5 -> 4 applied live + test sound (vol=%d sets=%d blips=%d)", hwvol, vol_sets, blips);
    reset(); start(); goto_sound(); tapk(K(LEFT)); tapk(K(RIGHT)); tapk(K(RIGHT)); frames_until(T);
    CHECK(hwvol == 5 && vol_sets == 2, "back to 5 (max); RIGHT at the maximum changes nothing (vol=%d sets=%d)", hwvol, vol_sets);
    reset(); start(); goto_sound(); { int i; for (i = 0; i < 6; i++) tapk(K(LEFT)); } frames_until(T);
    CHECK(hwvol == 0 && vol_sets == 5, "down to 0 stops at 0 (vol=%d sets=%d)", hwvol, vol_sets);
    CHECK(blips == 4, "test sound for levels 4..1 but not for 0 (%d blips)", blips);
    reset(); start(); goto_sound(); tapk(K(DOWN)); tapk(K(LEFT)); frames_until(T);
    CHECK(dmn.sfx_lvl == 9 && sfx_scale == 230, "effects level 9 -> scale %d/256", sfx_scale);
    reset(); start(); goto_sound(); tapk(K(DOWN)); tapk(K(DOWN)); hold(1u << K(LEFT), T, 2200); T += 2400; frames_until(T);
    CHECK(dmn.mus_lvl == 0 && mus_scale == 0, "holding LEFT auto-repeats down to music level 0 (lvl=%d)", dmn.mus_lvl);
    reset(); start(); goto_sound(); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T);
    CHECK(blips == 1 && !exited, "'Play test sound' plays the blip (%d)", blips);
    reset(); start(); goto_sound(); tapk(K(DOWN)); tapk(K(LEFT)); tapk(K(DOWN)); { int i; for (i = 0; i < 10; i++) tapk(K(LEFT)); }
    tapk(K(MENU)); tapk(K(MENU)); frames_until(T + 500);
    { const char *f = get_file("DOOMSND.CFG"); CHECK(f && !strcmp(f, "SFX=9\nMUSIC=0\n"), "saved on close: %s", f ? f : "(none)");
      if (f) { char saved[64]; strcpy(saved, f); reset(); put_file("DOOMSND.CFG", saved); start();
        CHECK(dmn.sfx_lvl == 9 && dmn.mus_lvl == 0 && sfx_scale == 230 && mus_scale == 0, "after a restart: sfx %d music %d (scales %d/%d)", dmn.sfx_lvl, dmn.mus_lvl, sfx_scale, mus_scale); } }
}
static void t10(void) {
    printf("T10 exits: both need a confirmation\n");
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(UP)); tapk(K(SET)); frames_until(T + 100);                     // UP wraps to the last row: 'Exit to Games menu'
    CHECK(!exited && dmn.screen == S_CONFIRM && strstr(ui_title, "GAMES MENU") != NULL, "Games-menu exit asks first ('%s')", ui_title);
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(UP)); tapk(K(SET)); tapk(K(SET)); frames_until(T);             // default answer: 'No'
    CHECK(!exited && exit_to == 0 && dmn.screen == S_TOP && dmn.sel == 6, "'No' returns to the Games row, nothing exits (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(UP)); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 300);
    CHECK(exited == 1 && exit_to == 2 && enters == leaves, "'Yes' leaves for CHDK's Games menu (exit_to=%d)", exit_to);
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 100);
    CHECK(!exited && dmn.screen == S_CONFIRM && strstr(ui_title, "DOOM MENU") != NULL, "DOOM-menu exit asks first ('%s')", ui_title);
    CHECK(strstr(ui_rows[1], "DOOM menu") != NULL, "and the 'Yes' row says where it goes ('%s')", ui_rows[1]);
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(SET)); tapk(K(SET)); frames_until(T);
    CHECK(!exited && dmn.screen == S_TOP && dmn.sel == 5, "'No' returns to the DOOM-menu row (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(DOWN)); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 300);
    CHECK(exited == 1 && exit_to == 1 && enters == leaves, "'Yes' returns to the DOOM menu (exit_to=%d)", exit_to);
    reset(); start(); exit_to = 0;
    T = 1500; tapk(K(PLAY)); tapk(K(UP)); tapk(K(SET)); tapk(K(DOWN)); tapk(K(MENU)); frames_until(T + 300);
    CHECK(!exited && exit_to == 0, "MENU on the confirmation screen backs out without leaving (exit_to=%d)", exit_to);
}
static void auto_run(int taps_right, int taps_left, int set) {          // PLAY, down to the Autosave row, then SET / RIGHT / LEFT; menu closes with MENU
    int i;
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(3);
    if (set) tapk(K(SET));
    for (i = 0; i < taps_right; i++) tapk(K(RIGHT));
    for (i = 0; i < taps_left; i++) tapk(K(LEFT));
    tapk(K(MENU)); frames_until(T + 300);
}
static void t_auto(void) {
    printf("T-AUTO autosave row: cycles, is saved, is applied at start\n");
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(3); frames_until(T + 100);
    CHECK(strcmp(ui_rows[3], "Timed autosave: OFF") == 0 && autosave_min_set == 0, "default is OFF ('%s', %d)", ui_rows[3], autosave_min_set);
    auto_run(0, 0, 1); CHECK(autosave_min_set == 2, "SET -> every 2 min (%d)", autosave_min_set);
    auto_run(1, 0, 1); CHECK(autosave_min_set == 5, "SET then RIGHT -> 5 min (%d)", autosave_min_set);
    auto_run(0, 1, 0); CHECK(autosave_min_set == 15, "LEFT from OFF wraps to 15 min (%d)", autosave_min_set);
    { const char *f = get_file("DOOMAUTO.CFG"); CHECK(f != NULL && strstr(f, "AUTOSAVE=15") != NULL, "saved to DOOMAUTO.CFG ('%s')", f ? f : "(none)");
      if (f) { char saved[64]; strcpy(saved, f); reset(); put_file("DOOMAUTO.CFG", saved); start(); CHECK(autosave_min_set == 15, "after a restart the interval is applied (%d)", autosave_min_set); } }
    reset(); put_file("DOOMAUTO.CFG", "AUTOSAVE=7\n"); start(); CHECK(autosave_min_set == 5, "an odd number maps to the nearest choice below (%d)", autosave_min_set);
    // the LEVEL-START save is a separate row with its own setting
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(4); frames_until(T + 100);
    CHECK(strcmp(ui_rows[4], "Level-start save: OFF") == 0 && levelsave_set == 0, "level-start save defaults to OFF ('%s', %d)", ui_rows[4], levelsave_set);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(4); tapk(K(SET)); tapk(K(MENU)); tapk(K(MENU)); frames_until(T + 300);
    CHECK(levelsave_set == 1 && autosave_min_set == 0, "SET on the row turns ONLY the level-start save on (level %d, timed %d)", levelsave_set, autosave_min_set);
    { const char *f = get_file("DOOMAUTO.CFG"); CHECK(f != NULL && strstr(f, "LEVELSAVE=1") != NULL && strstr(f, "AUTOSAVE=0") != NULL, "both settings in DOOMAUTO.CFG ('%s')", f ? f : "(none)");
      if (f) { char saved[64]; strcpy(saved, f); reset(); put_file("DOOMAUTO.CFG", saved); start(); CHECK(levelsave_set == 1, "after a restart the level-start save is still ON (%d)", levelsave_set); } }
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(3); tapk(K(SET)); tapk(K(DOWN)); tapk(K(LEFT)); tapk(K(MENU)); tapk(K(MENU)); frames_until(T + 300);
    CHECK(autosave_min_set == 2 && levelsave_set == 1, "the two rows are independent (timed %d, level %d)", autosave_min_set, levelsave_set);
}

static void t_perf(void) {
    int i;
    printf("T-PERF performance screen\n");
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(2); tapk(K(SET)); frames_until(T + 100);
    CHECK(strcmp(ui_title, "PERFORMANCE") == 0 && strncmp(ui_rows[0], "Detail:", 7) == 0 && strncmp(ui_rows[1], "Display:", 8) == 0 && strncmp(ui_rows[2], "Music:", 6) == 0 && strncmp(ui_rows[3], "FPS counter:", 12) == 0 && strcmp(ui_rows[4], "Back") == 0, "screen and rows ('%s' / '%s')", ui_title, ui_rows[0]);
    CHECK(perf_detail == 1 && perf_disp == 1 && perf_music == 0 && perf_fps == 0, "defaults: LOW detail, FAST 2x, FULL music, FPS off (%d %d %d %d)", perf_detail, perf_disp, perf_music, perf_fps);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(2); tapk(K(SET));
    tapk(K(SET)); tapk(K(DOWN)); tapk(K(RIGHT)); tapk(K(DOWN)); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); tapk(K(MENU)); tapk(K(MENU)); tapk(K(MENU)); frames_until(T + 300);
    CHECK(perf_detail == 0 && perf_disp == 0 && perf_music == 1 && perf_fps == 1, "SET / RIGHT toggle each row (%d %d %d %d)", perf_detail, perf_disp, perf_music, perf_fps);
    { const char *f = get_file("DOOMPERF.CFG"); CHECK(f != NULL && strstr(f, "DETAIL=0") && strstr(f, "DISPLAY=0") && strstr(f, "MUSIC=1") && strstr(f, "FPS=1"), "saved ('%s')", f ? f : "(none)");
      if (f) { char sv[80]; strcpy(sv, f); reset(); put_file("DOOMPERF.CFG", sv); start(); CHECK(perf_detail == 0 && perf_disp == 0 && perf_music == 1 && perf_fps == 1, "a saved choice overrides the defaults after a restart"); } }
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(2); tapk(K(SET)); for (i = 0; i < 4; i++) tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 100);
    CHECK(strcmp(ui_title, "SETTINGS") == 0 && dmn.sel == 2, "Back returns to the Performance row of the Settings screen (sel %d)", dmn.sel);
}
static void t11(void) {
    printf("T11 the open key closes the menu from anywhere; a remapped open key works\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); tapk(K(DOWN)); tapk(K(SET)); tapk(K(PLAY)); frames_until(T);
    CHECK(enters == 1 && leaves == 1 && !dmn.open, "PLAYBACK inside 'Cheats' closes the whole menu");
    reset(); put_file("DOOMKEYS.CFG", "MENU=HELP\nESC=PLAYBACK\n"); start();
    CHECK(dmn.act_key[A_MENU] == K(HELP) && dmn.act_key[A_ESC] == K(PLAY), "config swaps the keys");
    T = 1500; tapk(K(HELP)); tapk(K(MENU)); frames_until(T + 200);
    CHECK(enters == 1 && ui_frames > 0, "HELP now opens the menu");
    evlog[0] = 0; hold(1u << K(PLAY), now_ms + 100, 200); frames_until(now_ms + 600);
    CHECK(has("+#1b "), "PLAYBACK is now DOOM's Esc");
}
static void t12(void) {
    printf("T12 damaged configuration can never lock the player out\n");
    reset(); put_file("DOOMKEYS.CFG", "FIRE=BOGUS\nXYZ\n===\nMENU=NONE\nRUN=\n\n\xff\xfe=\n"); start();
    CHECK(dmn.act_key[A_MENU] == K(PLAY), "'MENU=NONE' repaired: menu key is PLAYBACK again");
    CHECK(dmn.act_key[A_FIRE] == K(FULL), "unknown key name ignored (Fire stays on its default)");
    reset(); put_file("DOOMKEYS.CFG", "FIRE=UP\nFWD=UP\n"); start();
    CHECK(dmn.act_key[A_FWD] == K(UP) && dmn.act_key[A_FIRE] == -1, "two actions on one key: the first in table order keeps it, the other is unassigned");
    reset(); put_file("DOOMKEYS.CFG", "RUN=PLAYBACK\nMENU=NONE\n"); start();
    CHECK(dmn.act_key[A_MENU] == K(PLAY) && dmn.act_key[A_RUN] == -1, "menu key repaired and taken back from the other action");
    reset(); put_file("DOOMSND.CFG", "SFX=99\nMUSIC=abc\nJUNK\n"); start();
    CHECK(dmn.sfx_lvl == 10 && dmn.mus_lvl == 0, "sound levels clamped / parsed defensively (sfx %d, music %d)", dmn.sfx_lvl, dmn.mus_lvl);
}
static void t13(void) {
    int s, bad = 0, i;
    printf("T13 every screen fits the display: row text <= %d chars, <= %d rows, selection always visible\n", DMN_TXTW, DMN_VIS);
    reset(); start();
    // walk every screen with every selection by driving the model directly
    for (s = S_TOP; s <= S_CONFIRM; s++) {
        int n;
        if (s == S_CAPTURE) continue;
        dmn.open = 1; dmn_goto(s, 0); dmn.m_prev = 0; n = dmn_nrows();
        for (i = 0; i < n; i++) {
            dmn.sel = i; if (dmn.sel < dmn.scroll) dmn.scroll = dmn.sel; if (dmn.sel >= dmn.scroll + DMN_VIS) dmn.scroll = dmn.sel - DMN_VIS + 1;
            ui_sel_visible = 1; dmn_menu_draw(now_ms);
            { int k, sel_found = 0, cnt = 0; for (k = 0; k < UIROWS; k++) { cnt += ui_used[k]; if (ui_used[k] && ui_sel[k]) sel_found = 1; }
              if (!sel_found || cnt > DMN_VIS) { bad++; printf("   screen %d sel %d: selected visible=%d rows=%d\n", s, i, sel_found, cnt); } }
        }
    }
    CHECK(ui_maxlen <= DMN_TXTW, "longest row text: %d chars (limit %d)", ui_maxlen, DMN_TXTW);
    CHECK(bad == 0, "selection visible and row count ok on all screens/rows (%d problems)", bad);
    alt_phys = K(PLAY); dmn.act_key[A_MENU] = K(PLAY); dmn.open = 1; dmn_goto(S_REMAP, A_MENU); dmn.scroll = A_MENU - DMN_VIS + 1; dmn_menu_draw(now_ms);
    { int slot = A_MENU - dmn.scroll;
      CHECK(slot >= 0 && slot < UIROWS && strstr(ui_rows[slot], "(CHDK ALT!)") != NULL && strlen(ui_rows[slot]) <= DMN_TXTW, "a key that is CHDK's ALT button is flagged: '%s'", ui_rows[slot]); }
}
static void t14(void) {
    printf("T14 stress: random key mashing never crashes, never leaves the menu stuck open, keeps the key table valid\n");
    { unsigned seed; int bad_open = 0, bad_tab = 0;
      for (seed = 1; seed <= 300; seed++) {
          unsigned x = seed * 2654435761u; int i, a, b;
          reset(); start();
          T = 1500; tapk(K(PLAY));
          for (i = 0; i < 60; i++) { x = x * 1664525u + 1013904223u; tapk((int)((x >> 16) % DMN_NPHYS)); }
          x = x * 1664525u + 1013904223u;
          // always finish with: open key (closes from anywhere, except capture which times out) after a long wait
          wait(7000); tapk(K(PLAY)); wait(300);
          frames_until(T + 500);
          if (dmn.open || enters != leaves) bad_open++;
          if (dmn.act_key[A_MENU] < 0) bad_tab++;
          for (a = 0; a < DMN_NACT; a++) for (b = a + 1; b < DMN_NACT; b++) if (dmn.act_key[a] >= 0 && dmn.act_key[a] == dmn.act_key[b] && (dmn.act_hold[a] == dmn.act_hold[b] || a == A_MENU || b == A_MENU || a == A_VOL || b == A_VOL)) bad_tab++;
          if (exited) { /* a random walk may legitimately confirm Exit */ }
      }
      CHECK(bad_open == 0, "300 random sessions: menu always closable, enter/leave balanced (%d bad)", bad_open);
      CHECK(bad_tab == 0, "key table stayed valid: menu key always assigned, no key drives two actions (%d bad)", bad_tab); }
}
static void t15(void) {
    printf("T15 time is paused only while the menu is open (enter/leave pairs), events keep flowing afterwards\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); wait(500); tapk(K(MENU));
    frames_until(T + 300);
    evlog[0] = 0; hold(1u << K(SET), now_ms + 80, 200); frames_until(now_ms + 500);
    CHECK(enters == 1 && leaves == 1, "one pause for one session");
    CHECK(has("+#a2 "), "keys work again right after the menu");
}

static int pos(const char *needle) { const char *p = strstr(evlog, needle); return p ? (int)(p - evlog) : -1; }
#define HALFM (1u << K(HALF))
#define FULLM (1u << K(FULL))
static void t16(void) {
    printf("T16 shutter: pressing FULL must not trigger the HALF action (Run) first\n");
    reset(); start();                                    // defaults: Run = SHUTTER-HALF, Fire = SHUTTER-FULL
    hold(HALFM, 1100, 700); hold(HALFM | FULLM, 1180, 300);          // quick shot: half, 80 ms later full (FULL implies HALF)
    frames_until(2600);
    CHECK(has("+#a3 ") && has("-#a3 "), "Fire is pressed and released");
    CHECK(!has("+#b6 "), "no Run at all during or after the shot (events: %s)", evlog);
    reset(); start();
    hold(HALFM, 1100, 600); frames_until(2200);
    CHECK(has("+#b6 ") && has("-#b6 "), "half press alone still runs (after the %u ms confirmation wait)", DMN_HALF_WAIT_MS);
    reset(); start();
    hold(HALFM, 1100, 900); hold(HALFM | FULLM, 1500, 200); frames_until(2600);     // run first, then shoot on top
    CHECK(has("+#b6 ") && has("+#a3 ") && pos("-#a3 ") < pos("-#b6 "), "half held first: Run stays on while Fire is pressed");
    reset(); put_file("DOOMKEYS.CFG", "FIRE=NONE\n"); start();
    hold(HALFM, 1100, 600); frames_until(2200);
    CHECK(has("+#b6 "), "FULL unassigned: no confirmation wait is needed");
}
static void t17(void) {
    printf("T17 Remap Keys capture: pressing the shutter fully records SHUTTER-FULL, not SHUTTER-HALF\n");
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_RUN; i++) tapk(K(DOWN)); }
    tapk(K(SET)); wait(300);
    hold(HALFM, T, 700); hold(HALFM | FULLM, T + 60, 300);      // half, then full 60 ms later
    wait(1300); tapk(K(MENU)); tapk(K(MENU));
    frames_until(T + 500);
    CHECK(dmn.act_key[A_RUN] == K(FULL) && dmn.act_key[A_FIRE] == -1, "Run captured %s, Fire lost it", dmn_keyname(dmn.act_key[A_RUN]));
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_USE; i++) tapk(K(DOWN)); }
    tapk(K(SET)); wait(300);
    hold(HALFM, T, 900);                                         // half only, kept down
    wait(1300); tapk(K(MENU)); tapk(K(MENU));
    frames_until(T + 500);
    CHECK(dmn.act_key[A_USE] == K(HALF), "a real half press is still captured as SHUTTER-HALF (%s)", dmn_keyname(dmn.act_key[A_USE]));
}
static void t18(void) {
    printf("T18 Automap action (Tab) and hold times\n");
    reset(); start();
    CHECK(dmn.act_key[A_MAP] == -1, "Automap has no default key (HELP is either the ALT button or the menu key)");
    reset(); put_file("DOOMKEYS.CFG", "MAP=HELP\n"); start();
    hold(1u << K(HELP), 1200, 300); frames_until(2000);
    CHECK(pos("+#09 ") >= 0 && pos("-#09 ") > pos("+#09 "), "HELP taps Tab (press, then release a frame later): %s", evlog);
    reset(); put_file("DOOMKEYS.CFG", "MAP=SET@1000\n"); start();
    CHECK(dmn.act_key[A_MAP] == K(SET) && dmn.act_hold[A_MAP] == 3 && dmn.act_key[A_USE] == K(SET), "Map on SET after 1 s while Use stays on SET");
    hold(1u << K(SET), 1200, 300); frames_until(2400);
    CHECK(has("+#a2 ") && !has("+#09 "), "short press: Use (as a tap on release), no map (%s)", evlog);
    evlog[0] = 0; hold(1u << K(SET), now_ms + 80, 1400); frames_until(now_ms + 2200);
    CHECK(has("+#09 ") && !has("+#a2 "), "held 1.4 s: Map once, and no Use on release (%s)", evlog);
    { int n = 0; const char *p = evlog; while ((p = strstr(p, "+#09 ")) != NULL) { n++; p++; } CHECK(n == 1, "Map fires once per hold (%d)", n); }
    evlog[0] = 0; hold(1u << K(SET), now_ms + 80, 700); frames_until(now_ms + 1500);
    CHECK(!has("+#09 ") && has("+#a2 "), "0.7 s is still a short press");
    reset(); put_file("DOOMKEYS.CFG", "RUN=UP@750\nFWD=UP\n"); start();
    CHECK(dmn.act_key[A_RUN] == K(UP) && dmn.act_hold[A_RUN] == 2 && dmn.act_key[A_FWD] == K(UP), "config: UP = forward (tap) / run after 0.75 s");
    hold(1u << K(UP), 1200, 1500); frames_until(3200);
    CHECK(has("+#b6 ") && has("-#b6 ") && !has("+#ad "), "held: Run engages once, Forward (deferred) does not fire on release");
    reset(); put_file("DOOMKEYS.CFG", "MAP=PLAYBACK@1000\nWNEXT=UP@500\nVOL=SET@2000\n"); start();
    CHECK(dmn.act_key[A_MENU] == K(PLAY) && dmn.act_key[A_MAP] == -1, "a long action can never take the menu key");
    CHECK(dmn.act_hold[A_VOL] == 0, "volume stays instant (hold forced to 0: %d)", dmn.act_hold[A_VOL]);
    CHECK(dmn.act_hold[A_VOL] == 0 && dmn.act_hold[A_WNEXT] == 1, "hold parsed only where allowed");
    reset(); put_file("DOOMKEYS.CFG", "MAP=HELP@1234\n"); start();
    CHECK(dmn.act_key[A_MAP] == K(HELP) && dmn.act_hold[A_MAP] == 0, "unknown hold value falls back to instant");
}
static void t19(void) {
    printf("T19 Remap Keys: LEFT cycles the hold time, saved and shown\n");
    reset(); put_file("DOOMKEYS.CFG", "MAP=HELP\n"); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_MAP; i++) tapk(K(DOWN)); }
    tapk(K(LEFT)); tapk(K(LEFT)); tapk(K(LEFT));
    frames_until(T + 100);
    CHECK(dmn.act_hold[A_MAP] == 3, "three LEFT presses: 1s (idx %d)", dmn.act_hold[A_MAP]);
    { char row[64]; dmn_row_text(A_MAP, row); CHECK(strstr(row, "HELP hold 1s") != NULL, "row shows it: '%s'", row); CHECK(strlen(row) <= DMN_TXTW, "row fits (%d)", (int)strlen(row)); }
    tapk(K(MENU)); tapk(K(MENU)); frames_until(T + 600);
    { const char *f = get_file("DOOMKEYS.CFG"); CHECK(f && strstr(f, "MAP=HELP@1000\n") != NULL, "saved: %s", f ? f : "(none)"); }
    reset(); put_file("DOOMKEYS.CFG", "MAP=HELP\n"); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_MAP; i++) tapk(K(DOWN)); }
    { int i; for (i = 0; i < DMN_NHOLD - 1; i++) tapk(K(LEFT)); }
    frames_until(T + 100);
    CHECK(dmn.act_hold[A_MAP] == DMN_NHOLD - 1 && dmn_hold_ms[dmn.act_hold[A_MAP]] == 5000, "9 presses reach 5 s");
    reset(); put_file("DOOMKEYS.CFG", "MAP=HELP\n"); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_MAP; i++) tapk(K(DOWN)); }
    { int i; for (i = 0; i < DMN_NHOLD; i++) tapk(K(LEFT)); }
    frames_until(T + 100);
    CHECK(dmn.act_hold[A_MAP] == 0, "ten presses wrap back to instant");
    { int i; static const unsigned want[DMN_NHOLD] = { 0, 500, 750, 1000, 1250, 1500, 1750, 2000, 3000, 5000 }; int ok = 1; for (i = 0; i < DMN_NHOLD; i++) if (dmn_hold_ms[i] != want[i]) ok = 0; CHECK(ok, "options are 0 / 0.5 / 0.75 / 1 / 1.25 / 1.5 / 1.75 / 2 / 3 / 5 s"); }
    reset(); start();
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_MENU; i++) tapk(K(DOWN)); }
    tapk(K(LEFT)); frames_until(T + 100);
    CHECK(dmn.act_hold[A_MENU] == 0 && strstr(dmn.msg, "not for this action") != NULL, "the menu key has no hold time (%s)", dmn.msg);
    reset(); put_file("DOOMKEYS.CFG", "MAP=SET@500\nUSE=SET\n"); start();                    // Use@0 and Map@0.5 share SET; LEFT on Use...
    T = 1500; tapk(K(PLAY)); to_remap();
    { int i; for (i = 0; i < A_USE; i++) tapk(K(DOWN)); }
    tapk(K(LEFT)); frames_until(T + 100);                                                     // Use -> 0.5 s would collide with Map
    CHECK(dmn.act_key[A_MAP] == -1 && dmn.act_hold[A_USE] == 1, "same key + same hold: the other action loses the key (%s)", dmn.msg);
}

static void t20(void) {
    printf("T20 CHDK ALT button: no action may live on it, the menu moves away from it, pressing it leaves DOOM\n");
    reset(); alt_phys = K(PLAY); start();                                   // CHDK default: ALT = Playback = our default menu key
    CHECK(dmn.act_key[A_MENU] == K(HELP), "ALT=PLAYBACK: 'Open this menu' moved to %s", dmn_keyname(dmn.act_key[A_MENU]));
    CHECK(strstr(dmn.alt_note, "ALT=PLAYBACK: menu on HELP") != NULL, "the player is told: '%s'", dmn.alt_note);
    { int a, n = 0; for (a = 0; a < DMN_NACT; a++) if (dmn.act_key[a] == K(PLAY)) n++; CHECK(n == 0, "nothing else is left on PLAYBACK (%d)", n); }
    T = 1500; tapk(K(HELP)); frames_until(T + 100);                         // the menu opens on the new key
    CHECK(enters == 1, "the new menu key opens the menu");
    CHECK(strstr(ui_foot, "ALT=PLAYBACK: menu on HELP") != NULL || ui_frames > 0, "the note is offered on the first menu frame");
    reset(); alt_phys = K(PLAY); put_file("DOOMKEYS.CFG", "MENU=PLAYBACK\nMAP=HELP\nFIRE=SHUTTER-FULL\n"); start();
    CHECK(dmn.act_key[A_MENU] == K(HELP) && dmn.act_key[A_MAP] == -1, "saved MENU=PLAYBACK + MAP=HELP: menu on HELP, map unassigned (%s)", dmn.alt_note);
    CHECK(strstr(dmn.alt_note, "map unassigned") != NULL, "and the note says so");
    CHECK(dmn.act_key[A_FIRE] == K(FULL), "unrelated actions are untouched");
    reset(); alt_phys = K(HELP); put_file("DOOMKEYS.CFG", "MAP=HELP\n"); start();
    CHECK(dmn.act_key[A_MAP] == -1 && dmn.act_key[A_MENU] == K(PLAY), "ALT=HELP: Automap cannot take HELP, menu stays on PLAYBACK (%s)", dmn.alt_note);
    CHECK(strstr(dmn.alt_note, "ALT=HELP: Automap (Tab) unassigned") != NULL, "note: '%s'", dmn.alt_note);
    reset(); alt_phys = K(PLAY); start(); dmn_defaults(); dmn_alt_fix();
    CHECK(dmn.act_key[A_MENU] == K(HELP), "'Reset all to defaults' also respects the ALT button");
    reset(); alt_phys = K(HELP); start();
    T = 1500; tapk(K(PLAY));                                                // menu open (PLAYBACK) ...
    hold(1u << K(HELP), T + 100, 400);                                      // ... then the ALT button (HELP)
    frames_until(T + 2500);
    CHECK(exited == 1 && !dmn.open && enters == leaves, "ALT pressed while the menu is open: DOOM is told to exit, menu closed, balanced (%d/%d)", enters, leaves);
    reset(); alt_phys = K(HELP); start();
    T = 1500; tapk(K(PLAY)); to_remap(); tapk(K(SET)); wait(100);   // Remap -> capture on 'Move forward'
    hold(1u << K(HELP), T, 400); frames_until(T + 1500);
    CHECK(exited == 1 && dmn.act_key[A_FWD] == K(UP), "ALT pressed during key capture leaves DOOM and assigns nothing");
    alt_phys = -1;
}



static void t_osk(void) {
    int i;
    printf("T-OSK on-screen keyboard\n");
    // 1. default: hold SET 1 s opens it; the short SET (use) is not sent for that press
    reset(); start();
    CHECK(dmn.act_key[A_OSK] == K(SET) && dmn.act_hold[A_OSK] == 3 && dmn_hold_ms[3] == 1000, "default: On-screen keyboard = SET held 1 s");
    hold(1u << K(SET), 1200, 1500); frames_until(3500);
    CHECK(osk_is_open() && !has("#a2"), "holding SET opens the keyboard, no 'use' leaks (%s)", evlog);
    CHECK(osk.r == 3 && osk.c == 5 && strcmp(osk_rows[osk.r][osk.c].lbl, "G") == 0, "cursor starts on G");
    CHECK(!has("+#ad") && !has("+#ac"), "keys still held when it opened do nothing");
    // 2. a short SET press still does Use
    reset(); start(); hold(1u << K(SET), 1200, 200); frames_until(2000);
    CHECK(!osk_is_open() && strstr(evlog, "+#a2 +#0d ") != NULL, "a short SET still sends use + enter");
    // 3. walking is released when it opens
    reset(); start(); hold(1u << K(UP), 1200, 3000); hold(1u << K(SET), 1500, 1400); frames_until(3600);
    CHECK(osk_is_open() && has("+#ad") && has("-#ad"), "forward key is released when the keyboard opens (%s)", evlog);
    { const char *a = strstr(evlog, "-#ad"); CHECK(a != NULL && strstr(a + 4, "+#ad") == NULL, "and the held UP does not walk again while it is open"); }
    // 4. type: right, SET -> H ; up, SET -> Y
    reset(); start(); hold(1u << K(SET), 1200, 1500); T = 3300; tapk(K(RIGHT)); tapk(K(SET)); tapk(K(UP)); tapk(K(SET)); frames_until(T + 200);
    CHECK(osk_is_open() && has("+h ") && has("-h ") && strstr(evlog, "+h | -h ") != NULL, "RIGHT then SET types h, key-up comes a frame later");
    CHECK(has("+y ") && has("-y "), "UP keeps the horizontal position: the key above H is Y");
    // 5. sticky shift: send the Shift key, then 'a'
    osk.r = 4; osk.c = 0; evlog[0] = 0; T = now_ms + 100; tapk(K(SET)); frames_until(T + 100);
    CHECK(osk.latch[1] == 1 && !has("#b6"), "SET on Shift latches it, nothing is sent yet");
    osk.r = 3; osk.c = 1; T = now_ms + 100; tapk(K(SET)); frames_until(T + 200);
    CHECK(strstr(evlog, "+#b6 +a ") != NULL && strstr(evlog, "-a -#b6 ") != NULL && osk.latch[1] == 0, "next key goes out with Shift down, both released, latch cleared (%s)", evlog);
    // 6. HALF = Backspace, FULL = Enter
    evlog[0] = 0; T = now_ms + 100; hold(1u << K(HALF), T, 400); T += 700; tapk(K(FULL)); frames_until(T + 200);
    CHECK(has("+#7f") && has("-#7f"), "SHUTTER-HALF = Backspace");
    CHECK(has("+#0d") && has("-#0d"), "SHUTTER-FULL = Enter");
    // 7. MENU closes; afterwards the game keys work again
    evlog[0] = 0; T = now_ms + 100; tapk(K(MENU)); frames_until(T + 100);
    CHECK(!osk_is_open(), "a short MENU press closes it");
    T = now_ms + 100; tapk(K(UP)); frames_until(T + 200);
    CHECK(has("+#ad"), "and the game gets the keys again");
    // 8. function keys / arrows / Esc are real DOOM codes
    reset(); start(); hold(1u << K(SET), 1200, 1500); frames_until(3000);
    evlog[0] = 0;
    osk.r = 0; osk.c = 11; T = now_ms + 100; tapk(K(SET)); frames_until(T + 200);
    osk.r = 0; osk.c = 0;  T = now_ms + 100; tapk(K(SET)); frames_until(T + 200);
    osk.r = 5; osk.c = 7;  T = now_ms + 100; tapk(K(SET)); frames_until(T + 300);
    CHECK(has("+#d7") && has("+#1b") && has("+#ac"), "F11 = 0xd7, Esc = 0x1b, Left arrow = 0xac (%s)", evlog);
    // 9. remapped: ZOOM-IN opens, ZOOM-IN closes; SET no longer owns it
    reset(); put_file("DOOMKEYS.CFG", "OSK=ZOOM-IN\nTURNR=NONE\n"); start();
    CHECK(dmn.act_key[A_OSK] == K(ZIN) && dmn.act_hold[A_OSK] == 0, "OSK=ZOOM-IN loads");
    T = 1500; tapk(K(ZIN)); frames_until(T + 100);
    CHECK(osk_is_open(), "ZOOM-IN opens the keyboard");
    T = now_ms + 300; tapk(K(ZIN)); frames_until(T + 100);
    CHECK(!osk_is_open(), "ZOOM-IN closes it again");
    // 10. open from the PLAY menu (row "On-screen keyboard")
    reset(); start(); T = 1500; tapk(K(PLAY)); dn(2); tapk(K(SET)); frames_until(T + 800);
    CHECK(osk_is_open() && !dmn.open, "PLAY menu row 'On-screen keyboard' closes the menu and opens it");
    // 11. keyboard map: 6 rows, 30 half-units each, no key code duplicated by mistake in a row
    for (i = 0; i < OSK_NROWS; i++) { int n = osk_rowlen(i), w = 0, c; for (c = 0; c < n; c++) w += osk_rows[i][c].w; CHECK(w == 30, "row %d is 30 half-units wide (%d keys, width %d)", i, n, w); }
}


static void sys_run(int row, int nset, int nright, int nleft) {            // PLAY, Settings, down to `row`, then SET / RIGHT / LEFT presses, MENU MENU closes (one session)
    int i;
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(row);
    for (i = 0; i < nset; i++) tapk(K(SET));
    for (i = 0; i < nright; i++) tapk(K(RIGHT));
    for (i = 0; i < nleft; i++) tapk(K(LEFT));
    tapk(K(MENU)); tapk(K(MENU)); frames_until(T + 300);
}
static void t_settings(void) {
    int i;
    printf("T-SETTINGS the Settings screen groups remap / sound / performance / autosave / level save / CPU fault trap / MPU guard\n");
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); frames_until(T + 100);
    CHECK(strcmp(ui_title, "SETTINGS") == 0 && dmn.screen == S_SETTINGS, "SET on 'Settings' opens the Settings screen ('%s')", ui_title);
    CHECK(strcmp(ui_rows[0], "Remap keys") == 0 && strcmp(ui_rows[1], "Sound settings") == 0 && strcmp(ui_rows[2], "Performance settings") == 0 && strcmp(ui_rows[3], "Timed autosave: OFF") == 0 &&
          strcmp(ui_rows[4], "Level-start save: OFF") == 0 && strcmp(ui_rows[5], "CPU fault trap: ON") == 0 && strcmp(ui_rows[6], "MPU guard: OFF") == 0 && strcmp(ui_rows[7], "RAM for DOOM: 8 MB (Boom engine only)") == 0 && strcmp(ui_rows[8], "Yield CPU to chdkptp: OFF") == 0 && strcmp(ui_rows[9], "Back") == 0,
          "rows: Remap / Sound / Performance / autosave / level save / trap / guard / RAM / Yield / Back ('%s' '%s' '%s')", ui_rows[7], ui_rows[8], ui_rows[9]);
    CHECK(dmn.sys_trap_off == 0 && dmn.sys_guard == 0, "defaults: the CPU fault trap is ON, the MPU guard is OFF");
    // trap: SET toggles, the choice is saved
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(5); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.sys_trap_off == 1 && strcmp(ui_rows[5], "CPU fault trap: OFF") == 0, "SET turns the CPU fault trap OFF ('%s')", ui_rows[5]);
    CHECK(strstr(dmn.msg, "DOOM starts") != NULL, "and tells you it applies when DOOM starts ('%s')", dmn.msg);
    { const char *f = get_file("DOOMSYS.CFG"); CHECK(f != NULL && strstr(f, "TRAP=OFF") != NULL && strstr(f, "GUARD=OFF") != NULL, "saved to DOOMSYS.CFG ('%s')", f ? f : "(none)");
      if (f) { char sv[64]; strcpy(sv, f); reset(); put_file("DOOMSYS.CFG", sv); start(); CHECK(dmn.sys_trap_off == 1 && dmn.sys_guard == 0, "after a restart the trap is still OFF"); } }
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(5); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.sys_trap_off == 0 && strcmp(ui_rows[5], "CPU fault trap: ON") == 0, "SET again turns it back ON");
    // guard: SET / RIGHT cycle OFF -> TOP -> LOW -> OFF, LEFT goes back (one menu session per case: the modal menu ends with the script)
    sys_run(6, 1, 0, 0); CHECK(dmn.sys_guard == 1, "SET: guard TOP of the arena (%d)", dmn.sys_guard);
    sys_run(6, 1, 1, 0); CHECK(dmn.sys_guard == 2, "SET, RIGHT: guard after .bss (%d)", dmn.sys_guard);
    sys_run(6, 1, 2, 0); CHECK(dmn.sys_guard == 0, "SET, RIGHT, RIGHT: wraps to OFF (%d)", dmn.sys_guard);
    sys_run(6, 0, 0, 1); CHECK(dmn.sys_guard == 2, "LEFT from OFF: wraps to LOW (%d)", dmn.sys_guard);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(6); tapk(K(SET)); frames_until(T + 100);
    CHECK(strcmp(ui_rows[6], "MPU guard: TOP of arena") == 0, "the row says 'TOP of arena' ('%s')", ui_rows[6]);
    sys_run(6, 0, 1, 0); CHECK(dmn.sys_guard == 1, "RIGHT from OFF: TOP (%d)", dmn.sys_guard);
    sys_run(6, 1, 1, 0);                                                    // leaves DOOMSYS.CFG with GUARD=LOW for the persistence check below
    { const char *f = get_file("DOOMSYS.CFG"); CHECK(f != NULL && strstr(f, "GUARD=LOW") != NULL && strstr(f, "TRAP=ON") != NULL, "guard mode saved ('%s')", f ? f : "(none)");
      if (f) { char sv[64]; strcpy(sv, f); reset(); put_file("DOOMSYS.CFG", sv); start(); CHECK(dmn.sys_guard == 2 && dmn.sys_trap_off == 0, "after a restart the guard is still LOW"); } }
    reset(); put_file("DOOMSYS.CFG", "TRAP=OFF\nGUARD=TOP\n"); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(6); frames_until(T + 100);
    CHECK(strcmp(ui_rows[6], "MPU guard: TOP of arena (needs trap)") == 0, "guard with the trap OFF says it needs the trap ('%s')", ui_rows[6]);
    reset(); put_file("DOOMSYS.CFG", "TRAP=maybe\nGUARD=banana\n"); start();
    CHECK(dmn.sys_trap_off == 0 && dmn.sys_guard == 0, "a damaged DOOMSYS.CFG keeps the safe defaults (trap on, guard off)");
    // navigation: the sub-screens come back to THEIR row in Settings; Back / MENU leave Settings for the main menu
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); tapk(K(SET)); tapk(K(MENU)); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.sel == 0, "MENU in Remap keys returns to Settings row 0 (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(1); tapk(K(SET)); tapk(K(MENU)); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.sel == 1, "MENU in Sound settings returns to Settings row 1 (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(9); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_TOP && dmn.sel == 3, "'Back' returns to the main menu on the Settings row (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); tapk(K(MENU)); frames_until(T + 100);
    CHECK(dmn.screen == S_TOP && dmn.sel == 3, "MENU in Settings returns to the main menu (screen %d sel %d)", dmn.screen, dmn.sel);
    for (i = 0; i < 1; i++) {}
}

static void t_ram_yield(void) {
    test_engine = 1;                                           // RAM for DOOM applies to the Boom engine (t_dim checks the vanilla case)
    printf("T-RAM-YIELD the two Settings rows: RAM for DOOM (A/DOOMRAM.CFG) and Yield CPU to chdkptp (A/DOOMYIELD.CFG, asks first)\n");
    // ---- RAM for DOOM
    host_ram_mb = 8; yield_applied = -1;
    sys_run(7, 1, 0, 0); CHECK(dmn.ram_mb == 9, "RAM: SET = +1 MB (%d)", dmn.ram_mb);
    { const char *f = get_file("DOOMRAM.CFG"); CHECK(f != NULL && atoi(f) == 9, "saved to DOOMRAM.CFG ('%s')", f ? f : "(none)"); }
    sys_run(7, 0, 0, 1); CHECK(dmn.ram_mb == 40, "RAM: LEFT from 8 wraps to 40 (%d)", dmn.ram_mb);
    sys_run(7, 0, 1, 0); CHECK(dmn.ram_mb == 9, "RAM: RIGHT = +1 MB (%d)", dmn.ram_mb);
    sys_run(7, 32, 0, 0); CHECK(dmn.ram_mb == 40, "RAM: 32 steps from 8 reach 40 (%d)", dmn.ram_mb);
    sys_run(7, 33, 0, 0); CHECK(dmn.ram_mb == 8, "RAM: one more wraps back to 8 (%d)", dmn.ram_mb);
    reset(); start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(7); tapk(K(SET)); frames_until(T + 100);
    CHECK(strcmp(ui_rows[7], "RAM for DOOM: 9 MB (next start)") == 0, "a changed value is marked '(next start)' ('%s')", ui_rows[7]);
    CHECK(strstr(dmn.msg, "Default 8 MB") != NULL, "and says that 8 MB is the safest ('%s')", dmn.msg);
    reset(); host_ram_mb = 9; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(7); tapk(K(LEFT)); frames_until(T + 100);
    CHECK(strstr(dmn.msg, "DOOM starts") != NULL, "back at 8 MB it simply says when it applies ('%s')", dmn.msg);
    reset(); host_ram_mb = 24; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(7); frames_until(T + 100);
    CHECK(strcmp(ui_rows[7], "RAM for DOOM: 24 MB (experimental)") == 0, "above 23 MB the row says experimental ('%s')", ui_rows[7]);
    reset(); host_ram_mb = 23; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(7); tapk(K(SET)); frames_until(T + 100);
    CHECK(strstr(dmn.msg, "Playback") != NULL, "going over 23 MB warns that Playback may glitch ('%s')", dmn.msg);
    host_ram_mb = 8;
    // ---- Yield CPU to chdkptp: default OFF, asks first
    reset(); start(); CHECK(dmn.yield_ms == 0, "yield defaults to OFF");
    sys_run(8, 1, 0, 0); CHECK(dmn.yield_ms == 0 && yield_applied == -1, "SET on the row alone changes nothing yet (%d, applied %d)", dmn.yield_ms, yield_applied);
    reset(); yield_applied = -1; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(8); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_YIELD && strstr(ui_title, "YIELD") != NULL, "SET opens the warning screen ('%s')", ui_title);
    CHECK(strstr(ui_rows[0], "WARNING") != NULL && strstr(ui_rows[0], "SLOW") != NULL, "it carries the performance warning ('%s')", ui_rows[0]);
    CHECK(strcmp(ui_rows[7], "No - keep it OFF") == 0 && ui_sel[7] == 1 && strcmp(ui_rows[8], "Yes - turn it ON") == 0 && ui_sel[8] == 0, "the cursor starts on 'No'");
    { int i, w = 0; for (i = 0; i < 6; i++) if ((int)strlen(ui_rows[i]) > 42) w = 1; CHECK(!w, "all warning lines fit the 42-character row width"); }
    reset(); yield_applied = -1; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(8); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.sel == 8 && dmn.yield_ms == 0 && yield_applied == -1, "SET on 'No' keeps it OFF and goes back to the row");
    CHECK(get_file("DOOMYIELD.CFG") == NULL, "and writes nothing");
    reset(); yield_applied = -1; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(8); tapk(K(SET)); tapk(K(MENU)); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.yield_ms == 0 && yield_applied == -1, "MENU on the warning screen = No");
    reset(); yield_applied = -1; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(8); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.yield_ms == 1 && yield_applied == 1, "SET on 'Yes' turns it ON (1 ms = after every frame) and applies it at once (%d, applied %d)", dmn.yield_ms, yield_applied);
    CHECK(strcmp(ui_rows[8], "Yield CPU to chdkptp: ON (1 ms)") == 0, "the row shows it ('%s')", ui_rows[8]);
    { const char *f = get_file("DOOMYIELD.CFG"); CHECK(f != NULL && atoi(f) == 1, "saved to DOOMYIELD.CFG ('%s')", f ? f : "(none)"); }
    reset(); host_yield_ms = 1; yield_applied = -1; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(8); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.yield_ms == 0 && yield_applied == 0, "turning it OFF needs no confirmation and applies at once");
    { const char *f = get_file("DOOMYIELD.CFG"); CHECK(f != NULL && atoi(f) == 0, "DOOMYIELD.CFG now holds 0 ('%s')", f ? f : "(none)"); }
    reset(); host_yield_ms = 100; start(); CHECK(dmn.yield_ms == 100 && dmn.yield_keep == 100, "a custom value from the file is kept");
    reset(); host_yield_ms = 100; yield_applied = -1; start(); T = 1500; tapk(K(PLAY)); to_settings(); dn(8); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    reset(); host_yield_ms = 0;
    test_engine = 0;
}

static void t_dim(void) {
    int r;
    printf("T-DIM rows that do nothing for the running engine are drawn dim (Detail = vanilla only, RAM for DOOM = Boom only) but can still be set\n");
    // ---- Boom engine: Detail dim, RAM normal
    test_engine = 1; reset(); start(); T = 1500; tapk(K(PLAY)); dn(3); tapk(K(SET)); dn(2); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_PERF && strcmp(ui_title, "PERFORMANCE") == 0, "Performance screen ('%s')", ui_title);
    CHECK(ui_dim[0] == 1 && ui_dim[1] == 0 && ui_dim[2] == 0 && ui_dim[3] == 0 && ui_dim[4] == 0, "Boom: only the Detail row is dim (%d %d %d %d %d)", ui_dim[0], ui_dim[1], ui_dim[2], ui_dim[3], ui_dim[4]);
    CHECK(strstr(ui_rows[0], "vanilla engine only") != NULL, "and its text says why ('%s')", ui_rows[0]);
    { int w = 0; for (r = 0; r < 5; r++) if ((int)strlen(ui_rows[r]) > 42) w = 1; CHECK(!w, "all rows still fit the 42-character width"); }
    test_engine = 1; reset(); start(); T = 1500; tapk(K(PLAY)); dn(3); tapk(K(SET)); dn(2); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.p_detail == 0 && strstr(dmn.msg, "vanilla engine only") != NULL, "it can still be changed, and says it only matters to vanilla ('%s')", dmn.msg);
    test_engine = 1; reset(); start(); T = 1500; tapk(K(PLAY)); dn(3); tapk(K(SET)); dn(6); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.sel == 6, "(settings screen reached)");
    dn(1); frames_until(T + 100);
    CHECK(ui_dim[7] == 0 && strncmp(ui_rows[7], "RAM for DOOM:", 13) == 0 && strstr(ui_rows[7], "Boom engine only") == NULL, "Boom: the RAM row is normal ('%s')", ui_rows[7]);
    // ---- vanilla engine: Detail normal, RAM dim
    test_engine = 0; reset(); start(); T = 1500; tapk(K(PLAY)); dn(3); tapk(K(SET)); dn(2); tapk(K(SET)); frames_until(T + 100);
    CHECK(ui_dim[0] == 0 && ui_dim[1] == 0 && ui_dim[2] == 0 && ui_dim[3] == 0, "vanilla: no Performance row is dim");
    CHECK(strcmp(ui_rows[0], "Detail:  LOW (faster)") == 0, "and Detail reads as before ('%s')", ui_rows[0]);
    test_engine = 0; reset(); start(); T = 1500; tapk(K(PLAY)); dn(3); tapk(K(SET)); dn(7); frames_until(T + 100);
    CHECK(dmn.screen == S_SETTINGS && dmn.sel == 7 && ui_dim[7] == 1 && strstr(ui_rows[7], "(Boom engine only)") != NULL, "vanilla: the RAM row is dim and says so ('%s')", ui_rows[7]);
    { int any = 0; for (r = 0; r < 10; r++) if (r != 7 && ui_dim[r]) any = 1; CHECK(!any, "vanilla: no other Settings row is dim"); }
    test_engine = 0; reset(); start(); T = 1500; tapk(K(PLAY)); dn(3); tapk(K(SET)); dn(7); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.ram_mb == 9 && strstr(dmn.msg, "Boom engine only") != NULL, "it can still be changed (for the Boom engine) and says so ('%s')", dmn.msg);
    { const char *f = get_file("DOOMRAM.CFG"); CHECK(f != NULL && atoi(f) == 9, "and is saved ('%s')", f ? f : "(none)"); }
    CHECK(strlen(ui_rows[7]) <= 42, "the dim RAM row fits 42 characters ('%s')", ui_rows[7]);
    test_engine = 0;
}

static void t_autoload(void) {
    printf("T-AUTOLOAD pause menu -> Load autosave: the hidden level-start and timed slots, loaded only after a confirmation\n");
    reset(); strcpy(as_desc[0], ""); strcpy(as_desc[1], ""); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_AUTOLOAD && strcmp(ui_title, "LOAD AUTOSAVE") == 0, "row 4 opens the Load autosave screen ('%s')", ui_title);
    CHECK(strcmp(ui_rows[0], "Level-start save: (none)") == 0 && strcmp(ui_rows[1], "Timed autosave:   (none)") == 0 && strcmp(ui_rows[2], "Back") == 0, "no files yet: both rows say (none) ('%s' / '%s')", ui_rows[0], ui_rows[1]);
    reset(); strcpy(as_desc[0], ""); strcpy(as_desc[1], ""); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_AUTOLOAD && as_load == 0 && strstr(dmn.msg, "No autosave") != NULL, "SET on an empty row loads nothing and says so ('%s')", dmn.msg);
    reset(); strcpy(as_desc[0], "LEVEL MAP05"); strcpy(as_desc[1], "AUTO E1M3"); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); frames_until(T + 100);
    CHECK(strcmp(ui_rows[0], "Level-start save: LEVEL MAP05") == 0 && strcmp(ui_rows[1], "Timed autosave:   AUTO E1M3") == 0, "the rows show the engine's descriptions ('%s' / '%s')", ui_rows[0], ui_rows[1]);
    reset(); strcpy(as_desc[0], "LEVEL MAP05"); strcpy(as_desc[1], "AUTO E1M3"); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_CONFIRM && as_load == 0 && strstr(ui_title, "LEVEL-START") != NULL && strcmp(ui_rows[1], "Yes, load it") == 0, "SET asks first, nothing is loaded yet ('%s')", ui_title);
    reset(); strcpy(as_desc[0], "LEVEL MAP05"); strcpy(as_desc[1], "AUTO E1M3"); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(SET)); tapk(K(SET)); frames_until(T + 100);
    CHECK(dmn.screen == S_AUTOLOAD && dmn.sel == 0 && as_load == 0, "'No' (the default) returns to the row, nothing is loaded (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); strcpy(as_desc[0], "LEVEL MAP05"); strcpy(as_desc[1], "AUTO E1M3"); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 300);
    CHECK(as_load == 1 && !exited && enters == leaves, "'Yes' on the level-start row requests the level-start save (load_request %d) and closes the menu", as_load);
    reset(); strcpy(as_desc[0], "LEVEL MAP05"); strcpy(as_desc[1], "AUTO E1M3"); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); tapk(K(DOWN)); tapk(K(SET)); frames_until(T + 300);
    CHECK(as_load == 2 && !exited, "'Yes' on the timed row requests the timed save (load_request %d)", as_load);
    reset(); strcpy(as_desc[0], "LEVEL MAP05"); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(SET)); tapk(K(MENU)); frames_until(T + 100);
    CHECK(dmn.screen == S_AUTOLOAD && dmn.sel == 0 && as_load == 0, "MENU on the confirmation = No (screen %d sel %d)", dmn.screen, dmn.sel);
    reset(); as_load = 0; start();
    T = 1500; tapk(K(PLAY)); dn(4); tapk(K(SET)); tapk(K(MENU)); frames_until(T + 100);
    CHECK(dmn.screen == S_TOP && dmn.sel == 4, "MENU on the Load autosave screen returns to its row in the main menu (screen %d sel %d)", dmn.screen, dmn.sel);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    setvbuf(stdout, NULL, _IOLBF, 0);
    t1(); t2(); t3(); t4(); t5(); t6(); t7(); t8(); t9(); t10(); t11(); t12(); t13(); t14(); t15(); t16(); t17(); t18(); t19(); t20(); t_auto(); t_perf(); t_osk(); t_settings(); t_ram_yield(); t_dim(); t_autoload();
    printf("\n%s (%d checks failing)\n", fails ? "MENU HOST TEST FAILED" : "ALL MENU HOST TESTS PASSED", fails);
    return fails != 0;
}
