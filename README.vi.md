# DOOM trên Canon IXUS 145 / ELPH 135 (CHDK)

> ## Public Beta - `v0.9.0-beta`
> Công bố **nguyên hiện trạng**, dưới dạng mã nguồn mở (GPL-2.0). Phần lõi chạy được và nhiều tính năng đã được thấy chạy trên máy ảnh thật, nhưng vẫn có **lỗi đã biết**, launcher và menu **chưa được trau chuốt**, một số tính năng **chưa từng thử trên máy**, mã nguồn và tài liệu vẫn đang hoàn thiện. Hãy chuẩn bị gặp những chỗ chưa mượt. Cái gì chạy, cái gì không, cái gì chưa xác minh: [ghi chú phát hành](RELEASE-NOTES-v0.9.0-beta.md) và [docs/LIMITATIONS.md](docs/LIMITATIONS.md). Chủ dự án, chủ máy ảnh và người test: **Huỳnh Trọng Nghĩa**. **Video game chạy trên máy ảnh: [chơi DOOM II trên máy ảnh](https://youtube.com/shorts/863WJGSsSmQ), [TestMBX – PTP Mailbox & Web Bridge Demo](https://youtu.be/uaXrbCgpZPU)** ([chi tiết](docs/media/README.md)).

Chơi **DOOM, DOOM II và các WAD cộng đồng ngay trên máy ảnh** - trên màn hình xem trực tiếp, bằng các nút của máy, loa của máy và một bàn phím ảo.
Chạy như một module game của [CHDK](https://chdk.fandom.com/wiki/CHDK); có hai engine để chọn:

| Engine | File | Chơi được | Ghi chú |
|---|---|---|---|
| **DOOM vanilla** ([doomgeneric](https://github.com/ozkl/doomgeneric)) | `DOOM.BIN` | DOOM, Ultimate DOOM, DOOM II, TNT, Plutonia, PWAD vanilla, DEHACKED | bỏ khung hình, chi tiết thấp, nhanh nhất trên CPU này |
| **Boom / MBF** ([PrBoom 2.5.0](https://prboom.sourceforge.net/)) | `DOOMBOOM.BIN` | tất cả những thứ trên **cộng thêm màn Boom 2.02 / MBF** (linedef tổng quát, nước sâu, trong suốt, ma sát, gió...) | tải DOOM II khoảng 1 giây; không bỏ khung hình, không có chi tiết thấp |

> **Tình trạng - đọc trước.** Không chính thức, không bảo hành, có thể làm máy ảnh crash (hãy dùng thẻ SD dự phòng). Viết cho **một máy: Canon IXUS 145 / PowerShot ELPH 135, firmware 1.00c** (đã thử với CHDK **1.6.1** và **1.7.0 beta**)
> (DIGIC 4+, ARM946E-S). Phần lớn launcher và engine Boom có test trên máy tính; phần nào đã thấy chạy trên máy thật (**CAM**) và phần nào chưa (**NOT VERIFIED**) nằm trong bảng ở [docs/LIMITATIONS.md](docs/LIMITATIONS.md).
> **Đã sửa:** lỗi máy sập ngay sau khi thoát launcher với một số WAD Boom (tràn stack; engine giờ chạy trên stack riêng, đã xác nhận trên máy). **Lỗi đã biết:** sau DOOM, ảnh có thể báo `Incompatible JPEG` cho tới khi tắt/bật máy (vô hại; **hãy để *RAM for DOOM* ở mặc định 8 MB**); bàn phím ảo làm tụt fps hơn 60% khi đang mở; nút ALT bị bỏ qua trong lúc engine đang nạp ([docs/LIMITATIONS.md](docs/LIMITATIONS.md)).
> Máy khác: xem [docs/vi/HUONG-DAN-PORT.md](docs/vi/HUONG-DAN-PORT.md). Không liên kết với id Software, ZeniMax, Canon hay dự án CHDK. **Không kèm WAD của game** (không có IWAD DOOM / DOOM II / Freedoom, không có PWAD): hãy tự chuẩn bị. File `.WAD` duy nhất được kèm là **`PRBOOM.WAD`**, dữ liệu riêng của engine Boom (GPL) - không phải game.

## Có gì
* Hai engine sau một launcher (`doom.flt`): menu khởi đầu (chọn IWAD / PWAD / DEH, kiểm tra tương thích), menu tạm dừng, lưu game (thủ công, cộng autosave theo thời gian và lưu đầu mỗi màn nằm trong các ô ẩn - hàng *Load autosave* của menu tạm dừng nạp chúng).
* **Âm thanh và nhạc** cho cả hai engine (API âm thanh gốc của Canon; bộ trộn phần mềm; nhạc tổng hợp FM từ GENMIDI của game).
* **Bàn phím QWERTY ảo** (giữ SET 1 giây, hoặc từ menu tạm dừng): gõ cheat, đặt tên save, phím F, Ctrl/Shift/Alt - [docs/reference/KEYBOARD.md](docs/reference/KEYBOARD.md).
* Gán lại phím tùy ý (mọi hành động lên mọi phím, hành động giữ lâu), đổi vũ khí tiếp/trước, bản đồ.
* **Lưới an toàn:** bẫy lỗi CPU biến một cú crash thành màn hình lỗi ("DOOM crashed: ... at PC=...") thay vì panic DryOS; MPU guard tùy chọn bắt lỗi tràn heap - cả hai bật/tắt ở *menu tạm dừng -> Settings* ([docs/reference/MPU-GUARD.md](docs/reference/MPU-GUARD.md)).
* **RAM MAP** (`ramtest.flt`, **tùy chọn, dành cho nhà phát triển - không cần để chơi game**): module CHDK thứ hai, vẽ bản đồ phần nào của 128 MB RAM có vẻ đang rảnh, cho biết phần nào thay đổi khi bạn dùng máy, và thử một dải RAM bằng cách ghi đè (có sao lưu) ([docs/reference/RAMMAP.md](docs/reference/RAMMAP.md)). `A/DOOMRAM.CFG` cho engine Boom arena lớn hơn ([docs/PLAYING.md](docs/PLAYING.md)); đặt ở *Settings -> RAM for DOOM*.
* **Điều khiển từ máy tính (tùy chọn):** *Settings -> Yield CPU to chdkptp* (mặc định tắt, **có thể làm giảm số khung hình/giây**, có hỏi xác nhận) cho `chdkptp` và cầu nối web ở [`tools/elph135-bridge`](tools/elph135-bridge/README.vi.md) bấm phím và xem game qua USB thông qua hộp thư RAM ([docs/reference/PTP-MAILBOX.md](docs/reference/PTP-MAILBOX.md)). Bridge cần công tắc này ở ON. *Đã thử trên máy thật (phím, sự kiện, video 8-bit, trang web): chạy tốt; hiệu năng truyền video chưa được benchmark.*
* Đồng hồ, ngày và pin trong menu; bộ đếm FPS / TPS; tùy chọn hiệu năng (chi tiết, hiển thị FAST 2x, nhạc nhẹ).

## Launcher trông thế nào
Ảnh chụp trên máy ảnh. Trước hết là menu đầu game (front-end) của launcher (còn đơn giản, chưa được trau chuốt):

<img src="docs/images/launcher-front-end-menu.jpg" width="49%" alt="Menu front-end của launcher trên Canon ELPH 135: chạy engine Boom, chọn WAD, PWAD và file DEH"> <img src="docs/images/launcher-choose-wad.jpg" width="49%" alt="Bộ kiểm tra WAD của launcher: không phát hiện vấn đề tương thích với DOOM2.WAD">

Và các game đang chạy trên máy ảnh: DOOM II (trái) và Ultimate DOOM (phải), menu và gameplay:

<img src="docs/images/doom2-menu.jpg" width="49%" alt="Menu chính DOOM II trên màn hình máy ảnh"> <img src="docs/images/ultimate-doom-menu.jpg" width="49%" alt="Menu chính Ultimate DOOM trên màn hình máy ảnh">
<img src="docs/images/doom2-gameplay.jpg" width="49%" alt="DOOM II trong một màn chơi trên Canon ELPH 135"> <img src="docs/images/ultimate-doom-gameplay.jpg" width="49%" alt="Ultimate DOOM trong một màn chơi trên Canon ELPH 135">

*Nội dung game DOOM (c) id Software / ZeniMax; DOOM là nhãn hiệu của họ. Ảnh chỉ để cho thấy dự án chạy được; không kèm file game nào (xem [docs/images/README.md](docs/images/README.md)).* Video: các liên kết ở đầu trang và [docs/media/README.md](docs/media/README.md).

## Bắt đầu nhanh (chi tiết: [docs/vi/CAI-DAT.md](docs/vi/CAI-DAT.md))
```bash
# 1. CHDK trunk đã build được cho máy bạn (ixus145_elph135, fw 100c); xPack GCC 11.3.1 cho các engine
launcher/install.sh ~/chdk/trunk                   # chép mã module, thêm vài dòng vào modules/Makefile (có sao lưu)
cd ~/chdk/trunk/modules && make PLATFORM=ixus145_elph135 PLATFORMSUB=100c          # -> doom.flt (BẮT BUỘC, launcher) và ramtest.flt (tùy chọn, chỉ cho nhà phát triển)
engines/vanilla/fetch-doomgeneric.sh               # một lần (cần mạng)
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/vanilla/build-blob.sh           # -> engines/vanilla/DOOM.BIN
XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1 engines/prboom/build-blob-prboom.sh     # -> engines/prboom/DOOMBOOM.BIN
```
**File build sẵn** của bản này nằm ở [`releases/v0.9.0-beta/`](releases/v0.9.0-beta/README.md) (build với CHDK trunk r6358, ABI v11; dùng `doom.flt`, `DOOM.BIN` và `DOOMBOOM.BIN` cùng nhau; kiểm tra `SHA256SUMS`); hoặc tự build như trên. Chép lên thẻ SD:
* **`doom.flt` -> `A/CHDK/MODULES/` - bắt buộc** (launcher; thiếu nó thì không chạy được gì);
* `DOOM.BIN` (engine vanilla) -> thư mục gốc của thẻ; với engine Boom thì thêm `DOOMBOOM.BIN` và `engines/prboom/data/PRBOOM.WAD` (dữ liệu riêng của engine) -> thư mục gốc của thẻ;
* WAD **của bạn** -> thẻ (không kèm WAD của game);
* `ramtest.flt` -> `A/CHDK/MODULES/` - **tùy chọn, dành cho nhà phát triển**: công cụ RAM MAP. Người chơi bình thường không cần; game không dùng nó.

Trong menu *Games* của CHDK chọn **DOOM**.

## Điều khiển (mặc định - mọi hành động đổi được ở *menu tạm dừng -> Settings -> Remap keys*)
| Phím máy ảnh | Hành động | | Phím máy ảnh | Hành động |
|---|---|---|---|---|
| UP / DOWN | tiến / lùi | | SHUTTER FULL | bắn |
| ZOOM-OUT / ZOOM-IN | quay trái / phải | | SHUTTER HALF | chạy |
| LEFT / RIGHT | đi ngang trái / phải | | MENU | Esc (menu của DOOM); giữ 1,2 giây = thoát game |
| SET | dùng / mở / OK | | PLAYBACK | **menu tạm dừng** |
| SET, giữ 1 giây | **bàn phím ảo** | | VIDEO | âm lượng |

Hướng dẫn đầy đủ: [docs/vi/HUONG-DAN-CHOI.md](docs/vi/HUONG-DAN-CHOI.md) (English: [docs/PLAYING.md](docs/PLAYING.md)).

## Cấu trúc repo
```
launcher/            phần CHDK: doom.flt (launcher, menu, bàn phím, âm thanh) và ramtest.flt (RAM MAP)
  install.sh           chép vào cây CHDK và vá modules/Makefile (chạy lại an toàn)
  modules/games/       mã nguồn; modules/Makefile.lines = các dòng install.sh thêm vào
  tests/               test trên máy tính cho toàn bộ phần trên (không cần máy ảnh)
engines/
  vanilla/             DOOM.BIN: lớp nền doomgeneric, bộ trộn âm, bộ tổng hợp nhạc, bẫy lỗi CPU, script build
  prboom/              DOOMBOOM.BIN: PrBoom 2.5.0 (đã vá) + lớp nền cho máy ảnh, script build, data/PRBOOM.WAD
tools/               check_pwad.py, make_menu_bg.py, repair_doom_wad.py; elph135-bridge/ (cầu nối web PC cho hộp thư PTP)
releases/            các file build sẵn của từng bản phát hành (releases/v0.9.0-beta/: doom.flt, ramtest.flt, DOOM.BIN, DOOMBOOM.BIN, PRBOOM.WAD, SHA256SUMS)
RELEASE-NOTES-v0.9.0-beta.md   bản beta công khai có gì, hỏng gì, chưa được chứng minh gì
docs/                hướng dẫn (INSTALL, PLAYING, PORTING, TROUBLESHOOTING), ARCHITECTURE, LIMITATIONS, reference/, history/, vi/ (tiếng Việt)
run-tests.sh         chạy mọi test cần mỗi gcc
```

## Tài liệu
| | English | Tiếng Việt |
|---|---|---|
| Cài đặt & build | [docs/INSTALL.md](docs/INSTALL.md) | [docs/vi/CAI-DAT.md](docs/vi/CAI-DAT.md) |
| Cách chơi | [docs/PLAYING.md](docs/PLAYING.md) | [docs/vi/HUONG-DAN-CHOI.md](docs/vi/HUONG-DAN-CHOI.md) |
| Port sang máy khác | [docs/PORTING.md](docs/PORTING.md) | [docs/vi/HUONG-DAN-PORT.md](docs/vi/HUONG-DAN-PORT.md) |
| Khi có sự cố | [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | |
| Nó hoạt động thế nào | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | |
| Giới hạn đã biết | [docs/LIMITATIONS.md](docs/LIMITATIONS.md) | |
| Mục lục | [docs/README.md](docs/README.md) | [README.md](README.md) |

## Kiểm thử
`./run-tests.sh` chạy test launcher (menu tạm dừng, Settings, bàn phím, menu khởi đầu, RAM MAP, handle file / `DOOMRAM.CFG` / stack riêng, bộ kiểm tra WAD, ảnh chụp các màn hình, cầu nối PTP với máy ảnh giả lập), build engine PrBoom thật trên máy tính và test bộ trộn âm; chỉ cần `gcc`.
`./run-tests.sh --with-vanilla` thêm đường âm thanh của engine vanilla (tải doomgeneric một lần).

## Pháp lý
* **Copyright (C) 2026 Huỳnh Trọng Nghĩa and contributors.** Mã gốc được viết với sự hỗ trợ của Claude (Anthropic); các thành phần của bên thứ ba giữ nguyên thông báo bản quyền của họ ([CREDITS.md](CREDITS.md)).
* **Đề nghị của chủ dự án (không phải điều kiện giấy phép):** đây là dự án sở thích, công bố mã nguồn mở cho cộng đồng; chủ dự án đề nghị chỉ dùng và chia sẻ **phi thương mại**. Bản thân giấy phép (GPL-2.0, bắt buộc vì dự án dựa trên các engine GPL) **không cấm** dùng thương mại, nhưng yêu cầu kèm mã nguồn tương ứng cho mọi file nhị phân bạn phân phối.
* GPL-2.0-only cho mã của repo này ([LICENSE](LICENSE)); các engine giữ tiêu đề GPL riêng ([CREDITS.md](CREDITS.md)). File nhị phân bạn build hoặc chia sẻ phải đi kèm mã nguồn tương ứng.
* **Không bao giờ commit hoặc chia sẻ WAD, file tài nguyên game, hay bản dump firmware Canon** ([docs/PUBLISHING-CHECKLIST.md](docs/PUBLISHING-CHECKLIST.md)). Hình ảnh game duy nhất ở đây là vài **ảnh chụp nhỏ máy ảnh đang chạy DOOM II và Ultimate DOOM** (`docs/images/`, đưa lên theo quyết định của chủ dự án; sẽ gỡ nếu chủ sở hữu quyền yêu cầu). DOOM là nhãn hiệu của id Software / ZeniMax.
