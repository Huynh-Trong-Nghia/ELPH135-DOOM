// PrBoom sound for the camera blob: sound effects (8-bit DMX lumps -> small software mixer) and MUS music (doom_music.c, FM synth shared with the vanilla blob).
// Same design as ../vanilla/src/doom_audio.c: this file knows nothing about the camera; it only produces signed 16-bit mono PCM on request (pb_fill) and hands that
// producer to the launcher (doom_chdk_abi.h audio block), which owns the Canon audio driver, the DMA buffers and the hardware volume.
// Everything runs in the DOOM task: the launcher calls pb_fill() from inside audio_pump(), which only PB_AudioPump() calls - so no locking is needed.
// Hooks: PB_AudioPump() from I_uSleep (and I_UpdateMusic), PB_AudioFrame() once per frame (I_FinishUpdate), PB_AudioShutdown() on every exit path (pb_main.c).
#include <string.h>
#include <stdio.h>
#include "config.h"
#include "doomtype.h"
#include "doomstat.h"
#include "sounds.h"
#include "s_sound.h"
#include "i_sound.h"
#include "w_wad.h"
#include "z_zone.h"
#include "lprintf.h"
#include "doom_chdk_abi.h"
#include "doom_music.h"

extern doom_cb_t *g_cb;

#define DA_NUM_CHANNELS   32                /* >= the largest snd_channels the config allows */
#define DA_ACC_FRAMES     512
#define DA_IDLE_STOP_MS   4000
#define DA_GAIN_UNITY     120               /* DOOM channel volume that maps to 100 % (menu max = 15 * 8) */
#define DA_RETRY_MS       1000
#define DA_MAX_FAILS      3

int snd_card = 0, mus_card = 0, snd_samplerate = 22050;      /* config variables ("sound_card", "music_card", "samplerate") */

typedef struct {
    const unsigned char *data;              /* 8-bit unsigned PCM, the 16 pad bytes at the start already skipped */
    unsigned int len, pos, step;            /* samples, 16.16 read position, src_rate / out_rate in 16.16 */
    int gain;                               /* 0..256 */
    int lump;                               /* lump locked in the cache, -1 = none */
    volatile int active;
} da_chan_t;

static da_chan_t    da_ch[DA_NUM_CHANNELS];
static int          da_inited, da_ready, da_chan_set, da_stream_on, da_dead, da_fails;
static unsigned int da_rate, da_idle_frames, da_idle_limit, da_next_try;
static const unsigned char *mu_data; static unsigned mu_len; static int mu_genmidi_tried;

static void da_log(const char *s) { if (g_cb && g_cb->log) g_cb->log(s); }

/* ---- mixer: add one channel into acc[0..n), linear interpolation between 8-bit samples ---- */
static void da_mix_channel(da_chan_t *c, int *acc, unsigned int n, int scale)
{
    const unsigned char *d = c->data;
    unsigned int pos = c->pos, step = c->step, len = c->len, i;
    int gain = (c->gain * scale) >> 8;                  /* scale = the launcher menu's user level (256 = 100 %) */
    for (i = 0; i < n; i++) {
        unsigned int idx = pos >> 16;
        int a, b, f, s;
        if (idx >= len) break;
        a = (int)d[idx] - 128;
        b = (idx + 1 < len) ? (int)d[idx + 1] - 128 : a;
        f = (int)((pos >> 8) & 0xFF);
        s = a + (((b - a) * f) >> 8);
        acc[i] += s * gain;
        pos += step;
    }
    c->pos = pos;
    if ((pos >> 16) >= len) c->active = 0;              /* finished: the lump is released later in da_collect() */
}

/* producer called by the launcher: write EXACTLY 'bytes' bytes of s16 mono PCM */
static int pb_fill(void *dst, unsigned int bytes, void *ud)
{
    volatile short *out = (volatile short *)dst;        /* DMA memory is uncached: plain stores */
    unsigned int frames = bytes >> 1, done = 0, i;
    int acc[DA_ACC_FRAMES];
    int any = 0, c;
    int sfx_scale = g_cb->snd_sfx_scale, mus_scale = g_cb->snd_music_scale;
    (void)ud;
    DM_SetUserGain(mus_scale);                          /* level 0 makes DM_Active() false -> the stream may idle-stop */
    while (done < frames) {
        unsigned int n = frames - done;
        if (n > DA_ACC_FRAMES) n = DA_ACC_FRAMES;
        for (i = 0; i < n; i++) acc[i] = 0;
        for (c = 0; c < DA_NUM_CHANNELS; c++)
            if (da_ch[c].active) { any = 1; da_mix_channel(&da_ch[c], acc, n, sfx_scale); }
        if (DM_Active()) { DM_SetUserGain(mus_scale); any = 1; DM_Render(acc, n); }
        for (i = 0; i < n; i++) {
            int v = acc[i];
            if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
            out[done + i] = (short)v;
        }
        done += n;
    }
    if (any) da_idle_frames = 0; else da_idle_frames += frames;
    return (int)bytes;
}

/* ---- channels ---- */
static void da_release(int c)                           /* stop + unlock the lump (only when no other channel still plays the same one) */
{
    int lump = da_ch[c].lump, k, shared = 0;
    da_ch[c].active = 0; da_ch[c].lump = -1; da_ch[c].data = 0;
    if (lump < 0) return;
    for (k = 0; k < DA_NUM_CHANNELS; k++) if (k != c && da_ch[k].lump == lump) shared = 1;
    if (!shared) W_UnlockLumpNum(lump);
}
static void da_release_all(void) { int c; for (c = 0; c < DA_NUM_CHANNELS; c++) da_release(c); }
static void da_collect(void) { int c; for (c = 0; c < DA_NUM_CHANNELS; c++) if (!da_ch[c].active && da_ch[c].lump >= 0) da_release(c); }

/* ---- stream control ---- */
static void da_ensure_stream(void)
{
    unsigned int now; int r;
    if (da_stream_on || da_dead || !g_cb->audio_present || !g_cb->audio_start) return;
    now = g_cb->get_ticks_ms();
    if ((int)(now - da_next_try) < 0) return;
    da_idle_frames = 0;
    r = g_cb->audio_start(pb_fill, 0);
    if (r == 0) { da_stream_on = 1; da_fails = 0; }
    else if (r < 0) {
        da_next_try = now + DA_RETRY_MS;
        if (++da_fails >= DA_MAX_FAILS) { da_dead = 1; da_log("audio: disabled (start failed)"); }
    }                                                   /* r > 0: muted by the launcher (level 0), costs nothing */
}

void PB_AudioPump(void)                                 /* call OFTEN: refills the DMA buffers, reads the volume key, stops the stream after a long silence */
{
    int running;
    if (!da_inited || !g_cb->audio_present || !g_cb->audio_pump) return;
    DM_SetLight(g_cb->perf_music_light);
    DM_SetUserGain(g_cb->snd_music_scale);
    running = g_cb->audio_pump();
    if (!da_stream_on) { if (DM_Active()) da_ensure_stream(); return; }
    if (!running) { da_stream_on = 0; da_release_all(); }                       /* stalled / stopped / muted: the engine must see the channels as finished */
    else if (DA_IDLE_STOP_MS && da_idle_frames >= da_idle_limit) { g_cb->audio_stop(); da_stream_on = 0; }   /* only silence for a while: power the amp down */
    da_collect();
}

static void da_blip(void) { if (da_ready) S_StartSound(NULL, sfx_pistol); }    /* the launcher's menu asks for a test sound while the game is frozen */

void PB_AudioFrame(void)                                /* once per displayed frame */
{
    if (!da_inited) return;
    if (!da_ready && da_chan_set) da_ready = 1;         /* frames only run after S_Init: S_StartSound() is safe from now on */
    if (da_ready && g_cb->audio_vol_event && g_cb->audio_vol_event()) S_StartSound(NULL, sfx_pistol);   /* hardware volume key: test sound */
    PB_AudioPump();
}

void PB_AudioShutdown(void)                             /* pb_main.c calls this on every exit path; idempotent */
{
    if (!da_inited) return;
    g_cb->snd_blip = 0;
    DM_Stop();
    da_release_all();
    if (da_stream_on && g_cb->audio_stop) g_cb->audio_stop();
    da_stream_on = 0; da_inited = 0; da_ready = 0;
}

static void pb_snd_init(void)                           /* lazy and idempotent: the engine's S_Init reaches us through I_SetChannels(), music through I_SetMusicVolume() */
{
    int c;
    if (da_inited || da_dead) return;
    if (!g_cb->audio_present || !g_cb->audio_start || !g_cb->audio_pump || !g_cb->audio_stop || g_cb->audio_rate < 8000 || g_cb->audio_rate > 48000) {
        da_log("audio: launcher offers none -> silent"); da_dead = 1; return;
    }
    for (c = 0; c < DA_NUM_CHANNELS; c++) { da_ch[c].active = 0; da_ch[c].lump = -1; da_ch[c].data = 0; }
    da_rate = g_cb->audio_rate;
    da_idle_limit = (da_rate / 1000u) * DA_IDLE_STOP_MS;
    DM_Init(da_rate);
    da_inited = 1;
    g_cb->snd_blip = da_blip;
    da_log("audio: sfx mixer ready (PrBoom)");
}

/* ---- PrBoom's i_sound.h interface: sound effects ---- */
void I_InitSound(void) { pb_snd_init(); }
void I_ShutdownSound(void) { PB_AudioShutdown(); }
void I_SetChannels(void) { pb_snd_init(); da_chan_set = 1; }

int I_GetSfxLumpNum(sfxinfo_t *sfx)
{
    char name[9];
    if (sfx->link) sfx = sfx->link;                     /* linked sounds share the lump of their target */
    snprintf(name, sizeof name, "ds%s", sfx->name);
    return W_CheckNumForName(name);                     /* -1 = missing sound: the engine skips it (killough 2/28/98) */
}

static int da_gain_from_vol(int vol) { int g = (vol * 256) / DA_GAIN_UNITY; if (g > 256) g = 256; if (g < 0) g = 0; return g; }

int I_StartSound(int id, int channel, int vol, int sep, int pitch, int priority)
{
    unsigned int lumplen, length, srate;
    const unsigned char *lump;
    int lumpnum;
    (void)sep; (void)pitch; (void)priority;             /* one mono speaker: no panning; pitch variation is not applied */
    if (!da_inited || da_dead || channel < 0 || channel >= DA_NUM_CHANNELS || id < 0 || id > NUMSFX) return -1;
    da_release(channel);
    lumpnum = S_sfx[id].lumpnum;
    if (lumpnum < 0) return -1;
    lump = (const unsigned char *)W_CacheLumpNum(lumpnum);
    lumplen = (unsigned int)W_LumpLength(lumpnum);
    /* DMX header: u16 format (3), u16 rate, u32 length; 16 pad bytes at both ends of the samples */
    if (lumplen < 8 || lump[0] != 0x03 || lump[1] != 0x00) { W_UnlockLumpNum(lumpnum); return -1; }
    srate  = (unsigned int)((lump[3] << 8) | lump[2]);
    length = ((unsigned int)lump[7] << 24) | ((unsigned int)lump[6] << 16) | ((unsigned int)lump[5] << 8) | (unsigned int)lump[4];
    if (length > lumplen - 8 || length <= 48 || srate == 0) { W_UnlockLumpNum(lumpnum); return -1; }
    da_ch[channel].data = lump + 8 + 16;
    da_ch[channel].len  = length - 32;
    da_ch[channel].pos  = 0;
    da_ch[channel].step = (srate << 16) / da_rate;
    da_ch[channel].lump = lumpnum;
    da_ch[channel].active = 0;
    da_ch[channel].gain = da_gain_from_vol(vol);
    da_ch[channel].active = 1;
    da_ensure_stream();                                 /* may block a little the first time (codec power-up) */
    if (!da_stream_on) { da_release(channel); return -1; }
    return channel;                                     /* the handle is the channel number */
}

void I_StopSound(int handle) { if (handle >= 0 && handle < DA_NUM_CHANNELS) da_release(handle); }
boolean I_SoundIsPlaying(int handle) { return (handle >= 0 && handle < DA_NUM_CHANNELS && da_ch[handle].active) ? true : false; }
boolean I_AnySoundStillPlaying(void) { int c; for (c = 0; c < DA_NUM_CHANNELS; c++) if (da_ch[c].active) return true; return false; }
void I_UpdateSoundParams(int handle, int vol, int sep, int pitch) { (void)sep; (void)pitch; if (handle >= 0 && handle < DA_NUM_CHANNELS) da_ch[handle].gain = da_gain_from_vol(vol); }

/* ---- music (MUS lumps; a MIDI lump or a missing GENMIDI just stays silent) ---- */
void I_InitMusic(void) { pb_snd_init(); }
void I_ShutdownMusic(void) { DM_Stop(); }
void I_UpdateMusic(void) { PB_AudioPump(); }
void I_SetMusicVolume(int v) { pb_snd_init(); if (da_inited) DM_SetVolume(v * 8); }     /* PrBoom: 0..15; DM_SetVolume: 0..127, the menu max is 120 */
void I_PauseSong(int h) { (void)h; if (da_inited) DM_Pause(1); }
void I_ResumeSong(int h) { (void)h; if (da_inited) { DM_Pause(0); if (DM_Active()) da_ensure_stream(); } }
int I_RegisterSong(const void *data, size_t len)
{
    pb_snd_init();
    if (!da_inited || !data || len < 16) return 0;
    if (!mu_genmidi_tried) {                            /* the OPL patch bank DOOM itself uses; loaded once, kept */
        int l = W_CheckNumForName("GENMIDI");
        mu_genmidi_tried = 1;
        if (l >= 0) DM_SetGenmidi((const unsigned char *)W_CacheLumpNum(l), (unsigned)W_LumpLength(l));
        else da_log("music: no GENMIDI lump -> silent music");
    }
    mu_data = (const unsigned char *)data; mu_len = (unsigned)len;
    return 1;
}
int I_RegisterMusic(const char *filename, musicinfo_t *music) { (void)filename; (void)music; return 0; }
void I_PlaySong(int h, int looping) { (void)h; if (da_inited && mu_data && DM_Play(mu_data, mu_len, looping ? 1 : 0)) da_ensure_stream(); }
void I_StopSong(int h) { (void)h; if (da_inited) DM_Stop(); }
void I_UnRegisterSong(int h) { (void)h; mu_data = 0; }

void I_InitJoystick(void) {}
void I_PollJoystick(void) {}
