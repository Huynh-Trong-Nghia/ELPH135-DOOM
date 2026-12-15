// doomgeneric platform layer for the CHDK DOOM blob (approach B).
// All camera access goes through the callback table the launcher passes to doom_main.
#include "doomgeneric.h"
#include "doomstat.h"        // gamestate/gamemap/demoplayback/menuactive with their REAL types (gamestate_t is an enum: -fshort-enums on ARM EABI)
#include "doom_chdk_abi.h"
#include <stdint.h>
#include <setjmp.h>

doom_cb_t *g_cb = 0;   // set by doom_main; used here and by chdk_syscalls.c

// sound effects (doom_audio.c): mixer + the hooks that keep the camera's DMA buffers fed
extern void DA_Pump(void);        // refill DMA buffers / watch the stream - call OFTEN
extern void DA_Frame(void);       // once per displayed frame (volume-change blip)
extern void DA_Shutdown(void);    // stop the stream and give the audio hardware back

// direct on-screen debug marker (bypasses printf) - used to localize early crashes
void DBG(const char *s) { if (g_cb && g_cb->log) g_cb->log(s); }

// DOOM's live palette lives in i_video.c (global in CMAP256 builds): 256 entries, current
// gamma applied. We mirror the bitfield layout to read r/g/b and push it to the launcher
// whenever DOOM changes it (startup, damage/pickup tints). Launcher turns it into a
// DOOM-index -> nearest-solid-Canon-index LUT.
struct dcolor { unsigned b:8, g:8, r:8, a:8; };
extern struct dcolor colors[256];
extern int palette_changed;            // DOOM 'boolean' (int-sized)
static unsigned char s_pal[256 * 3];

uint32_t DG_GetTicksMs(void)           { return g_cb->get_ticks_ms(); }
static void sp_sample(void);
void     DG_SleepMs(uint32_t ms)       { sp_sample(); DA_Pump(); g_cb->sleep_ms(ms); DA_Pump(); }
void     DG_SetWindowTitle(const char *t) { (void)t; }
void     DG_Init(void)                 { }
void     DG_DrawFrame(void) {
    sp_sample();
    if (palette_changed) {
        int i;
        for (i = 0; i < 256; i++) {
            s_pal[i * 3 + 0] = colors[i].r;
            s_pal[i * 3 + 1] = colors[i].g;
            s_pal[i * 3 + 2] = colors[i].b;
        }
        if (g_cb->set_palette) g_cb->set_palette(s_pal);
        palette_changed = 0;
    }
    g_cb->draw_frame((const unsigned char *)DG_ScreenBuffer, DOOMGENERIC_RESX, DOOMGENERIC_RESY);
    DA_Pump();                      // drawing a frame is slow: top the DMA buffers up right after
    DA_Frame();
}
// --- save-name entry: a d-pad letter wheel (the camera has no keyboard) ----------------------
// DOOM won't save a game with an empty name, and its name field expects typed letters. While the
// engine is in save-name mode (saveStringEnter), remap the d-pad to drive a letter wheel:
//   UP/DOWN = cycle the current letter A..Z, RIGHT = lock it + start the next, LEFT = delete,
//   SET/DISP (ENTER) = save, MENU (ESC) = cancel.
// We feed DOOM synthetic key events (a letter, or BACKSPACE+letter to replace) via a tiny queue.
extern int messageToPrint, messageNeedsInput;   // m_menu.c: a y/n prompt (e.g. Quit Game) is on screen
extern int key_nextweapon, key_prevweapon;     // m_controls.c
extern int saveStringEnter;            // m_menu.c global: nonzero while naming a save
static unsigned char kq[4];            // queued synthetic DOOM keycodes
static int kqn = 0, kqi = 0;
static char wheel = 'A';
static int  editing = 0;               // are we tuning a letter at the cursor?
static void kpush(unsigned char k) { if (kqn < (int)sizeof(kq)) kq[kqn++] = k; }

int DG_GetKey(int *pressed, unsigned char *key) {
    if (kqi < kqn) { *pressed = 1; *key = kq[kqi++]; if (kqi >= kqn) kqn = kqi = 0; return 1; }
    int p; unsigned char k;
    if (!g_cb->get_key(&p, &k)) return 0;
    if (saveStringEnter && p && (k == 0xad || k == 0xaf || k == 0xa1 || k == 0xa0)) {
        if (k == 0xaf) {                                   // DOWN: letter forward (A,B,C,D...)
            if (!editing) { wheel = 'A'; editing = 1; } else { wheel = (wheel == 'Z') ? 'A' : wheel + 1; kpush(0x7f); }
            kpush((unsigned char)wheel);
        } else if (k == 0xad) {                            // UP: letter back (Z,Y,X...)
            if (!editing) { wheel = 'Z'; editing = 1; } else { wheel = (wheel == 'A') ? 'Z' : wheel - 1; kpush(0x7f); }
            kpush((unsigned char)wheel);
        } else if (k == 0xa1) {                            // RIGHT: lock + start next letter
            wheel = 'A'; editing = 1; kpush((unsigned char)wheel);
        } else {                                           // LEFT (0xa0): delete last
            kpush(0x7f); editing = 0;
        }
        if (kqi < kqn) { *pressed = 1; *key = kq[kqi++]; if (kqi >= kqn) kqn = kqi = 0; return 1; }
        return 0;
    }
    if (saveStringEnter && p && (k == 13 || k == 27)) editing = 0;   // confirm/cancel ends editing
    if (messageToPrint && messageNeedsInput && (k == 13 || k == 0xa2)) k = 'y';   // SET/ENTER confirms prompts
    *pressed = p; *key = k; return 1;
}

// Blob entry. Linker places this first (.text.entry) so it sits at the blob's load address.
__attribute__((section(".text.entry"), used))
extern char __bss_start[], __bss_end[];

// ---------------------------------------------------------------------------------------------
// EXIT HOOK (fixes the DryOS panic after "Quit Game" and after any I_Error, e.g. a wrong/corrupt WAD).
// DOOM ends with exit() both on I_Error and on D_Endoom (Quit Game -> I_Quit -> atexit list -> D_Endoom
// -> exit(0)). newlib's exit() lands in _exit(), which used to be "for(;;){}": the blob spun forever
// inside the camera's GUI task, the audio hardware was never released (the audio atexit handler runs
// AFTER D_Endoom) and the camera panicked. Now _exit() calls doom_exit_hook(), which longjmp()s back
// into doom_main() so the launcher can tear everything down cleanly and show the last DOOM message.
// ---------------------------------------------------------------------------------------------
static jmp_buf          s_exit_jb;
static volatile int     s_exit_armed = 0;
static volatile int     s_exit_code  = 0;
static volatile int     s_fault      = 0;                                 // 1 = the CPU raised an abort/undef inside the game (see doom_trap.c)
extern volatile unsigned trap_armed, trap_type, trap_pc, trap_spsr, trap_sp;
extern void trap_describe(char *m, int cap);
extern int  trap_install(unsigned sp_now);
extern void trap_remove(void);
extern void mpu_guard_plan(doom_cb_t *cb, int mode);                // doom_trap.c: optional MPU guard page (Settings -> MPU guard page: TOP of the arena / LOW = after .bss)
extern int  mpu_guard_enable(void);
extern void mpu_guard_selftest(void);
extern void trap_selftest(void);                                    // doom_trap.c: executes an undefined instruction (A/DOOMTRAP.TEST)
extern const char *mpu_guard_info(void);
static int guard_file(doom_cb_t *cb, const char *path) { int fd = cb->f_open(path, 0); if (fd < 0) return 0; cb->f_close(fd); return 1; }
void doom_fault_longjmp(void) { s_exit_code = -3; s_fault = 1; longjmp(s_exit_jb, 1); }     // called by doom_trap.c in SVC mode on the task stack
void doom_exit_hook(int code) {
    if (s_exit_armed) { s_exit_code = code; longjmp(s_exit_jb, 1); }      // stays armed: a second exit() while unwinding must not spin; disarmed below
    for (;;) {}                    // not armed: there is nothing to return to (before/after doom_main)
}

// DOOM's "Quit Game" menu calls I_Quit(), which runs registered atexit handlers then returns
// (doomgeneric stubs out the real exit()). We register one that flags our loop to break, so the
// in-game Quit Game lands in the same clean teardown as the PRINT button.
static int wants_quit = 0;
static void on_doom_quit(void) { wants_quit = 1; }
static void on_doom_exit_audio(void) { DA_Shutdown(); }   // also runs on I_Error
extern void I_AtExit(void (*func)(void), int run_on_error);
extern int show_endoom;                                    // d_main.c: ENDOOM text screen at exit (ends in exit(0))
extern int detailLevel, screenblocks;                       // m_menu.c: the engine's own graphic detail / view size
extern void R_SetViewSize(int blocks, int detail);          // r_main.c: applied at the next frame
extern int screenvisible;                                  // i_video.c: doomgeneric_Tick() skips D_Display() while this is 0 (used for frame skipping)

// ---------------------------------------------------------------------------------------------
// BREADCRUMB: A/DOOMLAST.TXT always holds the LAST game event (level start, demo start, menu, music change...). It is rewritten (one tiny
// write, only when the event changes - never per frame) so that after a hard crash / DryOS panic the file says what the game was doing.
// The RAM logs (screen, DOOMAUD.TXT) are lost in a panic; this one is already on the card.
// ---------------------------------------------------------------------------------------------
extern unsigned arena_used_kb(void) __attribute__((weak));       // chdk_syscalls.c (absent in the PC test harness)
extern unsigned arena_free_kb(void) __attribute__((weak));
static uintptr_t g_sp0 = 0, g_spmin = ~(uintptr_t)0;              // stack depth watch: deepest point seen at the sample sites (frame, sleep, audio)
static void sp_sample(void) { uintptr_t sp = (uintptr_t)__builtin_frame_address(0); if (sp < g_spmin) g_spmin = sp; }
static void crumb_num(char *d, int *q, unsigned v) { char t[12]; int n = 0; if (!v) t[n++] = '0'; while (v) { t[n++] = (char)('0' + v % 10); v /= 10; } while (n) d[(*q)++] = t[--n]; }
static void crumb_str(char *d, int *q, const char *t) { while (*t && *q < 180) d[(*q)++] = *t++; }
void DBG_Crumb(const char *what, unsigned a, unsigned b) {                          // also used by doom_audio.c (music changes)
    char l[200]; int q = 0, fd;
    if (!g_cb || !g_cb->f_open) return;
    crumb_str(l, &q, what); l[q++] = ' '; crumb_num(l, &q, a); l[q++] = ' '; crumb_num(l, &q, b);
    if (arena_used_kb) { crumb_str(l, &q, " arena_used="); crumb_num(l, &q, arena_used_kb()); crumb_str(l, &q, "K free="); crumb_num(l, &q, arena_free_kb()); crumb_str(l, &q, "K"); }
    if (g_sp0) { crumb_str(l, &q, " stack_max="); crumb_num(l, &q, (unsigned)(g_sp0 - g_spmin)); }
    crumb_str(l, &q, " t="); crumb_num(l, &q, g_cb->get_ticks_ms()); l[q++] = '\n';
    fd = g_cb->f_open("A/DOOMLAST.TXT", 1);                 // wr=1: the launcher opens it O_WRONLY|O_CREAT|O_TRUNC
    if (fd >= 0) { if (g_cb->f_write) g_cb->f_write(fd, l, q); g_cb->f_close(fd); }
}
static void crumb_watch(void) {                              // called once per frame: cheap compares, a card write only on a change
    static int ogs = -99, omap = -99, odemo = -99, omenu = -99;
    if (gamestate != ogs || gamemap != omap || demoplayback != odemo) {
        ogs = gamestate; omap = gamemap; odemo = demoplayback;
        DBG_Crumb(demoplayback ? "demo gamestate/map" : "game gamestate/map", (unsigned)gamestate, (unsigned)gamemap);
    } else if (menuactive != omenu) { omenu = menuactive; DBG_Crumb("menu", (unsigned)menuactive, 0); }
}

// ---------------------------------------------------------------------------------------------
// SAVING FOR THE PLAYER, two independent features (pause menu), both through DOOM's own G_SaveGame() (done at the next tic), both with the WAD-set tag in the file name:
//   TIMED AUTOSAVE  cb->autosave_min  (0 = off, else every N minutes of game time)  -> HIDDEN slot 7 (the Load/Save screens show 0..5), description "AUTO MAP05",  message "AUTOSAVED"
//   LEVEL-START SAVE cb->levelsave    (0/1)  1 second after every level starts      -> HIDDEN slot 6,                              description "LEVEL MAP05", message "LEVEL SAVED"
// So no manual slot is used up. The pause menu's "Load autosave" screen loads them (cb->load_request) and shows cb->autosave_desc[] (read back from the files here).
// Only when it is safe: in a level, real game (no demo, no netgame), not paused, DOOM's menu closed, player alive, no game action pending, and no other save in the last 10 tics.
// A level that is only RESUMED from a savegame (leveltime already large) does not count as a level start, so loading never overwrites the level-start save.
// ---------------------------------------------------------------------------------------------
extern boolean usergame;
extern gameaction_t gameaction;
extern void G_SaveGame(int slot, char *description);
// The vanilla Load / Save screens show slots 0..5. G_SaveGame() sends the slot to G_Ticker() inside a 3-bit field of the ticcmd (BTS_SAVEMASK), so only 0..7 survive:
// slots 8 / 9 wrapped to 0 / 1 and the autosaves landed on the player's first two manual slots (seen on the camera). 6 and 7 fit the field and are not shown by the menu.
#define SLOT_LEVEL 6
#define SLOT_TIMED 7
extern char *P_SaveGameFile(int slot);                                   // Chocolate Doom: the path of slot N (the WAD-set tag is added by sv_map in chdk_syscalls.c)
extern void G_LoadGame(char *name);
static void as_refresh(void) {                                           // description of slots 6 / 7 for the launcher's menu ("" = no save of this WAD set)
    int k;
    for (k = 0; k < 2; k++) {
        FILE *f; char *d = g_cb->autosave_desc[k];
        d[0] = 0;
        f = fopen(P_SaveGameFile(k == 0 ? SLOT_LEVEL : SLOT_TIMED), "rb");
        if (!f) continue;
        if (fread(d, 1, 24, f) != 24) d[0] = 0;
        fclose(f);
        d[23] = 0;
    }
}
static void save_desc(char *d, const char *pre) {
    int q = 0;
    while (*pre) d[q++] = *pre++;
    if (gamemode == commercial) { d[q++] = 'M'; d[q++] = 'A'; d[q++] = 'P'; d[q++] = (char)('0' + (gamemap / 10) % 10); d[q++] = (char)('0' + gamemap % 10); }
    else { d[q++] = 'E'; d[q++] = (char)('0' + gameepisode % 10); d[q++] = 'M'; d[q++] = (char)('0' + gamemap % 10); }
    d[q] = 0;
}
static void autosave_watch(void) {
    static int last_leveltime = 1 << 30, last_timed_tic = 0, last_any_tic = -1000, level_saved = 1, pending = 0;   // pending: 1 = "AUTOSAVED", 2 = "LEVEL SAVED"
    int mins = g_cb ? g_cb->autosave_min : 0, lvl = g_cb ? g_cb->levelsave : 0, safe;
    static int descs_ok = 0;
    player_t *pl = &players[consoleplayer];
    if (g_cb && !descs_ok) { descs_ok = 1; as_refresh(); }
    if (g_cb && g_cb->load_request) {                                    // pause menu -> Load autosave
        int k = g_cb->load_request; static char nm[128]; const char *src;
        g_cb->load_request = 0; as_refresh();
        if ((k == 1 || k == 2) && g_cb->autosave_desc[k - 1][0]) {
            src = P_SaveGameFile(k == 1 ? SLOT_LEVEL : SLOT_TIMED);
            { int i = 0; while (src[i] && i < (int)sizeof nm - 1) { nm[i] = src[i]; i++; } nm[i] = 0; }
            G_LoadGame(nm); last_leveltime = 1 << 30; return;
        }
        if (pl->mo) pl->message = "NO AUTOSAVE";
    }
    if (gamestate != GS_LEVEL || !usergame || demoplayback || netgame) { last_leveltime = 1 << 30; return; }
    if (leveltime < last_leveltime) level_saved = (leveltime > 70);          // a level start (or a retry) unless it is a resumed savegame
    last_leveltime = leveltime;
    if (pending && gametic - last_any_tic > 6) {                             // the save itself ran: replace "game saved."
        if (gameaction == ga_nothing) { pl->message = pending == 2 ? "LEVEL SAVED" : "AUTOSAVED"; pending = 0; if (g_cb) as_refresh(); }
        else if (gametic - last_any_tic > 70) pending = 0;
    }
    if (mins <= 0 && !lvl) return;
    safe = !menuactive && !paused && gameaction == ga_nothing && pl->mo && pl->playerstate == PST_LIVE && pl->health > 0 && gametic - last_any_tic > 10;
    if (!safe) return;
    if (lvl && !level_saved && leveltime >= 35) {
        char d[24]; save_desc(d, "LEVEL ");
        G_SaveGame(SLOT_LEVEL, d); level_saved = 1; last_any_tic = gametic; pending = 2;
    } else if (mins > 0 && gametic - last_timed_tic >= mins * 60 * 35) {
        char d[24]; save_desc(d, "AUTO ");
        G_SaveGame(SLOT_TIMED, d); last_timed_tic = gametic; last_any_tic = gametic; pending = 1;
    }
}

// FRAME SKIP. DOOM keeps its 35 Hz game clock only while one loop pass (tics + rendering + our drawing) takes under ~29 ms; behind that it can
// run at most a few tics ahead of the simulation, then the game itself slows down (it does not drop frames by itself). So when the previous
// pass took longer than FRAMESKIP_MS the next D_Display() is skipped (never two in a row): the tics are caught up, the picture refreshes at
// a lower rate, the game keeps its speed. (get_ticks_ms has 10 ms resolution on the camera.)
#ifndef FRAMESKIP_MS
#define FRAMESKIP_MS 55
#endif

// ---------------------------------------------------------------------------------------------
// WHAT TO LOAD. The launcher's front-end menu (gui_doom.c) normally resolves the IWAD / PWADs / DEH files itself with the very same code
// (doom_select.h) and passes the result in doom_cb_t (sel_iwad, sel_pwad[], sel_deh[]) - after checking them with doom_wadcheck.h, so an
// incompatible WAD/PWAD pair never reaches the engine. If it passes nothing (older launcher), the blob resolves the selection itself.
// DOOM decides the game type (Doom 1 / Ultimate / Doom 2 / Plutonia / TNT) from the IWAD's FILE NAME, so the real name is passed through.
// PWADs are loaded with "-merge" (src/w_merge.c: their sprites/flats are merged into the IWAD's, which Batman Doom, BTSX... need; PWADs without sprites/flats load exactly as with "-file")
// (before: DOOM's own "-file".) DEHACKED patches (Chocolate Doom's engine, see deh/README.md) are loaded with "-deh".
// ---------------------------------------------------------------------------------------------
static int wad_exists(const char *name) {
    int fd = g_cb->f_open(name, 0);
    if (fd < 0) return 0;
    g_cb->f_close(fd);
    return 1;
}
static int sel_read(const char *name, char *buf, int max) {
    int fd = g_cb->f_open(name, 0), r;
    if (fd < 0) return -1;
    r = g_cb->f_read(fd, buf, max);
    g_cb->f_close(fd);
    return r;
}
#define SEL_EXISTS(n)      wad_exists(n)
#define SEL_READ(n, b, m)  sel_read((n), (b), (m))
#define SEL_LOG(t)         g_cb->log(t)
#include "doom_select.h"

// Pre-flight look at a PWAD: DOOM here is a vanilla engine, so PWADs made for GZDoom/ZDoom cannot work, and the engine's own failure
// is cryptic ("Bad V_DrawPatch", "R_TextureNumForName ... not found", "Unknown type"). Read the directory (cheap) and remember a one-line
// warning that is shown at boot and again on the error screen. It only WARNS: a WAD with an optional DECORATE lump can still be fine.
static char s_warn[3][72];
static int  s_nwarn = 0;
static int  lump_is(const char *e, const char *n) { int k; for (k = 0; k < 8; k++) { char c = e[k]; if (!n[k]) return c == 0; if (c != n[k]) return 0; } return 1; }
static void pwad_preflight(const char *path) {
    unsigned char h[12]; int fd, n, off, i, flags = 0, samples = 0; unsigned char de[16 * 16];
    fd = g_cb->f_open(path, 0);
    if (fd < 0) return;
    if (g_cb->f_read(fd, h, 12) != 12 || (h[0] != 'P' && h[0] != 'I') || h[1] != 'W' || h[2] != 'A' || h[3] != 'D') { g_cb->f_close(fd); return; }
    n   = h[4] | (h[5] << 8) | (h[6] << 16) | (h[7] << 24);
    off = h[8] | (h[9] << 8) | (h[10] << 16) | (h[11] << 24);
    if (n <= 0 || n > 20000 || off < 12) { g_cb->f_close(fd); return; }
    for (i = 0; i < n; i += 16) {
        int cnt = n - i < 16 ? n - i : 16, k;
        if (g_cb->f_lseek(fd, off + i * 16, 0) < 0 || g_cb->f_read(fd, de, cnt * 16) != cnt * 16) break;
        for (k = 0; k < cnt; k++) {
            const char *e = (const char *)de + k * 16 + 8;
            if (lump_is(e, "TEXTMAP"))  flags |= 1;                                  // UDMF map
            if (lump_is(e, "BEHAVIOR") || lump_is(e, "SCRIPTS")) flags |= 2;         // ACS scripts / Hexen map
            if (lump_is(e, "DECORATE") || lump_is(e, "ZSCRIPT")) flags |= 4;         // ZDoom actor definitions
            if (lump_is(e, "ZNODES") || lump_is(e, "XNODES"))    flags |= 8;         // extended nodes
            if (lump_is(e, "MAPINFO") || lump_is(e, "ZMAPINFO")) flags |= 16;
        }
    }
    // PNG graphics (ZDoom): sample up to 24 evenly spread lumps; vanilla reads a PNG as a garbled patch
    for (i = 0; i < 24 && n > 24 && samples == 0; i++) {
        unsigned char ent[16], mg[4]; int ix = (int)(((long)i * (n - 1)) / 23), p, s;
        if (g_cb->f_lseek(fd, off + ix * 16, 0) < 0 || g_cb->f_read(fd, ent, 16) != 16) break;
        p = ent[0] | (ent[1] << 8) | (ent[2] << 16) | (ent[3] << 24); s = ent[4] | (ent[5] << 8) | (ent[6] << 16) | (ent[7] << 24);
        if (s > 8 && p > 12 && g_cb->f_lseek(fd, p, 0) >= 0 && g_cb->f_read(fd, mg, 4) == 4 && mg[0] == 0x89 && mg[1] == 'P' && mg[2] == 'N' && mg[3] == 'G') { flags |= 32; samples = 1; }
    }
    g_cb->f_close(fd);
    if (flags & (1 | 2 | 4 | 8 | 32)) {
        char w[72]; int q = 0; const char *b = path, *c;
        for (c = path; *c; c++) if (*c == '/') b = c + 1;
        { const char *t = "PWAD needs GZDoom? "; while (*t && q < 30) w[q++] = *t++; }
        { int z = 0; while (b[z] && z < 14) w[q++] = b[z++]; }
        { const char *f[] = { " UDMF", " ACS", " DECORATE", " ZNODES", " PNG" }; int bits[] = { 1, 2, 4, 8, 32 }, j;
          for (j = 0; j < 5; j++) if (flags & bits[j]) { const char *t = f[j]; while (*t && q < 70) w[q++] = *t++; } }
        w[q] = 0;
        if (s_nwarn < 3) { for (q = 0; w[q]; q++) s_warn[s_nwarn][q] = w[q]; s_warn[s_nwarn][q] = 0; s_nwarn++; }
        g_cb->log(w);
    }
}

// OUR OWN I_Error. The engine's one ends with fflush(stderr) (newlib: flush-all, stdio that the blob otherwise never uses for the console: fprintf/vfprintf are replaced
// by doom_printf.c), the atexit-style shutdown list and exit() -> newlib's cleanup. On the camera that path ended in an UNDEFINED INSTRUCTION fault right after the message
// was printed (seen with "R_FlatNumForName: ROCKF3D not found"). Here the message goes to the launcher's log through our own formatter and we go straight back to doom_main()
// through the exit hook (longjmp); doom_main then shuts the audio down and returns the error to the launcher. build-blob.sh renames the engine's I_Error (-DI_Error=...).
#include <stdarg.h>
extern int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
extern int printf(const char *fmt, ...);
extern void doom_exit_hook(int code);
void I_Error(char *error, ...) {
    char buf[300]; va_list ap; int n;
    va_start(ap, error); vsnprintf(buf, sizeof buf, error, ap); va_end(ap);
    n = 0; while (buf[n]) n++;
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == ' ')) buf[--n] = 0;       // one clean line
    printf("%s\n", buf);
    doom_exit_hook(-1);
    for (;;) {}                                                                      // not reached: the hook longjmp()s (only if nothing is armed)
}

// 12-bit tag of the WAD set (IWAD + PWADs + DEHs: names and sizes): a savegame made with another set is never offered (see chdk_syscalls.c sv_map)
static unsigned file_size_of(const char *path) {
    int fd = g_cb->f_open(path, 0); unsigned n = 0;
    if (fd < 0) return 0;
    { int e = g_cb->f_lseek(fd, 0, 2); if (e > 0) n = (unsigned)e; }
    g_cb->f_close(fd); return n;
}
static void tag_mix(unsigned *h, const char *s) { for (; *s; s++) *h = (*h ^ (unsigned char)((*s >= 'a' && *s <= 'z') ? *s - 32 : *s)) * 16777619u; }
static void tag_num(unsigned *h, unsigned v) { int i; for (i = 0; i < 4; i++) { *h = (*h ^ (v & 255u)) * 16777619u; v >>= 8; } }
static unsigned savetag(const sel_t *s) {
    unsigned h = 2166136261u; int i; const char *b, *q;
    b = s->iwad; for (q = s->iwad; *q; q++) if (*q == '/' || *q == '\\') b = q + 1;
    tag_mix(&h, b); tag_num(&h, file_size_of(s->iwad));
    for (i = 0; i < s->npwad; i++) { b = s->pwad[i]; for (q = s->pwad[i]; *q; q++) if (*q == '/' || *q == '\\') b = q + 1; tag_mix(&h, b); tag_num(&h, file_size_of(s->pwad[i])); }
    for (i = 0; i < s->ndeh; i++) { b = s->deh[i]; for (q = s->deh[i]; *q; q++) if (*q == '/' || *q == '\\') b = q + 1; tag_mix(&h, b); tag_num(&h, file_size_of(s->deh[i])); }
    h ^= h >> 12; h ^= h >> 24;
    return (h & 0xFFFu) ? (h & 0xFFFu) : 1u;
}

int doom_main(doom_cb_t *cb) {
    char *p; int guard_mode;                       // zero BSS first, before touching any global
    for (p = __bss_start; p < __bss_end; p++) *p = 0;
    g_cb = cb;
    g_sp0 = (uintptr_t)__builtin_frame_address(0); g_spmin = g_sp0;      // stack watch baseline
    if (cb->magic != DOOM_ABI_MAGIC) return -1;   // ABI sanity
    cb->log("DOOM BLOB ENTERED");
    DBG_Crumb("blob entered, loading the game", 0, 0);                  // first-boot proof: jump landed + callback works
    guard_mode = (cb->sys_guard_mode == 1 || cb->sys_guard_mode == 2) ? cb->sys_guard_mode : 0;   // pause menu -> Settings -> MPU guard page
    mpu_guard_plan(cb, guard_mode);                                     // BEFORE any allocation: carves the 4 KB guard page out of the arena (no-op when mode 0)
    { int v = 0; extern int sscanf(const char *, const char *, ...);          // guard against the old stub coming back: DEHACKED depends on it
      if (sscanf("Thing 12", "Thing %i", &v) != 1 || v != 12) cb->log("WARNING: sscanf self-test failed - DEHACKED patches will not apply"); }
    {
        static char *argv[3 + 1 + SEL_MAX_PWAD + 1 + SEL_MAX_DEH + 1] = { "doom", "-iwad", 0, 0 };
        static sel_t sel;
        int argc = 3, i;
        if (cb->sel_iwad) {                         // resolved and checked by the launcher's front-end menu
            const char *w = cb->sel_iwad;
            for (i = 0; w[i] && i < SEL_PATH - 1; i++) sel.iwad[i] = w[i];
            sel.iwad[i] = 0;
            sel.npwad = cb->sel_npwad > SEL_MAX_PWAD ? SEL_MAX_PWAD : cb->sel_npwad;
            for (i = 0; i < sel.npwad; i++) { int k; for (k = 0; cb->sel_pwad[i][k] && k < SEL_PATH - 1; k++) sel.pwad[i][k] = cb->sel_pwad[i][k]; sel.pwad[i][k] = 0; }
            sel.ndeh = cb->sel_ndeh > SEL_MAX_DEH ? SEL_MAX_DEH : cb->sel_ndeh;
            for (i = 0; i < sel.ndeh; i++) { int k; for (k = 0; cb->sel_deh[i][k] && k < SEL_PATH - 1; k++) sel.deh[i][k] = cb->sel_deh[i][k]; sel.deh[i][k] = 0; }
        } else sel_resolve(&sel);
        for (i = 0; i < sel.nnote; i++) cb->log(sel.note[i]);
        if (!sel.iwad[0]) { cb->log("No IWAD on the card: put DOOM1.WAD, DOOM.WAD or DOOM2.WAD in the card root"); return -2; }
        argv[2] = sel.iwad;
        cb->log(sel.iwad);
        if (sel.npwad) { argv[argc++] = "-merge"; for (i = 0; i < sel.npwad; i++) { argv[argc++] = sel.pwad[i]; cb->log("PWAD:"); cb->log(sel.pwad[i]); pwad_preflight(sel.pwad[i]); } }
        if (sel.ndeh) { argv[argc++] = "-deh"; for (i = 0; i < sel.ndeh; i++) { argv[argc++] = sel.deh[i]; cb->log("DEH:"); cb->log(sel.deh[i]); } }
        argv[argc++] = "-nogui";                       // I_Error must NOT try to pop up a zenity dialog (system()/popen/malloc on a camera)
        argv[argc] = 0;
        { extern unsigned g_sv_tag; g_sv_tag = savetag(&sel); { char m[40] = "savegames: d000sv?.dsg"; static const char hx[] = "0123456789abcdef"; m[12] = hx[(g_sv_tag >> 8) & 15]; m[13] = hx[(g_sv_tag >> 4) & 15]; m[14] = hx[g_sv_tag & 15]; cb->log(m); } }
        I_AtExit(on_doom_exit_audio, 1);               // audio hardware must be released on EVERY exit
        s_exit_armed = 1;
        {   // CPU fault trap (doom_trap.c): wild pointer / bad savegame => "DOOM stopped" instead of the camera's own crash reboot
            int off = cb->sys_trap_off ? 1 : 0;                                 // pause menu -> Settings -> CPU fault trap
            if (off) cb->log("CPU fault trap: OFF (Settings)");
            else if (trap_install((unsigned)__builtin_frame_address(0))) cb->log("CPU fault trap: ON");
            else cb->log("CPU fault trap: not installed (unknown vector layout)");
        }
        if (guard_mode) { mpu_guard_enable(); cb->log(mpu_guard_info()); }
        if (setjmp(s_exit_jb) == 0) {
            trap_armed = 1;
            if (guard_file(cb, "A/DOOMTRAP.TEST")) { cb->log("A/DOOMTRAP.TEST: executing an undefined instruction now"); trap_selftest(); }   // proof that the CPU fault trap works
            if (guard_mode && guard_file(cb, "A/DOOMGUARD.TEST")) { cb->log("A/DOOMGUARD.TEST: writing into the guard page now"); mpu_guard_selftest(); }
            doomgeneric_Create(argc, argv);
            key_nextweapon = ']';                       // unbound in doomgeneric: bind them so the launcher's
            key_prevweapon = '[';                       // 'Next/Prev weapon' remap actions work (sent as taps)
            show_endoom = 0;                            // no ENDOOM screen: D_Endoom ends in exit(0) (see EXIT HOOK)
            I_AtExit(on_doom_quit, 1);                  // make in-game "Quit Game" exit cleanly
            {
                unsigned last = cb->get_ticks_ms();
                int skipped = 0, cur_detail = -1; unsigned win_max = 0, win_t0 = cb->get_ticks_ms();
                for (;;) {
                    unsigned now = cb->get_ticks_ms(), dt = now - last;
                    last = now;
                    if (dt < 2000u && dt > win_max) win_max = dt;                                          // worst pass of this second (a pause over 2 s is the menu, not a hitch)
                    if (now - win_t0 >= 1000u) { cb->perf_maxms = (int)win_max; win_max = 0; win_t0 = now; }
                    if (dt > FRAMESKIP_MS && dt < 2000u && !skipped) { screenvisible = 0; skipped = 1; cb->perf_skipped++; }   // behind: skip this picture, catch the tics up
                    else { screenvisible = 1; skipped = 0; }                                              // (dt >= 2 s = the menu froze the game, not lag)
                    doomgeneric_Tick();
                    crumb_watch();
                    autosave_watch();
                    cb->perf_gametic = gametic;
                    if (cb->perf_detail_low != cur_detail) { cur_detail = cb->perf_detail_low ? 1 : 0; detailLevel = cur_detail; R_SetViewSize(screenblocks, detailLevel); }   // DOOM's own low detail
                    if (wants_quit || (cb->should_quit && cb->should_quit())) break;  // Quit Game or PRINT
                }
                screenvisible = 1;
            }
            trap_armed = 0;
        } else {
            s_exit_armed = 0; trap_armed = 0;
            if (s_fault) {                                   // not an exit(): the CPU faulted inside the game and doom_trap.c brought us back
                char m[200]; trap_describe(m, sizeof m);
                cb->log(m); DBG_Crumb(m, trap_pc, trap_type);
            }
            if (!s_fault) cb->log("DOOM called exit() - back to launcher");
            if (!s_fault) { char b[170]; int q = 0; extern char g_lastlog[]; crumb_str(b, &q, "exit() before/while loading, last message: "); crumb_str(b, &q, g_lastlog); b[q] = 0; DBG_Crumb(b, (unsigned)s_exit_code, 0); }   // I_Error (bad WAD, out of memory ...) lands here
            { int w; for (w = 0; w < s_nwarn; w++) cb->log(s_warn[w]); }   // repeat the PWAD warning so it is on the error screen
        }
        s_exit_armed = 0;
        trap_remove();                                      // give the CPU vectors back to Canon BEFORE this blob's memory can be reused
    }
    DA_Shutdown();                                  // idempotent; stops stream + releases Canon's audio
    cb->log("DOOM exit");
    return s_exit_code;
}
