// PC test of doom_runguard.h: the file-handle bookkeeping around an engine run, the A/DOOMRAM.CFG parser and the private-stack measuring.
//   gcc -fsanitize=address,undefined -o runguard_test launcher/tests/runguard_test.c && ./runguard_test
#include <stdio.h>
#include <string.h>

// ---- a fake file system layer: the header calls close() and nothing else ----
static int next_fd = 10, open_set[200], n_open = 0, n_close_ok = 0, n_close_bad = 0;
static int fake_open(void) { int fd = next_fd++; open_set[n_open++] = fd; return fd; }
static int close(int fd) { int i; for (i = 0; i < n_open; i++) if (open_set[i] == fd) { open_set[i] = open_set[--n_open]; n_close_ok++; return 0; } n_close_bad++; return -1; }
#include "../modules/games/doom_runguard.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("   [FAIL] "); printf(__VA_ARGS__); printf("\n"); fails++; } else { printf("   [ ok ] "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    int i, lk;
    printf("T1 file handles: what the engine leaves open is closed when it returns\n");
    fdt_reset();
    { int a = fdt_open(fake_open()), b = fdt_open(fake_open()), c = fdt_open(fake_open()), d = fdt_open(fake_open());
      (void)a; (void)b; (void)d;
      fdt_close(c);                                                       // the engine closes one itself
      CHECK(n_open == 3 && g_nofd == 3, "3 handles open and tracked after one close (%d / %d)", n_open, g_nofd);
      lk = close_leaked();
      CHECK(lk == 3 && n_open == 0 && g_nofd == 0 && n_close_bad == 0, "close_leaked closed exactly the 3 leftovers, no double close (lk=%d bad=%d)", lk, n_close_bad);
      CHECK(g_fd_max == 4, "the most that were open at the same time: %d", g_fd_max); }

    printf("T2 20 games in a row, each leaving 4 handles (what the log of the real camera showed)\n");
    for (i = 0; i < 20; i++) { fdt_reset(); fdt_open(fake_open()); fdt_open(fake_open()); fdt_open(fake_open()); fdt_open(fake_open()); close_leaked(); }
    CHECK(n_open == 0, "nothing stays open in the firmware's table (84 slots): %d open (without the fix: 80, i.e. the table would be full)", n_open);

    printf("T3 edge cases\n");
    fdt_reset(); CHECK(fdt_open(-1) == -1 && g_nofd == 0, "a failed open() is not tracked");
    { int fd = fdt_open(fake_open()); fdt_close(fd); CHECK(fdt_close(fd) == -1 && g_nofd == 0 && n_close_bad == 1, "closing the same handle twice does not corrupt the table"); }
    fdt_reset(); for (i = 0; i < FD_TRACK + 5; i++) fdt_open(fake_open());
    CHECK(g_nofd == FD_TRACK && g_fd_untracked == 5, "more handles than the table holds: %d tracked, %d counted as untracked, no overrun", g_nofd, g_fd_untracked);
    close_leaked(); while (n_open) close(open_set[0]);
    CHECK(close_leaked() == 0, "close_leaked on an empty table returns 0");

    printf("T4 A/DOOMRAM.CFG\n");
    { static const struct { const char *s; unsigned mb; } T[] = {
        {"16", 16}, {"16\r\n", 16}, {"16\n", 16}, {"8", 8}, {"23", 23}, {"24", 24}, {"40", 40}, {"0016", 16},
        {"7", 8}, {"41", 8}, {"48", 8}, {"0", 8}, {"abc", 8}, {"", 8}, {"-5", 8}, {" 16", 8}, {"12345", 8}, {"1e1", 8} };
      for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
          unsigned got = ramcfg_parse(T[i].s, (int)strlen(T[i].s), 8u << 20) >> 20;
          CHECK(got == T[i].mb, "\"%s\" -> %u MB (expected %u)", T[i].s[0] == '\r' ? "\\r" : T[i].s, got, T[i].mb);
      }
      CHECK(ramcfg_parse("16", -1, 8u << 20) == (8u << 20), "a failed read (r = -1) gives the default");
      CHECK(ramcfg_parse("99999999", 8, 8u << 20) == (8u << 20), "digits beyond the 4 read cannot overflow into a valid number"); }

    printf("T5 private stack: painting and measuring\n");
    { static unsigned st[4096];                                           // 16 KB stack, grows down from st + 4096
      volatile unsigned int *base = st, *top = st + 4096;
      stk_paint(base, top);
      CHECK(stk_deepest(base, top) == 0, "untouched stack: 0 bytes used");
      for (i = 0; i < 250; i++) top[-1 - i] = 0x12340000u + i;           // the engine used 1000 bytes
      CHECK(stk_deepest(base, top) == 1000, "1000 bytes written at the top: measured %d", stk_deepest(base, top));
      for (i = 250; i < 4096; i++) top[-1 - i] = 0x55u;                  // everything
      CHECK(stk_deepest(base, top) == 16384, "the whole stack used: measured %d (= overflow of the private stack)", stk_deepest(base, top));
      stk_paint(base, top); st[100] = STK_PAINT; top[-1] = 7;            // the pattern word itself written deep down does not hide the real depth
      CHECK(stk_deepest(base, top) == 4, "only the top word changed: %d", stk_deepest(base, top));
      stk_paint(base, top); st[3000] = 1;                                // a stray write far from the top: depth is measured to the LOWEST changed word
      CHECK(stk_deepest(base, top) == (4096 - 3000) * 4, "a changed word 3000 words from the start: %d bytes", stk_deepest(base, top)); }

    printf(fails ? "\nRUNGUARD TEST FAILED (%d)\n" : "\nALL RUNGUARD TESTS PASSED (0 failing)\n", fails);
    return fails != 0;
}
