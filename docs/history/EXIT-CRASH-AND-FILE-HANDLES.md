# Two bugs found while testing for hours on a real camera: file handles that run out, and a crash right after leaving DOOM

*Tóm tắt (tiếng Việt):* (1) Sau nhiều ván trong một lần bật máy, DOOM rồi cả Canon không mở được file nào: engine bỏ lại 4-5 file mở mỗi ván, bảng file của firmware chỉ có 84 ô dùng chung. Đã sửa (launcher đóng mọi handle engine bỏ sót) và đã thấy số handle bỏ sót trong log trên máy thật; hiệu quả sau nhiều ván chưa kiểm chứng. (2) Một số WAD Boom (10X10, Back To Saturn X) làm máy **sập ngay khi thoát launcher** (task `CtrlSrv` của Canon nhảy tới con trỏ rác); WAD vanilla (ZOMBIE, DOOM 4 Vanilla) thì không. **Nguyên nhân đã tìm ra (xem mục 3).** Giả thuyết là tràn stack của engine: **đã được xác nhận trên máy** (engine dùng 9312 byte, hơn 8192 byte stack của task CHDK); chạy engine trên stack riêng 64 KB thì hết sập khi thoát launcher (xem mục 3).

Status of this page: **(1) fixed in the launcher, long-run effect not yet verified on a camera. (2) FIXED - the stack hypothesis was right (see "3. Resolution" at the end).** Guides win over this page where they disagree. Everything here is the ELPH 135, firmware 1.00c.

## 1. File handles run out

**Symptom.** After many games in one power-on: DOOM cannot read or write any file (the background falls back to the default although `DOOMBG.BIN` worked before); after leaving, CHDK cannot open any module, the firmware shows only a few photos and then "cannot display", and the power button does nothing (battery out). Rare with the vanilla engine, frequent since the Boom engine.

**Cause (evidence).**
* The firmware has **one table of 84 file slots** for everybody (the allocator behind `open()` scans 84 entries; the ROM was decoded by hand, [../reference/HARDWARE.md](../reference/HARDWARE.md)).
* The engines open their WADs through the launcher's `cb_open` and keep them open for the whole game. Leaving, normally or through `exit()` / `I_Error` + `longjmp`, never closes them: nothing in `doom_main` / `pb_main` does.
* The first log of the fixed launcher on the camera: `leftover handles closed / max open / untracked / result = 5 6 0`, and `4 5 0` in every later run: **4 to 5 handles left open per game** (Boom engine). About 16 games take the table over, which matches "after many games".
* Smaller leak found on the way: `g_row` / `g_row2` of the launcher were `malloc`ed every game and never freed, and `reset_state()` dropped the other two pointers: about 4 KB of CHDK heap per game. The measured largest free block stays constant across a game (`3004 -> 3004` KB), so the heap was not the cause of the symptom.

**Fix** (`launcher/modules/games/doom_runguard.h`, `gui_doom.c`): `cb_open` / `cb_close` remember every handle; when the blob returns, `close_leaked()` closes what is left. `free_scratch()` frees all four buffers on every exit path. Both are covered by `launcher/tests/runguard_test.c` (20 games leaving 4 handles each end with 0 open; the old behaviour would leave 80, the table would be full).
**Diagnostics:** `A/DOOMLAST.TXT` now ends with lines `launcher: blob returned; leftover handles closed / max open / untracked / result = L M U R` and `... CHDK heap largest free block KB before / after = R B A`. **Not verified:** that many games in a row now never exhaust the table.

## 2. A crash right after leaving the launcher (FIXED, see section 3)

**Symptom.** The game exits normally (`result = 0`, the launcher's last lines are in `DOOMLAST.TXT`), then the camera crashes and switches off a moment later; `ROMLOG.LOG` is written to the card.

**Dumps.** Three crashes, all in the Canon task **`CtrlSrv`** (a callback dispatcher with a 7 KB stack, [../reference/HARDWARE.md](../reference/HARDWARE.md)):
| | exception | PC | notes |
|---|---|---|---|
| 1 (26 Nov 03:09) | `0x0C` prefetch abort | `0xB416F2BC` | cpsr garbage |
| 2 (26 Nov 12:15) | `0x04` undefined instruction | `0x0000A654` | first exit after boot, `cachefix=1` |
| 3 (27 Nov 01:35) | `0x0C` prefetch abort | `0xB416F194` | audio off (volume 0); the `DOOMLAST.TXT` of that run says `slice=23MB cachefix=1` |

All three: `sp = 0x00598938`; the value `0x02FD9E30` (blob + 0x39E30) in a register; the pointers `0x0306584C / 0x03065854 / 0x030F5C40 / 0x02FD6224 / 0x030436A0` on the stack - **every pointer-like value lies inside the memory the game itself used** (blob `0x02FA0000-0x0307CE88` + the first 5.8 MB of the arena); and a valid return address `0xFF89A39C` (CtrlSrv's own loop) among them. The same data, at the same places, every time: not random noise.

**Depends on the content, not on the settings.** The WADs 10X10 and Back To Saturn X crash when the launcher is left; ZOMBIE and DOOM 4 Vanilla do not, even after many exits. Size (D4V2 27 MB does not crash, ZOMBIE 6 MB does not, 10X10 19 MB does), map format (all Doom format) and a DEHACKED lump (D4V2 has one) do not separate the two groups; the group that crashes is the one that needs the Boom engine.

**Ruled out by tests on the camera**
* *Canon uses the memory the game overwrites:* an 8 MB range 0x02F00000-0x036FFFFF armed with RAM MAP and **no DOOM**, then photos browsed and zoomed: INTACT, no crash ([../reference/RAMMAP.md](../reference/RAMMAP.md)).
* Sound (volume 0: the codec is never woken; crash 3 had it), and, reported by the tester without a dump being kept: the CPU fault trap (Settings -> OFF), the D-cache fix (`A/DOOMCACHE.OFF`) and the size of the arena (`DOOMRAM.CFG` = 8), each switched off in turn: still crashes.
* The CHDK heap probe (CHDK's `malloc` is a private pool, not Canon's heap). Closing the leaked handles is not the cause either: the tester had seen this crash, rarely, before that change existed.

**Leading hypothesis: the engine overflows the stack it runs on.** The launcher called the blob on the stack of the CHDK task it happens to run in (`SpyTask`, `0x2000` bytes) and the real depth was never measured (`stack_max` in `DOOMLAST.TXT` is sampled at a few shallow places only). PrBoom has big frames (`lprintf` 2 KB, `R_DrawSprite` 2.5 KB, several `PATH_MAX` buffers) and its depth depends on the content (DEHACKED parsing, map features). `CtrlSrv`'s stack is tiny and almost empty while it waits; an overflow into it overwrites its saved context, and when it runs again (the first message after the game ends) it loads a garbage PC and cpsr: exactly the three exceptions, with registers that hold the game's own data.
*Not proven*: that `CtrlSrv`'s stack really lies next to the one the game runs on, and that the stack really overflows.

**Mitigation / measurement in the launcher.** The engine now runs on a **private 64 KB stack** taken from the top of the arena (`call_on_stack`, an ARM trampoline in `gui_doom.c`). It is painted with `0xA5A5A5A5` before the run and measured after: `launcher: engine stack: size / deepest use in bytes (-1 = not measured) / private stack on = 65536 N 1`. `A/DOOMSTK.OFF` restores the old behaviour for an A/B test.
* gone **and** `N` > 8192: the overflow is confirmed. * still crashes **and** `N` small (under ~6000): refuted. * `N` near 65536: the engine needs more. The trampoline has not run on a camera yet (if the camera hangs at launch: `A/DOOMSTK.OFF`).

**If the stack is not it** - next experiments, cheapest first: launch a blob that returns at once and leave the launcher (is the exit path alone enough?); the same with the Boom blob but no WAD loaded; a Diff scan of the first 16 MB around a game to see what the game writes into Canon's own data; check whether anything the engine or the launcher registers with Canon (timers, callbacks, audio) survives the exit.

**Dead ends worth remembering.** The D-cache theory (stale or dirty DOOM lines served to Canon after the exit) was plausible - CHDK's `dcache_clean_all()` only cleans - and the clean + invalidate fix is in, but the crash does not depend on it. The pointers in the dumps made "Canon uses this memory" look likely; the RAM MAP test above shows it does not.

**What to send for a new crash:** `ROMLOG.LOG`, `A/DOOMLAST.TXT` (the `launcher:` lines), `A/DOOMERR.TXT` (last block), which engine, the WAD names. Compare registers and stack with the table above: the same `sp` and the same blob pointers mean the same mechanism.

## 3. Resolution (2026-12): the stack overflow was real
The launcher's private stack ran on a camera with Back To Saturn X (a WAD from the group that crashed). The end of `A/DOOMLAST.TXT`:
```
menu 0 0 arena_used=5808K free=34096K peak=5808K stack_max=336 t=285850
launcher: blob returned; leftover handles closed / max open / untracked / result = 5 6 0
launcher: result / CHDK heap largest free block KB before / after = 0 2796 2796
launcher: engine stack: size / deepest use in bytes (-1 = not measured) / private stack on = 65536 9312 1
launcher: layout raw=02f95130 blob=02fa0000 blob_end=0307cdd8 arena=0307cdd8-05775000 audio=05785000 slice=40MB cachefix=1 modcode=002b51a5 heapblk=00282380 stk=05775000-05785000
```
* **`deepest use = 9312` > 8192.** The CHDK task the engine used to run on (`SpyTask`) has an 8 KB stack, so this WAD *would* have run past its end by about 1.1 KB. Past the end of that stack lies the stack of another Canon task; `CtrlSrv`'s saved context was being overwritten, and it crashed the first time it ran after the game ended - the three dumps in section 2.
* With the 64 KB private stack the engine used 14 % of it, the launcher got control back normally (`result = 0`) and, as reported by the tester, **the camera no longer crashes when the launcher is left**.
* Nothing else changed in that run's numbers: the leaked handles are closed (5), the CHDK heap is the same before and after (`2796 -> 2796` KB). The sampled `stack_max=336` of the engine's own log shows why the problem was invisible before: it samples only shallow places.
* The run also had `slice=40MB` (`DOOMRAM.CFG` = 40): see the `Incompatible JPEG` quirk in [../LIMITATIONS.md](../LIMITATIONS.md), a *different*, harmless effect that appeared with this setting.
* What is **not** shown: other WADs of the earlier crash list were not re-run in that session; long-run behaviour over many games is not measured.
Lesson, also in [../ARCHITECTURE.md](../ARCHITECTURE.md): never run an engine on a stack of unknown size; measure it. The dead ends listed above (D-cache, sound, arena size, Canon using the memory) were all consistent with a stack overflow into a neighbouring task.
