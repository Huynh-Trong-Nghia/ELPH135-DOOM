# Documentation index

| I want to ... | Read |
|---|---|
| install and build everything | [INSTALL.md](INSTALL.md) · tiếng Việt: [vi/CAI-DAT.md](vi/CAI-DAT.md) |
| play: controls, menus, keyboard, saves, WADs | [PLAYING.md](PLAYING.md) · [vi/HUONG-DAN-CHOI.md](vi/HUONG-DAN-CHOI.md) |
| port it to another camera model | [PORTING.md](PORTING.md) · [vi/HUONG-DAN-PORT.md](vi/HUONG-DAN-PORT.md) · the technique story: [PORTING-TECHNIQUE.md](PORTING-TECHNIQUE.md) |
| fix a crash / an error message / a build error | [TROUBLESHOOTING.md](TROUBLESHOOTING.md) |
| understand how it works | [ARCHITECTURE.md](ARCHITECTURE.md) |
| know what is verified and what is not | [LIMITATIONS.md](LIMITATIONS.md) |
| what the public beta contains, and what does not work yet | [../RELEASE-NOTES-v0.9.0-beta.md](../RELEASE-NOTES-v0.9.0-beta.md) |
| videos of the game running on the camera (YouTube links) | [media/README.md](media/README.md) |
| publish or contribute | [PUBLISHING-CHECKLIST.md](PUBLISHING-CHECKLIST.md) · [../CONTRIBUTING.md](../CONTRIBUTING.md) · [../CHANGELOG.md](../CHANGELOG.md) · [../CREDITS.md](../CREDITS.md) |

## Reference (`reference/`)
| | |
|---|---|
| [PAUSE-MENU.md](reference/PAUSE-MENU.md) | pause menu, Settings (incl. RAM for DOOM and Yield CPU to chdkptp), remapping, hold times, sound levels |
| [PTP-MAILBOX.md](reference/PTP-MAILBOX.md) | the RAM mailbox a PC (chdkptp) uses to press keys and watch the game while it runs; needs *Settings -> Yield CPU to chdkptp*; PC side in [`../tools/elph135-bridge`](../tools/elph135-bridge/README.md) |
| [KEYBOARD.md](reference/KEYBOARD.md) | on-screen keyboard: layout, keys sent, drawing |
| [MPU-GUARD.md](reference/MPU-GUARD.md) | CPU fault trap and MPU guard page: how they work, self-tests |
| [RAMMAP.md](reference/RAMMAP.md) | RAM MAP tool (scan, canaries, diff scan, range arming) and what its measurements showed |
| [HARDWARE.md](reference/HARDWARE.md) | what the firmware says about the chips, the MPU map, register blocks, Canon's memory pools and fixed buffers, the 84-slot file table, tasks and stacks, caches, what a CHDK module may call |
| [AUDIO.md](reference/AUDIO.md) | the audio path (Canon's driver, mixer, music) |
| [AUDIO-DRIVER-VERSIONING.md](reference/AUDIO-DRIVER-VERSIONING.md) | policy for the versioned Canon audio driver headers (`elph135_audio_vN.h`); Vietnamese |

## History (`history/`)
Development log (rounds 1-16), bug write-ups, [the file-handle leak and the crash after leaving the launcher (fixed)](history/EXIT-CRASH-AND-FILE-HANDLES.md), the first bring-up notes of the vanilla engine, the exit/WAD fixes, audio work in progress, the PrBoom feasibility experiments, and the early patches against doomgeneric (`history/vanilla/patches/`, old paths).
They record how things were found; where they disagree with the guides above, the guides are right.
