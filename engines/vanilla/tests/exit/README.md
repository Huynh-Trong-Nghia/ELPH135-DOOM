# Running the real engine on a PC

`host_doom.c` is a harness that runs the **real** doomgeneric engine plus `doomgeneric_chdk.c` on a PC with the camera's allocator (7.6 MB bump arena), a scripted keyboard
(F10 + confirm = Quit Game) and a virtual clock. `host_probe.c` reads engine state (player ammo, a fingerprint of the DEHACKED-sensitive tables). `stub_sscanf.c` is the **old, broken** `sscanf` kept only to
reproduce the DEHACKED bug. Put a WAD in `A/` next to the binary (`A/DOOM2.WAD`, `A/DOOMPWAD.CFG`, ...).

```
DG=engines/vanilla/build/doomgeneric/doomgeneric        # after build-blob.sh / fetch-doomgeneric.sh
FILES=$(ls $DG/*.c | grep -vE "doomgeneric_(xlib|sdl|sosox?|emscripten|fb|kitty|curses|allegro|linuxvt|win)\.c|i_allegro|i_sdl|chdk_syscalls|doom_printf|doom_scanf|doom_audio|doom_music|doomgeneric_chdk")
gcc -g -O1 -w -std=gnu11 -fcommon -fno-strict-aliasing -DNORMALUNIX -DCMAP256 -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 \
    -Dsscanf=__isoc99_sscanf -Dvsscanf=__isoc99_vsscanf -Iengines/vanilla/src -I$DG -Wl,--wrap=exit -Wl,--defsym=__bss_end=__bss_start \
    host_doom.c host_probe.c engines/vanilla/src/doom_scanf.c engines/vanilla/src/doomgeneric_chdk.c $FILES -o hd -lm
```

(`-Dsscanf=__isoc99_sscanf`: glibc routes `sscanf` through that symbol, so the blob's `doom_scanf.c` takes its place. Swap `doom_scanf.c` for `stub_sscanf.c` to reproduce the old bug.)

## host_torture.c (new)
Same harness but with the REAL `doom_audio.c`/`doom_music.c`, the system malloc (so ASAN/UBSAN work) and a "torture" hook that starts every sound effect and cycles
through every music lump while the game runs. Build like above, add `src/doom_audio.c src/doom_music.c src/w_merge.c`, `-DFEATURE_SOUND -fsanitize=address,undefined`,
an empty `SDL_mixer.h` in a stub dir, and define FEATURE_WAD_MERGE in doomfeatures.h. Env: SEL_IWAD, SEL_PWAD, SEL_PWAD2, SEL_DEH, FRAMES.
Result with DOOM2.WAD + Batman / BTSX E1 / BTSX E2: 6000 frames each, no ASAN error.
