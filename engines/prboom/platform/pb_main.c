// Entry point of the PrBoom blob (DOOMBOOM.BIN): same contract as the vanilla blob (doom_main(cb)), same launcher, same CPU fault trap, same breadcrumbs.
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <stdint.h>
#include "doomtype.h"
#include "doomdef.h"
#include "doomstat.h"
#include "d_main.h"
#include "m_argv.h"
#include "m_misc.h"
#include "z_zone.h"
#include "i_system.h"
#include "lprintf.h"
#include "g_game.h"
#include "doom_chdk_abi.h"

doom_cb_t *g_cb = 0;
extern char __bss_start[], __bss_end[];
extern unsigned g_sv_tag;                                   // chdk_syscalls.c: tag of the WAD set in the savegame file names
extern void pb_alloc_init(char *base, unsigned size);
extern unsigned arena_used_kb(void), arena_free_kb(void), pb_peak_kb(void);
extern volatile unsigned trap_armed, trap_type, trap_pc, trap_spsr, trap_sp;
extern void trap_describe(char *m, int cap);
extern int  trap_install(unsigned sp_now);
extern void trap_remove(void);
extern void trap_selftest(void);
extern void PB_AudioShutdown(void);
extern void mpu_guard_plan(doom_cb_t *cb, int mode);                // doom_trap.c: optional MPU guard page (Settings -> MPU guard page: TOP of the arena / LOW = after .bss)
extern int  mpu_guard_enable(void);
extern void mpu_guard_selftest(void);
extern const char *mpu_guard_info(void);
static int guard_file(doom_cb_t *cb, const char *path) { int fd = cb->f_open(path, 0); if (fd < 0) return 0; cb->f_close(fd); return 1; }

// ---------------- exit hook: _exit()/I_SafeExit() land here ----------------
static jmp_buf s_exit_jb;
static volatile int s_exit_armed = 0, s_exit_code = 0, s_fault = 0;
void doom_exit_hook(int code) { if (s_exit_armed) { s_exit_code = code; longjmp(s_exit_jb, 1); } for (;;) {} }
void doom_fault_longjmp(void) { s_exit_code = -3; s_fault = 1; longjmp(s_exit_jb, 1); }       // from doom_trap.c (SVC mode, on the task's own stack)

// ---------------- A/DOOMLAST.TXT: the last event, so that a panic leaves a trace ----------------
static uintptr_t g_sp0 = 0, g_spmin = ~(uintptr_t)0;
static void crumb_num(char *d, int *q, unsigned v) { char t[12]; int n = 0; if (!v) t[n++] = '0'; while (v) { t[n++] = (char)('0' + v % 10); v /= 10; } while (n) d[(*q)++] = t[--n]; }
static void crumb_str(char *d, int *q, const char *t) { while (*t && *q < 180) d[(*q)++] = *t++; }
void DBG_Crumb(const char *what, unsigned a, unsigned b) {
    char l[200]; int q = 0, fd;
    if (!g_cb || !g_cb->f_open) return;
    crumb_str(l, &q, what); l[q++] = ' '; crumb_num(l, &q, a); l[q++] = ' '; crumb_num(l, &q, b);
    crumb_str(l, &q, " arena_used="); crumb_num(l, &q, arena_used_kb()); crumb_str(l, &q, "K free="); crumb_num(l, &q, arena_free_kb()); crumb_str(l, &q, "K peak="); crumb_num(l, &q, pb_peak_kb()); crumb_str(l, &q, "K");
    if (g_sp0) { crumb_str(l, &q, " stack_max="); crumb_num(l, &q, (unsigned)(g_sp0 - g_spmin)); }
    crumb_str(l, &q, " t="); crumb_num(l, &q, g_cb->get_ticks_ms()); l[q++] = '\n';
    fd = g_cb->f_open("A/DOOMLAST.TXT", 1);
    if (fd >= 0) { if (g_cb->f_write) g_cb->f_write(fd, l, q); g_cb->f_close(fd); }
}

// ---------------- autosave / level-start save (same behaviour as the vanilla blob, other slot numbers: Boom timed -> slot 9 "AUTO MAPnn", level start -> slot 8 "LEVEL MAPnn"; the vanilla blob uses 7 and 6) ----------------
// Slots 8 and 9 are HIDDEN: PrBoom's Load / Save screens show slots 0..7 (savegamestrings[] has 10 entries), so autosaves no longer use up manual slots.
// They are saved with G_SaveGameHidden() and loaded with G_LoadGameHidden(): the ticcmd path of G_SaveGame() / G_LoadGame() only carries slots 0..7 (3 bits) and wrapped 8 -> 0, 9 -> 1 (seen on the camera, for the save AND for the load).
// The launcher's pause menu loads them through cb->load_request and shows cb->autosave_desc[] (read back from the files).
#include "m_menu.h"
#include "d_player.h"
#define SLOT_LEVEL 8
#define SLOT_TIMED 9
static void as_refresh(void) {                                           // description of slots 8 / 9 for the launcher's menu ("" = no save of this WAD set)
    int k;
    for (k = 0; k < 2; k++) {
        char name[128]; FILE *f; char *d = g_cb->autosave_desc[k];
        d[0] = 0;
        G_SaveGameName(name, sizeof name, k == 0 ? SLOT_LEVEL : SLOT_TIMED, false);
        f = fopen(name, "rb");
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
    static int last_leveltime = 1 << 30, last_timed_tic = 0, last_any_tic = -1000, level_saved = 1, pending = 0;
    int mins = g_cb->autosave_min, lvl = g_cb->levelsave, safe;
    static int descs_ok = 0;
    player_t *pl = &players[consoleplayer];
    if (!descs_ok) { descs_ok = 1; as_refresh(); }
    if (g_cb->load_request) {                                            // pause menu -> Load autosave
        int k = g_cb->load_request; g_cb->load_request = 0; as_refresh();
        if ((k == 1 || k == 2) && g_cb->autosave_desc[k - 1][0]) { G_LoadGameHidden(k == 1 ? SLOT_LEVEL : SLOT_TIMED); last_leveltime = 1 << 30; return; }
        if (pl->mo) pl->message = "NO AUTOSAVE";
    }
    if (gamestate != GS_LEVEL || demoplayback || netgame) { last_leveltime = 1 << 30; return; }
    if (leveltime < last_leveltime) level_saved = (leveltime > 70);          // a level start (or a retry) unless it is a resumed savegame
    last_leveltime = leveltime;
    if (pending && gametic - last_any_tic > 6) {
        if (gameaction == ga_nothing) { pl->message = pending == 2 ? "LEVEL SAVED" : "AUTOSAVED"; pending = 0; as_refresh(); }
        else if (gametic - last_any_tic > 70) pending = 0;
    }
    if (mins <= 0 && !lvl) return;
    safe = !menuactive && !paused && gameaction == ga_nothing && pl->mo && pl->playerstate == PST_LIVE && pl->health > 0 && gametic - last_any_tic > 10;
    if (!safe) return;
    if (lvl && !level_saved && leveltime >= 35) { char d[24]; save_desc(d, "LEVEL "); G_SaveGameHidden(SLOT_LEVEL, d); level_saved = 1; last_any_tic = gametic; pending = 2; }
    else if (mins > 0 && gametic - last_timed_tic >= mins * 60 * 35) { char d[24]; save_desc(d, "AUTO "); G_SaveGameHidden(SLOT_TIMED, d); last_timed_tic = gametic; last_any_tic = gametic; pending = 1; }
}
// per rendered frame (called from I_FinishUpdate)
static int s_selftest_armed = 0;
void pb_frame_hook(void) {
    static int ogs = -99, omap = -99, odemo = -99, omenu = -99, frames = 0;
    uintptr_t sp = (uintptr_t)__builtin_frame_address(0);
    if (sp < g_spmin) g_spmin = sp;
    g_cb->perf_gametic = gametic;
    autosave_watch();
    if (gamestate != ogs || gamemap != omap || demoplayback != odemo) { ogs = gamestate; omap = gamemap; odemo = demoplayback; DBG_Crumb(demoplayback ? "demo gamestate/map" : "game gamestate/map", (unsigned)gamestate, (unsigned)gamemap); }
    else if (menuactive != omenu) { omenu = menuactive; DBG_Crumb("menu", (unsigned)menuactive, 0); }
    if (s_selftest_armed && ++frames == 105) { DBG_Crumb("CPU fault self-test: executing an undefined instruction now", 0, 0); trap_selftest(); }   // A/DOOMTRAP.TEST: "DOOM crashed: undefined instruction" must come back
}

// ---------------- WAD set tag for the savegame names (same scheme as the vanilla blob) ----------------
static unsigned file_size_of(const char *path) { int fd = g_cb->f_open(path, 0); unsigned n = 0; if (fd < 0) return 0; { int e = g_cb->f_lseek(fd, 0, 2); if (e > 0) n = (unsigned)e; } g_cb->f_close(fd); return n; }
static void tag_mix(unsigned *h, const char *s) { const char *b = s, *q; for (q = s; *q; q++) if (*q == '/' || *q == '\\') b = q + 1; for (; *b; b++) *h = (*h ^ (unsigned char)((*b >= 'a' && *b <= 'z') ? *b - 32 : *b)) * 16777619u; }
static void tag_num(unsigned *h, unsigned v) { int i; for (i = 0; i < 4; i++) { *h = (*h ^ (v & 255u)) * 16777619u; v >>= 8; } }
static unsigned savetag(void) {
    unsigned h = 2166136261u; int i;
    tag_mix(&h, g_cb->sel_iwad); tag_num(&h, file_size_of(g_cb->sel_iwad));
    for (i = 0; i < g_cb->sel_npwad; i++) { tag_mix(&h, g_cb->sel_pwad[i]); tag_num(&h, file_size_of(g_cb->sel_pwad[i])); }
    for (i = 0; i < g_cb->sel_ndeh; i++) { tag_mix(&h, g_cb->sel_deh[i]); tag_num(&h, file_size_of(g_cb->sel_deh[i])); }
    h ^= h >> 12; h ^= h >> 24;
    return (h & 0xFFFu) ? (h & 0xFFFu) : 1u;
}

int doom_main(doom_cb_t *cb) {
    static char *argv[24]; int argc = 0, i, ret, guard_mode;
    char *p;
    for (p = __bss_start; p < __bss_end; p++) *p = 0;                // zero BSS first, before touching any global
    g_cb = cb;
    g_sp0 = (uintptr_t)__builtin_frame_address(0); g_spmin = g_sp0;
    if (cb->magic != DOOM_ABI_MAGIC) return -1;
    cb->log("BOOM ENGINE (PrBoom 2.5.0) ENTERED");
    guard_mode = (cb->sys_guard_mode == 1 || cb->sys_guard_mode == 2) ? cb->sys_guard_mode : 0;   // pause menu -> Settings -> MPU guard page
    mpu_guard_plan(cb, guard_mode);                                  // carves the 4 KB guard page out of the arena BEFORE the allocator sees it (no-op when mode 0)
    pb_alloc_init(cb->arena, cb->arena_size);
    DBG_Crumb("boom blob entered, loading the game", 0, 0);
    { int v = 0; extern int sscanf(const char *, const char *, ...); if (sscanf("Thing 12", "Thing %i", &v) != 1 || v != 12) cb->log("WARNING: sscanf self-test failed - DEHACKED patches will not apply"); }
    if (!cb->sel_iwad || !cb->sel_iwad[0]) { cb->log("No IWAD chosen: use the DOOM menu"); return -2; }
    { int fd = cb->f_open("A/PRBOOM.WAD", 0); if (fd < 0) { cb->log("PRBOOM.WAD is missing from the card root (copy data/PRBOOM.WAD to A:/)"); return -4; } cb->f_close(fd); }
    argv[argc++] = "prboom"; argv[argc++] = "-iwad"; argv[argc++] = (char *)cb->sel_iwad; cb->log(cb->sel_iwad);
    if (cb->sel_npwad > 0) { argv[argc++] = "-file"; for (i = 0; i < cb->sel_npwad && i < 4; i++) { argv[argc++] = (char *)cb->sel_pwad[i]; cb->log("PWAD:"); cb->log(cb->sel_pwad[i]); } }
    if (cb->sel_ndeh > 0) { argv[argc++] = "-deh"; for (i = 0; i < cb->sel_ndeh && i < 6; i++) { argv[argc++] = (char *)cb->sel_deh[i]; cb->log("DEH:"); cb->log(cb->sel_deh[i]); } }
    if (!cb->audio_present || !cb->audio_start) argv[argc++] = "-nosound";                 // sound effects + music (pb_sound.c) when the launcher has working audio
    argv[argc++] = "-nomouse"; argv[argc++] = "-nojoy";
    argv[argc++] = "-width"; argv[argc++] = "320"; argv[argc++] = "-height"; argv[argc++] = "200";
    argv[argc] = 0; myargc = argc; myargv = (const char *const *)argv;
    g_sv_tag = savetag();
    {   // CPU fault trap (doom_trap.c): a wild pointer / bad save / bad WAD ends as "DOOM stopped", not as the camera's own crash reboot
        int off = cb->sys_trap_off ? 1 : 0, t;                          // pause menu -> Settings -> CPU fault trap
        t = cb->f_open("A/DOOMTRAP.TEST", 0); if (t >= 0) { cb->f_close(t); s_selftest_armed = 1; cb->log("A/DOOMTRAP.TEST found: a deliberate fault will be triggered ~3 s into the level"); }
        s_exit_armed = 1;
        if (off) cb->log("CPU fault trap: OFF (Settings)");
        else if (trap_install((unsigned)__builtin_frame_address(0))) cb->log("CPU fault trap: ON");
        else cb->log("CPU fault trap: not installed (unknown vector layout)");
    }
    if (guard_mode) { mpu_guard_enable(); cb->log(mpu_guard_info()); }
    if (setjmp(s_exit_jb) == 0) {
        trap_armed = 1;
        if (guard_mode && guard_file(cb, "A/DOOMGUARD.TEST")) { cb->log("A/DOOMGUARD.TEST: writing into the guard page now"); mpu_guard_selftest(); }
        D_DoomMain();                                                // never returns: leaves through I_SafeExit() / the exit hook / the fault trap
        ret = 0;
    } else {
        s_exit_armed = 0; trap_armed = 0;
        if (s_fault) {
            char m[200]; trap_describe(m, sizeof m);
            cb->log(m); DBG_Crumb(m, trap_pc, trap_type);
        } else cb->log("DOOM called exit() - back to launcher");
        ret = s_exit_code;
    }
    s_exit_armed = 0;
    PB_AudioShutdown();                                               // stop the stream and give the Canon audio hardware back (idempotent, every exit path)
    trap_remove();                                                    // give the CPU vectors back to Canon BEFORE this blob's memory can be reused
    cb->log("DOOM exit");
    return ret;
}
