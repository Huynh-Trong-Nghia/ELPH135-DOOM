// RAM MAP - CHDK module for the IXUS145/ELPH135 (PLAY mode, Games menu). Finds out which parts of the camera's RAM look unused.
//   1 Scan RAM         READ ONLY. Two passes over the whole RAM window (uncached alias, 64 KB blocks): every block is classified ZERO / FFFF / FILL / SPARSE / DATA and
//                      blocks that did not change between the passes are marked STABLE. Result: a 64x32 map (one row = 4 MB) and A/RAMMAP.TXT.
//   2 RAM size probe   READ ONLY. Compares 4 KB samples with the same address + 8/16/32/64 MB: identical content = the RAM wraps there (it is smaller than the window).
//   3 Arm canaries     WRITES RAM. Pattern into idle-looking, stable blocks (outside the first 16 MB and this module). State -> A/RAMARM.TXT, so you can leave the module,
//                      shoot / record / zoom / play, come back and:
//   4 Check canaries   read only: which blocks still hold the pattern (= nothing you did touched them) - map + A/RAMCHK.TXT.
//   5 Disarm           puts the original fill word back in every intact block; blocks the camera wrote to are left alone.
//   + Diff scan        READ ONLY. Scan again and compare with the baseline that the last 'Scan RAM' saved (A/RAMSUM.TXT): which blocks changed while you used the camera.
//                      Result: map + A/RAMDIF.TXT with the longest QUIET (unchanged) runs - the candidates for a large contiguous area.
//   + Arm RANGE        WRITES RAM, DATA blocks too. Original content -> A/RAMBAK.BIN (verified) BEFORE anything is written; Check / Disarm work as for canaries; Disarm copies the original back.
// Never touches 0xC0000000+ (hardware registers) or the ROM. See docs/reference/RAMMAP.md. Logic: ramtest_core.h (tested on a PC: launcher/tests/ramtest_test.c).
#include "camera_info.h"
#include "keyboard.h"
#include "lang.h"
#include "conf.h"
#include "gui.h"
#include "gui_draw.h"
#include "gui_lang.h"
#include "gui_mbox.h"
#include "modes.h"
#include "clock.h"
#include "stdlib.h"
#include "module_def.h"

extern void dcache_clean_all(void);

#define RT_RD(a)    (*(volatile unsigned *)((unsigned)(a) | 0x40000000u))      // uncached alias: what is really in the RAM, no D-cache in between
#define RT_WR(a, v) (*(volatile unsigned *)((unsigned)(a) | 0x40000000u) = (v))
#include "ramtest_core.h"

void gui_game_menu_kbd_process();
int  gui_rt_kbd_process();
void gui_rt_draw();

gui_handler GUI_MODE_RT =
    /*GUI_MODE_RT*/  { GUI_MODE_MODULE, gui_rt_draw, gui_rt_kbd_process, gui_game_menu_kbd_process, 0, GUI_MODE_FLAG_NODRAWRESTORE };

//-------------------------------------------------------------------
enum { M_MENU = 0, M_SCAN, M_MAP, M_PROBE, M_ASK, M_ARMING, M_MSG, M_ASKR, M_ARMINGR };
enum { IT_SCAN = 0, IT_DIFF, IT_PROBE, IT_ARM, IT_ARMR, IT_CHECK, IT_DISARM, NITEMS };
static const char *const item_txt[NITEMS] = { "Scan RAM (read only, new baseline)", "Diff scan vs baseline (read only)", "RAM size probe (read only)", "Arm canaries (WRITES idle RAM)", "Arm RANGE of DATA (WRITES, backup)", "Check canaries (read only)", "Disarm (restores)" };
#define STATEFILE  "A/RAMARM.TXT"
#define MAPFILE    "A/RAMMAP.TXT"
#define CHKFILE    "A/RAMCHK.TXT"
#define SUMFILE    "A/RAMSUM.TXT"                                              // baseline checksums of the last Scan RAM
#define DIFFILE    "A/RAMDIF.TXT"
#define BAKFILE    "A/RAMBAK.BIN"                                              // original content of an armed RANGE (records: "RBK1", block number, 64 KB)

static int  mode, sel, dirty, cur, map_is_check /* 0 scan, 1 canary check, 2 diff */, ask_mb_idx;
static unsigned scan_b, scan_pass, scan_passes = 2, scan_is_diff;
static unsigned ar_start_mb = 48, ar_len_idx = 1;                                  // RANGE dialog: start (MB) and size
static const unsigned ar_len_mb[6] = { 1, 2, 4, 8, 16, 32 };
static char l1[64], l2[64], l3[64], l4[64];
static char rbuf[16384];
static unsigned bkbuf[2048];                                                       // 8 KB chunk for the backup file
static unsigned char bk_want[RT_NB];                                               // blocks to copy back from the backup
static unsigned char chk_val[RT_NB];
static const char *const chk_names[4] = { "INTACT", "PARTLY-CHANGED", "CHANGED", "-" };
static const unsigned ask_mb[4] = { 4, 8, 16, 32 };

#define CC(c)      MAKE_COLOR(c, c)
#define TXT        MAKE_COLOR(COLOR_GREY_DK, COLOR_WHITE)
#define GX0        (camera_screen.disp_left + (camera_screen.disp_width - 320) / 2)
#define GY0        22
#define CELL       5

static int file_write(const char *name, const char *data, int len) {
    int fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd < 0) return -1;
    if (len > 0) write(fd, data, len);
    close(fd);
    return 0;
}
static int file_read(const char *name, char *buf, int cap) {
    int fd = open(name, O_RDONLY, 0777), n;
    if (fd < 0) return -1;
    n = read(fd, buf, cap);
    close(fd);
    return n;
}

static int read_full(int fd, char *buf, int n) { int got = 0, r; while (got < n) { r = read(fd, buf + got, n - got); if (r <= 0) break; got += r; } return got; }

// baseline checksums (A/RAMSUM.TXT)
static int sums_save(void) {
    int fd = open(SUMFILE, O_WRONLY | O_CREAT | O_TRUNC, 0777), n;
    unsigned nb = 0;
    if (fd < 0) return -1;
    n = rt_sums_head(rbuf, (unsigned)get_tick_count());
    if (write(fd, rbuf, n) != n) { close(fd); return -1; }
    while (nb < RT_NB) { n = rt_sums_format(rbuf, 4000, &nb); if (n <= 0 || write(fd, rbuf, n) != n) { close(fd); return -1; } }
    close(fd);
    return 0;
}
static int sums_load(unsigned *tick) {                                             // 0 = baseline loaded
    int fd = open(SUMFILE, O_RDONLY, 0777), n;
    unsigned nb = 0;
    if (fd < 0) return -1;
    n = read_full(fd, rbuf, RT_SUM_HDR);
    if (!rt_sums_head_ok(rbuf, n, tick)) { close(fd); return -1; }
    rt_base_ok = 0;
    while (nb < RT_NB) { n = read_full(fd, rbuf, 4000); if (n <= 0 || (n % RT_SUM_REC) || rt_sums_parse(rbuf, n, &nb) < 0) break; }
    close(fd);
    return rt_base_ok ? 0 : -1;
}

// backup of the original content of an armed range (A/RAMBAK.BIN): written and VERIFIED before a single word of RAM is overwritten
static int backup_write(void) {
    int fd, i;
    unsigned o, k;
    unsigned char hdr[8];
    fd = open(BAKFILE, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd < 0) return -1;
    for (i = 0; i < rt_arm_n; i++) {
        unsigned a = rt_arm_blk[i] * RT_BSZ;
        hdr[0] = 'R'; hdr[1] = 'B'; hdr[2] = 'K'; hdr[3] = '1'; hdr[4] = (unsigned char)rt_arm_blk[i]; hdr[5] = (unsigned char)(rt_arm_blk[i] >> 8); hdr[6] = hdr[7] = 0;
        if (write(fd, hdr, 8) != 8) { close(fd); return -1; }
        for (o = 0; o < RT_BSZ; o += 8192u) {
            for (k = 0; k < 2048u; k++) bkbuf[k] = RT_RD(a + o + k * 4u);
            if (write(fd, bkbuf, 8192) != 8192) { close(fd); return -1; }
        }
    }
    close(fd);
    return 0;
}
static int backup_verify(void) {                                                   // re-read the file and compare with the RAM: catches card errors AND blocks that are changing (= in use)
    int fd = open(BAKFILE, O_RDONLY, 0777), i;
    unsigned o, k;
    char hdr[8];
    if (fd < 0) return -1;
    for (i = 0; i < rt_arm_n; i++) {
        unsigned a = rt_arm_blk[i] * RT_BSZ;
        if (read_full(fd, hdr, 8) != 8 || hdr[0] != 'R' || hdr[1] != 'B' || hdr[2] != 'K' || hdr[3] != '1') { close(fd); return -1; }
        for (o = 0; o < RT_BSZ; o += 8192u) {
            if (read_full(fd, (char *)bkbuf, 8192) != 8192) { close(fd); return -1; }
            for (k = 0; k < 2048u; k++) if (bkbuf[k] != RT_RD(a + o + k * 4u)) { close(fd); return -2; }
        }
    }
    close(fd);
    return 0;
}
static int bak_restore(void) {                                                     // copies the saved content back into every block marked in bk_want; -1 = no backup file
    int fd = open(BAKFILE, O_RDONLY, 0777), cnt = 0;
    unsigned char hdr[8];
    unsigned o, k, b;
    if (fd < 0) return -1;
    while (read_full(fd, (char *)hdr, 8) == 8) {
        int wanted;
        b = hdr[4] | ((unsigned)hdr[5] << 8);
        if (hdr[0] != 'R' || hdr[1] != 'B' || hdr[2] != 'K' || hdr[3] != '1' || b >= RT_NB) break;
        wanted = bk_want[b];
        for (o = 0; o < RT_BSZ; o += 8192u) {
            if (read_full(fd, (char *)bkbuf, 8192) != 8192) { close(fd); return cnt; }
            if (wanted) for (k = 0; k < 2048u; k++) RT_WR(b * RT_BSZ + o + k * 4u, bkbuf[k]);
        }
        if (wanted) cnt++;
    }
    close(fd);
    return cnt;
}

static void cpy(char *d, const char *s) { int i; for (i = 0; i < 63 && s[i]; i++) d[i] = s[i]; d[i] = 0; }
static void set_msg(const char *a, const char *b, const char *c, const char *d) { cpy(l1, a); cpy(l2, b); cpy(l3, c); cpy(l4, d); }
static void go_msg(const char *a, const char *b, const char *c, const char *d) { set_msg(a, b, c, d); mode = M_MSG; dirty = 1; }

static void clear_screen(void) {
    draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_right, camera_screen.height - 1, CC(COLOR_GREY_DK), RECT_BORDER0 | DRAW_FILLED);
}

// ---------------- protected ranges for the canaries ----------------
static void protect_setup(void) {
    unsigned here = (unsigned)&scan_b, lo;
    rt_prot_clear();
    rt_prot_add(0, 0x01000000u);                                    // first 16 MB: vectors, Canon's data, CHDK, this module
    lo = (here > 0x00200000u) ? ((here - 0x00200000u) & ~(RT_BSZ - 1u)) : 0;
    rt_prot_add(lo, lo + 0x00400000u);                              // 4 MB around this module's own data
    {   int probe_stack; unsigned sp = (unsigned)&probe_stack;       // and around the stack of the task that runs us
        lo = (sp > 0x00200000u) ? ((sp - 0x00200000u) & ~(RT_BSZ - 1u)) : 0;
        rt_prot_add(lo, lo + 0x00400000u); }
}

// ---------------- scan ----------------
static void scan_start(unsigned passes, unsigned diff) {
    unsigned b;
    for (b = 0; b < RT_NB; b++) { rt_seen[b] = 0; rt_stable[b] = 0; }
    scan_passes = passes; scan_is_diff = diff;
    scan_b = 0; scan_pass = 0; mode = M_SCAN; map_is_check = 0; dirty = 1;
    dcache_clean_all();                                             // dirty cache lines must reach the RAM first, we read the RAM behind the cache
}
static void diff_finish(void) {
    unsigned same, chg, sdh;
    char t[64];
    rt_diff_all(); protect_setup(); rt_diff_stats(&same, &chg, &sdh);
    sprintf(t, "changed %u MB, unchanged %u MB", chg / 16u, same / 16u);
    set_msg(t, "", "", "");
    sprintf(l2, "unchanged DATA at >=16 MB: %u MB", sdh / 16u);
    rt_quiet_collect();
    if (rt_run_cnt) sprintf(l3, "longest quiet run %u KB @%08X", rt_run_n[0] * 64u, rt_run_s[0] * RT_BSZ);
    else sprintf(l3, "no quiet run at >=16 MB");
    mode = M_MAP; cur = rt_run_cnt ? (int)rt_run_s[0] : 0; map_is_check = 2;
}
static void scan_step(void) {
    long t0 = get_tick_count();
    while (scan_b < RT_NB && (get_tick_count() - t0) < 80) { rt_scan_block(scan_b); scan_b++; }
    if (scan_b >= RT_NB) {
        scan_pass++;
        if (scan_pass < scan_passes) { scan_b = 0; dcache_clean_all(); }
        else if (scan_is_diff) diff_finish();
        else {
            unsigned cnt[RC_NCLS], stable_idle;
            char t[64];
            rt_scan_stats(cnt, &stable_idle);
            sprintf(t, "ZERO %uMB FFFF %uMB FILL %uMB", cnt[RC_ZERO] / 16, cnt[RC_ONES] / 16, cnt[RC_FILL] / 16);
            set_msg(t, "", "", "");
            sprintf(l2, "SPARSE %uMB DATA %uMB", cnt[RC_SPARSE] / 16, cnt[RC_DATA] / 16);
            rt_base_take();                                                  // this scan is the new baseline for 'Diff scan'
            sprintf(l3, "idle+stable %uMB  baseline %s", stable_idle / 16, sums_save() == 0 ? "saved" : "NOT saved");
            mode = M_MAP; cur = 0; map_is_check = 0;
        }
    }
    dirty = 1;
}

// ---------------- actions ----------------
static void save_report(void) {
    int len;
    if (map_is_check == 2) {
        len = rt_report_quiet(rbuf, sizeof rbuf, 40);
        len += rt_report_changed(rbuf + len, (int)sizeof rbuf - len);
        file_write(DIFFILE, rbuf, len);
        go_msg("Saved A/RAMDIF.TXT", "", "SET = back to the menu", "");
        return;
    }
    if (map_is_check) {
        len = rt_report(rbuf, sizeof rbuf, chk_val, chk_names);
        file_write(CHKFILE, rbuf, len);
    } else {
        len = rt_report_scan(rbuf, sizeof rbuf);
        file_write(MAPFILE, rbuf, len);
    }
    go_msg(map_is_check ? "Saved A/RAMCHK.TXT" : "Saved A/RAMMAP.TXT", "", "SET = back to the menu", "");
}

static void do_probe(void) {
    unsigned match[4], total[4];
    int ns, k, found = -1;
    static const char *const nm[4] = { "8 MB", "16 MB", "32 MB", "64 MB" };
    dcache_clean_all();
    ns = rt_probe(match, total);
    if (ns < 8) { go_msg("Probe inconclusive", "too few non-empty samples", "(RAM looks empty at 1..64 MB)", "SET = back"); return; }
    for (k = 3; k >= 0; k--) if (total[k] >= 8 && match[k] == total[k]) found = k;
    sprintf(l1, "%d samples. Same data at +8/16/32/64 MB:", ns);
    sprintf(l2, "%u/%u  %u/%u  %u/%u  %u/%u", match[0], total[0], match[1], total[1], match[2], total[2], match[3], total[3]);
    if (found >= 0) sprintf(l3, "RAM WRAPS at %s: smaller than 128 MB", nm[found]);
    else sprintf(l3, "no wrap found: 128 MB window is real RAM");
    sprintf(l4, "SET = back");
    mode = M_PROBE; dirty = 1;
}

static void do_arm(void) {
    int n, len, want = (int)(ask_mb[ask_mb_idx] * 16u);             // 16 blocks of 64 KB per MB
    char t[64];
    protect_setup();
    n = rt_arm_select(want);
    if (n == 0) { go_msg("Nothing to arm", "Run 'Scan RAM' first (it needs", "two passes with idle blocks)", "SET = back"); return; }
    rt_seed = (unsigned)get_tick_count() * 2654435761u + 0x1234567u;
    dcache_clean_all();
    n = rt_arm_write();
    len = rt_state_format(rbuf, sizeof rbuf);
    if (n == 0 || len == 0 || file_write(STATEFILE, rbuf, len) < 0) { go_msg("Arming failed", "(no writable block, or the", "state file could not be saved)", "SET = back"); return; }
    sprintf(t, "Armed %d blocks = %u MB", n, (unsigned)n / 16u);
    go_msg(t, "State saved in A/RAMARM.TXT", "Now use the camera (exit, shoot,", "record, zoom...), then 'Check'.");
}

static void diff_start(void) {
    unsigned bt = 0;
    if (sums_load(&bt) != 0) { go_msg("No baseline (A/RAMSUM.TXT)", "Run 'Scan RAM' first: it saves one.", "Then use the camera, then Diff scan.", "SET = back"); return; }
    if ((unsigned)get_tick_count() < bt) { go_msg("Baseline is from an older boot", "The RAM is not comparable any more.", "Run 'Scan RAM' again, use the camera,", "then 'Diff scan'.   SET = back"); return; }
    scan_start(1, 1);
}

static void do_arm_range(void) {
    unsigned lo = ar_start_mb * 16u, nblk = ar_len_mb[ar_len_idx] * 16u, np, nc, i, b;
    int n, len, kept, r;
    char t[64], u[64];
    protect_setup();
    n = rt_arm_select_range(lo, nblk, &np, &nc);
    if (n == 0) { go_msg("Nothing to arm in that range", "(all blocks protected or changed)", "", "SET = back"); return; }
    r = backup_write();
    if (r == 0) r = backup_verify();
    if (r != 0) { go_msg("Backup failed - RAM NOT touched", r == -2 ? "A block changed while it was read:" : "The card could not store A/RAMBAK.BIN", r == -2 ? "it is IN USE. Pick another range." : "(full? locked?)", "SET = back"); return; }
    rt_seed = (unsigned)get_tick_count() * 2654435761u + 0x7654321u;
    len = rt_state_format(rbuf, sizeof rbuf);
    if (len == 0 || file_write(STATEFILE, rbuf, len) < 0) { go_msg("State file failed - RAM NOT touched", "", "", "SET = back"); return; }
    dcache_clean_all();
    kept = rt_arm_write();                                                          // pattern written + read back; a block that does not hold it is reported in rt_drop_blk
    if (rt_drop_n > 0) {
        for (b = 0; b < RT_NB; b++) bk_want[b] = 0;
        for (i = 0; i < (unsigned)rt_drop_n; i++) bk_want[rt_drop_blk[i]] = 1;
        bak_restore();
    }
    if (kept <= 0) { file_write(STATEFILE, "DISARMED\n", 9); go_msg("No block accepted the pattern", "(nothing stays armed)", "", "SET = back"); return; }
    if (rt_drop_n > 0) { len = rt_state_format(rbuf, sizeof rbuf); if (len > 0) file_write(STATEFILE, rbuf, len); }
    sprintf(t, "Armed %d blocks = %u KB", kept, (unsigned)kept * 64u);
    sprintf(u, "%08X-%08X", lo * RT_BSZ, (lo + nblk) * RT_BSZ - 1u);
    go_msg(t, u, "Original saved in A/RAMBAK.BIN. Use the", "camera in PLAY / run DOOM, then Check.");
}

static int load_state(void) {
    int n = file_read(STATEFILE, rbuf, (int)sizeof rbuf - 1);
    if (n <= 0) return -1;
    rbuf[n] = 0;
    return rt_state_parse(rbuf, n);
}

static void do_check(void) {
    int n = load_state(), i, cnt[3] = { 0, 0, 0 };
    unsigned b;
    char t[64];
    if (n <= 0) { go_msg("No armed canaries", "(A/RAMARM.TXT missing, empty", "or already disarmed)", "SET = back"); return; }
    dcache_clean_all();
    for (b = 0; b < RT_NB; b++) chk_val[b] = 3;
    for (i = 0; i < n; i++) { int r = rt_check_one(i); chk_val[rt_arm_blk[i]] = (unsigned char)r; cnt[r]++; }
    sprintf(t, "%d blocks: %d intact %d partly %d changed", n, cnt[0], cnt[1], cnt[2]);
    set_msg(t, "", "", "");
    sprintf(l2, "Intact = %u MB nobody touched", (unsigned)cnt[0] / 16u);
    sprintf(l3, "green=intact yellow=partly red=changed");
    mode = M_MAP; cur = (int)rt_arm_blk[0]; map_is_check = 1; dirty = 1;
}

static void do_disarm(void) {
    int n = load_state(), i, back = 0;
    char t[64];
    if (n <= 0) { go_msg("No armed canaries", "(A/RAMARM.TXT missing, empty", "or already disarmed)", "SET = back"); return; }
    dcache_clean_all();
    if (rt_arm_bak) {                                                               // a RANGE: copy the saved original content back into every block nobody else wrote to
        unsigned b;
        for (b = 0; b < RT_NB; b++) bk_want[b] = 0;
        for (i = 0; i < n; i++) if (rt_disarm_one(i)) { bk_want[rt_arm_blk[i]] = 1; back++; }
        if (bak_restore() < 0) { go_msg("A/RAMBAK.BIN is missing", "Nothing restored. Power-cycle the", "camera to get a clean RAM.", "SET = back"); return; }
        file_write(STATEFILE, "DISARMED\n", 9);
        sprintf(t, "Restored %d blocks from the backup", back);
        go_msg(t, "", "Left alone (the camera wrote there):", "");
        sprintf(l4, "%d blocks.  SET = back", n - back);
        return;
    }
    for (i = 0; i < n; i++) back += rt_disarm_one(i);
    file_write(STATEFILE, "DISARMED\n", 9);
    sprintf(t, "Restored %d blocks", back);
    go_msg(t, "", "Left alone (the camera wrote there):", "");
    sprintf(l4, "%d blocks.  SET = back", n - back);
}

static void run_item(int i) {
    if (i == IT_SCAN) scan_start(2, 0);
    else if (i == IT_DIFF) diff_start();
    else if (i == IT_PROBE) do_probe();
    else if (i == IT_ARM) { mode = M_ASK; dirty = 1; }
    else if (i == IT_ARMR) {
        protect_setup();
        if (rt_dif_ok) { rt_quiet_collect(); if (rt_run_cnt) ar_start_mb = (rt_run_s[0] * RT_BSZ + 0xFFFFFu) >> 20; }     // start at the longest quiet run
        if (ar_start_mb < 16) ar_start_mb = 16;
        if (ar_start_mb > 127) ar_start_mb = 127;
        mode = M_ASKR; dirty = 1;
    }
    else if (i == IT_CHECK) do_check();
    else do_disarm();
}

//-------------------------------------------------------------------
int gui_rt_kbd_process()
{
    long k = kbd_get_autoclicked_key();
    if (!k) return 0;
    if (mode == M_MENU) {
        if (k == KEY_UP)   { sel = (sel + NITEMS - 1) % NITEMS; dirty = 1; }
        else if (k == KEY_DOWN) { sel = (sel + 1) % NITEMS; dirty = 1; }
        else if (k == KEY_SET)  { run_item(sel); }
    } else if (mode == M_MAP) {
        if (k == KEY_LEFT && cur > 0) cur--;
        else if (k == KEY_RIGHT && cur < (int)RT_NB - 1) cur++;
        else if (k == KEY_UP && cur >= 64) cur -= 64;
        else if (k == KEY_DOWN && cur + 64 < (int)RT_NB) cur += 64;
        else if (k == KEY_SET) { save_report(); return 0; }
        dirty = 1;
    } else if (mode == M_ASK) {
        if (k == KEY_UP && ask_mb_idx < 3) ask_mb_idx++;
        else if (k == KEY_DOWN && ask_mb_idx > 0) ask_mb_idx--;
        else if (k == KEY_SET) { mode = M_ARMING; }
        else if (k == KEY_LEFT) mode = M_MENU;
        dirty = 1;
    } else if (mode == M_ASKR) {
        if (k == KEY_UP && ar_start_mb < 127) ar_start_mb++;
        else if (k == KEY_DOWN && ar_start_mb > 16) ar_start_mb--;
        else if (k == KEY_RIGHT && ar_len_idx < 5) ar_len_idx++;
        else if (k == KEY_LEFT && ar_len_idx > 0) ar_len_idx--;
        else if (k == KEY_SET) { mode = M_ARMINGR; }
        dirty = 1;
    } else if (mode == M_PROBE || mode == M_MSG) {
        if (k == KEY_SET) { mode = M_MENU; dirty = 1; }
    }
    return 0;
}

static void text_lines(int y) {
    draw_string(GX0, y,              l1, TXT);
    draw_string(GX0, y + FONT_HEIGHT, l2, TXT);
    draw_string(GX0, y + 2 * FONT_HEIGHT, l3, TXT);
    draw_string(GX0, y + 3 * FONT_HEIGHT, l4, TXT);
}

static color cell_color(int b) {
    if (map_is_check == 2) return rt_dif[b] ? COLOR_RED : (rt_cls[b] == RC_DATA ? COLOR_CYAN : COLOR_GREEN);       // diff: red = changed, cyan = unchanged DATA, green = unchanged idle
    if (map_is_check) { int v = chk_val[b]; return v == 0 ? COLOR_GREEN : v == 1 ? COLOR_YELLOW : v == 2 ? COLOR_RED : COLOR_GREY; }
    { int c = rt_cls[b]; return c == RC_ZERO ? COLOR_GREEN : c == RC_ONES ? COLOR_CYAN : c == RC_FILL ? COLOR_YELLOW : c == RC_SPARSE ? COLOR_GREEN_DK : COLOR_RED; }
}

static void draw_map(void) {
    int r, c, b, x, y;
    char t[64];
    clear_screen();
    draw_string(GX0, 2, map_is_check == 2 ? "DIFF red=changed cyan=same DATA" : map_is_check ? "CANARY CHECK (1 row = 4 MB)" : "RAM MAP (1 row = 4 MB, 1 cell = 64 KB)", TXT);
    for (r = 0; r < 32; r++)
        for (c = 0; c < 64; c++) {
            b = r * 64 + c;
            x = GX0 + c * CELL; y = GY0 + r * CELL;
            draw_rectangle(x, y, x + CELL - 2, y + CELL - 2, CC(cell_color(b)), RECT_BORDER0 | DRAW_FILLED);
        }
    x = GX0 + (cur & 63) * CELL; y = GY0 + (cur >> 6) * CELL;
    draw_rectangle(x - 1, y - 1, x + CELL - 1, y + CELL - 1, MAKE_COLOR(COLOR_TRANSPARENT, COLOR_WHITE), RECT_BORDER1);
    if (map_is_check == 2) sprintf(t, "%08X %s %s", (unsigned)cur * RT_BSZ, rt_cls_name[rt_cls[cur]], rt_dif[cur] ? "CHANGED" : "same");
    else if (map_is_check) {
        int v = chk_val[cur];
        if (v < 3) sprintf(t, "%08X %s %u words", (unsigned)cur * RT_BSZ, chk_names[v], 0u);
        else sprintf(t, "%08X not armed", (unsigned)cur * RT_BSZ);
        { int i; for (i = 0; i < rt_arm_n; i++) if ((int)rt_arm_blk[i] == cur) { sprintf(t, "%08X %s %u words", (unsigned)cur * RT_BSZ, chk_names[v], rt_arm_chg[i]); break; } }
    } else sprintf(t, "%08X %s%s fill %08X", (unsigned)cur * RT_BSZ, rt_cls_name[rt_cls[cur]], rt_stable[cur] ? " stable" : "", rt_fillw[cur]);
    draw_string(GX0, GY0 + 32 * CELL + 2, t, TXT);
    draw_string(GX0, GY0 + 32 * CELL + 2 + FONT_HEIGHT, l1, TXT);
    draw_string(GX0, GY0 + 32 * CELL + 2 + 2 * FONT_HEIGHT, l3, TXT);
    draw_string(GX0, GY0 + 32 * CELL + 2 + 3 * FONT_HEIGHT, "arrows=move SET=save+back MENU=exit", TXT);
}

void gui_rt_draw()
{
    int i;
    char t[64];
    if (mode == M_SCAN) {
        scan_step();
        if (mode == M_SCAN) {
            unsigned pct = ((scan_pass * RT_NB + scan_b) * 100u) / (scan_passes * RT_NB);     // all passes = 100 %
            clear_screen();
            sprintf(t, "%s... pass %u/%u  %u%%", scan_is_diff ? "Diff scan" : "Scanning RAM", scan_pass + 1, scan_passes, pct);
            draw_string(GX0, 40, t, TXT);
            draw_rectangle(GX0, 70, GX0 + 200, 80, CC(COLOR_GREY), RECT_BORDER0 | DRAW_FILLED);
            draw_rectangle(GX0, 70, GX0 + (int)(pct * 2u), 80, CC(COLOR_GREEN), RECT_BORDER0 | DRAW_FILLED);
            dirty = 0;
            return;
        }
    }
    if (mode == M_ARMING) {
        clear_screen();
        draw_string(GX0, 60, "Writing the canaries...", TXT);
        mode = M_MENU;                                                       // do_arm() ends in M_MSG; draw first so the text is visible during the write
        do_arm();
        dirty = 1;
    }
    if (mode == M_ARMINGR) {
        clear_screen();
        draw_string(GX0, 60, "Saving the backup, then writing...", TXT);
        mode = M_MENU;                                                       // do_arm_range() ends in M_MSG
        do_arm_range();
        dirty = 1;
    }
    if (!dirty) return;
    dirty = 0;
    if (mode == M_MAP) { draw_map(); return; }
    clear_screen();
    if (mode == M_MENU) {
        draw_string(GX0, 4, "RAM MAP", MAKE_COLOR(COLOR_GREY_DK, COLOR_YELLOW));
        for (i = 0; i < NITEMS; i++)
            draw_string(GX0, 24 + i * (FONT_HEIGHT + 4), item_txt[i], i == sel ? MAKE_COLOR(COLOR_BLUE, COLOR_WHITE) : TXT);
        draw_string(GX0, 24 + NITEMS * (FONT_HEIGHT + 4) + 6, "UP/DOWN + SET.  MENU = exit", TXT);
        draw_string(GX0, 24 + NITEMS * (FONT_HEIGHT + 4) + 6 + FONT_HEIGHT, "A/: RAMMAP RAMSUM RAMDIF RAMCHK RAMBAK", TXT);
    } else if (mode == M_ASK) {
        sprintf(t, "Arm %u MB of idle-looking RAM?", ask_mb[ask_mb_idx]);
        draw_string(GX0, 10, t, MAKE_COLOR(COLOR_GREY_DK, COLOR_YELLOW));
        draw_string(GX0, 10 + 2 * FONT_HEIGHT, "This WRITES to RAM. It is chosen to be", TXT);
        draw_string(GX0, 10 + 3 * FONT_HEIGHT, "unused, but a crash is possible: then", TXT);
        draw_string(GX0, 10 + 4 * FONT_HEIGHT, "remove the battery and start again.", TXT);
        draw_string(GX0, 10 + 5 * FONT_HEIGHT, "Do not shoot/record/write the card now.", TXT);
        draw_string(GX0, 10 + 7 * FONT_HEIGHT, "UP/DOWN = size   SET = GO   LEFT = cancel", TXT);
    } else if (mode == M_ASKR) {
        unsigned lo = ar_start_mb * 16u, nblk = ar_len_mb[ar_len_idx] * 16u, np, nc;
        int n;
        protect_setup();
        n = rt_arm_select_range(lo, nblk, &np, &nc);                         // preview only: the real selection is made again on GO
        sprintf(t, "Arm RANGE %08X-%08X", lo * RT_BSZ, (lo + nblk) * RT_BSZ - 1u);
        draw_string(GX0, 6, t, MAKE_COLOR(COLOR_GREY_DK, COLOR_YELLOW));
        sprintf(t, "%d blocks (%u KB) skip: %u prot %u chg", n, (unsigned)n * 64u, np, nc);
        draw_string(GX0, 6 + 2 * FONT_HEIGHT, t, TXT);
        draw_string(GX0, 6 + 3 * FONT_HEIGHT, rt_dif_ok ? "diff done: changed blocks are skipped" : "NO DIFF DONE: do 'Diff scan' first!", rt_dif_ok ? TXT : MAKE_COLOR(COLOR_GREY_DK, COLOR_RED));
        draw_string(GX0, 6 + 5 * FONT_HEIGHT, "WRITES RAM (also DATA). The original is", TXT);
        draw_string(GX0, 6 + 6 * FONT_HEIGHT, "saved + verified on the card first.", TXT);
        draw_string(GX0, 6 + 7 * FONT_HEIGHT, "Crash: remove battery, start again.", TXT);
        draw_string(GX0, 6 + 9 * FONT_HEIGHT, "UP/DOWN start  LEFT/RIGHT size", TXT);
        draw_string(GX0, 6 + 10 * FONT_HEIGHT, "SET = GO       MENU = exit", TXT);
    } else {                                                                  // M_PROBE and M_MSG
        text_lines(30);
    }
}

int gui_rt_init()
{
    mode = M_MENU; sel = 0; dirty = 1; cur = 0; ask_mb_idx = 1; map_is_check = 0;
    l1[0] = l2[0] = l3[0] = l4[0] = 0;
    clear_screen();
    gui_set_mode(&GUI_MODE_RT);
    return 1;
}

int basic_module_init() {
  return gui_rt_init();
}

#include "simple_game.c"

/******************** Module Information structure ******************/

ModuleInfo _module_info =
{
    MODULEINFO_V1_MAGICNUM,
    sizeof(ModuleInfo),
    SIMPLE_MODULE_VERSION,      // Module version

    ANY_CHDK_BRANCH, 0, OPT_ARCHITECTURE,         // Requirements of CHDK version
    ANY_PLATFORM_ALLOWED,       // Specify platform dependency

    (int)"RAM MAP",             // Module name (the Games menu lists every MTYPE_GAME module)
    MTYPE_GAME,

    &_librun.base,

    ANY_VERSION,                // CONF version
    CAM_SCREEN_VERSION,         // CAM SCREEN version
    ANY_VERSION,                // CAM SENSOR version
    ANY_VERSION,                // CAM INFO version

    0,
};

/*************** END OF AUXILARY PART *******************/
