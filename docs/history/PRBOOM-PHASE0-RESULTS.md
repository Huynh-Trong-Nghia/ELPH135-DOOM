# PrBoom port - phase 0 (feasibility on a PC; nothing for the camera yet)

Measured with `phase0/build-phase0.sh` (PrBoom 2.5.0, software renderer, fake platform, DOOM2.WAD, MAP01). **64-bit PC numbers: the 32-bit ARM numbers should be 10-25 % lower** (pointers are half the size);
that correction is an estimate, not a measurement (the sandbox has no 32-bit libc).

| | heap peak | not purgeable (static + level) | purgeable cache |
|---|---|---|---|
| DOOM2 plain | 3.4 MB | 2.2 MB | 0.5 MB |
| Batman Doom | 5.5 MB | | |
| BTSX E1 (a+b) | 8.5 MB | 5.9 MB | 1.8 MB |
| BTSX E2 (a+b) | 7.7 MB | 5.5 MB | 1.4 MB |

Hard cap test (BTSX E1, engine purges its cache when malloc fails): runs at a 7000 KB cap (27 000 allocations = the cache is re-read from the card all the time), fails at 6500 KB.
Static size (-Os, x86-64): PrBoom 2.5.0 text 534 KB data 154 KB bss 360 KB. PrBoom+ 2.5.1.5: text 612 KB data 152 KB bss 374 KB (+ Col2RGB8 65 KB, RGB32k 32 KB tables) and it is built on SDL2 types
(SDL_Window, SDL_Surface formats, threads for video capture ...): a much bigger port for no MBF gain (2.5.1.5 has no MBF21).
Decision: **PrBoom 2.5.0**. Camera arena today: 7408 KB with the vanilla blob; a Boom blob would be roughly 0.5 MB larger, so about 6.9 MB: BTSX E1 fits with little room, so cache thrash must be handled.
