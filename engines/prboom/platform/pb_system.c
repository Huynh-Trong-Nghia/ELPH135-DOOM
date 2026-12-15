// PrBoom system layer for the camera blob: time, sleeping, files, and the "I_*" odds and ends. Replaces prboom's SDL/i_system.c and the non-video parts of SDL/i_main.c.
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include "doomtype.h"
#include "doomdef.h"
#include "doomstat.h"
#include "m_argv.h"
#include "d_main.h"
#include "i_system.h"
#include "i_main.h"
#include "i_sound.h"
#include "i_video.h"
#include "r_fps.h"
#include "lprintf.h"
#include "g_game.h"
#include "m_misc.h"
#include "z_zone.h"
#include "doom_chdk_abi.h"

extern doom_cb_t *g_cb;
extern void doom_exit_hook(int code);                  // pb_main.c: longjmp back to doom_main()

static unsigned int start_displaytime, displaytime; static boolean InDisplay = false;
boolean I_StartDisplay(void) { if (InDisplay) return false; start_displaytime = g_cb->get_ticks_ms(); InDisplay = true; return true; }
void I_EndDisplay(void) { displaytime = g_cb->get_ticks_ms() - start_displaytime; InDisplay = false; }
extern void PB_AudioPump(void);
void I_uSleep(unsigned long usecs) { PB_AudioPump(); g_cb->sleep_ms((unsigned)(usecs / 1000)); PB_AudioPump(); }      /* the main loop waits here: keep the DMA buffers fed */

int ms_to_next_tick;
int I_GetTime_RealTime(void) {
    int t = (int)g_cb->get_ticks_ms();
    int i = t * (TICRATE / 5) / 200;
    ms_to_next_tick = (i + 1) * 200 / (TICRATE / 5) - t;
    if (ms_to_next_tick > 1000 / TICRATE || ms_to_next_tick < 1) ms_to_next_tick = 1;
    return i;
}
fixed_t I_GetTimeFrac(void) {
    unsigned long now = g_cb->get_ticks_ms();
    if (tic_vars.step == 0) return FRACUNIT;
    else { fixed_t frac = (fixed_t)((now - tic_vars.start + displaytime) * FRACUNIT / tic_vars.step); if (frac < 0) frac = 0; if (frac > FRACUNIT) frac = FRACUNIT; return frac; }
}
void I_GetTime_SaveMS(void) {
    if (!movement_smooth) return;
    tic_vars.start = g_cb->get_ticks_ms();
    tic_vars.next = (unsigned int)((tic_vars.start * tic_vars.msec + 1.0f) / tic_vars.msec);
    tic_vars.step = tic_vars.next - tic_vars.start;
}
unsigned long I_GetRandomTimeSeed(void) { return g_cb->get_ticks_ms(); }
const char *I_GetVersionString(char *buf, size_t sz) { snprintf(buf, sz, "%s v%s (Canon ELPH 135 / CHDK port)", PACKAGE, VERSION); return buf; }
const char *I_SigString(char *buf, size_t sz, int signum) { snprintf(buf, sz, "signal %d", signum); return buf; }

// file helpers (fds come from our newlib shim: fd-3 = the launcher's f_* handles)
void I_Read(int fd, void *vbuf, size_t sz) {
    unsigned char *buf = vbuf;
    while (sz) { int rc = (int)read(fd, buf, sz); if (rc <= 0) I_Error("I_Read: read failed"); sz -= (size_t)rc; buf += rc; }
}
int I_Filelength(int handle) { int cur = (int)lseek(handle, 0, SEEK_CUR), len = (int)lseek(handle, 0, SEEK_END); lseek(handle, cur, SEEK_SET); return len; }   // fstat() knows no sizes on this platform
const char *I_DoomExeDir(void) { return "."; }
boolean HasTrailingSlash(const char *dn) { size_t n = strlen(dn); return n && (dn[n - 1] == '/' || dn[n - 1] == '\\'); }
static int file_exists(const char *p) { int fd = open(p, O_RDONLY); if (fd < 0) return 0; close(fd); return 1; }
// Where the engine finds its files: the launcher gives full "A/..." card paths for the IWAD / PWADs / DEHs; PRBOOM.WAD (the engine's own data) lives in the card root.
char *I_FindFile(const char *wfname, const char *ext) {
    static const char *const dirs[] = { "", "A/", "A/WADS/", "A/PWAD/", 0 };
    char buf[96]; int d;
    for (d = 0; dirs[d]; d++) {
        const char *base = wfname, *q;
        for (q = wfname; *q; q++) if ((*q == '/' || *q == '\\') && d > 0) base = q + 1;             // search by name when given a bare name
        if (d > 0 && base != wfname) continue;
        snprintf(buf, sizeof buf, "%s%s", dirs[d], wfname);
        if (file_exists(buf)) return strdup(buf);
        if (ext && *ext && (strlen(buf) < 4 || strcasecmp(buf + strlen(buf) - strlen(ext), ext) != 0)) { strncat(buf, ext, sizeof buf - strlen(buf) - 1); if (file_exists(buf)) return strdup(buf); }
    }
    return NULL;
}
void I_SetAffinityMask(void) {}

// ---- startup / exit (what SDL/i_main.c did) ----
int realtic_clock_rate = 100;                        // -speed option (the engine's own timing scale)
unsigned int endoom_mode;                            // the ENDOOM screen is not shown on the camera; the option variable must exist for the config table
int (*I_GetTime)(void) = 0;
static int I_GetTime_FastDemo(void) { static int fasttic; return fasttic++; }
void I_Init(void) {
    if (fastdemo) I_GetTime = I_GetTime_FastDemo; else I_GetTime = I_GetTime_RealTime;
    if (!(nomusicparm && nosfxparm)) I_InitSound();
    R_InitInterpolation();
}
static int has_exited;
void I_EndDoom(void) {}
void I_SafeExit(int rc) {
    if (has_exited) return;
    has_exited = rc ? 2 : 1;
    if (rc == 0) { if (demorecording) G_CheckDemoStatus(); M_SaveDefaults(); }      // a normal exit keeps the settings; after an error nothing more is written
    doom_exit_hook(rc);                                                             // straight back into doom_main(): no libc exit(), no stdio flush-all
}

/* access(): the camera has no real access(); newlib's version always fails, so CheckIWAD() said "IWAD ... not readable".
 * Answer by trying to open the file through the launcher (same path mapping as fopen). */
#ifdef __arm__                                          /* the PC test harness uses the host's own access() */
extern int _open(const char *n, int f, int m);
extern int _close(int fd);
int access(const char *path, int mode) {
    int fd;
    (void)mode;
    fd = _open(path, 0, 0);
    if (fd < 0) { errno = ENOENT; return -1; }
    _close(fd);
    return 0;
}
#endif
