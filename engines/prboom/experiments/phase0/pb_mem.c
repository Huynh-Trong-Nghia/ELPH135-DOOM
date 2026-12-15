// ---- memory accounting: every malloc/free of the engine goes through here ----
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
extern unsigned long pb_frames_count;
static size_t g_live, g_peak, g_cnt;
void *__real_malloc(size_t); void __real_free(void *); void *__real_realloc(void *, size_t); void *__real_calloc(size_t, size_t);
static size_t g_cap = 0; 
void *__wrap_malloc(size_t n) { size_t *p; if (!g_cap) { const char *e = getenv("PB_CAP_KB"); g_cap = e ? (size_t)atol(e) * 1024 : (size_t)-1; } if (g_live + n > g_cap) return 0; if (n >= 65536 && getenv("PB_TRACE")) fprintf(stderr, "[BIG] %zu KB (live %zu KB)\n", n / 1024, g_live / 1024); p = __real_malloc(n + 16); if (!p) return 0; p[0] = n; g_live += n; g_cnt++; if (g_live > g_peak) g_peak = g_live; return (char *)p + 16; }
void __wrap_free(void *q) { size_t *p; if (!q) return; p = (size_t *)((char *)q - 16); g_live -= p[0]; __real_free(p); }
void *__wrap_calloc(size_t a, size_t b) { void *r = __wrap_malloc(a * b); if (r) memset(r, 0, a * b); return r; }
void *__wrap_realloc(void *q, size_t n) { void *r; size_t old = 0; if (q) old = ((size_t *)((char *)q - 16))[0]; if (!n) { __wrap_free(q); return 0; } r = __wrap_malloc(n); if (r && q) { memcpy(r, q, old < n ? old : n); __wrap_free(q); } return r; }
extern void Z_PBStats(void);
void pb_report(void) { Z_PBStats(); struct mallinfo2 mi = mallinfo2(); fprintf(stderr, "[PB] frames %lu: heap live %zu KB, PEAK %zu KB (%zu allocations)\n", pb_frames_count, g_live / 1024, g_peak / 1024, g_cnt); }
