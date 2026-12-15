# Cài đặt và build

English: [../INSTALL.md](../INSTALL.md). Mục tiêu: **Canon IXUS 145 / ELPH 135, firmware 1.00c**. Với máy khác, đọc [HUONG-DAN-PORT.md](HUONG-DAN-PORT.md) trước - các địa chỉ trong mã chỉ đúng cho firmware này.

## 0. Cần chuẩn bị
*File build sẵn của bản beta công khai nằm ở [`../../releases/v0.9.0-beta/`](../../releases/v0.9.0-beta/README.md) (có SHA-256); phần dưới là để tự build hoặc cho bản CHDK khác.*

| | |
|---|---|
| Máy ảnh | IXUS 145 / ELPH 135 chạy **CHDK** (khởi động CHDK từ thẻ), **một thẻ SD dự phòng** (crash có thể để lại file ghi dở) |
| WAD hợp lệ | `DOOM.WAD`, `DOOM2.WAD`, `DOOM1.WAD` (shareware), `TNT.WAD`, `PLUTONIA.WAD`, Freedoom... (không có trong repo) |
| Máy build | Linux hoặc **WSL** (cây CHDK giải nén trên Windows mất quyền thực thi của các công cụ), `bash`, `python3`, `git`, `make`, `gcc` |
| Toolchain | **xPack GNU Arm Embedded GCC 11.3.1-1.1** (`arm-none-eabi-gcc`); phiên bản khác vẫn build được nhưng ra file nhị phân khác |
| Mã nguồn CHDK | một bản CHDK trunk đã build được cho `ixus145_elph135` / `100c` (giao diện module của `doom.flt` phải khớp lõi CHDK bạn đang chạy) **Đã thử trên máy với CHDK 1.6.1 và 1.7.0 (beta)**; các bản khác chưa xác minh. |

## 1. Module launcher (`doom.flt`, `ramtest.flt`)
```bash
launcher/install.sh ~/chdk/trunk
```
Script **chép** `launcher/modules/games/*` vào `<trunk>/modules/games/` và **thêm** các dòng module vào `<trunk>/modules/Makefile` (tạo bản sao lưu `Makefile.before-doom` một lần; chạy lại nhiều lần cũng an toàn; các dự án khác trong Makefile của bạn không bị đụng tới).
Nếu muốn làm tay: xem `launcher/modules/Makefile.lines`. Sau đó xóa các object cũ để không link nhầm (`make` không phải lúc nào cũng nhận ra header thay đổi) rồi build:
```bash
cd ~/chdk/trunk/modules
rm -f .o/gui_doom.o .o/doom.elf .o/doom.flt .o/gui_ramtest.o .o/ramtest.elf .o/ramtest.flt
make PLATFORM=ixus145_elph135 PLATFORMSUB=100c
```
Kết quả: `.o/doom.flt` và `.o/ramtest.flt` (build CHDK đầy đủ cũng chép chúng vào `bin/CHDK/MODULES/`).

Nếu bạn chép file từ nhiều nơi, hãy kiểm tra header driver âm thanh ELPH 135 trước khi build: `launcher/tools/check_elph135_audio.sh ~/chdk/trunk/modules`.

## 2. Hai engine (blob)
Cần toolchain xPack: `export XPACK=~/xpack-arm-none-eabi-gcc-11.3.1-1.1`.
```bash
engines/vanilla/fetch-doomgeneric.sh          # một lần: tải doomgeneric đúng commit đã ghim (cần mạng)
engines/vanilla/build-blob.sh                 # -> engines/vanilla/DOOM.BIN
engines/prboom/build-blob-prboom.sh           # -> engines/prboom/DOOMBOOM.BIN (cuối script liệt kê mọi lệnh FPU còn sót: phải không có)
```
`DOOM.BIN`, `DOOMBOOM.BIN` dùng chung `doom_chdk_abi.h` với launcher (`DOOM_ABI_MAGIC`, hiện là `0xD00D000B`). Script từ chối build nếu hai bản `doom_chdk_abi.h` khác nhau; blob/launcher lệch ABI sẽ thoát ngay (`result=-1` trong `A/DOOMERR.TXT`, không có dòng `ENTERED`).
**Mỗi khi ABI đổi (ghi trong CHANGELOG) hãy build lại cả ba: `doom.flt`, `DOOM.BIN`, `DOOMBOOM.BIN`.**

## 3. Thẻ SD
```
A/                                   (thư mục gốc của thẻ, theo cách CHDK gọi)
  CHDK/MODULES/doom.flt              launcher
  CHDK/MODULES/ramtest.flt           RAM MAP (tùy chọn)
  DOOM.BIN                           engine vanilla
  DOOMBOOM.BIN                       engine Boom/MBF (tùy chọn)
  PRBOOM.WAD                         dữ liệu riêng của PrBoom <- engines/prboom/data/PRBOOM.WAD (bắt buộc cho DOOMBOOM.BIN)
  DOOM2.WAD, DOOM.WAD, ...           IWAD của bạn (ở thư mục gốc, hoặc thư mục bất kỳ: menu có trình duyệt file)
  *.WAD, *.DEH, *.BEX                PWAD và patch DEHACKED tùy chọn
```
File chương trình tự tạo (xóa đi là về mặc định): `DOOMKEYS.CFG` (phím), `DOOMSND.CFG` (âm thanh), `DOOMPERF.CFG` (hiệu năng), `DOOMAUTO.CFG` (autosave/level save), `DOOMSYS.CFG` (bẫy lỗi CPU + MPU guard), `DOOMRAM.CFG` (RAM for DOOM) và `DOOMYIELD.CFG` (nhường CPU cho chdkptp) - hai file này do *menu tạm dừng -> Settings* ghi, `DOOMENG.CFG` (engine),
`DOOMWAD.CFG` / `DOOMPWAD.CFG` / `DOOMDEH.CFG` (file đã chọn), `prboom.cfg` và `tranmap.dat` (cấu hình PrBoom, bảng trong suốt), file save, log `DOOMERR.TXT`, `DOOMLAST.TXT`, `DOOMAUD.TXT` ([TROUBLESHOOTING](../TROUBLESHOOTING.md)), và file của RAM MAP: `RAMMAP.TXT`, `RAMSUM.TXT` (mốc so sánh), `RAMDIF.TXT`, `RAMARM.TXT`, `RAMCHK.TXT`, `RAMBAK.BIN` (bản sao lưu của dải đã thử, to bằng dải đó) ([reference/RAMMAP.md](../reference/RAMMAP.md)).
File tùy chọn **bạn** tự tạo (không có file = mặc định):
* `DOOMRAM.CFG` - một số từ 8 đến 40: số MB RAM game được dùng, tính từ đầu raw buffer. Mặc định 8. Chỉ có ích cho engine Boom với WAD lớn; từ 24 trở lên là thử nghiệm. **Khuyến nghị: để 8** (23 MB chỉ dành cho các PWAD nặng nhất, xem [HUONG-DAN-CHOI](HUONG-DAN-CHOI.md)). Cũng đặt được trong *menu tạm dừng -> Settings -> RAM for DOOM*; giá trị cao có thể làm ảnh báo `Incompatible JPEG` sau DOOM cho tới khi tắt/bật máy (vô hại). Hãy thử RAM bằng RAM MAP trước ([HUONG-DAN-CHOI](HUONG-DAN-CHOI.md)).
* `DOOMYIELD.CFG` - một số 0..999 ms; `0` hoặc không có file = **OFF** (mặc định). Cho `chdkptp` / cầu nối web nói chuyện với máy ảnh khi game đang chạy, đổi lại một phần số khung hình/giây. Thường bật ở *Settings -> Yield CPU to chdkptp* (có hỏi xác nhận); xem [HUONG-DAN-CHOI](HUONG-DAN-CHOI.md).
* `DOOMMBX.OFF` (file rỗng) - không tạo hộp thư điều khiển từ xa ([reference/PTP-MAILBOX.md](../reference/PTP-MAILBOX.md)).
* `DOOMSTK.OFF` (file rỗng) - chạy engine trên stack của task CHDK như trước, thay vì stack riêng 64 KB (để so sánh khi truy tìm lỗi sập).
* `DOOMCACHE.OFF` (file rỗng) - bỏ bước clean + invalidate D-cache quanh lúc chạy engine.
* `DOOMTRAP.TEST`, `DOOMGUARD.TEST` - kiểm tra lưới an toàn ở lần chạy đầu.

## 4. Chạy lần đầu - danh sách kiểm tra
1. Đưa máy sang **Playback và hiển thị một ảnh tĩnh** (không phải video): game mượn vùng nhớ chứa ảnh RAW, chỉ rảnh khi đang xem ảnh tĩnh.
2. Vào chế độ ALT của CHDK, mở *Games* -> **DOOM**. Bạn thấy menu DOOM (đồng hồ + pin ở trên cùng).
3. Chọn **START GAME**; bấm **VIDEO** để đổi engine (`START GAME [BOOM]` = PrBoom). Bấm SET.
4. Màu sắc sai: xem ghi chú `COLOR_FMT` trong `launcher/modules/games/gui_doom.c`. Không có tiếng: kiểm tra âm lượng (phím VIDEO trong game) và `A/DOOMAUD.TXT`.
5. **Thử lưới an toàn** (mất một phút): tạo file rỗng `A/DOOMTRAP.TEST` trên thẻ rồi bắt đầu game: blob cố tình chạy một lệnh bất hợp lệ (vanilla: ngay khi khởi động; PrBoom: khoảng 3 giây sau khi vào màn chơi). Bạn phải thấy
   `DOOM crashed: undefined instruction at PC=...` và menu launcher - **không** phải màn hình lỗi DryOS. Xóa file sau khi thử.
   (Khi *Settings -> CPU fault trap: OFF*, cùng bài thử đó làm máy ảnh crash: đó là bằng chứng bẫy lỗi đang làm việc.)
6. Tùy chọn: *Settings -> MPU guard* cùng `A/DOOMGUARD.TEST` thử tương tự cho lỗi tràn bộ nhớ ([reference/MPU-GUARD.md](../reference/MPU-GUARD.md)).

## 5. Cập nhật / Gỡ cài đặt
* Bản mới cùng ABI: build lại phần đã đổi, chép đè. ABI đổi: build lại và chép cả ba file. File cài đặt của bạn vẫn dùng được (mục mới tự lấy giá trị mặc định an toàn).
* Gỡ: xóa các file khỏi thẻ. Không có gì được ghi vào bộ nhớ flash của máy; CHDK không bị sửa.
