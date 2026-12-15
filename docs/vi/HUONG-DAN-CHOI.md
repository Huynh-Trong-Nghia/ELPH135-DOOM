# Hướng dẫn chơi

English: [../PLAYING.md](../PLAYING.md). Cài đặt: [CAI-DAT.md](CAI-DAT.md). Gặp lỗi: [TROUBLESHOOTING (EN)](../TROUBLESHOOTING.md).

## 1. Bắt đầu
Máy ở **Playback đang hiển thị một ảnh tĩnh** (không phải video) -> chế độ ALT của CHDK -> **Games -> DOOM**. Launcher mở menu riêng *trước* khi vào game ("menu DOOM"): đồng hồ, ngày và pin ở trên cùng.

### Menu DOOM (trước game)
| Mục | Tác dụng |
|---|---|
| **START GAME** | bắt đầu game với các file đã chọn. Bị mờ kèm lý do nếu bước kiểm tra file thấy lỗi nặng. **Bấm VIDEO trên dòng này để đổi engine**: `START GAME` = DOOM vanilla, `START GAME [BOOM]` = Boom/MBF (PrBoom). Lưu trong `DOOMENG.CFG`. |
| **CHOOSE WAD** | trình duyệt file của CHDK: chọn IWAD (`DOOM2.WAD`, `DOOM.WAD`...). Hiện `(auto)` hoặc `(chosen)`. LEFT bỏ lựa chọn. |
| **CHOOSE PWAD** | chọn WAD bản vá (map, mod), nạp chồng lên IWAD |
| **CHOOSE DEH** | chọn patch DEHACKED (`.deh` / `.bex`); `(paired)` = file `TÊN.DEH` cạnh PWAD đã được ghép tự động |
| **EXIT** (hoặc MENU) | quay về menu Games của CHDK |

Mỗi lần đổi lựa chọn, launcher kiểm tra file và in kết luận ở dưới: *Ready*, cảnh báo, hoặc lý do không chạy được (`PWAD has MAPxx maps: use DOOM2.WAD as the IWAD`, `PWAD needs GZDoom, cannot run`, `IWAD is damaged`...). Khi engine báo lỗi bạn quay lại đây và lỗi được in ra (`Last run stopped: ...`).
Ảnh nền tùy chọn: `python3 tools/make_menu_bg.py picture.jpg` -> `DOOMBG.BIN` ở thư mục gốc thẻ (chỉ dùng ảnh bạn có quyền sử dụng).

### Chọn engine
| | Vanilla (`DOOM.BIN`) | Boom / MBF (`DOOMBOOM.BIN`) |
|---|---|---|
| màn chơi | vanilla / limit-removing | **thêm màn Boom 2.02 / MBF** (ví dụ BTSX) |
| DEHACKED | có | có (cả BEX) |
| thời gian tải DOOM II | vài giây | khoảng 1 giây |
| *Detail: LOW* (hiệu năng) | có | không (chỉ vanilla) |
| âm thanh, nhạc | có | có |
| chung | save game, autosave, bàn phím ảo, gán phím, menu cheat | |

Cả hai **không** chạy mod GZDoom/ZDoom (DECORATE, ACS, UDMF, ảnh PNG): bộ kiểm tra báo trước khi bạn bắt đầu.

## 2. Điều khiển mặc định
| Phím máy ảnh | Hành động | | Phím máy ảnh | Hành động |
|---|---|---|---|---|
| UP / DOWN | tiến / lùi | | SHUTTER FULL | bắn |
| ZOOM-OUT / ZOOM-IN | quay trái / phải | | SHUTTER HALF | chạy |
| LEFT / RIGHT | đi ngang trái / phải | | MENU | Esc (menu của DOOM); **giữ 1,2 giây = thoát game** |
| SET | dùng / mở cửa / OK (cũng gửi Enter trong menu) | | PLAYBACK | **menu tạm dừng** |
| **SET, giữ 1 giây** | **bàn phím ảo** | | VIDEO | âm lượng loa 5...0 |
| *chưa gán* | đổi vũ khí tiếp / trước, bản đồ (Tab) | | HELP | còn trống |

Mọi thứ đều đổi được: **menu tạm dừng -> Settings -> Remap keys** (một phím có thể mang một hành động ngắn và một hành động giữ lâu, ví dụ SET = dùng, SET giữ = bàn phím).
**Nút ALT của CHDK thoát game ngay** (Playback hoặc Help, tùy cấu hình CHDK). Nếu ALT là Playback thì launcher tự chuyển phím mở menu sang HELP và báo bạn một lần.
*Next weapon* / *Previous weapon* mặc định chưa được gán (chủ ý: máy ảnh không còn phím rảnh). Đây là **hành động kiểu "chạm" của launcher**: khi bạn bấm phím đã gán, launcher gửi ký tự `]` (tiếp) hoặc `[` (trước) cho engine, và việc xảy ra sau đó tùy engine - engine **vanilla** gán hai ký tự này vào phím đổi vũ khí của chính nó (`doomgeneric_chdk.c`); engine **Boom** (PrBoom 2.5.0) không có phím như vậy nên `g_game.c` được vá để biến chúng thành lệnh đổi vũ khí ([../engines/prboom/PATCHES.md](../../engines/prboom/PATCHES.md)). Trạng thái trên máy ảnh: **CAM ở cả hai engine**. Hãy gán cho phím bạn không dùng trong Remap keys (ví dụ HELP, hoặc giữ lâu một phím khác), hoặc chọn vũ khí bằng phím số của bàn phím ảo (1-7).

## 3. Menu tạm dừng (PLAYBACK)
Game bị đóng băng khi menu mở; nhạc vẫn chạy. UP/DOWN di chuyển, SET chọn, LEFT/RIGHT đổi giá trị, MENU quay lại (đóng menu nếu đang ở cấp trên cùng).
```
Resume game
Cheats                  IDDQD, IDKFA, IDFA, no clip, bản đồ, cưa máy, berserk, bất tử, tàng hình, áo giáp, đèn, map, warp màn
On-screen keyboard      mở bàn phím ảo (mục 4)
Settings  >             Remap keys > · Sound settings > · Performance settings >
                        Timed autosave: OFF / 2 / 5 / 10 / 15 phút    Level-start save: ON / OFF
                        CPU fault trap: ON / OFF                       MPU guard: OFF / TOP of arena / after .bss
                        RAM for DOOM: 8 ... 40 MB                      Yield CPU to chdkptp: OFF / ON (hỏi lại trước)
                        Back
Load autosave           nạp save đầu màn hoặc autosave theo giờ (các ô ẩn) - hỏi lại trước
Exit to DOOM menu       về menu DOOM (chọn file khác) - hỏi lại trước
Exit to Games menu      thoát ra CHDK - hỏi lại trước
```
* **Remap keys** - SET trên một hành động, rồi bấm phím mới trong 6 giây. RIGHT xóa gán. **LEFT đổi thời gian giữ** (tức thì, 0,5 ... 5 giây). Phím đang dùng cho hành động khác sẽ bị lấy; phím của "Open this menu" không bị lấy được (bạn không thể tự khóa mình). Lưu ở `DOOMKEYS.CFG`.
* **Sound settings** - âm lượng loa 0-5 (0 = tắt ampli), mức hiệu ứng 0-10, mức nhạc 0-10, âm thử. Lưu ở `DOOMSND.CFG`. Phím VIDEO vẫn đổi âm lượng loa trong game.
* **Performance settings** - *Detail* LOW/HIGH (chỉ vanilla), *Display* FAST 2x (một nửa điểm ảnh, viền đen) / FULL, *Music* LIGHT (5 giọng) / FULL (9 giọng), *FPS counter*. Lưu ở `DOOMPERF.CFG`.
  **Những hàng không có tác dụng với engine đang chạy được vẽ mờ** (màu xám) và chữ trên hàng cho biết điều đó: *Detail* ở engine Boom (`(vanilla engine only)`) và *RAM for DOOM* ở engine vanilla (`(Boom engine only)`). Bạn vẫn đổi được hàng mờ; giá trị được lưu cho engine kia và dòng chân menu báo như vậy.
* **Timed autosave** - mỗi N phút game vào một **ô ẩn** ("AUTO ..."; vanilla ô 7, Boom ô 9); **Level-start save** - một giây sau khi vào màn, vào một ô ẩn khác ("LEVEL ..."; vanilla ô 6, Boom ô 8). Chỉ khi an toàn (đang trong màn, còn sống, không tạm dừng, menu đóng). Màn Load/Save của DOOM **không hiện** hai ô này, nên mọi ô save thủ công (6 ô ở engine vanilla, 8 ô ở Boom) đều còn trống cho bạn: nạp chúng ở **menu tạm dừng -> Load autosave**. `DOOMAUTO.CFG`.
* **CPU fault trap / MPU guard** - công tắc an toàn, có hiệu lực ở lần chạy DOOM kế tiếp: [reference/MPU-GUARD.md](../reference/MPU-GUARD.md). Hãy để bẫy lỗi ở ON. `DOOMSYS.CFG`.
* **RAM for DOOM** - **khuyến nghị: để mặc định 8 MB.** Số MB RAM, tính từ đầu raw buffer của Canon, mà game được dùng: **8 ... 40, mặc định 8**. LEFT / RIGHT / SET đổi từng 1 MB (hết 40 quay về 8). Lưu ở `DOOMRAM.CFG` và có hiệu lực **ở lần chạy DOOM kế tiếp**; dòng hiện `(next start)` cho tới lúc đó và `(experimental)` khi trên 23 MB. Nhiều RAM hơn chỉ có ích cho engine Boom với WAD lớn; engine vanilla bỏ qua (zone cố định 6 MB). Tới **23 MB** game vẫn nằm trong bộ đệm Canon đã dùng; **24 ... 40 MB là thử nghiệm**. Xem thêm mục 6.
  > **Lưu ý - ảnh trong Playback sau khi chơi DOOM.** Giá trị càng cao thì càng dễ xảy ra chuyện sau khi thoát DOOM, khi lướt ảnh, các ảnh ở vùng lân cận ảnh bạn đã dùng để vào DOOM báo **`Incompatible JPEG`** (nhiều khả năng DOOM đã ghi đè lên vùng nhớ bộ giải mã JPEG của Canon dùng). Lỗi này **chỉ tạm thời**: tắt máy rồi bật lại là hết. File ảnh trên thẻ không bị ảnh hưởng. Nếu thấy phiền, hãy giảm giá trị (hoặc để 8). 23 MB là mức các PWAD nặng nhất cần và nó chỉ ảnh hưởng tạm thời tới các header ảnh đó, nhưng vẫn còn một xác suất rất nhỏ là giá trị lớn ảnh hưởng tới thẻ nhớ theo cách chưa ai lường trước - nên **chỉ dùng trên 8 MB cho WAD thật sự cần, dùng xong hãy đặt lại 8.** Xem thêm: [TROUBLESHOOTING](../TROUBLESHOOTING.md), [LIMITATIONS](../LIMITATIONS.md).
* **Yield CPU to chdkptp: OFF / ON** - **mặc định OFF.** Cho phép máy tính chạy `chdkptp` (hoặc cầu nối web ở [`tools/elph135-bridge`](../../tools/elph135-bridge/README.vi.md)) nói chuyện với máy ảnh **trong khi đang chơi**. DOOM chạy trong `SpyTask` của CHDK; task USB/PTP của Canon có ưu tiên thấp hơn và chỉ có CPU khi `SpyTask` ngủ, nên nếu không nhường thì `chdkptp` đứng ngay khi vòng lặp game bắt đầu. ON làm launcher ngủ 1 ms sau mỗi khung hình (một khoảng nghỉ ngắn từ callback khung hình). Có hiệu lực **ngay** (không cần khởi động lại), lưu ở `DOOMYIELD.CFG` (`0` = OFF; bạn có thể tự ghi số 1 ... 999 ms vào đó, menu dùng 1 = sau mỗi khung hình).
  Khi chọn ON sẽ hiện **khung cảnh báo** và hỏi xác nhận: **No - keep it OFF** (con trỏ nằm sẵn ở đây; bấm MENU cũng là No) hoặc **Yes - turn it ON**. Tắt lại (OFF) thì không hỏi.
  > **Cảnh báo - có thể làm giảm hiệu năng khi chơi.** Mỗi lần ngủ lấy bớt thời gian của game nên số khung hình/giây có thể tụt, rõ nhất ở màn nặng. Hãy để OFF trừ khi bạn thật sự dùng chdkptp hoặc cầu nối khi chơi. Bản thân hộp thư điều khiển từ xa ([reference/PTP-MAILBOX.md](../reference/PTP-MAILBOX.md)) không tốn gì khi chưa có ai kết nối.

**Quit Game (menu của DOOM / F10) và các câu hỏi Yes/No khác.** Ở engine Boom, khi có câu hỏi trên màn hình, **SET (phím "use") trả lời Yes**, phím Y trên bàn phím ảo cũng vậy; MENU / Esc và N trả lời No. (Trước đây SET làm hủy Quit Game vì PrBoom chỉ nhận chữ Y.) Sau Yes game quay về menu DOOM; nếu vẫn hiện `DOOM stopped (error)`, hãy gửi `A/DOOMERR.TXT` ([TROUBLESHOOTING](../TROUBLESHOOTING.md)).

## 4. Bàn phím ảo
**Giữ SET 1 giây** (hoặc menu tạm dừng -> *On-screen keyboard*). Một bảng QWERTY phủ nửa dưới màn hình; game vẫn chạy phía sau.
| Phím máy ảnh | Trong bàn phím |
|---|---|
| mũi tên | di chuyển con trỏ (tự lặp) |
| SET | gõ phím đang chọn |
| SHUTTER HALF / FULL | Backspace / Enter |
| MENU (bấm ngắn) | đóng |
Shift, Ctrl, Alt là phím **dính**: SET làm chúng sáng xanh và chúng chỉ đi cùng phím kế tiếp. Có hàng F1-F12 (F2 save, F3 load, F11 gamma), Esc, Tab, Pause, Ins/Del/Home/End/PgUp/PgDn, mũi tên.
Phím mở bàn phím đổi được trong Remap keys (hành động *On-screen keyboard*). Chi tiết: [reference/KEYBOARD.md](../reference/KEYBOARD.md).

## 5. File game
* **IWAD**: `DOOM2.WAD`, `DOOM.WAD`, `DOOM1.WAD` (shareware), `PLUTONIA.WAD`, `TNT.WAD`, Freedoom (`FREEDOOM2.WAD`/`FREEDOOM1.WAD`, chưa thử). **Tên file quyết định engine tưởng đó là game nào**: một WAD Doom II đổi tên thành `DOOM1.WAD` sẽ dừng với `d_introa not found`. Nếu không chọn gì, dùng file đầu tiên tồn tại trong các tên đó ở thư mục gốc thẻ (nếu không có thì xem `DOOMWAD.CFG`).
* **PWAD**: tối đa 4, `DOOMPWAD.CFG`. Kiểm tra trước trên máy tính: `python3 tools/check_pwad.py MAP.WAD --iwad DOOM2.WAD`. PWAD phải thuộc đúng IWAD của nó. Map pack lớn có thể hết bộ nhớ ([LIMITATIONS](../LIMITATIONS.md)).
* **DEHACKED**: `TÊN.DEH` / `TÊN.BEX` cạnh `TÊN.WAD` được nạp tự động; file khác chọn qua CHOOSE DEH (`DOOMDEH.CFG`, tối đa 6; `NONE` = tắt).
* File *Ultimate Doom* hỏng có thể sửa bằng `tools/repair_doom_wad.py` (chỉ bản của bạn). WAD có bản quyền: không nằm trong repo này.

## 6. Ghi chú cho engine Boom
* Cài đặt lưu ở `prboom.cfg` (thư mục gốc thẻ) khi bạn thoát bình thường; xóa để đặt lại. Gamma mặc định là 0 (độ sáng gốc); **F11** trên bàn phím ảo đổi gamma 0-4.
* Đổi vũ khí tiếp/trước ở engine này do bản vá nói ở mục 2 (**CAM**); thứ tự: nắm đấm, cưa, súng lục, shotgun, super shotgun, chaingun, rocket, plasma, BFG, bỏ qua vũ khí chưa có hoặc hết đạn.
* Âm thanh: hiệu ứng và nhạc FM từ `GENMIDI`. Nhạc MIDI của một số PWAD sẽ im lặng; chưa có âm thanh nổi và đổi cao độ.
* Lần đầu vào một màn có thể lâu hơn vài giây vì bảng trong suốt `tranmap.dat` được tạo (sau đó được lưu lại).
* **Thêm bộ nhớ cho WAD lớn (nâng cao):** arena của engine Boom mặc định khoảng 7 MB. File `DOOMRAM.CFG` ở thư mục gốc thẻ, chứa một số từ 8 đến 40, cho game số MB RAM đó tính từ đầu raw buffer: `16` cho arena khoảng 15 MB. Dòng `RAM slice N MB` và `arena_used / free / peak` trong `A/DOOMLAST.TXT` cho biết bạn có bao nhiêu và WAD thật sự cần bao nhiêu.
  Tới 23 MB vẫn nằm trong bộ đệm Canon mà game đã dùng; 24..40 là thử nghiệm. Không cần sửa file: **menu tạm dừng -> Settings -> RAM for DOOM** tự ghi `DOOMRAM.CFG` (có hiệu lực ở lần chạy kế tiếp). Giá trị lớn có thể làm ảnh báo `Incompatible JPEG` sau DOOM cho tới khi tắt/bật máy (vô hại, xem lưu ý ở mục 3). **Hãy thử bộ nhớ trước** bằng *Arm RANGE* của RAM MAP và một phiên chơi dài ([reference/RAMMAP.md](../reference/RAMMAP.md)); engine vanilla bỏ qua cài đặt này (zone cố định 6 MB).

## 7. Mẹo
* Dùng **thẻ SD dự phòng**; giữ bản sao WAD ở nơi khác.
* Pin: loa và nhạc FM tốn CPU. *Performance -> Music: LIGHT* và *Display: FAST 2x* giúp khi khung hình chậm.
* Có gì lạ: xem `A/DOOMERR.TXT` và `A/DOOMLAST.TXT` ([TROUBLESHOOTING](../TROUBLESHOOTING.md)). Lỗi máy sập ngay sau khi thoát launcher với một số WAD Boom **đã được sửa** (engine từng tràn stack nhỏ của task CHDK; giờ chạy trên stack riêng 64 KB). Còn một hiện tượng nhỏ: sau DOOM, ảnh ở vùng lân cận có thể báo `Incompatible JPEG` tới khi tắt/bật máy - xem [LIMITATIONS](../LIMITATIONS.md).

## 8. Chơi từ máy tính hoặc điện thoại (cầu nối chdkptp)
Tùy chọn. Khi bật **Settings -> Yield CPU to chdkptp: ON** (đọc cảnh báo ở mục 3 trước), máy tính có thể bấm phím và, từ bước video, xem hình game qua một hộp thư RAM nhỏ mà launcher giữ khi game chạy ([reference/PTP-MAILBOX.md](../reference/PTP-MAILBOX.md)).
Phần mềm dựng sẵn là [`tools/elph135-bridge`](../../tools/elph135-bridge/README.vi.md): `bridge.py` chạy `chdkptp`, mở một trang web (nút cảm ứng hoặc bàn phím, hình trực tiếp) trong mạng của bạn và giữ máy an toàn nếu mất kết nối (nhả phím sau 1,5 giây không có trang web, sau 3 giây nhờ watchdog của launcher). Bắt đầu một ván trước, rồi mới chạy bridge. File rỗng `A/DOOMMBX.OFF` tắt hẳn hộp thư.
**Tình trạng:** **CAM** - phím từ xa, sự kiện, snapshot video 8-bit và trang web có hình trực tiếp đều đã thử trên máy ảnh và chạy tốt; cũng có test PC với bộ nhớ giả và bộ mô phỏng ([LIMITATIONS](../LIMITATIONS.md)).

## 9. Cần biết (đã thấy trên máy)
* **Bàn phím ảo làm game chậm đi nhiều** (tốc độ khung hình giảm hơn 60 % khi nó đang mở); đóng lại là tốc độ trở lại. Nguyên nhân nhiều khả năng (giả thuyết của chủ dự án, **chưa đo**): việc vẽ bàn phím chiếm CPU của DOOM.
* **Nút ALT của CHDK** thoát DOOM ngay, trừ lúc launcher đang khởi chạy engine và nạp IWAD (lúc đó không xét nút, game chỉ dừng khi nạp xong). Bấm ở menu front-end (trước khi vào game) thì cũng thoát nhưng **không** hiện dòng `DOOM EXITED` như khi thoát từ trong game.
* **Menu Cheats:** hoạt động tốt, nhưng PWAD nào đổi mã cheat thì các mục trong menu có thể không còn tác dụng; hãy tự gõ mã của PWAD đó bằng bàn phím ảo.
* **Giờ, ngày, pin** hiển thị trong menu; bố cục còn sẽ được làm lại.
* **`Incompatible JPEG`** sau DOOM và **khuyến nghị 8 MB** - xem ghi chú RAM for DOOM ở mục 3.
