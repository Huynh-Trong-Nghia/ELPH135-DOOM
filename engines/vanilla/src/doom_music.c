// doom_music.c - DOOM background music for the CHDK blob: MUS sequencer + small FM synth.
//
// NOT a bit-exact OPL2 emulator. It reads the game's own GENMIDI patches (the real OPL register
// values DOOM uses) and renders them with a simplified 2-operator FM voice: 9 voices, sine /
// half-sine / abs-sine / pulse waveforms, feedback, FM or additive connection, ADSR with
// exponential segments. Not implemented: tremolo, vibrato, key-scale level/rate, pitch bend.
// The result sounds like DOOM's AdLib music, but not identical to a real chip.
//
// Integer only, no libm (the blob links libc + libgcc softfp only). All lump reads are byte wise
// (ARM946 has no unaligned access). Everything runs in the DOOM task: DM_Render() is called from
// doom_audio.c's da_fill(); the music_module_t entry points are called by s_sound.c.
#include <stdint.h>
#include <string.h>
#include "doom_music.h"
#include "doom_music_tables.h"

#define NVOICES   9
#define MUS_TICKS 140                     // MUS tempo: ticks per second
#define CHUNK     256                     // synth samples rendered per inner pass
#ifndef DM_DECIM
#define DM_DECIM  2                       // synth runs at output_rate/DM_DECIM, linearly upsampled: halves the CPU
#endif                                    // cost (music is band-limited to 6 kHz at 24 kHz output). 1 = full rate

enum { ST_IDLE = 0, ST_ATTACK, ST_DECAY, ST_SUSTAIN, ST_RELEASE };

typedef struct {
    uint32_t ph, inc;                     // phase accumulator / increment (turns * 2^32)
    uint32_t env;                         // envelope amplitude, 24 bit
    int      state;
    uint32_t ak, dk, rk, sl;              // attack/decay/release coefficients (q24), sustain level (24 bit)
    int      sustained, wave;
    uint32_t tl;                          // total level gain, q16
} op_t;

typedef struct {
    int active, chan, note, released;
    unsigned age;
    op_t m, c;
    int fb, conn, p1, p2;
    int mod_off;                          // modulator at total level 63 = inaudible: not computed at all
    int vgain;                            // q8, includes note/channel volume and the per-voice headroom
} voice_t;

static voice_t  vc[NVOICES];
static int      g_nv = NVOICES;           // voices in use: NVOICES, or fewer in "light" mode (performance menu): less synthesis per sample
static unsigned vage;

// --- patches ---------------------------------------------------------------------------------
static const unsigned char *g_genmidi;    // 175 * 36 bytes (after the 8 byte "#OPL_II#" header)
static const unsigned char *g_mus;        // current song
static unsigned g_mus_len, g_mus_start, g_mus_end, g_pos;
static unsigned g_rate = 24000;           // OUTPUT rate
static unsigned g_srate = 24000;          // SYNTH rate (g_rate / DM_DECIM): all pitch/envelope math uses this
static int      g_last;                   // previous synth sample (for the linear upsampler)

// --- player state ----------------------------------------------------------------------------
static int g_playing, g_paused, g_looping, g_mgain;      // g_mgain: q8 master music gain (from DOOM's slider)
static int g_ugain = 256;                                 // q8 user gain (launcher menu, 0 = music off)
static unsigned g_delay;                                  // ticks left until the next events
static unsigned g_samp_left, g_frac, g_spt_q16;           // samples to next tick, fractional carry, samples/tick (q16)
static int  ch_instr[16], ch_vol[16], ch_lastvol[16];

int DM_SetGenmidi(const unsigned char *lump, unsigned len)
{
    if (!lump || len < 8 + 175 * 36 || memcmp(lump, "#OPL_II#", 8) != 0) { g_genmidi = 0; return 0; }
    g_genmidi = lump + 8;
    return 1;
}

void DM_Init(unsigned rate)
{
    g_rate = (rate >= 8000 && rate <= 48000) ? rate : 24000;
    g_srate = g_rate / DM_DECIM;
    g_spt_q16 = (unsigned)(((uint64_t)g_srate << 16) / MUS_TICKS);   // synth samples per MUS tick
    g_playing = g_paused = 0;
    g_mgain = 128;
    memset(vc, 0, sizeof vc);
}

static unsigned rate_k(unsigned k24)                       // tables are for 24000 Hz
{
    uint64_t v = (uint64_t)k24 * DM_TABLE_RATE / g_srate;
    return v > 0xFFFFFFu ? 0xFFFFFFu : (unsigned)v;
}

// --- one operator ----------------------------------------------------------------------------
static int wave_out(int wave, unsigned idx)                // idx 0..1023 = one period
{
    unsigned q = idx >> 8, i = idx & 255;
    int s = (q & 1) ? DM_SIN_Q[256 - i] : DM_SIN_Q[i];
    if (q & 2) s = -s;
    switch (wave & 3) {
        case 1:  return s < 0 ? 0 : s;                     // half sine
        case 2:  return s < 0 ? -s : s;                    // abs sine
        case 3:  return (q & 1) ? 0 : (s < 0 ? -s : s);    // pulse sine
        default: return s;
    }
}

static inline int op_run(op_t *o, int pm)
{
    uint32_t e = o->env;
    unsigned idx = ((o->ph >> 22) + (unsigned)pm) & 1023u;
    uint32_t amp;
    int s;
    switch (o->state) {
    case ST_ATTACK: {
        uint32_t d = (uint32_t)(((uint64_t)(0xFFFFFFu - e) * o->ak) >> 24) + 1;
        e += d;
        if (e >= 0xFF0000u) { e = 0xFFFFFFu; o->state = ST_DECAY; }
        break; }
    case ST_DECAY:
        if (o->dk) { uint32_t d = (((e >> 12) * o->dk) >> 12) + 1; e = (e > d) ? e - d : 0; }
        if (e <= o->sl) { e = o->sl; o->state = ST_SUSTAIN; }
        break;
    case ST_SUSTAIN:
        if (!o->sustained) { uint32_t d = (((e >> 12) * o->rk) >> 12) + 1; e = (e > d) ? e - d : 0; }
        break;
    case ST_RELEASE: {
        uint32_t d = (((e >> 12) * o->rk) >> 12) + 1;       // 32 bit: (e>>12) <= 4095, rk < 2^20
        e = (e > d) ? e - d : 0;
        break; }
    default: e = 0; break;
    }
    o->env = e;
    o->ph += o->inc;
    amp = ((e >> 8) * o->tl) >> 16;                        // 0..65535 (product < 2^32)
    s = wave_out(o->wave, idx);
    return (s * (int)amp) >> 16;                           // |s|<=32767, amp<=65535: fits in 32 bit
}

static void op_setup(op_t *o, const unsigned char *p /* 6 bytes: trem, attack, sustain, wave, scale, level */,
                     uint32_t inc)
{
    unsigned ar = p[1] >> 4, dr = p[1] & 15, sl = p[2] >> 4, rr = p[2] & 15;
    o->ph = 0;
    o->inc = inc;
    o->env = 0;
    o->state = ST_ATTACK;
    o->ak = rate_k(DM_ATT_K[ar ? ar : 1]);                 // rate 0 would mean "never starts": keep it audible
    o->dk = rate_k(DM_DEC_K[dr]);
    o->rk = rate_k(DM_DEC_K[rr ? rr : 1]);                 // rate 0 would hang the note forever
    o->sl = DM_SL_AMP[sl];
    o->sustained = (p[0] & 0x20) ? 1 : 0;
    o->wave = p[3] & 3;
    o->tl = DM_TL_GAIN[p[5] & 0x3F];
}

static uint32_t op_inc(unsigned note, int mult_idx)        // phase increment for MIDI note and OPL multiplier
{
    uint64_t f_q8 = DM_FREQ_Q8[note > 127 ? 127 : note];
    // turns/sample = f * mult2/2 / rate  ->  inc = f_q8/256 * mult2/2 / rate * 2^32
    return (uint32_t)((f_q8 * DM_MULT2[mult_idx & 15] * (1ull << 23)) / g_srate);
}

// --- voices ----------------------------------------------------------------------------------
static int note_gain(int notevol, int chanvol)             // q8, includes headroom for 9 voices
{
    int lin = (notevol * chanvol) / 127;
    int g = (lin * lin) / 127;
    return (g * 100) / 127;                                 // one full-volume note = 0.39 of full scale
}

static void voice_start(int ch, int note, int vol, const unsigned char *instr, int which)
{
    voice_t *v = 0;
    const unsigned char *vo = instr + 4 + which * 16;
    int n, i, flags = instr[0] | (instr[1] << 8), base = (short)(vo[14] | (vo[15] << 8));
    unsigned best = 0xFFFFFFFFu;
    for (i = 0; i < g_nv; i++) if (!vc[i].active) { v = &vc[i]; break; }
    if (!v) {                                              // steal: oldest releasing voice, else oldest voice
        for (i = 0; i < g_nv; i++) { unsigned a = vc[i].age + (vc[i].released ? 0 : 0x40000000u); if (a < best) { best = a; v = &vc[i]; } }
    }
    n = (flags & 1) ? instr[3] : note;                     // fixed note flag
    if (ch == 15 && !(flags & 1)) n = 60;
    n += base;
    if (n < 0) n = 0; else if (n > 127) n = 127;
    v->active = 1; v->chan = ch; v->note = note; v->released = 0; v->age = ++vage;
    op_setup(&v->m, vo + 0, op_inc((unsigned)n, vo[0] & 15));
    op_setup(&v->c, vo + 7, op_inc((unsigned)n, vo[7] & 15));
    v->mod_off = ((vo[5] & 0x3F) == 63) && !(vo[6] & 1);   // (additive voices still need it)
    v->fb = (vo[6] >> 1) & 7;
    v->conn = vo[6] & 1;
    v->p1 = v->p2 = 0;
    v->vgain = note_gain(vol, ch_vol[ch]);
}

static void note_on(int ch, int note, int vol)
{
    const unsigned char *in;
    int idx, flags;
    if (!g_genmidi) return;
    if (ch == 15) { if (note < 35 || note > 81) return; idx = 128 + note - 35; }
    else idx = ch_instr[ch];
    if (idx < 0 || idx > 174) return;
    in = g_genmidi + idx * 36;
    flags = in[0] | (in[1] << 8);
    voice_start(ch, note, vol, in, 0);
    if (flags & 4) voice_start(ch, note, vol, in, 1);      // double voice instrument
}

static void note_off(int ch, int note)
{
    int i;
    for (i = 0; i < NVOICES; i++)
        if (vc[i].active && !vc[i].released && vc[i].chan == ch && vc[i].note == note) {
            vc[i].released = 1; vc[i].m.state = vc[i].c.state = ST_RELEASE;
        }
}

static void chan_release_all(int ch)                       // ch < 0 = every channel
{
    int i;
    for (i = 0; i < NVOICES; i++)
        if (vc[i].active && !vc[i].released && (ch < 0 || vc[i].chan == ch)) {
            vc[i].released = 1; vc[i].m.state = vc[i].c.state = ST_RELEASE;
        }
}

static void all_off_now(void) { memset(vc, 0, sizeof vc); }

// --- MUS sequencer ---------------------------------------------------------------------------
static void chan_reset(void)
{
    int i;
    for (i = 0; i < 16; i++) { ch_instr[i] = 0; ch_vol[i] = 127; ch_lastvol[i] = 127; }
}

static void song_rewind(void)
{
    g_pos = g_mus_start; g_delay = 0; g_samp_left = 0; g_frac = 0;
    chan_reset();
}

static void seq_event(void)
{
    unsigned b, type, ch, last;
    if (g_pos >= g_mus_end) {                              // ran off the end without a score-end event
        chan_release_all(-1);
        if (g_looping) { song_rewind(); g_delay = 1; } else g_playing = 0;
        return;
    }
    b = g_mus[g_pos++];
    last = b & 0x80; type = (b >> 4) & 7; ch = b & 15;
    switch (type) {
    case 0:                                                // release note
        if (g_pos < g_mus_end) note_off((int)ch, g_mus[g_pos++] & 127);
        break;
    case 1: {                                              // play note [+volume]
        unsigned nb, note;
        if (g_pos >= g_mus_end) break;
        nb = g_mus[g_pos++]; note = nb & 127;
        if (nb & 0x80) { if (g_pos < g_mus_end) ch_lastvol[ch] = g_mus[g_pos++] & 127; }
        note_on((int)ch, (int)note, ch_lastvol[ch]);
        break; }
    case 2: if (g_pos < g_mus_end) g_pos++; break;         // pitch bend: ignored
    case 3:                                                // system event
        if (g_pos < g_mus_end) { unsigned c = g_mus[g_pos++]; if (c == 10) all_off_now(); else if (c == 11) chan_release_all((int)ch); }
        break;
    case 4:                                                // controller
        if (g_pos + 2 <= g_mus_end) {
            unsigned c = g_mus[g_pos++], val = g_mus[g_pos++] & 127;
            if (c == 0) ch_instr[ch] = (int)val;           // program change
            else if (c == 3) ch_vol[ch] = (int)val;        // channel volume (applies to new notes)
        }
        break;
    case 6:                                                // score end
        if (g_looping) { chan_release_all(-1); song_rewind(); g_delay = 1; }
        else { g_playing = 0; chan_release_all(-1); }
        return;
    default: break;                                        // 5 = end of measure, 7 = unused
    }
    if (last) {                                            // variable length delay in ticks
        unsigned d = 0, k;
        for (k = 0; k < 5 && g_pos < g_mus_end; k++) { unsigned x = g_mus[g_pos++]; d = (d << 7) | (x & 127); if (!(x & 0x80)) break; }
        g_delay = d;
    }
}

// --- rendering -------------------------------------------------------------------------------
static void synth(int *out, unsigned n)                    // n synth samples -> out[] (master gain applied)
{
    unsigned i;
    int v;
    for (i = 0; i < n; i++) out[i] = 0;
    for (v = 0; v < NVOICES; v++) {
        voice_t *p = &vc[v];
        if (!p->active) continue;
        for (i = 0; i < n; i++) {
            int o;
            if (p->mod_off) {
                o = op_run(&p->c, 0);
                p->m.env = 0;                                  // keep its state sane
            } else {
                int fbm = p->fb ? (p->p1 + p->p2) >> (12 - p->fb) : 0;
                int mo = op_run(&p->m, fbm);
                if (p->conn) o = mo + op_run(&p->c, 0);
                else         o = op_run(&p->c, mo >> 4);
                p->p2 = p->p1; p->p1 = mo;
            }
            out[i] += (o * p->vgain) >> 8;
            if (p->c.state == ST_RELEASE && p->c.env < 0x4000u) { p->active = 0; break; }
            if (p->c.state == ST_SUSTAIN && !p->c.sustained && p->c.env < 0x4000u) { p->active = 0; break; }
        }
    }
    {
        int gg = (g_mgain * g_ugain) >> 8;                 // both q8, <= 256 each
        for (i = 0; i < n; i++) out[i] = (out[i] * gg) >> 8;
    }
}

// add k synth samples to acc[] at the OUTPUT rate (linear interpolation when DM_DECIM > 1)
static void emit(int *acc, const int *syn, unsigned k)
{
    unsigned i;
#if DM_DECIM == 2
    for (i = 0; i < k; i++) { acc[2 * i] += (g_last + syn[i]) >> 1; acc[2 * i + 1] += syn[i]; g_last = syn[i]; }
#else
    for (i = 0; i < k; i++) acc[i] += syn[i];
    g_last = k ? syn[k - 1] : g_last;
#endif
}

int DM_Active(void) { return g_playing && !g_paused && g_mgain > 0 && g_ugain > 0; }
void DM_SetLight(int on) {                                  // 1 = 5 voices (less CPU, thinner sound), 0 = all 9
    int n = on ? 5 : NVOICES, i;
    if (n == g_nv) return;
    if (n < g_nv) for (i = n; i < NVOICES; i++) vc[i].active = 0;   // the extra voices are cut at once
    g_nv = n;
}
void DM_SetUserGain(int g256) { g_ugain = g256 < 0 ? 0 : (g256 > 256 ? 256 : g256); }

void DM_Render(int *acc, unsigned n)                       // n OUTPUT samples
{
    unsigned m = n / DM_DECIM;                             // synth samples needed
    int syn[CHUNK];
    if (!g_playing || g_paused || !g_mus) return;
    while (m) {
        unsigned k;
        if (g_samp_left == 0) {
            if (g_delay > 0) g_delay--;
            { unsigned guard = 0; while (g_delay == 0 && g_playing && guard++ < 4096) seq_event(); }
            g_frac += g_spt_q16; g_samp_left = g_frac >> 16; g_frac &= 0xFFFFu;
            if (!g_playing) {                              // song ended: let the last notes ring out briefly
                k = m > CHUNK ? CHUNK : m;
                synth(syn, k); emit(acc, syn, k);
                break;
            }
            if (g_samp_left == 0) continue;
        }
        k = m < g_samp_left ? m : g_samp_left;
        if (k > CHUNK) k = CHUNK;
        synth(syn, k);
        emit(acc, syn, k);
        acc += k * DM_DECIM; m -= k; g_samp_left -= k;
    }
}

// --- control ---------------------------------------------------------------------------------
int DM_Play(const unsigned char *mus, unsigned len, int looping)
{
    unsigned slen, sstart;
    g_playing = 0;
    all_off_now();
    if (!mus || len < 16 || memcmp(mus, "MUS\x1A", 4) != 0) return 0;
    slen = mus[4] | (mus[5] << 8); sstart = mus[6] | (mus[7] << 8);
    if (sstart >= len) return 0;
    g_mus = mus; g_mus_len = len; g_mus_start = sstart;
    g_mus_end = (sstart + slen <= len && slen > 0) ? sstart + slen : len;
    g_looping = looping; g_paused = 0;
    song_rewind();
    g_last = 0;
    g_playing = g_genmidi ? 1 : 0;                         // without GENMIDI there is nothing to play with
    return g_playing;
}

void DM_Stop(void)               { g_playing = 0; all_off_now(); }
void DM_Pause(int p)             { g_paused = p; if (p) all_off_now(); }
int  DM_IsPlaying(void)          { return g_playing; }
void DM_SetVolume(int v)         // DOOM passes 0..127 (menu step * 8, max 120)
{
    int g = (v * 256) / 120;
    g_mgain = g < 0 ? 0 : (g > 256 ? 256 : g);
}
