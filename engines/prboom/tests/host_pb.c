// Host test of the PrBoom blob: the REAL platform layer (pb_main/pb_system/pb_video/pb_sound + the engine) against fake launcher callbacks on a PC.
// Checks: boot, WAD/PWAD/DEH loading through the platform file layer, frames delivered, keys, palette, clean exit, I_Error handling, the fault-trap exit path.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include "doom_chdk_abi.h"
extern int doom_main(doom_cb_t *);
static unsigned long frames, pals, keysent; static unsigned sum; static int quit_after, key_script;
static unsigned t_ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000u); }
static void t_sleep(unsigned ms) { usleep(ms * 1000); }
static int t_key(int *pressed, unsigned char *key) {
    static const unsigned char seq[] = { 13, 13, 13, 13 };                         // ENTER x4 through the menus (only with KEYS=1)
    if (!key_script || keysent >= 8 || frames < 80 + keysent * 20) return 0;
    *key = seq[keysent / 2]; *pressed = !(keysent & 1); keysent++; return 1;
}
static void t_draw(const unsigned char *fb, int w, int h) { int i; frames++; if (w != 320 || h != 200) { fprintf(stderr, "BAD FRAME SIZE %dx%d\n", w, h); exit(3); } for (i = 0; i < w * h; i += 997) sum += fb[i]; }
static void t_pal(const unsigned char *rgb) { pals++; }
static int t_fopen(const char *p, int wr) { return open(p, wr ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY, 0644); }
static int t_fread(int fd, void *b, int n) { return (int)read(fd, b, n); }
static int t_fwrite(int fd, const void *b, int n) { return (int)write(fd, b, n); }
static int t_flseek(int fd, int off, int wh) { return (int)lseek(fd, off, wh); }
static int t_fclose(int fd) { return close(fd); }
static void t_log(const char *s) { fprintf(stderr, "LOG: %s\n", s); }
static int t_quit(void) { return quit_after && frames >= (unsigned long)quit_after; }
static char arena[1];                                                                   // unused on the PC (the host malloc is used)
// the fake launcher state the blob reads
int main(int argc, char **argv) {
    static doom_cb_t cb; static const char *deh[1];
    const char *e; int i;
    memset(&cb, 0, sizeof cb);
    cb.magic = DOOM_ABI_MAGIC; cb.get_ticks_ms = t_ticks; cb.sleep_ms = t_sleep; cb.get_key = t_key; cb.draw_frame = t_draw; cb.set_palette = t_pal;
    cb.f_open = t_fopen; cb.f_read = t_fread; cb.f_write = t_fwrite; cb.f_lseek = t_flseek; cb.f_close = t_fclose; cb.arena = arena; cb.arena_size = 1; cb.log = t_log; cb.should_quit = t_quit;
    quit_after = (e = getenv("FRAMES")) ? atoi(e) : 300; key_script = getenv("KEYS") != 0;
    cb.autosave_min = getenv("AUTOMIN") ? atoi(getenv("AUTOMIN")) : 0; cb.levelsave = getenv("LEVELSAVE") ? atoi(getenv("LEVELSAVE")) : 0;
    cb.sel_iwad = getenv("IWAD") ? getenv("IWAD") : "A/DOOM2.WAD";
    for (i = 1; i < argc && cb.sel_npwad < 4; i++) { if (!strcmp(argv[i], "-deh") && i + 1 < argc) { deh[0] = argv[++i]; cb.sel_deh[0] = deh[0]; cb.sel_ndeh = 1; } else cb.sel_pwad[cb.sel_npwad++] = argv[i]; }
    i = doom_main(&cb);
    printf("[HOSTPB] doom_main returned %d after %lu frames, %lu palettes, checksum %u, keys sent %lu\n", i, frames, pals, sum, keysent);
    return 0;
}
