# PTP mailbox (launcher), protocol version 2

> **Status:** written with Claude's assistance (phase A: keys, events, video snapshot). **Verified on the camera**: remote keys, events and the 8-bit video snapshot all work, and so does the web bridge with live video (it needs *Settings -> Yield CPU to chdkptp* ON, OFF by default); **the video throughput was not benchmarked** ([../../tools/elph135-bridge](../../tools/elph135-bridge/README.md)); the PC tests (fake memory, simulator) remain. The mailbox itself does not change the ABI (`doom_chdk_abi.h`; the ABI is v11 because of the autosave fields).

A 4 KB block of RAM at a fixed address that a PTP host (chdkptp on a PC; an ESP32-S3 host is only a future idea - nothing built or tested here uses one) reads and writes with CHDK's
`GetMemory` / `SetMemory` while the game runs. The engines are not involved: the launcher turns the host's commands into ordinary
DOOM key events inside the key callback (`mbx_getkey` in `gui_doom.c`, which calls the unchanged `dmn_getkey` first).

* Address: `0x02F9F000` (= `BLOB_ADDR - 0x1000`), inside the idle Canon raw buffer, in the unused gap below the blob.
  The launcher touches it only through the uncached alias `0x42F9F000`; the host uses `0x02F9F000` in PTP (same RAM, Canon's DMA ignores the cache).
* Created just before the jump into the engine (after the cache flush), cleared (magic = 0) when the engine returns.
  `A/DOOMMBX.OFF` (any content) disables it.
* Needs the PTP task to get CPU time: switch on **pause menu -> Settings -> Yield CPU to chdkptp** (it asks first and writes `A/DOOMYIELD.CFG` = 1 ms: a sleep after every frame). **The default is OFF** (`0`): the mailbox then exists but a PTP host starves as soon as the game loop runs, and the bridge reports `no reply from chdkptp`. The sleeps cost frame rate, see the warning in [../PLAYING.md](../PLAYING.md).
* Cost while a game runs (yield = 1): about one PTP command per game frame (12-19 ms each), 1.3 MB/s.
  Version 2 is built around that: an exchange is ONE write (commands) + ONE read (header + events).

## Layout (32-bit little-endian words)

| word | name | writer | meaning |
|---|---|---|---|
| 0 | magic | launcher | `0x58424D44` ("DMBX"); written last at start, 0 after the engine returned |
| 1 | version | launcher | 2 |
| 2 | size | launcher | 4096 |
| 3 | frames | launcher | +1 per game frame (key-poll cycle): heartbeat |
| 4 | ticks | launcher | game clock in ms |
| 5 | flags | launcher | bit0 engine running, bit1 the host lapped the command ring and commands were lost, bit2 the engine's frame was larger than the video buffer (video off) |
| 6 | reserved | - | (version 1: command write counter, no longer used) |
| 7 | cmd_rd | launcher | number of commands consumed so far = the acknowledge |
| 8 | pc_hb | host | any change counts as host activity (watchdog) |
| 9 | wdog_ms | host | 0 = off; else all injected keys are released after this many ms without host activity |
| 10 | nkeys | launcher | key events injected so far |
| 11 | evt_wr | launcher | number of events posted so far (free-running) |
| 12 | vid_flags | launcher | bit0 = the video snapshot buffer exists |
| 13 | vid_addr | launcher | PTP address of the snapshot buffer (0 = none) |
| 14 | vid_size | launcher | bytes to read from there in ONE GetMemory (64896) |
| 15 | vid_ms | host | minimum ms between snapshots; 0 = video off (default). The launcher never goes below 30 ms |
| 16 | vid_seq | launcher | sequence number of the last complete snapshot |
| 17 | vid_w | launcher | width of that snapshot |
| 18 | vid_h | launcher | height of that snapshot |
| 32..95 | event ring | launcher | 64 words; event number `n` lives at `32 + (n mod 64)` |
| 128..383 | command ring | host | 256 words; command number `n` lives at `128 + (n mod 256)` |

One `GetMemory(0x02F9F000, 384)` returns the header and the whole event ring (words 0..95).

### Commands (host -> launcher)
Word = `tag << 16 | command`. `tag = 0x8000 | (n & 0x7FFF)` where `n` is the command's number (first command ever = the value of `cmd_rd` at first contact).
The launcher accepts the entry in slot `n mod 256` only when its tag matches the number it waits for, so the host never writes a counter:
write the new words with ONE `SetMemory` (two when the write wraps the end of the ring) and you are done. An empty or stale slot never matches.
The 15-bit tag wraps every 32768 commands; the launcher handles that. If the host writes more than 256 commands ahead of `cmd_rd`, the oldest are lost and flag bit1 is set.
`command` (bits 15..0): bits 7..0 = DOOM key code (`doomkeys.h`: UP 0xAD, DOWN 0xAF, LEFT 0xAC, RIGHT 0xAE, strafe 0xA0/0xA1, USE 0xA2, FIRE 0xA3, ESC 27,
ENTER 13, TAB 9, RUN 0xB6), bit 8 = 1 key down / 0 key up, bit 15 = release every key the host holds down.
A key-up for a key whose key-down was injected in the SAME frame is held back to the next frame (DOOM reads held keys once per tic); `release all` waits the same way.
At most 32 commands are turned into key events per frame. Injected events are ignored while the launcher's own pause menu is open.

### Events (launcher -> host)
Word = `type << 28 | (game clock ms mod 4096) << 16 | payload`. The ring is lossy and the host never acknowledges: if `evt_wr` grew by more than 64 since the last read, the difference minus 64 events were lost.
* type 1: a key the engine received from the launcher (physical keys only, not the host's own injections): bit 8 = down, bits 7..0 = key.
* types 2..14: reserved for phase B (netplay); 15: user.
The launcher writes a slot first and `evt_wr` afterwards, and the header comes before the ring in memory, so a single burst read (ascending addresses) never shows a new `evt_wr` with an old slot.
That ordering is an assumption about Canon's DMA read order; if events ever look stale, read the header twice.

## Video snapshot (watching the game)
While `vid_ms` is non-zero, the launcher's frame callback copies the finished 8-bit frame and the engine's palette into a snapshot buffer (malloc'd once at game start,
written only through the uncached alias, so Canon's DMA sees it and no cache line can overwrite it) at most once per `vid_ms`. Nothing is copied, and no CPU is spent, while `vid_ms` is 0.
The host reads `vid_size` bytes at `vid_addr` with ONE `GetMemory` (about 16 ms in game at the measured 4 MB/s) and keeps the frame only if `seq_a == seq_b != 0`.

| byte offset | content |
|---|---|
| 0 | seq_a (same value as `vid_seq` once the copy is complete) |
| 4, 8 | width, height (at most 64000 pixels, normally 320 x 200) |
| 64 | palette: 256 x (r, g, b), 768 bytes |
| 832 | pixels: width x height palette indices |
| 64832 | seq_b (cleared BEFORE a copy starts, set to the new sequence AFTER it ends) |

A read that overlaps a copy therefore shows `seq_a != seq_b` (or 0) and must be discarded: just read again. If the buffer could not be allocated, `vid_flags` is 0 and `vid_addr` is 0.

Test script for chdkptp r1528: `mbx.lua` (`!mbx.test()`, `!mbx.video_test()`).
