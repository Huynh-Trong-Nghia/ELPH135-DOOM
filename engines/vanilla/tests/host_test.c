// host_test.c - PC test of the DOOM sound path, with NO camera:
//   * the REAL blob mixer            (../src/doom_audio.c, compiled separately against doomgeneric's headers)
//   * the REAL launcher glue+driver  (doom_audio_glue.h + elph135_audio_v4.h)
//   * a FAKE Canon firmware (simulated DMA: buffer-complete callbacks, underrun finalize, stalls...)
//   * a FAKE DOOM (W_* lump API, S_StartSound)
// Every scenario runs in its own process (fresh statics, like a fresh blob load on the camera).
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <math.h>
#include <sys/mman.h>
#include <time.h>
#include "doomtype.h"
#include "i_sound.h"
#include "doom_chdk_abi.h"
#include "doom_music.h"

#define EA_HOST_TEST 1
static unsigned fk_now = 1000;
static int  verbose = 0;
#define EA_LOG(s)     do { if (verbose) printf("   | %s\n", s); } while (0)
#define EA_FLUSH()    do { } while (0)
#define EA_NOW()      (fk_now)
static void fk_advance(unsigned ms);
#define EA_SLEEP(ms)  fk_advance(ms)
static unsigned fk_rd32(unsigned a);
#define EA_RD32(a)    fk_rd32((unsigned)(a))
static int fk_key = 0, fk_saved_vol = -1, osd_shows = 0, osd_hides = 0;
#define DAG_KEY_VOL()    (fk_key)
#define DAG_VOL_LOAD()   (fk_saved_vol)
#define DAG_VOL_SAVE(v)  (fk_saved_vol = (v))
#define DAG_OSD(s)       (osd_shows++)
#define DAG_OSD_HIDE()   (osd_hides++)
static void ea_fw_init_real(void);
#include "../../../launcher/modules/games/doom_audio_glue.h"

// ------------------------------------------------------------------ fake firmware
static struct {
    int play, hwbusy, held, rate, bits, ch;
    struct { unsigned p, n; } pend[16]; int npend;
    unsigned cur_p, cur_n, rem_ms;
    void (*cb_end)(unsigned); void (*cb_buf)(unsigned, unsigned *); unsigned arg;
    int stall_after, acq_fail, sig_bad, ncomp, last_vol, vol_calls, calls, acquires;
} fk;
static short *cap = 0; static unsigned cap_n = 0, cap_max = 0;    // everything the "speaker" played
static void cap_add(unsigned p, unsigned n) {
    unsigned k, cnt = n / 2; short *s = (short *)(uintptr_t)p;
    if (cap_n + cnt > cap_max) { cap_max = (cap_n + cnt) * 2 + 65536; cap = realloc(cap, cap_max * 2); }
    for (k = 0; k < cnt; k++) cap[cap_n++] = s[k];
}
static unsigned fk_rd32(unsigned a) {
    int i;
    if (a == EA_CTX + 8) return fk.play;
    if (a == EA_CTX + 0xC) return fk.hwbusy;
    if (a >= EA_CTX && a < EA_CTX + 0x48) return 0x11110000u + (a - EA_CTX);
    if (a >= EA_ASIFCTX && a < EA_ASIFCTX + 0x60) return 0;
    if (a >= EA_DMA5 && a < EA_DMA5 + 0x18) return 0;
    for (i = 0; i < EA_NSIGS; i++) {
        if (a == EA_SIGS[i].addr)     return (fk.sig_bad && i == 4) ? 0xDEADBEEFu : EA_SIGS[i].w0;
        if (a == EA_SIGS[i].addr + 4) return EA_SIGS[i].w1;
    }
    if (a == 0xFFBA922Cu) return 0x00105DC0u;
    return 0;
}
static unsigned dur_ms(unsigned n) { return n * 1000u / (fk.rate * fk.ch * (fk.bits / 8)); }
static void fk_arm_next(void) {
    if (fk.npend == 0) { fk.hwbusy = 0; return; }
    fk.cur_p = fk.pend[0].p; fk.cur_n = fk.pend[0].n;
    memmove(&fk.pend[0], &fk.pend[1], sizeof(fk.pend[0]) * (fk.npend - 1)); fk.npend--;
    fk.rem_ms = dur_ms(fk.cur_n); fk.hwbusy = 1;
}
static void fk_tick1(void) {
    fk_now++;
    if (!fk.play || !fk.hwbusy) return;
    if (fk.stall_after && fk.ncomp >= fk.stall_after) return;
    if (--fk.rem_ms == 0) {
        unsigned info[2]; info[0] = fk.cur_p; info[1] = 0;
        fk.ncomp++;
        cap_add(fk.cur_p, fk.cur_n);
        fk.cb_buf(fk.arg, info);
        fk_arm_next();
        if (!fk.hwbusy) { fk.play = 0; fk.cb_end(fk.arg); }         // starved: Canon finalizes
    }
}
static void fk_advance(unsigned ms) { while (ms--) fk_tick1(); }
static int f_acquire(int t) { fk.calls++; fk.acquires++; if (fk.acq_fail) { fk_now += (unsigned)t; return 9; } fk.held = 1; return 0; }
static int f_release(void)  { fk.calls++; fk.held = 0; return 0; }
static int f_fmt(int r, int b, int c) { fk.calls++; fk.rate = r; fk.bits = b; fk.ch = c; return 0; }
static int f_vol(int v) { fk.calls++; fk.last_vol = v; fk.vol_calls++; return 0; }
static int f_queue(void *p, unsigned n) {
    unsigned pp = (unsigned)(uintptr_t)p; fk.calls++;
    if (fk.play && !fk.hwbusy) { fk.cur_p = pp; fk.cur_n = n; fk.rem_ms = dur_ms(n); fk.hwbusy = 1; }
    else { fk.pend[fk.npend].p = pp; fk.pend[fk.npend].n = n; fk.npend++; }
    return 0;
}
static int f_start(void (*ce)(unsigned), unsigned arg, void (*cb)(unsigned, unsigned *), unsigned z) {
    (void)z; fk.calls++; fk.cb_end = ce; fk.cb_buf = cb; fk.arg = arg; fk.play = 1; fk_arm_next(); return 0;
}
static int f_stop(void) { fk.calls++; fk.play = 0; fk.hwbusy = 0; fk.npend = 0; return 0; }
static int f_mark(void *cb, unsigned a) { (void)cb; (void)a; fk.calls++; return 0; }
static void ea_fw_init_real(void) {
    ea_fw.acquire = f_acquire; ea_fw.release = f_release; ea_fw.set_format = f_fmt; ea_fw.set_volume = f_vol;
    ea_fw.queue = f_queue; ea_fw.start = f_start; ea_fw.stop = f_stop; ea_fw.mark_stop = f_mark;
}

// ------------------------------------------------------------------ fake DOOM
doom_cb_t *g_cb; int sfxVolume = 8;
#define NLUMP 8
static unsigned char *lump_data[NLUMP]; static unsigned lump_len[NLUMP]; static int lump_locked[NLUMP], rel_calls, blip_calls;
void *W_CacheLumpNum(int l, int tag) { (void)tag; lump_locked[l] = 1; return lump_data[l]; }
int   W_LumpLength(unsigned int l)  { return (int)lump_len[l]; }
void  W_ReleaseLumpNum(int l)       { lump_locked[l] = 0; rel_calls++; }
int   W_GetNumForName(char *n)      { return atoi(n + 2); }                      // "ds3" -> 3
int   M_snprintf(char *b, size_t n, const char *f, ...) { va_list a; int r; va_start(a, f); r = vsnprintf(b, n, f, a); va_end(a); return r; }
int   W_CheckNumForName(char *n)    { return strcmp(n, "GENMIDI") == 0 ? 5 : -1; }
void  S_StartSound(void *o, int id) { (void)o; (void)id; blip_calls++; }

static void make_lump(int idx, int rate, int nsamp, double hz, int amp) {
    unsigned len = 8 + 16 + (unsigned)nsamp + 16, L = (unsigned)nsamp + 32, i;
    unsigned char *d = malloc(len); memset(d, 128, len);
    d[0] = 3; d[1] = 0; d[2] = rate & 255; d[3] = rate >> 8;
    d[4] = L & 255; d[5] = (L >> 8) & 255; d[6] = (L >> 16) & 255; d[7] = (L >> 24) & 255;
    for (i = 0; i < (unsigned)nsamp; i++) d[8 + 16 + i] = (unsigned char)(128 + (int)lrint(amp * sin(2 * M_PI * hz * i / rate)));
    lump_data[idx] = d; lump_len[idx] = len;
}
static sfxinfo_t sfx_of(int idx) { sfxinfo_t s; memset(&s, 0, sizeof s); s.lumpnum = idx; s.link = NULL; sprintf(s.name, "%d", idx); return s; }

// ------------------------------------------------------------------ harness
static doom_cb_t cbk;
static unsigned char *dmamem;
static int fails = 0;
#define CHECK(c, ...) do { int _ok = (c); printf("   [%s] ", _ok ? " ok " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!_ok) fails++; } while (0)

static unsigned cb_ticks(void) { return fk_now; }
static void cb_log(const char *s) { if (verbose) printf("   > blob: %s\n", s); }
static int prof_lines; static void cb_alog(const char *s) { prof_lines++; if (verbose) printf("   > audio_log: %s\n", s); }
static void setup(int audio_ok) {
    memset(&fk, 0, sizeof fk); fk.last_vol = -1; cap_n = 0; fk_key = 0; fk_saved_vol = -1; osd_shows = osd_hides = blip_calls = 0;
    dmamem = mmap(0, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
    memset(&cbk, 0, sizeof cbk);
    cbk.magic = DOOM_ABI_MAGIC; cbk.get_ticks_ms = cb_ticks; cbk.log = cb_log; cbk.audio_log = cb_alog;
    cbk.audio_present = audio_ok ? dag_init(dmamem) : 0;
    cbk.audio_rate = DAG_RATE; cbk.audio_start = dag_start; cbk.audio_stop = dag_stop;
    cbk.audio_pump = dag_pump; cbk.audio_vol_event = dag_vol_event;
    cbk.snd_sfx_scale = 256; cbk.snd_music_scale = 256;        // launcher menu levels: 100 %
    g_cb = &cbk;
}
extern void DA_Pump(void), DA_Frame(void), DA_Shutdown(void);
// one game frame of 'ms'; pump_every<ms mimics DG_SleepMs loops pumping while waiting
static void frame(unsigned ms, unsigned pump_every) {
    unsigned t = 0;
    while (t < ms) { unsigned s = (pump_every && pump_every < ms - t) ? pump_every : ms - t; fk_advance(s); t += s; if (pump_every) DA_Pump(); }
    DG_sound_module.Update(); DA_Frame();
}
static void run_ms(unsigned total, unsigned fr, unsigned pump_every) { unsigned t; for (t = 0; t < total; t += fr) frame(fr, pump_every); }
static int play(int ch, int lump, int vol) { sfxinfo_t s = sfx_of(lump); s.lumpnum = lump; return DG_sound_module.StartSound(&s, ch, vol, 128); }

// analysis of what the speaker played
static void analyse(unsigned *first, unsigned *last, int *peak, double *hz) {
    unsigned i, f = 0, l = 0, zc = 0; int pk = 0, prev = 0, found = 0;
    for (i = 0; i < cap_n; i++) { int v = cap[i]; if (abs(v) > pk) pk = abs(v); if (abs(v) > 800) { if (!found) { f = i; found = 1; } l = i; } }
    for (i = f + 1; i <= l; i++) { if ((cap[i - 1] < 0) != (cap[i] < 0)) zc++; (void)prev; }
    *first = f; *last = l; *peak = pk; *hz = l > f ? (zc / 2.0) * DAG_RATE / (double)(l - f) : 0;
}

static void s1(void) {
    unsigned f, l; int pk; double hz;
    printf("S1  one sfx (880 Hz, 11025 Hz source, 0.5 s) at max DOOM volume: fidelity\n");
    setup(1); make_lump(1, 11025, 5512, 880.0, 100);
    CHECK(DG_sound_module.Init(true), "module init accepted");
    CHECK(sfxVolume == 15, "sfx slider starts at max (15), is %d", sfxVolume);
    CHECK(play(0, 1, 120) == 0, "StartSound returns the channel");
    CHECK(fk.last_vol == 5, "Canon hardware volume = %d (max is 5)", fk.last_vol);
    CHECK(fk.rate == 24000 && fk.bits == 16 && fk.ch == 1, "format %d/%d/%d", fk.rate, fk.bits, fk.ch);
    CHECK(DG_sound_module.SoundIsPlaying(0), "channel reports playing");
    run_ms(1500, 40, 5);
    analyse(&f, &l, &pk, &hz);
    CHECK(l > f && (l - f) * 1000 / DAG_RATE > 450 && (l - f) * 1000 / DAG_RATE < 550, "duration %u ms (expect ~500)", (l - f) * 1000 / DAG_RATE);
    CHECK(hz > 860 && hz < 900, "pitch %.1f Hz (expect 880, no pitch error)", hz);
    CHECK(pk > 24000 && pk < 27000, "peak %d (expect ~25600 = 100*256, full gain at DOOM vol 120)", pk);
    CHECK(!DG_sound_module.SoundIsPlaying(0), "channel finished by itself");
    CHECK(!lump_locked[1], "lump released back to the zone cache");
    DA_Shutdown();
    CHECK(!fk.held && !fk.play, "shutdown: semaphore released, DMA stopped");
}
static void s2(void) {
    printf("S2  idle -> stream stops (amp off), next sound restarts it\n");
    setup(1); make_lump(1, 11025, 2000, 440.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(1000, 40, 5);
    CHECK(dag.starts == 1 && fk.play, "stream running after first sound");
    run_ms(6000, 40, 5);
    CHECK(!fk.play && !fk.held && dag.stops == 1, "after 6 s of silence: stopped + released (stops=%u)", dag.stops);
    CHECK(play(1, 1, 120) == 1, "second sound accepted");
    run_ms(600, 40, 5);
    CHECK(dag.starts == 2 && fk.play, "stream restarted (starts=%u)", dag.starts);
    DA_Shutdown(); CHECK(!fk.held, "released at exit");
}
static void s3(void) {
    unsigned f, l; int pk; double hz;
    printf("S3  level-load style stall (500 ms with no pumping) while a long sound plays\n");
    setup(1); make_lump(1, 11025, 33000, 440.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(400, 40, 5);
    fk_advance(500); DA_Pump();                 // game frozen, Canon runs dry, then pump resumes
    run_ms(2500, 40, 5);
    CHECK(dag.fails == 0 && dag.state == DAG_RUN, "game survived: state RUN, fails=%d", dag.fails);
    CHECK(ea.restarts >= 1, "underrun recovered by restart (restarts=%u)", ea.restarts);
    analyse(&f, &l, &pk, &hz);
    CHECK(hz > 420 && hz < 460, "audio continues after the stall, pitch %.1f Hz", hz);
    DA_Shutdown(); CHECK(!fk.held, "released at exit");
}
static void s4(void) {
    printf("S4  hardware volume steps 0..5 on the VIDEO key\n");
    setup(1); make_lump(1, 11025, 11000, 440.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(300, 40, 5);
    CHECK(fk.last_vol == 5, "default level 5, Canon got %d", fk.last_vol);
    { int expect[6] = { 4, 3, 2, 1, 0, 5 }, i, ok = 1;
      for (i = 0; i < 6; i++) {
          fk_key = 1; frame(40, 5); fk_key = 0; frame(40, 5);
          printf("   key press #%d -> level %d (saved %d)", i + 1, dag.vol, fk_saved_vol);
          if (dag.vol != expect[i] || fk_saved_vol != expect[i]) ok = 0;
          if (dag.vol > 0) { play(0, 1, 120); frame(40, 5); printf("  Canon vol %d, stream %s", fk.last_vol, fk.play ? "on" : "OFF"); if (fk.last_vol != dag.vol || !fk.play) ok = 0; }
          else { printf("  stream %s, held=%d", fk.play ? "ON" : "off", fk.held); if (fk.play || fk.held) ok = 0;
                 CHECK(play(1, 1, 120) == -1, "level 0: sound refused (muted), no amp wake-up");
                 CHECK(!DG_sound_module.SoundIsPlaying(0), "level 0: channels freed, DOOM not blocked"); }
          printf("\n");
      }
      CHECK(ok, "cycle 5->4->3->2->1->0->5 with Canon volume following"); }
    CHECK(osd_shows == 6, "OSD shown %d times", osd_shows);
    run_ms(2000, 40, 5);
    CHECK(osd_hides >= 1, "OSD hidden again (%d)", osd_hides);
    CHECK(blip_calls == 6, "test blip requested %d times (1 per change)", blip_calls);
    DA_Shutdown(); CHECK(!fk.held, "released at exit");
}
static void s5(void) {
    int i, calls_at_dead;
    printf("S5  Canon refuses the audio semaphore: game must stay silent, never hang, stop retrying\n");
    setup(1); make_lump(1, 11025, 2000, 440.0, 100); DG_sound_module.Init(true); fk.acq_fail = 1;
    for (i = 0; i < 6; i++) { int r = play(0, 1, 120); CHECK(r == -1, "attempt %d: StartSound -> %d (sound dropped)", i + 1, r); run_ms(1100, 40, 0); }
    calls_at_dead = fk.calls;
    CHECK(dag.state == DAG_DEAD, "audio disabled after %d failures", dag.fails);
    for (i = 0; i < 4; i++) { play(0, 1, 120); run_ms(1100, 40, 0); }
    CHECK(fk.calls == calls_at_dead, "no firmware call at all once disabled");
    CHECK(!fk.held && !lump_locked[1], "nothing leaked (semaphore free, lump unlocked)");
}
static void s6(void) {
    printf("S6  DMA stops completing buffers (stall): pump reports it, sounds dropped, no hang\n");
    setup(1); make_lump(1, 11025, 30000, 440.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); fk.stall_after = 3; run_ms(4000, 40, 5);
    CHECK(!DG_sound_module.SoundIsPlaying(0), "channel dropped after the stall");
    CHECK(dag.fails == 1 && dag.state == DAG_OFF && !fk.held, "stream torn down cleanly (fails=%d, held=%d)", dag.fails, fk.held);
    fk.stall_after = 0; fk.ncomp = 0; play(1, 1, 120); run_ms(2000, 40, 5);
    CHECK(fk.play, "next sound starts a fresh stream (recovered)");
    DA_Shutdown();
}
static void s7(void) {
    printf("S7  two channels playing the same lump (rapid fire): lump stays locked until the last one ends\n");
    setup(1); make_lump(1, 11025, 3000, 440.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); play(1, 1, 120); run_ms(80, 40, 5);
    DG_sound_module.StopSound(0);
    CHECK(lump_locked[1], "after stopping channel 0 the lump is STILL locked (channel 1 reads it)");
    DG_sound_module.StopSound(1);
    CHECK(!lump_locked[1], "after the last channel it is released");
    DA_Shutdown();
}
static void s8(void) {
    int i, mx = 0, mn = 0; unsigned k;
    printf("S8  8 loud channels at once: hard clip, no integer wrap-around\n");
    setup(1); make_lump(1, 11025, 4000, 300.0, 127); DG_sound_module.Init(true);
    for (i = 0; i < 8; i++) play(i, 1, 127);
    run_ms(500, 40, 5);
    for (k = 0; k < cap_n; k++) { if (cap[k] > mx) mx = cap[k]; if (cap[k] < mn) mn = cap[k]; }
    CHECK(mx == 32767 && mn == -32768, "range %d..%d (clipped, not wrapped)", mn, mx);
    DA_Shutdown();
}
static void s9(void) {
    printf("S9  broken lumps are refused cleanly\n");
    setup(1); make_lump(1, 11025, 10, 440.0, 100); make_lump(2, 11025, 3000, 440.0, 100); lump_data[2][0] = 9; DG_sound_module.Init(true);
    CHECK(play(0, 1, 120) == -1 && !lump_locked[1], "too short lump -> -1, unlocked");
    CHECK(play(0, 2, 120) == -1 && !lump_locked[2], "bad format byte -> -1, unlocked");
    CHECK(!fk.play, "no stream was started for them");
    DA_Shutdown();
}
static void s10(void) {
    printf("S10 firmware signature mismatch: audio is offered to nobody, firmware never called\n");
    setup(0); memset(&fk, 0, sizeof fk); fk.sig_bad = 1; cbk.audio_present = dag_init(dmamem);
    CHECK(cbk.audio_present == 0, "launcher reports audio_present = 0");
    CHECK(!DG_sound_module.Init(true), "blob module declines to init (DOOM runs silent as before)");
    CHECK(fk.calls == 0, "firmware calls: %d", fk.calls);
}
static void s11(void) {
    unsigned f, l; int pk; double hz;
    printf("S11 22050 Hz source lump keeps its pitch (rate taken from the lump header)\n");
    setup(1); make_lump(1, 22050, 11025, 1000.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(1200, 40, 5); analyse(&f, &l, &pk, &hz);
    CHECK(hz > 980 && hz < 1020 && (l - f) * 1000 / DAG_RATE > 450, "pitch %.1f Hz, %u ms", hz, (l - f) * 1000 / DAG_RATE);
    DA_Shutdown();
}
static void s12(void) {
    int fr[4] = { 30, 80, 150, 200 }, i;
    printf("S12 frame time vs underruns (continuous gunfire, 20 s, pump only once per frame)\n");
    for (i = 0; i < 4; i++) {
        int n;
        setup(1); make_lump(1, 11025, 3000, 440.0, 100); DG_sound_module.Init(true);
        for (n = 0; n < 20000 / fr[i]; n++) { if (n % 4 == 0) play(n % 8, 1, 120); frame((unsigned)fr[i], 0); }
        printf("   frame %3d ms -> underruns=%u restarts=%u fails=%d\n", fr[i], ea.underruns, ea.restarts, dag.fails);
        if (fr[i] <= 150) CHECK(ea.underruns == 0 && dag.fails == 0, "%d ms frames: no underrun", fr[i]);
        DA_Shutdown();
    }
}

// ------------------------------------------------------------------ music tests
static unsigned char *make_genmidi(int rr_byte, unsigned *len) {       // instrument 0..174 all = plain sine organ
    unsigned char *g = calloc(1, 8 + 175 * 36); int i;
    memcpy(g, "#OPL_II#", 8);
    for (i = 0; i < 175; i++) {
        unsigned char *in = g + 8 + i * 36, *v = in + 4;
        v[0] = 0x21; v[1] = 0xF0; v[2] = 0x0F; v[3] = 0; v[4] = 0; v[5] = 63;        // modulator: silent
        v[6] = 0;                                                                    // feedback 0, FM
        v[7] = 0x21; v[8] = 0xF0; v[9] = (unsigned char)rr_byte; v[10] = 0; v[11] = 0; v[12] = 0;   // carrier: full level
        if (i >= 128) { in[0] = 1; in[3] = 60; }                                     // percussion: fixed note
    }
    *len = 8 + 175 * 36; return g;
}
static unsigned char *make_mus(unsigned *len) {                         // C4 for 1 s, release, 0.5 s, end
    static unsigned char m[64]; int n = 16;
    memset(m, 0, sizeof m); memcpy(m, "MUS\x1A", 4);
    m[6] = 16;
    m[n++] = 0x40; m[n++] = 0; m[n++] = 0;                              // ch0 program 0
    m[n++] = 0x90; m[n++] = 60 | 0x80; m[n++] = 127; m[n++] = 0x81; m[n++] = 0x0C;   // note on, delay 140 ticks
    m[n++] = 0x80; m[n++] = 60; m[n++] = 70;                            // release, delay 70
    m[n++] = 0x60;                                                      // score end
    m[4] = (unsigned char)(n - 16); *len = (unsigned)n; return m;
}
static double zc_freq(int *x, unsigned a, unsigned b) {
    unsigned i, zc = 0; for (i = a + 1; i < b; i++) if ((x[i - 1] < 0) != (x[i] < 0)) zc++;
    return (zc / 2.0) * DAG_RATE / (double)(b - a);
}
static int peak_of(int *x, unsigned a, unsigned b) { int p = 0; unsigned i; for (i = a; i < b; i++) if (abs(x[i]) > p) p = abs(x[i]); return p; }
static int *render_music(unsigned seconds) {
    unsigned n = seconds * DAG_RATE, done = 0; int *o = calloc(n, sizeof(int));
    while (done < n) { unsigned k = n - done > 500 ? 500 : n - done; DM_Render(o + done, k); done += k; }
    return o;
}
static void s13(void) {
    unsigned gl, ml; int *o; unsigned char *g, *m;
    printf("S13 music synth: pitch, timing, release (note C4 = 261.6 Hz, 1 s)\n");
    DM_Init(DAG_RATE); g = make_genmidi(0x0F, &gl); m = make_mus(&ml);
    CHECK(DM_SetGenmidi(g, gl), "GENMIDI accepted"); CHECK(DM_Play(m, ml, 0), "MUS accepted, playing");
    o = render_music(3);
    { double f = zc_freq(o, DAG_RATE / 10, DAG_RATE * 9 / 10); int p1 = peak_of(o, DAG_RATE / 10, DAG_RATE * 9 / 10), p2 = peak_of(o, DAG_RATE * 2, DAG_RATE * 3);
      CHECK(f > 258 && f < 265, "pitch %.1f Hz", f);
      CHECK(p1 > 3000 && p1 < 20000, "note peak %d (headroom for 9 voices)", p1);
      CHECK(p2 < 50, "silent after release+score end (peak %d)", p2);
      CHECK(!DM_IsPlaying(), "song ended"); }
    DM_SetVolume(0); CHECK(!DM_Active(), "volume 0 -> inactive (stream may idle-stop)");
}
static void s14(void) {
    unsigned gl, ml, i, onsets = 0; int *o; unsigned char *g, *m; int prev = 0;
    printf("S14 music looping and pause\n");
    DM_Init(DAG_RATE); g = make_genmidi(0x0F, &gl); m = make_mus(&ml); DM_SetGenmidi(g, gl);
    DM_Play(m, ml, 1); o = render_music(5);
    for (i = 0; i < 5 * DAG_RATE; i += 240) { int p = peak_of(o, i, i + 240); if (p > 3000 && prev <= 3000) onsets++; prev = p; }
    CHECK(onsets >= 3 && DM_IsPlaying(), "looped: %u note onsets in 5 s, still playing", onsets);
    DM_Pause(1); { int a[1000]; memset(a, 0, sizeof a); DM_Render(a, 1000); CHECK(peak_of(a, 0, 1000) == 0, "paused: silence"); }
    DM_Pause(0); { int *r = render_music(3); CHECK(peak_of(r, 0, 3 * DAG_RATE) > 3000, "resumed: music continues with the next notes (held notes are cut by pause)"); }
}
static void s15(void) {
    unsigned gl, ml, seed, i; int bad = 0;
    printf("S15 fuzz: corrupt MUS / GENMIDI must never crash or hang\n");
    for (seed = 1; seed <= 400; seed++) {
        unsigned char *g = make_genmidi(0x05, &gl), *m = malloc(300); int *o; unsigned n, x = seed * 2654435761u;
        memset(m, 0, 300); memcpy(m, "MUS\x1A", 4); m[4] = 200; m[6] = 16;
        for (i = 16; i < 300; i++) { x = x * 1664525u + 1013904223u; m[i] = (unsigned char)(x >> 24); }
        if (seed % 3 == 0) for (i = 8; i < gl; i++) { x = x * 1664525u + 1013904223u; if ((x >> 28) == 0) g[i] = (unsigned char)(x >> 20); }
        if (seed % 7 == 0) { m[4] = 0; m[5] = 0xFF; }                       // wrong score length
        DM_Init(seed % 2 ? 24000 : 12000); DM_SetGenmidi(g, gl); DM_SetVolume(120);
        DM_Play(m, 300, seed % 2); o = render_music(2);
        for (n = 0; n < 2 * DAG_RATE; n++) if (abs(o[n]) > 20 * 32768) { bad++; break; }       // absurd sums = overflow
        free(o); free(g); free(m);
    }
    CHECK(bad == 0, "400 corrupt songs/banks survived, no absurd output");
}
static void s16(void) {
    unsigned gl, ml, f, l; int pk; double hz; unsigned char *g, *m;
    printf("S16 full path: music_module -> mixer -> stream -> speaker (sfx on top)\n");
    setup(1); make_lump(1, 11025, 4000, 880.0, 100);
    g = make_genmidi(0x0F, &gl); m = make_mus(&ml);
    lump_data[5] = g; lump_len[5] = gl;
    CHECK(DG_sound_module.Init(true) && DG_music_module.Init(), "sound + music modules init");
    DG_music_module.SetMusicVolume(120);
    { void *h = DG_music_module.RegisterSong(m, (int)ml); CHECK(h != NULL, "song registered"); DG_music_module.PlaySong(h, false); }
    CHECK(fk.play && fk.last_vol == 5, "stream started by the song alone, hw volume %d", fk.last_vol);
    run_ms(600, 40, 5); play(0, 1, 120); run_ms(1200, 40, 5);
    analyse(&f, &l, &pk, &hz);
    CHECK(pk > 8000, "music + sfx audible, peak %d", pk);
    CHECK(dag.fails == 0 && ea.underruns == 0, "no underruns while mixing both");
    run_ms(6000, 40, 5);
    CHECK(!DG_music_module.MusicIsPlaying() && !fk.play && !fk.held, "song ended -> silence -> stream idle-stopped, semaphore free");
    { void *h = DG_music_module.RegisterSong(m, (int)ml); DG_music_module.PlaySong(h, true); run_ms(500, 40, 5); }
    CHECK(fk.play, "next song restarts the stream");
    DG_music_module.PauseMusic(); run_ms(6000, 40, 5);
    CHECK(!fk.play, "paused music: stream idle-stops (amp off)");
    DG_music_module.ResumeMusic(); run_ms(300, 40, 5);
    CHECK(fk.play, "resume restarts the stream");
    DA_Shutdown(); CHECK(!fk.held && !fk.play, "shutdown clean");
}
static void s17(void) {
    unsigned gl, ml, i; int *o; unsigned char *g; clock_t t0;
    printf("S17 CPU: 9 voices, 10 s of audio, host time (the camera is far slower - relative cost only)\n");
    DM_Init(DAG_RATE); g = make_genmidi(0x01, &gl); DM_SetGenmidi(g, gl);
    { static unsigned char m[200]; int n = 16; memset(m, 0, sizeof m); memcpy(m, "MUS\x1A", 4); m[6] = 16;
      for (i = 0; i < 9; i++) { m[n++] = (unsigned char)(0x10 | i); m[n++] = (unsigned char)((40 + i * 3) | 0x80); m[n++] = 127; }
      m[n - 3] |= 0x80; m[n++] = 0x83; m[n++] = 0x60; m[n++] = 0x60; m[4] = (unsigned char)(n - 16); ml = (unsigned)n; DM_Play(m, ml, 1); }
    t0 = clock(); o = render_music(10);
    printf("   rendered 10 s in %.1f ms (host)\n", (clock() - t0) * 1000.0 / CLOCKS_PER_SEC);
    CHECK(peak_of(o, 0, 10 * DAG_RATE) > 1000, "9 voices produce sound");
}

// S18: the refill itself takes time (music synth!) and Canon's buffer-complete callback fires DURING it.
// Regression for the real-camera log: "STALL: no buffer-complete callback for 4294967276 ms" every ~15 s
// (now - t_cb_last wrapped negative because 'now' was sampled before the refill).
static int (*real_fill)(void *, unsigned int, void *);
static int slow_calls, slow_cb_inside;
static int slow_fill(void *d, unsigned int b, void *u) { unsigned c0 = ea.cb_buf; int r = real_fill(d, b, u); fk_advance(50); slow_calls++; if (ea.cb_buf != c0) slow_cb_inside++; return r; }   // 30 ms of "CPU"
static int slow_start(int (*fill)(void *, unsigned int, void *), void *ud) { real_fill = fill; return dag_start(slow_fill, ud); }
static void s18(void) {
    unsigned gl, ml; unsigned char *g, *m; int t;
    printf("S18 slow refill (50 ms per buffer) while Canon's callback fires inside it: no false STALL over 120 s\n");
    setup(1); cbk.audio_start = slow_start;
    g = make_genmidi(0x0F, &gl); m = make_mus(&ml); lump_data[5] = g; lump_len[5] = gl;
    DG_sound_module.Init(true); DG_music_module.Init(); DG_music_module.SetMusicVolume(120);
    { void *h = DG_music_module.RegisterSong(m, (int)ml); DG_music_module.PlaySong(h, true); }
    for (t = 0; t < 120000; t += 80) frame(80, 0);
    printf("   refills=%d, callbacks that fired inside a refill=%d\n", slow_calls, slow_cb_inside);
    CHECK(slow_cb_inside > 10, "scenario really exercises the race");
    CHECK(dag.fails == 0 && dag.state == DAG_RUN && fk.play, "120 s without a false stall (fails=%d, starts=%u)", dag.fails, dag.starts);
    DA_Shutdown();
}

// S19: user levels from the launcher's Sound Settings (ABI v4)
static void s19(void) {
    unsigned gl, ml, f, l; int pk0, pk1, pk2; double hz; unsigned char *g, *m; int *o;
    printf("S19 user sound levels: effects scale, music scale, test blip\n");
    setup(1); make_lump(1, 11025, 4000, 880.0, 100); DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(800, 40, 5); analyse(&f, &l, &pk0, &hz);
    CHECK(pk0 > 24000, "effects at 100%%: peak %d", pk0);
    DA_Shutdown();
    setup(1); make_lump(1, 11025, 4000, 880.0, 100); cbk.snd_sfx_scale = 128; DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(800, 40, 5); analyse(&f, &l, &pk1, &hz);
    CHECK(pk1 > pk0 * 45 / 100 && pk1 < pk0 * 55 / 100, "effects at 50%%: peak %d (about half of %d)", pk1, pk0);
    DA_Shutdown();
    setup(1); make_lump(1, 11025, 4000, 880.0, 100); cbk.snd_sfx_scale = 0; DG_sound_module.Init(true);
    play(0, 1, 120); run_ms(800, 40, 5); analyse(&f, &l, &pk2, &hz);
    CHECK(pk2 == 0, "effects at 0%%: silence (peak %d)", pk2);
    DA_Shutdown();
    // music scale (DM_* directly: the mixer applies it per fill, here we check the synth gain)
    DM_Init(DAG_RATE); g = make_genmidi(0x0F, &gl); m = make_mus(&ml); DM_SetGenmidi(g, gl); DM_SetVolume(120);
    DM_SetUserGain(256); DM_Play(m, ml, 0); o = render_music(1); pk0 = peak_of(o, 0, DAG_RATE); free(o);
    DM_SetUserGain(128); DM_Play(m, ml, 0); o = render_music(1); pk1 = peak_of(o, 0, DAG_RATE); free(o);
    CHECK(pk1 > pk0 * 45 / 100 && pk1 < pk0 * 55 / 100, "music at 50%%: peak %d (about half of %d)", pk1, pk0);
    DM_SetUserGain(0);
    CHECK(!DM_Active(), "music at 0%%: inactive, so the stream can idle-stop");
    DM_SetUserGain(256);
    // music at level 0 in the full path: stream idle-stops although the song keeps 'playing'
    setup(1); lump_data[5] = g; lump_len[5] = gl; cbk.snd_music_scale = 0;
    DG_sound_module.Init(true); DG_music_module.Init(); DG_music_module.SetMusicVolume(120);
    { void *h = DG_music_module.RegisterSong(m, (int)ml); DG_music_module.PlaySong(h, true); }
    run_ms(8000, 40, 5);
    CHECK(!fk.play && !fk.held, "music level 0: no stream, amplifier off");
    cbk.snd_music_scale = 256; run_ms(1500, 40, 5);
    CHECK(fk.play, "raising the level again restarts the stream by itself");
    // blip hook is published by the blob and removed on shutdown
    CHECK(cbk.snd_blip != NULL, "blob published snd_blip");
    cbk.snd_blip(); CHECK(blip_calls == 1, "snd_blip plays a test sound (S_StartSound called)");
    DA_Shutdown(); CHECK(cbk.snd_blip == NULL, "snd_blip removed on shutdown");
}

int main(int argc, char **argv) {
    void (*all[])(void) = { 0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11, s12, s13, s14, s15, s16, s17, s18, s19 };
    int n = (int)(sizeof all / sizeof all[0]) - 1, i, bad = 0;
    if (argc > 2) verbose = 1;
    if (argc > 1 && atoi(argv[1]) > 0) { all[atoi(argv[1])](); return fails ? 1 : 0; }
    for (i = 1; i <= n; i++) { char cmd[256]; sprintf(cmd, "%s %d %s", argv[0], i, verbose ? "v" : ""); if (system(cmd) != 0) bad++; }
    printf("\n%s (%d of %d scenarios failing)\n", bad ? "DOOM AUDIO HOST TEST FAILED" : "ALL DOOM AUDIO HOST TESTS PASSED", bad, n);
    return bad != 0;
}
