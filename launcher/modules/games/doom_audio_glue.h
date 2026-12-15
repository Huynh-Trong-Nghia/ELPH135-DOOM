// doom_audio_glue.h - launcher side of the DOOM sound effects (ELPH135 / IXUS145, fw 100c).
//
// Sits between the blob's mixer (doom_audio.c, produces PCM) and Canon's own audio API
// (elph135_audio_v4.h, plays PCM). It owns:
//   * the stream lifecycle  (start on demand, stop when idle / on error / on exit)
//   * the DMA buffers       (uncached memory carved from the top of the raw buffer)
//   * the HARDWARE VOLUME   0..5 (5 = loudest, default 5), changed with the VIDEO key,
//                           remembered in A/DOOMVOL.CFG
//   * a failure policy      audio can NEVER take the game down: any error -> silence
//
// Pure logic, no CHDK includes, so it is also compiled on a PC against a fake firmware
// (engines/vanilla/tests/host_test.c). The including file must define BEFORE including this header
// (same contract as elph135_audio_v4.h, plus the DAG_* ones):
//   EA_LOG(const char *)  EA_FLUSH()  EA_NOW()  EA_SLEEP(ms)  [EA_RD32(a)]
//   DAG_KEY_VOL()          1 while the volume key is physically held
//   DAG_VOL_LOAD()         saved level 0..5, or -1 if none
//   DAG_VOL_SAVE(v)        persist the level
//   DAG_OSD(const char *)  show a short text on screen      DAG_OSD_HIDE()  remove it
#ifndef DOOM_AUDIO_GLUE_H
#define DOOM_AUDIO_GLUE_H

#ifndef EA_MAX_RESTARTS
#define EA_MAX_RESTARTS 1000000   // streaming: an underrun (level load!) restarts, always
#endif
#ifndef EA_TICK_DUMP
#define EA_TICK_DUMP 0            // no 500 ms state dumps while playing
#endif
#include "elph135_audio_v4.h"
#if !defined(ELPH135_AUDIO_VERSION) || ELPH135_AUDIO_VERSION != 4 || !defined(EA_HAS_SINCE)
#error "doom_audio_glue.h is written against elph135_audio_v4.h"
#endif

// ---------------------------------------------------------------- stream parameters
#define DAG_RATE          24000   // Hz, mono, signed 16-bit. 24000/16/mono is the format entry the
                                  // firmware signature check already proves exists (index 4).
#define DAG_BUF_FRAMES    2048    // 85 ms per DMA buffer. Smaller = less sound latency but the
                                  // game loop must call audio_pump() more often (frame time!).
#define DAG_NBUF          4       // buffers carved from the audio memory (3 in flight, see EA_MAXOUT)
#define DAG_MEM_BYTES     0x10000 // audio memory block (64 KB; only DAG_NBUF*DAG_BUF_FRAMES*2 = 16 KB used)
#define DAG_VOL_DEFAULT   5       // hardware volume at first start: the maximum
#define DAG_VOL_MAX       5
#define DAG_MAX_FAILS     3       // consecutive failed/aborted streams before audio is given up
#define DAG_STABLE_MS     10000   // a stream that ran this long without trouble clears the fail count
#define DAG_OSD_MS        1500    // how long "VOL n/5" stays on screen

enum { DAG_OFF = 0, DAG_RUN, DAG_DEAD };

typedef struct {
    int state;                    // DAG_OFF (not streaming) / DAG_RUN / DAG_DEAD (audio disabled)
    int vol;                      // hardware volume 0..5
    int fails;
    int sig_ok;                   // firmware signature verified (else audio_present = 0)
    int key_prev;
    int vol_event;                // set on a volume change, consumed by dag_vol_event()
    int key_lock;                 // 1 while the settings menu is open: the volume key is ignored (the menu has its own control)
    int osd_on;
    unsigned int osd_t;
    unsigned int t_start;         // when the current stream started
    unsigned char *mem;           // UNCACHED DMA memory, 32-byte aligned
    int (*fill)(void *, unsigned int, void *);
    void *fill_ud;
    unsigned int starts, stops, underruns_seen;
} dag_t;

static dag_t dag;

// ---------------------------------------------------------------- init / volume
// mem = uncached DMA memory (DAG_MEM_BYTES, 32-byte aligned) or 0 if none could be reserved.
// Read-only toward the firmware: only the signature check, nothing is called. Returns 1 if audio
// can be offered to the blob.
static int dag_init(unsigned char *mem) {
    int v, bad;
    unsigned char *z = (unsigned char *)&dag;
    unsigned int i;
    for (i = 0; i < (unsigned int)sizeof(dag); i++) z[i] = 0;    // explicit reset: never trust statics
    dag.mem = mem;
    dag.vol = DAG_VOL_DEFAULT;
    v = DAG_VOL_LOAD();
    if (v >= 0 && v <= DAG_VOL_MAX) dag.vol = v;
    dag.key_prev = DAG_KEY_VOL() ? 1 : 0;                         // a key still held from launching is not a press
    if (!mem) { EA_LOG("audio: no DMA memory -> silent"); dag.state = DAG_DEAD; return 0; }
    bad = ea_verify();
    dag.sig_ok = (bad == 0);
    if (!dag.sig_ok) { EA_LOG("audio: firmware signature MISMATCH -> silent (nothing was called)"); dag.state = DAG_DEAD; return 0; }
    EA_LOGF("audio: signature ok, volume %d/%d, %d Hz mono, %d x %d bytes", dag.vol, DAG_VOL_MAX,
            DAG_RATE, DAG_NBUF, DAG_BUF_FRAMES * 2);
    return 1;
}

static void dag_osd_volume(void) {
    char b[24];
    sprintf(b, " VOL %d/%d ", dag.vol, DAG_VOL_MAX);
    DAG_OSD(b);
    dag.osd_on = 1;
    dag.osd_t = EA_NOW();
}

// ---------------------------------------------------------------- stream control
static void dag_fill_cfg(ea_cfg_t *c) {
    c->rate = DAG_RATE; c->bits = 16; c->ch = 1; c->vol = dag.vol;
    c->bufbytes = DAG_BUF_FRAMES * 2u; c->nbuf = DAG_NBUF; c->mem = dag.mem;
    c->fill = dag.fill; c->ud = dag.fill_ud;
    c->stall_ms = 0;
    c->restart = 1;               // streaming: if Canon idles because we starved (level load), restart
}

// stop + release. Safe to call in any state.
static void dag_teardown(void) {
    if (dag.state == DAG_RUN) {
        ea_end();                 // mark_stop -> stop -> release, Canon's own order
        dag.stops++;
        EA_LOGF("audio: stream stopped (#%u, %u underruns seen)", dag.stops, ea.underruns);
    }
    if (dag.state != DAG_DEAD) dag.state = DAG_OFF;
}

static void dag_note_failure(const char *why) {
    dag.fails++;
    EA_LOGF("audio: FAILURE %d/%d (%s)", dag.fails, DAG_MAX_FAILS, why);
    if (dag.fails >= DAG_MAX_FAILS) { dag.state = DAG_DEAD; EA_LOG("audio: giving up for this session"); }
    EA_FLUSH();
}

// Start the stream (or restart it with the current volume). 0 ok, >0 muted/not now, <0 failed.
static int dag_begin(void) {
    ea_cfg_t c;
    int r;
    if (dag.state == DAG_DEAD) return -1;
    if (dag.vol <= 0) return 1;                                  // level 0 = off: do not even wake the codec
    if (!dag.fill) return -1;
    ea_fw_init_real();
    dag_fill_cfg(&c);
    EA_LOGF("audio: starting stream (volume %d)", dag.vol);
    r = ea_begin(&c);
    if (r != EA_OK) {
        ea_end();                                                // releases whatever was acquired
        dag.state = DAG_OFF;
        dag_note_failure("ea_begin failed");
        return -1;
    }
    dag.state = DAG_RUN;
    dag.t_start = EA_NOW();
    dag.starts++;
    EA_FLUSH();
    return 0;
}

// ---- ABI callbacks (called by the blob) ------------------------------------------------------
static int dag_start(int (*fill)(void *, unsigned int, void *), void *ud) {
    dag.fill = fill; dag.fill_ud = ud;
    if (dag.state == DAG_RUN) return 0;
    return dag_begin();
}

static void dag_stop(void) {
    dag_teardown();
    EA_FLUSH();
}

// Set the hardware volume (0..5). Used by the volume key (cycle) and by the Sound Settings menu. Applies now: a running
// stream is restarted with the new level (Canon's verified sequence: set_volume only before start).
static void dag_change_volume(int v) {
    if (v < 0) v = 0;
    if (v > DAG_VOL_MAX) v = DAG_VOL_MAX;
    if (v == dag.vol) return;
    dag.vol = v;
    DAG_VOL_SAVE(dag.vol);
    if (!dag.key_lock) { dag.vol_event = 1; dag_osd_volume(); }   // menu open: it plays its own test sound, no OSD
    EA_LOGF("audio: volume -> %d", dag.vol);
    if (dag.state == DAG_RUN) {
        dag_teardown();
        if (dag.vol > 0) dag_begin();                            // level 0: stay off, blob sees pump()==0
        EA_FLUSH();
    }
}

static void dag_poll_key(unsigned int now) {
    int k = DAG_KEY_VOL() ? 1 : 0;
    (void)now;
    if (dag.key_lock) { dag.key_prev = k; return; }              // menu open: it owns the keys
    if (k && !dag.key_prev)                                      // rising edge: 5 -> 4 -> ... -> 0 -> 5
        dag_change_volume((dag.vol + DAG_VOL_MAX) % (DAG_VOL_MAX + 1));
    dag.key_prev = k;
}

static int dag_pump(void) {
    unsigned int now = EA_NOW();
    int st;
    dag_poll_key(now);
    if (dag.osd_on && ea_since(now, dag.osd_t) >= DAG_OSD_MS) { DAG_OSD_HIDE(); dag.osd_on = 0; }
    if (dag.state != DAG_RUN) return 0;
    st = ea_pump();
    if (st == EA_RUN || st == EA_DRAIN) {
        if (dag.fails && ea_since(now, dag.t_start) >= DAG_STABLE_MS) dag.fails = 0;
        return 1;
    }
    // EA_STALL / EA_ERR / EA_DONE: the pipeline is broken or finished -> silence, never a hang
    dag.underruns_seen += ea.underruns;
    EA_LOGF("audio: stream ended by itself (state=%d err=%d)", st, ea.err);
    ea_report();
    dag_teardown();
    dag_note_failure("stream stalled");
    return 0;
}

static int dag_vol_event(void) {
    int e = dag.vol_event;
    dag.vol_event = 0;
    return e;
}

#endif /* DOOM_AUDIO_GLUE_H */
