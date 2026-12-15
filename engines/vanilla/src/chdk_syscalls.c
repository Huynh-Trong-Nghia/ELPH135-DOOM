// newlib backend for the DOOM blob — routes through the launcher's callback table (g_cb).
// _sbrk serves from the raw-buffer arena; file calls hit CHDK's card API via callbacks.
#include <string.h>
#include "doom_chdk_abi.h"
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#undef errno
extern int errno;
extern doom_cb_t *g_cb;

char **environ = 0;

// Our OWN allocator over the arena (the raw buffer). We do NOT use newlib's malloc
// (full newlib dlmalloc crashed on the 6MB zone request in this bare-metal setup). DOOM's
// zone allocator manages memory itself on top of one big malloc, so a bump allocator is fine.
// free() is a no-op; realloc copies via an 8-byte size header. _sbrk shares the same pointer.
#include <stddef.h>
#ifndef PB_ALLOC          /* the PrBoom blob has its own allocator with a real free() (platform/pb_alloc.c) */
static char *ap = 0, *aend = 0;
static void arena_init(void) { if (!ap) { ap = g_cb->arena; aend = g_cb->arena + g_cb->arena_size; } }

void *_sbrk(int incr) {
    arena_init();
    if (incr <= 0) return ap;
    char *p = ap;
    if (ap + incr > aend) { errno = ENOMEM; return (void *)-1; }
    ap += incr;
    return p;
}
extern void DBG_Crumb(const char *what, unsigned a, unsigned b);      // doomgeneric_chdk.c: A/DOOMLAST.TXT
unsigned arena_used_kb(void) { arena_init(); return (unsigned)(ap - g_cb->arena) / 1024u; }
unsigned arena_free_kb(void) { arena_init(); return (unsigned)(aend - ap) / 1024u; }
void *malloc(size_t n) {
    arena_init();
    int big = (n > 1000000);
    if (big && g_cb && g_cb->log) g_cb->log(">malloc big: enter");
    size_t tot = (n + 8 + 7) & ~(size_t)7;
    if (ap + tot > aend) { if (g_cb && g_cb->log) g_cb->log(">malloc FAIL (oom)"); DBG_Crumb("MALLOC FAILED (out of arena) bytes", (unsigned)n, 0); return 0; }
    unsigned *h = (unsigned *)ap; ap += tot;
    h[0] = (unsigned)n;
    if (big && g_cb && g_cb->log) g_cb->log(">malloc big: ok");
    return (void *)((char *)h + 8);
}
void free(void *p) { (void)p; }
void *calloc(size_t a, size_t b) {
    size_t n = a * b; void *p = malloc(n);
    if (p) { char *c = p; size_t i; for (i = 0; i < n; i++) c[i] = 0; }
    return p;
}
void *realloc(void *p, size_t n) {
    void *q = malloc(n);
    if (p && q) {
        unsigned old = ((unsigned *)((char *)p - 8))[0];
        size_t c = old < n ? old : n, i; char *s = p, *d = q;
        for (i = 0; i < c; i++) d[i] = s[i];
    }
    return q;
}
// newlib reentrant wrappers (stdio may call these) -> our allocator
void *_malloc_r(void *r, size_t n) { (void)r; return malloc(n); }
void  _free_r(void *r, void *p) { (void)r; (void)p; }
void *_calloc_r(void *r, size_t a, size_t b) { (void)r; return calloc(a, b); }
void *_realloc_r(void *r, void *p, size_t n) { (void)r; return realloc(p, n); }

#endif

// fd 0/1/2 reserved for console; real files use launcher fds offset by 3.
// SAVEGAMES PER WAD SET. DOOM names its saves doomsav0..5.dsg whatever IWAD/PWAD is running, so a DOOM 2 save could be loaded in Ultimate DOOM: the
// engine then trusts garbage (state indexes, thinker data) and the camera takes a wild-pointer fault = DryOS panic / power off. Every save file name now
// carries a 3-hex-digit tag of the WAD set (g_sv_tag, computed in doom_main from the sizes of the IWAD, PWADs and DEH files): d<tag>sv<slot>.dsg
// (still 8.3). A save made with another WAD set is simply not in the list. Old doomsavN.dsg files are no longer seen: rename one to d<tag>svN.dsg
// (the tag is written to the screen log: "savegames: d<tag>sv?.dsg") to keep it.
unsigned g_sv_tag = 0;
static const char *sv_map(const char *n, char *out) {
    const char *b = n, *q; int i, k = 0; static const char hx[] = "0123456789abcdef";
    for (q = n; *q; q++) if (*q == '/' || *q == '\\') b = q + 1;
    if (!g_sv_tag || (strncmp(b, "doomsav", 7) != 0 && strncmp(b, "prbmsav", 7) != 0) || b[7] < '0' || b[7] > '9' || strcmp(b + 8, ".dsg") != 0) return n;
    for (i = 0; n + i < b && k < 40; i++) out[k++] = n[i];                  // keep the directory part
    out[k++] = 'd'; out[k++] = hx[(g_sv_tag >> 8) & 15]; out[k++] = hx[(g_sv_tag >> 4) & 15]; out[k++] = hx[g_sv_tag & 15];
    out[k++] = 's'; out[k++] = 'v'; out[k++] = b[7];
    out[k++] = '.'; out[k++] = 'd'; out[k++] = 's'; out[k++] = 'g'; out[k] = 0;
    return out;
}
int _open(const char *n, int f, int m) { char t[64]; (void)m; n = sv_map(n, t); int fd = g_cb->f_open(n, (f & 3) != 0); return fd < 0 ? -1 : fd + 3; }
int _close(int fd)                     { return fd >= 3 ? g_cb->f_close(fd - 3) : 0; }
int _read (int fd, char *b, int n)     { return fd >= 3 ? g_cb->f_read (fd - 3, b, n) : 0; }
// console (fd 0/1/2): buffer DOOM's printf/errors line by line -> on-screen log
static char s_line[160];
static int  s_len = 0;
int _write(int fd, const char *b, int n) {
    if (fd >= 3) return g_cb->f_write(fd - 3, b, n);
    int i;
    for (i = 0; i < n; i++) {
        char c = b[i];
        if (c == '\n' || s_len >= (int)sizeof(s_line) - 1) {
            s_line[s_len] = 0;
            if (g_cb->log) g_cb->log(s_line);
            s_len = 0;
        }
        if (c != '\n') s_line[s_len++] = c;
    }
    return n;
}
int _lseek(int fd, int off, int whence){ return fd >= 3 ? g_cb->f_lseek(fd - 3, off, whence) : 0; }
int _fstat(int fd, struct stat *st)    { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd)                    { return fd < 3; }
int _kill (int pid, int sig)           { (void)pid; (void)sig; errno = EINVAL; return -1; }
int _getpid(void)                      { return 1; }
// exit()/abort()/I_Error end here. Never spin (that panicked the camera): hand over to doomgeneric_chdk.c, which
// longjmp()s back into doom_main() so the launcher can clean up. It only returns here if nothing is armed to catch it.
extern void doom_exit_hook(int code);
void _exit(int code)                   { doom_exit_hook(code); for (;;) {} }
int _gettimeofday(void *tv, void *tz)  { (void)tv; (void)tz; return 0; }
int _link (const char *a, const char *b){ (void)a; (void)b; errno = EMLINK; return -1; }
int _unlink(const char *a)             { (void)a; errno = ENOENT; return -1; }
int mkdir (const char *p, mode_t m)    { (void)p; (void)m; return 0; }

// newlib's rename() relies on _link/_unlink (stubbed) so it can't move a file. DOOM saves write a
// temp file then rename() it to the real name, so we implement rename as a byte copy through the
// launcher's file callbacks (which flatten paths to the card root and add O_CREAT|O_TRUNC on
// write). Good enough: the destination is created/overwritten; the temp source is left behind.
int rename(const char *oldp, const char *newp) {
    int fi = _open(oldp, 0, 0);          // O_RDONLY
    if (fi < 0) return -1;
    int fo = _open(newp, 1, 0777);       // O_WRONLY -> launcher adds O_CREAT|O_TRUNC
    if (fo < 0) { _close(fi); return -1; }
    char buf[512]; int n, ok = 1;
    while ((n = _read(fi, buf, sizeof buf)) > 0)
        if (_write(fo, buf, n) != n) { ok = 0; break; }
    _close(fi); _close(fo);
    return ok ? 0 : -1;
}

void _init(void){}
void _fini(void){}
