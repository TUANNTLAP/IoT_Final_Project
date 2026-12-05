# Đồ án IoT 2026 – Câu 1: Hệ thống đo nhiệt độ và sinh hiệu

Bộ mã nguồn cho **phần bắt buộc (Câu 1)**:

- EFR32xG21 đọc **2 cảm biến khác chuẩn giao tiếp**:
  - **MAX30102 qua I2C**: nhịp tim và SpO2, tính bằng thuật toán xử lý tín hiệu PPG.
  - **MAX6675 qua SPI**: nhiệt độ cặp nhiệt K.
- Kết quả đo được:
  - hiển thị trên **LCD**;
  - gửi lên **PC qua UART** (có đóng khung và checksum);
  - **quảng bá qua BLE**.
- **App PC viết bằng C** cấu hình thiết bị hai chiều và lưu dữ liệu vào **SQLite**.

> Nhịp tim/SpO2 chỉ mang tính tham khảo cho đồ án, **không dùng cho mục đích y tế**.

```
Cau1_Code/
├── README.md                ← file này
├── firmware/                ← chép vào project Simplicity "Bluetooth - SoC Empty"
│   ├── app.c / app.h        ← luồng chính, xử lý lệnh PC, sự kiện BLE
│   ├── app_config.h         ← cấu hình mặc định, giới hạn, kiểu dữ liệu chung
│   ├── i2c.c / i2c.h        ← đọc/ghi thanh ghi qua I2CSPM
│   ├── max30102.c / .h      ← driver MAX30102: cấu hình thanh ghi, đọc FIFO, phát hiện tràn
│   ├── ppg_algo.c / .h      ← thuật toán nhịp tim + SpO2 (lọc thông dải, tìm đỉnh, tỉ số R)
│   ├── max6675.c / .h       ← driver MAX6675: SPI bằng USART đồng bộ, kiểm tra khung 16 bit
│   ├── data_filter.c / .h   ← lọc: không lọc / trung bình trượt / trung vị
│   ├── uart_proto.c / .h    ← giao thức khung $...*CS, ACK/NAK
│   ├── lcd_view.c / .h      ← hiển thị LCD bằng GLIB
│   ├── ble_adv.c / .h       ← gói quảng bá chứa dữ liệu cảm biến (theo Lab 5)
│   └── cfg_store.c / .h     ← lưu cấu hình vào flash (NVM3), giữ qua reset
├── pc_app/                  ← ứng dụng PC (C, Windows)
│   ├── src/                 ← main.c, protocol.c, database.c, serial_win.c, ...
│   ├── third_party/         ← đặt sqlite3.c + sqlite3.h vào đây
│   ├── build_mingw.bat / build_msvc.bat / CMakeLists.txt
└── _cu_khong_dung/          ← driver MPU6050 + DHT22 của phương án cũ (tham khảo)
```

---

## 1. Phần cứng và nối dây

| Thiết bị | Ghi chú |
|---|---|
| BRD4180B + BRD4001A | Cắm USB vào PC. Công tắc nguồn trên mainboard để ở **AEM** |
| MAX30102 | Module I2C, địa chỉ **0x57**, PART_ID = 0x15 |
| MAX6675 + đầu dò cặp nhiệt K | Module SPI chỉ đọc (SO, SCK, CS). Dây đỏ (+), dây xanh (−) vào cọc vít |

| Tín hiệu | Chân EFR32 | Header EXP | Nối tới |
|---|---|---|---|
| 3V3 | – | **EXP_20** | VIN/VCC của MAX30102 **và** MAX6675 (chia qua breadboard) |
| GND | – | **EXP_1** | GND của cả hai module |
| I2C SCL | PB00 | **EXP_7** | SCL của MAX30102 |
| I2C SDA | PB01 | **EXP_9** | SDA của MAX30102 |
| SPI SCK | PD02 | **EXP_11** | SCK của MAX6675 |
| SPI CS | PD03 | **EXP_13** | CS của MAX6675 |
| SPI MISO | PC01 | **EXP_6** | SO của MAX6675 |

Các chân đã bị dùng trên BRD4180B, theo UG427 (đừng nối gì vào):

- PC00, PC02, PC03 (EXP_4/8/10): SPI của LCD.
- PA05, PA06 (EXP_12/14): UART VCOM.
- PD04: bật LCD và VCOM.

> ⚠ **Lưu ý:**
> - **Module MAX30102 bản màu tím** thường kéo trở SDA/SCL lên **1.8 V**. EFR32 chạy 3.3 V sẽ không đọc được mức cao (báo NACK). Hãy đo điện áp chân SDA khi chưa cắm vào kit. Nếu thấy ~1.8 V, chuyển jumper/cầu hàn trên module sang 3V3.
> - PB00/PB01 cũng nối với **nút BTN0/BTN1**. Không nhấn khi đang chạy, và không cài component "Simple Button".
> - PD02/PD03 vốn nối **LED0/LED1**, nên 2 LED sẽ nháy mỗi lần đọc MAX6675. Đây là hiện tượng bình thường.
> - Header EXP của BRD4180B chỉ còn đúng các chân trên. Không còn chỗ cho cảm biến thứ 3 nếu không hàn vào pad breakout.
> - SPI của MAX6675 dùng **USART riêng**, không chung bus với LCD. Firmware **tự chọn USART còn trống** sau khi VCOM và LCD đã khởi tạo (log in ra `MAX6675: SPI tren USARTx`).

---

## 2. Tạo project và cài đặt trên Simplicity Studio 5

### 2.1 Tạo project
1. Mở Simplicity Studio 5 và chọn board **EFR32xG21 2.4 GHz 20 dBm Radio Board (BRD4180B)**.
2. SDK: **Simplicity SDK Suite v2024.6.2** (giống các Lab).
3. **EXAMPLE PROJECTS & DEMOS** → tìm `soc empty` → **Bluetooth - SoC Empty** → *Create*.
   - Cần đúng loại Bluetooth project, **không** dùng "Empty C Project", vì phải có BLE stack.
4. Chép **toàn bộ file trong `firmware/`** vào thư mục gốc của project:
   - kéo thả vào Project Explorer → chọn *Copy files* → **Overwrite** `app.c` và `app.h`;
   - **giữ nguyên `main.c`** của project.

### 2.2 Cài component (double-click file `.slcp` → **SOFTWARE COMPONENTS**)

| # | Tìm kiếm | Component | Thao tác / cấu hình |
|---|---|---|---|
| 1 | `iostream usart` | **IO Stream: USART** | *Install*, giữ instance name **`vcom`** → *Configure*: Baud rate **115200**, Flow control **None**, giữ bật *"Restrict the energy mode to allow the reception"* (để UART nhận được lệnh khi MCU ngủ) |
| 2 | `board control` | **Board Control** | *Configure* → bật **Enable Virtual COM UART** và **Enable Display** |
| 3 | `log` | **Log** (Application › Utility) | *Install* (dùng `app_log_info()`…) |
| 4 | `i2cspm` | **I2CSPM** | *Install*, đặt instance name **`sensor`** (bắt buộc đúng tên này, code dùng `sl_i2cspm_sensor`) → *Configure*: Module **I2C0**, SCL **PB00**, SDA **PB01**, Speed **Fast mode (400 kbit/s)** (MAX30102 hỗ trợ 400 kHz, đọc FIFO nhanh hơn) |
| 5 | `usart` | **USART** (Platform › Peripheral) | Thường đã có sẵn khi cài IO Stream. Cần cho `em_usart` (SPI của MAX6675) |
| 6 | `memlcd` | **Memory LCD with usart SPI driver** | *Install*. Chân LCD được tự cấu hình theo BRD4180B. Kiểm tra component này **không dùng chung USART** với IO Stream `vcom`. Phải chừa lại ít nhất 1 USART cho MAX6675 |
| 7 | `glib` | **GLIB Graphics Library** | *Install* |
| 8 | `dmd` hoặc `glib driver` | **GLIB driver for Memory LCD** | *Install* (cung cấp `DMD_init`) |
| 9 | `sleeptimer` | **Sleep Timer** | Thường đã có sẵn trong SoC Empty, chỉ cần kiểm tra |
| 10 | `nvm3` | **NVM3 Default Instance** | Thường đã có sẵn, dùng để lưu cấu hình |
| 11 | `legacy advertis` | **Legacy Advertising** (Bluetooth › Feature) | Thường đã có sẵn, dùng `sl_bt_legacy_advertiser_*` |

> Tên hiển thị có thể khác vài chữ tùy bản SDK. Cứ tìm theo từ khóa ở cột 2.
> Sau khi Install, Simplicity tự sinh lại các file trong `autogen/` và `config/`.

### 2.3 Build và nạp
1. Chuột phải vào project → **Build Project**. Phải ra 0 lỗi.
   - Nếu báo `undefined reference to sqrtf`: vào *Project Properties → C/C++ Build → Settings → GNU ARM C Linker → Libraries* → thêm `m`.
2. Chuột phải → **Run As → Silicon Labs ARM Program**.
   - Lần đầu, nếu board đã bị xóa flash, nạp thêm **bootloader**: tạo project mẫu "Bootloader - SoC Bluetooth AppLoader OTA DFU" hoặc dùng *Flash Programmer*.

### 2.4 Kiểm tra nhanh bằng MobaXterm
Serial: cổng **JLink CDC UART Port**, 115200, 8 data bit, No parity, 1 stop bit.
Chỉ mở **một** chương trình serial tại một thời điểm.

Khi chạy sẽ thấy:
```
[I] === Do an IoT 2026 - Cau 1 (FW 2.0) ===
[I] MAX6675: SPI tren USART2 @ 1000000 Hz
[I] MAX30102: san sang (REV_ID=0x..)
$BOOT,3,2.0*..
$CFG,1000,1000,1,4,3*..
$DATA,3,1,1001,11,2875,72,975*08
```
Có thể gõ tay các lệnh sau (đã tính sẵn checksum) rồi Enter:

| Lệnh | Ý nghĩa |
|---|---|
| `$PING*10` | Kiểm tra kết nối |
| `$GET,CFG*38` | Đọc cấu hình |
| `$SET,PERIOD,1000*46` | Chu kỳ đo 1000 ms |
| `$SET,PERIOD,5000*42` | Chu kỳ đo 5000 ms |
| `$SET,ADV,500*24` | Chu kỳ quảng bá 500 ms |
| `$SET,FILTER,2*70` | Lọc trung vị |
| `$SET,WINDOW,4*7A` | Cửa sổ lọc 4 mẫu |
| `$SET,MASK,1*67` | Chỉ đo MAX30102 (nhịp tim + SpO2) |
| `$SET,MASK,2*64` | Chỉ đo MAX6675 (cặp nhiệt) |
| `$SET,DEFAULT*25` | Khôi phục mặc định |

---

## 3. Giao thức UART (mục C trong phiếu chấm)

Khung bản tin: `$<trường>,<trường>,...*<CS>\r\n`.

- `CS` = XOR tất cả ký tự giữa `$` và `*`, viết 2 chữ số hex.
- Dòng không có `$` là log của `app_log`; app PC chỉ hiển thị, không xử lý.

| Hướng | Bản tin | Mô tả |
|---|---|---|
| MCU→PC | `BOOT,<boot_id>,<fw>` | Khởi động. `boot_id` tăng mỗi lần reset (lưu NVM3) |
| MCU→PC | `CFG,<period>,<adv>,<filter>,<window>,<mask>` | Cấu hình hiện tại, gửi lại sau mỗi lần thay đổi để PC đồng bộ |
| MCU→PC | `DATA,<boot>,<seq>,<uptime_ms>,<status>,<tcT>,<hr>,<spo2>` | Mỗi chu kỳ đo. `tcT` ×0.01 °C; `hr` bpm; `spo2` ×0.1 %; `NA` nếu tắt hoặc chưa có |
| PC→MCU | `SET,<PERIOD\|ADV\|FILTER\|WINDOW\|MASK>,<giá trị>` / `SET,DEFAULT` | Đặt cấu hình (kiểm tra giới hạn, lưu flash) |
| MCU→PC | `ACK,<tên>,<giá trị>` / `NAK,<tên>,<lý do>` | Lý do: `BADCS`, `BADFMT`, `UNKNOWN`, `RANGE`, `TOOLONG`, `BLE`, `FLASH` |
| PC→MCU | `GET,CFG` · `PING` | Đọc cấu hình · kiểm tra liên kết (`PONG,<boot>,<uptime>`) |

Giới hạn cấu hình:

| Tham số | Giới hạn |
|---|---|
| Chu kỳ đo | 500–60000 ms |
| Chu kỳ quảng bá | 100–10240 ms |
| Bộ lọc | 0 = không, 1 = TB trượt, 2 = trung vị |
| Cửa sổ lọc | 1–10 mẫu |
| Mask | 1 = MAX30102, 2 = MAX6675, 3 = cả hai |

Cờ `status` (bit):

| Bit | Giá trị | Ý nghĩa |
|---|---|---|
| 0 | 1 | Nhịp tim/SpO2 hợp lệ |
| 1 | 2 | Nhiệt độ cặp nhiệt hợp lệ |
| 2 | 4 | Không có ngón tay trên MAX30102 |
| 3 | 8 | Đang lọc |
| 4 | 16 | MAX30102 lỗi |
| 5 | 32 | MAX6675 lỗi khung/bus |
| 6 | 64 | Hở mạch cặp nhiệt |

**Xử lý lỗi phía firmware:**

- Sai checksum hoặc định dạng → NAK.
- Ký tự `$` luôn bắt đầu khung mới, nên firmware tự đồng bộ lại nếu khung trước bị mất.
- Lệnh ngoài giới hạn → NAK `RANGE`, cấu hình cũ giữ nguyên.
- MAX30102:
  - kiểm tra PART_ID;
  - mọi thanh ghi cấu hình đều được ghi rồi **đọc lại để xác nhận**;
  - phát hiện **tràn FIFO** (OVF_COUNTER);
  - lỗi I2C → tự khởi tạo lại sau 5 s;
  - phát hiện không có ngón tay (mức DC kênh IR thấp) và tín hiệu quá yếu.
- MAX6675:
  - kiểm tra **khung 16 bit**: bit D15 và D1 phải bằng 0, `0xFFFF` = không có module, `0x0000` = bus bị kéo thấp;
  - **hở mạch cặp nhiệt** (bit D2);
  - không đọc sớm hơn 220 ms, vì đọc sớm sẽ hủy lần chuyển đổi đang chạy.

**Thuật toán nhịp tim / SpO2** (`ppg_algo.c`):

1. MAX30102 lấy mẫu 100 Hz, trung bình 4 mẫu → **25 mẫu/s**. Cửa sổ phân tích 4 s (100 mẫu), tính lại mỗi giây.
2. Lọc thông dải cho cả kênh đỏ và IR: làm trơn 4 điểm, rồi trừ đường nền trượt 1 s.
3. **Nhịp tim**:
   - tìm đỉnh trên tín hiệu IR (đã đảo dấu);
   - khoảng cách tối thiểu giữa 2 đỉnh 0,32 s;
   - lấy trung bình các khoảng cách nằm trong ±25 % trung vị.
4. **SpO2**: tính R = (AC_đỏ/DC_đỏ)/(AC_IR/DC_IR), rồi SpO2 = −45,060·R² + 30,354·R + 94,845 (công thức thực nghiệm của Maxim).
5. Đã thử trên tín hiệu PPG giả lập: nhịp tim sai lệch ≤ 1 bpm (60–150 bpm). SpO2 sai lệch ≤ 1 % khi tín hiệu tốt, ~3 % khi tín hiệu yếu/nhiễu.
6. Bộ lọc chọn từ PC (trung bình trượt/trung vị) áp lên kết quả cuối cùng.

**Khi demo:**

- Đặt ngón tay nhẹ và **giữ yên ~5 s** (đủ 4 s dữ liệu đầu).
- Ấn mạnh quá sẽ chặn mạch máu và làm tín hiệu yếu đi.

---

## 4. Gói quảng bá BLE (mục E)

- Tên thiết bị: **`IOT-N01`** (đổi trong `app_config.h`).
- Chế độ: non-connectable.
- Chu kỳ quảng bá: cấu hình được từ PC.
- Dữ liệu cảm biến nằm trong trường **Manufacturer Specific Data** (type `0xFF`), Company ID `0x02FF` giống Lab 5.
- Các số đều là **little-endian**.

| Byte | Nội dung | Ví dụ |
|---|---|---|
| 0–1 | Company ID `FF 02` | `FF 02` |
| 2 | ID thiết bị | `01` |
| 3 | seq (8 bit thấp) | `2A` |
| 4 | status | `0B` |
| 5–6 | Nhiệt độ cặp nhiệt, int16 ×0.01 °C (`0x7FFF` = không có) | `3B 0B` → 0x0B3B = 2875 → **28.75 °C** |
| 7 | Nhịp tim, uint8, bpm (`0xFF` = không có) | `48` → **72 bpm** |
| 8–9 | SpO2, uint16 ×0.1 % (`0xFFFF` = không có) | `CF 03` → 975 → **97.5 %** |

**Kiểm tra bằng điện thoại:**

1. Bật Bluetooth và Location.
2. Mở **Simplicity Connect** → *Scan* → tìm `IOT-N01`.
3. Mở phần *Manufacturer Specific Data* sẽ thấy chuỗi dạng `0x01 2A 0B 3B 0B 48 CF 03`.
4. Hơ nóng đầu dò cặp nhiệt hoặc đặt/bỏ ngón tay, rồi quan sát các byte thay đổi.

---

## 5. Ứng dụng PC (C + SQLite)

### 5.1 Build trên Windows
1. Tải SQLite amalgamation (xem `pc_app/third_party/README.txt`), chép `sqlite3.c` và `sqlite3.h` vào `pc_app/third_party/`.
2. Chọn một trong các cách build:
   - **MinGW-w64 (gcc)**: chạy `build_mingw.bat`.
   - **Visual Studio**: mở *Developer Command Prompt for VS* → chạy `build_msvc.bat`. Hoặc *Open Folder* (CMake).
3. Xem cổng COM trong *Device Manager → Ports* (mục **JLink CDC UART Port (COMx)**), rồi chạy:
   ```
   iot_pc.exe COM6 iot_data.db
   ```
   **Tắt MobaXterm / Console của Simplicity trước**, vì mỗi cổng COM chỉ mở được bởi một chương trình.

### 5.2 Chức năng
- **Hiển thị dữ liệu trực tiếp** mỗi chu kỳ đo. Gõ `v` để bật/tắt, `l` để bật/tắt log của MCU.
- **Cấu hình hai chiều** (menu 1–7): chu kỳ đo, chu kỳ quảng bá BLE, bộ lọc, cửa sổ lọc, chọn cảm biến, khôi phục mặc định.
  - Mỗi lệnh chờ **ACK 1 s, tự gửi lại tối đa 3 lần**, hiển thị lý do khi bị NAK.
  - Sau lệnh, MCU gửi `CFG` để PC đồng bộ.
- **Tự kết nối lại** khi rút/cắm cáp USB (thử lại mỗi 2 s), rồi tự đồng bộ cấu hình.
- **Cảnh báo mất dữ liệu** nếu quá 3 chu kỳ không nhận được `DATA` (sau đó gửi `PING`).
- **CSDL SQLite** (`iot_data.db`):
  - `measurements`: có timestamp; các cột `tc_temp`, `heart_rate`, `spo2`; **UNIQUE(boot_id, seq)** để chống trùng; NULL khi cảm biến tắt hoặc chưa có kết quả.
  - `config_log`: lịch sử thay đổi cấu hình.
  - `error_log`, ghi các loại lỗi sau:

    | Loại | Ý nghĩa |
    |---|---|
    | `BADCS` | Sai checksum |
    | `BADFMT` | Sai định dạng khung |
    | `DUPLICATE` | Gói trùng |
    | `OUTOFRANGE` | Giá trị ngoài dải đo |
    | `SEQ_GAP` | Mất gói (nhảy số thứ tự) |
    | `TIMEOUT` | Quá lâu không nhận dữ liệu |
    | `DISCONNECT` | Mất kết nối cổng COM |
    | `NOACK` | Thiết bị không phản hồi lệnh |
- **Truy vấn:**
  - `8` – thống kê min/max/trung bình theo khoảng thời gian;
  - `9` – N bản ghi gần nhất (lọc theo cảm biến);
  - `f` – lọc theo thời gian + cảm biến;
  - `e` – xuất CSV;
  - `s` – tỉ lệ mất gói theo từng phiên boot và thống kê lỗi.
- Mở file `.db` bằng **DB Browser for SQLite** để chụp minh chứng cho báo cáo.

---

## 6. Đối chiếu phiếu chấm

| Mục | Đã đáp ứng trong code | Mức nhắm tới |
|---|---|---|
| A. Cảm biến (2.0) | **MAX30102 (I2C)**: cấu hình thanh ghi + đọc lại xác nhận, FIFO, phát hiện tràn, thuật toán HR/SpO2. **MAX6675 (SPI)**: tự viết driver USART đồng bộ, định tuyến chân bằng thanh ghi, kiểm tra khung, hở mạch | 0.7 + 0.7–1.0 (SPI lên 1.0 nếu GV tính kiểm tra khung là "đồng bộ khung + xử lý lỗi") |
| B. Mạch (1.0) | Bảng nối chân ở mục 1. Nhóm cần vẽ **sơ đồ nguyên lý** (Fritzing/KiCad/draw.io) cho báo cáo | 1.0 nếu có sơ đồ |
| C. UART + app C (1.5) | Hai chiều, đóng khung + checksum, ACK/NAK, gửi lại, tự kết nối lại, đồng bộ cấu hình | 1.5 |
| D. LCD (1.0) | Nhiệt độ K + nhịp tim + SpO2 + chu kỳ đo + cấu hình, đổi từ PC cập nhật ngay, vẽ không chặn vòng lặp | 1.0 |
| E. BLE (1.0) | Tên + dữ liệu thật, chu kỳ đổi được từ PC, cập nhật mỗi lần đo | 1.0 |
| F. CSDL (1.5) | SQLite cục bộ: thiết kế bảng, lọc thời gian/cảm biến, thống kê, xử lý trùng/lỗi | **F2 = 0.7** (muốn 1.1–1.5 phải chuyển lên server/cloud) |
| G. Demo (1.0) | Log lỗi, tỉ lệ mất gói, cấu hình giữ qua reset (NVM3), tự phục hồi khi rút cáp/cảm biến | 0.8–1.0 |

Để tăng mục F sau này: thêm module upload lên MySQL/PostgreSQL trên server hoặc Supabase/Firebase (REST API qua libcurl). Phần `database.c` đã tách riêng nên chỉ cần thêm lớp đồng bộ.

---

## 7. Sự cố thường gặp

| Triệu chứng | Cách xử lý |
|---|---|
| `MAX30102: khong phan hoi (NACK)` | Đảo SCL/SDA? GND chung? **Module kéo trở lên 1.8 V** (xem mục 1)? I2CSPM đúng PB00/PB01? |
| `MAX30102: PART_ID = 0x..` | Không phải MAX30102 (vd MAX30100 có PART_ID 0x11, thanh ghi khác) |
| Nhịp tim nhảy loạn / mãi "đang đo" | Giữ ngón tay yên, ấn nhẹ, che ánh sáng; tăng `CFG_LED_PA` trong `max30102.c` (vd 0x3F) nếu IR DC thấp |
| `MAX6675: khong co cam bien (0xFFFF)` | Sai chân SO (phải EXP_6), chưa cấp nguồn, CS chưa nối (EXP_13) |
| `MAX6675: ho mach cap nhiet` | Chưa vặn chặt đầu dò K vào cọc vít của module |
| `MAX6675: khong con USART trong` | LCD và VCOM đã chiếm hết USART. Kiểm tra cấu hình memlcd/iostream, đặt `MAX6675_USART_INDEX` thủ công |
| LCD trắng | Board Control → bật *Enable Display*. Kiểm tra đã cài GLIB + driver memlcd |
| Không gõ lệnh được qua UART | IO Stream USART: bật *Restrict energy mode to allow reception*. Đóng các chương trình serial khác |
| Build lỗi `sl_i2cspm_sensor` undeclared | Instance I2CSPM phải tên `sensor` (hoặc sửa `APP_I2C_INSTANCE` trong `i2c.h`) |
| Không thấy BLE trên điện thoại | Bật Location; xem log `BLE: quang ba ...`; nạp bootloader nếu app không chạy |
