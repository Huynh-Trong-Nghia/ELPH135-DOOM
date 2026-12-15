// elph135_audio.h - thin driver over Canon's OWN audio-playback API on the IXUS145/ELPH135
// (firmware 100c). Reverse-engineered, see HANDOFF-AUDIO-ELPH135.md + ADDENDUM-13e/13f.
//
// WHY call Canon's functions instead of programming ASIF/DMA/codec directly: that API already
// powers the BU26132 codec, sets the ASIF DMA, runs the refill ISR/task and powers it down.
// (A direct-hardware attempt on the SD1000 got DMA running but the codec stayed off.)
//
// The sequence below mirrors Canon's own play routine at 0xFFA9933C instruction-for-instruction:
//   acquire -> set_format -> set_volume -> queue x N -> start -> (callbacks refill) -> mark_stop
//   -> stop -> release
//
// NOTE: CHDK sprintf has NO bounds check. EA_LOGF uses a 256-byte buffer: keep every line < 200 chars.
//
// HOST CONTRACT (the file that includes this header must define BEFORE including it):
//   EA_LOG(const char *line)   - append one line to the log (RAM ring + file)
//   EA_FLUSH()                 - push log to the SD card NOW (called before every firmware call
//                                that could block, so a hang still leaves a trace on the card)
//   EA_NOW()                   - monotonic milliseconds (get_tick_count)
//   EA_SLEEP(ms)               - msleep
//   EA_RD32(addr)              - optional; read a 32-bit word (default: volatile pointer read)
//   sprintf()                  - from CHDK stdlib (only %d %u %x %08x %s are used)
//
// THREADING: every ea_* function must be called from a normal task (CHDK gui/main task), never
// from an ISR (Canon's kernel asserts in ISR context). The two callbacks run in Canon's ASIF
// task and only touch volatile counters.
#ifndef ELPH135_AUDIO_V4_H
#define ELPH135_AUDIO_V4_H
// ============================ elph135_audio_v4.h — IMMUTABLE ONCE RELEASED ============================
// Several projects use this driver and they are NOT updated at the same moment. To keep any of them from
// breaking when the driver evolves, every release lives in its OWN file name and is never edited again:
//   elph135_audio_v4.h stays exactly as shipped; a new/changed driver becomes elph135_audio_v5.h (additive: v5 must
//   keep everything v4 offers, or the break must be called out in docs/COMPAT.md). Projects pick a version by
//   their #include line and upgrade by changing that one line. Different versions can sit side by side in the
//   CHDK tree, so a copy can never silently overwrite another project's driver (that is what produced
//   "elf2flt unknown symbol: ea_since" with the old shared name elph135_audio.h). See docs/COMPAT.md.
//   history: 1 original (elph135_audio.h) | 2 +EA_MAX_RESTARTS/EA_TICK_DUMP | 3 +ea_since (false-STALL fix)
//            | 4 +format-table reader, effective-rate report, 32-bit only (this file)
#ifdef ELPH135_AUDIO_VERSION
#error "two different elph135_audio_vN.h headers are included in one translation unit"
#endif
#define ELPH135_AUDIO_VERSION 4
// feature flags: client code can test these instead of guessing what a version has
#define EA_HAS_SINCE           1   // ea_since()
#define EA_HAS_FMT_TABLE       1   // ea_fmt_read(), ea_rate_list()
#define EA_HAS_EFFECTIVE_RATE  1   // ea.pace_pct / ea.eff_rate set by ea_report()

#ifndef EA_RD32
#define EA_RD32(a) (*(volatile unsigned int *)(unsigned int)(a))
#endif
#ifndef EA_MAX_RESTARTS
#define EA_MAX_RESTARTS 8     // streaming: how often ea_pump() may restart after an underrun (DOOM defines a huge value)
#endif
#ifndef EA_TICK_DUMP
#define EA_TICK_DUMP 1        // 1 = dump the audio state to the log every 500 ms (AudioTest); 0 = quiet (DOOM)
#endif
#ifndef EA_HW_PEEK
#define EA_HW_PEEK 1      // read DMA channel-5 registers C05000A0..B4 into the periodic dump
#endif

#define EA_LOGF(...) do { char _lb[256]; sprintf(_lb, __VA_ARGS__); EA_LOG(_lb); } while (0)

// ---------------------------------------------------------------- firmware 100c addresses
#define EA_CTX       0x00002BA4u   // audio context (RAM, data segment)
#define EA_ASIFCTX   0x00005FBCu   // ASIF driver context
#define EA_DMA5      0xC05000A0u   // DMA channel 5 (playback) register block (INFERRED role)

typedef struct {
    int  (*acquire)(int timeout_ms);                    // 0xFF86B0EC  take audio semaphore (+lazy init)
    int  (*release)(void);                              // 0xFF86B120  give semaphore
    int  (*set_format)(int rate, int bits, int ch);     // 0xFF86B480  rate 12000/24000/48000, bits 8/16, ch 1/2
    int  (*set_volume)(int vol);                        // 0xFF86B54C  0..5 (asserts if >=6)
    int  (*queue)(void *buf, unsigned int size);        // 0xFF86B59C  buffer MUST be DMA-visible (uncached)
    int  (*start)(void (*cb_end)(unsigned int), unsigned int arg,
                  void (*cb_buf)(unsigned int, unsigned int *), unsigned int zero);   // 0xFF86B668
    int  (*stop)(void);                                 // 0xFF86B770
    int  (*mark_stop)(void *cb, unsigned int arg);      // 0xFF86B7C4  sets stop-request flag, calls cb(arg) if cb!=0
} ea_fw_t;

static ea_fw_t ea_fw;

typedef struct { const char *name; unsigned int addr, w0, w1; } ea_sig_t;
// first two instruction words of each function we call - if ANY differs the firmware is not
// 100c and we refuse to call anything (calling a wrong address could hang or brick the session)
static const ea_sig_t EA_SIGS[] = {
    { "acquire",    0xFF86B0ECu, 0xE92D4070u, 0xE51F4188u },
    { "release",    0xFF86B120u, 0xE51F01B8u, 0xE590003Cu },
    { "set_format", 0xFF86B480u, 0xE92D41F0u, 0xE51F451Cu },
    { "set_volume", 0xFF86B54Cu, 0xE92D4070u, 0xE51F45E8u },
    { "queue",      0xFF86B59Cu, 0xE92D40F8u, 0xE51F4638u },
    { "start",      0xFF86B668u, 0xE92D43F0u, 0xE51F4704u },
    { "stop",       0xFF86B770u, 0xE92D4010u, 0xE51F480Cu },
    { "mark_stop",  0xFF86B7C4u, 0xE51FC85Cu, 0xE1B02000u },
    { "fmt_tab",    0xFFBA920Cu, 0x0010BB80u, 0x00000001u },   // 48000/16/mono entry
    { "ctx_ptr",    0xFF86AF70u, 0x00002BA4u, 0x00000000u },   // literal holding &ctx (w1 not checked)
};
#define EA_NSIGS (int)(sizeof(EA_SIGS) / sizeof(EA_SIGS[0]))

#define EA_MAXBUF    4
#define EA_MAXOUT    3          // max buffers in flight (kernel queues hold 4; stay below)
#define EA_COOKIE    0xEA5E0001u
#define EA_FIRST_CB_MS 2500     // max wait for the FIRST buffer-complete callback after start()
#define EA_END_WAIT_MS 1500     // wait for the end-notification after the last buffer completed

enum { EA_IDLE = 0, EA_RUN, EA_DRAIN, EA_DONE, EA_STALL, EA_ERR };
enum { EA_OK = 0, EA_E_SIG = -1, EA_E_ACQ = -2, EA_E_FMT = -3, EA_E_NODATA = -4,
       EA_E_NOSTART = -5, EA_E_STALL = -6, EA_E_ABORT = -7, EA_E_TIMEOUT = -8, EA_E_BUSY = -9 };

typedef struct {
    int rate, bits, ch, vol;
    unsigned int bufbytes;          // bytes per buffer (multiple of 64 recommended)
    int nbuf;                       // 2..EA_MAXBUF buffers carved out of mem
    unsigned char *mem;             // UNCACHED memory, nbuf*bufbytes bytes, 32-byte aligned
    // producer: write up to 'bytes' bytes at dst, return bytes written. Return < bytes => that was
    // the last data (rest is zero padded); return 0 => no more data.
    int (*fill)(void *dst, unsigned int bytes, void *ud);
    void *ud;
    unsigned int stall_ms;          // 0 = auto (4 buffers + 500 ms)
    int restart;                    // 1 = streaming: if Canon idled/finalized because we starved, restart
} ea_cfg_t;

typedef struct {
    ea_cfg_t cfg;
    int state, err;
    int have_acq, eof, next, phase_stop;
    volatile int busy[EA_MAXBUF];
    volatile unsigned int cb_buf, cb_end, cb_unknown, cb_after_stop;
    volatile unsigned int t_cb_last, t_end, last_info0, last_info1;
    volatile unsigned int t_cb[64];
    unsigned int queued, underruns, restarts, t_begin, t_start, t_dump, slow_calls;
    unsigned int expect_ms;         // wall time one buffer should take
    unsigned int pace_pct;          // measured buffer interval as % of expect_ms (set by ea_report; 100 = real time)
    unsigned int eff_rate;          // effective sample rate the DMA really consumed at, Hz (set by ea_report; 0 = unknown)
} ea_t;

static ea_t ea;

// ------------------------------------------------------------------------------ helpers
static unsigned int ea_frame_bytes(void) { return (unsigned int)(ea.cfg.ch * (ea.cfg.bits / 8)); }

static int ea_busy_count(void) {
    int i, n = 0;
    for (i = 0; i < ea.cfg.nbuf; i++) if (ea.busy[i]) n++;
    return n;
}


// ------------------------------------------------------------------------------ firmware format table
// Canon's set_format() looks the request up in a table of 8-byte entries at 0xFFBA920C:
//   w0 = rate | (bits << 16),  w1 = channels.   fmt[4] = 24000/16/mono is checked by ea_verify().
// Reading it is READ-ONLY and tells which (rate,bits,ch) combinations the firmware itself offers.
#define EA_FMT_TAB     0xFFBA920Cu
#define EA_FMT_MAX     12
typedef struct { unsigned int rate, bits, ch; } ea_fmt_t;

// Fills out[] with the plausible entries of the table, returns how many (entries that look like garbage are skipped).
static int ea_fmt_read(ea_fmt_t *out, int max) {
    int i, n = 0;
    for (i = 0; i < EA_FMT_MAX && n < max; i++) {
        unsigned int w0 = EA_RD32(EA_FMT_TAB + (unsigned int)i * 8u), w1 = EA_RD32(EA_FMT_TAB + 4u + (unsigned int)i * 8u);
        unsigned int rate = w0 & 0xFFFFu, bits = w0 >> 16;
        if (rate < 4000u || rate > 96000u || (bits != 8u && bits != 16u) || (w1 != 1u && w1 != 2u)) continue;
        out[n].rate = rate; out[n].bits = bits; out[n].ch = w1; n++;
    }
    return n;
}

// Sorted, de-duplicated list of the 16-bit rates in the table; with include_unlisted also the common LOWER rates
// the table does not list (8000, 11025, 16000, 22050, 32000, 44100) - those are NOT advertised by the firmware and
// set_format() may reject them (EA_E_FMT) or, worse, accept them and run at some other speed: experiments only.
// listed[i] = 1 when out[i] comes from the table. If the table is unreadable, falls back to 12000/24000/48000.
static int ea_rate_list(int *out, int *listed, int max, const ea_fmt_t *f, int nf, int include_unlisted) {
    static const int EXTRA[] = { 8000, 11025, 16000, 22050, 32000, 44100 };
    int n = 0, i, j, k;
    for (i = 0; i < nf; i++) {
        int dup = 0;
        if (f[i].bits != 16u) continue;
        for (j = 0; j < n; j++) if (out[j] == (int)f[i].rate) dup = 1;
        if (!dup && n < max) { out[n] = (int)f[i].rate; listed[n] = 1; n++; }
    }
    if (n == 0) { static const int FB[] = { 12000, 24000, 48000 }; for (i = 0; i < 3 && n < max; i++) { out[n] = FB[i]; listed[n] = 1; n++; } }
    if (include_unlisted)
        for (i = 0; i < (int)(sizeof(EXTRA) / sizeof(EXTRA[0])) && n < max; i++) {
            int dup = 0;
            for (j = 0; j < n; j++) if (out[j] == EXTRA[i]) dup = 1;
            if (!dup) { out[n] = EXTRA[i]; listed[n] = 0; n++; }
        }
    for (i = 1; i < n; i++)                       // insertion sort ascending (n is tiny)
        for (j = i; j > 0 && out[j - 1] > out[j]; j--) {
            k = out[j]; out[j] = out[j - 1]; out[j - 1] = k;
            k = listed[j]; listed[j] = listed[j - 1]; listed[j - 1] = k;
        }
    return n;
}

// ---- callbacks: run in Canon's ASIF task. Touch ONLY volatile counters. -----------------
static void ea_cb_buf(unsigned int arg, unsigned int *info) {
    unsigned int p = info ? info[0] : 0;
    int i, hit = -1;
    (void)arg;
    for (i = 0; i < ea.cfg.nbuf; i++)
        if ((unsigned int)(ea.cfg.mem + (unsigned int)i * ea.cfg.bufbytes) == p) hit = i;
    ea.last_info0 = p;
    ea.last_info1 = info ? info[1] : 0;
    if (ea.phase_stop) { ea.cb_after_stop++; if (hit >= 0) ea.busy[hit] = 0; return; }
    if (hit >= 0) ea.busy[hit] = 0; else ea.cb_unknown++;
    ea.t_cb_last = EA_NOW();
    if (ea.cb_buf < 64) ea.t_cb[ea.cb_buf] = ea.t_cb_last;
    ea.cb_buf++;
}
static void ea_cb_end(unsigned int arg) {
    (void)arg;
    ea.t_end = EA_NOW();
    ea.cb_end++;
}

// ---------------------------------------------------------------------- diagnostics
static void ea_dump(const char *tag) {
    unsigned int c = EA_CTX, a = EA_ASIFCTX;
    EA_LOGF("[%s] t=%u CTX idx=%u init=%u play=%u hwbusy=%u fmt=%u fidx=%u",
            tag, (unsigned int)(EA_NOW() - ea.t_begin),
            EA_RD32(c + 0x00), EA_RD32(c + 0x04), EA_RD32(c + 0x08), EA_RD32(c + 0x0C),
            EA_RD32(c + 0x10), EA_RD32(c + 0x14));
    EA_LOGF("[%s] CTX q34=%08x q38=%08x sem=%08x cbEnd=%08x cbBuf=%08x",
            tag, EA_RD32(c + 0x34), EA_RD32(c + 0x38), EA_RD32(c + 0x3C),
            EA_RD32(c + 0x24), EA_RD32(c + 0x28));
    EA_LOGF("[%s] ASIF init=%08x f18=%08x f3c=%08x f40=%08x f44=%08x f50=%08x",
            tag, EA_RD32(a + 0x0C), EA_RD32(a + 0x18), EA_RD32(a + 0x3C), EA_RD32(a + 0x40),
            EA_RD32(a + 0x44), EA_RD32(a + 0x50));
#if EA_HW_PEEK
    EA_LOGF("[%s] DMA5 A0=%08x A4=%08x A8=%08x AC=%08x B0=%08x B4=%08x",
            tag, EA_RD32(EA_DMA5 + 0x00), EA_RD32(EA_DMA5 + 0x04), EA_RD32(EA_DMA5 + 0x08),
            EA_RD32(EA_DMA5 + 0x0C), EA_RD32(EA_DMA5 + 0x10), EA_RD32(EA_DMA5 + 0x14));
#endif
    EA_LOGF("[%s] ours: queued=%u busy=%d cbBuf=%u cbEnd=%u unk=%u underrun=%u last={%08x,%u}",
            tag, ea.queued, ea_busy_count(), ea.cb_buf, ea.cb_end, ea.cb_unknown, ea.underruns,
            ea.last_info0, ea.last_info1);
}

// compare first words of every function we plan to call. Returns 0 if all match.
static int ea_verify(void) {
    int i, bad = 0;
    for (i = 0; i < EA_NSIGS; i++) {
        unsigned int w0 = EA_RD32(EA_SIGS[i].addr), w1 = EA_RD32(EA_SIGS[i].addr + 4);
        int ok = (w0 == EA_SIGS[i].w0) && (i == EA_NSIGS - 1 || w1 == EA_SIGS[i].w1);
        if (!ok) bad++;
        EA_LOGF("sig %-10s @%08x w0=%08x w1=%08x %s", EA_SIGS[i].name, EA_SIGS[i].addr, w0, w1,
                ok ? "ok" : "MISMATCH");
    }
    {   // format table must contain 24000/16/mono at index 4 (offset 0x20)
        unsigned int t0 = EA_RD32(0xFFBA922Cu);
        int ok = (t0 == 0x00105DC0u);
        if (!ok) bad++;
        EA_LOGF("sig fmt[4] 24000/16/mono w0=%08x %s", t0, ok ? "ok" : "MISMATCH");
    }
    return bad;
}

#ifndef EA_HOST_TEST
static void ea_fw_init_real(void) {
    ea_fw.acquire    = (int (*)(int))0xFF86B0ECu;
    ea_fw.release    = (int (*)(void))0xFF86B120u;
    ea_fw.set_format = (int (*)(int, int, int))0xFF86B480u;
    ea_fw.set_volume = (int (*)(int))0xFF86B54Cu;
    ea_fw.queue      = (int (*)(void *, unsigned int))0xFF86B59Cu;
    ea_fw.start      = (int (*)(void (*)(unsigned int), unsigned int, void (*)(unsigned int, unsigned int *), unsigned int))0xFF86B668u;
    ea_fw.stop       = (int (*)(void))0xFF86B770u;
    ea_fw.mark_stop  = (int (*)(void *, unsigned int))0xFF86B7C4u;
}
#endif

// fill slot i from the producer. returns 1 if the slot now holds data to play, 0 if no data.
static int ea_fill_slot(int i) {
    unsigned char *dst = ea.cfg.mem + (unsigned int)i * ea.cfg.bufbytes;
    unsigned int n, k;
    if (ea.eof) return 0;
    n = (unsigned int)ea.cfg.fill(dst, ea.cfg.bufbytes, ea.cfg.ud);
    if (n == 0) { ea.eof = 1; return 0; }
    if (n < ea.cfg.bufbytes) {                 // last (short) buffer: zero pad -> DMA never reads junk
        for (k = n; k < ea.cfg.bufbytes; k++) dst[k] = 0;
        ea.eof = 1;
    }
    return 1;
}

static void ea_queue_slot(int i) {
    void *p = ea.cfg.mem + (unsigned int)i * ea.cfg.bufbytes;
    ea.busy[i] = 1;                            // mark BEFORE queueing: the callback may fire at once
    ea_fw.queue(p, ea.cfg.bufbytes);
    ea.queued++;
}

static unsigned int ea_timed_call_ms(unsigned int t0) {
    unsigned int d = (unsigned int)(EA_NOW() - t0);
    if (d > 500) ea.slow_calls++;
    return d;
}

// (re)start the playback pipeline: format, volume, prefill, start. Caller holds the semaphore.
static int ea_kick(const char *why) {
    int r, i, pre = 0;
    unsigned int t;
    ea_dump(why);
    EA_FLUSH();
    t = EA_NOW(); r = ea_fw.set_format(ea.cfg.rate, ea.cfg.bits, ea.cfg.ch);
    EA_LOGF("set_format(%d,%d,%d)=%d (%u ms)", ea.cfg.rate, ea.cfg.bits, ea.cfg.ch, r, ea_timed_call_ms(t));
    if (r != 0) { ea.err = EA_E_FMT; ea.state = EA_ERR; return EA_E_FMT; }
    t = EA_NOW(); r = ea_fw.set_volume(ea.cfg.vol);
    EA_LOGF("set_volume(%d)=%d (%u ms)", ea.cfg.vol, r, ea_timed_call_ms(t));
    ea.next = 0;
    for (i = 0; i < ea.cfg.nbuf; i++) ea.busy[i] = 0;
    for (i = 0; i < EA_MAXOUT && i < ea.cfg.nbuf; i++) {
        if (!ea_fill_slot(i)) break;
        ea_queue_slot(i);
        pre++;
    }
    ea.next = pre % ea.cfg.nbuf;
    EA_LOGF("prefilled %d buffers x %u bytes", pre, ea.cfg.bufbytes);
    if (pre == 0) { ea.err = EA_E_NODATA; ea.state = EA_ERR; return EA_E_NODATA; }
    ea_dump("pre-start");
    EA_FLUSH();
    t = EA_NOW();
    r = ea_fw.start(ea_cb_end, EA_COOKIE, ea_cb_buf, 0);
    ea.t_start = EA_NOW();
    EA_LOGF("start()=%d (%u ms)", r, ea_timed_call_ms(t));
    ea.state = ea.eof ? EA_DRAIN : EA_RUN;
    ea_dump("post-start");
    return EA_OK;
}

// Begin playback. Returns EA_OK or a negative EA_E_* (state then = EA_ERR; call ea_end()).
static int ea_begin(const ea_cfg_t *c) {
    int r, i;
    unsigned int t;
    unsigned char *z = (unsigned char *)&ea;
    for (i = 0; i < (int)sizeof(ea); i++) z[i] = 0;
    ea.cfg = *c;
    if (ea.cfg.nbuf > EA_MAXBUF) ea.cfg.nbuf = EA_MAXBUF;
    if (ea.cfg.nbuf < 2) ea.cfg.nbuf = 2;
    if (ea.cfg.vol < 0) ea.cfg.vol = 0;
    if (ea.cfg.vol > 5) ea.cfg.vol = 5;
    ea.t_begin = EA_NOW();
    ea.expect_ms = (ea.cfg.bufbytes / ea_frame_bytes()) * 1000u / (unsigned int)ea.cfg.rate;
    EA_LOGF("==== ea_begin rate=%d bits=%d ch=%d vol=%d buf=%u x%d (%u ms each) mem=%08x ====",
            ea.cfg.rate, ea.cfg.bits, ea.cfg.ch, ea.cfg.vol, ea.cfg.bufbytes, ea.cfg.nbuf,
            ea.expect_ms, (unsigned int)ea.cfg.mem);
    if (ea_verify() != 0) {
        EA_LOG("FIRMWARE SIGNATURE MISMATCH - refusing to call anything. (Is this fw 100c?)");
        ea.err = EA_E_SIG; ea.state = EA_ERR; return EA_E_SIG;
    }
    ea_dump("pre-acquire");
    EA_FLUSH();
    t = EA_NOW();
    r = ea_fw.acquire(2000);                   // finite timeout: a leaked semaphore must not hang us
    EA_LOGF("acquire(2000)=%d (%u ms)%s", r, ea_timed_call_ms(t),
            (r & 1) ? "  <-- FAILED (semaphore held elsewhere? timeout?)" : "");
    if (r & 1) { ea.err = EA_E_ACQ; ea.state = EA_ERR; return EA_E_ACQ; }
    ea.have_acq = 1;
    return ea_kick("kick");
}

// Call this often (every ~5 ms). Refills buffers, detects stalls/underruns/end.
// Elapsed ms between two tick values, never negative. Canon's buffer-complete callback runs in another
// task and may stamp ea.t_cb_last AFTER ea_pump() sampled 'now' (the refill takes time): a plain unsigned
// subtraction then wraps to ~4.29e9 ms and the watchdog reports a bogus STALL (seen on a real camera).
static unsigned int ea_since(unsigned int now, unsigned int ref) {
    int d = (int)(now - ref);
    return d < 0 ? 0u : (unsigned int)d;
}
// Returns the current state (EA_RUN/EA_DRAIN keep going; EA_DONE/EA_STALL/EA_ERR = finished).
static int ea_pump(void) {
    unsigned int now = EA_NOW();
    int guard = 0;
    if (ea.state != EA_RUN && ea.state != EA_DRAIN) return ea.state;

    // 1) Did Canon finalize playback on its own (we starved it)? Must be checked BEFORE refilling,
    //    otherwise the fresh buffers hide the fact that the pipeline already went idle.
    if (ea.state == EA_RUN && ea.cb_buf > 0 && EA_RD32(EA_CTX + 8) == 0) {
        ea.underruns++;
        EA_LOGF("UNDERRUN #%u at t=%u: Canon went idle (play=0, cbEnd=%u) because the buffer queue ran dry",
                ea.underruns, (unsigned int)(now - ea.t_begin), ea.cb_end);
        if (ea.cfg.restart && ea.restarts < EA_MAX_RESTARTS) {
            ea.restarts++;
            EA_LOGF("restart #%u", ea.restarts);
            ea.cb_end = 0;
            if (ea_kick("restart") != EA_OK) return ea.state;
            return ea.state;
        }
        ea.state = EA_STALL; ea.err = EA_E_STALL;
        ea_dump("underrun");
        EA_FLUSH();
        return ea.state;
    }

    // 2) refill: at most EA_MAXOUT buffers in flight, strictly in ring order
    while (!ea.eof && ea_busy_count() < EA_MAXOUT && !ea.busy[ea.next] && guard++ < EA_MAXBUF) {
        if (!ea_fill_slot(ea.next)) break;
        ea_queue_slot(ea.next);
        ea.next = (ea.next + 1) % ea.cfg.nbuf;
    }
    if (ea.eof && ea.state == EA_RUN) { ea.state = EA_DRAIN; EA_LOGF("producer EOF at t=%u", (unsigned int)(now - ea.t_begin)); }

    // 3) progress watchdog (fresh clock: the refill above may have taken a long time)
    now = EA_NOW();
    {
        unsigned int ref = ea.cb_buf ? ea.t_cb_last : ea.t_start;
        unsigned int lim = ea.cb_buf ? (ea.cfg.stall_ms ? ea.cfg.stall_ms : ea.expect_ms * 4u + 500u) : EA_FIRST_CB_MS;
        if (ea_busy_count() > 0 && ea_since(now, ref) > lim) {
            ea.state = EA_STALL;
            ea.err = ea.cb_buf ? EA_E_STALL : EA_E_NOSTART;
            EA_LOGF("STALL: no buffer-complete callback for %u ms (limit %u) cbBuf=%u busy=%d",
                    ea_since(now, ref), lim, ea.cb_buf, ea_busy_count());
            ea_dump("stall");
            EA_FLUSH();
            return ea.state;
        }
    }

    // 4) finished?
    if (ea.state == EA_DRAIN && ea_busy_count() == 0) {
        unsigned int since = ea_since(now, ea.cb_buf ? ea.t_cb_last : ea.t_start);
        if (ea.cb_end || since > EA_END_WAIT_MS) {
            EA_LOGF("drained: cbEnd=%u (end-notification %s) after %u ms", ea.cb_end,
                    ea.cb_end ? "RECEIVED" : "MISSING", (unsigned int)(now - ea.t_begin));
            ea.state = EA_DONE;
        }
    }

    // periodic dump every 500 ms (cheap, log only)
#if EA_TICK_DUMP
    if (ea_since(now, ea.t_dump) >= 500u) { ea.t_dump = now; ea_dump("tick"); }
#endif
    return ea.state;
}

// Stop + release. Always safe to call (even after errors). Mirrors Canon's own teardown order.
static void ea_end(void) {
    int r;
    unsigned int t;
    if (!ea.have_acq) { EA_LOG("ea_end: nothing acquired"); return; }
    ea.phase_stop = 1;
    EA_LOGF("ea_end: state=%d err=%d", ea.state, ea.err);
    EA_FLUSH();
    t = EA_NOW(); r = ea_fw.mark_stop((void *)0, EA_COOKIE);
    EA_LOGF("mark_stop()=%d (%u ms)", r, ea_timed_call_ms(t));
    t = EA_NOW(); r = ea_fw.stop();
    EA_LOGF("stop()=%d (%u ms)", r, ea_timed_call_ms(t));
    EA_FLUSH();
    t = EA_NOW(); r = ea_fw.release();
    EA_LOGF("release()=%d (%u ms)", r, ea_timed_call_ms(t));
    ea.have_acq = 0;
    ea_dump("post-release");
    EA_FLUSH();
}

// Final report. Returns EA_OK or the failure code. Logs a human-readable verdict.
static int ea_report(void) {
    int verdict = ea.err;
    unsigned int n = ea.cb_buf > 64 ? 64 : ea.cb_buf, avg = 0, pct = 0;
    EA_LOG("================ SUMMARY ================");
    EA_LOGF("queued=%u cbBuf=%u cbEnd=%u unknown=%u after_stop=%u underruns=%u restarts=%u slow_calls=%u",
            ea.queued, ea.cb_buf, ea.cb_end, ea.cb_unknown, ea.cb_after_stop, ea.underruns, ea.restarts, ea.slow_calls);
    if (ea.cb_buf)
        EA_LOGF("startup latency: first cbBuf %u ms after start() (expect ~%u ms + codec power-up)",
                (unsigned int)(ea.t_cb[0] - ea.t_start), ea.expect_ms);
    if (n >= 3) {
        avg = (ea.t_cb[n - 1] - ea.t_cb[1]) / (n - 2);
        pct = ea.expect_ms ? (avg * 100u) / ea.expect_ms : 0;
        EA_LOGF("buffer interval avg=%u ms, expected=%u ms => %u pct of real time", avg, ea.expect_ms, pct);
        if (pct < 60)       EA_LOG("  -> DMA runs TOO FAST: not paced by the codec clock (no real audio output?)");
        else if (pct > 150) EA_LOG("  -> DMA runs TOO SLOW: starved or wrong rate programmed");
        else                EA_LOG("  -> DMA pacing OK (consumes at the real sample rate)");
        ea.pace_pct = pct;
        // 32-bit only: CHDK modules do not link libgcc, so no 64-bit multiply/divide (__aeabi_lmul / __aeabi_uldivmod are unresolved).
        // rate <= 96000 so rate*100 <= 9.6e6 fits easily.
        ea.eff_rate = pct ? ((unsigned int)ea.cfg.rate * 100u) / pct : 0u;
        EA_LOGF("effective rate the DMA consumed at: ~%u Hz (requested %d Hz, %d-bit, %d ch)",
                ea.eff_rate, ea.cfg.rate, ea.cfg.bits, ea.cfg.ch);
        if (pct >= 40 && pct <= 60)
        {
            EA_LOG("  -> consumed 2x FASTER than requested (a 4 s clip lasts 2 s). Typical cause: the firmware used a format");
            EA_LOG("     entry other than the requested one (stereo instead of mono, or the next higher rate). Run the format-table");
            EA_LOG("     scan and compare each fmt[] entry (rate/bits/ch) with the rate it really ran at.");
        }
        else if (pct >= 190 && pct <= 210)
            EA_LOG("  -> consumed 2x SLOWER than requested (a 4 s clip lasts 8 s): see the scan, same idea reversed.");
    }
    if (verdict == EA_OK && ea.state != EA_DONE) verdict = EA_E_TIMEOUT;
    if (verdict == EA_OK && ea.cb_buf < ea.queued) {
        EA_LOGF("WARNING: %u buffers queued but only %u completion callbacks", ea.queued, ea.cb_buf);
    }
    switch (verdict) {
        case EA_OK:         EA_LOG("VERDICT: PASS - pipeline ran to completion (did you HEAR it? that is the last check)"); break;
        case EA_E_SIG:      EA_LOG("VERDICT: FAIL - firmware signature mismatch (not fw 100c)"); break;
        case EA_E_ACQ:      EA_LOG("VERDICT: FAIL - could not acquire audio semaphore (held by Canon or by a previous crashed run)"); break;
        case EA_E_FMT:      EA_LOG("VERDICT: FAIL - set_format rejected rate/bits/channels"); break;
        case EA_E_NODATA:   EA_LOG("VERDICT: FAIL - producer gave no data"); break;
        case EA_E_NOSTART:  EA_LOG("VERDICT: FAIL - DMA NEVER completed the first buffer (IRQ not firing / DMA not started / codec clock off)"); break;
        case EA_E_STALL:    EA_LOG("VERDICT: FAIL - playback STALLED mid-stream (refill chain broke)"); break;
        case EA_E_ABORT:    EA_LOG("VERDICT: ABORTED by user"); break;
        default:            EA_LOG("VERDICT: FAIL - did not reach DONE (timeout)"); break;
    }
    EA_FLUSH();
    return verdict;
}

#endif /* ELPH135_AUDIO_V4_H */
