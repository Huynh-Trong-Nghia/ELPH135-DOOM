# Cầu nối web cho hộp thư DOOM (ELPH 135 / IXUS 145)

English: [README.md](README.md). Thư mục này nằm trong `tools/elph135-bridge/` của dự án DOOM.

Một trang web chạy cục bộ để điều khiển DOOM trên camera từ bàn phím PC hoặc điện thoại (cùng mạng WiFi), thông qua hộp thư PTP trong launcher (giao thức version 2).

```
trình duyệt / điện thoại --HTTP--> bridge.py --dòng lệnh stdin/stdout--> chdkptp (bridge.lua) --USB/PTP--> camera (hộp thư DOOM)
```

PC làm cầu nối; sau này (mới chỉ là ý định, chưa có gì được làm hay thử) một ESP32-S3 có thể thay đúng vai trò của `chdkptp + bridge.py` (cùng giao thức hộp thư, xem `../../docs/reference/PTP-MAILBOX.md`).

**Xem màn hình game ngay trên trang web (bản A3):** trang hiện khung hình DOOM ở giữa, bạn vừa xem vừa điều khiển. Launcher chỉ chụp khung hình khi có trang đang xem (không tốn CPU lúc không xem). Nút `video: on/off` trên trang bật/tắt phần hình để tiết kiệm băng thông.

## Cần có
- Python 3.8+ (chỉ dùng thư viện chuẩn, không cần `pip install`). Kiểm tra: `py --version`.
- chdkptp r1528 (bạn đang dùng), camera chạy CHDK **và launcher DOOM bản A3** (file `gui_doom.c` trong zip này: hộp thư version 2 + video; `!mbx.test()` báo `ver=2`).
- Trong game đã bật **Settings -> Yield CPU to chdkptp** (xem bước 1 bên dưới).
- Camera nối USB. **Chỉ một chương trình dùng được camera**: đóng mọi cửa sổ chdkptp khác trước khi chạy bridge.

## Chạy
1. Trên camera: vào menu tạm dừng -> **Settings -> Yield CPU to chdkptp** và chọn **Yes** ở khung cảnh báo (mặc định là OFF; mục này **có thể làm giảm hiệu năng game**, chỉ bật khi dùng bridge/chdkptp). Sau đó vào một ván DOOM (đừng mở menu pause).
2. Trong thư mục này: `py bridge.py --chdkptp "C:\Users\Admin\Music\chdkptp-r1528\chdkptp.exe"` (hoặc sửa đường dẫn trong `run_bridge.bat` rồi bấm đúp).
3. Bridge in ra các địa chỉ, ví dụ `http://127.0.0.1:8765/?t=abc...` (trên PC) và `http://192.168.x.x:8765/?t=abc...` (trên điện thoại). Mở đúng địa chỉ có `?t=...`.
4. Thanh trên cùng của trang: chấm xanh + "camera connected, game running" nghĩa là đã thông. Chấm vàng: đang chờ ván chơi. Chấm đỏ: lỗi, xem dòng chữ.
5. Điện thoại: cùng WiFi với PC; lần đầu Windows có thể hỏi cho phép Python qua tường lửa (chọn mạng riêng/Private).

Điều khiển: nút cảm ứng (nhiều ngón cùng lúc được) hoặc bàn phím: mũi tên đi/quay, A/D đi ngang, Ctrl hoặc F bắn, Space mở/dùng, Shift chạy, 1-7 đổi súng, Esc menu, Enter, Tab bản đồ.

## Chạy trong WSL2 (Python 3.12 của bạn)
Python 3.12.3 đủ điều kiện (cần 3.8+). Trong WSL dùng `python3` thay cho `py`. Cách đơn giản nhất: **để camera ở phía Windows** và cho bridge gọi `chdkptp.exe` của Windows qua WSL (WSL chạy được file .exe của Windows, nên không cần usbipd và không cần bản chdkptp cho Linux):
```
cd /mnt/d/Downloads/elph135-bridge          # đặt thư mục này trên ổ Windows (C:, D:...), không để trong /home
python3 bridge.py --chdkptp /mnt/c/Users/Admin/Music/chdkptp-r1528/chdkptp.exe
```
- Bridge tự đổi đường dẫn `bridge.lua` sang dạng Windows (`D:/...`) cho chdkptp.exe. Nếu thư mục nằm trong hệ file Linux (`/home/...`) nó sẽ cảnh báo vì chdkptp.exe có thể không mở được file.
- Mở trang trên trình duyệt Windows bằng `http://localhost:8765/?t=...` (địa chỉ `127.0.0.1` cũng được).
- **Điện thoại là chỗ khó nhất.** WSL2 mặc định có mạng riêng (địa chỉ 172.x mà bridge in ra), điện thoại cùng WiFi không vào được. Hai cách:
  1. Windows 11 22H2 trở lên: tạo/sửa `C:\Users\Admin\.wslconfig` thêm
     ```
     [wsl2]
     networkingMode=mirrored
     ```
     rồi `wsl --shutdown` trong PowerShell và mở lại WSL. Khi đó dùng địa chỉ IP WiFi của PC (xem bằng `ipconfig`), ví dụ `http://192.168.1.5:8765/?t=...`. Có thể phải thêm luật cho phép cổng 8765 trong Windows Defender Firewall.
  2. Chuyển tiếp cổng (PowerShell chạy bằng quyền Admin; địa chỉ WSL xem bằng `wsl hostname -I` và đổi sau mỗi lần khởi động lại WSL):
     `netsh interface portproxy add v4tov4 listenport=8765 listenaddress=0.0.0.0 connectport=8765 connectaddress=<IP WSL>`
     và mở cổng 8765 trong tường lửa.
- Nếu thoát bridge bằng cách đóng cửa sổ đột ngột, `chdkptp.exe` có thể còn chạy và giữ camera: dùng Ctrl+C để thoát cho đúng, hoặc kết thúc `chdkptp.exe` trong Task Manager.
- Đây là phần mình chưa kiểm tra được trên WSL thật: chỉ thử logic đổi đường dẫn và nhánh khởi động `.exe` với một chương trình giả. Nếu không chạy, gửi mình output của `python3 bridge.py --verbose ...`.
- Muốn dùng chdkptp bản Linux trong WSL thì phải gắn camera vào WSL bằng `usbipd-win`; cách này phức tạp hơn nên mình không khuyên.

## An toàn
- Mặc định bridge sinh một token ngẫu nhiên và chỉ nhận lệnh kèm token đó. Ai có địa chỉ (kèm token) trong cùng mạng đều bấm phím được khi bridge đang chạy. Không có mã hoá HTTPS: chỉ dùng trong mạng nhà. `--no-token` tắt token (không khuyến khích).
- Mất kết nối không làm kẹt phím: trang web không gửi tín hiệu trong 1,5 giây thì bridge nhả hết phím; nếu chính bridge bị tắt đột ngột, watchdog của launcher (3 giây) nhả phím.

## Thử không cần camera
`py bridge.py --mock` giả lập hộp thư để xem giao diện. `py tests/test_bridge.py` chạy bộ kiểm tra tự động (HTTP, token, phím, dead-man, mất kết nối, khởi động lại chdkptp). Hai cách này không kiểm tra phần chạy trong chdkptp thật (xem mục dưới).

## Kiểm tra bridge.lua bằng tay trước (nên làm một lần)
`bridge.lua` chạy bên trong chdkptp (đã chạy tốt trên máy thật). Trong cửa sổ chdkptp đã `connect` và game đang chạy:
```
!dofile('D:/đường dẫn/bridge/bridge.lua')
```
Nó in `@ready` rồi chờ lệnh. Gõ từng dòng:
- `P` -> phải ra `@p <khung hình> <ticks> 1 ...` (phần cố định có thêm các số video ở cuối) (nếu ra `@err no mailbox...` thì game chưa chạy/đang pause)
- `S 419 163` -> `@ok` (nhấn rồi nhả FIRE: 419 = 0x100+0xA3 là nhấn, 163 = 0xA3 là nhả)
- `M 50` -> `@ok` (bật video), rồi `V 0` -> `@v <seq> 320 200 <rất nhiều ký tự hex>` hoặc `@v none <lý do>`; sau đó `M 0` để tắt video
- `Q` -> `@bye`
Nếu bước này chạy mà `bridge.py` không chạy, gửi mình nguyên văn lỗi và output của `py bridge.py --verbose`.

## Thử riêng phần video (không cần bridge.py)
Trong chdkptp đã `connect`, game đang chạy, đóng bridge:
```
!dofile('D:/đường dẫn/bridge/mbx.lua')
!mbx.video_test()
```
In số khung hình mới mỗi giây, MB/s của lần đọc snapshot, số lần đọc trùng và bị xé. Nếu báo `no video buffer` thì launcher không cấp phát được bộ nhớ 65 KB (trang web khi đó ghi `video (n/a)`).

## Chỉnh cho mượt hơn (video)
Mỗi lệnh PTP khi game chạy tốn khoảng một khung hình của game, nên tổng số lệnh mỗi giây là "ngân sách" chung của phím, thăm dò trạng thái và hình. Có hai núm chỉnh:
- `--video-ms N` (mặc định 50): launcher chụp tối đa mỗi N ms (không bao giờ dưới 30). Số nhỏ hơn thì ít lần đọc trùng hơn và nhiều khung hình mới hơn, đổi lại game chậm đi một chút vì phải chép 64 KB mỗi lần chụp. Thử `--video-ms 33`.
- `--video-poll-ms N` (mặc định 250): khi đang xem hình, bridge thăm dò trạng thái thưa hơn để dành lệnh PTP cho hình. Tăng lên (ví dụ 500) nếu muốn thêm khung hình; trạng thái và sự kiện phím vật lý sẽ cập nhật chậm hơn.
Ví dụ: `py bridge.py --chdkptp "..." --video-ms 33 --video-poll-ms 400`. Dùng `!mbx.video_test(33)` trong chdkptp để so sánh số khung hình mới/giây và số lần đọc trùng ở từng mức (đóng bridge trước).

## Xử lý lỗi thường gặp
| Hiện tượng | Nguyên nhân thường gặp |
|---|---|
| `cannot start chdkptp` / `chdkptp exited` | sai đường dẫn `--chdkptp`; camera chưa nối/không có driver; còn một chdkptp khác đang giữ camera |
| chấm vàng mãi | chưa vào ván chơi, đang ở menu pause, launcher cũ (version 1), hoặc có file `A/DOOMMBX.OFF` |
| `no reply from chdkptp within 3 s` | *Settings -> Yield CPU to chdkptp* đang OFF (mặc định; `A/DOOMYIELD.CFG` = 0, PTP bị bỏ đói khi game chạy); camera bận |
| trang báo `wrong or missing token` | mở địa chỉ không có `?t=...` |
| trang chạy nhưng không có hình, ghi `(n/a)` | launcher không cấp phát được bộ đệm video (hết heap CHDK), hoặc đang dùng launcher cũ chưa có video |
| hình giật | bình thường khi game nặng; khung hình bị xé do trùng lúc chụp được loại bỏ tự động, chỉ thấy FPS thấp hơn |
| điện thoại không vào được | khác mạng WiFi; tường lửa; dùng đúng IP mà bridge in ra |

## API HTTP (để dùng lại cho ứng dụng khác)
Mọi yêu cầu cần token: header `X-Token: <token>` hoặc `?t=<token>`.
- `GET /api/status?since=<id>` -> JSON: `state` (`starting|nomailbox|ok|down`), `message`, `fps`, `lat_send_ms`, `lat_poll_ms`, `held`, `frames`, `ticks`, `flags`, `cmd_rd`, `nkeys`, `evt_wr`, `wdog_ms`, `lost`, `events` (phím vật lý mới trên camera: `{id,type:1,key,down,t}`), `last_id`. Gọi định kỳ cũng chính là nhịp "còn sống" của trang web.
- `POST /api/keys` body `{"ev": [[mã_phím_DOOM, 1_nhấn_hoặc_0_nhả], ...]}` (tối đa 64, theo đúng thứ tự). `503` nếu camera chưa sẵn sàng.
- `POST /api/release` nhả mọi phím.
- `GET /api/frame?after=<id>` -> ảnh PNG (bảng màu 8 bit) của khung hình mới nhất nếu `id` lớn hơn `after` (chờ tối đa 0,4 s, hết giờ trả `204`); header `X-Seq`, `X-W`, `X-H`. Gọi endpoint này cũng là tín hiệu "đang có người xem": bridge bật video trên launcher và tự tắt sau 3 giây không ai gọi.
Mã phím DOOM: UP 173, DOWN 175, LEFT 172, RIGHT 174, strafe 160/161, USE 162, FIRE 163, ESC 27, ENTER 13, TAB 9, RUN 182, phím '1'..'7' = 49..55.

## Giao thức dòng giữa bridge.py và bridge.lua
Mỗi lệnh một dòng, mỗi lệnh đúng một dòng trả lời bắt đầu bằng `@` (mọi thứ khác chdkptp in ra bị bỏ qua).
`S w1 w2 ..` gửi từ lệnh hộp thư (thập phân) -> `@ok`; `P` -> `@p frames ticks flags cmd_rd nkeys evt_wr wdog_ms lost vflags vms vseq vw vh n raw1..rawn`; `W ms` đặt watchdog; `H` nhịp tim; `M ms` bật/tắt video (0 = tắt); `V seq` lấy khung hình mới -> `@v seq w h <hex: bảng màu 768 byte + điểm ảnh>` hoặc `@v none <same|torn|novideo|badsize>`; `Q` thoát; lỗi -> `@err ...`.

## Giới hạn đã biết
- Đã chạy tốt trên camera thật (phím, sự kiện, video 8-bit, trang web); trong video của chủ dự án, dòng trạng thái của trang cho thấy khoảng 10 fps cho luồng video và khoảng 33 fps cho game (một lần đọc, không phải benchmark).
- Video: mỗi khung hình 64.896 byte đọc bằng một lệnh PTP (đo được 4 MB/s khi game chạy). Bộ mô phỏng cho thấy luồng chạy đúng, nhưng FPS thật trên camera chưa đo (mình dự kiến cỡ 10-20 khung/giây, còn tuỳ tải game). Hình hiển thị tỉ lệ 4:3.
- Độ trễ **chưa được benchmark** (ước lượng theo thiết kế: vài chục đến ~100 ms mỗi lần bấm, một lệnh PTP mỗi khung hình khi game chạy; dòng trạng thái trong video của chủ dự án cho thấy thời gian lệnh khoảng 2-29 ms); đủ chơi thử, không dành cho đối kháng.
- Phím ở trong menu pause của launcher DOOM không nhận lệnh từ xa.
