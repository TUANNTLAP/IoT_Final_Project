# Hướng Dẫn Sử Dụng Hệ Thống Đồ Án IoT 2026 (Câu 1)

Hệ thống đo nhiệt độ cặp nhiệt K và sinh hiệu (nhịp tim, SpO2) trên kit **EFR32xG21 (`BRD4180B` + `BRD4001A`)**, hiển thị trực tiếp lên **LCD**, giao tiếp hai chiều với **App PC viết bằng C (`pc_app`)** qua **UART**, đồng bộ **SQLite + Supabase Cloud**, và quảng bá **BLE** cho **App Android (`android_app`)**.

---

## Cấu trúc thư mục

```
├── Final_Project/          ← Firmware cho EFR32xG21 (Simplicity Studio 5)
├── pc_app/                 ← App PC viết bằng C (Win32 GUI + GDI + SQLite + WinHTTP Supabase)
├── android_app/            ← App Android (Kotlin) quét gói quảng bá BLE theo Tiêu chí E
├── .github/workflows/      ← Tự động build file APK trên GitHub Actions
├── README.md               ← Tài liệu kỹ thuật chi tiết phần firmware & giao thức
└── HUONG_DAN_SU_DUNG.md    ← Tài liệu hướng dẫn chạy và demo (file này)
```

---

## Phần 1 — Nạp Firmware lên kit EFR32xG21 (`Final_Project/`)

### 1.1 Đấu nối phần cứng
- Công tắc nguồn trên mainboard `BRD4001A` gạt sang **`AEM`**.
- Cấp nguồn chung **`3V3` (`EXP_20`)** và **`GND` (`EXP_1`)** cho cả 2 cảm biến.

| Cảm biến | Giao tiếp | Chân cảm biến | Chân Header EXP (`BRD4180B`) |
|---|---|---|---|
| **MAX30102** | I2C (`I2C0`) | `SCL` / `SDA` | `EXP_7` (`PB00`) / `EXP_9` (`PB01`) |
| **MAX6675** + cặp nhiệt K | SPI (`USART0`) | `SCK` / `CS` / `SO` | `EXP_11` (`PD02`) / `EXP_13` (`PD03`) / `EXP_6` (`PC01`) |

> **Lưu ý phần cứng:**
> - Nếu module **MAX30102 bản tím** kéo áp I2C lên `1.8 V`, chuyển cầu hàn trên module sang `3V3` để EFR32 đọc được.
> - VCOM (`PA05/PA06`) trong `Final_Project/config/sl_iostream_usart_vcom_config.h` đã được cấu hình dùng **`USART1`** để nhường **`USART0`** cho MAX6675 (vì `USART1` trên EFR32MG21 không định tuyến được ra Port C/D).
> - Khi MAX6675 chạy đúng, 2 LED `LED0/LED1` trên mainboard (`PD02/PD03`) sẽ nháy nhẹ mỗi chu kỳ đo.

### 1.2 Mở, Build và nạp bằng Simplicity Studio 5
1. Mở **Simplicity Studio 5** → **File → Import...** → trỏ tới thư mục `Final_Project/`.
2. Ở bước **Import Mode**, chọn **`Copy contents`** *(tránh chọn *Link to sources* vì có thể phát sinh lỗi `No rule to make target 'all'` khi build ở workspace khác ổ đĩa)*.
3. Chuột phải vào project `Final_Project` → **Build Project** (phải ra `0 errors`).
4. Chuột phải vào project → **Run As → Silicon Labs ARM Program** để nạp xuống kit.
   - *(Nếu kit mới xóa sạch flash chưa chạy BLE, cần nạp thêm bootloader mẫu `Bootloader - SoC Bluetooth AppLoader OTA DFU` trước.)*

---

## Phần 2 — Biên dịch & chạy App PC viết bằng C (`pc_app/`)

### 2.1 Biên dịch `iot_pc.exe` (chỉ làm khi chưa có file `.exe` hoặc vừa sửa code C)
1. Cài **MSYS2 (UCRT64)** với GCC và SQLite3 (hoặc đảm bảo `gcc` nằm trong `PATH`).
2. Mở thư mục `pc_app/` và chạy **`build.bat`** → tạo ra file **`iot_pc.exe`** chạy độc lập.

### 2.2 Kết nối Supabase Cloud (3 bước)
*(Nếu bỏ qua bước này, app vẫn chạy bình thường với cơ sở dữ liệu cục bộ SQLite `iot_data.db`.)*

1. Tạo project miễn phí trên [supabase.com](https://supabase.com) → mở **SQL Editor**, dán toàn bộ nội dung file [`pc_app/schema.sql`](pc_app/schema.sql) rồi bấm **Run**.
2. Vào **Project Settings → API** (tab *Legacy anon, service_role API keys*), copy **Project URL** và key **`anon public`** (`eyJ...`).
3. Tạo file `pc_app/.env` từ [`pc_app/.env.example`](pc_app/.env.example):
   ```env
   SUPABASE_URL=https://<project-ref>.supabase.co
   SUPABASE_KEY=<anon_public_key>
   ```

### 2.3 Sử dụng `iot_pc.exe`
1. **Đóng MobaXterm / Console Serial của Simplicity Studio** trước (vì mỗi cổng COM chỉ một phần mềm mở được cùng lúc).
2. Mở **Windows Device Manager → Ports (COM & LPT)** để xem số cổng của **`JLink CDC UART Port (COMx)`** (ví dụ `COM11`). *(Tránh chọn nhầm `Standard Serial over Bluetooth link`.)*
3. Mở **`pc_app/iot_pc.exe`**:
   - Chọn đúng cổng **`COMx`** của JLink CDC → bấm **Kết nối**.
   - **Tầng 1 (KPI trực tiếp):** Xem ngay Nhiệt độ K (`°C`), Nhịp tim (`bpm`), SpO2 (`%`) và trạng thái từng cảm biến. *(Đặt nhẹ ngón tay lên MAX30102 và giữ yên ~5 giây để lên nhịp tim/SpO2.)*
   - **Tầng 2 (Cấu hình 2 chiều xuống EFR32):** Chỉnh `Chu kỳ (ms)`, `BLE (ms)`, `Lọc` (`Không lọc` / `TB trượt` / `Trung vị`), `Cửa sổ`, `Cảm biến` (`Cả hai` / `MAX30102` / `MAX6675`) → bấm **Áp dụng** (hoặc **Mặc định**). App sẽ chờ `ACK` 1 giây, tự gửi lại tối đa 3 lần và đồng bộ lại cấu hình từ `$CFG`.
   - **Tầng 3 (Đồ thị & Phân tích dữ liệu):** Chọn khoảng thời gian **`5 phút / 15 phút / 1 giờ / Tất cả`** để xem 3 đồ thị đường tách riêng, thông số **`Trung bình / Thấp nhất / Cao nhất / Độ lệch chuẩn`**, số gói mất (`SEQ_GAP`), tổng lỗi log và trạng thái đồng bộ Supabase.
   - Bấm **Xuất CSV** bất cứ lúc nào để lưu bảng dữ liệu ra file `.csv` mở bằng Excel.

---

## Phần 3 — Cài đặt & chạy App Android quét BLE (`android_app/`)

### 3.1 Tải file `.apk` cài lên điện thoại Android
1. Truy cập tab **Actions** trên repo GitHub → chọn workflow **`Build Android APK`** (lần chạy dấu tích xanh mới nhất).
2. Cuộn xuống mục **Artifacts** → tải **`iot-ble-monitor-debug-apk`**.
3. Giải nén lấy **`app-debug.apk`**, chép sang điện thoại Android và cài đặt *(bật cho phép cài từ nguồn không xác định nếu Android hỏi)*.
   - *(Hoặc mở thư mục `android_app/` bằng Android Studio để build trực tiếp.)*

### 3.2 Quét và kiểm chứng Tiêu chí E
1. Bật **Bluetooth** trên điện thoại Android (không cần ghép đôi trong Cài đặt).
2. Mở app **IoT BLE Monitor**, cấp quyền quét Bluetooth khi app hỏi → bấm **Quét BLE**.
3. Quan sát trên 1 màn hình duy nhất:
   - **3 thẻ số lớn:** Nhiệt độ K, Nhịp tim, SpO2 giải mã từ gói `IOT-N01` (`Company ID 0x02FF`).
   - **Khối Gói quảng bá BLE:** Tên thiết bị (`IOT-N01 · ID 0x01`), địa chỉ MAC, `RSSI (dBm)`, `Seq`, cờ trạng thái và chuỗi **`Raw Hex (FF 02 ...)`**.
   - **Khối Kiểm tra cập nhật & độ ổn định:** Đo **Chu kỳ quảng bá thực tế (ms)**, **Chu kỳ cập nhật mẫu (ms)**, **Tổng gói nhận**, **Mất seq** và **Độ ổn định (%)**.

---

## Phần 4 — Kịch bản Demo nhanh & Xử lý sự cố

### Kịch bản Demo khuyên dùng (2 phút)
1. **Đo – Hiển thị – Truyền – Lưu:** Chạm nhẹ đầu dò cặp nhiệt K cho nhiệt độ tăng, đặt ngón tay lên MAX30102 ~5 giây → chỉ rõ số liệu khớp nhau trên **LCD của kit**, **3 thẻ/đồ thị trên `iot_pc.exe`**, và **bảng `sensor_measurements` trên Supabase Table Editor**.
2. **Cấu hình 2 chiều & Chu kỳ BLE (Mục C, D, E):** Trên `iot_pc.exe`, đổi `Chu kỳ (ms)` sang `2000` và `BLE (ms)` sang `500` → bấm **Áp dụng** → hiện `OK: ...`, LCD cập nhật chu kỳ mới ngay, đồng thời trên **App Android** thấy `Chu kỳ quảng bá đo được` tự đổi về `~500 ms`.
3. **Độ tin cậy (Mục G):** Rút thử cáp USB rồi cắm lại (app C tự nối lại sau ~2 giây và đồng bộ `$CFG`); hoặc tắt mạng PC rồi bật lại (app C lưu `iot_data.db` với `synced = 0` và tự đẩy bù lên Supabase khi có mạng).

### Xử lý sự cố thường gặp

| Triệu chứng | Nguyên nhân & Cách xử lý |
|---|---|
| `iot_pc.exe` báo `Mạch không phản hồi ... (NOACK)` | Đang chọn nhầm cổng COM ảo (vd `Standard Serial over Bluetooth link`). Kiểm tra *Device Manager → Ports*, chọn đúng **`JLink CDC UART Port (COMx)`**. |
| Bấm **Kết nối** không mở được cổng COM | Simplicity Studio Console hoặc MobaXterm đang mở chiếm cổng COM đó → đóng chương trình serial khác rồi kết nối lại. |
| Log mạch báo `MAX6675: SO bi keo thap (0x0000)` | Kiểm tra `sl_iostream_usart_vcom_config.h` đã chuyển VCOM sang **`USART1`** chưa; kiểm tra dây `VCC/GND/SCK/CS/SO` và công tắc nguồn `AEM`. |
| Simplicity Studio báo `No rule to make target 'all'` | Do Import theo kiểu *Link to sources*. Xóa link thư mục `GNU ARM v12.2.1 - Default` trong Project Explorer hoặc Import lại bằng **Copy contents**. |
| Điện thoại không quét thấy `IOT-N01` | Bật Bluetooth + Location (trên Android ≤ 11), cấp đủ quyền quét BLE cho app, bấm **Reset** nếu trước đó nhấn nhiều lần. |
| Trên Supabase chưa thấy dữ liệu mới | Bấm **Refresh** trong *Table Editor → `sensor_measurements`*; kiểm tra đúng `SUPABASE_URL` / `SUPABASE_KEY` trong `pc_app/.env` và đã chạy `pc_app/schema.sql`. |
