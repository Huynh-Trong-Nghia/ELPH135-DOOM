// PC measurement platform for PrBoom: 8-bit software video into memory, no sound, no input. Counts frames and exits after PB_FRAMES.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "doomdef.h"
#include "doomstat.h"
#include "d_main.h"
#include "m_argv.h"
#include "v_video.h"
#include "r_main.h"
#include "r_draw.h"
#include "i_video.h"
#include "i_sound.h"
#include "i_joy.h"
#include "i_system.h"
#include "lprintf.h"
#include "m_misc.h"
#include "st_stuff.h"
int desired_fullscreen = 0, use_fullscreen = 0, use_doublebuffer = 0, render_vsync = 0;
int mouse_enabled = 0, mouse_acceleration = 0, mouse_doubleclick_as_use = 0, usejoystick = 0, joyleft = 0, joyright = 0, joyup = 0, joydown = 0;
int snd_card = 0, mus_card = 0, snd_samplerate = 11025;
unsigned long pb_frames_count; static int g_max;
#define g_frames pb_frames_count
void I_PreInitGraphics(void) {}
void I_CalculateRes(unsigned int width, unsigned int height) {
    SCREENWIDTH = (width + 15) & ~15; SCREENHEIGHT = height;
    SCREENPITCH = (!(SCREENWIDTH % 1024)) ? SCREENWIDTH * V_GetPixelDepth() + 32 : SCREENWIDTH * V_GetPixelDepth();
}
void I_SetRes(void) {
    int i; I_CalculateRes(SCREENWIDTH, SCREENHEIGHT);
    for (i = 0; i < 3; i++) { screens[i].width = SCREENWIDTH; screens[i].height = SCREENHEIGHT; screens[i].byte_pitch = SCREENPITCH; screens[i].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16); screens[i].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32); }
    screens[4].width = SCREENWIDTH; screens[4].height = (ST_SCALED_HEIGHT + 1); screens[4].byte_pitch = SCREENPITCH; screens[4].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16); screens[4].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32);
}
void I_UpdateVideoMode(void) {
    lprintf(LO_INFO, "I_UpdateVideoMode: %dx%d\n", SCREENWIDTH, SCREENHEIGHT);
    V_InitMode(VID_MODE8); V_DestroyUnusedTrueColorPalettes(); V_FreeScreens(); I_SetRes();
    screens[0].not_on_heap = false; V_AllocScreens(); R_InitBuffer(SCREENWIDTH, SCREENHEIGHT);
}
void I_InitGraphics(void) { static int first = 1; if (first) { first = 0; I_UpdateVideoMode(); if (getenv("PB_FRAMES")) g_max = atoi(getenv("PB_FRAMES")); } }
void I_ShutdownGraphics(void) {}
void I_SetPalette(int pal) {}
void I_UpdateNoBlit(void) {}
void I_FinishUpdate(void) { if (++g_frames >= (unsigned long)(g_max ? g_max : 500)) { extern void pb_report(void); pb_report(); exit(0); } }
int I_ScreenShot(const char *fname) { return 0; }
void I_StartTic(void) {}
void I_StartFrame(void) {}
void I_InitInputs(void) {}
void I_InitJoystick(void) {}
void I_PollJoystick(void) {}
// sound: nothing
void I_InitSound(void) {} void I_ShutdownSound(void) {} void I_SetChannels(void) {}
int I_GetSfxLumpNum(sfxinfo_t *s) { return -1; }
int I_StartSound(int id, int channel, int vol, int sep, int pitch, int priority) { return -1; }
void I_StopSound(int h) {} boolean I_SoundIsPlaying(int h) { return false; } boolean I_AnySoundStillPlaying(void) { return false; }
void I_UpdateSoundParams(int h, int v, int s, int p) {}
void I_InitMusic(void) {} void I_ShutdownMusic(void) {} void I_UpdateMusic(void) {} void I_SetMusicVolume(int v) {}
void I_PauseSong(int h) {} void I_ResumeSong(int h) {} int I_RegisterSong(const void *d, size_t l) { return 0; }
int I_RegisterMusic(const char *f, musicinfo_t *m) { return 0; }
void I_PlaySong(int h, int l) {} void I_StopSong(int h) {} void I_UnRegisterSong(int h) {}
