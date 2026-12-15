// doom_runguard.h - what the launcher does AROUND one engine run to protect the camera's firmware from it. Pure C without any camera API,
// so it is tested on a PC (launcher/tests/runguard_test.c). Used by gui_doom.c.
//   1. FILE-HANDLE BOOKKEEPING. The firmware has ONE table of 84 file slots for everybody (Canon's own code, CHDK's module loader, the photo viewer ...;
//      read from the ROM: the slot allocator scans 84 entries). The engines open the WADs through the launcher's callback and, on a normal exit or an
//      exit()/I_Error longjmp, never close them: every game left 1-5 slots taken (vanilla: the IWAD; Boom: PRBOOM.WAD + IWAD + PWADs ...). After enough games in
//      one power-on the table is full: DOOM cannot open anything (the background falls back to the default), then the firmware itself cannot open photos or
//      CHDK modules, and the power button, which needs to write files, stops working. So: remember every handle the engine opens, close what is left when it returns.
//   2. A/DOOMRAM.CFG: how much RAM, counted from the start of the raw buffer, the launcher may give to blob + arena + audio memory.
//   3. A PRIVATE ENGINE STACK: paint it before the run, measure afterwards how deep the engine really went.
// The caller must have <stdlib.h> (close) before including this file.
#ifndef DOOM_RUNGUARD_H
#define DOOM_RUNGUARD_H

// ---- 1. file handles -------------------------------------------------------------------------------------------------------------------------------
#define FD_TRACK 48
static int g_ofd[FD_TRACK], g_nofd = 0, g_fd_untracked = 0, g_fd_max = 0;
static void fdt_reset(void) { g_nofd = 0; g_fd_untracked = 0; g_fd_max = 0; }
static int  fdt_open(int fd) {                                            // pass what open() returned; returns it unchanged. A failed open (fd < 0) is not tracked.
    if (fd >= 0) { if (g_nofd < FD_TRACK) { g_ofd[g_nofd++] = fd; if (g_nofd > g_fd_max) g_fd_max = g_nofd; } else g_fd_untracked++; }
    return fd;
}
static int  fdt_close(int fd) {                                           // forget the handle, then close it
    int i;
    for (i = 0; i < g_nofd; i++) if (g_ofd[i] == fd) { g_ofd[i] = g_ofd[--g_nofd]; break; }
    return close(fd);
}
static int  close_leaked(void) {                                          // closes every handle the engine left open; returns how many
    int n = g_nofd;
    while (g_nofd > 0) close(g_ofd[--g_nofd]);
    return n;
}

// ---- 2. A/DOOMRAM.CFG --------------------------------------------------------------------------------------------------------------------------------
//   8..23 MB : inside CRAW_BUFF = 0x02F95130 + 0x01794300 (4704*3504*12/8 = 23.58 MB, named by the firmware, ixus145 100c): the SAME Canon buffer the 8 MB slice lives in.
//   24..40 MB: EXPERIMENTAL (past 0x04729430 comes memory with another owner: a 4.8 MB gap, then BJPEG_BUFF). 40 MB = the end of the range that was tested.
// Anything else (no digits, below 8, above 40) gives the default.
#define RAMCFG_MIN_MB   8u
#define RAMCFG_CRAW_MB  23u
#define RAMCFG_MAX_MB   40u
static unsigned ramcfg_parse(const char *b, int r, unsigned default_bytes) {       // b = the first r bytes of the file; returns the size in bytes
    unsigned mb = 0; int n;
    for (n = 0; n < r && b[n] >= '0' && b[n] <= '9' && n < 4; n++) mb = mb * 10u + (unsigned)(b[n] - '0');
    if (n > 0 && mb >= RAMCFG_MIN_MB && mb <= RAMCFG_MAX_MB) return mb << 20;
    return default_bytes;
}

// ---- 3. private stack --------------------------------------------------------------------------------------------------------------------------------
#define STK_PAINT 0xA5A5A5A5u
static void stk_paint(volatile unsigned int *base, volatile unsigned int *top) { while (base < top) *base++ = STK_PAINT; }
static int  stk_deepest(const volatile unsigned int *base, const volatile unsigned int *top) {   // bytes used, measured from the TOP (the stack grows down); 0 = untouched
    const volatile unsigned int *q = base;
    while (q < top && *q == STK_PAINT) q++;                                // first word from the bottom that is no longer the pattern
    return (int)((top - q) * sizeof(unsigned int));
}
#endif
