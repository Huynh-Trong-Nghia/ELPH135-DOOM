// DOOM launcher - CHDK module for the IXUS145/ELPH135 (PLAY mode).
// Ported from the SD1000 (ixus70) launcher. Same technique (standalone blob loaded into the
// idle PLAY-mode raw image buffer, cached alias, tiny function-pointer ABI), different camera:
//   - uncached-alias bit is 0x40000000 here (SD1000: 0x10000000) - confirmed via doom_probe.c (a one-off probe module, not part of this repository; docs/history/VANILLA-BRINGUP.md).
//   - viewport is 360x240 in PLAY mode (SD1000: 720x240).
//   - this platform exports real vid_get_viewport_byte_width()/vid_get_viewport_active_buffer()
//     functions, so we read geometry/stride at runtime instead of hardcoding an address like the
//     SD1000 port had to (0x94408 there was a guess; not needed here).
//   - viewport pixel PACKING: UYVYYY (4px/6-byte DryOS convention, as on the SD1000). It was judged correct by eye on this camera (bug register B3); colour
//     accuracy was never measured. If colours are ever wrong on another camera, flip COLOR_FMT to try the alternate and rebuild.
//
// MENU (doom_menu_glue.h): the key set to 'Open this menu' (default PLAYBACK) opens Resume / Cheats / On-screen keyboard / Settings / Load autosave /
// Exit to the DOOM menu / Exit to the Games menu. Key map -> A/DOOMKEYS.CFG, sound levels -> A/DOOMSND.CFG. Game time stands still while it is open.
//
// SOUND (this file + doom_audio_glue.h + elph135_audio_v4.h): DOOM's sfx are mixed inside the blob
// (doom_audio.c) and played through Canon's own audio API (fw 100c) at hardware volume 0..5,
// default 5 = loudest. VIDEO key cycles the level 5->4->3->2->1->0->5 (saved in A/DOOMVOL.CFG).
// Diagnostics go to A/DOOMAUD.TXT. Any audio failure degrades to silence, never to a hang.
//
// First boot = proof of execution: "DOOM BLOB ENTERED" then DOOM's own startup log (or its
// IWAD-not-found error if A/DOOM1.WAD isn't on the card). Power-cycle to exit if it hangs.
#include "camera_info.h"
#include "keyboard.h"
#include "lang.h"
#include "conf.h"
#include "gui.h"
#include "gui_draw.h"
#include "gui_lang.h"
#include "gui_mbox.h"
#include "gui_fselect.h"     // libfselect->file_select(): the CHDK file browser (menu: Choose WAD file)
#include "modes.h"
#include "clock.h"
#include "stdlib.h"
#include "module_def.h"
#include "doom_chdk_abi.h"
#include "doom_runguard.h"      // file-handle bookkeeping, DOOMRAM.CFG parsing, private-stack measuring (PC-tested)

extern void *hook_raw_image_addr(void);
extern void  dcache_clean_all(void);
extern unsigned char *vid_get_bitmap_fb(void);
extern void  vid_bitmap_refresh(void);     // repaint Canon's bitmap/overlay (restore screen on exit)
extern void  gui_set_need_restore(void);   // tell CHDK its OSD needs a full redraw
extern void  gui_default_kbd_process_menu_btn(void);   // hand control back to the CHDK menu (never exit_alt: see GBC notes)

extern int   vid_get_viewport_width(void);
extern int   vid_get_viewport_height(void);
extern int   vid_get_viewport_byte_width(void);
extern void *vid_get_viewport_active_buffer(void);

void gui_game_menu_kbd_process();
int  gui_doom_kbd_process();
void gui_doom_draw();

// See SD1000 port notes: overriding MENU here keeps it as DOOM's own menu key instead of the
// framework default (exit module + fall through to the CHDK games menu behind DOOM).
static void fe_push_key(int k);
void gui_game_menu_kbd_process();                  // simple_game.c: leave to CHDK's menu (the Games menu we were started from)
static void gui_doom_menu_btn(void) { fe_push_key(6 /* FE_K_MENU */); }

gui_handler GUI_MODE_DOOM =
    { GUI_MODE_MODULE, gui_doom_draw, gui_doom_kbd_process, gui_doom_menu_btn, 0, GUI_MODE_FLAG_NODRAWRESTORE };

// --- CONFIRMED (doom_probe.c v1/v2 on real hardware) --------------------------
#define RAW_UNCACHED_BIT 0x40000000u   // ELPH135: was 0x10000000 on SD1000
#define BLOB_ADDR   0x02FA0000u        // cached alias, ~44KB into the raw buffer for headroom
                                        // (raw_cached measured ~0x02F95130; round up, same margin
                                        // pattern as the SD1000 port's 0x00E80000)
#define RAW_SIZE    0x800000u          // 8MB - proven plenty on SD1000 (DOOM needs ~1-2MB zone +
                                        // ~600KB code); probe already confirmed >=48MB clean here,
                                        // so this is a conservative slice near the blob load point
// A/DOOMRAM.CFG (optional): one decimal number = MB of RAM, counted from the start of the raw buffer, that the launcher may give to
// blob + arena + audio memory. Missing / invalid / below 8 = 8 (exactly the behaviour above); the accepted range and why: doom_runguard.h, docs/reference/RAMMAP.md.
// Measured: a 32 MB canary range 0x03800000-0x057FFFFF stayed INTACT through a DOOM-only session (RAM MAP, 2026-11-23), but Canon DOES write the start of it while
// photos / videos are browsed - so more than 23 MB is only safe while nothing but DOOM runs.
// The vanilla DOOM blob keeps its fixed 6 MB zone; the Boom/PrBoom blob (pb_alloc) uses the whole arena.
// RECOMMENDATION: leave the default 8 MB; 23 MB is only for the heaviest PWADs and large values can make photos show a temporary "Incompatible JPEG" after DOOM
// (docs/LIMITATIONS.md); a small chance of an unforeseen effect on the card cannot be excluded.
static unsigned raw_size = RAW_SIZE;
static void ram_cfg(void) {
    char b[16];
    int fd, r;
    raw_size = RAW_SIZE;
    fd = open("A/DOOMRAM.CFG", O_RDONLY, 0777);
    if (fd < 0) return;
    r = read(fd, b, 15);
    close(fd);
    raw_size = ramcfg_parse(b, r, RAW_SIZE);
}

// A/DOOMYIELD.CFG (optional): one decimal number 0..999 = the minimum real time in ms between two short sleeps that the launcher inserts
// from the frame callback (cb_draw) while the engine runs. WHY: the engine runs inside CHDK's SpyTask (priority 0x19) and Canon's PTP task
// (PTPSessionTASK, priority 0x1f) only gets the CPU when SpyTask sleeps; without these sleeps a USB/PTP host (chdkptp, an ESP32 bridge) hangs
// as soon as the game loop is running. 0 = never yield (the behaviour of every version before the chdkptp patch). 1 = every frame (what the menu's ON uses).
// OFF BY DEFAULT: the sleeps can lower the frame rate, so the player has to ask for them - Settings > "Yield CPU to chdkptp" (asks for confirmation,
// then writes this file; docs/PLAYING.md). Missing / invalid = 0 = OFF. The menu uses 1 ms (after every frame) when it turns the option ON.
#define YIELD_DEFAULT_MS 0u
static unsigned g_yield_ms = YIELD_DEFAULT_MS;
static unsigned g_yield_t0 = 0;
static void yield_cfg(void) {
    char b[8];
    int fd, r, n;
    unsigned v = 0;
    g_yield_ms = YIELD_DEFAULT_MS;
    g_yield_t0 = (unsigned)get_tick_count();
    fd = open("A/DOOMYIELD.CFG", O_RDONLY, 0777);
    if (fd < 0) return;
    r = read(fd, b, 7);
    close(fd);
    for (n = 0; n < r && b[n] >= '0' && b[n] <= '9' && n < 3; n++) v = v * 10u + (unsigned)(b[n] - '0');
    if (n > 0) g_yield_ms = v;
}
static void game_yield(void) {
    unsigned now;
    if (g_yield_ms == 0) return;
    now = (unsigned)get_tick_count();
    if (now - g_yield_t0 >= g_yield_ms) {
        msleep(1);
        g_yield_t0 = (unsigned)get_tick_count();
    }
}

// --- Color packing. 0 = UYVYYY (SD1000-proven; judged correct by eye on the ELPH 135, bug register B3; colour accuracy never measured), 1 = YUYV pairs.
// If DOOM's colors are ever scrambled/swapped on another camera but the picture is otherwise stable
// (not noise), flip this to 1, rebuild, retest. The stride is not a guess (vid_get_viewport_byte_width() is read at runtime).
#define COLOR_FMT_UYVYYY 0
#define COLOR_FMT_YUYV   1
#define COLOR_FMT COLOR_FMT_UYVYYY

static void __attribute__((naked, target("arm"))) icache_invalidate_all(void) {
    asm volatile (
        "mov r0, #0\n\t"
        "mcr p15, 0, r0, c7, c5, 0\n\t"
        "bx  lr\n\t"
    );
}

// D-CACHE CLEAN + INVALIDATE (ARMv5 DIGIC / ARM946E-S). CHDK's dcache_clean_all() only CLEANS (writes the dirty lines back, its own comment says
// "does *not* flush"): every line stays valid in the cache. DOOM runs from the cached alias of the camera's raw buffer, so when it returns the cache still
// holds up to a few KB of DOOM's data (dirty or clean) for addresses that Canon's playback code then reuses (decode buffers, filled by DMA / through the
// uncached alias). Canon then READS stale DOOM data out of the cache, or an old dirty line is written back OVER the new data later - at a random moment, which
// fits "sudden crash after leaving the launcher", a garbage function pointer in Canon's CtrlSrv task and DOOM-looking pointers in its registers
// (A/DOOMCACHE.OFF switches this fix off). Same loop as CHDK's dcache_clean_all, with "clean and invalidate line by index" (c7,c14,2) instead of "clean" (c7,c10,2):
// atomic per line, so it is safe while other tasks run.
static void __attribute__((naked, noinline, target("arm"))) dcache_flush_all(void) {
    asm volatile (
        "mrc    p15, 0, r0, c0, c0, 1\n\t"       // cache type register
        "mov    r0, r0, lsr #18\n\t"
        "ands   r0, r0, #0xF\n\t"                // D-cache size field (0 = no cache)
        "bxeq   lr\n\t"
        "mov    r2, #0x200\n\t"
        "mov    r2, r2, lsl r0\n\t"              // size in bytes = 0x200 << field
        "mov    r3, r2, lsr #2\n\t"              // bytes per segment (4 segments)
        "mov    r1, #0\n\t"                      // segment number in bits 31:30
        "2:\n\t"
        "mov    r0, #0\n\t"
        "1:\n\t"
        "orr    r2, r1, r0\n\t"
        "mcr    p15, 0, r2, c7, c14, 2\n\t"      // clean + invalidate D line by index
        "add    r0, r0, #0x20\n\t"
        "cmp    r0, r3\n\t"
        "bne    1b\n\t"
        "add    r1, r1, #0x40000000\n\t"
        "cmp    r1, #0\n\t"
        "bne    2b\n\t"
        "mcr    p15, 0, r1, c7, c10, 4\n\t"      // drain the write buffer (r1 = 0 here)
        "bx     lr\n\t"
    );
}
static int g_cache_fix = 1;               // 0 when A/DOOMCACHE.OFF exists

// PRIVATE ENGINE STACK. The launcher used to call the blob on the stack of the CHDK task it happens to run in (CHDK creates it with only 0x2000 bytes, "SpyTask"),
// and the real depth was never measured: "stack_max" is only sampled at a few shallow places. PrBoom has frames of 1-2.5 KB (lprintf 2 KB, R_DrawSprite 2.5 KB,
// several PATH_MAX buffers) and the depth depends on the content (DEHACKED parsing, map features), which is exactly what the crashes do: Boom WADs (10x10, BTSX) crash
// when the launcher returns, vanilla ones do not. The Canon task CtrlSrv has a 0x1C00 byte stack, SP 0x598938 in every crash dump, almost empty while it waits, with DOOM-looking
// values in its frames and a garbage PC/CPSR: what you get when another task's overflow overwrites its saved context. So the engine now runs on its own 64 KB stack taken from the
// top of the arena; the stack is painted before the call and the deepest point reached is logged. A/DOOMSTK.OFF = old behaviour (for A/B tests).
#define STK_BYTES 0x10000u
static int g_stk_priv = 0, g_stk_used = 0;
static unsigned int g_stk_base = 0, g_stk_top = 0;
static int __attribute__((naked, noinline, target("arm"))) call_on_stack(void *fn, void *arg, unsigned int top) {
    asm volatile (
        "push   {r4, lr}\n\t"
        "mov    r4, sp\n\t"
        "mov    sp, r2\n\t"            // top of the private stack (8-byte aligned)
        "mov    r12, r0\n\t"
        "mov    r0, r1\n\t"            // the engine's only argument
        "blx    r12\n\t"               // same call as before: bit 0 of fn selects ARM / Thumb
        "mov    sp, r4\n\t"
        "pop    {r4, pc}\n\t"
    );
}

static int launched = 0;
static int logy = 4;
static doom_cb_t cb;                  // must outlive the call (we never return)

static int g_cleared;                 // 1 once the first game frame was drawn (defined again below)

// Last few blob/launcher log lines, kept even while the game is running (the screen is not drawn on then) so the
// "DOOM Exited" screen can say WHY the game stopped (e.g. "W_GetNumForName: F_END not found!" for a bad WAD).
#define LAST_N 6
#define LAST_W 90
static char g_last[LAST_N][LAST_W];
static int  g_nlast = 0;
static int  g_ret = 0;                // 0 = normal exit; <0 = error (blob result, or -1 if the launch aborted before the blob finished)
static void last_add(const char *s) {
    int i, n = 0;
    if (!s || !s[0]) return;
    if (g_nlast == LAST_N) {
        for (i = 1; i < LAST_N; i++) { int k; for (k = 0; k < LAST_W; k++) g_last[i - 1][k] = g_last[i][k]; }
        g_nlast--;
    }
    while (s[n] && n < LAST_W - 1) { g_last[g_nlast][n] = s[n]; n++; }
    g_last[g_nlast][n] = 0;
    g_nlast++;
}
// EVERY console line of the current/last run (g_last keeps only 6): the info screen shows them all, and they go to A/DOOMERR.TXT when the run stops with an error.
static char g_full[12288];
static int  g_full_n = 0;
static void full_add(const char *s) {
    int n = 0;
    if (!s || !s[0]) return;
    while (s[n]) n++;
    if (n > 200) n = 200;
    if (g_full_n + n + 1 > (int)sizeof g_full) {                    // full: drop the oldest ~third (at a line boundary)
        int cut = (int)sizeof g_full / 3, i;
        while (cut < g_full_n && g_full[cut - 1] != '\n') cut++;
        for (i = cut; i < g_full_n; i++) g_full[i - cut] = g_full[i];
        g_full_n -= cut; if (g_full_n < 0) g_full_n = 0;
    }
    { int i; for (i = 0; i < n; i++) g_full[g_full_n++] = s[i]; g_full[g_full_n++] = '\n'; }
}
static void err_log_write(int ret);                                // A/DOOMERR.TXT (defined after doom_clock.h: it stamps the date and time)
static int g_view_req = 0;                                         // open the info screen at the end of the log as soon as the DOOM menu is back
static void scr_log(const char *s) {
    last_add(s); full_add(s);
    if (g_cleared) return;            // game is running: boot/blob log lines must never paint over it
    if (logy > camera_screen.height - 16) {
        draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_left + camera_screen.disp_width - 1,
                       camera_screen.height - 1, MAKE_COLOR(COLOR_BLACK, COLOR_BLACK), RECT_BORDER0 | DRAW_FILLED);
        logy = 4;
    }
    draw_string_scaled(camera_screen.disp_left + 4, logy, s, MAKE_COLOR(COLOR_BLACK, COLOR_WHITE), 1, 1);
    logy += 16;
}

static unsigned int g_paused_ms = 0, g_pause_t0 = 0;   // total real time spent in the settings menu (game time stands still)
static int          g_exit_to = 0;                     // pause menu exits: 1 = back to the DOOM menu (front-end), 2 = CHDK's Games menu
static int          g_force_quit = 0;                  // set by the menu's "Exit DOOM"
static unsigned int cb_ticks(void)            { return (unsigned int)get_tick_count() - g_paused_ms; }
static void         cb_sleep(unsigned int ms) { msleep(ms); }

// --- audio ----------------------------------------------------------------------------------
// log file: RAM buffer, flushed to the card only at the points where the driver calls EA_FLUSH()
// (before firmware calls that could block) - never per line, so playing costs no file IO.
#define LOGSZ      6144
#define LOGFILE    "A/DOOMAUD.TXT"
#define LOGCAP     49152                 // stop writing after this many bytes: audio logging must never slow the game
static char g_alog[LOGSZ];
static int  g_alog_len = 0;
static int  g_alog_total = 0;
static unsigned int g_at0 = 0;

static void alog_flush(void) {
    int fd;
    if (g_alog_len == 0) return;
    if (g_alog_total < LOGCAP) {
        fd = open(LOGFILE, O_WRONLY | O_CREAT, 0777);
        if (fd >= 0) { lseek(fd, 0, 2); write(fd, g_alog, g_alog_len); close(fd); }
        g_alog_total += g_alog_len;
    }
    g_alog_len = 0;
}
static void alog_line(const char *s) {
    char pre[16];
    int n = 0, i;
    if (g_alog_total >= LOGCAP) return;
    sprintf(pre, "%7u ", (unsigned int)get_tick_count() - g_at0);
    while (s[n]) n++;
    if (n > 220) n = 220;
    if (g_alog_len + n + 12 > LOGSZ) alog_flush();
    for (i = 0; pre[i]; i++) g_alog[g_alog_len++] = pre[i];
    for (i = 0; i < n; i++) g_alog[g_alog_len++] = s[i];
    g_alog[g_alog_len++] = '\n';
}

#define EA_LOG(s)    alog_line(s)
#define EA_FLUSH()   alog_flush()
#define EA_NOW()     ((unsigned int)get_tick_count())
#define EA_SLEEP(ms) msleep(ms)

#define VOLFILE "A/DOOMVOL.CFG"
static int vol_load(void) {
    char c = 0;
    int fd = open(VOLFILE, O_RDONLY, 0777), v = -1;
    if (fd >= 0) { if (read(fd, &c, 1) == 1 && c >= '0' && c <= '5') v = c - '0'; close(fd); }
    return v;
}
static void vol_save(int v) {
    char c = (char)('0' + v);
    int fd = open(VOLFILE, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0) { write(fd, &c, 1); close(fd); }
}
static void osd_show(const char *t) {
    draw_string_scaled(camera_screen.disp_left + 4, 4, t, MAKE_COLOR(COLOR_BLACK, COLOR_WHITE), 2, 2);
    vid_bitmap_refresh();
}
static void osd_hide(void) {
    draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_left + 12 * 16 + 8, 40,
                   MAKE_COLOR(COLOR_TRANSPARENT, COLOR_TRANSPARENT), RECT_BORDER0 | DRAW_FILLED);
    vid_bitmap_refresh();
}
static int dmn_key_down(int act);                    // doom_menu_glue.h (included further down)
#define DMN_ACT_VOL_ID   13                          // = A_VOL, checked at compile time in doom_menu_glue.h
#define DAG_KEY_VOL()    dmn_key_down(DMN_ACT_VOL_ID)   // the physical key assigned to 'Volume' (default VIDEO)
#define DAG_VOL_LOAD()   vol_load()
#define DAG_VOL_SAVE(v)  vol_save(v)
#define DAG_OSD(s)       osd_show(s)
#define DAG_OSD_HIDE()   osd_hide()
#include "doom_audio_glue.h"

// --- video: DOOM's 320x200 8-bit palette frame -> the real YUV viewport (not the 8bpp UI
// overlay - same reasoning as SD1000: overlay only has ~14 solid colors, viewport is full color).
// Geometry (w/h/stride) is read at runtime via the platform's real vid_get_viewport_* functions
// - no hardcoded address needed on this camera. Packing format is COLOR_FMT (see above).
static int VP_W, VP_H, VP_BW;

static unsigned char g_y[256];
static signed char   g_u[256], g_v[256];
static unsigned int  g_uv[256];                    // (u + 128) | (v + 128) << 16: ONE load per pixel, and the sums of up to 4 of them cannot overflow a half-word
static int g_engine = 0;                               // 0 = vanilla engine (A/DOOM.BIN), 1 = Boom/MBF engine (A/DOOMBOOM.BIN = PrBoom); A/DOOMENG.CFG keeps the choice
static volatile int g_disp_fast = 0, g_show_fps = 0;   // performance menu: 2x "fast" display with black bars, FPS counter (the DMN_SET_* macros below set them)
static unsigned char *g_row2 = 0;                 // scratch copy of g_row for the rows under the on-screen keyboard
static unsigned char *g_row = 0;                  // one converted row (cached RAM): converted once, then copied to the viewport with word-sized stores
static unsigned short *g_hx = 0;         // viewport column -> DOOM column (malloc'd once geometry known)
static unsigned char  *g_vy = 0;         // viewport row    -> DOOM row
// (g_row / g_row2 are declared above.) ALL FOUR are malloc'd on the first game frame of every run. Before this fix only g_hx and g_vy were freed
// (and only on two of the exit paths), g_row / g_row2 never: ~4 KB of CHDK heap lost per game.
static void free_scratch(void) {
    if (g_hx)   { free(g_hx);   g_hx = 0; }
    if (g_vy)   { free(g_vy);   g_vy = 0; }
    if (g_row)  { free(g_row);  g_row = 0; }
    if (g_row2) { free(g_row2); g_row2 = 0; }
}
static int g_cleared = 0;

static unsigned char g_pal_rgb[768];                 // the engine's palette as sent (r,g,b), kept for the host's video snapshot (mailbox)
static void cb_setpal(const unsigned char *rgb) {
    int i;
    memcpy(g_pal_rgb, rgb, 768);
    for (i = 0; i < 256; i++) {
        int r = rgb[i*3], g = rgb[i*3+1], b = rgb[i*3+2];
        int y = (77*r + 150*g + 29*b) >> 8;
        int u = ((b - y) * 144) >> 8;
        int v = ((r - y) * 183) >> 8;
        if (y < 0) y = 0; else if (y > 255) y = 255;
        if (u < -128) u = -128; else if (u > 127) u = 127;
        if (v < -128) v = -128; else if (v > 127) v = 127;
        g_y[i] = (unsigned char)y; g_u[i] = (signed char)u; g_v[i] = (signed char)v;
        g_uv[i] = (unsigned int)(u + 128) | ((unsigned int)(v + 128) << 16);
    }
}

// DOOM frame (8-bit) -> viewport YUV, using the current palette LUT. Also used by the menu to repaint the frozen frame.
#if COLOR_FMT == COLOR_FMT_UYVYYY
// FULL: the whole 720 px width, the DOOM column of each viewport pixel from g_hx[] (2.25x), chroma averaged over 4 px. Same result as before, fewer loads.
static void conv_row_full(const unsigned char *s, unsigned char *d) {
    int g;
    for (g = 0; g + 3 < VP_W; g += 4) {            // 4 viewport px = one UYVYYY group = 6 bytes
        const unsigned short *h = g_hx + g;
        unsigned int q0 = s[h[0]], q1 = s[h[1]], q2 = s[h[2]], q3 = s[h[3]];
        unsigned int sum = g_uv[q0] + g_uv[q1] + g_uv[q2] + g_uv[q3];
        d[0] = (unsigned char)(((sum & 0xFFFFu) >> 2) - 128u);
        d[1] = g_y[q0];
        d[2] = (unsigned char)(((sum >> 16) >> 2) - 128u);
        d[3] = g_y[q1];
        d[4] = g_y[q2];
        d[5] = g_y[q3];
        d += 6;
    }
}
// FAST: exact 2x (640 px) centred, 40 px black bars: a group is just 2 DOOM pixels, half the work.
static void conv_row_fast(const unsigned char *s, unsigned char *d) {
    int g, groups = VP_W / 4, bar = (VP_W - 640) / 8;      // bar = groups per side (10 for 720)
    for (g = 0; g < bar; g++) { d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d[4] = 0; d[5] = 0; d += 6; }
    for (g = bar; g < groups - bar; g++) {
        unsigned int q0 = s[(g - bar) * 2], q1 = s[(g - bar) * 2 + 1];
        unsigned int sum = g_uv[q0] + g_uv[q1];
        unsigned char u = (unsigned char)(((sum & 0xFFFFu) >> 1) - 128u), v = (unsigned char)(((sum >> 16) >> 1) - 128u);
        d[0] = u; d[1] = g_y[q0]; d[2] = v; d[3] = g_y[q0]; d[4] = g_y[q1]; d[5] = g_y[q1];
        d += 6;
    }
    for (g = groups - bar; g < groups; g++) { d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d[4] = 0; d[5] = 0; d += 6; }
}
#endif

static int  osk_is_open(void);                        // doom_osk.h: on-screen keyboard (defined in doom_osk.h, included further down)
static int  osk_panel_y(void);                       // first viewport row of the keyboard panel
static void osk_compose_row(int r, unsigned char *d);   // composes the keyboard into one converted row (ONE write per pixel: no flicker)
// DOOM frame (8-bit) -> viewport YUV, using the current palette LUT. Also used by the menu to repaint the frozen frame.
// Each DOOM row is converted ONCE into a cached scratch row and copied with memcpy (word stores) to every viewport row that shows it (200 rows -> 240: 40 rows are copies).
static void render_fb(const unsigned char *fb, int w) {
    unsigned char *vp = (unsigned char *)vid_get_viewport_active_buffer();
    int r, last = -1, oy;
    if (!vp || !g_row) return;
    oy = (osk_is_open() && g_row2) ? osk_panel_y() : VP_H + 1;     // rows from oy on get the on-screen keyboard (composited in the scratch row, written once)
    for (r = 0; r < VP_H; r++) {
        int sr = g_vy[r];
        if (sr != last) {
            const unsigned char *s = fb + sr * w;
#if COLOR_FMT == COLOR_FMT_UYVYYY
            if (g_disp_fast && VP_W >= 640) conv_row_fast(s, g_row); else conv_row_full(s, g_row);
#else // COLOR_FMT_YUYV: 2 viewport px = 4 bytes [Y0,U,Y1,V]
            { unsigned char *d = g_row; int g; for (g = 0; g + 1 < VP_W; g += 2) { unsigned int q0 = s[g_hx[g]], q1 = s[g_hx[g+1]]; d[0] = g_y[q0]; d[1] = (unsigned char)(((int)g_u[q0] + g_u[q1]) >> 1); d[2] = g_y[q1]; d[3] = (unsigned char)(((int)g_v[q0] + g_v[q1]) >> 1); d += 4; } }
#endif
            last = sr;
        }
        if (r >= oy) { memcpy(g_row2, g_row, VP_BW); osk_compose_row(r, g_row2); memcpy(vp + r * VP_BW, g_row2, VP_BW); }
        else memcpy(vp + r * VP_BW, g_row, VP_BW);
    }
}

static void vp_fill_rect(unsigned char *vp, int vbw, int x0, int y0, int x1, int y1, unsigned char y);
static void vp_text(unsigned char *vp, int vbw, int sx, int sy, const char *str, int xs, unsigned char luma);
// FPS counter (performance menu): FPS = pictures drawn per second, TPS = the engine's game tics per second (35 = full speed, lower = the game itself is slowed down),
// SKIP = pictures the blob skipped per second to keep up (the frame skip of doomgeneric_chdk.c).
static void fps_overlay(unsigned char *vp) {
    // FPS = pictures drawn per second (last second). TPS = game tics per second averaged over up to the last 4 s, with a decimal (35.0 = full speed): a single 1-second
    // window can only read 34 or 36 when the tic counter is sampled between two tics, so it is averaged. SKIP = pictures skipped per second. MAX = the longest game-loop pass of the last second.
    static unsigned t0 = 0, snap_t[5]; static int frames = 0, fps = 0, sk = 0, sk0 = 0, snap_g[5], ns = 0; static unsigned tps10 = 0;
    unsigned now = get_tick_count();
    char b[56];
    frames++;
    if (t0 == 0) { t0 = now; sk0 = cb.perf_skipped; snap_t[0] = now; snap_g[0] = cb.perf_gametic; ns = 1; }
    if (now - t0 >= 1000) {
        unsigned dt = now - t0; int i;
        fps = (int)(frames * 1000u / dt); sk = (int)((cb.perf_skipped - sk0) * 1000 / (int)dt);
        frames = 0; t0 = now; sk0 = cb.perf_skipped;
        if (ns == 5) { for (i = 1; i < 5; i++) { snap_t[i - 1] = snap_t[i]; snap_g[i - 1] = snap_g[i]; } ns = 4; }
        snap_t[ns] = now; snap_g[ns] = cb.perf_gametic; ns++;
        { unsigned span = snap_t[ns - 1] - snap_t[0]; if (span > 0) tps10 = ((unsigned)(snap_g[ns - 1] - snap_g[0]) * 10000u + span / 2) / span; }   // rounded to 0.1
    }
    sprintf(b, "FPS %d  TPS %u.%u  SKIP %d  MAX %d", fps, tps10 / 10, tps10 % 10, sk, (int)cb.perf_maxms);
    vp_fill_rect(vp, VP_BW, 0, 0, 290, 17, 16);
    vp_text(vp, VP_BW, 4, 1, b, 1, 235);
}

static int g_lastw = 0, g_lasth = 0;
static void mbx_video_frame(const unsigned char *fb, int w, int h);   // defined with the PTP mailbox below
static const unsigned char *g_lastfb = 0;           // the frame the game last drew (kept intact while the menu is open)
static void cb_draw(const unsigned char *fb, int w, int h) {
    g_lastfb = fb; g_lastw = w; g_lasth = h;
    unsigned char *vp = (unsigned char *)vid_get_viewport_active_buffer();
    if (!vp) return;
    if (!g_cleared) {
        // wipe the boot log: TRANSPARENT fill of the whole OSD layer (same as the GBC launcher)
        draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_left + camera_screen.disp_width - 1,
                       camera_screen.height - 1, MAKE_COLOR(COLOR_TRANSPARENT, COLOR_TRANSPARENT), RECT_BORDER0 | DRAW_FILLED);
        vid_bitmap_refresh();
        VP_H  = vid_get_viewport_height();
        VP_BW = vid_get_viewport_byte_width();
        VP_W  = (VP_BW / 6) * 4;      // REAL width from the byte stride (720 px). vid_get_viewport_width()
                                      // reports 360 here -> only the left half of the screen was drawn.
        g_hx = (unsigned short *)malloc(VP_W * sizeof(unsigned short));
        g_vy = (unsigned char  *)malloc(VP_H);
        g_row = (unsigned char *)malloc(VP_BW + 8);
        g_row2 = (unsigned char *)malloc(VP_BW + 8);
        int c; for (c = 0; c < VP_W; c++) g_hx[c] = (unsigned short)(c * w / VP_W);
        int r; for (r = 0; r < VP_H; r++) g_vy[r] = (unsigned char)(r * h / VP_H);
        g_cleared = 1;
    }
    render_fb(fb, w);
    if (g_show_fps) fps_overlay(vp);
    mbx_video_frame(fb, w, h);          // PTP mailbox: copy the frame for a host that watches (only when it asked)
    game_yield();                       // let Canon's lower-priority tasks (PTP / USB) run, see A/DOOMYIELD.CFG
}

// Input: see doom_menu_glue.h (remappable key table, DOOM key callback dmn_getkey, settings menu).

// Quit = hold MENU for 1.2 s (a short press still opens DOOM's own menu). In DOOM's menu, "Quit Game"
// is also confirmed with SET (doomgeneric_chdk.c maps SET to 'y' on that prompt).
#define QUIT_HOLD_MS 1200u
static int g_menu_armed = 0;
static unsigned int g_menu_t0 = 0;
// CHDK's ALT button (conf.alt_mode_button: Playback or Help on this camera, chosen in CHDK's Misc menu). CHDK's keyboard task swallows it
// (kbd_key_release_all) and toggles ALT mode on release, but the GUI task - which is where this blob runs - cannot react while the blob owns the
// CPU, so a press in the middle of the game used to leave CHDK half-switched. kbd_is_key_pressed() reads the PHYSICAL state (kbd_new_state),
// which CHDK does not clear, so we can see the press and leave DOOM at once. The ALT *state* itself (gui_current_alt_state, kbd_blocked) is
// private to CHDK's core and not visible to a module: only this key can be watched, not other ways of leaving ALT (USB remote, scripts).
static int g_alt_seen = 0;           // latched: the ALT button was pressed while DOOM ran (leave like Quit Game; no WAD browser afterwards)
static int alt_down(void) {
    int d = (conf.alt_mode_button != 0) && kbd_is_key_pressed(conf.alt_mode_button);
    if (d) g_alt_seen = 1;
    return d;
}
static int cb_should_quit(void) {
    if (alt_down()) return 1;                                                             // CHDK ALT button
    if (g_force_quit) return 1;                                                           // menu: Exit DOOM
    if (!kbd_is_key_pressed(KEY_MENU)) { g_menu_armed = 1; g_menu_t0 = 0; return 0; }   // must be released once first
    if (!g_menu_armed) return 0;                                                          // still held from launching
    if (!g_menu_t0) g_menu_t0 = (unsigned int)get_tick_count();
    return ((unsigned int)get_tick_count() - g_menu_t0) >= QUIT_HOLD_MS;
}
// FILE-HANDLE BOOKKEEPING (why and how: doom_runguard.h). The engines open the WADs through cb_open; cb_open / cb_close remember the handles and launch() closes
// whatever the engine left open when it returns.
static unsigned g_heapblk = 0;
static int g_heap_before = 0;                                              // KB
// Largest block CHDK's malloc can still hand out, in KB (binary search with malloc/free only: core_get_free_memory() is NOT exported to modules,
// elf2flt refuses it). Logged before and after every game: a number that shrinks from game to game = a heap leak.
static int heap_probe_kb(void) {
    unsigned lo = 0, hi = 8u << 20, mid;
    while (hi - lo > 4096u) { void *q; mid = (lo + hi) / 2; q = malloc(mid); if (q) { free(q); lo = mid; } else hi = mid; }
    return (int)(lo / 1024u);
}
static int cb_open_raw(const char *path, int wr) {
    if ((path[0] == 'A' || path[0] == 'a') && path[1] == '/') {          // already a full card path (WAD chosen in the browser)
        char full[80]; int k = 0; while (path[k] && k < 79) { full[k] = path[k]; k++; } full[k] = 0;
        return open(full, wr ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY, 0777);
    }
    const char *base = path, *q;
    for (q = path; *q; q++) if (*q == '/' || *q == '\\') base = q + 1;
    char buf[80];
    int i = 0; buf[0] = 'A'; buf[1] = '/';
    while (base[i] && i < 76) { buf[i + 2] = base[i]; i++; }
    buf[i + 2] = 0;
    return open(buf, wr ? (O_WRONLY | O_CREAT | O_TRUNC) : O_RDONLY, 0777);
}
static int cb_open(const char *path, int wr) { return fdt_open(cb_open_raw(path, wr)); }
static int cb_read(int fd, void *b, int n)   { return read(fd, b, n); }
static int cb_write(int fd, const void *b, int n) { return write(fd, (void *)b, n); }
static int cb_lseek(int fd, int off, int wh) { return lseek(fd, off, wh); }
static int cb_close(int fd) { return fdt_close(fd); }


// --- "DOOM Exited" screen: text written straight into the YUV viewport (same technique and font
// as the GBC launcher; the OSD layer would be redrawn over by CHDK almost immediately).
#include "doom_font8x16.h"
static void vp_put_pixel_white(unsigned char *vp, int vbw, int px, int py) {
    int block = px / 4, rem = px % 4;
    int off = block * 6 + (rem == 0 ? 1 : (rem == 1 ? 3 : (rem == 2 ? 4 : 5)));
    if (px < 0 || py < 0 || off < 0 || off >= vbw) return;
    vp[py * vbw + off] = 0xFF;
}
static void vp_draw_string_scaled_yuv(int sx, int sy, const char *str, int scale) {
    unsigned char *vp = (unsigned char *)vid_get_viewport_active_buffer();
    int vbw = vid_get_viewport_byte_width(), vh = vid_get_viewport_height();
    if (!vp) return;
    while (*str) {
        unsigned char c = (unsigned char)*str++;
        const unsigned char *gl;
        int cy, cx, dy, dx;
        if (c < 32 || c > 126) c = ' ';
        gl = font8x16_ascii[c - 32];
        for (cy = 0; cy < 16; cy++)
            for (cx = 0; cx < 8; cx++)
                if (gl[cy] & (0x80 >> cx))
                    for (dy = 0; dy < scale; dy++)
                        for (dx = 0; dx < scale; dx++)
                            if (sy + cy * scale + dy < vh) vp_put_pixel_white(vp, vbw, sx + cx * scale + dx, sy + cy * scale + dy);
        sx += 8 * scale;
    }
}
static void show_exited_screen(void) {
    unsigned char *vp = (unsigned char *)vid_get_viewport_active_buffer();
    int t;
    // MENU/SET may still be physically held: wait (max 2 s) so the press does not leak into Canon's firmware
    for (t = 0; t < 100 && (kbd_is_key_pressed(KEY_MENU) || kbd_is_key_pressed(KEY_SET)); t++) msleep(20);
    free_scratch();
    g_cleared = 0;
    draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_left + camera_screen.disp_width - 1,
                   camera_screen.height - 1, MAKE_COLOR(COLOR_TRANSPARENT, COLOR_TRANSPARENT), RECT_BORDER0 | DRAW_FILLED);
    if (vp) {
        int vh = vid_get_viewport_height(), vbw = vid_get_viewport_byte_width(), y0 = vh / 2 - 50, k;
        int err = (g_ret != 0);
        for (k = 0; k < vbw * vh; k++) vp[k] = 0;          // black
        if (err && g_nlast > 0) y0 = 4;                     // make room for the last DOOM messages below
        vp_draw_string_scaled_yuv(20, y0,      err ? "DOOM stopped (error)." : "DOOM Exited.", 2);
        vp_draw_string_scaled_yuv(20, y0 + 36, "Press MENU or change photo", 2);
        vp_draw_string_scaled_yuv(20, y0 + 68, "to restore LiveView.", 2);
        if (err && g_nlast > 0) {
            int i, ly = y0 + 108, maxc = ((vbw / 6) * 4) / 8 - 5;   // chars that fit at scale 1
            vp_draw_string_scaled_yuv(20, ly, "Last DOOM messages:", 1);
            ly += 18;
            for (i = 0; i < g_nlast && ly + 16 <= vh; i++, ly += 16) {
                char line[LAST_W]; int n = 0;
                while (g_last[i][n] && n < maxc && n < LAST_W - 1) { line[n] = g_last[i][n]; n++; }
                line[n] = 0;
                vp_draw_string_scaled_yuv(20, ly, line, 1);
            }
        }
    }
    gui_default_kbd_process_menu_btn();
    gui_set_need_restore();
    vid_bitmap_refresh();
}


// --- in-game settings menu: drawing + glue to the CHDK API ------------------------------------------------------
// The menu is painted straight into the YUV viewport (the same layer as the game frame - the OSD layer is not reliably
// refreshed while the blob owns the CPU). Rows are collected first and the panel is only repainted when something
// changed (hash of the content), so an idle menu does not flicker.
static unsigned phys_mask(void);

static void vp_set_y(unsigned char *vp, int vbw, int px, int py, unsigned char y) {
#if COLOR_FMT == COLOR_FMT_UYVYYY
    int off = (px / 4) * 6 + ((px & 3) == 0 ? 1 : ((px & 3) == 1 ? 3 : ((px & 3) == 2 ? 4 : 5)));
#else
    int off = (px / 2) * 4 + ((px & 1) ? 2 : 0);
#endif
    if (px < 0 || py < 0 || off < 0 || off >= vbw) return;
    vp[py * vbw + off] = y;
}
static void vp_fill_rect(unsigned char *vp, int vbw, int x0, int y0, int x1, int y1, unsigned char y) {
    int py, g;
    for (py = y0; py <= y1; py++) {
#if COLOR_FMT == COLOR_FMT_UYVYYY
        for (g = x0 / 4; g <= x1 / 4; g++) {
            unsigned char *d = vp + py * vbw + g * 6;
            if (g * 6 + 5 >= vbw) break;
            d[0] = 0; d[1] = y; d[2] = 0; d[3] = y; d[4] = y; d[5] = y;      // chroma 0 = neutral (signed)
        }
#else
        for (g = x0 / 2; g <= x1 / 2; g++) {
            unsigned char *d = vp + py * vbw + g * 4;
            if (g * 4 + 3 >= vbw) break;
            d[0] = y; d[1] = 0; d[2] = y; d[3] = 0;
        }
#endif
    }
}
static void vp_text(unsigned char *vp, int vbw, int sx, int sy, const char *str, int xs, unsigned char luma) {
    while (*str) {
        unsigned char c = (unsigned char)*str++;
        const unsigned char *gl;
        int cy, cx, dx;
        if (c < 32 || c > 126) c = ' ';
        gl = font8x16_ascii[c - 32];
        for (cy = 0; cy < 16; cy++)
            for (cx = 0; cx < 8; cx++)
                if (gl[cy] & (0x80 >> cx))
                    for (dx = 0; dx < xs; dx++) vp_set_y(vp, vbw, sx + cx * xs + dx, sy + cy, luma);
        sx += 8 * xs;
    }
}

// clock / date / battery widget (doom_clock.h, included after doom_fe_draw.h)
static unsigned clock_key(void);
static void clock_draw(int x, int y, int hx);
static void clock_draw_pause(unsigned char *vp);
#define UI_ROWS 12
static char ui_title[48], ui_row_txt[UI_ROWS][48], ui_foot[64];
static unsigned char ui_row_used[UI_ROWS], ui_row_sel[UI_ROWS], ui_row_dim[UI_ROWS];   // dim = the row does not apply to the engine in use: drawn in a dimmer colour
static unsigned int ui_hash_last = 0;
static int ui_force = 1;

static void ui_copy(char *d, const char *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0; }
static void ui_begin(const char *title) {
    int i;
    for (i = 0; i < UI_ROWS; i++) { ui_row_used[i] = 0; ui_row_sel[i] = 0; ui_row_dim[i] = 0; }
    ui_copy(ui_title, title, sizeof ui_title);
    ui_foot[0] = 0;
}
static void ui_row(int slot, const char *t, int sel) {
    if (slot < 0 || slot >= UI_ROWS) return;
    ui_copy(ui_row_txt[slot], t, sizeof ui_row_txt[0]);
    ui_row_used[slot] = 1; ui_row_sel[slot] = (unsigned char)(sel ? 1 : 0); ui_row_dim[slot] = 0;
}
static void ui_row_dimmed(int slot, const char *t, int sel) { ui_row(slot, t, sel); if (slot >= 0 && slot < UI_ROWS) ui_row_dim[slot] = 1; }
static void ui_end(const char *footer) {
    unsigned int h = 2166136261u;
    int i, j, xs, x0, x1;
    unsigned char *vp;
    ui_copy(ui_foot, footer, sizeof ui_foot);
    for (j = 0; ui_title[j]; j++) h = (h ^ (unsigned char)ui_title[j]) * 16777619u;
    for (i = 0; i < UI_ROWS; i++) if (ui_row_used[i]) {
        h = (h ^ (unsigned)(i + 1) ^ ((unsigned)ui_row_sel[i] << 8) ^ ((unsigned)ui_row_dim[i] << 9)) * 16777619u;
        for (j = 0; ui_row_txt[i][j]; j++) h = (h ^ (unsigned char)ui_row_txt[i][j]) * 16777619u;
    }
    for (j = 0; ui_foot[j]; j++) h = (h ^ (unsigned char)ui_foot[j]) * 16777619u;
    h = (h ^ clock_key()) * 16777619u;                              // repaint when the minute / date / battery % changes
    if (h == ui_hash_last && !ui_force) return;                     // nothing changed: leave the screen alone
    ui_hash_last = h; ui_force = 0;
    if (!g_cleared || VP_W <= 0) return;                            // no game frame yet: nothing to draw on
    if (g_lastfb) render_fb(g_lastfb, g_lastw);                     // repaint the frozen game frame under the panel
    vp = (unsigned char *)vid_get_viewport_active_buffer();
    if (!vp) return;
    xs = (VP_W >= 640) ? 2 : 1;
    x0 = 16; x1 = VP_W - 17;
    vp_fill_rect(vp, VP_BW, x0, 4, x1, VP_H - 5, 0x1C);             // dark panel
    vp_fill_rect(vp, VP_BW, x0, 26, x1, 27, 0x90);                  // line under the title
    vp_text(vp, VP_BW, 24, 6, ui_title, xs, 0xFF);
    for (i = 0; i < UI_ROWS; i++) if (ui_row_used[i]) {
        int y = 30 + i * 16;
        if (ui_row_sel[i]) { vp_fill_rect(vp, VP_BW, x0 + 4, y, x1 - 4, y + 15, 0x78); vp_text(vp, VP_BW, 24, y, ">", xs, 0xFF); }
        vp_text(vp, VP_BW, 24 + 8 * xs * 2, y, ui_row_txt[i], xs, ui_row_dim[i] ? (ui_row_sel[i] ? 0x98 : 0x60) : (ui_row_sel[i] ? 0xFF : 0xC8));   // dim rows: grey
    }
    vp_text(vp, VP_BW, 24, VP_H - 26, ui_foot, xs, 0xA8);
    { int last = -1; for (i = 0; i < UI_ROWS; i++) if (ui_row_used[i]) last = i;
      if (30 + (last + 1) * 16 <= VP_H - 70) clock_draw_pause(vp); }  // only when it fits below the rows (not on the long remap list)
}

static int cfg_load(const char *name, char *buf, int max) {
    char path[32]; int fd, n = 0, i = 0;
    path[0] = 'A'; path[1] = '/';
    while (name[i] && i < 28) { path[i + 2] = name[i]; i++; }
    path[i + 2] = 0;
    fd = open(path, O_RDONLY, 0777);
    if (fd < 0) return -1;
    n = read(fd, buf, max);
    close(fd);
    return n;
}
static void cfg_save(const char *name, const char *buf, int len) {
    char path[32]; int fd, i = 0;
    path[0] = 'A'; path[1] = '/';
    while (name[i] && i < 28) { path[i + 2] = name[i]; i++; }
    path[i + 2] = 0;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0) { write(fd, (void *)buf, len); close(fd); }
}
static void menu_enter(void) { g_pause_t0 = (unsigned int)get_tick_count(); dag.key_lock = 1; ui_force = 1; }
static void menu_leave(void) { g_paused_ms += (unsigned int)get_tick_count() - g_pause_t0; dag.key_lock = 0; }
static int alt_phys(void);

#define DMN_NOW()         ((unsigned int)get_tick_count())
#define DMN_KEYS()        phys_mask()
#define DMN_SLEEP(ms)     msleep(ms)
#define DMN_PUMP()        dag_pump()
#define DMN_UI_BEGIN(t)   ui_begin(t)
#define DMN_UI_ROW(s,t,x) ui_row((s), (t), (x))
#define DMN_UI_ROW_DIM(s,t,x) ui_row_dimmed((s), (t), (x))   // same, drawn dim: the row has no effect on the engine in use
#define DMN_ENGINE()      (g_engine)                         // 0 = vanilla (DOOM.BIN), 1 = Boom (DOOMBOOM.BIN): the engine that is running
#define DMN_UI_END(f)     ui_end(f)
#define DMN_CFG_LOAD(n,b,m) cfg_load((n), (b), (m))
#define DMN_CFG_SAVE(n,b,l) cfg_save((n), (b), (l))
#define DMN_AUTOSAVE_DESC(i) (cb.autosave_desc[(i)])        // description of the level-start (i = 0) / timed (i = 1) hidden slot, "" = none; filled by the engine
#define DMN_AUTOSAVE_LOAD(k) (cb.load_request = (k))        // 1 = load the level-start save, 2 = load the timed save: the engine acts on it at its next frame
#define DMN_RAM_MB()      ((int)(raw_size >> 20))             // MB the launcher gave to this run (A/DOOMRAM.CFG, 8 when missing)
#define DMN_YIELD_GET()   ((int)g_yield_ms)                  // A/DOOMYIELD.CFG as yield_cfg() read it (0 = OFF)
#define DMN_SET_YIELD(ms) (g_yield_ms = (unsigned)(ms), g_yield_t0 = (unsigned)get_tick_count())   // applies at once, no restart
#define DMN_VOL_GET()     (dag.vol)
#define DMN_VOL_SET(v)    dag_change_volume(v)
#define DMN_SET_SFX(s)    (cb.snd_sfx_scale = (s))
#define DMN_SET_AUTOSAVE(m) (cb.autosave_min = (m))
#define DMN_SET_LEVELSAVE(o) (cb.levelsave = (o))
static void engine_toggle(void);
#define FE_ENGINE()        (g_engine)
#define FE_ENGINE_TOGGLE() engine_toggle()
#define DMN_SET_DETAIL(l)  (cb.perf_detail_low = (l))
#define DMN_SET_MUSICQ(l)  (cb.perf_music_light = (l))
#define DMN_SET_DISPLAY(f) (g_disp_fast = (f))
#define DMN_SET_FPS(o)     (g_show_fps = (o))
#define DMN_SET_MUSIC(s)  (cb.snd_music_scale = (s))
#define DMN_BLIP()        do { if (cb.snd_blip) cb.snd_blip(); } while (0)
#define DMN_EXIT()        (g_force_quit = 1)
#define DMN_EXIT_TO(k)    (g_exit_to = (k), g_force_quit = 1)   // pause menu: leave the game for the DOOM menu (1) or CHDK's Games menu (2); run_game() acts on it
#define DMN_MENU_ENTER()  menu_enter()
#define DMN_MENU_LEAVE()  menu_leave()
#define DMN_ALT_PHYS()    alt_phys()
#define DMN_ALT_DOWN()    alt_down()
#include "doom_menu_glue.h"
typedef char dmn_vol_id_check[(A_VOL == DMN_ACT_VOL_ID) ? 1 : -1];   // DAG_KEY_VOL() hard-codes this id

static unsigned phys_mask(void) {
    static const long K[DMN_NPHYS] = {
        [DMN_K_UP] = KEY_UP, [DMN_K_DOWN] = KEY_DOWN, [DMN_K_LEFT] = KEY_LEFT, [DMN_K_RIGHT] = KEY_RIGHT,
        [DMN_K_SET] = KEY_SET, [DMN_K_MENU] = KEY_MENU, [DMN_K_HALF] = KEY_SHOOT_HALF, [DMN_K_FULL] = KEY_SHOOT_FULL,
        [DMN_K_ZIN] = KEY_ZOOM_IN, [DMN_K_ZOUT] = KEY_ZOOM_OUT, [DMN_K_PLAY] = KEY_PLAYBACK, [DMN_K_HELP] = KEY_HELP,
        [DMN_K_VIDEO] = KEY_VIDEO };
    unsigned m = 0; int i;
    for (i = 0; i < DMN_NPHYS; i++) if (kbd_is_key_pressed(K[i])) m |= 1u << i;
    return m;
}
// the physical key CHDK itself uses as ALT button (Playback or Help): CHDK may swallow it or leave the game
static int alt_phys(void) {
    if (conf.alt_mode_button == KEY_PLAYBACK) return DMN_K_PLAY;
    if (conf.alt_mode_button == KEY_HELP) return DMN_K_HELP;
    return -1;
}

#include "doom_fe_draw.h"            // front-end menu: card access, colour drawing, FE_* hooks (+ doom_fe_glue.h logic)
#include "doom_osk.h"               // on-screen QWERTY keyboard (needs the glue above and the fe_* drawing)
#include "doom_clock.h"              // clock / date / battery widget for both menus
static void engine_load(void) { char b[40]; int n = card_read("DOOMENG.CFG", b, (int)sizeof b - 1), i; g_engine = 0; if (n > 0) { for (i = 0; i + 3 < n; i++) if ((b[i] | 32) == 'b' && (b[i+1] | 32) == 'o' && (b[i+2] | 32) == 'o' && (b[i+3] | 32) == 'm') g_engine = 1; } }
static void engine_toggle(void) { static const char *const nm[2] = { "ENGINE=VANILLA\n", "ENGINE=BOOM\n" }; g_engine ^= 1; cfg_save("DOOMENG.CFG", nm[g_engine], g_engine ? 12 : 15); }
#include "doom_logview.h"            // full-screen info / log / "run anyway?" screen

// A/DOOMERR.TXT: appended after every run that ended with an error (all console lines + result code + date/time); started over when it passes 60 KB
static void err_log_write(int ret) {
    char h[100]; int fd; long sz; clock_t_now t;
    clock_read(&t);
    sprintf(h, "==== DOOM stopped, result=%d  %02d/%02d/%04d %02d:%02d ====\n", ret, t.dd, t.mo, t.yy, t.hh, t.mm);
    fd = open("A/DOOMERR.TXT", O_WRONLY | O_CREAT, 0777);
    if (fd < 0) return;
    sz = lseek(fd, 0, 2);
    if (sz > 60000) { close(fd); fd = open("A/DOOMERR.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0777); if (fd < 0) return; }
    write(fd, h, strlen(h));
    if (g_full_n > 0) write(fd, g_full, g_full_n);
    write(fd, "\n", 1);
    close(fd);
}


// A/DOOMLAST.TXT breadcrumb for the LAUNCHER side (the blob writes the same file while the game runs): survives a panic.
// ---- PTP MAILBOX (phase A) --------------------------------------------------------------------------------------------------
// A 4 KB block of RAM, at a FIXED address, that a PTP host (chdkptp on a PC, later an ESP32-S3) reads/writes with CHDK's GetMemory / SetMemory
// while the game runs. Layout, key words and test scripts: docs/reference/PTP-MAILBOX.md. The engine is NOT involved: the launcher turns the
// host's commands into ordinary DOOM key events inside the key callback (cb.get_key = mbx_getkey).
// Address: MBX_ADDR = 0x02F9F000, inside the idle Canon raw buffer, 4 KB below the blob (the 44 KB gap between the raw buffer start and
// BLOB_ADDR is unused). The launcher accesses it ONLY through the uncached alias (Canon's PTP DMA reads/writes RAM directly, never the cache).
// The host should use the cached address 0x02F9F000 in PTP (same RAM). A/DOOMMBX.OFF (any content) = no mailbox.
#define MBX_ADDR      (BLOB_ADDR - 0x1000u)
#define MBX_MAGIC     0x58424D44u            // "DMBX" read as little-endian bytes 44 4D 42 58
#define MBX_VERSION   2u
#define MBX_BYTES     0x1000u
// word indexes (32-bit, little-endian). Header flags (word 5): bit2 = the engine's frame was bigger than the snapshot buffer (video off).
#define MBX_W_MAGIC   0                      // written LAST at start, cleared when the engine returns
#define MBX_W_VERSION 1
#define MBX_W_SIZE    2
#define MBX_W_FRAMES  3                      // +1 per key-poll cycle (= per game frame): heartbeat of the game
#define MBX_W_TICKS   4                      // game clock in ms (same clock the engine uses)
#define MBX_W_FLAGS   5                      // bit0 = engine running, bit1 = a command ring overflow happened
#define MBX_W_RES6    6                      // reserved (v1: command write counter; v2: the host writes no counter, each command carries its own tag)
#define MBX_W_CMD_RD  7                      // LAUNCHER writes: number of commands consumed so far (the acknowledge)
#define MBX_W_PC_HB   8                      // HOST increments now and then as a heartbeat (only used by the watchdog)
#define MBX_W_WDOG_MS 9                      // HOST writes: 0 = off; else release all injected keys after this many ms without host activity
#define MBX_W_NKEYS   10                     // LAUNCHER: how many key events were injected so far
#define MBX_W_EVT_WR  11                     // LAUNCHER: number of events posted so far (free-running; the host detects loss itself: jump > MBX_EVT_N)
#define MBX_W_VID_FLAGS 12                   // LAUNCHER: bit0 = the video snapshot buffer exists
#define MBX_W_VID_ADDR  13                   // LAUNCHER: PTP address of the snapshot buffer (0 = none)
#define MBX_W_VID_SIZE  14                   // LAUNCHER: bytes to read from there in ONE GetMemory
#define MBX_W_VID_MS    15                   // HOST writes: minimum ms between snapshots; 0 = video off (default, costs nothing)
#define MBX_W_VID_SEQ   16                   // LAUNCHER: sequence number of the last complete snapshot
#define MBX_W_VID_W     17                   // LAUNCHER: width of that snapshot
#define MBX_W_VID_H     18                   // LAUNCHER: height of that snapshot
#define MBX_EVT_OFF   32                     // word index of the event ring: 64 entries (words 32..95), directly after the header: ONE GetMemory of 384 bytes reads header + events
#define MBX_EVT_N     64u
#define MBX_CMD_OFF   128                    // word index of the command ring: 256 entries (words 128..383)
#define MBX_CMD_N     256u
#define MBX_PER_FRAME 32                     // at most this many host commands are turned into key events per frame
// command word: bits 31..16 = TAG = 0x8000 | (command index & 0x7FFF) (an entry is valid only when its tag matches the index the launcher waits for, so the host
// needs no write counter: ONE SetMemory per exchange), bits 7..0 = DOOM key code (doomkeys.h values, same as DK_* above), bit 8 = 1 key down / 0 key up,
// bit 15 = RELEASE ALL injected keys. Event word (launcher -> host): bits 31..28 = type (1 = key the engine received from the launcher, bit 8 = down,
// bits 7..0 = key; 2..14 reserved for phase B), bits 27..16 = game clock in ms modulo 4096, bits 15..0 = payload.
static volatile unsigned int *g_mbx = 0;
static unsigned int g_mbx_down[8];           // 256-bit set: keys the host holds down right now
static unsigned int g_mbx_new[8];            // 256-bit set: keys whose DOWN was injected in the CURRENT frame (their UP waits for the next frame)
static int  g_mbx_drain = 0, g_mbx_budget = 0, g_mbx_relall = 0;
static unsigned int g_mbx_seen_hb = 0, g_mbx_act_t = 0;
// ---- VIDEO SNAPSHOT: when the host writes a non-zero interval into MBX_W_VID_MS, cb_draw copies the finished 8-bit frame + palette into a launcher-owned
// buffer (malloc'd once, written ONLY through the uncached alias so Canon's PTP DMA sees it and no cache line can overwrite it later), at most once per
// interval. The host reads the whole buffer with ONE GetMemory (address and size are in the header) and accepts it only if seq_a == seq_b != 0:
// seq_b is cleared before a copy and both are set after it, so a read that overlaps a copy is detected.
// Buffer layout, byte offsets (all multiples of 64): 0 seq_a, 4 w, 8 h | 64 palette (256 x r,g,b) | 832 pixels (w*h <= VID_MAXPIX) | VID_TAIL seq_b.
#define VID_MAXPIX  64000u                   // 320 x 200
#define VID_PAL     64u
#define VID_PIX     832u
#define VID_TAIL    (VID_PIX + VID_MAXPIX)   // 64832
#define VID_TOTAL   (VID_TAIL + 64u)         // 64896
static unsigned char *g_vid_raw = 0, *g_vid = 0;
static unsigned int g_vid_t0 = 0;
static void mbx_init(unsigned int raw) {
    unsigned int i; volatile unsigned int *m;
    g_mbx = 0; g_vid_raw = 0; g_vid = 0; g_vid_t0 = 0;
    if (raw > MBX_ADDR) return;                                              // the raw buffer must start below the mailbox
    { int fd = open("A/DOOMMBX.OFF", O_RDONLY, 0777); if (fd >= 0) { close(fd); return; } }
    m = (volatile unsigned int *)(MBX_ADDR | RAW_UNCACHED_BIT);
    for (i = 0; i < MBX_BYTES / 4u; i++) m[i] = 0;
    for (i = 0; i < 8; i++) { g_mbx_down[i] = 0; g_mbx_new[i] = 0; }
    g_mbx_drain = 0; g_mbx_budget = 0; g_mbx_relall = 0; g_mbx_seen_hb = 0; g_mbx_act_t = (unsigned int)get_tick_count();
    m[MBX_W_VERSION] = MBX_VERSION; m[MBX_W_SIZE] = MBX_BYTES; m[MBX_W_FLAGS] = 1u;
    g_vid_raw = (unsigned char *)malloc(VID_TOTAL + 64u);                    // after the cache flush: no stale cache line of an old owner can overwrite it
    if (g_vid_raw) {
        volatile unsigned int *u;
        g_vid = (unsigned char *)(((unsigned int)g_vid_raw + 63u) & ~63u);
        u = (volatile unsigned int *)((unsigned int)g_vid | RAW_UNCACHED_BIT);
        u[0] = 0; u[VID_TAIL / 4u] = 0;
        m[MBX_W_VID_FLAGS] = 1u; m[MBX_W_VID_ADDR] = (unsigned int)g_vid; m[MBX_W_VID_SIZE] = VID_TOTAL;
    }
    m[MBX_W_MAGIC] = MBX_MAGIC;                                              // last: the host only trusts the block once the magic is there
    g_mbx = m;
}
static void mbx_exit(void) {
    if (!g_mbx) return;
    g_mbx[MBX_W_FLAGS] = 0u; g_mbx[MBX_W_MAGIC] = 0u;
    g_mbx = 0;
    if (g_vid_raw) { free(g_vid_raw); g_vid_raw = 0; g_vid = 0; }
}
static void mbx_frame_begin(void) {                                          // once per key-poll cycle, i.e. per game frame
    unsigned int now = cb_ticks(), wd;
    g_mbx[MBX_W_FRAMES] = g_mbx[MBX_W_FRAMES] + 1u;
    g_mbx[MBX_W_TICKS] = now;
    g_mbx_budget = MBX_PER_FRAME;
    { unsigned int k; for (k = 0; k < 8; k++) g_mbx_new[k] = 0; }
    {   unsigned int hb = g_mbx[MBX_W_PC_HB];                              // host activity = a changed heartbeat, or (in mbx_next) a consumed command
        if (hb != g_mbx_seen_hb) { g_mbx_seen_hb = hb; g_mbx_act_t = now; } }
    wd = g_mbx[MBX_W_WDOG_MS];                                               // watchdog: a host that vanished must not leave FIRE / forward stuck
    if (wd && (now - g_mbx_act_t) > wd) {
        unsigned int k; for (k = 0; k < 8; k++) if (g_mbx_down[k]) { g_mbx_relall = 1; break; }
    }
}
static void mbx_video_frame(const unsigned char *fb, int w, int h) {
    volatile unsigned int *u; unsigned int ms, now, seq, n;
    if (!g_mbx || !g_vid) return;
    ms = g_mbx[MBX_W_VID_MS];
    if (!ms) return;
    if (ms < 30u) ms = 30u;                                                  // never more often than ~33 per second
    now = cb_ticks();
    if (now - g_vid_t0 < ms) return;
    if (w <= 0 || h <= 0 || (unsigned int)w * (unsigned int)h > VID_MAXPIX) { g_mbx[MBX_W_FLAGS] = g_mbx[MBX_W_FLAGS] | 4u; return; }
    g_vid_t0 = now;
    n = (unsigned int)w * (unsigned int)h;
    seq = g_mbx[MBX_W_VID_SEQ] + 1u;
    u = (volatile unsigned int *)((unsigned int)g_vid | RAW_UNCACHED_BIT);
    u[VID_TAIL / 4u] = 0;                                                    // invalidate first
    u[1] = (unsigned int)w; u[2] = (unsigned int)h;
    memcpy((void *)((unsigned int)u + VID_PAL), g_pal_rgb, 768);
    memcpy((void *)((unsigned int)u + VID_PIX), fb, n);
    u[0] = seq; u[VID_TAIL / 4u] = seq;                                      // complete
    g_mbx[MBX_W_VID_W] = (unsigned int)w; g_mbx[MBX_W_VID_H] = (unsigned int)h; g_mbx[MBX_W_VID_SEQ] = seq;
}
static void mbx_evpost(unsigned int type, unsigned int payload) {
    unsigned int n = g_mbx[MBX_W_EVT_WR];
    g_mbx[MBX_EVT_OFF + (n & (MBX_EVT_N - 1u))] = (type << 28) | ((cb_ticks() & 0xFFFu) << 16) | (payload & 0xFFFFu);
    g_mbx[MBX_W_EVT_WR] = n + 1u;                                           // after the slot: a reader that sees the new count also sees the slot
}
static int mbx_next(int *pressed, unsigned char *key) {                       // next injected event, 0 = none left this frame
    for (;;) {
        if (g_mbx_relall) {
            unsigned int k, left = 0;
            for (k = 0; k < 256u; k++) if (g_mbx_down[k >> 5] & (1u << (k & 31u))) {
                if (g_mbx_new[k >> 5] & (1u << (k & 31u))) { left = 1; continue; }     // went down in this frame: the game must see it held for one frame first
                g_mbx_down[k >> 5] &= ~(1u << (k & 31u));
                *pressed = 0; *key = (unsigned char)k; return 1;
            }
            if (left) return 0;                                                       // finish the release next frame (relall stays set)
            g_mbx_relall = 0;
        }
        if (g_mbx_budget <= 0) return 0;
        {   unsigned int rd = g_mbx[MBX_W_CMD_RD], w, t, d;
            for (;;) {                                                       // find the entry that carries the tag of command number rd
                w = g_mbx[MBX_CMD_OFF + (rd & (MBX_CMD_N - 1u))];
                t = w >> 16;
                if (!(t & 0x8000u)) return 0;                                // empty slot
                d = (t - rd) & 0x7FFFu;                                      // (tag index - rd) modulo 32768
                if (d == 0) break;                                           // that is the one
                if (d >= 0x4000u || (d & (MBX_CMD_N - 1u))) return 0;       // older entry still in the slot: the new one has not arrived yet
                rd++; g_mbx[MBX_W_FLAGS] = g_mbx[MBX_W_FLAGS] | 2u;          // the host lapped the ring: command rd was overwritten, skip it
            }
            if (!(w & 0x8100u) && (g_mbx_new[(w & 255u) >> 5] & (1u << (w & 31u)))) return 0;   // UP of a key that went down in THIS frame: DOOM samples held keys once per tic, so a same-frame down+up is never seen (no shot); wait for the next frame
            g_mbx[MBX_W_CMD_RD] = rd + 1u;
            g_mbx_act_t = g_mbx[MBX_W_TICKS];
            g_mbx_budget--;
            if (w & 0x8000u) { g_mbx_relall = 1; continue; }
            {   unsigned int k = w & 255u;
                if (w & 0x100u) { g_mbx_down[k >> 5] |= (1u << (k & 31u)); g_mbx_new[k >> 5] |= (1u << (k & 31u)); } else g_mbx_down[k >> 5] &= ~(1u << (k & 31u));
                *pressed = (w & 0x100u) ? 1 : 0; *key = (unsigned char)k;
                g_mbx[MBX_W_NKEYS] = g_mbx[MBX_W_NKEYS] + 1u;
                return 1; }
        }
    }
}
// DOOM's key callback: first the physical keys (dmn_getkey, unchanged), then the events the host wrote into the mailbox.
static int mbx_getkey(int *pressed, unsigned char *key) {
    if (!g_mbx) return dmn_getkey(pressed, key);
    if (!g_mbx_drain) {
        if (dmn_getkey(pressed, key)) { mbx_evpost(1u, (*pressed ? 0x100u : 0u) | *key); return 1; }
        g_mbx_drain = 1; mbx_frame_begin();
    }
    if (mbx_next(pressed, key)) return 1;
    g_mbx_drain = 0;
    return 0;
}

static void launch_crumb(const char *a, const char *b, int n) {
    char l[200]; int q = 0, fd; const char *t;
    for (t = a; *t && q < 90; t++) l[q++] = *t;
    for (t = b ? b : ""; *t && q < 180; t++) l[q++] = *t;
    l[q++] = ' '; { char d[12]; int k = 0, neg = n < 0; unsigned u = neg ? (unsigned)-n : (unsigned)n; if (!u) d[k++] = '0'; while (u) { d[k++] = (char)('0' + u % 10); u /= 10; } if (neg) l[q++] = '-'; while (k) l[q++] = d[--k]; }
    l[q++] = '\n';
    fd = open("A/DOOMLAST.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0) { write(fd, l, q); close(fd); }
}
static void launch_crumb_add(const char *a, int n1, int n2, int n3) {    // APPENDS a line to A/DOOMLAST.TXT (the engine's own last line, with arena used/free/peak, stays above it)
    char l[160]; int q = 0, fd; const char *t; int v[3], i;
    v[0] = n1; v[1] = n2; v[2] = n3;
    for (t = a; *t && q < 100; t++) l[q++] = *t;
    for (i = 0; i < 3; i++) {
        char d[12]; int k = 0, neg = v[i] < 0; unsigned u = neg ? (unsigned)-v[i] : (unsigned)v[i];
        l[q++] = ' '; if (!u) d[k++] = '0'; while (u) { d[k++] = (char)('0' + u % 10); u /= 10; } if (neg) l[q++] = '-'; while (k) l[q++] = d[--k];
    }
    l[q++] = '\n';
    fd = open("A/DOOMLAST.TXT", O_WRONLY | O_CREAT, 0777);
    if (fd >= 0) { lseek(fd, 0, 2); write(fd, l, q); close(fd); }
}
static char g_layout[200];                                                  // memory layout of the last launch, appended to A/DOOMLAST.TXT at exit
static void launch_note(const char *t) {
    int fd = open("A/DOOMLAST.TXT", O_WRONLY | O_CREAT, 0777), n = 0;
    if (fd < 0) return;
    while (t[n]) n++;
    lseek(fd, 0, 2); write(fd, t, n); write(fd, "\n", 1); close(fd);
}
static void launch(void) {
    char msg[48];
    g_ret = -1;                          // assume failure until the blob returns 0 (early "return;" paths below = error)
    draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_left + camera_screen.disp_width - 1,
                   camera_screen.height - 1, MAKE_COLOR(COLOR_BLACK, COLOR_BLACK), RECT_BORDER0 | DRAW_FILLED);
    scr_log("DOOM LAUNCHER (elph135)");

    // hook_raw_image_addr() hands back the UNCACHED alias; strip the alias bit so every address
    // we compute (blob load, arena) lives in the CACHED alias we execute from.
    unsigned int raw = (unsigned int)hook_raw_image_addr() & ~RAW_UNCACHED_BIT;
    if (raw == 0 || raw > BLOB_ADDR) { sprintf(msg, "bad raw 0x%08x - abort", raw); scr_log(msg); return; }
    ram_cfg();
    yield_cfg();
    fdt_reset();                                                        // handle bookkeeping starts empty
    { void *hb = malloc(64); g_heapblk = (unsigned)hb; if (hb) free(hb); }        // where CHDK's private heap (ExMem pool 0) lives, for the layout line
    g_heap_before = heap_probe_kb();
    sprintf(msg, "CHDK heap: largest free block %d KB", g_heap_before); scr_log(msg);
    sprintf(msg, "RAM slice %u MB%s", raw_size >> 20, raw_size == RAW_SIZE ? "" : (raw_size > (RAMCFG_CRAW_MB << 20) ? " (CFG, beyond CRAW: experimental)" : " (A/DOOMRAM.CFG)")); scr_log(msg);

    scr_log(g_engine ? "loading A/DOOMBOOM.BIN (Boom/MBF engine) ..." : "loading A/DOOM.BIN ...");
    int fd = open(g_engine ? "A/DOOMBOOM.BIN" : "A/DOOM.BIN", O_RDONLY, 0777);
    if (fd < 0) { scr_log(g_engine ? "DOOMBOOM.BIN NOT FOUND on card (build engines/prboom)" : "DOOM.BIN NOT FOUND on card"); return; }
    unsigned char *blob = (unsigned char *)BLOB_ADDR;
    int total = 0, r;
    while ((r = read(fd, blob + total, 65536)) > 0) total += r;
    close(fd);
    if (total < 100000) { sprintf(msg, "blob too small (%d) - abort", total); scr_log(msg); return; }

    unsigned int entry    = *(volatile unsigned int *)(BLOB_ADDR);
    unsigned int blob_end = *(volatile unsigned int *)(BLOB_ADDR + 4);
    if (entry < BLOB_ADDR || entry >= BLOB_ADDR + (unsigned)total ||
        blob_end <= BLOB_ADDR || blob_end >= raw + raw_size) {
        sprintf(msg, "bad blob hdr e=%08x - abort", entry); scr_log(msg); return;
    }
    sprintf(msg, "loaded %d, entry=0x%08x", total, entry); scr_log(msg);

    // --- audio memory: top of the raw buffer, accessed ONLY through the uncached alias (Canon's DMA
    // reads RAM directly). The blob's arena ends below it, so DOOM's zone can never touch it.
    unsigned int raw_top   = (raw + raw_size) & ~0xFFFu;
    unsigned int aud_cach  = raw_top - DAG_MEM_BYTES;           // 4 KB aligned => 32-byte aligned
    unsigned char *aud_mem = 0;
    {
        volatile unsigned int *w = (volatile unsigned int *)(aud_cach | RAW_UNCACHED_BIT);
        unsigned int k;
        g_at0 = (unsigned int)get_tick_count(); g_alog_len = 0; g_alog_total = 0;
        { int lf = open(LOGFILE, O_WRONLY | O_CREAT | O_TRUNC, 0777); if (lf >= 0) close(lf); }   // fresh log per run
        alog_line("DOOM audio log");
        if (aud_cach > blob_end + 0x400000u) {                  // keep >= 4 MB of arena for DOOM
            for (k = 0; k < 64; k++) w[k] = 0xA5A50000u + k;
            for (k = 0; k < 64; k++) if (w[k] != 0xA5A50000u + k) break;
            if (k == 64) aud_mem = (unsigned char *)(aud_cach | RAW_UNCACHED_BIT);
            else alog_line("uncached alias test FAILED -> no audio");
        } else alog_line("arena too small for audio memory -> no audio");
    }
    int audio_ok = dag_init(aud_mem);
    dmn_init();                                 // key map (A/DOOMKEYS.CFG) + sound levels (A/DOOMSND.CFG)
    alog_flush();
    sprintf(msg, "audio: %s vol=%d/5", audio_ok ? "ready" : "OFF", dag.vol); scr_log(msg);

    cb.magic        = DOOM_ABI_MAGIC;
    cb.load_request = 0; { int q, k; for (k = 0; k < 2; k++) for (q = 0; q < 24; q++) cb.autosave_desc[k][q] = 0; }   // ABI v11: nothing to load, no descriptions yet (the engine fills them in)
    cb.sys_trap_off = dmn.sys_trap_off; cb.sys_guard_mode = dmn.sys_guard;   // pause menu -> Settings: CPU fault trap off / MPU guard page (read once by the blob)
    cb.get_ticks_ms = cb_ticks;
    cb.sleep_ms     = cb_sleep;
    cb.get_key      = mbx_getkey;                         // dmn_getkey + the PTP mailbox (see MAILBOX above)
    cb.draw_frame   = cb_draw;
    cb.set_palette  = cb_setpal;
    cb.f_open = cb_open; cb.f_read = cb_read; cb.f_write = cb_write;
    cb.f_lseek = cb_lseek; cb.f_close = cb_close;
    cb.arena      = (char *)blob_end;
    cb.arena_size = (audio_ok ? aud_cach : (raw + raw_size)) - blob_end;
    g_stk_priv = 0; g_stk_base = g_stk_top = 0; g_stk_used = -1;
    { int fds = open("A/DOOMSTK.OFF", O_RDONLY, 0777);
      if (fds >= 0) close(fds);
      else {
          unsigned int top = (unsigned int)((audio_ok ? aud_cach : (raw + raw_size)) & ~7u);
          unsigned int base = top - STK_BYTES;
          if (base > blob_end + 0x400000u) { g_stk_priv = 1; g_stk_top = top; g_stk_base = base; cb.arena_size = base - blob_end; }   // stack = the top 64 KB of the arena
      } }
    { int fdc = open("A/DOOMCACHE.OFF", O_RDONLY, 0777); if (fdc >= 0) { close(fdc); g_cache_fix = 0; } else g_cache_fix = 1; }
    sprintf(g_layout, "launcher: layout raw=%08x blob=%08x blob_end=%08x arena=%08x-%08x audio=%08x slice=%uMB cachefix=%d modcode=%08x heapblk=%08x stk=%08x-%08x", raw, (unsigned)BLOB_ADDR, blob_end,
            blob_end, blob_end + (unsigned)cb.arena_size, audio_ok ? aud_cach : 0u, raw_size >> 20, g_cache_fix, (unsigned)&launch_crumb_add, g_heapblk, g_stk_base, g_stk_top);
    cb.audio_present  = audio_ok;
    cb.audio_rate     = DAG_RATE;
    cb.audio_start    = dag_start;
    cb.audio_stop     = dag_stop;
    cb.audio_pump     = dag_pump;
    cb.audio_vol_event = dag_vol_event;
    cb.audio_log      = alog_line;
    cb.log        = scr_log;
    cb.should_quit = cb_should_quit;
    {                                                    // what to load: resolved and checked by the front-end menu
        int i;
        cb.sel_iwad  = fe.s.iwad[0] ? fe.s.iwad : 0;
        cb.sel_npwad = fe.s.npwad;  for (i = 0; i < 4 && i < fe.s.npwad; i++) cb.sel_pwad[i] = fe.s.pwad[i];
        cb.sel_ndeh  = fe.s.ndeh;   for (i = 0; i < 6 && i < fe.s.ndeh; i++)  cb.sel_deh[i]  = fe.s.deh[i];
    }
    sprintf(msg, "arena=%u KB", cb.arena_size / 1024); scr_log(msg);

    launch_crumb("launcher: jump to blob, iwad=", cb.sel_iwad, (int)cb.sel_npwad);       // npwad after the name
    scr_log("flush + JUMP ->");
    if (g_stk_priv) stk_paint((volatile unsigned int *)g_stk_base, (volatile unsigned int *)g_stk_top);   // paint: the deepest point reached is measured afterwards
    dcache_clean_all();
    if (g_cache_fix) dcache_flush_all();                                // blob + arena are read through the cached alias: start with no stale line
    mbx_init(raw);                                                      // after the flush: no stale cache line can overwrite the mailbox
    icache_invalidate_all();
    g_ret = g_stk_priv ? call_on_stack((void *)entry, &cb, g_stk_top) : ((int (*)(doom_cb_t *))entry)(&cb);
    if (g_cache_fix) { dcache_clean_all(); dcache_flush_all(); icache_invalidate_all(); }   // FIRST thing back: no DOOM data left in the cache (see dcache_flush_all)
    mbx_exit();
    { int lk = close_leaked();                                         // handles the engine never closed (see FILE-HANDLE BOOKKEEPING above)
      if (lk > 0 || g_fd_untracked) { sprintf(msg, "closed %d file handle(s) the engine left open", lk); scr_log(msg); }
      launch_crumb_add("launcher: blob returned; leftover handles closed / max open / untracked / result =", lk, g_fd_max, g_fd_untracked);
      launch_crumb_add("launcher: result / CHDK heap largest free block KB before / after =", g_ret, g_heap_before, heap_probe_kb());
      if (g_stk_priv) g_stk_used = stk_deepest((const volatile unsigned int *)g_stk_base, (const volatile unsigned int *)g_stk_top);
      launch_crumb_add("launcher: engine stack: size / deepest use in bytes (-1 = not measured) / private stack on =", (int)STK_BYTES, g_stk_used, g_stk_priv);
      launch_note(g_layout); }
    dag_stop();                          // blob already shut audio down; this makes sure Canon's semaphore is free
    alog_flush();
}

// ---- driver: the front-end, starting the game, coming back, leaving to the Games menu -----------------------------------------
// States: 0 = front-end menu on screen, 1 = the game is running (the blob owns this task), 2 = leaving (CHDK takes over).
// The CHDK file browser needs CHDK's own GUI loop, so it is opened from gui_doom_draw() (never from a callback, never while the blob runs);
// the same goes for launch(): calling it from inside the browser callback froze a camera in the GBC port.
static char g_browse_dir[80] = "A";
static int  g_st = 0;
static int  g_fe_need_init = 1, g_fe_after_browse = 0, g_fe_browsing = 0, g_fe_browse_kind = 0;
static char g_fe_browse_msg[48];
static int  g_kq[8], g_kq_n = 0;                 // key queue: filled by CHDK's keyboard task, emptied by the GUI task
static unsigned g_fe_ignore_until = 0;           // keys are ignored until this tick: the SET that started DOOM from the Games menu (or confirmed an exit) is "clicked" on RELEASE, i.e. after we are up
static int  g_leave_req = 0;                     // set by the GUI task; acted on in the keyboard task, which is where CHDK itself leaves a game module
static char g_lasterr[3][72]; static int g_lasterr_n = 0;      // the engine's last messages, to show on the front-end

static void fe_push_key(int k) { if (g_st == 0 && !g_fe_browsing && g_kq_n < 8 && (int)(get_tick_count() - g_fe_ignore_until) >= 0) g_kq[g_kq_n++] = k; }
static void osd_clear(void) {
    draw_rectangle(camera_screen.disp_left, 0, camera_screen.disp_left + camera_screen.disp_width - 1,
                   camera_screen.height - 1, MAKE_COLOR(COLOR_TRANSPARENT, COLOR_TRANSPARENT), RECT_BORDER0 | DRAW_FILLED);
}
static void reset_state(void) {
    launched = 0; logy = 4; g_cleared = 0; g_menu_armed = 0; g_menu_t0 = 0; free_scratch();   // (was: g_hx = 0; g_vy = 0; = the pointers were dropped, the memory leaked)
    g_nlast = 0; g_full_n = 0; g_ret = 0; g_force_quit = 0; g_exit_to = 0; g_alt_seen = 0; g_paused_ms = 0; g_pause_t0 = 0; g_lastfb = 0;
    ui_force = 1; ui_hash_last = 0;
}
static int ends_with_wad(const char *s) {
    int n = 0; while (s[n]) n++;
    return n >= 5 && s[n-4] == '.' && (s[n-3] | 32) == 'w' && (s[n-2] | 32) == 'a' && (s[n-1] | 32) == 'd';
}
static int ends_with_deh(const char *s) {              // .deh or .bex, any case
    int n = 0; while (s[n]) n++;
    if (n < 5 || s[n-4] != '.') return 0;
    return ((s[n-3] | 32) == 'd' && (s[n-2] | 32) == 'e' && (s[n-1] | 32) == 'h') || ((s[n-3] | 32) == 'b' && (s[n-2] | 32) == 'e' && (s[n-1] | 32) == 'x');
}
// file browser result: kind 0 = IWAD (A/DOOMWAD.CFG), 1 = PWAD (A/DOOMPWAD.CFG), 2 = DEH (A/DOOMDEH.CFG). The path is stored as a full card path;
// the front-end re-reads the .CFG files and re-checks everything afterwards (g_fe_after_browse).
static int g_fe_browse_ok = 0;                                     // 1: g_fe_browse_msg is good news ("Added") rather than a refusal
static void browse_msg(const char *m, int ok) { int k; for (k = 0; m[k] && k < 47; k++) g_fe_browse_msg[k] = m[k]; g_fe_browse_msg[k] = 0; g_fe_browse_ok = ok; }
static void on_file_selected(const char *fn) {
    g_fe_browse_msg[0] = 0; g_fe_browse_ok = 0;
    if (fn && fn[0]) {
        int kind = g_fe_browse_kind, is_deh = (kind == 2 || kind == 4), add = (kind == 3 || kind == 4);
        int ok = is_deh ? ends_with_deh(fn) : ends_with_wad(fn), n = 0;
        const char *cfg = is_deh ? "DOOMDEH.CFG" : (kind == 1 || kind == 3) ? "DOOMPWAD.CFG" : "DOOMWAD.CFG";
        while (fn[n]) n++;
        if (!ok) browse_msg(is_deh ? "Ignored: not a .DEH/.BEX file" : "Ignored: not a .WAD file", 0);
        else if (n >= 70) browse_msg("Ignored: path too long (max 69)", 0);
        else {
            int j = 0, last = -1, saved = 1;
            if (add) {                                              // VIDEO: keep the files already chosen and append this one
                static char oldc[640], outc[720]; int ol = card_read(cfg, oldc, (int)sizeof oldc - 1), r;
                if (ol < 0) ol = 0;
                r = sel_cfg_add(oldc, ol, fn, is_deh ? SEL_MAX_DEH : SEL_MAX_PWAD, outc, (int)sizeof outc);
                if (r > 0) { cfg_save(cfg, outc, r); browse_msg("Added. RIGHT shows all the files", 1); }
                else { saved = 0; browse_msg(r == -1 ? "Already in the list" : "List is full: LEFT clears it", 0); }
            } else cfg_save(cfg, fn, n);
            if (saved) {
                while (fn[j] && j < (int)sizeof g_browse_dir - 1) { g_browse_dir[j] = fn[j]; if (fn[j] == '/') last = j; j++; }
                if (last > 0) g_browse_dir[last] = 0;              // next time the browser opens in the same folder
            }
        }
    }
    // FIX (browser "hangs" after choosing a file): this module's GUI mode has GUI_MODE_FLAG_NODRAWRESTORE, so when the file browser hands control
    // back CHDK does NOT erase the OSD layer, and the browser's window stayed painted on top of the front-end (which is drawn in the YUV
    // viewport, i.e. UNDER the OSD) - it looked frozen. Erase the OSD here (same as the GBC launcher does) and again in gui_doom_draw().
    osd_clear();
    vid_bitmap_refresh();
    // The SET (or MENU) that closed the browser is "clicked" on RELEASE, i.e. after we are back: it must not reach the front-end,
    // otherwise it re-opens the browser (CHOOSE x is still selected) or starts/exits. Drop queued keys and ignore keys for a moment.
    g_kq_n = 0; g_fe_ignore_until = get_tick_count() + 600;
    g_fe_browsing = 0; g_fe_after_browse = 1;
}
static void fe_busy_screen(const char *what) {                     // shown while files are being read (a big WAD takes a moment)
    fe_ui_begin();
    if (fe_vp) { fe_col_t c = fe_rgb(255, 225, 90); fe_text(24, 100, what, 3, 1, &c); }
}
static void remember_lasterr(void) {                              // copy the last non-trivial engine messages for the front-end screen
    int i, n = 0, pick[LAST_N];
    for (i = g_nlast - 1; i >= 0 && n < 3; i--) {
        const char *m = g_last[i];
        if (!strncmp(m, "DOOM exit", 9) || !strncmp(m, "DOOM called exit", 16)) continue;
        pick[n++] = i;
    }
    g_lasterr_n = 0;
    while (n > 0) { int k; const char *m = g_last[pick[--n]]; for (k = 0; m[k] && k < 71; k++) g_lasterr[g_lasterr_n][k] = m[k]; g_lasterr[g_lasterr_n][k] = 0; g_lasterr_n++; }
}
static void run_game(void) {
    g_st = 1; g_kq_n = 0;
    reset_state();
    launch();
    g_st = 0;
    if (g_alt_seen) { g_st = 2; show_exited_screen(); return; }          // CHDK's ALT button: "DOOM Exited."; CHDK leaves ALT mode itself
    if (g_exit_to == 2 && g_ret == 0) { g_st = 2; g_ret = 0; g_nlast = 0; show_exited_screen(); gui_game_menu_kbd_process(); return; }   // pause menu: "Exit to Games menu" -> "DOOM Exited." (+ let CHDK unload the module)
    g_lasterr_n = 0;
    if (g_ret != 0) { remember_lasterr(); err_log_write(g_ret); g_view_req = 1; }   // an error: log file + the full info screen (not just 3 lines)
    osd_clear();                                                         // the launcher's boot log lives on the OSD layer
    g_kq_n = 0; g_fe_need_init = 1; g_fe_ignore_until = get_tick_count() + 500;   // back to the DOOM menu (Quit Game, hold MENU, "Exit to DOOM menu", errors)
}

int gui_doom_kbd_process(void) {
    int k = kbd_get_clicked_key();
    if (g_leave_req) { g_leave_req = 0; gui_game_menu_kbd_process(); return 0; }       // same call as CHDK makes for the MENU button of a game: back to the menu we came from
    if (g_st == 0 && !g_fe_browsing && k) {
        if (k == KEY_UP) fe_push_key(FE_K_UP);
        else if (k == KEY_DOWN) fe_push_key(FE_K_DOWN);
        else if (k == KEY_LEFT) fe_push_key(FE_K_LEFT);
        else if (k == KEY_RIGHT) fe_push_key(FE_K_RIGHT);
        else if (k == KEY_VIDEO) fe_push_key(FE_K_VIDEO);                  // add another PWAD / DEH
        else if (k == KEY_SET) fe_push_key(FE_K_SET);
    }
    return 0;
}

void gui_doom_draw(void) {
    if (g_st != 0 || g_fe_browsing) return;               // game running / leaving / CHDK's file browser on screen
    if (g_fe_need_init) {
        g_fe_need_init = 0; osd_clear();
        fe_busy_screen("Checking files...");
        engine_load();
        fe_init();
        if (g_lasterr_n) { fe_set_lasterr((const char (*)[72])g_lasterr, g_lasterr_n); g_lasterr_n = 0; }
        if (g_view_req) { g_view_req = 0; view_open(1, 1); }                              // the run stopped with an error: open the full log at its end
    }
    if (g_fe_after_browse) {
        g_fe_after_browse = 0;
        osd_clear(); vid_bitmap_refresh();                    // the browser's window lives on the OSD layer: wipe what is left of it
        fe_busy_screen("Checking files...");
        fe_refresh();
        if (g_fe_browse_msg[0]) { int k; for (k = 0; g_fe_browse_msg[k] && k < 71; k++) fe.msg[k] = g_fe_browse_msg[k]; fe.msg[k] = 0; fe.msg_level = g_fe_browse_ok ? WC_OK : WC_FATAL; }
    }
    while (g_kq_n > 0) {
        int k = g_kq[0], i;
        for (i = 1; i < g_kq_n; i++) g_kq[i - 1] = g_kq[i];
        g_kq_n--;
        if (g_view) {                                                                                // info screen / "run anyway?" screen is up
            if (view_key(k)) continue;                                                               // scroll (and close, mode 1)
            fe_key(k);                                                                               // mode 2: SET = yes (start), anything else = no
            if (!fe.asking) { g_view = 0; fe.dirty = 1; }
            if (g_fe_start_req || g_fe_exit_req || g_fe_browse_req >= 0) break;
            continue;
        }
        if (k == FE_K_RIGHT) { view_open(1, 0); continue; }                                          // RIGHT: everything the check found + the last run's log
        fe_key(k);
        if (fe.asking && !g_view) view_open(2, 0);                                                   // a problem: show it in full and ask
        if (g_fe_start_req || g_fe_exit_req || g_fe_browse_req >= 0) break;
    }
    if (g_fe_exit_req) {                                                                             // EXIT / MENU of the DOOM menu: leave DOOM
        g_fe_exit_req = 0; g_st = 2;
        g_ret = 0; g_nlast = 0;                                                                      // a normal exit: no "stopped (error)" text from an earlier failed run
        show_exited_screen();                                                                        // "DOOM Exited." (black viewport, same as the ALT button)
        gui_game_menu_kbd_process();                                                                 // module no longer "running": CHDK may unload it
        return;
    }
    if (g_fe_browse_req >= 0) {
        g_fe_browse_kind = g_fe_browse_req; g_fe_browse_req = -1; g_fe_browsing = 1;
        libfselect->file_select(LANG_STR_SELECT_SCRIPT_FILE, g_browse_dir, "A", on_file_selected);
        return;
    }
    if (g_fe_start_req) { g_fe_start_req = 0; run_game(); return; }
    if (g_view) { if (g_view_dirty) view_draw(); return; }                                          // info screen on: it owns the viewport
    { static unsigned ck = 0; unsigned k = clock_key(); if (k != ck) { ck = k; fe.dirty = 1; } }   // minute / date / battery % changed: repaint
    if (fe.dirty) fe_draw();
}

int gui_doom_init(void) {
    reset_state();
    g_st = 0; g_kq_n = 0; g_fe_ignore_until = get_tick_count() + 500; g_fe_need_init = 1; g_fe_after_browse = 0; g_fe_browsing = 0; g_fe_start_req = 0; g_fe_exit_req = 0; g_fe_browse_req = -1; g_lasterr_n = 0; g_view = 0; g_view_req = 0;
    gui_set_mode(&GUI_MODE_DOOM);
    return 1;
}
int basic_module_init(void) { return gui_doom_init(); }

#include "simple_game.c"

ModuleInfo _module_info =
{
    MODULEINFO_V1_MAGICNUM,
    sizeof(ModuleInfo),
    SIMPLE_MODULE_VERSION,

    ANY_CHDK_BRANCH, 0, OPT_ARCHITECTURE,
    ANY_PLATFORM_ALLOWED,

    (int)"DOOM",
    MTYPE_GAME,

    &_librun.base,

    ANY_VERSION,
    CAM_SCREEN_VERSION,
    ANY_VERSION,
    ANY_VERSION,

    0,
};
