// Host test of platform/pb_alloc.c: a random malloc/free/realloc storm over a 1 MB arena with canaries, then everything freed -> one single free block again.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doom_chdk_abi.h"
doom_cb_t *g_cb;
void pb_alloc_init(char *, unsigned);
unsigned arena_free_kb(void), arena_used_kb(void);




void *my_malloc(size_t); void my_free(void *); void *my_calloc(size_t, size_t); void *my_realloc(void *, size_t);
int main(void) {
    static char arena[1 << 20] __attribute__((aligned(8)));
    doom_cb_t cb; void *ptr[2000]; unsigned sz[2000]; int i, it, bad = 0; unsigned seed = 12345;
    memset(&cb, 0, sizeof cb); cb.arena = arena; cb.arena_size = sizeof arena; g_cb = &cb;
    pb_alloc_init(arena, sizeof arena);
    memset(ptr, 0, sizeof ptr);
    for (it = 0; it < 400000; it++) {
        seed = seed * 1664525u + 1013904223u; i = (seed >> 8) % 2000;
        if (ptr[i]) {
            unsigned char *p = ptr[i]; unsigned k;
            for (k = 0; k < sz[i]; k++) if (p[k] != (unsigned char)(i + k)) { bad++; break; }       // contents intact?
            if ((seed >> 4) % 3 == 0) {                                                             // realloc to a new size
                unsigned n = 1 + (seed >> 12) % 3000; unsigned char *q = my_realloc(p, n);
                if (q) { unsigned keep = n < sz[i] ? n : sz[i]; for (k = 0; k < keep; k++) if (q[k] != (unsigned char)(i + k)) { bad++; break; }
                         for (k = 0; k < n; k++) q[k] = (unsigned char)(i + k); ptr[i] = q; sz[i] = n; }
            } else { my_free(p); ptr[i] = 0; }
        } else {
            unsigned n = 1 + (seed >> 12) % ((seed & 1) ? 400 : 6000); unsigned char *p = my_malloc(n);
            if (p) { unsigned k; for (k = 0; k < n; k++) p[k] = (unsigned char)(i + k); ptr[i] = p; sz[i] = n; }
        }
    }
    for (i = 0; i < 2000; i++) if (ptr[i]) { unsigned char *p = ptr[i]; unsigned k; for (k = 0; k < sz[i]; k++) if (p[k] != (unsigned char)(i + k)) { bad++; break; } my_free(p); }
    printf("after freeing everything: used %u KB, free %u KB of 1024; corrupted blocks: %d\n", arena_used_kb(), arena_free_kb(), bad);
    { void *big = my_malloc(1024 * 1024 - 64); printf("one block of ~1 MB again: %s (everything coalesced)\n", big ? "OK" : "FAILED"); if (!big) bad++; }
    printf(bad ? "ALLOC TEST FAILED\n" : "ALLOC TEST PASSED\n"); return bad != 0;
}
