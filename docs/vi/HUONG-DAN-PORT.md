# Port sang model máy ảnh khác

English: [../PORTING.md](../PORTING.md). Kỹ thuật đã dùng cho lần port đầu (SD1000 -> ELPH 135): [PORTING-TECHNIQUE (EN)](../PORTING-TECHNIQUE.md). Kiến trúc: [ARCHITECTURE (EN)](../ARCHITECTURE.md).

**Phạm vi thật.** Mọi thứ ở đây được viết và đo trên **một máy: IXUS 145 / ELPH 135, firmware 1.00c (DIGIC 4+, ARM946E-S)**. Hai engine (doomgeneric, PrBoom), bộ trộn âm, bộ tổng hợp nhạc và các menu không phụ thuộc máy.
Phần phụ thuộc máy là khoảng mười hằng số và một trình điều khiển, liệt kê dưới đây. Máy cùng họ CPU (ARM946E-S, ARMv5TE: DIGIC III / 4 / 4+) là mục tiêu thực tế; các thế hệ DIGIC khác có CPU/cache/MPU khác và là một lần port mới, không phải sửa vài chỗ.

## 0. Điều kiện
* Đã có **bản CHDK cho máy đích** build và khởi động được (`platform/<máy>/sub/<fw>/`), với `kbd_*`, `vid_get_viewport_*`, `hook_raw_image_addr()` hoạt động và `MAXRAMADDR` đúng trong `makefile.inc`.
* **File dump firmware** (`PRIMARY.BIN`, CHDK ghi ra được) nạp trong Ghidra/IDA tại `ROMBASEADDR`: bạn sẽ tra bốn thứ trong đó (mục 2.D, 2.E, 2.F).
* Cùng toolchain xPack; `launcher/tests/` và `./run-tests.sh` phải qua trước khi bạn sửa gì (lưới an toàn của bạn).

## 1. Thứ tự làm (đừng nhảy cóc - mỗi bước tự kiểm tra được)
1. **Không tiếng, không lưới an toàn:** build launcher + blob vanilla với `audio_present = 0` và *Settings -> CPU fault trap: OFF*. Mục tiêu: menu hiện ra, một màn chạy, phím hoạt động. Chỉ cần mục 2.A-2.C.
2. **Bẫy lỗi CPU** (2.E): để mọi thử nghiệm sau đó kết thúc bằng màn hình lỗi thay vì crash máy.
3. **Bản đồ bộ nhớ** (2.A): dùng **RAM MAP** (`ramtest.flt`) để xác nhận vùng đệm RAW thực sự rảnh khi ở Playback và kích thước thật.
4. **Âm thanh** (2.D), phần khó nhất. Âm thanh là tùy chọn: game vẫn đầy đủ khi không có.
5. **MPU guard** (2.F) và engine PrBoom (chỉ cần những gì blob vanilla cần, thêm ~0,7 MB RAM).

## 2. Cần đổi những gì
Đường dẫn tính từ thư mục gốc repo. `grep -rn "ELPH135\|elph135\|0x02FA0000"` tìm được phần lớn.

### 2.A Bộ nhớ (launcher + linker script) - phải khớp nhau
| File | Ký hiệu | Ý nghĩa | Lấy giá trị ở đâu |
|---|---|---|---|
| `launcher/modules/games/gui_doom.c` | `RAW_UNCACHED_BIT` (`0x40000000`) | bit địa chỉ chọn bí danh không cache của RAM (SD1000/DIGIC III: `0x10000000`) | cấu hình MPU của firmware: vùng có base `0x40000000` kích thước bằng RAM là bí danh ([reference/HARDWARE.md](../reference/HARDWARE.md)) |
| cùng file | `BLOB_ADDR` (`0x02FA0000`) | nơi blob được link và nạp (bí danh có cache), hơi *sau* điểm đầu của vùng đệm RAW | `hook_raw_image_addr() & ~RAW_UNCACHED_BIT` (ở đây `0x02F95130`) + lề; vùng đệm phải rảnh khi ở Playback |
| cùng file | `MBX_ADDR` (= `BLOB_ADDR - 0x1000`) | hộp thư PTP tùy chọn ([reference/PTP-MAILBOX.md](../reference/PTP-MAILBOX.md)); tự đi theo `BLOB_ADDR`, chỉ cần 4 KB ngay dưới blob còn trống và vùng đệm RAW bắt đầu thấp hơn nó (`mbx_init()` kiểm tra) | khi port lần đầu có thể bỏ qua bằng `A/DOOMMBX.OFF` |
| cùng file | `RAW_SIZE` (`0x800000`) | số byte dùng được của vùng đệm (blob + arena + âm thanh) | đo bằng RAM MAP; không bao giờ lớn hơn vùng đệm |
| `engines/vanilla/src/doom_blob.ld` | `. = 0x02FA0000;` | địa chỉ link - **phải bằng `BLOB_ADDR`** | như trên |
| `launcher/modules/games/ramtest_core.h`, `gui_ramtest.c` | `RT_TOP` (`0x08000000`), `RT_RD`/`RT_WR` (`\| 0x40000000`), `protect_setup()` (16 MB đầu) | cỡ cửa sổ RAM công cụ được đụng vào, bit bí danh, vùng không bao giờ ghi | `MAXRAMADDR + 1` trong `makefile.inc`; dữ liệu của Canon nằm ở địa chỉ thấp - giữ vùng bảo vệ |
| `engines/vanilla/src/doom_trap.c` | `DABT_RAM_LIMIT` | PC lớn hơn giá trị này không được giải mã | cùng cỡ RAM |

### 2.B CPU và cache
| File | Ký hiệu | Nội dung |
|---|---|---|
| `gui_doom.c` | `icache_invalidate_all()` (`target("arm")`, CP15 `c7,c5,0`) | vô hiệu cache lệnh sau khi chép blob; đúng cho ARM946E-S. `dcache_clean_all()` lấy từ CHDK. CPU khác: thao tác cache khác |
| `engines/*/build-*.sh` | `-march=armv5te -mtune=arm946e-s`, không FPU | CPU **không có FPU**: không bao giờ link libm `softfp` (`engines/prboom/platform/pb_math.c` cung cấp `sqrt`/`atan2`; script PrBoom liệt kê mọi lệnh FPU còn sót) |

### 2.C Màn hình, phím, pin
| File | Ký hiệu | Nội dung |
|---|---|---|
| `gui_doom.c` | `#if COLOR_FMT == COLOR_FMT_UYVYYY` (`conv_row_*`, `render_fb`) | định dạng điểm ảnh của viewport. Máy này: UYVYYY (4 điểm = 6 byte), 360x240 logic, 720x240 thật. **Định dạng khác (YUYV, 16-bit...) cần `conv_row` và `fe_px` riêng** (`doom_fe_draw.h`) |
| `doom_fe_draw.h`, `doom_osk.h`, `doom_clock.h`, `doom_menu_glue.h` | tọa độ cố định cho 720x240 (`fe_item_y`, `OSK_HU`, kích thước panel) | mọi menu được bố trí cho viewport 720x240; kích thước khác phải co giãn các hằng số này |
| `gui_doom.c` | bảng phím vật lý (`dmn_phys_name[]`, `kbd_is_key_pressed(KEY_...)` trong `DMN_KEYS()`), `alt_phys()` | máy có những phím CHDK nào (UP DOWN LEFT RIGHT SET MENU HALF FULL ZIN ZOUT PLAYBACK HELP VIDEO ở đây). Bỏ phím máy không có, thêm phím khác; `CAM_ALT_BUTTON_OPTIONS` của platform quyết định phím ALT |
| `doom_menu_glue.h` | `dmn_act[].def` | phím mặc định cho mỗi hành động |
| `doom_clock.h` | `get_batt_perc()`, `get_localtime()` | API của CHDK: dùng chung được |

### 2.D Trình điều khiển âm thanh - phần phụ thuộc firmware
`launcher/modules/games/elph135_audio_v4.h` gọi **các hàm phát âm thanh của chính Canon ở địa chỉ ROM cố định** (fw 100c): đúng thứ tự mà hàm phát âm của Canon dùng
(`acquire -> set_format -> set_volume -> xếp hàng buffer -> start -> (callback) -> mark_stop -> stop -> release`), địa chỉ ngữ cảnh RAM (`EA_CTX`, `EA_ASIFCTX`), khối kênh DMA (`EA_DMA5`) và bảng định dạng (`EA_FMT_TAB`).
Mỗi hàm có **kiểm tra chữ ký** (`EA_SIGS`: vài từ lệnh đầu): trình điều khiển **từ chối chạy** trên firmware không khớp - bản port không thể gọi nhầm vào rác.
Cách port: chép header thành `<máy>_audio_v1.h` (không bao giờ sửa bản đã phát hành), tìm trong firmware mới (chuỗi `AudioIC`, `SoundDevice`, `ASIF`) hàm *phát WAV/bíp* của Canon và lần theo từng lệnh, thay địa chỉ và chữ ký,
thử bằng một tiếng bíp độc lập trước (launcher ghi mọi thứ vào `A/DOOMAUD.TXT`). **Nếu bỏ bước này: `audio_present = 0` và cả game, cả hai engine, chạy không tiếng.** `launcher/tools/check_elph135_audio.sh` cho thấy cách kiểm tra phiên bản.

### 2.E Bẫy lỗi CPU (`engines/vanilla/src/doom_trap.c`, dùng chung cho hai blob)
| Ký hiệu | Ý nghĩa | Lấy ở đâu |
|---|---|---|
| `CANON_UNDEF_H`, `CANON_PREF_H`, `CANON_DABT_H` | địa chỉ các hàm xử lý undefined / prefetch / data abort của Canon | bảng vector: ở firmware này là 8 lệnh `ldr pc,[pc,#0x14]` cộng 6 con trỏ, chép từ ROM (`0xFF82043C`) vào RAM địa chỉ 0. Con trỏ nằm ở RAM `0x20` (undef), `0x28` (prefetch), `0x2C` (data abort); tìm bảng bằng các từ `VEC_INSN` ở đầu mã khởi động |
| `VEC_INSN` (`0xE59FF014`) | lệnh mong đợi trong mỗi vector | đọc bảng vector trên máy của bạn |
Bẫy **chỉ cài khi bảng vector đúng bố cục nó biết** (ghi `not installed (unknown vector layout)` nếu không), nên hằng số sai là an toàn: bạn chỉ không có bẫy. Phân biệt bằng `A/DOOMTRAP.TEST`.

### 2.F MPU guard page (`doom_trap.c`, `mpu_guard_enable()`)
Cần MPU ARM946E-S được thiết lập như máy này: vùng 2 = RAM `0x35` (`0x00000000`, 128 MB), vùng 7 Canon không dùng, vùng nhỏ nhất 4 KB (`GUARD_REG = 0x17`), thanh ghi quyền truy cập mở rộng `c5,c0,2/3`.
Nó kiểm tra tất cả lúc chạy và từ chối nếu khác (`MPU guard: not enabled (...)`). Xác minh trên firmware của bạn bằng cách quét `MCR p15,0,Rd,c6,cN,0` như trong [reference/MPU-GUARD.md](../reference/MPU-GUARD.md); chỉnh `rd_reg2() != 0x35u` và giới hạn `0x08000000`. Tùy chọn: engine vẫn chạy tốt khi không có nó.

### 2.G Mặc định hiệu năng và chuỗi chữ
`doom_menu_glue.h` (`dmn_init`): mặc định hiệu năng "đo tốt nhất trên ELPH 135"; `gui_doom.c` và các header: chuỗi `ELPH135` / `DOOM LAUNCHER (elph135)`. Chỉ là bề ngoài.

## 3. Những thứ KHÔNG đổi
Logic của hai engine và lớp nền của chúng (`engines/*/platform`, `engines/vanilla/src/doomgeneric_chdk.c`), ABI (`doom_chdk_abi.h`), bộ trộn (`doom_audio.c`, `pb_sound.c`), bộ tổng hợp nhạc (`doom_music.c`), logic menu (`doom_menu_glue.h`), bàn phím ảo (`doom_osk.h`), kiểm tra file, `tools/`.
Tất cả được `./run-tests.sh` chạy trên máy tính; chạy lại sau mỗi thay đổi.

## 4. Danh sách kiểm tra cho máy mới
1. `./run-tests.sh` qua. `launcher/install.sh` + `make` ra `doom.flt` không có `elf2flt unknown symbol` (nếu có: [TROUBLESHOOTING](../TROUBLESHOOTING.md)).
2. *Playback ảnh -> Games -> DOOM*: menu, đồng hồ, pin hiển thị; màu đúng.
3. RAM MAP: quét chạy được; các khối tại `BLOB_ADDR..+RAW_SIZE` là DATA/FILL, **không** bị Canon ghi lại khi bạn ở Playback (gài canary ở đó, đợi một phút: vẫn INTACT).
4. Một màn chơi chạy, phím hoạt động, `FPS counter` hợp lý, thoát được (giữ MENU, thoát từ menu tạm dừng), máy trở lại bình thường.
5. `A/DOOMTRAP.TEST` kết thúc ở launcher với `DOOM crashed: undefined instruction`; khi bẫy OFF thì crash máy (bằng chứng bẫy có tác dụng).
6. Âm thanh: `A/DOOMAUD.TXT` sạch, âm thử trong *Sound settings*, máy không đơ khi thoát (âm thanh được trả lại ở mọi đường thoát).
7. Giữ kiểm tra nhận diện firmware: từ chối chạy khi phiên bản firmware không phải bản bạn đã đo.

## 5. Khi bạn xong
Hãy mở issue/PR kèm: model, firmware, các hằng số đã đổi, phần nào chạy (theo danh sách trên) và `RAMMAP.TXT` của bạn.
