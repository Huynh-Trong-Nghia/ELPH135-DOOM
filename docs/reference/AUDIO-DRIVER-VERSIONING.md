# ELPH135 audio driver — versioning & compatibility policy

> This page used to be `docs/COMPAT.md`; comments inside the frozen header `elph135_audio_v4.h` (which must stay byte-identical, see below) still point to that old name.

## Vấn đề
Nhiều dự án (AudioTest, DOOM, về sau GBC/NES/…) dùng chung driver âm thanh nhưng **không được cập nhật cùng lúc**.
Trước đây mọi dự án cùng chép `elph135_audio.h` vào cùng `modules/games/` của CHDK ⇒ bản nào chép sau đè bản kia.
Code mới gọi hàm mới (`ea_since`) + header cũ ⇒ gcc chỉ *cảnh báo* (implicit declaration), CHDK link với
`-Wl,--allow-shlib-undefined` nên lỗi chỉ lộ ở bước cuối: `elf2flt unknown symbol: 'ea_since'`. Đúng nguyên nhân gốc của B6/B12.

## Giải pháp (4 lớp, mỗi lớp tự đứng được)
1. **Header phát hành là BẤT BIẾN và mang số phiên bản trong tên file**: `elph135_audio_v4.h`, `…_v5.h`, …
   - Không bao giờ sửa file đã phát hành. Sửa/mở rộng driver = tạo `elph135_audio_v(N+1).h`.
   - Các phiên bản nằm **cạnh nhau** trong cây CHDK; chép thêm một phiên bản không thể đè dự án khác.
   - Dự án chọn phiên bản bằng dòng `#include "elph135_audio_v4.h"`; nâng cấp = đổi đúng một dòng (+ sửa nếu API đổi).
   - Header tự chặn lẫn phiên bản: hai bản khác nhau trong một translation unit ⇒ `#error`.
   - `elph135_audio.h` (không số) là **legacy, đóng băng**: không còn được cập nhật; dự án còn dùng nó chỉ nhận cảnh báo từ công cụ kiểm tra.
2. **Compile-time thay vì link-time**: `$Ogui_xxx.o: CFLAGS += -Werror=implicit-function-declaration` (theo từng object, không đụng module khác).
   Hàm thiếu ⇒ lỗi biên dịch có số dòng, không còn `elf2flt unknown symbol`. Đã kiểm chứng cách này hoạt động với rule của CHDK (`$(CC) $(CFLAGS) …`).
3. **Cờ tính năng**: `EA_HAS_SINCE`, `EA_HAS_FMT_TABLE`, `EA_HAS_EFFECTIVE_RATE`, `ELPH135_AUDIO_VERSION`. Client cần tính năng nào thì kiểm tra
   `#if !defined(EA_HAS_X) #error "…"` — thông điệp đọc được thay vì suy đoán.
4. **Công cụ kiểm tra trước khi build**: `launcher/tools/check_elph135_audio.sh [chdk/trunk/modules] [--int64]` — kiểm tra include có file thật,
   hàm `ea_*()` client gọi có được header định nghĩa, tên file ↔ `ELPH135_AUDIO_VERSION` khớp (phát hiện sửa tay), cảnh báo header legacy,
   và (`--int64`) không có lời gọi helper 64-bit. Exit code ≠ 0 khi có lỗi ⇒ dùng được trong script build.
   Đã thử trên 5 tình huống: cây khoẻ, thiếu header, **sự cố gốc (header cũ + code gọi ea_since)**, file bị sửa tay, bug 64-bit.

## Quy tắc khi phát hành phiên bản mới (cho người/Claude sửa driver)
1. **Không sửa** `elph135_audio_vN.h` đã giao. Chép sang `elph135_audio_v(N+1).h`, đổi guard (`ELPH135_AUDIO_V{N+1}_H`), `ELPH135_AUDIO_VERSION`, thêm cờ `EA_HAS_*` mới.
2. **Chỉ thêm** (additive): giữ nguyên tên, tham số, ý nghĩa mọi thứ v N đã có. Muốn đổi hành vi hiện có ⇒ ghi rõ trong bảng dưới là *breaking*.
3. Code trong header chạy trong module `.flt`: **32-bit only** (không `long long`/`ull`/`float`), không `malloc`, truy cập byte-wise cho dữ liệu ngoài.
4. Thêm kịch bản vào host_test (firmware giả) cho mỗi hành vi mới/lỗi vừa sửa; chạy `check_elph135_audio.sh --int64`.
5. Cập nhật bảng dưới + `BUGS-AND-FIXES.md`; **không** tự động nâng dự án khác — để họ đổi `#include` khi sẵn sàng.
6. Bug nghiêm trọng trong phiên bản cũ (như false-STALL): phát hành phiên bản mới có sửa và ghi vào bảng "known issues"; có thể phát hành
   patch tối thiểu cho bản cũ (vd. `0001-…fix-false-stall.patch`) nhưng chỉ khi chủ dự án chọn ở lại phiên bản đó.

## Bảng phiên bản
| Version | File | Thêm / sửa | Known issues | Dùng bởi |
|---|---|---|---|---|
| 1 | `elph135_audio.h` (legacy) | driver gốc (probe, stream, report) | **false STALL** (B1); không có `ea_since` | AudioTest cũ |
| 2 | `elph135_audio.h` (legacy) | + `EA_MAX_RESTARTS`, `EA_TICK_DUMP` | false STALL (B1) | DOOM giai đoạn đầu |
| 3 | (không phát hành riêng) | + `ea_since`, sửa false STALL | — | — |
| **4** | `elph135_audio_v4.h` | + `ea_fmt_read`, `ea_rate_list`, `ea.pace_pct/eff_rate`, 32-bit only | 12 kHz chạy 2× nhanh (B2, của firmware, chưa rõ nguyên nhân) | AudioTest, DOOM |

## Nâng một dự án lên phiên bản mới (quy trình)
1. Chép `elph135_audio_vN.h` vào `modules/games/` (không xoá bản khác).
2. Đổi `#include "elph135_audio_vM.h"` → `…_vN.h` trong glue/module của dự án; sửa các `#if ELPH135_AUDIO_VERSION` nếu có.
3. Xoá `.o/gui_*.o` + `.flt` của dự án; thêm phụ thuộc header trong `modules/Makefile`.
4. `launcher/tools/check_elph135_audio.sh <chdk>/modules --int64` phải báo 0 lỗi; build; test trên máy.
