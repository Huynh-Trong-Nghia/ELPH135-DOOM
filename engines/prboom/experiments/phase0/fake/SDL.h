#ifndef FAKE_SDL_H
#define FAKE_SDL_H
#include <time.h>
#include <unistd.h>
typedef unsigned int Uint32; typedef unsigned char Uint8; typedef unsigned short Uint16;
static inline Uint32 SDL_GetTicks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (Uint32)(t.tv_sec * 1000u + t.tv_nsec / 1000000u); }
static inline void SDL_Delay(Uint32 ms) { usleep(ms * 1000); }
#define SDL_Quit() ((void)0)
#endif
