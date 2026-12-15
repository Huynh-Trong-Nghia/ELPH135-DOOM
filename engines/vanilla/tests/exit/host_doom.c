// Host reproduction of the camera blob: real doomgeneric + real doomgeneric_chdk.c, fake launcher callbacks,
// bump allocator (same behaviour as chdk_syscalls.c) over an arena of the same size as on the camera.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include "doom_chdk_abi.h"

#ifndef ARENA_KB
#define ARENA_KB 7600
#endif
static char arena_buf[(size_t)ARENA_KB * 1024] __attribute__((aligned(16)));
static size_t ap_off = 0;
static size_t peak_big = 0;
void *malloc(size_t n) {
    size_t tot = (n + 8 + 7) & ~(size_t)7;
    if (ap_off + tot > sizeof arena_buf) { dprintf(2, "[HOST] malloc FAIL n=%zu used=%zu of %zu\n", n, ap_off, sizeof arena_buf); return 0; }
    unsigned *h = (unsigned *)(arena_buf + ap_off); ap_off += tot; h[0] = (unsigned)n; return (char *)h + 8;
}
void free(void *p) { (void)p; }
void *calloc(size_t a, size_t b) { size_t n = a * b; void *p = malloc(n); if (p) memset(p, 0, n); return p; }
void *realloc(void *p, size_t n) { void *q = malloc(n); if (p && q) { unsigned o = ((unsigned *)((char *)p - 8))[0]; memcpy(q, p, o < n ? o : n); } return q; }

// exit(): on the camera _exit() is "for(;;){}"
extern void doom_exit_hook(int);
void __wrap_exit(int c) { dprintf(2, "\n[HOST] exit(%d) called (arena used %zu KB)\n", c, ap_off / 1024); doom_exit_hook(c); dprintf(2, "[HOST] hook returned => on camera: infinite loop\n"); _exit(99); }

extern int gamemap, gameepisode, gamestate;
typedef struct { char pad[0]; } _x;
extern unsigned host_deh_hash(void);
extern int host_ammo(int), host_maxammo(int), host_weaponowned(int), host_readyweapon(void), host_health(void);
extern int deh_initial_bullets __attribute__((weak)), deh_initial_health __attribute__((weak)), deh_max_health __attribute__((weak));
extern int maxammo[4] __attribute__((weak)); extern int clipammo[4] __attribute__((weak));
static unsigned vt = 0;
static unsigned cb_ticks(void) { return vt; }
static void cb_sleep(unsigned ms) { vt += ms; }
static int script_n = 0;
// scripted keys: after the game is up, ESC (menu), F10 (quit prompt), SET (maps to 'y' inside DG_GetKey)
static int frames = 0;
static int cb_getkey(int *pressed, unsigned char *key) {
    static int step = 0; static int next_frame = 0;
    if (frames < 200 + next_frame) return 0;
    static const unsigned char seq[] = { 0xc4, 0xa2 };   // F10 (Quit Game prompt), SET (confirm -> mapped to y)
    if (step >= 4) return 0;
    *key = seq[step / 2]; *pressed = !(step & 1); step++; next_frame += 20; return 1;
}
static void cb_draw(const unsigned char *fb, int w, int h) { (void)fb; (void)w; (void)h; frames++; vt += 29; }
static unsigned char pal0[3]; static int pal_calls;
static void cb_pal(const unsigned char *r) { if (!pal_calls++) { pal0[0]=r[0]; pal0[1]=r[1]; pal0[2]=r[2]; } }
static int cb_open(const char *path, int wr) {
    if (path[0] == 'A' && path[1] == '/') return open(path, wr ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY, 0777);   // same rule as the launcher
    const char *base = path, *q; for (q = path; *q; q++) if (*q == '/' || *q == '\\') base = q + 1;
    char buf[80]; snprintf(buf, sizeof buf, "A/%s", base);
    return open(buf, wr ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY, 0777);
}
static int cb_read(int fd, void *b, int n) { return read(fd, b, n); }
static int cb_write(int fd, const void *b, int n) { return write(fd, b, n); }
static int cb_lseek(int fd, int o, int w) { return lseek(fd, o, w); }
static int cb_close(int fd) { return close(fd); }
static void cb_log(const char *s) { printf("LOG: %s\n", s); fflush(stdout); }
static int cb_quit(void) { return frames > 3000; }
void DA_Pump(void) {} void DA_Frame(void) {} 
static int shut = 0; void DA_Shutdown(void) { if (!shut) { shut = 1; printf("[HOST] DA_Shutdown ran (audio released)\n"); } }

static doom_cb_t cb;
extern int doom_main(doom_cb_t *);
extern char *wadname_override;
int main(void) {
    cb.magic = DOOM_ABI_MAGIC; cb.get_ticks_ms = cb_ticks; cb.sleep_ms = cb_sleep; cb.get_key = cb_getkey;
    cb.draw_frame = cb_draw; cb.set_palette = cb_pal; cb.f_open = cb_open; cb.f_read = cb_read; cb.f_write = cb_write;
    cb.f_lseek = cb_lseek; cb.f_close = cb_close; cb.arena = arena_buf; cb.arena_size = sizeof arena_buf;
    cb.log = cb_log; cb.should_quit = cb_quit; cb.audio_present = 0; cb.snd_sfx_scale = cb.snd_music_scale = 256;
    { extern char *getenv(const char *); static char *pw[4]; static char *dh[6]; int n; char *e;      // test the launcher -> blob ABI: the front-end's resolved selection
      if ((e = getenv("SEL_IWAD"))) cb.sel_iwad = e;
      if ((e = getenv("SEL_PWAD"))) { pw[0] = e; cb.sel_pwad[0] = pw[0]; cb.sel_npwad = 1; }
      if ((e = getenv("SEL_DEH")))  { dh[0] = e; cb.sel_deh[0] = dh[0]; cb.sel_ndeh = 1; } (void)n; }
    int r = doom_main(&cb);
    if (&deh_initial_bullets) printf("[HOST] DEH values: initial bullets %d, initial health %d, max health %d, maxammo %d/%d/%d/%d clipammo %d/%d/%d/%d\n", deh_initial_bullets, deh_initial_health, deh_max_health, maxammo[0],maxammo[1],maxammo[2],maxammo[3], clipammo[0],clipammo[1],clipammo[2],clipammo[3]);
    if (gamestate == 0) printf("[HOST] PLAYER: health %d ammo(clip) %d/%d  readyweapon %d  owned fist %d pistol %d shotgun %d\n", host_health(), host_ammo(0), host_maxammo(0), host_readyweapon(), host_weaponowned(0), host_weaponowned(1), host_weaponowned(2));
    printf("[HOST] DEH-sensitive tables hash %08x\n", host_deh_hash());
    printf("[HOST] palette[0]=%u,%u,%u (calls %d)\n", pal0[0], pal0[1], pal0[2], pal_calls);
    printf("[HOST] doom_main returned %d after %d frames, arena used %zu KB, episode %d map %d state %d\n", r, frames, ap_off / 1024, gameepisode, gamemap, gamestate);
    return 0;
}
