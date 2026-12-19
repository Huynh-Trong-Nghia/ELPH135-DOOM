# Videos: the game running on the camera

Two demo videos recorded by the maintainer (Huỳnh Trọng Nghĩa) on his own Canon ELPH 135 and **hosted on YouTube**:

| Video | What it is |
|---|---|
| [Playing DOOM II on the Camera Canon Powershot ELPH 135](https://youtube.com/shorts/863WJGSsSmQ) (YouTube Short) | DOOM II playing on the camera. |
| [TestMBX – PTP Mailbox & Web Bridge Demo](https://youtu.be/uaXrbCgpZPU) (YouTube title: *TestMBX*) | **DOOM runs directly on the Canon ELPH 135**, on the camera's own screen and CPU. The camera is connected **directly by USB to a computer**: the computer reads the gameplay picture from the camera over **USB PTP** (the launcher's RAM mailbox, read with `chdkptp`) and shows it in a **web browser** page, which also sends the key presses back to the game. No other device is in between. |

They are **evidence, not a benchmark**. **They are not stored in this repository or in the release** (rule 1b (d) of `docs/PUBLISHING-CHECKLIST.md`: no video or game photos attached to the release; videos stay on YouTube and are linked here). The links were given by the maintainer; this page was written without being able to open the YouTube pages, so the descriptions above come from the titles and from the maintainer's own words.

**How the demo works, in short:** game on the camera -> the picture is copied into the mailbox (a block of the camera's RAM) -> `chdkptp` on the computer reads it over USB PTP -> `bridge.py` serves it to the browser; keys travel the other way. Details: [../reference/PTP-MAILBOX.md](../reference/PTP-MAILBOX.md), [../../tools/elph135-bridge/README.md](../../tools/elph135-bridge/README.md). It needs *Settings -> Yield CPU to chdkptp* ON.

**What the bridge page's status line says in the maintainer's local copy of the TestMBX recording** (frames at 0:40 and 1:00, read by eye; a single reading, not a measured benchmark): about **33 fps** for the game (frames counted through the mailbox), command latency a few ms to about 30 ms, status poll about 28 ms, and **about 10 fps for the video stream** to the page, with *Yield CPU to chdkptp* ON. Whether the YouTube upload is the same recording was not checked.

Photos of the launcher's menus and of DOOM II / Ultimate DOOM on the camera are in [../images/](../images/README.md) and shown in the README.

## About the content
* The videos show **DOOM game content (c) id Software**. The repository does not contain any game WAD, and the videos are not a way to obtain one. If a rights holder objects, the links will be removed.
* Keep clips short and only show the camera and the screens. Do not upload extracted game assets.

## If you add more videos or photos
1. **Show the camera screen and the PC page together**, so it is clear that the game is running on the camera and not on the PC.
2. **Videos are linked, not stored**: host them (YouTube, for example) and add a row to the table above. Photos follow the rules in [../images/README.md](../images/README.md).
3. **Check for private information** before publishing: browser tabs and bookmarks, the address bar (the bridge URL contains a random access token `?t=...`), notifications, the taskbar, file names, voices or conversations in the audio, reflections, the camera's date/time and location tags (EXIF GPS of photos taken with a phone).
4. **Keep files small**: stills as JPEG about 960 px wide (under 200 KB each); video as H.264 720p, 8-10 MB (`ffmpeg -i in.mp4 -vf scale=1280:-2 -c:v libx264 -preset slow -crf 33 -maxrate 1100k -bufsize 2200k -c:a aac -b:a 48k -ac 1 -movflags +faststart out.mp4`). **Do not commit large videos to git**: they stay in the history forever and slow every clone. Attach them to a Release, or link a video site.
5. Add a row to the table above saying exactly what the file shows, and which release / CHDK version it was recorded with.
