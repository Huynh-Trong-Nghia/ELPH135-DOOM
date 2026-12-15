# CPU fault trap and MPU guard page - the safety net

Two switches in **pause menu -> Settings** (stored in `A/DOOMSYS.CFG`, applied when DOOM starts; both engines):

| Switch | Default | What it does |
|---|---|---|
| **CPU fault trap** | ON | a crash (undefined instruction, prefetch or data abort) inside the game becomes an error screen `DOOM crashed: <kind> at PC=... ADDR=... INSN=...` and you are back in the launcher menu, instead of a DryOS panic and a reboot |
| **MPU guard** | OFF | one 4 KB "no access" page next to the game's memory turns a silent overrun into an immediate, located data abort (needs the trap) |

**Status:** the trap caught real crashes on the camera (the PrBoom bring-up). The guard page was switched on successfully on the camera (`MPU guard: ON (top of arena) 4 KB at 0x03784000`); that it catches a real overrun has not been shown yet - use the self-test below.
Leave the trap ON. Turn it OFF only to prove it is working (see *Self-tests*) or when porting to a firmware where it cannot install. If the trap is OFF the guard cannot work (the menu row says `(needs trap)`).

## The CPU fault trap (`engines/vanilla/src/doom_trap.c`, shared by both engines)
It replaces Canon's three fault handlers (undefined, prefetch abort, data abort) while the game loop runs and puts them back on every exit path. The handler recovers only when the fault came from the game task (SVC mode, stack pointer near `doom_main`'s stack): anything else is passed on to Canon's own handler.
The message names the faulting `PC`, the `INSN` and, for data aborts, the reconstructed `ADDR` (the ARM946E-S has no fault-address register; the trap decodes LDR/STR/LDRH/LDRSB/LDM and recomputes base +/- offset from the saved registers). `[MPU GUARD PAGE HIT]` is added when ADDR lies in the guard page.
It installs only when the vector table has exactly the layout it expects (`CANON_*_H`, `VEC_INSN` in the file) - on another firmware it logs `not installed (unknown vector layout)` and does nothing. How to read a crash: [../TROUBLESHOOTING.md](../TROUBLESHOOTING.md).

## The MPU guard page
Written from the firmware dump of `PRIMARY_ixus145_100c.BIN`.

## What the firmware tells us (PRIMARY_ixus145_100c.BIN, base 0xFF810000)
The ARM946E-S has a Memory Protection Unit with 8 regions (CP15 c6). Canon programs them at FF820030..FF820084 (the RomStarter copy at FF81066C also sets region 6):

| region | value | meaning |
|---|---|---|
| 0 | 0x3D | 0x00000000, 2 GB, background = NO access |
| 1 | 0xC000002F | 0xC0000000, 16 MB |
| 2 | 0x35 | 0x00000000, 128 MB = RAM, full access |
| 3 | 0x40000035 | 0x40000000, 128 MB (uncached alias of RAM) |
| 4 | 0x80000017 | 0x80000000, 4 KB (TCM) |
| 5 | 0xFF80002D | 0xFF800000, 8 MB = ROM |
| 6 | 0x000F8019 | 8 KB at 0xF8000 (RomStarter only) |
| 7 | **never written** | free |

Permissions (c5 extended, data and instruction): 0x3333330 = region 0 and 7 no access, 1..6 full. A scan of all 8 MB of the BIN finds no other MCR/MRC to c6, so **region 7 is free**, and a higher region number wins over a lower one, so it can punch a hole into the RAM region 2.

## What it does
One 4 KB page (the MPU minimum) is set to "no access" for data and instruction in memory that belongs to DOOM:
* **TOP of arena** - the last 4 KB of the arena. A heap/zone overrun past the end of the arena (it would silently overwrite the audio buffer / whatever Canon keeps above the raw buffer) raises a DATA ABORT on the first byte.
* **after .bss** (LOW) - the first 4 KB-aligned page after the blob's .bss. Catches a runaway write off the end of the last .bss array, and a heap underrun from the first block.

The abort goes through the existing CPU fault trap: "DOOM crashed: data abort at PC=XXXXXXXX ADDR=YYYYYYYY INSN=ZZZZZZZZ [MPU GUARD PAGE HIT]", back to the launcher. The ARM946E-S has no fault-address register, so ADDR is reconstructed by decoding the faulting load/store (LDR/STR/LDRH/LDRSB/LDM/STM) from the saved registers (r0-r12 and the task's sp; if the base register is the task's lr the address shows ????????). `[MPU GUARD PAGE HIT]` appears when ADDR lies inside the guard page. The PC is the other clue:
`arm-none-eabi-addr2line -f -e engines/prboom/build/obj/doomboom.elf XXXXXXXX` (vanilla blob: its own .elf in the build folder).

The arena is shrunk by the guard before the allocator initialises (`mpu_guard_plan`, 4..8 KB), so the page is never handed out. `trap_remove()` (every exit path) switches region 7 off and restores its permission nibble before the memory goes back to Canon.

## Safety checks before it turns on
CPU fault trap installed - MPU enabled (c1 bit 0) - region 2 still reads back 0x35 - region 7 still disabled - guard inside the first 128 MB - region 7 reads back what was written (otherwise everything is rolled back). The log line says what happened: `MPU guard: ON (top of arena) 4 KB at 0x........` or `MPU guard: not enabled (reason)`.

## Self-test
Set *Settings -> MPU guard* to TOP (or LOW) AND put an empty `A/DOOMGUARD.TEST` on the card, then start a game: the blob writes one word into the guard page. Expected: "DOOM crashed: data abort at PC=...". If the game just runs, the guard was not active (read the `MPU guard:` line). Delete `DOOMGUARD.TEST` afterwards.

## Limits (be realistic)
* Only ONE 4 KB page: it guards a boundary, not individual heap blocks (that needs canaries in the allocator).
* It cannot guard the task stack (DryOS owns it) or the blob's code (one region only; a read-only code region would also need c2/c3 cache bits for region 7, otherwise the code becomes uncached and slow).
* DMA bypasses the MPU.
* Both engines share `doom_trap.c`, so rebuild BOTH `DOOM.BIN` and `DOOMBOOM.BIN`. The launcher (`doom.flt`) is unchanged.

## Self-tests (delete the marker files afterwards)
| File on the card | Expected result |
|---|---|
| `A/DOOMTRAP.TEST` | the blob executes an undefined instruction (vanilla: at start-up, PrBoom: about 3 s into a level): `DOOM crashed: undefined instruction at PC=...` and the launcher menu. With *CPU fault trap: OFF* the same test crashes the camera - that is the proof that the trap works. |
| `A/DOOMGUARD.TEST` + *MPU guard* TOP or LOW | `DOOM crashed: data abort at PC=... ADDR=<guard page> ... [MPU GUARD PAGE HIT]` |
