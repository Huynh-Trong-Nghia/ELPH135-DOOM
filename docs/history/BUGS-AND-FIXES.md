# ELPH135 / IXUS145 (fw 100c) — Bug & fix register (audio, DOOM launcher, packaging)

Mục đích: để Claude/dev ở dự án khác (GBC, NES, Doom, AudioTest, dự án mới) **đối chiếu** và làm đúng.
Mỗi mục: Triệu chứng → Nguyên nhân gốc → Cách sửa (code) → Cách kiểm chứng → Áp dụng cho.
Trạng thái: **[CAM]** = đã thấy trên máy thật và đã xác nhận sau khi sửa · **[PC]** = chỉ chạy test PC (firmware giả) ·
**[OPEN]** = chưa biết nguyên nhân. Mọi thứ chưa có nhãn [CAM] thì *chưa* được chứng minh trên máy.

Patch kèm theo (áp dụng bằng `patch -p1` từ thư mục gốc của dự án tương ứng):
| File | Nội dung | Áp lên |
|---|---|---|
| 0001-elph135_audio-fix-false-stall.patch | B1: sửa STALL giả trên header **legacy** `elph135_audio.h` (cho dự án chưa chuyển sang v4) | `AudioTestElph135/` (bản gốc) hoặc bất kỳ bản copy cũ của `elph135_audio.h` |
| 0002-add-elph135_audio_v4.patch | thêm file mới bất biến `modules/games/elph135_audio_v4.h` (B1+B2+B6+B12, driver hiện hành) | `AudioTestElph135/` (hoặc bất kỳ cây nào; là file mới) |
| 0003-audiotest-lower-rates-and-format-scan.patch | B2: rate động + rate thấp + SCAN bảng format | `AudioTestElph135/` |
| 0004-audiotest-host-test-new-scenarios.patch | test PC S12–S15 | `AudioTestElph135/` |
| 0005-tools-check_elph135_audio.patch | `tools/check_elph135_audio.sh` (B6) | `AudioTestElph135/` |
| 0010-doom-all-changes-audio-music-screen-exit.patch | DOOM: âm thanh, nhạc, B3/B4/B5/B7–B11, menu trong game (Remap/Cheats/Sound, MENU.md, B13) | `DoomProjectElph135/` (bản gốc trong PortElph135Project.zip) |

---------------------------------------------------------------------------------------------------
## B1. STALL giả sau ~15 s → driver tự tắt âm thanh  [CAM]
**Triệu chứng.** Log: `STALL: no buffer-complete callback for 4294967276 ms` (≈2^32 ms) cứ ~15 s một lần; DMA lúc đó vẫn
`pacing 100%`. Mỗi lần → teardown + restart (hụt tiếng, giật). 3 lần liên tiếp → `DAG_DEAD` → im lặng cả phiên.
**Nguyên nhân.** `ea_pump()` lấy `now = EA_NOW()` ở đầu rồi refill (chậm khi producer nặng, vd. synth nhạc).
Callback buffer-complete của Canon chạy ở task khác và ghi `t_cb_last` **muộn hơn** `now` đó ⇒ `now - t_cb_last` (unsigned) âm →
wrap thành ~4.29e9 ms ⇒ watchdog tưởng 4 tỉ ms không có callback.
**Quy tắc chung (áp dụng mọi nơi):** không bao giờ trừ unsigned `now - ref` khi `ref` có thể được ghi *sau* khi `now` được lấy.
```c
static unsigned int ea_since(unsigned int now, unsigned int ref) { int d = (int)(now - ref); return d < 0 ? 0u : (unsigned int)d; }
...
now = EA_NOW();                       // lấy lại đồng hồ NGAY trước watchdog (refill ở trên có thể mất lâu)
if (ea_busy_count() > 0 && ea_since(now, ref) > lim) { /* STALL thật */ }
unsigned int since = ea_since(now, ea.cb_buf ? ea.t_cb_last : ea.t_start);   // nhánh drain
```
Cùng loại lỗi đã sửa ở glue DOOM: `dag.osd_t` (OSD "VOL n/5" bị ẩn ngay) và `dag.t_start`.
**Kiểm chứng.** Test PC "slow producer": producer mất 20–50 ms/buffer và callback bắn *trong* refill (host_test S12 trong
AudioTest, S18 trong DOOM). Với header cũ S12 trả `verdict=-6`; sau sửa PASS 60–120 s. Producer rẻ (tone) hầu như không gặp lỗi này.
**Áp dụng.** Mọi bản copy `elph135_audio.h` (AudioTest, DOOM). GBC/NES: không dùng driver này.

## B2. 12000 Hz chỉ phát 2 s thay vì 4 s (24000/48000 đúng)  [OPEN — đã có công cụ chẩn đoán]
**Dữ kiện chắc chắn.** Code producer/driver không có gì riêng cho 12000: `frames=rate/25`, `t.total=rate*secs`, `expect_ms=bufbytes/frame*1000/rate`.
Dữ liệu sinh ra luôn đủ `rate*secs` frame ⇒ **DMA tiêu thụ nhanh gấp đôi** (chỉ lệch ở phần cứng/firmware, không phải do test).
**Chưa biết nguyên nhân** vì chưa có log 12000 Hz + bảng `fmt[0..11]`. Giả thuyết (đều cho ra đúng "2 s"):
- H1: firmware không có xung 12 kHz thật, `set_format(12000,…)` thực chất chạy codec ở 24000.
- H2: bảng format chỉ có 12000 dạng **stereo** (hoặc khớp theo rate bỏ qua ch) ⇒ buffer mono bị đọc như stereo (4 byte/frame): 4 s mono → 2 s, âm cao gấp đôi.
- H3: entry 12000 là 8-bit (bits khác) ⇒ cách đọc byte khác.
**Phân biệt:** nghe cao độ (H1/H2 → 440 Hz thành ~880 Hz) · chạy 12000 với Chan = stereo (nếu đúng 4 s ⇒ H2) · xem log.
**Công cụ đã thêm (AudioTest, patch 0002/0003):**
- Menu **SCAN fw format table**: phát 1 s im lặng qua *từng* entry 16-bit của bảng firmware (đúng rate/bits/ch firmware tự quảng cáo,
  không yêu cầu gì ngoài bảng ⇒ an toàn) và ghi bảng tổng kết: `fmt[i] 12000/16/1: pace 50%, real ~24000 Hz ** NOT AT NOMINAL RATE **`.
- Mọi lần chạy ghi `effective rate the DMA consumed at: ~N Hz` và `duration: X ms of data requested, Y ms measured`, kèm gợi ý khi pace≈50%/200%.
- Danh sách Rate lấy **từ bảng firmware** (động) thay vì cứng 12000/24000/48000. Dòng "Lower rates not in fw table: SHOW" thêm
  8000/11025/16000/22050/32000/44100 (đánh dấu `*UNLISTED*`; firmware có thể từ chối `EA_E_FMT` hoặc chạy sai tốc độ — chỉ thí nghiệm).
**Việc cần từ người dùng:** gửi `A/AUDIOLOG.TXT` sau khi chạy PROBE + SCAN (có `fmt[0..11]` và bảng SUMMARY) và nói cao độ nghe được.
**Hướng xử lý sau khi biết kết quả:** chỉ dùng entry có `real ≈ nominal`. Nếu 12000 không nominal: phát ở rate thật gần nhất (vd. 24000) và
resample bằng phần mềm (DOOM đã làm vậy: nguồn 11025/22050 → mixer 24000, step cố định 16.16) — *đừng* "bù" tốc độ trong producer khi chưa hiểu entry.

## B3. DOOM chỉ hiện nửa màn hình  [CAM]
**Nguyên nhân.** `vid_get_viewport_width()` trả 360 trên máy này; viewport YUV thực rộng **720 px** (stride theo byte). Code vẽ 4 px/6 byte nên chỉ phủ nửa trái.
**Sửa.** `VP_BW = vid_get_viewport_byte_width(); VP_W = (VP_BW / 6) * 4;` (giống launcher GBC). **Áp dụng:** mọi launcher ghi thẳng YUV.

## B4. Log boot đè lên màn hình game  [CAM]
**Nguyên nhân.** Cách cũ ghi 0 vào bộ đệm OSD không có tác dụng (không phải lớp đang hiển thị); `scr_log()` của blob còn vẽ lại sau đó.
**Sửa.** Khung hình đầu tiên: `draw_rectangle(disp_left, 0, disp_left+disp_width-1, height-1, MAKE_COLOR(COLOR_TRANSPARENT, COLOR_TRANSPARENT), RECT_BORDER0|DRAW_FILLED); vid_bitmap_refresh();`
và `scr_log()` thoát ngay khi `g_cleared` (game đang chạy). OSD tạm (VOL) xoá bằng cùng kiểu tô trong suốt.

## B5. Không thoát được DOOM  [CAM]
**Nguyên nhân.** Quit trong menu DOOM chờ phím `Y` (máy không có); `KEY_PRINT` không được ánh xạ trong `kbd.c` của máy (đã grep: không có); `exit_alt()` là phần sót lại từ bản GB nguyên thuỷ; GBC không bao giờ gọi nó (HANDOFF-STATUS.md, mục 4).
**Sửa.** (1) Giữ MENU 1.2 s ⇒ `cb->should_quit` (phải nhả MENU một lần trước khi tính, vì MENU còn đang giữ từ lúc mở game);
(2) trong `DG_GetKey`: nếu `messageToPrint && messageNeedsInput` thì SET/ENTER → `'y'`; (3) sau khi blob trả về: chờ nhả MENU/SET (≤2 s), `free()` buffer,
nền đen + chữ "DOOM Exited…" ghi thẳng YUV (cùng font GBC), rồi `gui_default_kbd_process_menu_btn(); gui_set_need_restore(); vid_bitmap_refresh();` — **không** gọi `exit_alt()`.
Luôn reset biến static khi `*_init()` (module reload không chạy lại initializer).

## B6. `elf2flt: unknown symbol ea_since` / driver dùng chung tên file bị chép đè  [CAM + giải pháp đã kiểm chứng trên PC]
**Nguyên nhân.** Nhiều dự án chép cùng một file `elph135_audio.h` vào cùng `modules/games/`; bản chép sau đè bản kia. Code mới gọi `ea_since()`,
header trong cây là bản cũ ⇒ gcc chỉ cảnh báo "implicit declaration"; CHDK link bằng `-Wl,--allow-shlib-undefined` nên lỗi chỉ lộ ở `elf2flt`.
Cập nhật driver "liên tục" ⇒ mọi dự án chưa kịp đồng bộ đều vỡ build. (Cũng có hệ quả thầm lặng: bản cũ thiếu `EA_MAX_RESTARTS/EA_TICK_DUMP`.)
**Giải pháp** (chi tiết + quy trình phát hành: **COMPAT.md**):
1. Header phát hành **bất biến, có số phiên bản trong tên**: `elph135_audio_v4.h`. Sửa driver = file mới `_v5.h`; các bản sống cạnh nhau, dự án nâng cấp bằng cách đổi một dòng `#include`. Không còn chuyện đè.
2. `$Ogui_xxx.o: CFLAGS += -Werror=implicit-function-declaration` trong `modules/Makefile` ⇒ thiếu hàm = lỗi biên dịch có số dòng.
3. Cờ `ELPH135_AUDIO_VERSION`, `EA_HAS_*` + `#error` rõ ràng khi sai phiên bản; header tự chặn hai phiên bản trong một translation unit.
4. `tools/check_elph135_audio.sh [--int64]` chạy trước khi build (include có file không, hàm client gọi có được định nghĩa không, tên↔version khớp, header legacy, helper 64-bit).
**Kiểm chứng.** 5 tình huống (khoẻ / thiếu header / sự cố gốc / file sửa tay / 64-bit) đều được công cụ báo đúng; Makefile mô phỏng cho thấy cờ chuyển implicit declaration thành lỗi.
**Chưa kiểm chứng:** chưa chạy `make` thật của CHDK (không có toolchain ARM ở đây) — người dùng build lại để xác nhận.

## B7. Hai kênh cùng phát một lump (bắn liên thanh) → dữ liệu bị Z_Malloc thu hồi  [PC]
`W_ReleaseLumpNum` đặt `PU_CACHE`; nếu kênh A kết thúc trong khi kênh B còn đọc cùng lump thì vùng nhớ có thể bị purge. **Sửa:** đếm tham chiếu theo lump
(chỉ release khi kênh cuối cùng dùng lump đó kết thúc) — `da_release()` trong `doom_audio.c`.

## B8. Tiếng "blip" đổi âm lượng bị mất  [PC]
Throttle 1 s ở `da_ensure_stream()` áp cho cả trường hợp *muted* (mức 0) ⇒ vừa chuyển 0→5 trong <1 s thì không có tiếng thử. **Sửa:** chỉ throttle khi start **thất bại** (`r < 0`); `r > 0` (muted) không phạt.

## B9. Các bẫy nền tảng (tránh lặp lại)  [CAM/PC]
- `malloc` của blob là bump allocator, `free()` không làm gì: **không malloc theo từng sound/nốt**; dùng mảng tĩnh.
- ARM946 không hỗ trợ truy cập không căn: đọc lump (MUS header, GENMIDI, DMX) **từng byte**, không cast `short*/int*`.
- `i_sound.c` của doomgeneric `#include <SDL_mixer.h>` khi có `FEATURE_SOUND`: dùng header stub rỗng (`src/stub/SDL_mixer.h`, `-I`) và tự định nghĩa `use_libsamplerate`, `libsamplerate_scale` (m_config.c tham chiếu).
- Phần cứng audio (acquire/semaphore) phải được trả ở **mọi** đường thoát, kể cả `I_Error` (`I_AtExit(fn, 1)`); audio lỗi ⇒ im lặng, không bao giờ treo game.
- Không vẽ/ghi log từ callback của Canon (task khác): chỉ chạm biến `volatile`.
- Thời gian: `get_tick_count()` độ phân giải ~10 ms ⇒ đo CPU chỉ có nghĩa khi cộng dồn (xem dòng `cpu[...]` trong `A/DOOMAUD.TXT`).

## B10. Đóng gói / build  [CAM]
- Zip "overlay" chỉ chứa file đã sửa: giải nén vào thư mục mới thì `build-blob.sh` thiếu `chdk_syscalls.c`, `doom_printf.c`, `doom_blob.ld`. Luôn giao **bản đầy đủ** hoặc patch `-p1`.
- Danh sách `cp` trong `build-blob.sh` phải gồm mọi file blob mới (`doom_audio.c`, `doom_music.c/.h`, `doom_music_tables.h`) và cờ `-DFEATURE_SOUND -I src/stub`.
- Đổi ABI (`doom_cb_t`) ⇒ tăng `DOOM_ABI_MAGIC` (nay `0xD00D0003`) và **build lại cả `DOOM.BIN` lẫn `doom.flt`**.

## B11. Nhạc DOOM: tải CPU / giật hình  [CAM: nhạc đúng giai điệu · PC: tối ưu · giật hình sau tối ưu: chưa xác nhận]
Synth FM mô phỏng (không phải OPL2 chính xác) chạy nửa tốc độ lấy mẫu + nội suy, toán 32-bit, bỏ modulator im lặng (~3× nhanh hơn trên PC).
Log mới mỗi 20 s: `cpu[20s]: N refills, mixer+music X ms of Y ms wall (Z%), worst refill W ms` — khoẻ ≈ dưới 50%. Nếu cao: giảm `NVOICES` (doom_music.c) hoặc build `-DDM_DECIM=3`.

---------------------------------------------------------------------------------------------------
## B12. `elf2flt unknown symbol: '__aeabi_lmul' / '__aeabi_uldivmod'` — số 64-bit trong module CHDK  [CAM]
**Triệu chứng.** Build `doom.flt` lỗi: `In file .o/doom.elf: elf2flt unknown symbol: '__aeabi_lmul'` và `'__aeabi_uldivmod'`.
**Nguyên nhân.** Module `.flt` của CHDK **không link libgcc**: phép nhân/chia 64-bit (`long long`, `uint64_t`, hằng `100ull`) sinh lời gọi tới
`__aeabi_lmul` / `__aeabi_uldivmod` mà loader không giải quyết được. (Chia/nhân **32-bit** thì ổn — CHDK tự cung cấp `__aeabi_uidiv`.)
Lỗi do chính driver v4: `ea.eff_rate = (unsigned long long)rate * 100ull / pct`.
**Sửa.** Dùng 32-bit: `ea.eff_rate = ((unsigned int)ea.cfg.rate * 100u) / pct;` (rate ≤ 96000 ⇒ rate*100 ≤ 9.6e6).
**Phạm vi.** Chỉ code chạy *trong module* (launcher `.flt`, `elph135_audio_v4.h`, `doom_audio_glue.h`, `gui_audiotest.c`). Blob DOOM được link với libgcc nên dùng 64-bit thoải mái.
**Cách tự kiểm tra trước khi build ARM** (không cần toolchain ARM; biên dịch 32-bit trên PC rồi dò helper 64-bit của libgcc x86):
```sh
sed 's/, target("arm")//' games/gui_doom.c > games/_chk.c
gcc -m32 -O2 -S -o /tmp/chk.s -nostdinc -ffreestanding -w -std=gnu99 -DOPT_ARCHITECTURE=0 -I. -I../include -I../include/std -I../core \
    -I../platform/ixus145_elph135 -I../platform/ixus145_elph135/sub/100c -I../platform/generic -I../lib/libc -I$(gcc -print-file-name=include) games/_chk.c
grep -c -E '__muldi3|__udivdi3|__divdi3|__umoddi3|__moddi3' /tmp/chk.s     # phải là 0
```
Đã tự kiểm tra bộ dò: header lỗi → 3 tham chiếu; header đã sửa, `gui_doom.c`, `gui_audiotest.c` → 0.
**Bài học cho người sửa sau:** mọi tính toán thêm vào code module phải 32-bit; đừng "cho chắc" bằng `unsigned long long`. Cũng tránh `float/double` (softfp cũng cần libgcc).

## B13. Bugs found by the host tests while building the in-game menu  [PC] (see MENU.md)
Each was a real defect that the PC tests caught before any camera run; listed because the same patterns recur in any modal UI:
1. **Selection became -1 on entering key capture.** "Keep the selection inside the window" ran *after* the action had switched to a screen with 0 rows
   (`sel = nrows - 1 = -1`, then `scroll = -1` and an out-of-bounds read when drawing the next screen). Fix: skip it for rows-less screens, clamp `sel >= 0`, `scroll >= 0`.
2. **The key that closed the menu was seen as a new press.** The menu's own close key (open key / MENU / SET) is still held when the game resumes:
   it reopened the menu, sent Esc to DOOM, or pressed "use". Fix: on leaving, set every action's previous state to its CURRENT physical state (held = already seen).
3. **Music did not restart after raising the level from 0.** The user gain was only copied inside the mixer callback, which does not run once the stream
   has idle-stopped. Fix: refresh it in every `DA_Pump()`. Rule: state that decides whether a stream must (re)start must be read where the decision is made.
4. **Modal loops and tests:** a modal loop cannot be resumed after a test "pauses" it, so tests must script the whole session up front (or add a
   "walk away" watchdog); an infinite modal loop in a test looks like a hang with no output (use line-buffered stdout).

## B14. Sau nhiều ván trong một lần bật máy: DOOM rồi cả Canon không mở được file  [CAM: rò handle · chưa xác nhận: hết lỗi sau nhiều ván]
**Triệu chứng.** `DOOMBG.BIN` không đọc được (nền về mặc định), thoát ra thì CHDK không nạp được module, ảnh không xem được, nút nguồn không phản hồi (tháo pin). Hiếm với bản vanilla, thường xuyên với PrBoom.
**Nguyên nhân.** Firmware chỉ có **một bảng 84 ô file** dùng chung cho mọi thứ (hàm cấp phát sau `open()` quét 84 phần tử). Engine mở WAD qua `cb_open` và không bao giờ đóng khi thoát (kể cả đường `exit()`/`I_Error` -> `longjmp`): log trên máy thật cho thấy 4-5 handle bị bỏ lại mỗi ván.
**Sửa.** Launcher ghi nhớ mọi handle engine mở và đóng phần còn sót khi blob trả về (`doom_runguard.h`); giải phóng đủ 4 bộ đệm vẽ (hai cái chưa bao giờ được `free`). Chi tiết và log: [EXIT-CRASH-AND-FILE-HANDLES.md](EXIT-CRASH-AND-FILE-HANDLES.md).

## B15. Máy sập ngay sau khi thoát launcher với một số WAD Boom  [CAM · MỞ]
Task `CtrlSrv` của Canon (bộ phân phối callback, stack 7 KB) nhảy tới con trỏ rác; 10X10 và Back To Saturn X sập, ZOMBIE và DOOM 4 Vanilla (engine vanilla) thì không. Đã loại: âm thanh, bẫy lỗi CPU, sửa cache, cỡ arena, việc Canon dùng vùng nhớ DOOM ghi đè. Giả thuyết: engine tràn stack (chưa từng đo độ sâu thật); launcher giờ chạy engine trên stack riêng 64 KB và ghi độ sâu vào `A/DOOMLAST.TXT`. Toàn bộ bằng chứng, các thí nghiệm và bước tiếp theo: [EXIT-CRASH-AND-FILE-HANDLES.md](EXIT-CRASH-AND-FILE-HANDLES.md).

## Checklist cho dự án khác (copy vào đầu việc)
1. Dùng driver **có phiên bản trong tên** (`#include "elph135_audio_v4.h"`), không bao giờ sửa file đã phát hành (xem COMPAT.md); chạy `tools/check_elph135_audio.sh <chdk>/modules --int64` trước khi build.
2. Mọi phép trừ thời gian giữa hai nguồn khác task dùng `ea_since()` (hoặc chuyển signed rồi kẹp ≥ 0).
3. Producer nặng ⇒ thêm test PC "producer chậm + callback trong refill" trước khi tin vào driver.
4. Chỉ yêu cầu `(rate,bits,ch)` có trong bảng firmware; đo `effective rate` (SCAN) trước khi tin một rate; không bù tốc độ khi chưa biết nguyên nhân.
5. Launcher ghi YUV: width = `(byte_width/6)*4`; xoá OSD bằng màu trong suốt; thoát bằng `gui_default_kbd_process_menu_btn`, không `exit_alt`; reset static khi init.
6. Audio phải thất bại *im lặng*: giới hạn số lần thử, luôn trả semaphore, không bao giờ chặn vòng game.
7. Code trong module `.flt`: không `long long`/`uint64_t`/`ull`/`float` (không có libgcc) — chạy bộ dò ở B12 trước khi giao.
8. Gửi lại cho người dùng: file log + yêu cầu họ ghi nhận điều *nghe/thấy* — test PC không chứng minh được âm thanh thật.
9. Mọi file engine mở phải được đóng khi nó trả về (bảng file của firmware chỉ có 84 ô, dùng chung với Canon); đếm handle bỏ sót trong log.
10. Đừng chạy engine trên stack không biết cỡ: tô mẫu stack riêng, đo độ sâu thật, và nhớ rằng `stack_max` lấy mẫu ở vài điểm nông không phải là mức sâu nhất.
11. Trước khi giao module CHDK: biên dịch ra object, `nm -u`, đối chiếu `modules/exportlist.inc` (bắt lỗi `elf2flt unknown symbol` mà không cần toolchain).
