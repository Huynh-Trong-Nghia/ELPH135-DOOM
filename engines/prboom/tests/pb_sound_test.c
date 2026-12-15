// PC test of platform/pb_sound.c (PrBoom sound effects mixer + lifecycle) against fake engine/launcher functions, with the real doom_music.c.
// gcc -w -std=gnu99 -fsanitize=address,undefined -I../prboom -I../platform -I../../vanilla/src -o /tmp/pst pb_sound_test.c ../platform/pb_sound.c ../prboom/sounds.c ../../vanilla/src/doom_music.c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "doomtype.h"
#include "sounds.h"
#include "doom_chdk_abi.h"
#include "i_sound.h"
extern void PB_AudioPump(void); extern void PB_AudioFrame(void); extern void PB_AudioShutdown(void);
static int fails = 0;
#define CHECK(c, ...) do { if (c) printf("   [ ok ] "); else { printf("   [FAIL] "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

doom_cb_t cbs, *g_cb = &cbs;
int finesine[10240]; int finetangent[4096]; int tantoangle[2049];            /* referenced by tables in sounds.c / the engine headers: not used here */
static unsigned now_ms; static int started, stopped, pumps, unlocks[8], vol_event; static char logbuf[1024];
static int (*producer)(void *, unsigned, void *); static short pcm[1200];
static void f_log(const char *s) { strncat(logbuf, s, sizeof logbuf - strlen(logbuf) - 2); strcat(logbuf, "\n"); }
static unsigned f_ticks(void) { return now_ms; }
static int f_start(int (*p)(void *, unsigned, void *), void *ud) { producer = p; started++; return 0; }
static int f_pump(void) { pumps++; if (producer) { producer(pcm, sizeof pcm, 0); now_ms += 50; } return 1; }          /* one DMA buffer (1200 samples = 50 ms at 24 kHz) */
static void f_stop(void) { stopped++; producer = 0; }
static int f_volev(void) { int v = vol_event; vol_event = 0; return v; }
static void f_blip(void) {}
/* engine stand-ins */
static unsigned char lumpbuf[8 + 16 + 4000 + 16];
const void *W_CacheLumpNum(int l) { return lumpbuf; }
void W_UnlockLumpNum(int l) { unlocks[l]++; }
int W_LumpLength(int l) { return (int)sizeof lumpbuf; }
int W_CheckNumForName(const char *n) { return strcmp(n, "dspistol") == 0 ? 1 : (strcmp(n, "dsshotgn") == 0 ? 2 : -1); }
static int blips; void S_StartSound(void *o, int id) { blips++; }

static int peak(void) { int i, m = 0; for (i = 0; i < 600; i++) { int v = pcm[i] < 0 ? -pcm[i] : pcm[i]; if (v > m) m = v; } return m; }
int main(void) {
    int h, h2, i, p1;
    cbs.magic = DOOM_ABI_MAGIC; cbs.log = f_log; cbs.get_ticks_ms = f_ticks; cbs.audio_present = 1; cbs.audio_rate = 24000; cbs.audio_start = f_start; cbs.audio_pump = f_pump; cbs.audio_stop = f_stop;
    cbs.audio_vol_event = f_volev; cbs.snd_sfx_scale = 256; cbs.snd_music_scale = 256;
    /* a DMX sound: format 3, 11025 Hz, 4032 bytes of data = 16 pad + 4000 samples + 16 pad; square wave +-100 around 128 */
    lumpbuf[0] = 3; lumpbuf[1] = 0; lumpbuf[2] = 11025 & 255; lumpbuf[3] = 11025 >> 8; { unsigned n = 4000 + 32; lumpbuf[4] = n & 255; lumpbuf[5] = (n >> 8) & 255; lumpbuf[6] = lumpbuf[7] = 0; }
    for (i = 0; i < 4032; i++) lumpbuf[8 + i] = (i < 16 || i >= 4016) ? 128 : ((i / 20) & 1 ? 228 : 28);
    printf("T1 init and lump lookup\n");
    CHECK(I_StartSound(sfx_pistol, 0, 120, 128, 128, 64) == -1, "no sound before the engine initialised the mixer");
    I_SetChannels();
    CHECK(strstr(logbuf, "sfx mixer ready (PrBoom)") != NULL && g_cb->snd_blip != NULL, "I_SetChannels initialises the mixer, the launcher menu gets its test-sound hook");
    CHECK(I_GetSfxLumpNum(&S_sfx[sfx_pistol]) == 1, "ds + name -> lump (pistol = 1)");
    CHECK(I_GetSfxLumpNum(&S_sfx[sfx_chgun]) == 1, "a LINKED sound (chaingun -> pistol) uses the target's lump");
    CHECK(I_GetSfxLumpNum(&S_sfx[sfx_sgcock]) == -1, "a missing lump gives -1 (the engine skips it)");
    printf("T2 play, mix, finish, unlock\n");
    S_sfx[sfx_pistol].lumpnum = 1;
    h = I_StartSound(sfx_pistol, 3, 120, 128, 128, 64);
    CHECK(h == 3 && I_SoundIsPlaying(3) && started == 1, "channel 3 plays, the stream was started on demand (handle %d)", h);
    PB_AudioPump();
    p1 = peak(); CHECK(p1 > 20000 && p1 <= 32767, "full volume = loud (peak %d)", p1);
    I_UpdateSoundParams(3, 60, 128, 128); PB_AudioPump(); CHECK(peak() > p1 / 2 - 2500 && peak() < p1 / 2 + 2500, "volume 60 of 120 = half the amplitude (peak %d)", peak());
    cbs.snd_sfx_scale = 128; I_UpdateSoundParams(3, 120, 128, 128); PB_AudioPump(); CHECK(peak() < p1 * 6 / 10 && peak() > p1 * 4 / 10, "the launcher's level 50 %% scales it (peak %d)", peak()); cbs.snd_sfx_scale = 256;
    for (i = 0; i < 60 && I_SoundIsPlaying(3); i++) PB_AudioPump();
    CHECK(!I_SoundIsPlaying(3) && !I_AnySoundStillPlaying(), "the sound finishes on its own (4000 samples at 11025 Hz = 0.36 s)");
    PB_AudioPump();
    CHECK(unlocks[1] == 1, "its lump is unlocked exactly once (%d)", unlocks[1]);
    printf("T3 two channels, one lump\n");
    h = I_StartSound(sfx_pistol, 1, 120, 128, 128, 64); h2 = I_StartSound(sfx_pistol, 2, 120, 128, 128, 64);
    I_StopSound(h); CHECK(unlocks[1] == 1, "stopping one of two users does not unlock the lump yet");
    I_StopSound(h2); CHECK(unlocks[1] == 2, "the last user unlocks it");
    CHECK(I_StartSound(sfx_pistol, 99, 120, 128, 128, 64) == -1 && I_StartSound(sfx_pistol, -1, 120, 128, 128, 64) == -1, "a bad channel number is refused");
    lumpbuf[0] = 7; CHECK(I_StartSound(sfx_pistol, 0, 120, 128, 128, 64) == -1 && unlocks[1] == 3, "a lump that is not a DMX sound is refused and unlocked"); lumpbuf[0] = 3;
    printf("T4 silence powers the stream down, volume key, exit\n");
    stopped = 0; started = 0;
    for (i = 0; i < 3000 && !stopped; i++) PB_AudioPump();
    CHECK(stopped == 1 && now_ms > 4000, "after ~4 s of silence the stream is stopped (amp off)");
    h = I_StartSound(sfx_pistol, 0, 120, 128, 128, 64); CHECK(h == 0 && started == 1, "the next sound restarts the stream");
    vol_event = 1; PB_AudioFrame(); CHECK(blips == 1, "the hardware volume key plays the test sound (once)");
    stopped = 0; PB_AudioShutdown(); CHECK(stopped == 1 && g_cb->snd_blip == NULL && !I_AnySoundStillPlaying(), "shutdown stops the stream, clears the hook, silences the channels");
    PB_AudioShutdown(); CHECK(stopped == 1, "a second shutdown does nothing");
    printf("T5 music glue (no GENMIDI in the test: stays silent, must not crash)\n");
    { static unsigned char mus[64]; memcpy(mus, "MUS\x1a", 4); I_SetMusicVolume(15); I_RegisterSong(mus, sizeof mus); I_PlaySong(1, 1); I_PauseSong(1); I_ResumeSong(1); I_StopSong(1); I_UnRegisterSong(1); CHECK(1, "register / play / pause / resume / stop / unregister without a patch bank"); }
    printf(fails ? "\nPB SOUND HOST TEST FAILED (%d)\n" : "\nALL PB SOUND HOST TESTS PASSED (%d failing)\n", fails);
    return fails ? 1 : 0;
}
