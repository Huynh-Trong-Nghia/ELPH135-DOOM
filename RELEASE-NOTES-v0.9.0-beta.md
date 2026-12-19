# DOOM Project ELPH 135 - v0.9.0-beta (public beta)

> **This is a beta, published as it is.** The core works and large parts were seen working on a real Canon ELPH 135, but the project has known bugs, an unfinished look, and features that were never tried on a camera. Read *What to expect* before you install anything. Use a spare SD card.

**Maintainer, camera owner and tester:** Huỳnh Trọng Nghĩa. **Copyright (C) 2026 Huỳnh Trọng Nghĩa and contributors.** Open source under GPL-2.0-only. **Target:** Canon IXUS 145 / PowerShot ELPH 135, firmware **1.00c**, with [CHDK](https://chdk.fandom.com/wiki/CHDK). **No other camera is supported.** **No game WADs are included** (no DOOM / DOOM II / Freedoom IWAD, no PWADs): bring your own. The only `.WAD` file shipped is **`PRBOOM.WAD`**, the Boom engine's own GPL data file - it is not a game.

## What this is
DOOM, DOOM II and community WADs running **on the camera itself**: live-view screen, the camera's buttons, its speaker, an on-screen keyboard. Two engines behind one CHDK launcher:
* **Vanilla DOOM** (doomgeneric) - `DOOM.BIN`;
* **Boom / MBF** (PrBoom 2.5.0, patched) - `DOOMBOOM.BIN`.

Plus, **optional and not needed to play**: a RAM MAP tool for developers (`ramtest.flt`), a PC-side web bridge (remote keys and live video through `chdkptp`), PC test suites, and a lot of reverse-engineering notes on this camera's firmware.

## Verified on the camera (CAM)
Everything below was seen working on a real ELPH 135 (details and caveats: [docs/LIMITATIONS.md](docs/LIMITATIONS.md)):
* launcher, front-end menu, file choice; vanilla engine (DOOM / DOOM II, saves); Boom engine (loads DOOM II in about 1 s, plays);
* sound effects and music on both engines;
* DEHACKED on both engines; up to 4 PWADs (a fifth is refused with a message); saves per WAD set on both engines;
* pause menu, Settings, on-screen keyboard, remappable keys, next / previous weapon (both engines), cheats menu, the ALT button;
* autosave in hidden slots and *Load autosave* (both engines);
* CPU fault trap (caught real crashes), MPU guard page (works, not a guarantee), `DOOMTRAP.TEST`;
* RAM MAP tool; the private 64 KB engine stack (fixed a real crash after leaving the launcher); Quit Game on the Boom engine;
* the PTP mailbox (remote keys, key events, 8-bit video snapshot) and the web bridge with live video: **every feature was tried on the camera and works**; the **video transfer performance was not benchmarked** (see *Videos*);
* menu rows that do not apply to the running engine are drawn dim (*Detail* on Boom, *RAM for DOOM* on vanilla) - both engines, text readable.

## Videos
Demo videos of the game running on the camera, hosted on YouTube (not part of the release files): [Playing DOOM II on the Camera Canon Powershot ELPH 135](https://youtube.com/shorts/863WJGSsSmQ) and [TestMBX – PTP Mailbox & Web Bridge Demo](https://youtu.be/uaXrbCgpZPU) (DOOM running directly on the camera, its picture sent over USB PTP to a computer and shown in a web browser); notes in [docs/media/README.md](docs/media/README.md). In the maintainer's local copy of the TestMBX recording the bridge page's status line reads about 33 fps for the game and about 10 fps for the video stream - **a single reading in one recording, not a benchmark**: no systematic measurement of the video frame rate, latency or load was made, and it was only tried with *Yield CPU to chdkptp* ON. The videos show DOOM game content (c) id Software; no game WAD is included.

## What to expect (known problems and rough edges)
* **It is a beta.** Not everything is stable; crashes and odd behaviour are possible. The camera can crash and need a battery pull.
* **After a game, photos can show `Incompatible JPEG`** until you switch the camera off and on. Harmless (files are untouched), likelier with a high *RAM for DOOM*. **Keep the default 8 MB** unless a WAD really needs more; a small chance remains that large values affect the card in a way nobody has foreseen.
* **The on-screen keyboard cuts the frame rate by more than 60 %** while it is open (probably the CPU time spent drawing it; not measured).
* **ALT button:** ignored while the launcher is starting the engine and loading the IWAD; in the front-end menu it leaves without the `DOOM EXITED` message.
* **Cheats menu:** a PWAD that changes the cheat codes can make the menu entries stop working (type the code on the on-screen keyboard).
* **PC web bridge:** it works only while **Settings -> Yield CPU to chdkptp** is **ON**. That switch is **OFF by default** because the short sleeps it adds **can lower the game's frame rate**; turn it OFF again when you are not using the bridge (`chdkptp` and the bridge are not included).
* **Launcher, menus and layout are not polished** (clock / date / battery layout, texts, colours). Function first.
* **Boom engine:** memory is tight (about 7.3 MB arena); no low-detail mode, no frame skip; MIDI music lumps stay silent; not every PWAD works. GZDoom / ZDoom mods do not run at all.
* **Sound:** an FM approximation of DOOM's music, not an OPL emulator; first sound may stall a moment.
* **Not tried on a camera** (or only partly): see the **NOT VERIFIED** rows in [docs/LIMITATIONS.md](docs/LIMITATIONS.md) - for example that the firmware's file table never fills up after very many games, the vanilla engine's behaviour under every WAD, and a proper benchmark of the bridge's video (frame rate, latency, effect on the game).
* **Code and documentation are still being finished.** Some comments and older notes in `docs/history/` are partly Vietnamese or out of date; the guides, `LIMITATIONS.md` and `CHANGELOG.md` are the reference.

## Safety and legal
* **Maintainer's request (not a licence condition):** please use and share it **non-commercially**. GPL-2.0 itself does not forbid commercial use, but whoever distributes binaries must also provide the matching source.
* **Unofficial, no warranty (GPL-2.0).** You use it at your own risk, on your own camera. The code runs from RAM and by design does not write to the camera's flash memory (this was **not formally audited**); CHDK itself has its own risks.
* **Use a spare SD card** and keep your photos backed up.
* **No game WADs, no game asset files, no Canon firmware** are included or may be shared (the one `.WAD` shipped is `PRBOOM.WAD`, the Boom engine's own GPL data file). The repository's README shows a few small **photos of the camera running DOOM II and Ultimate DOOM** (maintainer's decision; they show game content (c) id Software and will be removed if a rights holder asks); the release itself carries only the binaries and checksums. DOOM is a trademark of id Software / ZeniMax; Canon, ELPH, IXUS, DryOS are trademarks of their owners; this project is not affiliated with them or with CHDK ([CREDITS.md](CREDITS.md)).
* Binaries come with the matching source: this repository at the tag `v0.9.0-beta`.

## Install in short
1. A CHDK build for `ixus145_elph135` (fw 100c) on your card, with game modules. **Tested on the camera with CHDK 1.6.1 and CHDK 1.7.0 (beta).**
2. Copy **`doom.flt`** to `A/CHDK/MODULES/` and **`DOOM.BIN`** (the vanilla engine) to the card root.
3. *Optional, for the Boom engine:* also copy **`DOOMBOOM.BIN`** and **`PRBOOM.WAD`** (the engine's own data file, from `releases/v0.9.0-beta/`) to the card root.
4. Put **your own** game files on the card: an IWAD (`DOOM.WAD`, `DOOM2.WAD`, ...) and, if you like, PWADs (up to 4) - none is included.
5. Playback (a still photo) -> ALT -> *Games* -> **DOOM**.

**`ramtest.flt` is optional and for developers.** It is the **RAM MAP** module: it maps which parts of the camera's RAM look unused and shows which change while you use the camera. **Normal users do not need to install it** and the game does not use it. If you do install it (`A/CHDK/MODULES/`), start with its read-only items: its two *Arm* items **write RAM** (with a backup) - see [docs/reference/RAMMAP.md](docs/reference/RAMMAP.md).

**Optional - PC web bridge (`tools/elph135-bridge/`).** To control the game from a PC or phone you need `chdkptp` (not included; tested with r1528) **and** **Settings -> Yield CPU to chdkptp -> ON** in the game's pause menu. It is **OFF by default** and **may reduce the frame rate**: turning it ON shows a warning and asks for confirmation; turn it OFF again afterwards. Without it the bridge cannot talk to the camera while a game runs. See [tools/elph135-bridge/README.md](tools/elph135-bridge/README.md).

Full guides: [INSTALL](docs/INSTALL.md) (Vietnamese: [CAI-DAT](docs/vi/CAI-DAT.md)), [PLAYING](docs/PLAYING.md) ([HUONG-DAN-CHOI](docs/vi/HUONG-DAN-CHOI.md)), [TROUBLESHOOTING](docs/TROUBLESHOOTING.md).
**Important:** `doom.flt` must be built against a CHDK tree compatible with your CHDK build. The prebuilt files below were built against: CHDK trunk **SVN revision r6358** (`https://tools.assembla.com/svn/chdk/trunk/`, read-only guest access), xPack GCC 11.3.1-1.1. If your CHDK differs, build `doom.flt` yourself ([INSTALL](docs/INSTALL.md)). Rebuild **all three** (`doom.flt`, `DOOM.BIN`, `DOOMBOOM.BIN`) together; they share ABI v11.

## Release assets
The same files are in the repository at [`releases/v0.9.0-beta/`](releases/v0.9.0-beta/README.md) (with `SHA256SUMS`).
| File | What | SHA-256 |
|---|---|---|
| `doom.flt` | the launcher module | `24c2d866b0f30c58a3b8f66b21d9875397b090e36f5f488f6eb5a5d812264527` |
| `ramtest.flt` | RAM MAP module (**optional, for developers**) | `28599ff9b687e5682c5861ece278417095ecdb7a8216bf6b26c0850ad0f477cf` |
| `DOOM.BIN` | vanilla engine | `cda5be807dff41520f59311386b5af30239fb18054f1b6b00aa08a63d2ce0418` |
| `DOOMBOOM.BIN` | Boom engine | `83ed29c15cbeb3c09082040afbbb441ad6faf8b5dd6edb6f6aeb9262f8601d4d` |
| `PRBOOM.WAD` | PrBoom's own data file for the Boom engine (GPL; not a game WAD; also in the repository) | `b431be3ddbd418aadc1cb34acff0f945f2e9cc593498ae0d7fa370844589b314` |
| source | the repository at tag `v0.9.0-beta` | - |

## Help wanted
Test reports from the real camera are the most useful thing: use the issue templates and attach `A/DOOMERR.TXT` / `A/DOOMLAST.TXT`. A bug report should say which release (`v0.9.0-beta`), which engine, and which WAD names (never the WADs).

## Tiếng Việt (tóm tắt)
**Đây là bản Beta công khai, giữ nguyên hiện trạng.** Phần lõi chạy được và nhiều tính năng đã được xác nhận trên máy Canon ELPH 135 thật, nhưng vẫn còn lỗi, giao diện chưa hoàn thiện, và một số tính năng chưa thử đầy đủ trên máy. Chủ dự án / người test máy: **Huỳnh Trọng Nghĩa**. Mã nguồn mở GPL-2.0; đề nghị (không phải điều kiện giấy phép) chỉ dùng **phi thương mại**. Đã thử trên máy với CHDK **1.6.1** và **1.7.0 (beta)**. Chỉ hỗ trợ **IXUS 145 / ELPH 135, firmware 1.00c** với CHDK. **Không kèm WAD của game** (chỉ kèm `PRBOOM.WAD`, dữ liệu riêng của engine Boom). Hãy dùng thẻ SD dự phòng; máy có thể treo (rút pin). Sau khi chơi, ảnh có thể báo `Incompatible JPEG` tới khi tắt/bật máy (vô hại); nên giữ *RAM for DOOM* ở mặc định **8 MB**. Bàn phím ảo làm tụt fps hơn 60% khi đang mở. Danh sách đầy đủ phần đã xác nhận và chưa xác nhận: [docs/LIMITATIONS.md](docs/LIMITATIONS.md).
