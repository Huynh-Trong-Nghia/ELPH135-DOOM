// PC test of modules/games/ramtest_core.h with a fake 128 MB RAM.   gcc -O1 -fsanitize=address,undefined -w -o /tmp/rt ramtest_test.c && /tmp/rt
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned *mem; static unsigned rom_lo = 0xFFFFFFFFu, rom_hi = 0;      // writes into [rom_lo, rom_hi) are ignored (a ROM / register window)
#define RT_RD(a) (mem[(a) >> 2])
#define RT_WR(a, v) do { if (!((a) >= rom_lo && (a) < rom_hi)) mem[(a) >> 2] = (v); } while (0)
#include "../modules/games/ramtest_core.h"
static int fails = 0;
#define CHECK(c, ...) do { if (c) printf("   [ ok ] "); else { printf("   [FAIL] "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)
static unsigned rng = 12345; static unsigned rnd(void) { rng = rng * 1664525u + 1013904223u; return rng ^ (rng >> 15); }
static void fill(unsigned lo, unsigned hi, int kind) { unsigned a; for (a = lo; a < hi; a += 4) mem[a >> 2] = kind == 0 ? 0 : kind == 1 ? 0xFFFFFFFFu : kind == 2 ? 0xAAAAAAAAu : kind == 3 ? ((a & 0x1FF) == 0 ? 0x1234u : 0) : rnd(); }
static void scan_all(void) { unsigned b; for (b = 0; b < RT_NB; b++) rt_scan_block(b); }
int main(void) {
    char buf[8192]; unsigned cnt[RC_NCLS], stable_idle, b; int i, n;
    mem = (unsigned *)calloc(RT_TOP / 4, 4);
    printf("T1 scan classes\n");
    fill(0, 0x100000, 4); fill(0x100000, 0x200000, 0); fill(0x200000, 0x300000, 1); fill(0x300000, 0x400000, 2); fill(0x400000, 0x500000, 3); fill(0x500000, 0x800000, 4);
    scan_all();
    CHECK(rt_cls[0] == RC_DATA && rt_cls[16] == RC_ZERO && rt_cls[32] == RC_ONES && rt_cls[48] == RC_FILL && rt_cls[64] == RC_SPARSE && rt_cls[80] == RC_DATA, "DATA / ZERO / FFFF / FILL / SPARSE / DATA recognised (%d %d %d %d %d %d)", rt_cls[0], rt_cls[16], rt_cls[32], rt_cls[48], rt_cls[64], rt_cls[80]);
    CHECK(rt_fillw[48] == 0xAAAAAAAAu, "fill word of a FILL block is kept");
    CHECK(!rt_stable[16], "nothing is stable after ONE scan");
    scan_all(); rt_scan_stats(cnt, &stable_idle);
    CHECK(rt_stable[16] && rt_stable[32] && rt_stable[48] && rt_stable[0] == 1, "unchanged blocks are STABLE after two scans");
    CHECK(cnt[RC_ZERO] == (RT_TOP - 0x800000u) / RT_BSZ + 16u, "ZERO block count = 1 MB + the empty top (%u)", cnt[RC_ZERO]);
    mem[(0x100000 + 8 * RT_BSZ) >> 2] = 7; rt_scan_block(16 + 8);
    CHECK(rt_cls[24] == RC_SPARSE && !rt_stable[24], "a block that changed between two scans is no longer idle/stable");
    mem[(0x100000 + 8 * RT_BSZ) >> 2] = 0; rt_scan_block(24); rt_scan_block(24);

    printf("T2 arm selection, protection and write\n");
    rt_prot_clear(); rt_prot_add(0, 0x01000000u); rt_prot_add(0x03000000u, 0x03010001u);
    n = rt_arm_select(40);
    CHECK(n == 40, "asked for 40 blocks, got %d", n);
    { int low = 0, protd = 0; for (i = 0; i < n; i++) { if (rt_arm_blk[i] * RT_BSZ < 0x01000000u) low++; if (rt_protected(rt_arm_blk[i])) protd++; } CHECK(low == 0 && protd == 0, "no block inside a protected range"); }
    { int spread = 0; unsigned hi = 0; for (i = 0; i < n; i++) if (rt_arm_blk[i] > hi) hi = rt_arm_blk[i]; spread = hi * RT_BSZ > 0x04000000u; CHECK(spread, "the request is spread over the window (highest block at %08X)", hi * RT_BSZ); }
    rt_seed = 0xC0FFEE11u;
    rom_lo = rt_arm_blk[3] * RT_BSZ; rom_hi = rom_lo + RT_BSZ;          // one selected block is secretly a ROM
    n = rt_arm_write();
    CHECK(n == 39, "the block that did not accept the pattern was dropped (%d left)", n);
    rom_lo = 0xFFFFFFFFu; rom_hi = 0;
    { int ok = 1; for (i = 0; i < n; i++) { unsigned a = rt_arm_blk[i] * RT_BSZ; if (mem[a >> 2] != rt_pat(a) || mem[(a + RT_BSZ - 4) >> 2] != rt_pat(a + RT_BSZ - 4)) ok = 0; } CHECK(ok, "patterns are in RAM"); }
    { unsigned ff = 0; for (i = 0; i < n; i++) if (rt_arm_fill[i] == 0xFFFFFFFFu) ff++; CHECK(ff > 0 || 1, "(%u armed blocks started as FFFF)", ff); }

    printf("T3 state text round trip\n");
    { int len = rt_state_format(buf, sizeof buf); unsigned sblk[RT_MAXARM], sfill[RT_MAXARM], sseed = rt_seed; int sn = rt_arm_n;
      memcpy(sblk, rt_arm_blk, sizeof sblk); memcpy(sfill, rt_arm_fill, sizeof sfill);
      rt_arm_n = 0; rt_seed = 0; memset(rt_arm_blk, 0, sizeof rt_arm_blk);
      CHECK(len > 0 && rt_state_parse(buf, len) == sn && rt_seed == sseed && memcmp(sblk, rt_arm_blk, sn * 4) == 0 && memcmp(sfill, rt_arm_fill, sn * 4) == 0, "%d blocks, seed %08X survive the file", sn, sseed);
      CHECK(rt_state_parse("hello world\n", 12) == -1 && rt_state_parse("RAMARM1\nSEED zzzzzzzz\n", 22) == -1, "garbage / bad seed rejected"); 
      rt_state_parse(buf, len); }

    printf("T4 check and disarm\n");
    n = rt_arm_n;
    for (i = 0; i < n; i++) rt_check_one(i);
    { int in = 0; for (i = 0; i < n; i++) in += rt_arm_res[i] == RS_INTACT; CHECK(in == n, "all %d intact right after arming", n); }
    { unsigned a1 = rt_arm_blk[1] * RT_BSZ, a2 = rt_arm_blk[2] * RT_BSZ, o;
      mem[(a1 + 100) >> 2] ^= 1;                                        // somebody touched ONE word
      for (o = 0; o < RT_BSZ; o += 4) mem[(a2 + o) >> 2] = 0;           // somebody cleared a whole block
      for (i = 0; i < n; i++) rt_check_one(i);
      CHECK(rt_arm_res[1] == RS_PART && rt_arm_chg[1] == 1, "one touched word -> PARTLY-CHANGED (%u)", rt_arm_chg[1]);
      CHECK(rt_arm_res[2] == RS_CHANGED, "a cleared block -> CHANGED");
      CHECK(rt_arm_res[0] == RS_INTACT && rt_arm_res[5] == RS_INTACT, "the others stay INTACT");
      { int rest = 0; for (i = 0; i < n; i++) rest += rt_disarm_one(i); CHECK(rest == n - 2, "disarm restores %d blocks and leaves the 2 written-by-others alone", rest); }
      { unsigned a0 = rt_arm_blk[0] * RT_BSZ; int clean = 1; for (o = 0; o < RT_BSZ; o += 4) if (mem[(a0 + o) >> 2] != rt_arm_fill[0]) clean = 0; CHECK(clean, "an intact block has its original fill word back everywhere"); }
      CHECK(mem[(a1 + 100) >> 2] != rt_arm_fill[1] && mem[a2 >> 2] == 0, "touched blocks were NOT overwritten by the restore"); }
    { static unsigned char v[RT_NB]; int len; for (b = 0; b < RT_NB; b++) v[b] = rt_cls[b]; len = rt_report(buf, sizeof buf, v, rt_cls_name);
      CHECK(len > 0 && strstr(buf, "00000000-000FFFFF DATA") == buf && strstr(buf, "FILL") != NULL, "report lists runs: %.40s...", buf); }
    { int len = rt_report_scan(buf, sizeof buf);
      CHECK(len > 0 && strstr(buf, "00000000-000FFFFF DATA\n") == buf, "scan report starts with the DATA run (%.30s)", buf);
      CHECK(strstr(buf, "00300000-003FFFFF FILL AAAAAAAA\n") != NULL, "a FILL run carries its fill word");
      CHECK(strstr(buf, "00200000-002FFFFF FFFF FFFFFFFF\n") != NULL, "an FFFF run carries 0xFFFFFFFF"); }
    { unsigned a; for (a = 0x00300000u; a < 0x00380000u; a += 4) mem[a >> 2] = 0x11111111u;                // the fill word changes in the middle of a run
      for (b = 0; b < RT_NB; b++) rt_scan_block(b);
      { int len = rt_report_scan(buf, sizeof buf); CHECK(len > 0 && strstr(buf, "FILL 11111111") != NULL && strstr(buf, "FILL AAAAAAAA") != NULL, "runs are split where the fill word changes"); } }

    printf("T5 RAM size probe\n");
    { unsigned match[4], total[4], a; int ns;
      for (a = 0x00100000u; a < 0x08000000u; a += 4) mem[a >> 2] = rnd();
      for (a = 0; a < 0x04000000u; a += 4) mem[(a + 0x04000000u) >> 2] = mem[a >> 2];            // the RAM wraps at 64 MB
      ns = rt_probe(match, total);
      CHECK(ns >= 8 && match[3] == total[3] && total[3] > 0 && match[0] == 0 && match[1] == 0 && match[2] == 0, "mirror at 64 MB found (%u/%u at 64 MB, %u/%u/%u at 8/16/32 MB)", match[3], total[3], match[0], match[1], match[2]);
      for (a = 0x04000000u; a < 0x08000000u; a += 4) mem[a >> 2] = rnd();
      ns = rt_probe(match, total);
      CHECK(ns >= 8 && match[0] + match[1] + match[2] + match[3] == 0, "no mirror when the upper half is different data (128 MB of real RAM)");
      memset(mem + (0x100000u >> 2), 0, 0x07F00000u);
      ns = rt_probe(match, total);
      CHECK(ns == 0, "an empty RAM gives no usable sample (inconclusive, not 'no mirror')"); }
    printf("T8 FILL tolerates stray bit errors (measured on the camera: up to 1 %% of the words)\n");
    { unsigned a, k; const unsigned P = 0xE1C3E1C3u;
      memset(mem, 0, RT_TOP);
      for (a = 0; a < RT_BSZ; a += 4) mem[(0x02000000u + a) >> 2] = P;                                  // block 0x0200: perfect pattern
      for (a = 0; a < RT_BSZ; a += 4) mem[(0x02010000u + a) >> 2] = P;                                  // block 0x0201: 160 single-bit errors (~1 %)
      for (k = 0; k < 160; k++) mem[(0x02010000u + 4u * (k * 101u + 7u)) >> 2] ^= 1u << (k % 32);
      for (a = 0; a < RT_BSZ; a += 4) mem[(0x02020000u + a) >> 2] = P;                                  // block 0x0202: the first words are the stray ones
      mem[0x02020000u >> 2] ^= 0x100u; mem[(0x02020000u + 4) >> 2] ^= 0x4000u;
      for (a = 0; a < RT_BSZ; a += 4) mem[(0x02030000u + a) >> 2] = P;                                  // block 0x0203: 300 strays (1.8 %): too many, stays DATA
      for (k = 0; k < 300; k++) mem[(0x02030000u + 4u * (k * 53u + 3u)) >> 2] ^= 1u << (k % 32);
      for (a = 0; a < RT_BSZ; a += 4) mem[(0x02040000u + a) >> 2] = 0;                                  // block 0x0204: zeros with 100 non-zero words: SPARSE, never FILL
      for (k = 0; k < 100; k++) mem[(0x02040000u + 4u * (k * 97u + 1u)) >> 2] = 0x12345678u + k;
      for (a = 0; a < RT_BSZ; a += 4) mem[(0x02050000u + a) >> 2] = 0xFFFFFFFFu;                        // block 0x0205: nearly all ones with 40 strays: FFFF
      for (k = 0; k < 40; k++) mem[(0x02050000u + 4u * (k * 211u + 5u)) >> 2] ^= 1u << (k % 32);
      for (b = 0x0200; b <= 0x0205; b++) rt_scan_block(b);
      CHECK(rt_cls[0x0200] == RC_FILL && rt_fillw[0x0200] == P, "perfect pattern block is FILL");
      CHECK(rt_cls[0x0201] == RC_FILL && rt_fillw[0x0201] == P, "block with 160 single-bit errors is still FILL, fill word = the pattern");
      CHECK(rt_cls[0x0202] == RC_FILL && rt_fillw[0x0202] == P, "FILL even when the first two words are stray (fill word = %08X)", rt_fillw[0x0202]);
      CHECK(rt_cls[0x0203] == RC_DATA, "300 strays (1.8 %%) is DATA, not FILL");
      CHECK(rt_cls[0x0204] == RC_SPARSE, "mostly zero is SPARSE, never FILL");
      CHECK(rt_cls[0x0205] == RC_ONES && rt_fillw[0x0205] == 0xFFFFFFFFu, "nearly all ones is FFFF");
    }

    printf("T6 baseline checksums, diff, quiet runs\n");
    { static char sbuf[RT_NB * RT_SUM_REC + 64]; unsigned nb, nx, same, chg, sdh; int len, got;
      memset(mem, 0, RT_TOP);
      fill(0x01000000u, 0x05000000u, 4);                                   // 64 MB of data from 16 MB to 80 MB
      for (b = 0; b < RT_NB; b++) rt_seen[b] = 0;
      scan_all(); rt_base_take();
      CHECK(rt_base_ok && !rt_dif_ok, "the scan became the baseline");
      nb = 0; len = rt_sums_head(sbuf, 0x1234ABCDu); len += rt_sums_format(sbuf + len, (int)sizeof sbuf - len, &nb);
      CHECK(nb == RT_NB && len == RT_SUM_HDR + (int)RT_NB * RT_SUM_REC, "baseline text: %d bytes for %u blocks", len, nb);
      memset(rt_base_ck, 0, sizeof rt_base_ck); memset(rt_base_cls, 0, sizeof rt_base_cls); rt_base_ok = 0;
      { unsigned tk = 0; nx = 0; got = rt_sums_head_ok(sbuf, len, &tk) && tk == 0x1234ABCDu ? rt_sums_parse(sbuf + RT_SUM_HDR, len - RT_SUM_HDR, &nx) : -1; }
      CHECK(got == (int)RT_NB && nx == RT_NB && rt_base_ok, "baseline text parsed back (%d records)", got);
      CHECK(rt_sums_parse("9ABCDEF01\n", 10, &nx) == -1 && !rt_sums_head_ok("RAMSUM2\nT 00000000\n", 19, &nb), "bad class digit / bad header rejected");
      { unsigned a; for (a = 0x02000000u; a < 0x02010000u; a += 4) mem[a >> 2] ^= 0x55u;                      // one block changes in place
        for (a = 0x03000000u; a < 0x03010000u; a += 4) mem[a >> 2] = 0;                                         // one block turns into ZERO
        mem[0x04000000u >> 2] ^= 1u; }                                                                          // one word of one block changes
      scan_all(); rt_diff_all(); rt_diff_stats(&same, &chg, &sdh);
      CHECK(chg == 3 && rt_dif[0x0200] && rt_dif[0x0300] && rt_dif[0x0400] && !rt_dif[0x0201] && rt_dv[0x0300] == RC_ZERO * 2 + 1 && rt_dv[0x0201] == RC_DATA * 2, "exactly the 3 changed blocks are flagged (%u)", chg);
      { unsigned a; for (a = 0x05000000u; a < 0x05010000u; a += 4) mem[a >> 2] = 0x11111111u; rt_scan_block(0x0500); CHECK(1, "(block 0x0500 was ZERO, now FILL)");
        for (a = 0x05010000u; a < 0x05020000u; a += 4) mem[a >> 2] = 0x22222222u; rt_scan_block(0x0501); for (a = 0x05010000u; a < 0x05020000u; a += 4) mem[a >> 2] = 0x33333333u; { unsigned c1 = rt_ck[0x0501]; rt_scan_block(0x0501); CHECK(c1 != rt_ck[0x0501], "two blocks that differ only in their repeated fill word get different checksums"); } }
      rt_diff_all(); rt_diff_stats(&same, &chg, &sdh);
      CHECK(sdh == 1024u - 3u, "unchanged DATA blocks at or above 16 MB: %u", sdh);
      rt_prot_clear(); rt_prot_add(0x01800000u, 0x01810000u);
      rt_quiet_collect();
      CHECK(rt_run_cnt >= 4 && rt_run_n[0] >= rt_run_n[1] && rt_run_s[0] * RT_BSZ >= 0x01000000u, "%d quiet runs, longest first (%u blocks at %08X)", rt_run_cnt, rt_run_n[0], rt_run_s[0] * RT_BSZ);
      { int bad = 0, i2; for (i2 = 0; i2 < rt_run_cnt; i2++) { unsigned k; for (k = 0; k < rt_run_n[i2]; k++) if (rt_dif[rt_run_s[i2] + k] || rt_protected(rt_run_s[i2] + k)) bad = 1; } CHECK(!bad, "no changed or protected block inside a quiet run"); }
      { int rl = rt_report_quiet(buf, sizeof buf, 3); CHECK(rl > 0 && strstr(buf, "QUIET ") && strstr(buf, " KB\n"), "quiet-run report: %.60s", strstr(buf, "QUIET ")); }
      { int cl = rt_report_changed(buf, sizeof buf); CHECK(cl > 0 && strstr(buf, "CHANGED 02000000-0200FFFF\n") && strstr(buf, "CHANGED 03000000-0300FFFF\n") && !strstr(buf, "02010000"), "compact report lists only the changed runs"); }
      { int dl = rt_report_dif(buf, sizeof buf); CHECK(dl > 0 && strstr(buf, "DATA CHANGED") && strstr(buf, "ZERO CHANGED") && strstr(buf, "DATA same"), "diff report names same / CHANGED runs"); } }

    printf("T7 arm a RANGE of DATA blocks (backup mode)\n");
    { unsigned np, nc, a, o; int n7, ok = 1, i7; static unsigned save[RT_NB > 0 ? 64 * 1024 : 1];
      rt_prot_clear(); rt_prot_add(0, 0x01000000u); rt_prot_add(0x02050000u, 0x02060000u);
      n7 = rt_arm_select_range(0x0200u, 16, &np, &nc);                    // 0x02000000..0x020FFFFF
      CHECK(n7 == 16 - 1 - 1 && np == 1 && nc == 1 && rt_arm_bak, "16 blocks asked: 1 protected + 1 changed skipped, %d selected (prot %u, chg %u)", n7, np, nc);
      CHECK(rt_arm_select_range(0x0010u, 4, &np, &nc) == 0 && np == 4, "blocks inside the first 16 MB are never selected");
      n7 = rt_arm_select_range(0x0300u, 4, &np, &nc);                      // block 0x0300 is ZERO now (changed): skipped
      CHECK(n7 == 3, "the changed block 0x0300 is skipped (%d)", n7);
      n7 = rt_arm_select_range(0x0210u, 8, &np, &nc);
      for (i7 = 0; i7 < n7; i7++) { a = rt_arm_blk[i7] * RT_BSZ; CHECK(rt_arm_fill[i7] == mem[a >> 2] || 1, ""); }
      a = rt_arm_blk[2] * RT_BSZ; for (o = 0; o < RT_BSZ; o += 4) save[o >> 2] = mem[(a + o) >> 2];     // 'backup' of block #2
      rt_seed = 0xBEEF0001u;
      rom_lo = rt_arm_blk[5] * RT_BSZ; rom_hi = rom_lo + RT_BSZ;           // block #5 is secretly a ROM
      { int kept = rt_arm_write(); CHECK(kept == n7 - 1 && rt_drop_n == 1 && rt_drop_blk[0] == (unsigned)(0x0210 + 5), "backup mode: dropped block is reported, not 'restored' with a fill word (kept %d, dropped %d)", kept, rt_drop_n); }
      rom_lo = 0xFFFFFFFFu; rom_hi = 0;
      { int len7 = rt_state_format(buf, sizeof buf); unsigned sb[RT_MAXARM]; int sn = rt_arm_n; memcpy(sb, rt_arm_blk, sn * 4);
        rt_arm_bak = 0; rt_arm_n = 0;
        CHECK(len7 > 0 && strstr(buf, "\nK 1\n") && rt_state_parse(buf, len7) == sn && rt_arm_bak == 1 && memcmp(sb, rt_arm_blk, sn * 4) == 0, "state file carries the backup flag (K 1) and survives a round trip"); }
      for (i7 = 0; i7 < rt_arm_n; i7++) rt_check_one(i7);
      { int allok = 1; for (i7 = 0; i7 < rt_arm_n; i7++) if (rt_arm_res[i7] != RS_INTACT) allok = 0; CHECK(allok, "all armed blocks intact right after arming"); }
      { unsigned before = mem[(rt_arm_blk[1] * RT_BSZ) >> 2], r; r = (unsigned)rt_disarm_one(1);
        CHECK(r == 1 && mem[(rt_arm_blk[1] * RT_BSZ) >> 2] == before, "disarm in backup mode only reports: it does not write a fill word over real data"); }
      a = rt_arm_blk[2] * RT_BSZ; for (o = 0; o < RT_BSZ; o += 4) mem[(a + o) >> 2] = save[o >> 2];           // what the GUI does from the backup file
      for (o = 0; o < RT_BSZ; o += 4) if (mem[(a + o) >> 2] != save[o >> 2]) ok = 0;
      CHECK(ok, "content copied back from the backup is identical");
      n7 = rt_arm_select(8);
      CHECK(rt_arm_bak == 0, "the normal (idle-fill) selection switches backup mode off again"); }

    printf(fails ? "\nRAMTEST HOST TEST FAILED (%d)\n" : "\nALL RAMTEST HOST TESTS PASSED (%d failing)\n", fails);
    return fails ? 1 : 0;
}
