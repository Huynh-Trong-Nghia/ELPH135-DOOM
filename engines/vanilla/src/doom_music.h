// doom_music.h - MUS sequencer + FM synth (see doom_music.c)
#ifndef DOOM_MUSIC_H
#define DOOM_MUSIC_H
void DM_Init(unsigned rate);                                   // output rate in Hz
int  DM_SetGenmidi(const unsigned char *lump, unsigned len);   // the GENMIDI lump (patches); 1 = valid
int  DM_Play(const unsigned char *mus, unsigned len, int looping);   // 1 = playing
void DM_Stop(void);
void DM_Pause(int paused);
void DM_SetVolume(int v127);                                   // DOOM music volume 0..127 (menu max = 120)
void DM_SetLight(int on);                                      // performance menu: 1 = 5 FM voices instead of 9
void DM_SetUserGain(int g256);                                 // launcher menu music level, 0..256 (0 = music off)
int  DM_IsPlaying(void);                                       // song loaded and not finished
int  DM_Active(void);                                          // producing sound right now (playing, unpaused, volume > 0)
void DM_Render(int *acc, unsigned n);                          // ADD n mono s16-range samples into acc[]
#endif
