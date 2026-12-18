# Câu 2 – Trạm neo BLE cho hệ thống định vị trong nhà

Firmware này dành cho **3 board** (BRD4180B + BRD4001A). Cả 3 board nạp **cùng một file**; khác nhau chỉ ở **NODE ID** và **tọa độ đặt board**. Hai giá trị này được gõ qua UART **một lần** và lưu vào flash.

Phát triển từ Câu 1: phần đo cảm biến, LCD, giao thức UART và lọc dữ liệu giữ nguyên. Phần thêm mới:

| Tính năng | File |
|---|---|
| NODE ID 1..4, tọa độ trạm (cm), lưu NVM3, cấu hình qua UART | `app.c`, `cfg_store.c`, `app_config.h` |
| Gói quảng bá định vị (ID, vị trí, TX power, RSSI@1m, dữ liệu cảm biến) | `ble_adv.c/h` |
| Quét thụ động các trạm khác, đo RSSI giữa các trạm (để app tự hiệu chuẩn) | `ble_peer.c/h` |
| Nhiệt độ chip EFR32: board không cắm cảm biến vẫn có dữ liệu môi trường | `chip_temp.c/h` |
| Lệnh gõ tay `#...` không cần checksum (cấu hình bằng MobaXterm) | `uart_proto.c` |
| LCD hiển thị ID trạm, tọa độ, TX, cảm biến, RSSI các trạm khác | `lcd_view.c` |

**Không dùng MPU6050.** Cảm biến ngoài được **tự phát hiện**: board cắm cảm biến nào thì quảng bá dữ liệu cảm biến đó.

---

## 1. Phân bổ phần cứng (linh kiện lấy từ Câu 1)

| Trạm | Tên BLE | Cảm biến cắm | Dữ liệu quảng bá |
|---|---|---|---|
| N1 | `IPS-N1` | MAX30102 (I2C) | Nhịp tim, SpO2, nhiệt độ chip |
| N2 | `IPS-N2` | MAX6675 + đầu dò K (SPI) | Nhiệt độ cặp nhiệt, nhiệt độ chip |
| N3 | `IPS-N3` | (không cắm) | Nhiệt độ chip |

Có thể đổi chỗ cảm biến giữa các board tùy ý, không cần sửa code. Sơ đồ nối dây giống hệt Câu 1:

- **MAX30102:** VIN→EXP_20 (3V3), GND→EXP_1, SCL→EXP_7 (PB00), SDA→EXP_9 (PB01)
- **MAX6675:** VCC→EXP_20, GND→EXP_1, SCK→EXP_11 (PD02), CS→EXP_13 (PD03), SO→EXP_6 (PC01)

---

## 2. Tạo project trong Simplicity Studio 5

### 2.1 Tạo project
1. **File → New → Silicon Labs Project Wizard**.
2. **Target Boards:** `BRD4180B` (BRD4001A tự nhận). **SDK:** Simplicity SDK **2024.6.2**. **IDE/Toolchain:** **GNU ARM v12.2.1**. Không để "No toolchain". → **Next**.
3. Ô tìm ví dụ: gõ `Empty`, chọn **Bluetooth - SoC Empty** → **Next**.
4. **Project name:** `Cau2_Project`. Bỏ tick *Use default location*, chọn thư mục `IoT_Final_Project`. Giữ *Link SDK and copy project sources* → **Finish**.

### 2.2 Cài component (mở `Cau2_Project.slcp` → tab **SOFTWARE COMPONENTS**)
Phần này giống Câu 1. Tìm theo tên trong ô Search rồi bấm **Install**:

| # | Component (đường dẫn) | Cấu hình (nút **Configure**) |
|---|---|---|
| 1 | Services → IO Stream → Driver → **IO Stream: USART** | Instance name: `vcom`. Configure: **USART1**, Baud 115200, **Flow control: None** (bắt buộc, vì PC01 là chân SO của MAX6675) |
| 2 | Platform → Board → **Board Control** | Bật **Enable Virtual COM UART** và **Enable Display** |
| 3 | Application → Utility → **Log** | Mặc định (log ra VCOM) |
| 4 | Platform → Driver → I2C → **I2CSPM** | Instance name: `sensor`. Configure: **I2C0**, SCL = **PB00**, SDA = **PB01**, Reference clock 0, Speed mode **Fast (400 kbit/s)** |
| 5 | Platform → Driver → **GLIB Graphics Library** | Mặc định |
| 6 | Platform → Driver → **GLIB driver for Memory LCD** | Mặc định |
| 7 | Platform → Board Drivers → **Memory LCD with usart SPI driver** | Mặc định (dùng USART2, PC00/PC02/PC03) |
| 8 | Bluetooth → Feature → **Legacy Scanning** | SoC Empty bản 2024.6 đã cài sẵn. Nếu chưa có thì Install |
| 9 | Bluetooth → Feature → **Legacy Advertising** | Đã có sẵn |
| 10 | Services → **NVM3 Default Instance**, **Sleeptimer** | Đã có sẵn |

Kiểm tra lại các điểm sau:
- MAX6675 không cần component: driver tự chọn USART còn trống (thường là USART0) **sau khi** LCD đã khởi tạo.
- Không cài "Simple Button" hoặc "Simple LED". Nút BTN0/BTN1 nằm trên PB00/PB01, trùng chân I2C; LED0/LED1 nằm trên PD02/PD03, trùng chân SPI.

### 2.3 Thêm thư viện toán
**Project → Properties → C/C++ Build → Settings → GNU ARM C Linker → Libraries → Add** `m` (cho `sqrt` trong `ppg_algo.c`). Làm giống Câu 1.

### 2.4 Chép code
Chép **tất cả** file `.c` và `.h` trong thư mục `Cau2_Code` vào thư mục gốc của `Cau2_Project`, **ghi đè `app.c` và `app.h`** của project mẫu. Không động vào `main.c`, `autogen/` và `config/`.

Danh sách file: `app.c app.h app_config.h ble_adv.c/h ble_peer.c/h chip_temp.c/h cfg_store.c/h data_filter.c/h i2c.c/h lcd_view.c/h max30102.c/h max6675.c/h ppg_algo.c/h uart_proto.c/h`

### 2.5 Build
Chuột phải project → **Build Project**. File nạp nằm ở `GNU ARM v12.2.1 - Default/Cau2_Project.s37`.

---

## 3. Nạp cho 3 board

Ba board mượn của giảng viên có thể đang chứa code hoặc bootloader cũ. Mỗi board làm **một lần**:

1. Cắm board → mở **Simplicity Commander** → chọn đúng J-Link của board đó.
2. **Flash → Erase chip**.
3. Nạp bootloader: tạo project mẫu **Bootloader - SoC Bluetooth AppLoader OTA DFU** cho BRD4180B, build, rồi nạp file `.s37` của bootloader. Cũng có thể nạp lại file bootloader đã build ở Câu 1.
4. Nạp `Cau2_Project.s37`. Trong Simplicity, chuột phải → **Run As → Silicon Labs ARM Program** sẽ hỏi chọn board nếu đang cắm nhiều board.

> Ứng dụng được link tại địa chỉ 0x12000. Board không có bootloader sẽ không chạy, LCD trắng.

---

## 4. Cấu hình từng trạm qua UART (MobaXterm)

1. MobaXterm → **Session → Serial**, chọn cổng *JLink CDC UART Port (COMx)* của board, tốc độ **115200**, Flow control **None**.
2. Bật hiện ký tự đang gõ: chuột phải cửa sổ terminal → **Change terminal settings → Local echo**.
3. Gõ lệnh, mỗi lệnh xong bấm **Enter**. Chữ thường cũng được, sai ký tự thì Backspace.

```
Board 1:   #SET,NODE,1        #SET,POS,0,0
Board 2:   #SET,NODE,2        #SET,POS,600,0
Board 3:   #SET,NODE,3        #SET,POS,300,600
Kiểm tra:  #GET,NODE   ->  $NODE,<id>,<x_cm>,<y_cm>,<tx_dbm>,<ref1m>,<scan>*CS
```

Tọa độ tính bằng **cm**, gốc (0,0) đặt ở một góc phòng. Đo vị trí thật của board bằng thước rồi nhập lại cho đúng. Các giá trị trên chỉ là ví dụ cho phòng 6 m × 6 m.

### Bảng lệnh

| Lệnh | Miền giá trị | Ý nghĩa |
|---|---|---|
| `#SET,NODE,<id>` | 1..4 | ID trạm; tên BLE đổi thành `IPS-N<id>` |
| `#SET,POS,<x>,<y>` | 0..5000 cm | Tọa độ trạm trên bản đồ |
| `#SET,TXP,<dBm>` | −20..10 | Công suất phát quảng bá. Mặc định 0 dBm |
| `#SET,REF,<dBm>` | −100..−20 | RSSI đo được ở 1 m. Mặc định −59 |
| `#SET,ADV,<ms>` | 100..10240 | Chu kỳ quảng bá. Mặc định 100 ms |
| `#SET,PERIOD,<ms>` | 500..60000 | Chu kỳ đo cảm biến. Mặc định 500 ms |
| `#SET,FILTER,<0/1/2>` | | Không lọc / trung bình trượt / trung vị |
| `#SET,WINDOW,<n>` | 1..10 | Số mẫu của bộ lọc |
| `#SET,MASK,<m>` | 1..7 | bit0 = MAX30102, bit1 = MAX6675, bit2 = nhiệt độ chip |
| `#SET,SCAN,<0/1>` | | Tắt/bật quét các trạm khác |
| `#SET,DEFAULT` | | Về mặc định, **giữ nguyên NODE ID** |
| `#GET,CFG` / `#GET,NODE` / `#GET,PEER` | | Đọc cấu hình / thông tin trạm / thống kê RSSI các trạm khác |

Lệnh dạng `$...*CS` có checksum như Câu 1 vẫn dùng được.

Bản tin MCU gửi ra **mỗi chu kỳ đo**:

```
$DATA,<boot>,<seq>,<uptime>,<status>,<tcT>,<hr>,<spo2>*CS    (giống Câu 1)
$ENV,<node>,<seq>,<chipT x100>*CS
$RSSI,<node>,<r1>,<r2>,<r3>,<r4>*CS                         (RSSI nghe từ trạm 1..4, NA nếu không nghe)
```

> App PC của Câu 1 sẽ ghi `$ENV`, `$RSSI`, `$NODE` vào bảng lỗi BADFMT vì không biết các loại bản tin này. Câu 2 không bắt buộc dùng app PC.

### Hiệu chuẩn RSSI@1m (nên làm trước khi demo)
1. Đặt điện thoại cách board **đúng 1 m**, cùng độ cao, không có vật cản.
2. Mở Simplicity Connect (hoặc app nhóm tự viết), đọc RSSI của `IPS-N<id>` trong khoảng 10–20 s và lấy giá trị trung bình, ví dụ −57.
3. Gõ `#SET,REF,-57` vào board đó. Làm lần lượt cho cả 3 board.

---

## 5. Định dạng gói quảng bá

Kiểu quảng bá: **legacy, scannable, non-connectable**. **Scan response** chứa tên `IPS-N<id>` và AD TX Power Level.

```
02 01 06                       Flags
19 FF FF 02                    Manufacturer Specific Data, len 25, Company 0x02FF
   <payload 22 byte>
```

| Offset | Kiểu | Trường | Ghi chú |
|---|---|---|---|
| 0 | u8 | VER | `0x02` = gói Câu 2 |
| 1 | u8 | NODE | 1..4 |
| 2 | u8 | SEQ | Tăng mỗi chu kỳ đo |
| 3 | u8 | STATUS | 0x01 PPG_OK, 0x02 TC_OK, 0x04 NO_FINGER, 0x08 FILTER_ON, 0x10 PPG_ERR, 0x20 TC_ERR, 0x40 TC_OPEN, 0x80 CHIP_OK |
| 4 | i8 | TXPWR | dBm (công suất thực tế stack đã đặt) |
| 5 | i8 | REF1M | RSSI ở 1 m |
| 6 | u16 LE | POS_X | cm |
| 8 | u16 LE | POS_Y | cm |
| 10 | i16 LE | TC | ×0.01 °C, `0x7FFF` = không có |
| 12 | u8 | HR | bpm, `0xFF` = không có |
| 13 | u16 LE | SPO2 | ×0.1 %, `0xFFFF` = không có |
| 15 | i16 LE | CHIP_T | ×0.01 °C, `0x7FFF` = không có |
| 17..20 | i8 ×4 | PEER[1..4] | RSSI trạm này nghe được từ trạm 1..4, `0x7F` = không có hoặc chính nó |
| 21 | u8 | ADV10 | Chu kỳ quảng bá / 10 ms |

Ví dụ trạm 2 ở (6,00 m; 0 m), nhiệt độ K 27,38 °C, nhiệt độ chip 31,46 °C, nghe trạm 1 ở −61 dBm và trạm 3 ở −74 dBm:

```
02 01 06 19 FF FF 02 | 02 02 2A 9A 00 C5 | 58 02 00 00 | B2 0A FF FF FF 4A 0C | C3 7F B6 7F | 14
```
- `02 02 2A 9A 00 C5`: VER = 2, NODE = 2, SEQ = 0x2A, STATUS = 0x9A (CHIP_OK, PPG_ERR, FILTER_ON, TC_OK), TX = 0 dBm, REF1M = −59
- `58 02 00 00`: X = 0x0258 = 600 cm, Y = 0
- `B2 0A FF FF FF 4A 0C`: TC = 0x0AB2 = 2738 → 27,38 °C; HR không có; SpO2 không có; CHIP = 0x0C4A = 3146 → 31,46 °C
- `C3 7F B6 7F`: PEER1 = −61, PEER2 = (chính nó), PEER3 = −74, PEER4 = không có
- `14`: chu kỳ quảng bá = 20 × 10 = 200 ms

---

## 6. Gợi ý thuật toán cho app điện thoại (Kotlin)

1. **Quét:** `ScanSettings.SCAN_MODE_LOW_LATENCY`, `CALLBACK_TYPE_ALL_MATCHES`. Lọc `manufacturerSpecificData[0x02FF]` có byte đầu bằng `0x02`.
2. **Làm mượt RSSI** của từng trạm: lấy median 5 mẫu gần nhất, sau đó lọc EMA (α ≈ 0.3) hoặc Kalman 1 chiều. Bỏ trạm không nhận được gói trong hơn 3 s.
3. **Khoảng cách:** `d = 10^((REF1M − RSSI) / (10·n))`.
4. **Tự hiệu chuẩn n:** khoảng cách thật giữa hai trạm i, j là d_ij, tính từ POS. Với mỗi cặp có PEER hợp lệ, `n_ij = (REF1M_j − PEER_i[j]) / (10·log10(d_ij))`. Lấy trung vị các n_ij rồi kẹp trong khoảng [1.6; 4.0]. Nếu chưa có cặp nào thì dùng n = 2.5.
5. **Vị trí:** quét lưới bản đồ, bước 10 cm. Chọn điểm p làm nhỏ nhất `Σ wᵢ·(‖p − aᵢ‖ − dᵢ)²` với `wᵢ = 1/dᵢ²`; trạm gần có trọng số lớn hơn. Cách này ổn định hơn giải hệ phương trình tam giác khi RSSI nhiễu.
6. **Phòng:** quy đổi p sang ô lưới (x, y) theo kích thước ô, rồi tra bảng ánh xạ ô → phòng như đề bài (Phòng 1: x = 0..3, y = 0..3, …).
7. **Giao diện:** vẽ bản đồ, 3 trạm, chấm vị trí người dùng (có vòng tròn sai số). Mỗi trạm hiển thị dữ liệu cảm biến của trạm đó (nhiệt độ, HR/SpO2, nhiệt độ chip), RSSI và khoảng cách ước lượng.

---

## 7. Kiểm thử nhanh sau khi nạp

1. **LCD:** dòng đầu là `TRAM NEO <id>`, tiếp theo là tọa độ và dữ liệu cảm biến. Dòng `RSSI N2:-xx N3:-yy` xuất hiện sau vài giây khi các trạm khác đang chạy.
2. **Simplicity Connect → Scan:** thấy `IPS-N1`, `IPS-N2`, `IPS-N3`. Mở Raw data để đối chiếu với bảng ở mục 5.
3. **Đổi node / tọa độ:** tên trên điện thoại đổi ngay, LCD cập nhật, và cấu hình còn nguyên sau khi reset board.
4. **Rút cảm biến:** LCD báo `khong co`, gói quảng bá chuyển sang giá trị `0x7FFF`/`0xFF`; quảng bá không bị dừng.
5. **Thay đổi khoảng cách giữa hai trạm (1 m, 2 m, 3 m):** `#GET,PEER` cho thấy RSSI giảm dần. Dữ liệu này dùng được cho phần kết quả trong báo cáo.
