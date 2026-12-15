# Web bridge for the DOOM PTP mailbox (ELPH 135 / IXUS 145)

Vietnamese (full, with WSL notes): [README.vi.md](README.vi.md). This folder lives in `tools/elph135-bridge/` of the DOOM project.

A small local web page that controls DOOM on the camera from a PC keyboard or a phone (same WiFi), and shows the game picture, through the PTP mailbox the launcher keeps while a game runs (protocol version 2, [../../docs/reference/PTP-MAILBOX.md](../../docs/reference/PTP-MAILBOX.md)).

```
browser / phone --HTTP--> bridge.py --stdin/stdout lines--> chdkptp (bridge.lua) --USB/PTP--> camera (DOOM mailbox)
```

> **Status: works on a real camera** (owner's test, with live video): keys, events, 8-bit video snapshot and this web page. Also covered by PC tests with a simulated chdkptp (`py tests/test_bridge.py`). The real video frame rate was not benchmarked.

## Before you start: turn the CPU yield ON (and read the warning)
In the game: **pause menu -> Settings -> Yield CPU to chdkptp -> Yes**. It is **OFF by default** because the short sleeps it adds **can lower the game's frame rate**. Without it Canon's USB/PTP task gets no CPU while the game loop runs and this bridge cannot talk to the camera (`no reply from chdkptp`). Turn it OFF again (Settings, immediate) when you are done. Details: [../../docs/PLAYING.md](../../docs/PLAYING.md).

## Requirements
* Python 3.8+ (standard library only), chdkptp r1528, the camera running CHDK and a launcher with the mailbox (`!mbx.test()` prints `ver=2`; video needs this version's `gui_doom.c`).
* The camera on USB. **Only one program can use the camera**: close other chdkptp windows.

## Run
1. Start a DOOM game on the camera (do not open the pause menu) with the yield ON as above.
2. In this folder: `py bridge.py --chdkptp "C:\path\to\chdkptp.exe"` (or edit `run_bridge.bat`). On WSL use `python3` and the Windows `chdkptp.exe` (see README.vi.md).
3. Open the printed address that contains `?t=...` (the token). Green dot = camera connected, game running; yellow = waiting for a game; red = error.
Controls: touch buttons (multi-touch) or keyboard - arrows move/turn, A/D strafe, Ctrl or F fire, Space use, Shift run, 1-7 weapons, Esc menu, Enter, Tab map. The `video: on/off` button switches the picture.

## Safety
A random token is required for every request (`--no-token` disables it; plain HTTP, home network only). If the page stops talking for 1.5 s the bridge releases all keys; if the bridge itself dies, the launcher's watchdog releases them after 3 s. The pause menu of the game ignores remote keys.

## Options
`--chdkptp PATH`, `--mock` (simulated mailbox, no camera), `--verbose`, `--video-ms N` (default 50, never below 30: smaller = more new frames but a slower game), `--video-poll-ms N` (default 250, status polling while watching). Test it without a camera: `py bridge.py --mock`; `py tests/test_bridge.py`. By hand inside chdkptp: `!dofile('.../bridge.lua')` and `P`, `S 419 163`, `M 50`, `V 0`, `Q`; video speed: `!dofile('.../mbx.lua')`, `!mbx.video_test(33)` (close the bridge first).

## Troubleshooting
| Symptom | Likely cause |
|---|---|
| `cannot start chdkptp` / `chdkptp exited` | wrong `--chdkptp` path, no camera driver, another chdkptp holds the camera |
| yellow dot forever | no game running, pause menu open, an old launcher (mailbox v1), or `A/DOOMMBX.OFF` on the card |
| `no reply from chdkptp within 3 s` | **Settings -> Yield CPU to chdkptp is OFF**, or the camera is busy |
| `wrong or missing token` | open the address that has `?t=...` |
| no picture, `(n/a)` | the launcher could not allocate the 65 KB video buffer, or it is an old launcher without video |
| choppy picture | normal on busy levels; torn frames are discarded automatically |
| phone cannot connect | different WiFi, firewall, or WSL2 networking (README.vi.md) |

## HTTP API (for other front ends)
Every request needs the token (`X-Token` header or `?t=`). `GET /api/status?since=<id>` (state, fps, latencies, held keys, mailbox header, physical-key events); `POST /api/keys` body `{"ev": [[doom_key, 1_down_or_0_up], ...]}` (max 64, in order; `503` if the camera is not ready); `POST /api/release`; `GET /api/frame?after=<id>` (PNG, 8-bit palette, headers `X-Seq`, `X-W`, `X-H`; `204` after 0.4 s without a newer frame; calling it is what switches video on, and 3 s without a call switches it off). DOOM key codes: UP 173, DOWN 175, LEFT 172, RIGHT 174, strafe 160/161, USE 162, FIRE 163, ESC 27, ENTER 13, TAB 9, RUN 182, '1'..'7' = 49..55. The line protocol between `bridge.py` and `bridge.lua` is described at the top of `bridge.lua`.

## Known limits
Latency was **not benchmarked** (an estimate from the design: tens of ms to about 100 ms per key, one PTP command per game frame; the status line in the maintainer's recording shows command times of about 2-29 ms); fine for trying the game, not for fast play. Video: 64,896 bytes per frame in one PTP read; in the maintainer's video the page's status line shows about 10 fps for the video stream and about 33 fps for the game (a single reading, not a benchmark). The picture is shown 4:3.
