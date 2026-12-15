// ramtest_core.h - the logic of the RAM MAP tool (modules/games/gui_ramtest.c), free of any camera API so it can be tested on a PC (launcher/tests/ramtest_test.c).
//
// The includer must define, BEFORE including this file:
//   RT_RD(a)     read the 32-bit word at byte address a (a is inside 0..RT_TOP, word aligned)         [camera: uncached alias, a | 0x40000000]
//   RT_WR(a,v)   write it                                                                              [camera: same alias]
// and may define RT_TOP (size of the RAM window in bytes, default 128 MB = CHDK MAXRAMADDR 0x07FFFFFF of this camera).
//
// WHAT IT CAN AND CANNOT TELL: a read/write test can only show that an address is RAM. "In use or not" is inferred:
//   * SCAN (read only): every 64 KB block is classified - all 0x00000000 / all 0xFFFFFFFF / one repeated word / (almost) all zero / real data.
//     Blocks that look idle AND did not change between two scans are STABLE.
//   * CANARIES (writes): idle-looking, stable blocks outside the protected ranges get a known pattern. If the camera later uses a block (another mode, a shot, a video)
//     it overwrites the pattern; CHECK reports which blocks survived. Survivors are "never touched by anything you did" - not a guarantee that Canon will never use them.
//   * DISARM puts the original fill word back in every block that is still intact and leaves alone every block somebody else has written to.
#ifndef RAMTEST_CORE_H
#define RAMTEST_CORE_H

#ifndef RT_TOP
#define RT_TOP   0x08000000u
#endif
#define RT_BSZ   0x10000u                       // block size: 64 KB
#define RT_NB    (RT_TOP / RT_BSZ)              // 2048 blocks for 128 MB
#define RT_WORDS (RT_BSZ / 4u)
#define RT_MAXARM 512                           // at most 512 blocks (32 MB) armed at once
#define RT_MAXPROT 12

enum { RC_ZERO = 0, RC_ONES, RC_FILL, RC_SPARSE, RC_DATA, RC_NCLS };                       // scan classes
enum { RS_INTACT = 0, RS_PART, RS_CHANGED, RS_NCHK };                                      // check results
static const char *const rt_cls_name[RC_NCLS] = { "ZERO", "FFFF", "FILL", "SPARSE", "DATA" };
static const char *const rt_chk_name[RS_NCHK] = { "INTACT", "PARTLY-CHANGED", "CHANGED" };

static unsigned char rt_cls[RT_NB];             // class of each block (valid after a scan)
static unsigned char rt_seen[RT_NB], rt_stable[RT_NB];
static unsigned rt_ck[RT_NB];                   // checksum of each block (to see changes between two scans)
static unsigned rt_fillw[RT_NB];                // first word of the block (the fill word for ZERO/FFFF/FILL blocks)

static unsigned rt_seed;
static unsigned rt_arm_blk[RT_MAXARM], rt_arm_fill[RT_MAXARM];
static unsigned char rt_arm_res[RT_MAXARM];     // RS_* after rt_check()
static unsigned rt_arm_chg[RT_MAXARM];          // changed words after rt_check()
static int rt_arm_n;
static int rt_arm_bak;                          // 1 = the blocks were NOT idle fill: their original content is saved on the card and Disarm restores it from there
static unsigned rt_drop_blk[RT_MAXARM];         // blocks that did not accept the pattern (backup mode: the caller restores them from the backup)
static int rt_drop_n;

static unsigned rt_prot_lo[RT_MAXPROT], rt_prot_hi[RT_MAXPROT];
static int rt_prot_n;

static void rt_prot_clear(void) { rt_prot_n = 0; }
static void rt_prot_add(unsigned lo, unsigned hi) { if (rt_prot_n < RT_MAXPROT && hi > lo) { rt_prot_lo[rt_prot_n] = lo; rt_prot_hi[rt_prot_n] = hi; rt_prot_n++; } }
static int  rt_protected(unsigned blk) {        // 1 when any byte of the block lies in a protected range
    unsigned a = blk * RT_BSZ, e = a + RT_BSZ;
    int i;
    for (i = 0; i < rt_prot_n; i++) if (a < rt_prot_hi[i] && e > rt_prot_lo[i]) return 1;
    return 0;
}

// ---- scan ----
static int rt_scan_block(unsigned b) {
    unsigned a = b * RT_BSZ, i, w, first, nzero = 0, nsame = 0, ck = 0, old = rt_ck[b];
    unsigned p1 = 0, p2 = 0, n1 = 0, n2 = 0, dom, domn;          // the two next distinct words after 'first' and how often each occurs: finds a dominant word even when 'first' is a stray one
    int c;
    first = RT_RD(a);
    for (i = 0; i < RT_BSZ; i += 4) {
        w = RT_RD(a + i);
        if (w == 0) nzero++;
        if (w == first) nsame++;
        else if (n1 && w == p1) n1++;
        else if (!n1) { p1 = w; n1 = 1; }
        else if (n2 && w == p2) n2++;
        else if (!n2) { p2 = w; n2 = 1; }
        ck = (ck ^ w) * 0x9E3779B1u; ck = (ck << 13) | (ck >> 19);        // (the old rol5-xor cancelled to 0 for ANY block filled with one repeated word, so a diff could not see a changed fill word)
    }
    dom = first; domn = nsame;
    if (n1 > domn) { dom = p1; domn = n1; }
    if (n2 > domn) { dom = p2; domn = n2; }
    // FILL / FFFF also when 63/64 or more of the words are one non-zero word: the boot-time test pattern of a never-written region carries a few stray single-bit errors
    // (measured: up to 1 % of the words of a 64 KB block), and such a block is exactly as idle as a perfect one.
    if (nzero == RT_WORDS) c = RC_ZERO;
    else if (nsame == RT_WORDS) c = (first == 0xFFFFFFFFu) ? RC_ONES : RC_FILL;
    else if (dom != 0 && domn >= RT_WORDS - (RT_WORDS >> 6)) c = (dom == 0xFFFFFFFFu) ? RC_ONES : RC_FILL;
    else if (nzero >= RT_WORDS - (RT_WORDS >> 4)) c = RC_SPARSE;                 // 15/16 zero or more
    else c = RC_DATA;
    rt_stable[b] = (unsigned char)(rt_seen[b] && old == ck && rt_cls[b] == c);   // same content as the previous scan
    rt_seen[b] = 1; rt_ck[b] = ck; rt_fillw[b] = (c == RC_FILL || c == RC_ONES) ? dom : first; rt_cls[b] = (unsigned char)c;
    return c;
}

static void rt_scan_stats(unsigned *count /* RC_NCLS entries */, unsigned *stable_idle) {
    unsigned b; int i;
    for (i = 0; i < RC_NCLS; i++) count[i] = 0;
    *stable_idle = 0;
    for (b = 0; b < RT_NB; b++) {
        count[rt_cls[b]]++;
        if (rt_stable[b] && rt_cls[b] <= RC_FILL) (*stable_idle)++;
    }
}

// ---- canaries ----
static unsigned rt_pat(unsigned a) { return (a * 2654435761u) ^ rt_seed ^ 0xA5C3E1F0u; }

// choose up to max blocks: idle-looking (ZERO/FFFF/FILL), stable between two scans, not protected. Spread over the whole window (every k-th candidate) so a
// small request still samples every region instead of only the lowest addresses.
static int rt_arm_select(int max) {
    unsigned b, cand = 0, idx = 0;
    if (max > RT_MAXARM) max = RT_MAXARM;
    rt_arm_n = 0; rt_arm_bak = 0;
    for (b = 0; b < RT_NB; b++) if (rt_stable[b] && rt_cls[b] <= RC_FILL && !rt_protected(b)) cand++;
    if (!cand || max <= 0) return 0;
    if ((unsigned)max > cand) max = (int)cand;
    for (b = 0; b < RT_NB && rt_arm_n < max; b++) {                      // the k-th pick is candidate number k*cand/max: exactly `max` blocks, evenly spaced
        if (!(rt_stable[b] && rt_cls[b] <= RC_FILL && !rt_protected(b))) continue;
        if (idx == (unsigned)rt_arm_n * cand / (unsigned)max) { rt_arm_blk[rt_arm_n] = b; rt_arm_fill[rt_arm_n] = rt_fillw[b]; rt_arm_n++; }
        idx++;
    }
    return rt_arm_n;
}

// write the pattern into every selected block and read it back; a block that does not hold it (ROM, mirror, register space, a writer racing us) is restored and dropped
static int rt_arm_write(void) {
    int i, kept = 0;
    unsigned a, o;
    rt_drop_n = 0;
    for (i = 0; i < rt_arm_n; i++) {
        unsigned b = rt_arm_blk[i], bad = 0;
        a = b * RT_BSZ;
        for (o = 0; o < RT_BSZ; o += 4) RT_WR(a + o, rt_pat(a + o));
        for (o = 0; o < RT_BSZ; o += 4) if (RT_RD(a + o) != rt_pat(a + o)) { bad = 1; break; }
        if (bad) { if (rt_arm_bak) rt_drop_blk[rt_drop_n++] = b; else for (o = 0; o < RT_BSZ; o += 4) RT_WR(a + o, rt_arm_fill[i]); }
        else { rt_arm_blk[kept] = b; rt_arm_fill[kept] = rt_arm_fill[i]; kept++; }
    }
    rt_arm_n = kept;
    return kept;
}

static int rt_check_one(int i) {                // RS_*, number of changed words in rt_arm_chg[i]
    unsigned a = rt_arm_blk[i] * RT_BSZ, o, n = 0;
    for (o = 0; o < RT_BSZ; o += 4) if (RT_RD(a + o) != rt_pat(a + o)) n++;
    rt_arm_chg[i] = n;
    rt_arm_res[i] = (unsigned char)(n == 0 ? RS_INTACT : (n >= RT_WORDS - (RT_WORDS >> 6) ? RS_CHANGED : RS_PART));   // CHANGED = at least 63/64 of the words differ
    return rt_arm_res[i];
}

static int rt_disarm_one(int i) {               // 1 = restored, 0 = left alone (it was written by somebody else)
    unsigned a = rt_arm_blk[i] * RT_BSZ, o;
    if (rt_check_one(i) != RS_INTACT) return 0;
    if (rt_arm_bak) return 1;                   // backup mode: the caller copies the saved content back
    for (o = 0; o < RT_BSZ; o += 4) RT_WR(a + o, rt_arm_fill[i]);
    return 1;
}

// ---- state text (A/RAMARM.TXT):  "RAMARM1\nSEED xxxxxxxx\nB bbbb ffffffff\n..." ----
static void rt_hex(char *p, unsigned v, int digits) {
    static const char hx[] = "0123456789ABCDEF"; int k;
    for (k = 0; k < digits; k++) p[k] = hx[(v >> ((digits - 1 - k) * 4)) & 15u];
}
static int rt_state_format(char *out, int cap) {
    int q = 0, i; const char *h = "RAMARM1\nSEED ";
    if (cap < 48 + rt_arm_n * 15) return 0;
    while (*h) out[q++] = *h++;
    rt_hex(out + q, rt_seed, 8); q += 8; out[q++] = '\n';
    if (rt_arm_bak) { out[q++] = 'K'; out[q++] = ' '; out[q++] = '1'; out[q++] = '\n'; }   // original content is in the backup file
    for (i = 0; i < rt_arm_n; i++) { out[q++] = 'B'; out[q++] = ' '; rt_hex(out + q, rt_arm_blk[i], 4); q += 4; out[q++] = ' '; rt_hex(out + q, rt_arm_fill[i], 8); q += 8; out[q++] = '\n'; }
    out[q] = 0;
    return q;
}
static int rt_hexval(const char *p, int digits, unsigned *v) {
    int k; unsigned r = 0;
    for (k = 0; k < digits; k++) { char c = p[k]; r <<= 4; if (c >= '0' && c <= '9') r |= (unsigned)(c - '0'); else if (c >= 'A' && c <= 'F') r |= (unsigned)(c - 'A' + 10); else if (c >= 'a' && c <= 'f') r |= (unsigned)(c - 'a' + 10); else return 0; }
    *v = r; return 1;
}
static int rt_state_parse(const char *s, int n) {   // returns the number of blocks, -1 if it is not a RAMARM1 file
    int i = 0, cnt = 0; unsigned b, f;
    rt_arm_n = 0; rt_arm_bak = 0;
    if (n < 8 || s[0] != 'R' || s[1] != 'A' || s[2] != 'M' || s[3] != 'A' || s[4] != 'R' || s[5] != 'M' || s[6] != '1') return -1;
    while (i < n && s[i] != '\n') i++;
    i++;
    if (i + 13 > n || s[i] != 'S' || !rt_hexval(s + i + 5, 8, &rt_seed)) return -1;
    while (i < n && s[i] != '\n') i++;
    i++;
    while (i + 15 <= n && cnt < RT_MAXARM) {
        if (s[i] == 'B' && s[i + 1] == ' ' && rt_hexval(s + i + 2, 4, &b) && s[i + 6] == ' ' && rt_hexval(s + i + 7, 8, &f) && b < RT_NB) { rt_arm_blk[cnt] = b; rt_arm_fill[cnt] = f; cnt++; }
        else if (s[i] == 'K' && s[i + 1] == ' ' && s[i + 2] == '1') rt_arm_bak = 1;
        while (i < n && s[i] != '\n') i++;
        i++;
    }
    rt_arm_n = cnt;
    return cnt;
}

// ---- report: one line per run of equal class, "AAAAAAAA-BBBBBBBB NAME" ----
static int rt_report(char *out, int cap, const unsigned char *val, const char *const *names) {
    unsigned b = 0; int q = 0;
    while (b < RT_NB) {
        unsigned e = b + 1;
        while (e < RT_NB && val[e] == val[b]) e++;
        if (q + 40 > cap) { const char *t = "...\n"; while (*t) out[q++] = *t++; break; }
        rt_hex(out + q, b * RT_BSZ, 8); q += 8; out[q++] = '-'; rt_hex(out + q, e * RT_BSZ - 1u, 8); q += 8; out[q++] = ' ';
        { const char *nm = names[val[b]]; while (*nm) out[q++] = *nm++; }
        out[q++] = '\n';
        b = e;
    }
    out[q] = 0;
    return q;
}

// scan report: runs of equal class; ZERO/FFFF/FILL runs are also split where the fill word changes and carry it ("AAAAAAAA-BBBBBBBB FILL 5A5A5A5A")
static int rt_report_scan(char *out, int cap) {
    unsigned b = 0; int q = 0;
    while (b < RT_NB) {
        unsigned e = b + 1;
        while (e < RT_NB && rt_cls[e] == rt_cls[b] && (rt_cls[b] > RC_FILL || rt_fillw[e] == rt_fillw[b])) e++;
        if (q + 48 > cap) { const char *t = "...\n"; while (*t) out[q++] = *t++; break; }
        rt_hex(out + q, b * RT_BSZ, 8); q += 8; out[q++] = '-'; rt_hex(out + q, e * RT_BSZ - 1u, 8); q += 8; out[q++] = ' ';
        { const char *nm = rt_cls_name[rt_cls[b]]; while (*nm) out[q++] = *nm++; }
        if (rt_cls[b] <= RC_FILL) { out[q++] = ' '; rt_hex(out + q, rt_fillw[b], 8); q += 8; }
        out[q++] = '\n';
        b = e;
    }
    out[q] = 0;
    return q;
}

// ---- RAM size probe (read only): is the content at a and a+S the same? Same everywhere = the RAM wraps at S (mirror), so it is smaller than the window ----
static int rt_samples_ok(unsigned a) {          // 4 KB that really varies (not all equal, not mostly zero)
    unsigned o, w0 = RT_RD(a), diff = 0, zero = 0;
    for (o = 0; o < 4096u; o += 4) { unsigned w = RT_RD(a + o); if (w != w0) diff++; if (w == 0) zero++; }
    return diff > 64u && zero < 900u;
}
static int rt_same4k(unsigned a, unsigned b) { unsigned o; for (o = 0; o < 4096u; o += 4) if (RT_RD(a + o) != RT_RD(b + o)) return 0; return 1; }
// fills match[k]/total[k] for S = 8, 16, 32, 64 MB; returns the number of usable samples
static int rt_probe(unsigned *match, unsigned *total) {
    static const unsigned S[4] = { 0x00800000u, 0x01000000u, 0x02000000u, 0x04000000u };
    unsigned a; int k, ns = 0;
    for (k = 0; k < 4; k++) match[k] = total[k] = 0;
    for (a = 0x00100000u; a < 0x04000000u && ns < 40; a += 0x00040000u) {
        if (!rt_samples_ok(a)) continue;
        ns++;
        for (k = 0; k < 4; k++) if (a + S[k] + 4096u <= RT_TOP) { total[k]++; if (rt_same4k(a, a + S[k])) match[k]++; }
    }
    return ns;
}

// ================= baseline checksums + diff (READ ONLY) and arming of an address RANGE (WRITES; for DATA blocks) =================
// WHY: "DATA" only says the block was written at some time. Whether it is still IN USE can be inferred two ways:
//   * it changes while you use the camera -> somebody writes it (diff, read only, no risk);
//   * it never changes -> it may be free, or it may be code / constants that Canon only READS (a diff cannot tell these apart);
//     the only test for that is to overwrite it (arm a range, with a backup on the card) and see whether the camera survives.
static unsigned rt_base_ck[RT_NB]; static unsigned char rt_base_cls[RT_NB]; static int rt_base_ok;
static unsigned char rt_dif[RT_NB];             // 1 = content or class differs from the baseline (valid when rt_dif_ok)
static unsigned char rt_dv[RT_NB];              // class * 2 + changed, for the report
static int rt_dif_ok;
static const char *const rt_dv_name[2 * RC_NCLS] = { "ZERO same", "ZERO CHANGED", "FFFF same", "FFFF CHANGED", "FILL same", "FILL CHANGED", "SPARSE same", "SPARSE CHANGED", "DATA same", "DATA CHANGED" };

static void rt_base_take(void) {                // the scan that just finished becomes the baseline
    unsigned b;
    for (b = 0; b < RT_NB; b++) { rt_base_ck[b] = rt_ck[b]; rt_base_cls[b] = rt_cls[b]; }
    rt_base_ok = 1; rt_dif_ok = 0;
}
static void rt_diff_all(void) {                 // compare the scan that just finished with the baseline
    unsigned b;
    for (b = 0; b < RT_NB; b++) {
        rt_dif[b] = (unsigned char)(rt_base_ok && (rt_base_ck[b] != rt_ck[b] || rt_base_cls[b] != rt_cls[b]));
        rt_dv[b] = (unsigned char)(rt_cls[b] * 2 + rt_dif[b]);
    }
    rt_dif_ok = rt_base_ok;
}

// baseline file A/RAMSUM.TXT: "RAMSUM1\nT tttttttt\n" (t = the camera's tick counter when it was saved: a LOWER tick later means the camera was rebooted and the RAM is not comparable any more),
// then one 10-byte record per block: class digit, 8 hex digits of the checksum, '\n'
#define RT_SUM_HDR 19
#define RT_SUM_REC 10
static int rt_sums_head(char *out, unsigned tick) { const char *h = "RAMSUM1\nT "; int q = 0; while (*h) out[q++] = *h++; rt_hex(out + q, tick, 8); q += 8; out[q++] = '\n'; return q; }
static int rt_sums_head_ok(const char *s, int n, unsigned *tick) {
    const char *h = "RAMSUM1\nT "; int k;
    if (n < RT_SUM_HDR) return 0;
    for (k = 0; k < 10; k++) if (s[k] != h[k]) return 0;
    return rt_hexval(s + 10, 8, tick) && s[18] == '\n';
}
static int rt_sums_format(char *out, int cap, unsigned *nextb) {    // formats records from block *nextb while there is room; returns bytes written
    int q = 0;
    while (*nextb < RT_NB && q + RT_SUM_REC <= cap) {
        unsigned b = *nextb;
        out[q] = (char)('0' + rt_cls[b]); rt_hex(out + q + 1, rt_ck[b], 8); out[q + 9] = '\n'; q += RT_SUM_REC; (*nextb)++;
    }
    return q;
}
static int rt_sums_parse(const char *s, int n, unsigned *nextb) {   // n must be a multiple of RT_SUM_REC; returns the number of records, -1 if malformed
    int i, cnt = 0; unsigned v;
    for (i = 0; i + RT_SUM_REC <= n; i += RT_SUM_REC) {
        if (s[i] < '0' || s[i] >= (char)('0' + RC_NCLS) || s[i + 9] != '\n' || !rt_hexval(s + i + 1, 8, &v)) return -1;
        if (*nextb < RT_NB) { rt_base_ck[*nextb] = v; rt_base_cls[*nextb] = (unsigned char)(s[i] - '0'); (*nextb)++; cnt++; }
    }
    if (*nextb >= RT_NB) { rt_base_ok = 1; rt_dif_ok = 0; }
    return cnt;
}

static int rt_report_dif(char *out, int cap) { return rt_report(out, cap, rt_dv, rt_dv_name); }
static int rt_report_changed(char *out, int cap) {        // compact: only the runs of blocks that changed since the baseline (everything else is "same")
    unsigned b = 0; int q = 0; const char *h = "# CHANGED RUNS since the baseline (every block not listed is unchanged)\n";
    while (*h) out[q++] = *h++;
    while (b < RT_NB) {
        unsigned e;
        if (!rt_dif[b]) { b++; continue; }
        e = b + 1; while (e < RT_NB && rt_dif[e]) e++;
        if (q + 32 > cap) { const char *t = "...\n"; while (*t) out[q++] = *t++; break; }
        { const char *t = "CHANGED "; while (*t) out[q++] = *t++; }
        rt_hex(out + q, b * RT_BSZ, 8); q += 8; out[q++] = '-'; rt_hex(out + q, e * RT_BSZ - 1u, 8); q += 8; out[q++] = '\n';
        b = e;
    }
    out[q] = 0;
    return q;
}
static void rt_diff_stats(unsigned *same, unsigned *chg, unsigned *same_data_hi) {   // same_data_hi: unchanged DATA blocks at or above 16 MB
    unsigned b; *same = *chg = *same_data_hi = 0;
    for (b = 0; b < RT_NB; b++) { if (rt_dif[b]) (*chg)++; else (*same)++; if (!rt_dif[b] && rt_cls[b] == RC_DATA && b >= 256u) (*same_data_hi)++; }
}

// runs of consecutive blocks that did not change since the baseline (any class), at or above 16 MB, outside the protected ranges: the places where a LARGE contiguous area could be
#define RT_MAXRUN 512
static unsigned rt_run_s[RT_MAXRUN], rt_run_n[RT_MAXRUN]; static int rt_run_cnt;
static int rt_quiet_ok(unsigned b) { return rt_dif_ok && !rt_dif[b] && b >= 256u && !rt_protected(b); }
static void rt_quiet_collect(void) {
    unsigned b = 0; int i, j;
    rt_run_cnt = 0;
    while (b < RT_NB) {
        if (!rt_quiet_ok(b)) { b++; continue; }
        { unsigned e = b + 1; while (e < RT_NB && rt_quiet_ok(e)) e++;
          if (rt_run_cnt < RT_MAXRUN) { rt_run_s[rt_run_cnt] = b; rt_run_n[rt_run_cnt] = e - b; rt_run_cnt++; }
          b = e; }
    }
    for (i = 1; i < rt_run_cnt; i++) {          // insertion sort: longest first, ties by lower address
        unsigned s = rt_run_s[i], n = rt_run_n[i];
        for (j = i - 1; j >= 0 && (rt_run_n[j] < n || (rt_run_n[j] == n && rt_run_s[j] > s)); j--) { rt_run_s[j + 1] = rt_run_s[j]; rt_run_n[j + 1] = rt_run_n[j]; }
        rt_run_s[j + 1] = s; rt_run_n[j + 1] = n;
    }
}
static int rt_dec(char *p, unsigned v) { char t[12]; int n = 0, k, q = 0; do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v); for (k = n - 1; k >= 0; k--) p[q++] = t[k]; return q; }
static int rt_report_quiet(char *out, int cap, int top) {
    static const char *const hd = "# QUIET RUNS: unchanged since the baseline, >=16 MB, outside protected ranges, longest first. Unchanged != free.\n";
    int q = 0, i; const char *h = hd;
    rt_quiet_collect();
    while (*h) out[q++] = *h++;
    for (i = 0; i < rt_run_cnt && i < top; i++) {
        const char *t = "QUIET ";
        if (q + 48 > cap) break;
        while (*t) out[q++] = *t++;
        rt_hex(out + q, rt_run_s[i] * RT_BSZ, 8); q += 8; out[q++] = '-'; rt_hex(out + q, (rt_run_s[i] + rt_run_n[i]) * RT_BSZ - 1u, 8); q += 8; out[q++] = ' ';
        q += rt_dec(out + q, rt_run_n[i] * (RT_BSZ / 1024u)); out[q++] = ' '; out[q++] = 'K'; out[q++] = 'B'; out[q++] = '\n';
    }
    out[q] = 0;
    return q;
}

// choose the blocks [lo_blk, lo_blk + nblk): skips the protected ranges and (after a diff) the blocks that changed. For blocks that hold real data: the caller MUST back them up first.
static int rt_arm_select_range(unsigned lo_blk, unsigned nblk, unsigned *n_prot, unsigned *n_chg) {
    unsigned b; rt_arm_n = 0; rt_arm_bak = 1; *n_prot = *n_chg = 0;
    if (nblk > RT_MAXARM) nblk = RT_MAXARM;
    for (b = lo_blk; b < lo_blk + nblk && b < RT_NB; b++) {
        if (rt_protected(b)) { (*n_prot)++; continue; }
        if (rt_dif_ok && rt_dif[b]) { (*n_chg)++; continue; }
        rt_arm_blk[rt_arm_n] = b; rt_arm_fill[rt_arm_n] = RT_RD(b * RT_BSZ); rt_arm_n++;
    }
    return rt_arm_n;
}

#endif
