// ABI between the tiny CHDK launcher module and the standalone DOOM blob.
// The launcher fills a doom_cb_t with CHDK-backed functions and passes it to the blob's
// entry (doom_main). The blob is self-contained (DOOM + newlib); it only reaches the camera
// through these callbacks, so it needs no CHDK symbol resolution. Keep this in sync on both
// sides (launcher compiles it too).
#ifndef DOOM_CHDK_ABI_H
#define DOOM_CHDK_ABI_H

#define DOOM_ABI_MAGIC 0xD00D000B   // v11: + load_request, autosave_desc; v10: + sys_trap_off, sys_guard_mode; v9: + perf_maxms; v8: + perf_*; v7: + levelsave; v6: + autosave_min; v5: + resolved WAD selection from the front-end (v4 = user sound levels, snd_blip; v3 = audio_log; v2 = audio block)

typedef struct {
    unsigned int  magic;                 // DOOM_ABI_MAGIC (sanity)
    // timing
    unsigned int (*get_ticks_ms)(void);
    void         (*sleep_ms)(unsigned int ms);
    // input: returns 1 + fills (pressed,key) if an event is queued, else 0
    int          (*get_key)(int *pressed, unsigned char *key);
    // video: 8-bit palette framebuffer (w*h indices) + 256-entry RGB palette (r,g,b each)
    void         (*draw_frame)(const unsigned char *fb, int w, int h);
    void         (*set_palette)(const unsigned char *rgb /*256*3*/);
    // file IO (DOOM1.WAD etc., on the card) - fd-based
    int          (*f_open)(const char *path, int wr);
    int          (*f_read)(int fd, void *buf, int n);
    int          (*f_write)(int fd, const void *buf, int n);
    int          (*f_lseek)(int fd, int off, int whence);
    int          (*f_close)(int fd);
    // memory arena (the raw buffer, cached alias) for sbrk/zone
    char         *arena;
    unsigned int  arena_size;
    // debug
    void         (*log)(const char *s);
    // returns nonzero when the user asked to quit (launcher polls the quit key); blob breaks
    // its tick loop and returns from doom_main so the launcher can tear down cleanly.
    int          (*should_quit)(void);

    // ---- audio (ABI v2) ---------------------------------------------------------------------
    // The camera-specific part (Canon audio API, DMA buffers, hardware volume 0..5) lives in the
    // launcher. The blob only MIXES: it hands the launcher a producer callback and the launcher
    // calls it from inside audio_pump() (same task, never from an ISR) whenever a DMA buffer is
    // free. The blob must NOT call audio_pump() from inside fill().
    int          audio_present;          // 0 = launcher has no audio -> blob stays silent
    unsigned int audio_rate;             // sample rate the stream runs at (Hz), mono, signed 16-bit
    // Start the stream. fill() must write EXACTLY 'bytes' bytes (s16 mono) and return 'bytes'.
    // Returns 0 = running, >0 = not started on purpose (muted / busy, retry later), <0 = failed.
    int          (*audio_start)(int (*fill)(void *dst, unsigned int bytes, void *ud), void *ud);
    void         (*audio_stop)(void);    // stop the stream and release the audio hardware
    // Call OFTEN (every game frame and while waiting). Refills DMA buffers, watches the stream,
    // reads the volume key. Returns 1 while the stream is running, 0 if it is not (never started,
    // stopped, stalled or muted) - the blob then drops its playing sounds.
    int          (*audio_pump)(void);
    // Returns 1 ONCE after the player changed the hardware volume (blob plays a test blip).
    int          (*audio_vol_event)(void);
    // Write one line to the audio log file (A/DOOMAUD.TXT). Buffered in RAM by the launcher; cheap. May be NULL.
    void         (*audio_log)(const char *line);
    // ---- v4: in-game settings menu (launcher) <-> blob ----
    // User sound levels set in the launcher's Sound Settings menu, 0..256 (256 = 100 %). The blob multiplies them into the
    // mixer (sfx channels / music synth) on top of DOOM's own volume sliders. Written by the launcher, read by the blob.
    volatile int snd_sfx_scale;
    volatile int snd_music_scale;
    // ---- v6: autosave. Minutes between automatic saves (0 = off), set live by the pause menu. The blob saves when it is safe, into a HIDDEN slot that the Load / Save screens do not show (vanilla slot 7, Boom slot 9; see v11).
    volatile int autosave_min;
    // ---- v7: level-start save. 1 = save at the start of every level into a HIDDEN slot (vanilla slot 6, Boom slot 8), independent of the timed autosave.
    volatile int levelsave;
    // ---- v8: performance. launcher -> blob: perf_detail_low (1 = DOOM's low detail: half horizontal resolution, much less rendering), perf_music_light (1 = 5 FM voices instead of 9).
    //      blob -> launcher: perf_gametic (the engine's tic counter: its change per second is the real GAME SPEED, 35 = full) and perf_skipped (pictures skipped so far).
    volatile int perf_detail_low;
    volatile int perf_music_light;
    volatile int perf_gametic;
    volatile int perf_skipped;
    volatile int perf_maxms;         // v9: blob -> launcher: the longest game-loop pass of the last second, in ms (10 ms resolution) = the worst hitch
    // Set BY THE BLOB when its sound module is ready: play a short test sound now (NULL until then). Called by the launcher
    // from its menu while the game is frozen.
    void         (*snd_blip)(void);

    // ---- v5: what to load, resolved AND checked by the launcher's front-end menu (doom_select.h / doom_wadcheck.h).
    // sel_iwad == 0 -> the blob resolves the selection itself (older launcher). Paths are "A/..." card paths and must stay valid while the blob runs.
    const char  *sel_iwad;
    int          sel_npwad;                      // <= 4
    const char  *sel_pwad[4];
    int          sel_ndeh;                       // <= 6
    const char  *sel_deh[6];

    // ---- v10: safety switches, set in the pause menu (Settings), launcher -> blob; 0 = the default. Read once when the blob starts.
    int          sys_trap_off;                   // 1 = do not install the CPU fault trap (doom_trap.c): a wild pointer then ends in the camera's own crash reboot
    int          sys_guard_mode;                 // MPU guard page (doom_trap.c): 0 = off, 1 = last 4 KB of the arena, 2 = first page after the blob's .bss; it needs the trap

    // ---- v11: autosave OUTSIDE DOOM's own save slots. The level-start save and the timed autosave go to HIDDEN slots: vanilla 6 / 7, Boom 8 / 9 (DOOM's save-slot field in a ticcmd has only 3 bits, so the vanilla engine cannot use 8 / 9)
    // (the Load / Save screens show 0..5 on the vanilla engine, 0..7 on Boom, so no manual slot is used up). The pause menu's "Load autosave" screen loads them.
    volatile int load_request;                   // launcher -> blob: 0 = nothing, 1 = load the level-start save (vanilla slot 6 / Boom slot 8), 2 = load the timed save (vanilla slot 7 / Boom slot 9). The blob clears it when it has acted on it
    char         autosave_desc[2][24];           // blob -> launcher: the description stored in the level-start / timed slot (e.g. "LEVEL MAP05", "AUTO MAP05"); "" = no file for this WAD set. Refreshed at start and after every autosave
} doom_cb_t;

// blob entry, placed at the very start of the blob (.text.entry). Never returns.
int doom_main(doom_cb_t *cb);

#endif
