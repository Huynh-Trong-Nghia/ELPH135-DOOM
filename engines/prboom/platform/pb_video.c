// PrBoom video + input for the camera blob: the engine renders 320x200, 8 bits (software renderer) into screens[0]; each finished frame goes to the launcher (cb->draw_frame),
// which converts it to the camera's YUV viewport (full width or the 2x "fast" mode). Palette changes go to cb->set_palette. Keys come from cb->get_key.
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomtype.h"
#include "doomdef.h"
#include "doomstat.h"
#include "d_main.h"
#include "d_event.h"
#include "v_video.h"
#include "r_main.h"
#include "r_draw.h"
#include "st_stuff.h"
#include "i_video.h"
#include "i_system.h"
#include "m_argv.h"
#include "lprintf.h"
#include "w_wad.h"
#include "doom_chdk_abi.h"
extern doom_cb_t *g_cb;
extern int usegamma;
extern void pb_frame_hook(void);                      // pb_main.c: per-frame bookkeeping (counters, crumbs, self-test)

int desired_fullscreen = 0, use_fullscreen = 0, use_doublebuffer = 0, render_vsync = 0;
int mouse_enabled = 0, mouse_acceleration = 0, mouse_doubleclick_as_use = 0, usejoystick = 0, joyleft = 0, joyright = 0, joyup = 0, joydown = 0;

void I_PreInitGraphics(void) {}
void I_CalculateRes(unsigned int width, unsigned int height) {
    SCREENWIDTH = (width + 15) & ~15; SCREENHEIGHT = height;
    SCREENPITCH = SCREENWIDTH * V_GetPixelDepth();                    // 320 -> contiguous rows: draw_frame(fb, 320, 200) is exact
}
void I_SetRes(void) {
    int i;
    I_CalculateRes(SCREENWIDTH, SCREENHEIGHT);
    for (i = 0; i < 3; i++) { screens[i].width = SCREENWIDTH; screens[i].height = SCREENHEIGHT; screens[i].byte_pitch = SCREENPITCH; screens[i].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16); screens[i].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32); }
    screens[4].width = SCREENWIDTH; screens[4].height = (ST_SCALED_HEIGHT + 1); screens[4].byte_pitch = SCREENPITCH; screens[4].short_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE16); screens[4].int_pitch = SCREENPITCH / V_GetModePixelDepth(VID_MODE32);
}
void I_UpdateVideoMode(void) {
    lprintf(LO_INFO, "I_UpdateVideoMode: %dx%d (8 bit)\n", SCREENWIDTH, SCREENHEIGHT);
    V_InitMode(VID_MODE8); V_DestroyUnusedTrueColorPalettes(); V_FreeScreens();
    I_SetRes();
    screens[0].not_on_heap = false; V_AllocScreens();
    R_InitBuffer(SCREENWIDTH, SCREENHEIGHT);
}
void I_InitGraphics(void) { static int first = 1; if (first) { first = 0; I_UpdateVideoMode(); } }
void I_ShutdownGraphics(void) {}

// ---- palette ----
static int newpal = -1;
void I_SetPalette(int pal) { newpal = pal; }
static void upload_palette(int pal) {
    static unsigned char *rgb; static int cachedgamma = -1; static size_t num_pals;
    if (!rgb || cachedgamma != usegamma) {
        int pplump = W_GetNumForName("PLAYPAL"), gtlump = (W_CheckNumForName)("GAMMATBL", ns_prboom);
        const byte *palette = W_CacheLumpNum(pplump);
        const byte *gtable = (const byte *)W_CacheLumpNum(gtlump) + 256 * (cachedgamma = usegamma);
        size_t i;
        num_pals = W_LumpLength(pplump) / (3 * 256);
        if (!rgb) rgb = malloc(num_pals * 768);
        for (i = 0; i < num_pals * 256; i++) { rgb[i * 3] = gtable[palette[0]]; rgb[i * 3 + 1] = gtable[palette[1]]; rgb[i * 3 + 2] = gtable[palette[2]]; palette += 3; }
        W_UnlockLumpNum(pplump); W_UnlockLumpNum(gtlump);
    }
    if ((size_t)pal >= num_pals) pal = 0;
    if (g_cb->set_palette) g_cb->set_palette(rgb + 768 * pal);
}
void I_UpdateNoBlit(void) {}
extern void PB_AudioFrame(void);
void I_FinishUpdate(void) {
    if (newpal >= 0) { upload_palette(newpal); newpal = -1; }
    g_cb->draw_frame((const unsigned char *)screens[0].data, SCREENWIDTH, SCREENHEIGHT);
    PB_AudioFrame();                                              // top the DMA buffers up right after the (slow) frame, volume-key test sound
    pb_frame_hook();
}
int I_ScreenShot(const char *fname) { return 0; }
void I_StartFrame(void) {}

// ---- keys: the launcher sends doomgeneric key codes; PrBoom's default bindings differ for strafe / use / fire ----
static int map_key(int k) {
    switch (k) { case 0xa0: return ','; case 0xa1: return '.'; case 0xa2: return ' '; case 0xa3: return KEYD_RCTRL; default: return k; }
}
extern int messageToPrint;                                    // m_menu.c: a message is on screen
extern boolean messageNeedsInput;                             // ... and it waits for Y / N (Quit Game, End Game, overwrite save ...)
void I_StartTic(void) {
    int pressed; unsigned char key;
    static int use_is_yes = 0;                                // the SET / USE press that answered "yes": its release must look the same
    while (g_cb->get_key(&pressed, &key)) {
        event_t ev; ev.type = pressed ? ev_keydown : ev_keyup; ev.data1 = map_key(key); ev.data2 = ev.data3 = 0;
        // PrBoom's Y/N messages take only 'y', 'n', space and Esc, and only 'y' means yes: SET (the "use" key, space here) therefore CANCELLED Quit Game, as did the on-screen
        // keyboard's Space. While such a message is up, the USE key means Y: SET answers yes, MENU / Esc and 'n' still answer no.
        if (key == 0xa2) {
            if (pressed && messageToPrint && messageNeedsInput) { ev.data1 = 'y'; use_is_yes = 1; }
            else if (!pressed && use_is_yes) { ev.data1 = 'y'; use_is_yes = 0; }
        }
        D_PostEvent(&ev);
    }
    if (g_cb->should_quit && g_cb->should_quit()) I_SafeExit(0);               // the launcher asked to leave (PRINT key / ALT)
}
void I_InitInputs(void) {}
