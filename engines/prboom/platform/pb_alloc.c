// Allocator for the PrBoom blob: boundary tags + free list + immediate coalescing over the launcher's arena. The vanilla DOOM blob can use a bump allocator because its zone
// is one big malloc; PrBoom's zone (z_zone.c) calls malloc()/free() for thousands of blocks and PURGES its cache by free()ing, so free() must really give memory back.
// 8-byte aligned. Block = 8-byte header {size|used, size of the previous physical block} + payload. Free blocks keep two list pointers in the payload (min block 24 bytes).
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "doom_chdk_abi.h"
extern doom_cb_t *g_cb;

typedef struct blk { unsigned sz; unsigned psz; } blk_t;              // sz: whole block size incl. header, bit 0 = used
typedef struct fblk { unsigned sz, psz; struct fblk *next, *prev; } fblk_t;
#define USED 1u
#define MINB 24u
#define HDR  8u
static char *g_base = 0, *g_end = 0;
static fblk_t *g_free = 0;
static unsigned g_used_bytes = 0, g_peak = 0;

static unsigned BSZ(blk_t *b) { return b->sz & ~USED; }
static blk_t *NEXT(blk_t *b) { return (blk_t *)((char *)b + BSZ(b)); }
static blk_t *PREV(blk_t *b) { return (blk_t *)((char *)b - b->psz); }
static void fl_remove(fblk_t *f) { if (f->prev) f->prev->next = f->next; else g_free = f->next; if (f->next) f->next->prev = f->prev; }
static void fl_insert(fblk_t *f) { f->prev = 0; f->next = g_free; if (g_free) g_free->prev = f; g_free = f; }

void pb_alloc_init(char *base, unsigned size) {
    char *b = (char *)(((uintptr_t)base + 7u) & ~(uintptr_t)7u);
    unsigned total = (unsigned)(base + size - b) & ~7u;
    blk_t *first, *sentinel;
    g_base = b; g_end = b + total; g_free = 0; g_used_bytes = g_peak = 0;
    first = (blk_t *)b; sentinel = (blk_t *)(g_end - HDR);
    first->sz = total - HDR; first->psz = 0;                           // one big free block ...
    sentinel->sz = HDR | USED; sentinel->psz = first->sz;              // ... and a used end marker so coalescing stops
    fl_insert((fblk_t *)first);
}
unsigned arena_used_kb(void) { return g_used_bytes / 1024u; }
unsigned arena_free_kb(void) { return g_base ? ((unsigned)(g_end - g_base) - g_used_bytes) / 1024u : 0; }
unsigned pb_peak_kb(void) { return g_peak / 1024u; }

void *malloc(size_t n) {
    unsigned need; fblk_t *f; blk_t *b, *nx;
    if (!g_base) pb_alloc_init(g_cb->arena, g_cb->arena_size);
    if (n == 0) n = 1;
    need = ((unsigned)n + HDR + 7u) & ~7u; if (need < MINB) need = MINB;
    for (f = g_free; f; f = f->next) if (BSZ((blk_t *)f) >= need) break;
    if (!f) return 0;
    b = (blk_t *)f; fl_remove(f);
    if (BSZ(b) - need >= MINB) {                                       // split
        blk_t *r = (blk_t *)((char *)b + need);
        r->sz = BSZ(b) - need; r->psz = need;
        nx = NEXT(r); nx->psz = r->sz;
        b->sz = need | USED;
        fl_insert((fblk_t *)r);
    } else b->sz |= USED;
    g_used_bytes += BSZ(b); if (g_used_bytes > g_peak) g_peak = g_used_bytes;
    return (char *)b + HDR;
}
void free(void *p) {
    blk_t *b, *nx, *pv;
    if (!p) return;
    b = (blk_t *)((char *)p - HDR);
    g_used_bytes -= BSZ(b);
    b->sz &= ~USED;
    nx = NEXT(b);
    if (!(nx->sz & USED)) { fl_remove((fblk_t *)nx); b->sz += BSZ(nx); }              // merge with the next free block
    if (b->psz && !(PREV(b)->sz & USED)) { pv = PREV(b); fl_remove((fblk_t *)pv); pv->sz += BSZ(b); b = pv; }   // merge with the previous one
    nx = NEXT(b); nx->psz = BSZ(b);
    fl_insert((fblk_t *)b);
}
void *calloc(size_t a, size_t c) { size_t n = a * c; void *p = malloc(n); if (p) memset(p, 0, n); return p; }
void *realloc(void *p, size_t n) {
    blk_t *b; unsigned have; void *q;
    if (!p) return malloc(n);
    if (n == 0) { free(p); return 0; }
    b = (blk_t *)((char *)p - HDR); have = BSZ(b) - HDR;
    if (n <= have) return p;                                                         // (never shrinks the block: simple and safe)
    q = malloc(n);
    if (q) { memcpy(q, p, have); free(p); }
    return q;
}
void *_malloc_r(void *r, size_t n)               { (void)r; return malloc(n); }
void  _free_r(void *r, void *p)                  { (void)r; free(p); }
void *_calloc_r(void *r, size_t a, size_t c)     { (void)r; return calloc(a, c); }
void *_realloc_r(void *r, void *p, size_t n)     { (void)r; return realloc(p, n); }
void *_sbrk(int incr) { (void)incr; return (void *)-1; }                        // nothing may grow the heap behind our back

/* newlib's stat() -> _stat; only d_main.c's "-dir"-style arg check uses it. No directories to test on the camera. */
int _stat(const char *path, void *st) { (void)path; (void)st; return -1; }
