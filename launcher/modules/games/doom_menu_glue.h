// doom_menu_glue.h - in-game settings menu + key remapping for the DOOM launcher (ELPH135 / IXUS145).
//
// Pure logic, no CHDK includes, so it is also compiled on a PC with a fake keyboard and a fake screen
// (launcher/tests/menu_test.c). The including file (gui_doom.c) provides, BEFORE the include:
//   DMN_NOW()               monotonic ms (real time, never paused)
//   DMN_KEYS()              unsigned mask of the physical keys held now; bit i = key dmn_phys_name[i] (enum DMN_K_*)
//   DMN_SLEEP(ms)           DMN_PUMP()  keep audio alive while the menu is open
//   DMN_UI_BEGIN(title)  DMN_UI_ROW(slot, text, selected)  DMN_UI_END(footer)     draw one menu frame
//   DMN_CFG_LOAD(name, buf, max) -> bytes read or -1      DMN_CFG_SAVE(name, buf, len)
//   DMN_VOL_GET()  DMN_VOL_SET(v)   hardware volume 0..5 (the audio glue)
//   DMN_SET_SFX(s256)  DMN_SET_MUSIC(s256)   user sound levels (0..256) -> doom_cb_t.snd_*_scale
//   DMN_SET_AUTOSAVE(min)   TIMED autosave interval in minutes, 0 = off -> doom_cb_t.autosave_min (hidden slot: vanilla 7, Boom 9)
//   DMN_SET_DETAIL(low) DMN_SET_DISPLAY(fast) DMN_SET_MUSICQ(light) DMN_SET_FPS(show)   PERFORMANCE settings (screen "Performance settings"; A/DOOMPERF.CFG keeps them)
//   DMN_SET_LEVELSAVE(on)   save at the START OF EACH LEVEL, 0/1 -> doom_cb_t.levelsave (hidden slot: vanilla 6, Boom 8). Both are done by the blob; A/DOOMAUTO.CFG keeps the choices
//   DMN_BLIP()              play a test sound now           DMN_EXIT()   leave the game
//   DMN_EXIT_TO(kind)       leave the game: kind 1 = back to the DOOM menu (the front-end where WAD/PWAD/DEH are chosen), 2 = CHDK's Games menu
//   DMN_MENU_ENTER()  DMN_MENU_LEAVE()     freeze/unfreeze game time, lock the volume key
//   DMN_ALT_PHYS()          index of the physical key CHDK uses as ALT button, or -1
//   DMN_ALT_DOWN()          1 while that key is physically down (pressing it must leave DOOM at once: CHDK swallows it and toggles ALT mode)
//
// What it does
//   * dmn_getkey() is the DOOM key callback: it turns physical keys into DOOM key events through a REMAPPABLE table
//     (action -> physical key), including "tap" actions (next/prev weapon) and launcher actions (open menu, volume).
//   * The key mapped to "Open this menu" (default PLAYBACK) opens a modal menu: Resume / Cheats / On-screen keyboard / Settings (Remap keys, Sound, Performance, autosaves, CPU trap, MPU guard, RAM, CPU yield) /
//     Load autosave (hidden slots: vanilla 6 / 7, Boom 8 / 9) / Exit to DOOM menu / Exit to Games menu (all ask for confirmation; the WAD, PWAD and DEH are chosen in the front-end menu BEFORE the game starts). The game is frozen while it is open (we simply do not return from the callback; game time is paused).
//   * Remap Keys: SET assigns a key, RIGHT clears it, LEFT cycles the HOLD TIME (instant, 0.5 .. 5 s): the action fires only
//     after the key has been held that long. One key can carry a short and a long action (the short one then fires on release).
//     SHUTTER-HALF is filtered so that pressing SHUTTER-FULL never triggers (or captures) HALF first (dmn_keys_f).
//   * Cheats are typed into DOOM as key events (the engine's own cheat parser handles them) - nothing is patched.
//   * Mapping -> A/DOOMKEYS.CFG (TOKEN=KEY or TOKEN=KEY@holdms), sound levels -> A/DOOMSND.CFG (the hardware volume keeps A/DOOMVOL.CFG).
#ifndef DOOM_MENU_GLUE_H
#define DOOM_MENU_GLUE_H

// ---- DOOM key codes (doomkeys.h values, as used by the blob) ----
#define DK_RIGHT 0xae
#define DK_LEFT  0xac
#define DK_UP    0xad
#define DK_DOWN  0xaf
#define DK_STRL  0xa0
#define DK_STRR  0xa1
#define DK_USE   0xa2
#define DK_FIRE  0xa3
#define DK_ESC   27
#define DK_ENTER 13
#define DK_RUN   (0x80 + 0x36)

// ---- physical keys (order = bit order of DMN_KEYS()) ----
enum { DMN_K_UP, DMN_K_DOWN, DMN_K_LEFT, DMN_K_RIGHT, DMN_K_SET, DMN_K_MENU, DMN_K_HALF, DMN_K_FULL,
       DMN_K_ZIN, DMN_K_ZOUT, DMN_K_PLAY, DMN_K_HELP, DMN_K_VIDEO, DMN_NPHYS };
static const char *const dmn_phys_name[DMN_NPHYS] = { "UP", "DOWN", "LEFT", "RIGHT", "SET", "MENU", "SHUTTER-HALF",
                                                      "SHUTTER-FULL", "ZOOM-IN", "ZOOM-OUT", "PLAYBACK", "HELP", "VIDEO" };

// ---- actions ----
enum { DMN_HOLD = 0, DMN_TAP, DMN_LAUNCH };
enum { A_FWD, A_BACK, A_TURNL, A_TURNR, A_STRAFEL, A_STRAFER, A_FIRE, A_USE, A_RUN, A_ESC, A_WNEXT, A_WPREV,
       A_MENU, A_VOL, A_MAP, A_OSK, DMN_NACT };
typedef struct { const char *label, *tok; unsigned char kind, k1, k2; signed char def; } dmn_act_t;
static const dmn_act_t dmn_act[DMN_NACT] = {
    { "Move forward",    "FWD",     DMN_HOLD,   DK_UP,    0,        DMN_K_UP    },
    { "Move backward",   "BACK",    DMN_HOLD,   DK_DOWN,  0,        DMN_K_DOWN  },
    { "Turn left",       "TURNL",   DMN_HOLD,   DK_LEFT,  0,        DMN_K_ZOUT  },
    { "Turn right",      "TURNR",   DMN_HOLD,   DK_RIGHT, 0,        DMN_K_ZIN   },
    { "Strafe left",     "STRAFEL", DMN_HOLD,   DK_STRL,  0,        DMN_K_LEFT  },
    { "Strafe right",    "STRAFER", DMN_HOLD,   DK_STRR,  0,        DMN_K_RIGHT },
    { "Fire",            "FIRE",    DMN_HOLD,   DK_FIRE,  0,        DMN_K_FULL  },
    { "Use / open / OK", "USE",     DMN_HOLD,   DK_USE,   DK_ENTER, DMN_K_SET   },
    { "Run",             "RUN",     DMN_HOLD,   DK_RUN,   0,        DMN_K_HALF  },
    { "DOOM menu (Esc)", "ESC",     DMN_HOLD,   DK_ESC,   0,        DMN_K_MENU  },
    { "Next weapon",     "WNEXT",   DMN_TAP,    ']',      0,        -1          },
    { "Previous weapon", "WPREV",   DMN_TAP,    '[',      0,        -1          },
    { "Open this menu",  "MENU",    DMN_LAUNCH, 0,        0,        DMN_K_PLAY  },
    { "Volume 5..0",     "VOL",     DMN_LAUNCH, 0,        0,        DMN_K_VIDEO },
    { "Automap (Tab)",   "MAP",     DMN_TAP,    9,        0,        -1          },   // DOOM's map key (KEY_TAB); no default: assign one (e.g. SET held 1 s)
    { "On-screen keyboard", "OSK",  DMN_LAUNCH, 0,        0,        -1          },   // default SET held 1 s (set in dmn_defaults); any key / hold time can be assigned
};

// ---- hold time: an action can require its key to be HELD before it fires (LEFT on the Remap row cycles through these) ----
// 0 = instant. A key may carry several actions if their hold times differ (e.g. SET: Use on a short press, Map after 1 s).
#define DMN_NHOLD 10
static const unsigned short dmn_hold_ms[DMN_NHOLD] = { 0, 500, 750, 1000, 1250, 1500, 1750, 2000, 3000, 5000 };
static const char *const dmn_hold_txt[DMN_NHOLD] = { "instant", "0.5s", "0.75s", "1s", "1.25s", "1.5s", "1.75s", "2s", "3s", "5s" };
#define DMN_HALF_WAIT_MS 150u   // game: SHUTTER-HALF counts only after this long without SHUTTER-FULL (when something is on FULL)
#define DMN_HALF_CAP_MS  450u   // key capture: same, longer, so that pressing FULL is never captured as HALF

// ---- cheats (typed into DOOM as keys; the engine's own parser does the rest) ----
typedef struct { const char *label, *code; } dmn_cheat_t;
static const dmn_cheat_t dmn_cheat[] = {
    { "God mode",                 "iddqd"      },
    { "All weapons, ammo, keys",  "idkfa"      },
    { "Weapons + ammo (no keys)", "idfa"       },
    { "No clip (walk thru walls)","idspispopd" },
    { "Automap: show all (IDDT)", "iddt"       },
    { "Chainsaw",                 "idchoppers" },
    { "Berserk",                  "idbeholds"  },
    { "Invulnerability",          "idbeholdv"  },
    { "Invisibility",             "idbeholdi"  },
    { "Radiation suit",           "idbeholdr"  },
    { "Light amplification",      "idbeholdl"  },
    { "Computer map powerup",     "idbeholda"  },
};
#define DMN_NCHEAT ((int)(sizeof(dmn_cheat) / sizeof(dmn_cheat[0])))

#define DMN_RAM_MIN_MB   8u            // A/DOOMRAM.CFG range (same as RAMCFG_* in doom_runguard.h; the launcher parses the file, this is only the menu's range)
#define DMN_RAM_SAFE_MB  23u           // up to here DOOM stays inside Canon's CRAW buffer (see docs/reference/RAMMAP.md); above = experimental
#define DMN_RAM_MAX_MB   40u
#define DMN_YIELD_ON_MS  1u            // what "ON" means: the launcher sleeps 1 ms at most every 1 ms of real time = after every frame (see game_yield() in gui_doom.c)
enum { S_TOP, S_REMAP, S_CAPTURE, S_CHEATS, S_WARP, S_SOUND, S_CONFIRM, S_PERF, S_SETTINGS, S_YIELD, S_AUTOLOAD };
#define DMN_NAUTO 5
static const unsigned char dmn_auto_min[DMN_NAUTO] = { 0, 2, 5, 10, 15 };      // autosave choices in minutes (0 = off)
#define DMN_VIS        11            // menu rows visible at once
#define DMN_TXTW       42            // max characters per row
#define DMN_REPEAT_MS0 400u          // auto-repeat: first delay
#define DMN_REPEAT_MS  110u          // auto-repeat: interval
#define DMN_MSG_MS     2500u
#define DMN_CAP_MS     6000u         // key capture gives up after this

typedef struct {
    signed char   act_key[DMN_NACT];   // physical key index per action, -1 = unassigned
    unsigned char act_prev[DMN_NACT];
    unsigned char act_hold[DMN_NACT];  // index into dmn_hold_ms[]
    unsigned char act_pend[DMN_NACT];  // short action waiting for its key release (key also carries a long-hold action)
    unsigned kt0[DMN_NPHYS];           // when each physical key went down (0 = up)
    unsigned kfired, kblock;           // bit per key: a long action fired during this press / key must be released first
    unsigned half_t0; unsigned char half_rep, half_block;   // SHUTTER-HALF filter (see dmn_keys_f)
    unsigned char tap_rel[DMN_NACT];   // tap actions whose release goes out next frame
    unsigned char evq_p[64], evq_k[64];
    int  qh, qn, frame_open;
    char cheat[16]; int cheat_len, cheat_i; unsigned char cheat_rel;   // typing a cheat: pending chars, digit awaiting release
    // menu
    int  open, screen, sel, scroll, back_to;
    unsigned m_prev; int rep_key; unsigned rep_next;
    int  cap_act, cap_armed; unsigned cap_t0;
    int  ep, map;                       // level warp selection
    int  sfx_lvl, mus_lvl;              // 0..10
    int  dirty_keys, dirty_snd;
    char msg[DMN_TXTW + 8]; unsigned msg_t;
    unsigned char osk_req;             // the menu row "On-screen keyboard" was chosen: open it as soon as the menu is closed
    unsigned char exit_kind;           // the confirmation screen is for: 0 = exit to the DOOM menu, 1 = exit to the Games menu, 2 = load the level-start save, 3 = load the timed autosave
    unsigned char auto_idx;            // index into dmn_auto_min[]
    unsigned char level_on;            // save at the start of each level
    unsigned char p_detail, p_disp, p_music, p_fps;   // performance: low detail / fast 2x display / light music / FPS counter
    unsigned char sys_trap_off, sys_guard;            // safety switches (Settings): CPU fault trap off / MPU guard mode 0 off, 1 TOP of the arena, 2 LOW; A/DOOMSYS.CFG keeps them
    unsigned char ram_mb, ram_run_mb;  // RAM for DOOM in MB (A/DOOMRAM.CFG): the value chosen in Settings / the value the running game was started with
    unsigned short yield_ms, yield_keep;   // CPU yield for chdkptp (A/DOOMYIELD.CFG): 0 = OFF, else the minimum ms between two 1 ms sleeps / the value used when it is turned ON
    char alt_note[DMN_TXTW + 8];       // shown once when the menu first opens: the ALT button forced a change of the key table
} dmn_t;
static dmn_t dmn;

// ---------------------------------------------------------------- small helpers (no libc needed)
static int dmn_streq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int dmn_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void dmn_cat(char *d, int max, const char *s) {                 // bounded append
    int n = dmn_len(d);
    while (*s && n < max - 1) d[n++] = *s++;
    d[n] = 0;
}
static void dmn_pad(char *d, int max, const char *s, int width) {      // d = s padded with spaces to 'width'
    int n = 0;
    while (s[n] && n < max - 1) { d[n] = s[n]; n++; }
    while (n < width && n < max - 1) d[n++] = ' ';
    d[n] = 0;
}
static void dmn_say(const char *m, unsigned now) { int i = 0; while (m[i] && i < DMN_TXTW) { dmn.msg[i] = m[i]; i++; } dmn.msg[i] = 0; dmn.msg_t = now; }
static const char *dmn_keyname(int k) { return (k >= 0 && k < DMN_NPHYS) ? dmn_phys_name[k] : "---"; }

// ---------------------------------------------------------------- configuration files
static void dmn_defaults(void) {
    int a;
    for (a = 0; a < DMN_NACT; a++) { dmn.act_key[a] = dmn_act[a].def; dmn.act_hold[a] = 0; }
    dmn.act_key[A_OSK] = DMN_K_SET; dmn.act_hold[A_OSK] = 3;           // on-screen keyboard: hold SET for 1 s (index 3 of dmn_hold_ms)
}
// CHDK's ALT button (Playback or Help on this camera, the user's choice in CHDK's Misc menu) is swallowed by CHDK and toggles
// ALT mode, so the launcher leaves DOOM the moment it is pressed. No DOOM action can therefore live on that key: clear it from every
// action, and if it was the key of "Open this menu" (PLAYBACK by default - which IS the ALT button by default) move the menu to the other key.
static void dmn_alt_fix(void) {
    int alt = DMN_ALT_PHYS(), a, c, moved = 0, lost = -1; char n[DMN_TXTW + 8];
    if (alt < 0) return;
    for (a = 0; a < DMN_NACT; a++)
        if (a != A_MENU && dmn.act_key[a] == alt) { dmn.act_key[a] = -1; dmn.act_hold[a] = 0; if (lost < 0) lost = a; }
    if (dmn.act_key[A_MENU] == alt) {
        c = (alt == DMN_K_PLAY) ? DMN_K_HELP : DMN_K_PLAY;            // the only two keys CHDK offers as ALT on this camera
        for (a = 0; a < DMN_NACT; a++)
            if (a != A_MENU && dmn.act_key[a] == c) { dmn.act_key[a] = -1; dmn.act_hold[a] = 0; if (lost < 0) lost = a; }
        dmn.act_key[A_MENU] = (signed char)c; moved = 1;
    }
    if (!moved && lost < 0) return;
    n[0] = 0; dmn_cat(n, sizeof n, "ALT="); dmn_cat(n, sizeof n, dmn_phys_name[alt]);
    if (moved) { dmn_cat(n, sizeof n, ": menu on "); dmn_cat(n, sizeof n, dmn_phys_name[dmn.act_key[A_MENU]]); if (lost >= 0) dmn_cat(n, sizeof n, ", map unassigned"); }
    else { dmn_cat(n, sizeof n, ": "); dmn_cat(n, sizeof n, dmn_act[lost].label); dmn_cat(n, sizeof n, " unassigned"); }
    { int i = 0; while (n[i] && i < DMN_TXTW) { dmn.alt_note[i] = n[i]; i++; } dmn.alt_note[i] = 0; }
}
static int dmn_find_phys(const char *s) { int i; for (i = 0; i < DMN_NPHYS; i++) if (dmn_streq(s, dmn_phys_name[i])) return i; return -2; }

// text file "TOKEN=KEYNAME" per line. Anything unknown is ignored; the result is validated afterwards.
static void dmn_keys_parse(const char *buf, int len) {
    int i = 0;
    while (i < len) {
        char tok[16], val[24]; int t = 0, v = 0, a, hi = 0;
        while (i < len && buf[i] != '=' && buf[i] != '\n' && t < 15) tok[t++] = buf[i++];
        tok[t] = 0;
        if (i < len && buf[i] == '=') {
            i++;
            while (i < len && buf[i] != '\n' && buf[i] != '\r' && v < 23) val[v++] = buf[i++];
            val[v] = 0;
            for (v = 0; val[v] && val[v] != '@'; v++) {}            // "KEY@1250": hold time in ms after the '@'
            if (val[v] == '@') { int ms = 0, j = v + 1; val[v] = 0; while (val[j] >= '0' && val[j] <= '9' && ms < 60000) ms = ms * 10 + (val[j++] - '0');
                                 for (hi = 1; hi < DMN_NHOLD; hi++) if (dmn_hold_ms[hi] == ms) break;
                                 if (hi >= DMN_NHOLD) hi = 0; }
            for (a = 0; a < DMN_NACT; a++)
                if (dmn_streq(tok, dmn_act[a].tok)) {
                    if (dmn_streq(val, "NONE")) dmn.act_key[a] = -1;
                    else { int p = dmn_find_phys(val); if (p >= 0) { dmn.act_key[a] = (signed char)p; dmn.act_hold[a] = (unsigned char)hi; } }
                }
        }
        while (i < len && buf[i] != '\n') i++;                          // skip to next line
        i++;
    }
}
static void dmn_keys_validate(void) {
    int a, b;
    dmn.act_hold[A_MENU] = 0; dmn.act_hold[A_VOL] = 0;                  // these two are always instant
    for (a = 0; a < DMN_NACT; a++)                                      // one action per key and hold time: first wins
        for (b = a + 1; b < DMN_NACT; b++)                              // (the menu and volume keys are never shared)
            if (dmn.act_key[a] >= 0 && dmn.act_key[a] == dmn.act_key[b] &&
                (dmn.act_hold[a] == dmn.act_hold[b] || a == A_MENU || b == A_MENU || a == A_VOL || b == A_VOL)) dmn.act_key[b] = -1;
    if (dmn.act_key[A_MENU] < 0) {                                      // never lock the player out of the menu
        int d = dmn_act[A_MENU].def;
        for (b = 0; b < DMN_NACT; b++) if (b != A_MENU && dmn.act_key[b] == d) dmn.act_key[b] = -1;
        dmn.act_key[A_MENU] = (signed char)d;
    }
}
static int dmn_keys_text(char *out, int max) {
    int a; out[0] = 0;
    for (a = 0; a < DMN_NACT; a++) {
        dmn_cat(out, max, dmn_act[a].tok); dmn_cat(out, max, "=");
        dmn_cat(out, max, dmn.act_key[a] >= 0 ? dmn_phys_name[dmn.act_key[a]] : "NONE");
        if (dmn.act_key[a] >= 0 && dmn.act_hold[a]) { char t[8]; int v = dmn_hold_ms[dmn.act_hold[a]], n = 0, i; char o[8];
            while (v > 0 && n < 7) { t[n++] = (char)('0' + v % 10); v /= 10; }
            for (i = 0; i < n; i++) o[i] = t[n - 1 - i];
            o[n] = 0; dmn_cat(out, max, "@"); dmn_cat(out, max, o); }
        dmn_cat(out, max, "\n");
    }
    return dmn_len(out);
}
static void dmn_save_keys(void) { char b[512]; int n = dmn_keys_text(b, (int)sizeof b); DMN_CFG_SAVE("DOOMKEYS.CFG", b, n); dmn.dirty_keys = 0; }
static void dmn_apply_sound(void) { DMN_SET_SFX(dmn.sfx_lvl * 256 / 10); DMN_SET_MUSIC(dmn.mus_lvl * 256 / 10); }
static void dmn_save_snd(void) {
    char b[40] = "SFX="; char n[4];
    n[0] = (char)('0' + dmn.sfx_lvl / 10); n[1] = (char)('0' + dmn.sfx_lvl % 10); n[2] = 0;
    if (n[0] == '0') { n[0] = n[1]; n[1] = 0; }
    dmn_cat(b, sizeof b, n); dmn_cat(b, sizeof b, "\nMUSIC=");
    n[0] = (char)('0' + dmn.mus_lvl / 10); n[1] = (char)('0' + dmn.mus_lvl % 10); n[2] = 0;
    if (n[0] == '0') { n[0] = n[1]; n[1] = 0; }
    dmn_cat(b, sizeof b, n); dmn_cat(b, sizeof b, "\n");
    DMN_CFG_SAVE("DOOMSND.CFG", b, dmn_len(b)); dmn.dirty_snd = 0;
}
static int dmn_num(const char *s) { int v = 0; while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; if (v > 99) break; } return v; }
static void dmn_snd_parse(const char *buf, int len) {
    int i = 0;
    while (i < len) {
        char line[24]; int n = 0;
        while (i < len && buf[i] != '\n' && n < 23) line[n++] = buf[i++];
        line[n] = 0; while (i < len && buf[i] != '\n') i++; i++;
        if (line[0] == 'S' && line[1] == 'F' && line[2] == 'X' && line[3] == '=') { int v = dmn_num(line + 4); dmn.sfx_lvl = v > 10 ? 10 : v; }
        if (line[0] == 'M' && line[1] == 'U' && line[2] == 'S' && line[3] == 'I' && line[4] == 'C' && line[5] == '=') { int v = dmn_num(line + 6); dmn.mus_lvl = v > 10 ? 10 : v; }
    }
}

static void dmn_apply_auto(void) { DMN_SET_AUTOSAVE((int)dmn_auto_min[dmn.auto_idx]); DMN_SET_LEVELSAVE((int)dmn.level_on); }
static void dmn_save_auto(void) {
    char b[40] = "AUTOSAVE="; char n[4]; int m = dmn_auto_min[dmn.auto_idx];
    n[0] = (char)('0' + m / 10); n[1] = (char)('0' + m % 10); n[2] = 0; if (n[0] == '0') { n[0] = n[1]; n[1] = 0; }
    dmn_cat(b, sizeof b, n); dmn_cat(b, sizeof b, "\nLEVELSAVE="); dmn_cat(b, sizeof b, dmn.level_on ? "1" : "0"); dmn_cat(b, sizeof b, "\n");
    DMN_CFG_SAVE("DOOMAUTO.CFG", b, dmn_len(b));
}
static int dmn_find(const char *buf, int len, const char *key) {          // index just after "KEY=" or -1
    int i, k;
    for (i = 0; i < len; i++) { for (k = 0; key[k] && i + k < len && buf[i + k] == key[k]; k++) ; if (!key[k]) return i + k; }
    return -1;
}
static void dmn_auto_parse(const char *buf, int len) {                // AUTOSAVE=<minutes> (nearest allowed choice at or below) and LEVELSAVE=0/1
    int i = dmn_find(buf, len, "AUTOSAVE="), k;
    if (i >= 0) { int v = dmn_num(buf + i); dmn.auto_idx = 0; for (k = 0; k < DMN_NAUTO; k++) if (dmn_auto_min[k] <= v) dmn.auto_idx = (unsigned char)k; }
    i = dmn_find(buf, len, "LEVELSAVE=");
    if (i >= 0) dmn.level_on = dmn_num(buf + i) ? 1 : 0;
}

static void dmn_apply_perf(void) { DMN_SET_DETAIL((int)dmn.p_detail); DMN_SET_DISPLAY((int)dmn.p_disp); DMN_SET_MUSICQ((int)dmn.p_music); DMN_SET_FPS((int)dmn.p_fps); }
static void dmn_save_perf(void) {
    char b[48] = "DETAIL=";
    dmn_cat(b, sizeof b, dmn.p_detail ? "1" : "0"); dmn_cat(b, sizeof b, "\nDISPLAY="); dmn_cat(b, sizeof b, dmn.p_disp ? "1" : "0");
    dmn_cat(b, sizeof b, "\nMUSIC="); dmn_cat(b, sizeof b, dmn.p_music ? "1" : "0"); dmn_cat(b, sizeof b, "\nFPS="); dmn_cat(b, sizeof b, dmn.p_fps ? "1" : "0"); dmn_cat(b, sizeof b, "\n");
    DMN_CFG_SAVE("DOOMPERF.CFG", b, dmn_len(b));
}
static void dmn_save_sys(void) {
    char b[40] = "TRAP=";
    dmn_cat(b, sizeof b, dmn.sys_trap_off ? "OFF" : "ON"); dmn_cat(b, sizeof b, "\nGUARD=");
    dmn_cat(b, sizeof b, dmn.sys_guard == 1 ? "TOP" : (dmn.sys_guard == 2 ? "LOW" : "OFF")); dmn_cat(b, sizeof b, "\n");
    DMN_CFG_SAVE("DOOMSYS.CFG", b, dmn_len(b));
}
static void dmn_utoa(char *d, unsigned v) {                           // decimal text of v (0..9999)
    char t[6]; int n = 0, i = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 5);
    while (n) d[i++] = t[--n];
    d[i] = 0;
}
static void dmn_save_ram(void) {                                      // A/DOOMRAM.CFG = one decimal number (MB); read by the launcher at the next game start
    char b[8]; dmn_utoa(b, dmn.ram_mb); dmn_cat(b, sizeof b, "\n");
    DMN_CFG_SAVE("DOOMRAM.CFG", b, dmn_len(b));
}
static void dmn_save_yield(void) {                                    // A/DOOMYIELD.CFG = one decimal number (ms); 0 = OFF
    char b[8]; dmn_utoa(b, dmn.yield_ms); dmn_cat(b, sizeof b, "\n");
    DMN_CFG_SAVE("DOOMYIELD.CFG", b, dmn_len(b));
}
static void dmn_sys_parse(const char *buf, int len) {                 // TRAP=ON/OFF and GUARD=OFF/TOP/LOW (anything else keeps the safe default: trap on, guard off)
    int i;
    if ((i = dmn_find(buf, len, "TRAP=")) >= 0)  dmn.sys_trap_off = (buf[i] == 'O' && buf[i + 1] == 'F') ? 1 : 0;
    if ((i = dmn_find(buf, len, "GUARD=")) >= 0) dmn.sys_guard = (buf[i] == 'T') ? 1 : ((buf[i] == 'L') ? 2 : 0);
}
static void dmn_perf_parse(const char *buf, int len) {
    int i;
    if ((i = dmn_find(buf, len, "DETAIL=")) >= 0)  dmn.p_detail = dmn_num(buf + i) ? 1 : 0;
    if ((i = dmn_find(buf, len, "DISPLAY=")) >= 0) dmn.p_disp   = dmn_num(buf + i) ? 1 : 0;
    if ((i = dmn_find(buf, len, "MUSIC=")) >= 0)   dmn.p_music  = dmn_num(buf + i) ? 1 : 0;
    if ((i = dmn_find(buf, len, "FPS=")) >= 0)     dmn.p_fps    = dmn_num(buf + i) ? 1 : 0;
}

// Called once when the launcher starts the game (explicit reset: statics are not re-initialised on module reload).
static void osk_reset(void);                                         // doom_osk.h: the keyboard state survives in the module between games, start every game closed
static void dmn_init(void) {
    char b[512]; int n; unsigned i; unsigned char *z = (unsigned char *)&dmn;
    for (i = 0; i < (unsigned)sizeof(dmn); i++) z[i] = 0;
    osk_reset();
    dmn_defaults();
    dmn.sfx_lvl = 10; dmn.mus_lvl = 10; dmn.ep = 1; dmn.map = 1; dmn.rep_key = -1;
    dmn.p_detail = 1; dmn.p_disp = 1; dmn.p_music = 0; dmn.p_fps = 0;   // performance defaults (measured best on the ELPH 135): LOW detail + FAST 2x + FULL music; A/DOOMPERF.CFG overrides
    n = DMN_CFG_LOAD("DOOMKEYS.CFG", b, (int)sizeof b - 1);
    if (n > 0) dmn_keys_parse(b, n);
    dmn_keys_validate();
    dmn_alt_fix();
    n = DMN_CFG_LOAD("DOOMSND.CFG", b, (int)sizeof b - 1);
    if (n > 0) dmn_snd_parse(b, n);
    dmn_apply_sound();
    n = DMN_CFG_LOAD("DOOMAUTO.CFG", b, (int)sizeof b - 1);
    if (n > 0) dmn_auto_parse(b, n);
    dmn_apply_auto();
    n = DMN_CFG_LOAD("DOOMPERF.CFG", b, (int)sizeof b - 1);
    if (n > 0) dmn_perf_parse(b, n);
    dmn_apply_perf();
    n = DMN_CFG_LOAD("DOOMSYS.CFG", b, (int)sizeof b - 1);
    if (n > 0) dmn_sys_parse(b, n);
    dmn.ram_mb = dmn.ram_run_mb = (unsigned char)DMN_RAM_MB();         // what the launcher gave this run (8 when DOOMRAM.CFG is missing / invalid)
    dmn.yield_ms = (unsigned short)DMN_YIELD_GET();                    // what the launcher read from DOOMYIELD.CFG (0 = OFF, the default)
    dmn.yield_keep = dmn.yield_ms ? dmn.yield_ms : DMN_YIELD_ON_MS;
}

// ---------------------------------------------------------------- DOOM key events
static void dmn_push(int pressed, int key) {
    if (dmn.qn >= 64) return;
    { int t = (dmn.qh + dmn.qn) & 63; dmn.evq_p[t] = (unsigned char)pressed; dmn.evq_k[t] = (unsigned char)key; dmn.qn++; }
}
static int dmn_key_down(int act) { int k = dmn.act_key[act]; return (k >= 0 && ((DMN_KEYS() >> k) & 1u)) ? 1 : 0; }

// Physical keys as the game should see them. The shutter button has TWO stages and pressing it fully always passes
// through "half" first: without a filter an action on SHUTTER-FULL (Fire) would be preceded by the action on
// SHUTTER-HALF (Run), and the key capture in Remap Keys would record SHUTTER-HALF instead of SHUTTER-FULL.
// SHUTTER-HALF is therefore only reported once it has been held 'wait_ms' with FULL still up; if FULL arrives first,
// HALF is swallowed until both are released (also after FULL is let go, so no Run blip at the end of a shot).
// If HALF was already reported (deliberately held), pressing FULL on top keeps it: run + fire works.
#define DMN_ELAPSED(now, t0) ((unsigned)(((now) | 1u) - (t0)))      // timestamps are stored as (now|1): 0 means "not down"
static unsigned dmn_keys_f(unsigned now, unsigned wait_ms) {
    unsigned m = DMN_KEYS();
    int half = (int)((m >> DMN_K_HALF) & 1u), full = (int)((m >> DMN_K_FULL) & 1u);
    if (!half && !full) { dmn.half_t0 = 0; dmn.half_rep = 0; dmn.half_block = 0; }
    else {
        if (half && !dmn.half_t0) dmn.half_t0 = now | 1u;
        if (!dmn.half_rep && !dmn.half_block) {
            if (full) dmn.half_block = 1;
            else if (half && (wait_ms == 0 || DMN_ELAPSED(now, dmn.half_t0) >= wait_ms)) dmn.half_rep = 1;
        }
    }
    if (!(half && dmn.half_rep)) m &= ~(1u << DMN_K_HALF);
    return m;
}
static int dmn_game_wait(void) { int a; for (a = 0; a < DMN_NACT; a++) if (dmn.act_key[a] == DMN_K_FULL) return (int)DMN_HALF_WAIT_MS; return 0; }
static int dmn_key_has_long(int k) { int b; for (b = 0; b < DMN_NACT; b++) if (dmn.act_key[b] == k && dmn_hold_ms[dmn.act_hold[b]]) return 1; return 0; }

static void dmn_start_cheat(const char *s) {
    int n = 0;
    while (s[n] && n < 15) { dmn.cheat[n] = s[n]; n++; }
    dmn.cheat_len = n; dmn.cheat_i = 0; dmn.cheat_rel = 0;
}
// Letters go out as key-downs in one frame (cheat codes only look at key-downs). A digit is also bound to weapon
// selection, so it is pressed and RELEASED in a later frame, and typing resumes after it.
static void dmn_feed_cheat(void) {
    if (dmn.cheat_rel) { dmn_push(0, dmn.cheat_rel); dmn.cheat_rel = 0; return; }   // the release breaks DOOM's event loop anyway
    while (dmn.cheat_i < dmn.cheat_len) {
        unsigned char c = (unsigned char)dmn.cheat[dmn.cheat_i++];
        dmn_push(1, c);
        if (c >= '0' && c <= '9') { dmn.cheat_rel = c; break; }
    }
}

static void dmn_menu_modal(void);
static int  osk_is_open(void);                                      // doom_osk.h (included after this file)
static void osk_open(unsigned mask);
static void osk_frame(unsigned mask, unsigned now);

static void dmn_begin_frame(void) {
    unsigned mask;
    int a, want_menu = 0, want_osk = 0;
    unsigned tnow = DMN_NOW();
    int kk;
    mask = dmn_keys_f(tnow, (unsigned)dmn_game_wait());
    dmn.kblock &= mask;                                              // a key that closed the menu etc. counts again only after its release
    mask &= ~dmn.kblock;
    for (kk = 0; kk < DMN_NPHYS; kk++) {
        if ((mask >> kk) & 1u) { if (!dmn.kt0[kk]) dmn.kt0[kk] = tnow | 1u; } else dmn.kt0[kk] = 0;
    }
    for (a = 0; a < DMN_NACT; a++)                                   // releases of last frame's taps first
        if (dmn.tap_rel[a]) { dmn_push(0, dmn_act[a].k1); if (dmn_act[a].k2) dmn_push(0, dmn_act[a].k2); dmn.tap_rel[a] = 0; }
    if (osk_is_open()) { osk_frame(mask, tnow); dmn_feed_cheat(); return; }   // on-screen keyboard: it owns the camera keys, the actions below do not run
    for (a = 0; a < DMN_NACT; a++) {
        int k = dmn.act_key[a], now, on;
        unsigned hms;
        if (k < 0) continue;
        now = (int)((mask >> k) & 1u);
        hms = dmn_hold_ms[dmn.act_hold[a]];
        if (hms) {                                                   // long-hold action: fires once the key has been down long enough
            on = now && DMN_ELAPSED(tnow, dmn.kt0[k]) >= hms;
            if (on == dmn.act_prev[a]) continue;
            dmn.act_prev[a] = (unsigned char)on;
            if (on) dmn.kfired |= 1u << k;
            if (dmn_act[a].kind == DMN_HOLD) { dmn_push(on, dmn_act[a].k1); if (dmn_act[a].k2) dmn_push(on, dmn_act[a].k2); }
            else if (dmn_act[a].kind == DMN_TAP && on) { dmn_push(1, dmn_act[a].k1); dmn.tap_rel[a] = 1; }
            else if (a == A_OSK && on) want_osk = 1;
        } else if (dmn_key_has_long(k)) {                            // short action on a key that also has a long one: fires on RELEASE
            if (now == dmn.act_prev[a]) continue;                    // (as a tap), unless the long action fired during this press
            dmn.act_prev[a] = (unsigned char)now;
            if (now) dmn.act_pend[a] = 1;
            else {
                if (dmn.act_pend[a] && !((dmn.kfired >> k) & 1u) && dmn_act[a].kind != DMN_LAUNCH) {
                    dmn_push(1, dmn_act[a].k1); if (dmn_act[a].k2) dmn_push(1, dmn_act[a].k2); dmn.tap_rel[a] = 1;
                }
                if (a == A_OSK && dmn.act_pend[a] && !((dmn.kfired >> k) & 1u)) want_osk = 1;   // instant keyboard action on a key that also has a long one: on release
                dmn.act_pend[a] = 0;
            }
        } else {
            if (now == dmn.act_prev[a]) continue;
            dmn.act_prev[a] = (unsigned char)now;
            if (dmn_act[a].kind == DMN_HOLD) { dmn_push(now, dmn_act[a].k1); if (dmn_act[a].k2) dmn_push(now, dmn_act[a].k2); }
            else if (dmn_act[a].kind == DMN_TAP) { if (now) { dmn_push(1, dmn_act[a].k1); dmn.tap_rel[a] = 1; } }
            else if (a == A_MENU && now) want_menu = 1;
            else if (a == A_OSK && now) want_osk = 1;
        }
    }
    for (kk = 0; kk < DMN_NPHYS; kk++) if (!((mask >> kk) & 1u)) dmn.kfired &= ~(1u << kk);
    if (want_menu) { dmn_menu_modal(); if (dmn.osk_req) { dmn.osk_req = 0; osk_open(mask); } }
    else if (want_osk) osk_open(mask);
    dmn_feed_cheat();
}

// DOOM's key callback: returns 1 and one event per call, 0 when this frame's events are exhausted.
static int dmn_getkey(int *pressed, unsigned char *key) {
    if (!dmn.frame_open) { dmn.frame_open = 1; dmn_begin_frame(); }
    if (dmn.qn) {
        *pressed = dmn.evq_p[dmn.qh]; *key = dmn.evq_k[dmn.qh];
        dmn.qh = (dmn.qh + 1) & 63; dmn.qn--;
        return 1;
    }
    dmn.frame_open = 0;
    return 0;
}

// ---------------------------------------------------------------- menu model
static int dmn_nrows(void) {
    switch (dmn.screen) {
        case S_TOP:     return 7;
        case S_AUTOLOAD: return 3;
        case S_SETTINGS: return 10;
        case S_YIELD:   return 2;
        case S_REMAP:   return DMN_NACT + 2;
        case S_CHEATS:  return DMN_NCHEAT + 2;
        case S_WARP:    return 4;
        case S_SOUND:   return 5;
        case S_CONFIRM: return 2;
        case S_PERF:    return 5;
    }
    return 0;
}
static void dmn_goto(int screen, int sel) { dmn.screen = screen; dmn.sel = sel; dmn.scroll = 0; }

static void dmn_row_text(int i, char *out) {
    out[0] = 0;
    switch (dmn.screen) {
    case S_TOP: {
        static const char *const t[7] = { "Resume game", "Cheats", "On-screen keyboard", "Settings", "Load autosave", "Exit to DOOM menu", "Exit to Games menu" };
        dmn_cat(out, DMN_TXTW + 1, t[i]);
        break; }
    case S_SETTINGS: {
        static const char *const t[10] = { "Remap keys", "Sound settings", "Performance settings", 0, 0, 0, 0, 0, 0, "Back" };
        if (i == 3) {                                                              // TIMED autosave: OFF / every N min (hidden slot, see doom_chdk_abi.h)
            int m = dmn_auto_min[dmn.auto_idx]; char n[4];
            dmn_cat(out, DMN_TXTW + 1, "Timed autosave: ");
            if (!m) dmn_cat(out, DMN_TXTW + 1, "OFF");
            else { dmn_cat(out, DMN_TXTW + 1, "every "); n[0] = (char)('0' + m / 10); n[1] = (char)('0' + m % 10); n[2] = 0; if (n[0] == '0') { n[0] = n[1]; n[1] = 0; } dmn_cat(out, DMN_TXTW + 1, n); dmn_cat(out, DMN_TXTW + 1, " min"); }
        } else if (i == 4) {                                                       // LEVEL-START save: ON / OFF (hidden slot, see doom_chdk_abi.h)
            dmn_cat(out, DMN_TXTW + 1, "Level-start save: "); dmn_cat(out, DMN_TXTW + 1, dmn.level_on ? "ON" : "OFF");
        } else if (i == 5) {                                                       // CPU fault trap (doom_trap.c), applied when DOOM starts
            dmn_cat(out, DMN_TXTW + 1, "CPU fault trap: "); dmn_cat(out, DMN_TXTW + 1, dmn.sys_trap_off ? "OFF" : "ON");
        } else if (i == 6) {                                                       // MPU guard page (doom_trap.c), applied when DOOM starts
            dmn_cat(out, DMN_TXTW + 1, "MPU guard: "); dmn_cat(out, DMN_TXTW + 1, dmn.sys_guard == 1 ? "TOP of arena" : (dmn.sys_guard == 2 ? "after .bss" : "OFF"));
            if (dmn.sys_guard && dmn.sys_trap_off) dmn_cat(out, DMN_TXTW + 1, " (needs trap)");
        } else if (i == 7) {                                                       // RAM for DOOM (A/DOOMRAM.CFG), applied when DOOM starts
            char n[6]; dmn_utoa(n, dmn.ram_mb);
            dmn_cat(out, DMN_TXTW + 1, "RAM for DOOM: "); dmn_cat(out, DMN_TXTW + 1, n); dmn_cat(out, DMN_TXTW + 1, " MB");
            if (DMN_ENGINE() == 0) dmn_cat(out, DMN_TXTW + 1, " (Boom engine only)");
            else if (dmn.ram_mb != dmn.ram_run_mb) dmn_cat(out, DMN_TXTW + 1, " (next start)");
            else if (dmn.ram_mb > DMN_RAM_SAFE_MB) dmn_cat(out, DMN_TXTW + 1, " (experimental)");
        } else if (i == 8) {                                                       // CPU yield for chdkptp (A/DOOMYIELD.CFG), applies at once
            dmn_cat(out, DMN_TXTW + 1, "Yield CPU to chdkptp: ");
            if (!dmn.yield_ms) dmn_cat(out, DMN_TXTW + 1, "OFF");
            else { char n[6]; dmn_utoa(n, dmn.yield_ms); dmn_cat(out, DMN_TXTW + 1, "ON ("); dmn_cat(out, DMN_TXTW + 1, n); dmn_cat(out, DMN_TXTW + 1, " ms)"); }
        } else dmn_cat(out, DMN_TXTW + 1, t[i]);
        break; }
    case S_REMAP:
        if (i < DMN_NACT) {
            dmn_pad(out, DMN_TXTW + 1, dmn_act[i].label, 18);
            dmn_cat(out, DMN_TXTW + 1, dmn_keyname(dmn.act_key[i]));
            if (dmn.act_key[i] >= 0 && dmn.act_hold[i]) { dmn_cat(out, DMN_TXTW + 1, " hold "); dmn_cat(out, DMN_TXTW + 1, dmn_hold_txt[dmn.act_hold[i]]); }
            if (dmn.act_key[i] >= 0 && dmn.act_key[i] == DMN_ALT_PHYS()) dmn_cat(out, DMN_TXTW + 1, " (CHDK ALT!)");
        } else dmn_cat(out, DMN_TXTW + 1, i == DMN_NACT ? "Reset all to defaults" : "Back");
        break;
    case S_CHEATS:
        if (i < DMN_NCHEAT) dmn_cat(out, DMN_TXTW + 1, dmn_cheat[i].label);
        else dmn_cat(out, DMN_TXTW + 1, i == DMN_NCHEAT ? "Level warp..." : "Back");
        break;
    case S_WARP: {
        char n[4] = { 0, 0, 0, 0 };
        if (i == 0) { dmn_cat(out, DMN_TXTW + 1, "Episode: "); n[0] = (char)('0' + dmn.ep); dmn_cat(out, DMN_TXTW + 1, n); }
        else if (i == 1) { dmn_cat(out, DMN_TXTW + 1, "Map:     "); n[0] = (char)('0' + dmn.map); dmn_cat(out, DMN_TXTW + 1, n); }
        else if (i == 2) { dmn_cat(out, DMN_TXTW + 1, "Warp to E"); n[0] = (char)('0' + dmn.ep); dmn_cat(out, DMN_TXTW + 1, n);
                           dmn_cat(out, DMN_TXTW + 1, "M"); n[0] = (char)('0' + dmn.map); dmn_cat(out, DMN_TXTW + 1, n); }
        else dmn_cat(out, DMN_TXTW + 1, "Back");
        break; }
    case S_SOUND: {
        char n[4] = { 0, 0, 0, 0 };
        if (i == 0) { int v = DMN_VOL_GET(); dmn_cat(out, DMN_TXTW + 1, "Speaker volume: "); n[0] = (char)('0' + v); dmn_cat(out, DMN_TXTW + 1, n);
                      dmn_cat(out, DMN_TXTW + 1, v == 5 ? " /5 (max)" : (v == 0 ? " /5 (off)" : " /5")); }
        else if (i == 1 || i == 2) {
            int v = (i == 1) ? dmn.sfx_lvl : dmn.mus_lvl;
            dmn_cat(out, DMN_TXTW + 1, i == 1 ? "Effects level: " : "Music level:   ");
            if (v >= 10) dmn_cat(out, DMN_TXTW + 1, "10"); else { n[0] = (char)('0' + v); dmn_cat(out, DMN_TXTW + 1, n); }
            dmn_cat(out, DMN_TXTW + 1, v == 0 ? " /10 (off)" : " /10");
        }
        else dmn_cat(out, DMN_TXTW + 1, i == 3 ? "Play test sound" : "Back");
        break; }
    case S_PERF:
        if (i == 0) { dmn_cat(out, DMN_TXTW + 1, "Detail:  "); dmn_cat(out, DMN_TXTW + 1, dmn.p_detail ? "LOW" : "HIGH"); dmn_cat(out, DMN_TXTW + 1, DMN_ENGINE() == 1 ? " (vanilla engine only)" : (dmn.p_detail ? " (faster)" : "")); }
        else if (i == 1) { dmn_cat(out, DMN_TXTW + 1, "Display: "); dmn_cat(out, DMN_TXTW + 1, dmn.p_disp ? "FAST 2x (black bars)" : "FULL width"); }
        else if (i == 2) { dmn_cat(out, DMN_TXTW + 1, "Music:   "); dmn_cat(out, DMN_TXTW + 1, dmn.p_music ? "LIGHT (5 voices)" : "FULL (9 voices)"); }
        else if (i == 3) { dmn_cat(out, DMN_TXTW + 1, "FPS counter: "); dmn_cat(out, DMN_TXTW + 1, dmn.p_fps ? "ON" : "OFF"); }
        else dmn_cat(out, DMN_TXTW + 1, "Back");
        break;
    case S_AUTOLOAD:                                                               // the two hidden save slots (level start, timed), described by the engine
        if (i < 2) {
            const char *d = DMN_AUTOSAVE_DESC(i);
            dmn_cat(out, DMN_TXTW + 1, i == 0 ? "Level-start save: " : "Timed autosave:   "); dmn_cat(out, DMN_TXTW + 1, d[0] ? d : "(none)");
        } else dmn_cat(out, DMN_TXTW + 1, "Back");
        break;
    case S_CONFIRM:
        dmn_cat(out, DMN_TXTW + 1, i == 0 ? "No, back to the menu" : (dmn.exit_kind >= 2 ? "Yes, load it" : (dmn.exit_kind ? "Yes, exit to Games menu" : "Yes, exit to DOOM menu"))); break;
    }
}

// Rows that do nothing for the engine that is running are drawn dim (and say so in their text); they can still be changed, because the files are shared and
// apply the next time the other engine runs. Detail LOW is vanilla-only (the Boom engine has no low-detail mode); RAM for DOOM is Boom-only (vanilla keeps its fixed 6 MB zone).
static int dmn_row_dim(int screen, int row) {
    if (screen == S_PERF && row == 0) return DMN_ENGINE() == 1;
    if (screen == S_SETTINGS && row == 7) return DMN_ENGINE() == 0;
    return 0;
}

static void dmn_close(void) { dmn.open = 0; }

// another action that cannot share key k with action a at hold time index h (-1 = none). The menu and volume keys are
// never shared; any other key may carry one action per hold time.
static int dmn_clash(int a, int k, int h) {
    int b;
    for (b = 0; b < DMN_NACT; b++)
        if (b != a && dmn.act_key[b] == k &&
            (b == A_MENU || b == A_VOL || a == A_MENU || a == A_VOL || dmn.act_hold[b] == h)) return b;
    return -1;
}
// LEFT on a Remap row: next hold time (wraps back to "instant" after 5 s)
static void dmn_hold_next(int a, unsigned now) {
    int k = dmn.act_key[a], h, b; char m[DMN_TXTW + 8];
    if (a == A_MENU || a == A_VOL) { dmn_say("Hold time: not for this action", now); return; }
    if (k < 0) { dmn_say("Assign a key first", now); return; }
    for (b = 0; b < DMN_NACT; b++) if (b != a && dmn.act_key[b] == k && (b == A_MENU || b == A_VOL)) { dmn_say("That key is the menu/volume key", now); return; }
    h = (dmn.act_hold[a] + 1) % DMN_NHOLD;
    if ((b = dmn_clash(a, k, h)) >= 0) { dmn.act_key[b] = -1; m[0] = 0; dmn_cat(m, sizeof m, dmn_act[b].label); dmn_cat(m, sizeof m, " is now unassigned"); dmn_say(m, now); }
    else { m[0] = 0; dmn_cat(m, sizeof m, "Hold time: "); dmn_cat(m, sizeof m, dmn_hold_txt[h]); dmn_say(m, now); }
    dmn.act_hold[a] = (unsigned char)h; dmn.dirty_keys = 1;
}

// assign physical key k to action a (with conflict handling). Returns 1 if changed.
static int dmn_assign(int a, int k, unsigned now) {
    int b;
    if (dmn.act_key[a] == k) { dmn_say("Unchanged", now); return 0; }
    if (a == A_MENU || a == A_VOL) dmn.act_hold[a] = 0;
    for (b = 0; b < DMN_NACT; b++)
        if (b != a && dmn.act_key[b] == k && b == A_MENU) {
            dmn_say("That key opens this menu: change it first", now); return 0;
        }
    while ((b = dmn_clash(a, k, dmn.act_hold[a])) >= 0) {           // same key AND same hold time: the other action loses the key
        char m[DMN_TXTW + 8]; m[0] = 0;
        dmn.act_key[b] = -1;
        dmn_cat(m, sizeof m, dmn_act[b].label); dmn_cat(m, sizeof m, " is now unassigned");
        dmn_say(m, now);
    }
    dmn.act_key[a] = (signed char)k;
    if (k == DMN_ALT_PHYS()) dmn_say("Warning: CHDK ALT key, may exit the game", now);
    else if (dmn.msg_t != now) dmn_say("Key assigned", now);
    dmn.dirty_keys = 1;
    return 1;
}

static void dmn_perf_toggle(int row) {
    if (row == 0) dmn.p_detail ^= 1; else if (row == 1) dmn.p_disp ^= 1; else if (row == 2) dmn.p_music ^= 1; else if (row == 3) dmn.p_fps ^= 1; else return;
    dmn_apply_perf(); dmn_save_perf();
    if (row == 0 && DMN_ENGINE() == 1) dmn_say("Saved - used by the vanilla engine only", DMN_NOW());
}
// Settings rows 3..8: timed autosave, level-start save, CPU fault trap, MPU guard, RAM for DOOM, CPU yield for chdkptp. d = +1 (SET / RIGHT) or -1 (LEFT).
static void dmn_settings_change(int row, int d, unsigned now) {
    if (row == 3) { int v = dmn.auto_idx + d; if (v < 0) v = DMN_NAUTO - 1; if (v >= DMN_NAUTO) v = 0; dmn.auto_idx = (unsigned char)v; dmn_apply_auto(); dmn_save_auto(); }
    else if (row == 4) { dmn.level_on ^= 1; dmn_apply_auto(); dmn_save_auto(); }
    else if (row == 5) { dmn.sys_trap_off ^= 1; dmn_save_sys(); dmn_say("Takes effect when DOOM starts", now); }
    else if (row == 6) { int v = dmn.sys_guard + d; if (v < 0) v = 2; if (v > 2) v = 0; dmn.sys_guard = (unsigned char)v; dmn_save_sys(); dmn_say("Takes effect when DOOM starts", now); }
    else if (row == 7) {                                                       // RAM for DOOM: 8..40 MB in 1 MB steps, wraps; applies at the next DOOM start
        int v = (int)dmn.ram_mb + d; if (v < (int)DMN_RAM_MIN_MB) v = (int)DMN_RAM_MAX_MB; if (v > (int)DMN_RAM_MAX_MB) v = (int)DMN_RAM_MIN_MB;
        dmn.ram_mb = (unsigned char)v; dmn_save_ram();
        if (DMN_ENGINE() == 0) dmn_say("Saved - used by the Boom engine only", now); else
        dmn_say(v > (int)DMN_RAM_SAFE_MB ? "Over 23 MB: Playback may glitch. 8 = safe" : (v > (int)DMN_RAM_MIN_MB ? "Next start. Default 8 MB is safest" : "Takes effect when DOOM starts"), now);
    }
    else if (row == 8) {                                                       // CPU yield: turning it OFF is immediate, turning it ON asks first (warning screen)
        if (dmn.yield_ms) { dmn.yield_keep = dmn.yield_ms; dmn.yield_ms = 0; DMN_SET_YIELD(0); dmn_save_yield(); dmn_say("CPU yield OFF", now); }
        else dmn_goto(S_YIELD, 0);                                             // row 0 = "No" is highlighted first: a stray SET never enables it
    }
}
static void dmn_activate(unsigned now) {
    switch (dmn.screen) {
    case S_TOP:
        if (dmn.sel == 0) dmn_close();
        else if (dmn.sel == 1) dmn_goto(S_CHEATS, 0);
        else if (dmn.sel == 2) { dmn.osk_req = 1; dmn_close(); }                                   // on-screen keyboard (opens when the menu has closed)
        else if (dmn.sel == 3) dmn_goto(S_SETTINGS, 0);
        else if (dmn.sel == 4) dmn_goto(S_AUTOLOAD, 0);
        else { dmn.exit_kind = (unsigned char)(dmn.sel - 5); dmn_goto(S_CONFIRM, 0); }            // rows 5 / 6: Exit to DOOM menu / Games menu
        break;
    case S_AUTOLOAD:
        if (dmn.sel < 2) {
            if (!DMN_AUTOSAVE_DESC(dmn.sel)[0]) dmn_say("No autosave of this WAD set yet", now);
            else { dmn.exit_kind = (unsigned char)(2 + dmn.sel); dmn_goto(S_CONFIRM, 0); }          // loading throws away the progress since the last save: ask first
        } else dmn_goto(S_TOP, 4);
        break;
    case S_SETTINGS:
        if (dmn.sel == 0) dmn_goto(S_REMAP, 0);
        else if (dmn.sel == 1) dmn_goto(S_SOUND, 0);
        else if (dmn.sel == 2) dmn_goto(S_PERF, 0);
        else if (dmn.sel >= 3 && dmn.sel <= 8) dmn_settings_change(dmn.sel, 1, now);              // SET: cycle / toggle
        else dmn_goto(S_TOP, 3);
        break;
    case S_REMAP:
        if (dmn.sel < DMN_NACT) {
            dmn.cap_act = dmn.sel; dmn.cap_armed = 0; dmn.cap_t0 = now; dmn.back_to = dmn.sel; dmn.screen = S_CAPTURE;
        } else if (dmn.sel == DMN_NACT) { dmn_defaults(); dmn_alt_fix(); dmn.dirty_keys = 1; dmn_say("Defaults restored", now); }
        else dmn_goto(S_SETTINGS, 0);
        break;
    case S_CHEATS:
        if (dmn.sel < DMN_NCHEAT) { dmn_start_cheat(dmn_cheat[dmn.sel].code); dmn_close(); }
        else if (dmn.sel == DMN_NCHEAT) dmn_goto(S_WARP, 0);
        else dmn_goto(S_TOP, 1);
        break;
    case S_WARP:
        if (dmn.sel == 2) {
            char c[10] = { 'i', 'd', 'c', 'l', 'e', 'v', 0, 0, 0, 0 };
            c[6] = (char)('0' + dmn.ep); c[7] = (char)('0' + dmn.map);
            dmn_start_cheat(c); dmn_close();
        } else if (dmn.sel == 3) dmn_goto(S_CHEATS, DMN_NCHEAT);
        break;
    case S_SOUND:
        if (dmn.sel == 3) DMN_BLIP(); else if (dmn.sel == 4) dmn_goto(S_SETTINGS, 1);
        break;
    case S_PERF:
        if (dmn.sel == 4) dmn_goto(S_SETTINGS, 2);
        else { dmn_perf_toggle(dmn.sel); }
        break;
    case S_YIELD:                                                                  // row 0 = No (keep OFF), row 1 = Yes (turn ON)
        if (dmn.sel == 1) { dmn.yield_ms = dmn.yield_keep ? dmn.yield_keep : DMN_YIELD_ON_MS; DMN_SET_YIELD(dmn.yield_ms); dmn_save_yield(); dmn_goto(S_SETTINGS, 8); dmn_say("CPU yield ON - may lower the game speed", now); }
        else { dmn_goto(S_SETTINGS, 8); dmn_say("CPU yield stays OFF", now); }
        break;
    case S_CONFIRM:
        if (dmn.sel == 1) {
            if (dmn.exit_kind >= 2) { DMN_AUTOSAVE_LOAD(dmn.exit_kind - 1); dmn_close(); }         // the engine loads it at the next frame (load_request 1 = level start, 2 = timed)
            else { DMN_EXIT_TO(dmn.exit_kind == 0 ? 1 : 2); dmn_close(); }
        } else if (dmn.exit_kind >= 2) dmn_goto(S_AUTOLOAD, dmn.exit_kind - 2);
        else dmn_goto(S_TOP, 5 + dmn.exit_kind);
        break;
    }
}

static void dmn_adjust(int d, unsigned now) {                        // LEFT (-1) / RIGHT (+1)
    switch (dmn.screen) {
    case S_PERF:
        if (dmn.sel < 4) dmn_perf_toggle(dmn.sel);
        break;
    case S_SETTINGS:
        if (dmn.sel >= 3 && dmn.sel <= 8) dmn_settings_change(dmn.sel, d, now);
        break;
    case S_REMAP:
        if (d < 0 && dmn.sel < DMN_NACT) dmn_hold_next(dmn.sel, now);
        else if (d > 0 && dmn.sel < DMN_NACT && dmn.sel != A_MENU) { dmn.act_key[dmn.sel] = -1; dmn.act_hold[dmn.sel] = 0; dmn.dirty_keys = 1; dmn_say("Cleared", now); }
        else if (d > 0 && dmn.sel == A_MENU) dmn_say("This one cannot be cleared", now);
        break;
    case S_WARP:
        if (dmn.sel == 0) { dmn.ep += d; if (dmn.ep < 1) dmn.ep = 4; if (dmn.ep > 4) dmn.ep = 1; }
        if (dmn.sel == 1) { dmn.map += d; if (dmn.map < 1) dmn.map = 9; if (dmn.map > 9) dmn.map = 1; }
        break;
    case S_SOUND:
        if (dmn.sel == 0) {
            int v = DMN_VOL_GET() + d;
            if (v < 0) v = 0;
            if (v > 5) v = 5;
            if (v != DMN_VOL_GET()) { DMN_VOL_SET(v); if (v > 0) DMN_BLIP(); }
        } else if (dmn.sel == 1 || dmn.sel == 2) {
            int *p = (dmn.sel == 1) ? &dmn.sfx_lvl : &dmn.mus_lvl, v = *p + d;
            if (v < 0) v = 0;
            if (v > 10) v = 10;
            if (v != *p) { *p = v; dmn_apply_sound(); dmn.dirty_snd = 1; if (dmn.sel == 1 && v > 0) DMN_BLIP(); }
        }
        break;
    }
}

static void dmn_back(void) {
    switch (dmn.screen) {
    case S_TOP:     dmn_close(); break;
    case S_SETTINGS: dmn_goto(S_TOP, 3); break;
    case S_REMAP:   dmn_goto(S_SETTINGS, 0); break;
    case S_CHEATS:  dmn_goto(S_TOP, 1); break;
    case S_WARP:    dmn_goto(S_CHEATS, DMN_NCHEAT); break;
    case S_SOUND:   dmn_goto(S_SETTINGS, 1); break;
    case S_CONFIRM: if (dmn.exit_kind >= 2) dmn_goto(S_AUTOLOAD, dmn.exit_kind - 2); else dmn_goto(S_TOP, 5 + dmn.exit_kind); break;
    case S_AUTOLOAD: dmn_goto(S_TOP, 4); break;
    case S_YIELD:   dmn_goto(S_SETTINGS, 8); dmn_say("CPU yield stays OFF", DMN_NOW()); break;
    case S_PERF:    dmn_goto(S_SETTINGS, 2); break;
    }
}

static void dmn_menu_open(unsigned mask) {
    dmn.open = 1; dmn_goto(S_TOP, 0);
    dmn.m_prev = mask; dmn.rep_key = -1; dmn.msg[0] = 0;
    if (dmn.alt_note[0]) { dmn_say(dmn.alt_note, DMN_NOW()); dmn.alt_note[0] = 0; }
}

// One input step of the menu. mask = physical keys held now, now = real time ms.
static void dmn_menu_step(unsigned mask, unsigned now) {
    unsigned pressed = mask & ~dmn.m_prev;
    static const int nav[4] = { DMN_K_UP, DMN_K_DOWN, DMN_K_LEFT, DMN_K_RIGHT };
    int i, n, mk;

    // auto-repeat of the arrow keys (sliders, long lists)
    for (i = 0; i < 4; i++) if ((pressed >> nav[i]) & 1u) { dmn.rep_key = nav[i]; dmn.rep_next = now + DMN_REPEAT_MS0; }
    if (dmn.rep_key >= 0) {
        if (!((mask >> dmn.rep_key) & 1u)) dmn.rep_key = -1;
        else if ((int)(now - dmn.rep_next) >= 0) { pressed |= 1u << dmn.rep_key; dmn.rep_next = now + DMN_REPEAT_MS; }
    }
    dmn.m_prev = mask;

    if (dmn.screen == S_CAPTURE) {                                   // waiting for the key to assign
        if (!dmn.cap_armed) {
            if (mask == 0) { dmn.cap_armed = 1; dmn.cap_t0 = now; }  // wait until the SET that started it is released
            else if ((int)(now - dmn.cap_t0) > 3000) { dmn.screen = S_REMAP; dmn.sel = dmn.back_to; dmn_say("Release all keys first", now); }
            return;
        }
        if (pressed) {
            for (i = 0; i < DMN_NPHYS; i++) if ((pressed >> i) & 1u) break;
            dmn_assign(dmn.cap_act, i, now);
            dmn.screen = S_REMAP; dmn.sel = dmn.back_to;
            return;
        }
        if ((now - dmn.cap_t0) >= DMN_CAP_MS) { dmn.screen = S_REMAP; dmn.sel = dmn.back_to; dmn_say("Cancelled", now); }
        return;
    }

    mk = dmn.act_key[A_MENU];
    if (mk >= 0 && ((pressed >> mk) & 1u)) { dmn_close(); return; }  // the open key closes everything
    n = dmn_nrows();
    if ((pressed >> DMN_K_UP) & 1u)   { dmn.sel = (dmn.sel + n - 1) % n; }
    if ((pressed >> DMN_K_DOWN) & 1u) { dmn.sel = (dmn.sel + 1) % n; }
    if ((pressed >> DMN_K_LEFT) & 1u)  dmn_adjust(-1, now);
    if ((pressed >> DMN_K_RIGHT) & 1u) dmn_adjust(+1, now);
    if ((pressed >> DMN_K_SET) & 1u)   dmn_activate(now);
    else if ((pressed >> DMN_K_MENU) & 1u && dmn.open) dmn_back();
    if (dmn.open && dmn.screen != S_CAPTURE) {                       // keep the selection inside the window
        n = dmn_nrows();                                             // (capture has no rows: it must not touch sel/scroll)
        if (dmn.sel >= n) dmn.sel = n - 1;
        if (dmn.sel < 0) dmn.sel = 0;
        if (dmn.sel < dmn.scroll) dmn.scroll = dmn.sel;
        if (dmn.sel >= dmn.scroll + DMN_VIS) dmn.scroll = dmn.sel - DMN_VIS + 1;
    }
}

static void dmn_menu_draw(unsigned now) {
    char row[DMN_TXTW + 2];
    const char *title = "DOOM", *foot = "";
    int i, n, slot = 0;
    switch (dmn.screen) {
    case S_TOP:     title = "DOOM - MENU";           foot = "UP/DOWN:move  SET:select  MENU:resume"; break;
    case S_SETTINGS: title = "SETTINGS";             foot = "SET/LEFT/RIGHT:change  MENU:back"; break;
    case S_REMAP:   title = "REMAP KEYS";            foot = "SET:assign  LEFT:hold time  RIGHT:clear"; break;
    case S_CAPTURE: title = "PRESS A KEY";           foot = ""; break;
    case S_CHEATS:  title = "CHEATS";                foot = "SET:type the code (in a level)"; break;
    case S_WARP:    title = "LEVEL WARP";            foot = "LEFT/RIGHT:change  SET:warp"; break;
    case S_PERF:    title = "PERFORMANCE";           foot = "SET/LEFT/RIGHT:change  MENU:back"; break;
    case S_SOUND:   title = "SOUND SETTINGS";        foot = "LEFT/RIGHT:change  MENU:back"; break;
    case S_YIELD:   title = "YIELD CPU TO CHDKPTP?";  foot = "UP/DOWN:move  SET:choose  MENU:no"; break;
    case S_AUTOLOAD: title = "LOAD AUTOSAVE";        foot = "SET:load (asks first)  MENU:back"; break;
    case S_CONFIRM: title = dmn.exit_kind == 3 ? "LOAD THE TIMED AUTOSAVE?" : (dmn.exit_kind == 2 ? "LOAD THE LEVEL-START SAVE?" : (dmn.exit_kind ? "EXIT TO GAMES MENU?" : "EXIT TO DOOM MENU?")); foot = "Progress since the last save is lost"; break;
    }
    DMN_UI_BEGIN(title);
    if (dmn.screen == S_CAPTURE) {
        int left = dmn.cap_armed ? (int)((DMN_CAP_MS - (now - dmn.cap_t0)) / 1000u) + 1 : 0;
        char n2[4] = { 0, 0, 0, 0 };
        row[0] = 0; dmn_cat(row, sizeof row, dmn_act[dmn.cap_act].label); DMN_UI_ROW(0, row, 1);
        if (!dmn.cap_armed) DMN_UI_ROW(2, "Release all keys...", 0);
        else {
            row[0] = 0; dmn_cat(row, sizeof row, "Press the new key  ("); n2[0] = (char)('0' + (left > 9 ? 9 : left)); dmn_cat(row, sizeof row, n2); dmn_cat(row, sizeof row, "s)");
            DMN_UI_ROW(2, row, 0);
        }
        DMN_UI_ROW(4, "No press = cancel", 0);
        DMN_UI_END("");
        return;
    }
    if (dmn.screen == S_YIELD) {                                     // a warning frame, then the two choices (the cursor starts on "No")
        DMN_UI_ROW(0, "!! WARNING: can SLOW DOWN the game !!", 0);
        DMN_UI_ROW(1, "Lets chdkptp / the WiFi bridge talk to", 0);
        DMN_UI_ROW(2, "the camera while DOOM runs: the game", 0);
        DMN_UI_ROW(3, "sleeps 1 ms after every frame so Canon's", 0);
        DMN_UI_ROW(4, "USB task can run. This costs frame rate", 0);
        DMN_UI_ROW(5, "(more on busy levels). Keep OFF if unused.", 0);
        DMN_UI_ROW(7, "No - keep it OFF", dmn.sel == 0);
        DMN_UI_ROW(8, "Yes - turn it ON", dmn.sel == 1);
        DMN_UI_END((dmn.msg[0] && (now - dmn.msg_t) < DMN_MSG_MS) ? dmn.msg : foot);
        return;
    }
    n = dmn_nrows();
    if (dmn.scroll < 0) dmn.scroll = 0;                              // defensive: a bad scroll must never index before row 0
    for (i = dmn.scroll; i < n && slot < DMN_VIS; i++, slot++) { dmn_row_text(i, row); if (dmn_row_dim(dmn.screen, i)) DMN_UI_ROW_DIM(slot, row, i == dmn.sel); else DMN_UI_ROW(slot, row, i == dmn.sel); }
    DMN_UI_END((dmn.msg[0] && (now - dmn.msg_t) < DMN_MSG_MS) ? dmn.msg : foot);
}

// The modal loop: runs INSIDE the DOOM key callback, so the whole game is frozen while it is open.
static void dmn_menu_modal(void) {
    int a;
    DMN_MENU_ENTER();
    for (a = 0; a < DMN_NACT; a++) {                                 // don't leave DOOM keys stuck down
        if (dmn.act_prev[a] && dmn_act[a].kind == DMN_HOLD) {
            dmn_push(0, dmn_act[a].k1); if (dmn_act[a].k2) dmn_push(0, dmn_act[a].k2);
        }
        dmn.act_prev[a] = 0;
    }
    for (a = 0; a < DMN_NACT; a++) dmn.act_pend[a] = 0;
    dmn_menu_open(dmn_keys_f(DMN_NOW(), 0));
    while (dmn.open) {
        unsigned now = DMN_NOW();
        if (DMN_ALT_DOWN()) { DMN_EXIT(); dmn.open = 0; break; }        // CHDK's ALT button: leave DOOM immediately
        dmn_menu_step(dmn_keys_f(now, dmn.screen == S_CAPTURE ? DMN_HALF_CAP_MS : 0), now);
        if (dmn.open) dmn_menu_draw(now);
        DMN_PUMP();
        DMN_SLEEP(30);
    }
    {   // The key that closed the menu (or any key still held) must not count as a NEW press in the game: it would reopen the
        // menu (open key), send Esc to DOOM (MENU) or fire 'use' (SET). Treat held keys as already seen; they act after release.
        unsigned m = dmn_keys_f(DMN_NOW(), 0);
        for (a = 0; a < DMN_NACT; a++) { int k = dmn.act_key[a]; dmn.act_prev[a] = (unsigned char)((k >= 0 && ((m >> k) & 1u)) ? 1 : 0); }
        dmn.kblock = m;                                              // held keys (long actions too) wait for their release
    }
    if (dmn.dirty_keys) { dmn_keys_validate(); dmn_save_keys(); }
    if (dmn.dirty_snd) dmn_save_snd();
    DMN_MENU_LEAVE();
}

#endif /* DOOM_MENU_GLUE_H */
