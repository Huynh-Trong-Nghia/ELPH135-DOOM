// doom_audio.c - DOOM sound effects for the CHDK blob (ELPH135).
//
// A small software mixer + the doomgeneric sound_module_t. It knows NOTHING about the camera:
// it only produces signed 16-bit mono PCM on request (da_fill) and hands that producer to the
// launcher through the ABI (doom_chdk_abi.h, audio block). The launcher owns the Canon audio
// driver (elph135_audio_v4.h), the DMA buffers and the hardware volume (steps 0..5).
//
// Built with -DFEATURE_SOUND (so doomgeneric's i_sound.c references DG_sound_module /
// DG_music_module) and an empty stub <SDL_mixer.h> on the include path - see build-blob.sh.
//
// Threading: everything here runs in the DOOM task. The launcher calls da_fill() from inside
// audio_pump(), which the blob itself calls (DA_Pump) - so the mixer state needs no locking.
//
// Music: MUS songs are played by doom_music.c (FM synth using the WAD's GENMIDI patches) and mixed
// into the same stream here.
#include <stdlib.h>
#include <string.h>

#include "doomtype.h"
#include "i_sound.h"
#include "w_wad.h"
#include "z_zone.h"
#include "m_misc.h"
#include "s_sound.h"
#include "sounds.h"
#include "doom_chdk_abi.h"
#include "doom_music.h"

extern doom_cb_t *g_cb;
extern int sfxVolume;                       // s_sound.c: menu slider 0..15

// ------------------------------------------------------------------------------ tunables
#define DA_NUM_CHANNELS   8                 // >= snd_channels (8 by default)
#define DA_ACC_FRAMES     512               // mixing chunk (int accumulator on the stack/BSS)
#define DA_IDLE_STOP_MS   4000              // stop the stream after this much pure silence
                                            // (0 = keep the stream, and the speaker amp, on forever)
#define DA_GAIN_UNITY     120               // DOOM channel volume that maps to 100% (menu max = 15*8)
#define DA_RETRY_MS       1000              // min gap between two stream start attempts
#define DA_MAX_FAILS      3                 // consecutive failed starts before audio is disabled

// config variables that m_config.c references when FEATURE_SOUND is set (normally in i_sdlsound.c)
int   use_libsamplerate   = 0;
float libsamplerate_scale = 0.65f;

typedef struct {
    const unsigned char *data;              // 8-bit unsigned PCM, first 16 pad bytes already skipped
    unsigned int len;                       // samples
    unsigned int pos;                       // read position, 16.16 fixed point
    unsigned int step;                      // src_rate / out_rate, 16.16
    int gain;                               // 0..256 (256 = full scale)
    int lump;                               // lump held in the zone (PU_STATIC), -1 = none
    volatile int active;
} da_chan_t;

static da_chan_t da_ch[DA_NUM_CHANNELS];
static int          da_inited;              // I_InitSound ran and the module is usable
static int          da_ready;               // S_Init finished (first I_UpdateSound seen)
static int          da_stream_on;           // the launcher stream is (believed) running
static int          da_dead;                // audio permanently disabled for this session
static int          da_fails;
static unsigned int da_rate;                // output rate (Hz)
static unsigned int da_idle_frames;         // consecutive silent frames produced
static unsigned int da_idle_limit;          // = rate * DA_IDLE_STOP_MS / 1000
static unsigned int da_next_try;            // earliest tick for the next start attempt

static void da_log(const char *s) { if (g_cb && g_cb->log) g_cb->log(s); }

// --- profiling: how much CPU the mixer + music cost (ticks are 10 ms: only the totals are meaningful)
static unsigned pf_fills, pf_ms, pf_max, pf_music_ms, pf_t0, pf_next;
static void da_prof_report(const char *why)
{
    char b[128];
    unsigned now, wall;
    if (!g_cb || !g_cb->audio_log || pf_fills == 0) return;
    now = g_cb->get_ticks_ms();
    wall = now - pf_t0;
    M_snprintf(b, sizeof(b), "cpu[%s]: %u refills, mixer+music %u ms of %u ms wall (%u%%), music %u ms, worst refill %u ms",
               why, pf_fills, pf_ms, wall, wall ? (pf_ms * 100u) / wall : 0u, pf_music_ms, pf_max);
    g_cb->audio_log(b);
}
static void da_prof_reset(void)
{
    pf_fills = pf_ms = pf_max = pf_music_ms = 0;
    pf_t0 = g_cb->get_ticks_ms();
    pf_next = pf_t0 + 20000u;
}

// ------------------------------------------------------------------------------ mixer
// add one channel into acc[0..n). Linear interpolation between neighbouring 8-bit samples.
static void da_mix_channel(da_chan_t *c, int *acc, unsigned int n, int scale)
{
    const unsigned char *d = c->data;
    unsigned int pos = c->pos, step = c->step, len = c->len, i;
    int gain = (c->gain * scale) >> 8;                  // scale = user level from the launcher menu (256 = 100 %)

    for (i = 0; i < n; i++) {
        unsigned int idx = pos >> 16;
        int a, b, f, s;
        if (idx >= len) break;
        a = (int)d[idx] - 128;
        b = (idx + 1 < len) ? (int)d[idx + 1] - 128 : a;
        f = (int)((pos >> 8) & 0xFF);
        s = a + (((b - a) * f) >> 8);       // -128..127
        acc[i] += s * gain;                 // gain 256 => s*256 = 16-bit full scale
        pos += step;
    }
    c->pos = pos;
    if ((pos >> 16) >= len) c->active = 0;  // finished (lump is released later in da_collect)
}

// producer called by the launcher: write EXACTLY 'bytes' bytes of s16 mono PCM.
static int da_fill(void *dst, unsigned int bytes, void *ud)
{
    volatile short *out = (volatile short *)dst;     // DMA memory is uncached: plain stores
    unsigned int frames = bytes >> 1, done = 0, i;
    int acc[DA_ACC_FRAMES];
    int any = 0, c;
    int sfx_scale = g_cb->snd_sfx_scale, mus_scale = g_cb->snd_music_scale;
    unsigned t0 = g_cb->get_ticks_ms(), t1;
    (void)ud;
    DM_SetUserGain(mus_scale);                              // level 0 makes DM_Active() false -> stream may idle-stop

    while (done < frames) {
        unsigned int n = frames - done;
        if (n > DA_ACC_FRAMES) n = DA_ACC_FRAMES;
        for (i = 0; i < n; i++) acc[i] = 0;
        for (c = 0; c < DA_NUM_CHANNELS; c++) {
            if (da_ch[c].active) { any = 1; da_mix_channel(&da_ch[c], acc, n, sfx_scale); }
        }
        if (DM_Active()) {                                     // background music
            unsigned m0 = g_cb->get_ticks_ms();
            DM_SetUserGain(mus_scale);
            any = 1; DM_Render(acc, n);
            pf_music_ms += g_cb->get_ticks_ms() - m0;
        }
        for (i = 0; i < n; i++) {
            int v = acc[i];
            if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
            out[done + i] = (short)v;
        }
        done += n;
    }
    if (any) da_idle_frames = 0; else da_idle_frames += frames;
    t1 = g_cb->get_ticks_ms() - t0;
    pf_fills++; pf_ms += t1; if (t1 > pf_max) pf_max = t1;
    return (int)bytes;
}

// ------------------------------------------------------------------------------ channels
static void da_release(int c)               // stop + give the lump back to the zone cache
{
    int lump = da_ch[c].lump, k, shared = 0;
    da_ch[c].active = 0;
    da_ch[c].lump = -1;
    da_ch[c].data = 0;
    if (lump < 0) return;
    // several channels may play the same lump (rapid fire): only unlock it when the LAST user
    // is done, otherwise the zone could purge the data under a channel that is still reading it
    for (k = 0; k < DA_NUM_CHANNELS; k++) if (k != c && da_ch[k].lump == lump) shared = 1;
    if (!shared) W_ReleaseLumpNum(lump);
}

static void da_release_all(void)
{
    int c;
    for (c = 0; c < DA_NUM_CHANNELS; c++) da_release(c);
}

static void da_collect(void)                // free lumps of channels that finished on their own
{
    int c;
    for (c = 0; c < DA_NUM_CHANNELS; c++)
        if (!da_ch[c].active && da_ch[c].lump >= 0) da_release(c);
}

// ------------------------------------------------------------------------------ stream control
static void da_ensure_stream(void)
{
    unsigned int now;
    int r;
    if (da_stream_on || da_dead || !g_cb->audio_present || !g_cb->audio_start) return;
    now = g_cb->get_ticks_ms();
    if ((int)(now - da_next_try) < 0) return;           // a start failed recently: do not hammer Canon
    da_idle_frames = 0;
    r = g_cb->audio_start(da_fill, 0);
    if (r == 0) { da_stream_on = 1; da_fails = 0; da_prof_reset(); }
    else if (r < 0) {
        da_next_try = now + DA_RETRY_MS;                // failed: wait before the next attempt
        if (++da_fails >= DA_MAX_FAILS) { da_dead = 1; da_log("audio: disabled (start failed)"); }
    }                                                   // r > 0: muted (level 0), costs nothing, no wait
}

// called very often by doomgeneric_chdk.c (frame, sleep loop) and from I_UpdateSound
void DA_Pump(void)
{
    int running;
    if (!da_inited || !g_cb->audio_present || !g_cb->audio_pump) return;
    DM_SetLight(g_cb->perf_music_light);
    DM_SetUserGain(g_cb->snd_music_scale);  // also while the stream is off: raising the level must restart the music
    running = g_cb->audio_pump();           // refills buffers, reads the volume key
    if (!da_stream_on) {
        if (DM_Active()) da_ensure_stream();   // music needs the stream even if no sfx is playing
        return;
    }
    if (!running) {                         // stalled / stopped / muted by the launcher
        da_prof_report("stream-lost");
        da_stream_on = 0;
        da_release_all();                   // DOOM must see the channels as finished
    } else if ((int)(g_cb->get_ticks_ms() - pf_next) >= 0) {
        da_prof_report("20s");              // periodic CPU report in A/DOOMAUD.TXT
        pf_next = g_cb->get_ticks_ms() + 20000u;
    } else if (DA_IDLE_STOP_MS && da_idle_frames >= da_idle_limit) {
        da_prof_report("idle-stop");
        g_cb->audio_stop();                 // only silence for a while: power the amp down
        da_stream_on = 0;
    }
}

// test sound for the launcher menu (called while the game is frozen, from inside the key callback)
static void da_blip(void)
{
    if (da_ready) S_StartSound(0, sfx_pistol);
}

// called once per displayed frame (DG_DrawFrame): test blip after a hardware volume change.
// S_StartSound() is safe here - we are outside S_UpdateSounds' channel loop.
void DA_Frame(void)
{
    if (!da_ready) return;
    if (g_cb->audio_vol_event && g_cb->audio_vol_event()) S_StartSound(0, sfx_pistol);
}

// ------------------------------------------------------------------------------ sound_module_t
static boolean da_init(boolean use_sfx_prefix)
{
    int c;
    (void)use_sfx_prefix;
    if (!g_cb->audio_present || !g_cb->audio_start || !g_cb->audio_pump || !g_cb->audio_stop
        || g_cb->audio_rate < 8000 || g_cb->audio_rate > 48000) {
        da_log("audio: launcher offers none -> silent");
        return false;                       // module not used -> DOOM runs silent, as before
    }
    for (c = 0; c < DA_NUM_CHANNELS; c++) { da_ch[c].active = 0; da_ch[c].lump = -1; da_ch[c].data = 0; }
    da_rate = g_cb->audio_rate;
    da_idle_limit = (da_rate / 1000u) * DA_IDLE_STOP_MS;
    DM_Init(da_rate);
    da_inited = 1;
    g_cb->snd_blip = da_blip;                // the launcher menu may now ask for a test sound
    sfxVolume = 15;                         // start at the loudest menu step (the slider still works)
    da_log("audio: sfx mixer ready");
    return true;
}

static void da_shutdown(void)
{
    if (!da_inited) return;
    g_cb->snd_blip = 0;
    DM_Stop();
    da_release_all();
    if (da_stream_on) da_prof_report("exit");
    if (da_stream_on && g_cb->audio_stop) g_cb->audio_stop();
    da_stream_on = 0;
    da_inited = 0;
}

static int da_get_lumpnum(sfxinfo_t *sfx)
{
    char name[9];
    if (sfx->link != NULL) sfx = sfx->link; // linked sounds share the lump of their target
    M_snprintf(name, sizeof(name), "ds%s", sfx->name);
    return W_GetNumForName(name);
}

static void da_update(void)
{
    da_ready = 1;                           // S_Init is done once S_UpdateSounds runs
    DA_Pump();
    da_collect();
}

static int da_gain_from_vol(int vol)
{
    int g = (vol * 256) / DA_GAIN_UNITY;
    if (g > 256) g = 256;
    if (g < 0)   g = 0;
    return g;
}

static void da_update_params(int channel, int vol, int sep)
{
    (void)sep;                              // single mono speaker: no panning
    if (channel < 0 || channel >= DA_NUM_CHANNELS) return;
    da_ch[channel].gain = da_gain_from_vol(vol);
}

static int da_start_sound(sfxinfo_t *sfx, int channel, int vol, int sep)
{
    unsigned int lumplen, length, srate;
    const unsigned char *lump;
    int lumpnum;

    if (!da_inited || da_dead || channel < 0 || channel >= DA_NUM_CHANNELS) return -1;
    da_release(channel);

    lumpnum = sfx->lumpnum;
    if (lumpnum < 0) return -1;
    lump = (const unsigned char *)W_CacheLumpNum(lumpnum, PU_STATIC);
    lumplen = (unsigned int)W_LumpLength((unsigned int)lumpnum);

    // DMX header: u16 format (3), u16 rate, u32 length; the DMX lib skips 16 bytes at both ends
    if (lumplen < 8 || lump[0] != 0x03 || lump[1] != 0x00) { W_ReleaseLumpNum(lumpnum); return -1; }
    srate  = (unsigned int)((lump[3] << 8) | lump[2]);
    length = ((unsigned int)lump[7] << 24) | ((unsigned int)lump[6] << 16)
           | ((unsigned int)lump[5] << 8)  |  (unsigned int)lump[4];
    if (length > lumplen - 8 || length <= 48 || srate == 0) { W_ReleaseLumpNum(lumpnum); return -1; }

    da_ch[channel].data = lump + 8 + 16;
    da_ch[channel].len  = length - 32;
    da_ch[channel].pos  = 0;
    da_ch[channel].step = (srate << 16) / da_rate;
    da_ch[channel].lump = lumpnum;
    da_ch[channel].active = 0;
    da_ch[channel].gain = da_gain_from_vol(vol);
    da_ch[channel].active = 1;

    da_ensure_stream();                     // may block a little the first time (codec power-up)
    if (!da_stream_on) { da_release(channel); return -1; }
    return channel;
}

static void da_stop_sound(int channel)
{
    if (channel < 0 || channel >= DA_NUM_CHANNELS) return;
    da_release(channel);
}

static boolean da_sound_is_playing(int channel)
{
    if (channel < 0 || channel >= DA_NUM_CHANNELS) return false;
    return da_ch[channel].active ? true : false;
}

static snddevice_t da_devices[] = { SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS,
                                    SNDDEVICE_WAVEBLASTER, SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32 };

sound_module_t DG_sound_module =
{
    da_devices,
    sizeof(da_devices) / sizeof(da_devices[0]),
    da_init,
    da_shutdown,
    da_get_lumpnum,
    da_update,
    da_update_params,
    da_start_sound,
    da_stop_sound,
    da_sound_is_playing,
    NULL,                                   // no precache: lumps are loaded on first use
};

// ------------------------------------------------------------------------------ music_module_t
static int          mu_genmidi_tried;
static unsigned     mu_len;                 // length of the registered song

static boolean mu_init(void)                { return da_inited ? true : false; }
static void    mu_shutdown(void)            { DM_Stop(); }
static void    mu_setvol(int v)             { DM_SetVolume(v); }
static void    mu_pause(void)               { DM_Pause(1); }
static void    mu_resume(void)              { DM_Pause(0); if (DM_Active()) da_ensure_stream(); }
static void    mu_unregister(void *h)       { (void)h; }
static void    mu_stop(void)                { DM_Stop(); }
static boolean mu_playing(void)             { return DM_IsPlaying() ? true : false; }

static void *mu_register(void *data, int len)
{
    if (!da_inited || !data || len < 16) return NULL;
    if (!mu_genmidi_tried) {                // the OPL patch bank DOOM itself uses; loaded once, kept
        int l = W_CheckNumForName("GENMIDI");
        mu_genmidi_tried = 1;
        if (l >= 0) DM_SetGenmidi((const unsigned char *)W_CacheLumpNum(l, PU_STATIC), (unsigned)W_LumpLength((unsigned)l));
        else da_log("music: no GENMIDI lump -> silent music");
    }
    mu_len = (unsigned)len;
    return data;                            // handle = the (PU_STATIC) song data
}

static void mu_play(void *h, boolean loop)
{
    if (!h) return;
    if (DM_Play((const unsigned char *)h, mu_len, loop ? 1 : 0)) da_ensure_stream();
}

static snddevice_t mu_devices[] = { SNDDEVICE_SB, SNDDEVICE_ADLIB };

music_module_t DG_music_module =
{
    mu_devices, 2,
    mu_init, mu_shutdown, mu_setvol, mu_pause, mu_resume,
    mu_register, mu_unregister, mu_play, mu_stop, mu_playing,
    NULL,
};

// ------------------------------------------------------------------------------ exit
void DA_Shutdown(void)                      // doom_main calls this on every exit path
{
    da_shutdown();
}
