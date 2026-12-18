# Kế hoạch App Android định vị trong nhà BLE – Câu 2

Bản 12/12/2026 · Bản gốc (có ô trạng thái cập nhật được): https://claude.ai/artifact/Dw1jseKrX8ghcXGijVjAYP

> File này là bản sao để thành viên và AI agent đọc trong repo. Khi kế hoạch thay đổi, sửa bản gốc rồi xuất lại file này.

## 1. Mục tiêu và tiêu chí hoàn thành

Nhóm thêm màn hình **"Định vị trong nhà"** vào app Android đang có (`android_app`, package `com.iot.blemonitor`). Màn hình này quét 3 trạm neo `IPS-N1..N3`, ước lượng vị trí người dùng trên bản đồ 4 phòng và hiển thị dữ liệu cảm biến tại từng trạm. Đây là phần điện thoại của Câu 2 (điểm cộng 2,0 trong phiếu chấm). Phần firmware trạm neo đã xong, nằm trong `Final_Project_Cau2`.

App được coi là **xong** khi đạt cả 8 tiêu chí sau:

1. Thấy cả 3 trạm trong vòng 3 s sau khi bấm Quét. Mỗi trạm hiển thị RSSI đã lọc, khoảng cách ước lượng và thời gian từ gói cuối.
2. Giải mã đúng 100% gói 22 byte theo mục 4. Unit test đối chiếu với gói mẫu lấy từ firmware.
3. Vị trí người dùng (chấm + vòng sai số) cập nhật ít nhất 2 lần/giây trên bản đồ vẽ theo tỉ lệ.
4. Kết luận đúng phòng (Phòng 1–4) khi người dùng đứng yên ở giữa phòng 5 s, đúng ít nhất 8/10 lần thử.
5. Dữ liệu cảm biến của 3 vị trí hiển thị trực quan: nhiệt độ cặp nhiệt K, HR/SpO2, nhiệt độ chip. Trường không có thì hiện "—".
6. Có màn hình Hiệu chuẩn: đặt RSSI@1m, hệ số suy hao n (tự động hoặc tay), kích thước ô lưới, bảng phòng. Giá trị lưu lại sau khi tắt app.
7. Màn hình Câu 1 vẫn chạy như cũ. App không đọc nhầm gói Câu 2 thành gói Câu 1.
8. APK build được bằng GitHub Actions hiện có, unit test pass. Kèm 1 video demo đi qua 4 phòng.

Ngoài phạm vi: kết nối GATT, lưu cloud, định vị 3D, chạy nền khi tắt màn hình.

## 2. Hiện trạng và đầu vào

Firmware trạm neo đã có. App Android hiện chỉ đọc được gói Câu 1, nên việc của kế hoạch này là thêm phần định vị vào app.

| Thành phần | Vị trí trong repo | Trạng thái | Ghi chú cho người làm app |
| --- | --- | --- | --- |
| Firmware trạm neo | `Final_Project_Cau2/` | Build được, chưa commit lên git | Cùng một file nạp cho 3 board. Mỗi board được gán ID và tọa độ qua lệnh UART `#SET,NODE` và `#SET,POS` |
| Đặc tả gói và lệnh UART | `Final_Project_Cau2/README_CAU2.md` | Xong | Nguồn chuẩn duy nhất cho định dạng gói. App phải khớp file này |
| App Android Câu 1 | `android_app/` | Chạy được, có APK trên CI | Kotlin 2.0.21, AGP 8.7.3, minSdk 26, compileSdk 35, View + ViewBinding, chưa dùng coroutines |
| Bộ quét BLE | `BleScannerController.kt` | Dùng lại được | Đã có `SCAN_MODE_LOW_LATENCY`, `ALL_MATCHES`, xử lý quyền và lỗi |
| Bộ giải mã Câu 1 | `BlePacketDecoder.kt` | **Cần sửa** | Hiện nhận mọi payload `0x02FF` dài ≥ 8 byte, nên sẽ đọc nhầm gói Câu 2 (22 byte, byte đầu `0x02`) thành gói Câu 1 có ID = 2 |
| CI build APK | `.github/workflows/build-android-apk.yml` | Dùng lại | Chạy `gradle testDebugUnitTest assembleDebug` |

Những gì firmware phát ra mà app dùng:

- **Chu kỳ quảng bá** 200 ms mặc định (đổi được 100–10240 ms). Loại quảng bá: scannable, non-connectable. Tên `IPS-N<id>` nằm trong scan response.
- **Công suất phát** cố định, mặc định 0 dBm, có ghi trong gói. **RSSI@1m** (REF1M) mặc định −59 dBm, hiệu chuẩn bằng `#SET,REF`.
- **Tọa độ trạm** (cm) nằm ngay trong gói, nên app không cần ghi cứng vị trí trạm. Mặc định: N1 (0, 0), N2 (600, 0), N3 (300, 600), tương ứng phòng 6 m × 6 m.
- **PEER\[1..4\]**: RSSI mà mỗi trạm nghe được từ các trạm khác. Dùng để app tự tính hệ số suy hao n của căn phòng (mục 5).
- **Phân bổ cảm biến**: N1 có MAX30102 (nhịp tim, SpO2), N2 có MAX6675 (nhiệt độ cặp nhiệt K), N3 không cắm cảm biến ngoài. Cả 3 trạm đều có nhiệt độ chip.

Việc phải làm trước khi bắt đầu (người phụ trách firmware): commit `Final_Project_Cau2` lên nhánh `main`, bỏ qua thư mục build `GNU ARM v12.2.1 - Default/` và `_to_delete/`.

## 3. Kiến trúc ứng dụng và luồng dữ liệu

App chia thành 3 lớp: `ips.core` (Kotlin thuần, làm toàn bộ việc tính toán), `ips.data` (lưu cấu hình, ghi log) và `ips.ui` (màn hình). Bộ quét BLE của Câu 1 được dùng lại, không viết mới.

![Kiến trúc app: 3 lớp, 5 khâu xử lý](cau2_kien_truc_app.png)

Gói đi theo chiều mũi tên: bộ quét chỉ đẩy gói vào `IpsEngine`, còn 5 khâu tính toán chạy mỗi 500 ms và trả về một `IpsSnapshot` cho giao diện vẽ. `PositionSolver` (ô được tô màu) là khâu quyết định độ chính xác. Màn hình Hiệu chuẩn ghi vào `ips.data`, và engine đọc cấu hình từ đó.

## 4. Giải mã gói BLE

Một gói là gói trạm neo khi đủ 3 điều kiện: có Manufacturer Data với company `0x02FF`, payload đúng **22 byte**, và byte 0 bằng `0x02`. Gói không đủ 3 điều kiện thì bỏ qua, không báo lỗi. Lấy payload bằng `scanRecord.getManufacturerSpecificData(0x02FF)`. Android đã bỏ 2 byte company, nên bảng dưới đếm offset từ sau company. Số nhiều byte là little-endian.

| Offset | Kiểu | Trường | Giá trị "không có" | Quy đổi trong app |
| --- | --- | --- | --- | --- |
| 0 | u8 | VER | — | Phải bằng `0x02` |
| 1 | u8 | NODE | — | 1..4. Ngoài khoảng này thì bỏ gói |
| 2 | u8 | SEQ | — | Tăng mỗi chu kỳ đo (1 s), quay vòng 255 → 0. Nhiều gói cùng SEQ là bình thường |
| 3 | u8 | STATUS | — | Cờ bit, bảng dưới |
| 4 | i8 | TXPWR | — | dBm |
| 5 | i8 | REF1M | — | dBm, RSSI đo ở 1 m |
| 6 | u16 | POS\_X | — | cm ÷ 100 = m |
| 8 | u16 | POS\_Y | — | cm ÷ 100 = m |
| 10 | i16 | TC | `0x7FFF` | ÷ 100 = °C |
| 12 | u8 | HR | `0xFF` | bpm |
| 13 | u16 | SPO2 | `0xFFFF` | ÷ 10 = % |
| 15 | i16 | CHIP\_T | `0x7FFF` | ÷ 100 = °C |
| 17..20 | i8 × 4 | PEER\[1..4\] | `0x7F` | dBm, RSSI trạm này nghe từ trạm 1..4 |
| 21 | u8 | ADV10 | — | × 10 = chu kỳ quảng bá (ms) |

Cờ STATUS: `0x01` PPG\_OK · `0x02` TC\_OK · `0x04` NO\_FINGER · `0x08` FILTER\_ON · `0x10` PPG\_ERROR (không có MAX30102) · `0x20` TC\_ERROR (không có MAX6675) · `0x40` TC\_OPEN (hở mạch đầu dò) · `0x80` CHIP\_OK. Trường cảm biến chỉ hiển thị khi cờ OK tương ứng được bật **và** giá trị khác giá trị "không có".

Gói mẫu cho unit test (toàn bộ quảng bá, lấy từ firmware thật):

```
02 01 06 19 FF FF 02 | 02 02 2A 9A 00 C5 58 02 00 00 B2 0A FF FF FF 4A 0C C3 7F B6 7F 14
```

Kết quả giải mã mong đợi: NODE 2, SEQ 42, STATUS `0x9A`, TX 0 dBm, REF1M −59, vị trí (6,00 m; 0,00 m), TC 27,38 °C, HR không có, SpO2 không có, CHIP 31,46 °C, PEER = \[−61, không có, −74, không có\], chu kỳ quảng bá 200 ms.

Sửa bộ giải mã Câu 1: `BlePacketDecoder.decode()` trả về `null` khi payload dài 22 byte và byte 0 bằng `0x02`. Thêm 1 unit test cho trường hợp này.

## 5. Thuật toán định vị

Vị trí được tính lại mỗi **500 ms** theo bộ hẹn giờ, không tính theo từng gói nhận được. Quy trình gồm 6 bước. Toàn bộ là Kotlin thuần trong package `ips.core`, không phụ thuộc Android, nên unit test được trên máy tính.

1. **Lọc RSSI từng trạm.** Giữ các mẫu RSSI trong 2 s gần nhất, bỏ mẫu lệch quá 8 dB so với trung vị của cửa sổ. Sau đó lọc Kalman 1 chiều (Q = 0,5; R = 4). Trạm không có gói trong 3 s thì coi là mất.
2. **Đổi RSSI sang khoảng cách** theo mô hình suy hao log-khoảng cách (công thức bên dưới). Kẹp kết quả trong \[0,3; 15\] m. REF1M lấy từ gói; nếu đã hiệu chuẩn trên điện thoại thì dùng giá trị đã hiệu chuẩn.
3. **Tính hệ số suy hao n.** Có 3 chế độ:
   - Tự động: dùng các cặp trạm cách nhau trên 1 m và có PEER hợp lệ. Lấy trung vị của các nᵢⱼ, kẹp trong \[1,6; 4,0\], làm mượt bằng EMA (α = 0,1).
   - Tay: nhập n trong màn hình Hiệu chuẩn.
   - Mặc định: n = 2,5 khi chưa có cặp PEER nào.
4. **Ước lượng vị trí bằng tìm kiếm trên lưới.** Duyệt mọi điểm trong khung nhà, bước 0,1 m (nhà 6 m × 6 m = 3 600 điểm × 3 trạm, dưới 1 ms). Chọn điểm có hàm sai số J nhỏ nhất. Trọng số wᵢ = 1/max(dᵢ; 0,5)², để trạm gần được tin hơn. Bán kính sai số = căn trung bình bình phương của các phần dư tại điểm tốt nhất. Cách này ổn định hơn giải hệ phương trình 3 đường tròn khi các vòng tròn không cắt nhau, vốn là trường hợp thường gặp với RSSI nhiễu.
5. **Làm mượt và xử lý khi thiếu trạm.**
   - Làm mượt vị trí bằng EMA (α = 0,4).
   - Có 2 trạm: vẫn tính vị trí nhưng gắn nhãn "độ tin cậy thấp".
   - Chỉ có 1 trạm: chuyển sang chế độ "gần trạm", lấy phòng chứa trạm đó.
   - Không có trạm nào: ẩn chấm vị trí.
6. **Ánh xạ sang ô và phòng.** Ô = (⌊x / cellSize⌋, ⌊y / cellSize⌋), kẹp trong lưới, rồi tra bảng phòng (mục 6). Chống nhảy phòng: chỉ đổi phòng hiển thị khi 3 lần tính liên tiếp (khoảng 1,5 s) cùng ra phòng mới.

```latex
d_i = 10^{\frac{\mathrm{REF1M}_i - \mathrm{RSSI}_i}{10\,n}}
```

```latex
n_{ij} = \frac{\mathrm{REF1M}_j - \mathrm{PEER}_i[j]}{10\,\log_{10} \lVert a_i - a_j \rVert}
```

```latex
J(p) = \sum_{i} w_i \left( \lVert p - a_i \rVert - d_i \right)^2, \qquad w_i = \frac{1}{\max(d_i, 0.5)^2}
```

| Tham số | Mặc định | Miền cho phép | Chỉnh ở đâu |
| --- | --- | --- | --- |
| Chu kỳ tính vị trí | 500 ms | 200–2000 ms | Hằng số trong `IpsConfig` |
| Cửa sổ RSSI | 2 s | 1–5 s | Màn hình Hiệu chuẩn |
| Kalman Q / R | 0,5 / 4 | 0,1–2 / 1–10 | `IpsConfig` |
| Hết hạn trạm | 3 s | 2–10 s | `IpsConfig` |
| n | tự động, dự phòng 2,5 | 1,6–4,0 | Màn hình Hiệu chuẩn |
| Bước lưới tìm kiếm | 0,1 m | 0,05–0,25 m | `IpsConfig` |
| EMA vị trí α | 0,4 | 0,1–1,0 | Màn hình Hiệu chuẩn |
| Số lần xác nhận đổi phòng | 3 | 1–5 | `IpsConfig` |

Theo đề bài, kết quả định vị chỉ mang tính tương đối. Mục tiêu thực tế là đúng phòng, sai số vị trí trong phòng khoảng 1–2 m.

## 6. Bản đồ nhà và file cấu hình

Bản đồ mặc định là lưới **8 × 8 ô**, mỗi ô 0,75 m, tổng cộng 6 m × 6 m, chia thành 4 phòng 4 × 4 ô. Cách chia này khớp ví dụ trong đề: ô (3, 6) thuộc Phòng 3. Nó cũng khớp tọa độ mặc định của firmware.

Quy ước tọa độ: gốc (0, 0) là góc trên bên trái của bản đồ trên màn hình. Trục x hướng sang phải, trục y hướng xuống. Ngoài đời, chọn một góc phòng làm gốc, đo vị trí 3 board bằng thước rồi nạp vào board bằng `#SET,POS`. App chỉ dùng tọa độ lấy từ gói.

| Phòng | Cột x | Hàng y | Trạm neo nằm trong/cạnh phòng |
| --- | --- | --- | --- |
| Phòng 1 | 0–3 | 0–3 | N1 tại (0 m; 0 m) |
| Phòng 2 | 4–7 | 0–3 | N2 tại (6 m; 0 m) |
| Phòng 3 | 0–3 | 4–7 | — |
| Phòng 4 | 4–7 | 4–7 | N3 tại (3 m; 6 m), trên ranh Phòng 3/4 |

![Bản đồ mặc định: 8 × 8 ô, 4 phòng, 3 trạm neo](cau2_ban_do_nha.png)

Chấm xanh trong ô (3, 6) là ví dụ của đề. Vòng nét đứt quanh chấm là bán kính sai số mà app vẽ kèm vị trí.

Bản đồ lưu ở `app/src/main/assets/house_map.json`. Người dùng sửa được trong màn hình Hiệu chuẩn; bản đã sửa lưu vào `SharedPreferences` (khóa `house_map_json`) và được ưu tiên hơn file trong assets. Nhà có phòng không phải hình chữ nhật thì ghi một phòng bằng nhiều hình chữ nhật trong `rects`. Ô không thuộc phòng nào hiển thị là "Hành lang".

```json
{
  "version": 1,
  "cols": 8,
  "rows": 8,
  "cellSizeM": 0.75,
  "rooms": [
    { "id": 1, "name": "Phòng 1", "color": "#4E79A7", "rects": [[0, 0, 3, 3]] },
    { "id": 2, "name": "Phòng 2", "color": "#F28E2B", "rects": [[4, 0, 7, 3]] },
    { "id": 3, "name": "Phòng 3", "color": "#59A14F", "rects": [[0, 4, 3, 7]] },
    { "id": 4, "name": "Phòng 4", "color": "#B07AA1", "rects": [[4, 4, 7, 7]] }
  ],
  "anchorOverrides": {}
}
```

`rects` ghi theo dạng `[xMin, yMin, xMax, yMax]`, đơn vị là ô, tính cả hai đầu. `anchorOverrides` dùng để đè REF1M hoặc tọa độ của một trạm ngay trên điện thoại, không cần nạp lại board. Ví dụ: `{"2": {"ref1m": -57}}`.

## 7. Thiết kế giao diện

App mở vào màn hình chọn chế độ, có 2 nút lớn: **Câu 1 – Giám sát cảm biến** (MainActivity hiện tại, giữ nguyên) và **Câu 2 – Định vị trong nhà**. Phần Câu 2 có 2 màn hình. Giao diện dùng View + ViewBinding như app hiện tại; bản đồ là một custom `View` vẽ bằng `Canvas`. Không đưa Compose vào, để không đổi cấu hình build.

**Màn hình Định vị** (`IndoorActivity`), từ trên xuống:

1. **Thanh trạng thái**: nút Quét/Dừng; số trạm đang nghe được (ví dụ "3/3 trạm"); n đang dùng và nguồn của nó ("n = 2,3 · tự động").
2. **Thẻ phòng**: chữ lớn "Bạn đang ở: **Phòng 3**", kèm ô hiện tại (3, 6), tọa độ (2,4 m; 4,9 m) và độ tin cậy (Cao, Thấp hoặc Gần trạm).
3. **Bản đồ** (`HouseMapView`), vuông, chiếm hết chiều rộng màn hình:
   - Lưới ô mờ. Mỗi phòng tô màu nhạt, có tên phòng.
   - 3 trạm là hình tròn đánh số. Quanh mỗi trạm có vòng tròn nét đứt bán kính dᵢ.
   - Người dùng là chấm xanh có vòng sai số. Ô hiện tại được viền đậm.
   - Chạm vào một trạm sẽ cuộn xuống thẻ của trạm đó.
4. **3 thẻ trạm**, mỗi thẻ một trạm:
   - Tên `IPS-Nx` và tên phòng chứa trạm.
   - RSSI thô và RSSI đã lọc, khoảng cách, thời gian từ gói cuối. Chấm xanh khi gói mới hơn 3 s, xám khi đã mất.
   - Dữ liệu cảm biến dạng ô số: Nhiệt độ K (°C), HR (bpm), SpO2 (%), Nhiệt độ chip (°C). Trạm không có cảm biến thì ô đó hiện "—" kèm lý do: "không lắp", "hở mạch", "chưa đặt ngón tay".
   - Biểu đồ nhỏ 60 s gần nhất cho cảm biến chính của trạm (tùy chọn, làm ở giai đoạn 5).

**Màn hình Hiệu chuẩn** (`CalibrationActivity`):

- **Đo REF1M cho từng trạm.** Nút "Đo 1 m" ghi RSSI của trạm được chọn trong 10 s, hiện trung bình và độ lệch chuẩn, rồi hỏi có lưu vào `anchorOverrides` không.
- **Chọn n**: Tự động / Tay (ô nhập 1,6–4,0). Bảng nhỏ liệt kê các cặp n\_ij đang được dùng để tính.
- **Tham số bộ lọc** theo bảng ở mục 5. Nút "Khôi phục mặc định".
- **Bản đồ**: kích thước ô (m), số cột, số hàng, và bảng phòng (tên + `rects`). Nút "Nạp lại từ assets".
- **Xuất log**: ghi CSV gồm thời gian, node, RSSI thô, RSSI lọc, d, x, y, ô, phòng vào thư mục Download. Dùng cho phần kết quả trong báo cáo.

Quy tắc hiển thị: số dùng dấu phẩy thập phân kiểu Việt Nam. Chữ tối thiểu 14 sp. Màu phòng lấy từ `house_map.json`. Hỗ trợ màn dọc là đủ.

## 8. Kế hoạch công việc

Công việc chia thành 5 giai đoạn và 22 việc. Giai đoạn 1 (lõi thuật toán) không cần board hay điện thoại, nên làm song song với giai đoạn 0. Vai trò: **A** = firmware và hiệu chuẩn thực địa, **B** = lõi thuật toán Kotlin, **C** = giao diện Android. Nhóm tự gán thành viên cho từng vai trò. Mỗi việc làm trên một nhánh riêng và chỉ chuyển sang "Xong" khi đạt cột Nghiệm thu.

| Mã | Việc | File chính | Phụ thuộc | Vai trò | Nghiệm thu | Trạng thái |
| --- | --- | --- | --- | --- | --- | --- |
| T0.1 | Commit firmware Câu 2 lên `main`, thêm thư mục build vào `.gitignore` | `Final_Project_Cau2/`, `.gitignore` | — | A | Clone mới về build được ngay trong Simplicity | Chưa làm |
| T0.2 | Nạp 3 board, gán NODE 1..3, đo vị trí thật rồi `#SET,POS` | `docs/cau2_bo_tri.md` | T0.1 | A | Simplicity Connect thấy `IPS-N1..N3`; file ghi tọa độ thật và ảnh vị trí đặt board | Chưa làm |
| T1.1 | `IpsPacket` + `IpsPacketDecoder` | `ips/core/IpsPacketDecoder.kt` | — | B | Test pass: gói mẫu mục 4, sai VER, sai độ dài, giá trị "không có", số âm | Chưa làm |
| T1.2 | Bộ giải mã Câu 1 bỏ qua gói Câu 2 | `BlePacketDecoder.kt` | — | B | Test mới pass, test cũ vẫn pass | Chưa làm |
| T1.3 | `RssiFilter`: lọc ngoại lai theo trung vị + Kalman 1D | `ips/core/RssiFilter.kt` | — | B | Chuỗi RSSI −60 ± 4 dB có 1 gai −90: đầu ra lệch dưới 2 dB, gai bị loại | Chưa làm |
| T1.4 | `PathLossModel`: RSSI → d, tính n từ PEER | `ips/core/PathLossModel.kt` | T1.1 | B | d(REF1M) = 1 m; n tính đúng trên dữ liệu tổng hợp với n thật = 2,2 (sai dưới 0,1) | Chưa làm |
| T1.5 | `PositionSolver`: tìm kiếm trên lưới có trọng số | `ips/core/PositionSolver.kt` | T1.4 | B | Dữ liệu tổng hợp nhiễu 2 dB: sai số trung vị dưới 1 m; chạy dưới 5 ms | Chưa làm |
| T1.6 | `HouseMap` (đọc JSON, tìm ô, tìm phòng) + `RoomTracker` chống nhảy phòng | `ips/core/HouseMap.kt` | — | B | Ô (3, 6) ra Phòng 3; phòng chỉ đổi sau 3 lần liên tiếp | Chưa làm |
| T1.7 | `IpsEngine`: nhận gói, `tick(nowMs)` trả về `IpsSnapshot` | `ips/core/IpsEngine.kt` | T1.1–T1.6 | B | Test đầu-cuối với đồng hồ giả: mất trạm, 2 trạm, 1 trạm đều đúng mục 5 | Chưa làm |
| T2.1 | Màn hình chọn chế độ, giữ `MainActivity` cho Câu 1 | `LauncherActivity.kt`, `AndroidManifest.xml` | — | C | Câu 1 chạy như cũ | Chưa làm |
| T2.2 | Cho `BleScannerController` báo thêm gói thô (payload, RSSI, thời gian) | `BleScannerController.kt` | T1.2 | C | Một bộ quét phục vụ được cả 2 màn hình, không quét trùng | Chưa làm |
| T2.3 | `IndoorActivity`: vòng tính 500 ms, thanh trạng thái, thẻ phòng, chế độ mô phỏng (bản debug) | `ips/ui/IndoorActivity.kt` | T1.7, T2.2 | C | Phòng và tọa độ cập nhật khi đi lại | Chưa làm |
| T2.4 | `HouseMapView`: lưới, phòng, trạm, vòng dᵢ, chấm người dùng | `ips/ui/HouseMapView.kt` | T1.6 | C | Vẽ đúng tỉ lệ ở 2 kích thước màn hình | Chưa làm |
| T2.5 | Thẻ trạm và ô số cảm biến | `ips/ui/StationCardView.kt` | T2.3 | C | Hiện "—" và lý do khi thiếu cảm biến | Chưa làm |
| T3.1 | `IpsConfigStore`: lưu cấu hình và bản đồ vào SharedPreferences | `ips/data/IpsConfigStore.kt` | T1.6 | B | Tắt app mở lại vẫn giữ cấu hình | Chưa làm |
| T3.2 | `CalibrationActivity`: đo REF1M, chọn n, sửa bản đồ | `ips/ui/CalibrationActivity.kt` | T3.1, T2.3 | C | Đo 10 s ra trung bình và độ lệch chuẩn; lưu vào `anchorOverrides` | Chưa làm |
| T3.3 | Ghi log CSV vào Download (MediaStore) | `ips/data/CsvLogger.kt` | T2.3 | C | Mở được file trên máy tính; đúng các cột ở mục 7 | Chưa làm |
| T4.1 | Đo RSSI theo khoảng cách 0,5 / 1 / 2 / 3 / 4 / 5 m cho từng trạm | `docs/cau2_do_rssi.csv` | T0.2, T3.3 | A | Có bảng số liệu, n đo được, đồ thị cho báo cáo | Chưa làm |
| T4.2 | Thử định vị: 3 điểm mỗi phòng × 4 phòng, mỗi điểm đứng 10 s | `docs/cau2_ket_qua.md` | T4.1, T3.2 | A | Đúng phòng ít nhất 8/10 lần; ghi sai số từng điểm | Chưa làm |
| T4.3 | Quay video demo theo kịch bản mục 11 | `Demo_results/Cau2_*.mp4` | T4.2 | A | Video thấy được cả điện thoại lẫn vị trí người đi | Chưa làm |
| T5.1 | Cập nhật README app, chạy CI, phát hành APK | `android_app/README.md` | T4.2 | C | Artifact APK tải được từ Actions | Chưa làm |
| T5.2 | Viết chương Câu 2 trong báo cáo | `Bao_cao_Do_an_IoT_2026.docx` | T4.2 | A, B | Có sơ đồ, gói tin, thuật toán, bảng kết quả, lỗi và cách khắc phục | Chưa làm |

## 9. Kiểm thử và hiệu chuẩn

Kiểm thử gồm 3 lớp. Hai lớp đầu chạy không cần board, lớp thứ ba làm tại phòng demo. Không được bỏ qua lớp 3: RSSI thực tế lệch mô hình nhiều, và báo cáo cần số liệu đo thật.

**Lớp 1 – Unit test** (JUnit, `app/src/test/java/.../ips/`, chạy trên CI):

- Mỗi lớp trong `ips.core` có file test riêng, với các ca nêu trong cột Nghiệm thu của mục 8.
- Bộ sinh dữ liệu tổng hợp `SyntheticRssi`:
  - Đầu vào: vị trí thật, tọa độ trạm, n, REF1M, độ lệch nhiễu σ, seed cố định.
  - Đầu ra: chuỗi gói 22 byte, giống hệt gói firmware phát.
  - Dùng chung cho test T1.5, T1.7 và cho chế độ mô phỏng ở lớp 2.
- Bảng kết quả bắt buộc cho `PositionSolver`: chạy σ = 0, 2, 4, 6 dB, mỗi mức 200 vị trí ngẫu nhiên, ghi sai số trung vị và tỉ lệ đúng phòng. Test in bảng này ra log để đưa vào báo cáo.

**Lớp 2 – Chế độ mô phỏng trong app**: công tắc "Mô phỏng" ở màn hình Hiệu chuẩn (chỉ có trong bản debug). Khi bật, app thay bộ quét bằng `SyntheticRssi`, và chạm lên bản đồ để đặt vị trí thật. Nhờ vậy người làm giao diện (vai trò C) không cần 3 board để làm việc.

**Lớp 3 – Thực địa**, theo thứ tự sau:

1. **Chuẩn bị.** Đặt 3 board ở độ cao 1 m trên bàn hoặc ghế, anten hướng vào giữa phòng, tránh đặt sát tường kim loại. Dán băng keo đánh dấu lưới 0,75 m trên sàn.
2. **Đo REF1M.** Điện thoại ở cùng độ cao, cách từng board đúng 1 m, đo 10 s bằng nút "Đo 1 m". Nếu độ lệch chuẩn lớn hơn 4 dB thì đo lại. Ghi giá trị vào `anchorOverrides` và vào board (`#SET,REF`).
3. **Đo n.** Đo RSSI tại 0,5 / 1 / 2 / 3 / 4 / 5 m với 1 board (T4.1). Hồi quy RSSI theo 10·log₁₀(d) ra n. So sánh với n tự động từ PEER; nếu lệch quá 0,5 thì chuyển sang n tay.
4. **Thử vị trí.** Mỗi phòng 3 điểm (giữa phòng, gần ranh, gần góc). Người cầm điện thoại trước ngực, đứng yên 10 s rồi ghi CSV. Tính sai số vị trí và đúng/sai phòng.
5. **Thử mất trạm.** Rút nguồn 1 board: app phải hiện "2/3 trạm" và "độ tin cậy thấp" trong vòng 3 s. Cắm lại: app tự phục hồi. Đây là minh chứng xử lý mất kết nối cho tiêu chí G.

| Chỉ số đánh giá | Cách tính | Mục tiêu |
| --- | --- | --- |
| Tỉ lệ đúng phòng | Số điểm đúng phòng / 12 điểm | ≥ 80% |
| Sai số vị trí trung vị | Trung vị khoảng cách ước lượng – thật | ≤ 1,5 m |
| Thời gian ổn định khi đổi phòng | Từ lúc bước qua ranh đến lúc app đổi phòng | ≤ 3 s |
| Tỉ lệ nhận gói | Số gói nhận / số gói phát trong 60 s (chu kỳ 200 ms) | ≥ 50% |
| Phát hiện mất trạm | Từ lúc rút nguồn đến lúc app báo | ≤ 3 s |

## 10. Quy ước cho thành viên và AI agent

Mọi người và mọi AI agent làm theo cùng bộ quy ước dưới đây, để code ghép lại không vỡ. Khi giao việc cho một AI agent, dán kèm mã việc (ví dụ T1.5), mục 4–6 của tài liệu này và mẫu prompt ở cuối mục.

**Cấu trúc code**, tất cả nằm dưới `android_app/app/src/main/java/com/iot/blemonitor/`:

```
ips/core/   Kotlin thuần, KHÔNG import android.*  (decoder, filter, model, solver, map, engine)
ips/data/   SharedPreferences, CSV, đọc assets      (phụ thuộc Android)
ips/ui/     Activity, custom View, adapter            (phụ thuộc Android)
```

**Quy tắc code**:

- **Kiểu dữ liệu**: dùng `data class` bất biến. Thời gian truyền vào dưới dạng `nowMs: Long`; không gọi `System.currentTimeMillis()` trong `ips.core`, để test chạy được với đồng hồ giả.
- **Đơn vị**: nội bộ dùng mét (Double) và dBm (Int). Chỉ đổi cm → m ở decoder. Tên biến có hậu tố đơn vị: `distanceM`, `rssiDbm`, `periodMs`.
- **Giá trị "không có"** biểu diễn bằng `null`, không dùng số đặc biệt sau khi đã giải mã.
- **Luồng xử lý**: callback BLE chỉ đưa gói vào `IpsEngine` (thread-safe bằng `synchronized`). Việc tính toán chạy trong `tick()` trên main thread qua `Handler.postDelayed`. Với lưới 0,1 m, mỗi lần tính dưới 5 ms nên không cần coroutines.
- **Thư viện**: không thêm dependency mới nếu không ghi lý do trong PR. Đọc JSON dùng `org.json` có sẵn của Android. Riêng `ips.core` không được dùng `org.json`; `HouseMap` nhận dữ liệu đã parse từ `ips.data`.
- **Ngôn ngữ**: chuỗi hiển thị tiếng Việt, đặt trong `strings.xml`. Comment tiếng Việt hoặc tiếng Anh, nhưng giữ nhất quán trong từng file.
- **Không đổi firmware** khi làm app. Nếu cần đổi định dạng gói, mở issue và sửa `README_CAU2.md` trước, rồi cập nhật mục 4 của tài liệu này.

**Git**:

- **Nhánh**: mỗi việc một nhánh `cau2/T1.5-position-solver`.
- **Commit**: theo dạng `[T1.5] Thêm PositionSolver tìm kiếm trên lưới`.
- **Pull request**: mở vào `main`, kèm kết quả `gradle testDebugUnitTest`. Ít nhất 1 thành viên khác review rồi mới merge.
- **Trạng thái**: đổi ô Trạng thái ở mục 8 khi bắt đầu làm và khi mở PR.
- **Không commit**: thư mục `build/`, `.gradle/`, `local.properties`, `.env`, file `~$*.docx`.

**Định nghĩa "Xong" cho một việc**: đạt cột Nghiệm thu; unit test mới và cũ đều pass; CI xanh; không có cảnh báo Kotlin mới; README hoặc tài liệu này đã cập nhật nếu hành vi thay đổi.

**Mẫu prompt giao việc cho AI agent**:

```markdown
Bạn làm việc [MÃ] trong repo IoT_Final_Project, thư mục android_app.
Nguồn chuẩn: Final_Project_Cau2/README_CAU2.md (định dạng gói) và tài liệu kế hoạch mục 4–6, 10 (dán bên dưới).
Yêu cầu: [mô tả việc và cột Nghiệm thu].
Ràng buộc: tuân theo cấu trúc ips/core|data|ui; ips/core không import android.*;
không sửa firmware; không thêm dependency; viết unit test trước rồi mới viết code.
Kết thúc bằng: danh sách file đã đổi, kết quả chạy test, điểm còn chưa chắc.
```

## 11. Rủi ro và kịch bản demo

Rủi ro lớn nhất là RSSI nhiễu làm chấm vị trí nhảy giữa các phòng. Vì vậy app có sẵn chế độ "gần trạm" và cơ chế chống nhảy phòng. Phần thuyết trình nên nói rõ kết quả mang tính tương đối, đúng như lưu ý trong đề.

| Rủi ro | Dấu hiệu | Phương án |
| --- | --- | --- |
| RSSI dao động mạnh do người che, phản xạ | Chấm nhảy quá 1 m khi đứng yên | Tăng cửa sổ RSSI lên 3 s, giảm α vị trí xuống 0,25; cầm điện thoại cố định trước ngực |
| Android gộp hoặc bỏ bớt gói quảng bá | Dưới 2 gói/s mỗi trạm | Giữ `SCAN_MODE_LOW_LATENCY`, giữ màn hình sáng (`FLAG_KEEP_SCREEN_ON`); không tắt/bật quét quá 5 lần trong 30 s (giới hạn của Android) |
| n tự động sai vì PEER đo giữa hai board, khác đường truyền tới điện thoại | n tự động lệch quá 0,5 so với n đo ở T4.1 | Dùng n tay; vẫn giữ phần tự động để trình bày ý tưởng |
| Phòng demo nhỏ hơn 6 m × 6 m | 3 board quá gần nhau, các dỉ gần bằng nhau | Thu nhỏ `cellSizeM` (ví dụ 0,5 m, nhà 4 m × 4 m); đặt 3 board ở 3 góc; giảm TX xuống −10 dBm để RSSI giảm rõ theo khoảng cách |
| Điện thoại khác nhau cho RSSI khác nhau | REF1M đo trên máy A sai khi dùng máy B | Demo bằng đúng chiếc máy đã hiệu chuẩn; REF1M lưu theo máy, trong `anchorOverrides` |
| Board mượn bị mất cấu hình khi nạp lại | LCD hiện sai NODE hoặc sai tọa độ | Kiểm tra bằng `#GET,NODE` trước demo; câu lệnh cấu hình ghi sẵn trong `docs/cau2_bo_tri.md` |

**Kịch bản demo** (khoảng 5 phút):

1. Giới thiệu 3 board và vị trí trên sàn. LCD mỗi board hiện số trạm, tọa độ, dữ liệu cảm biến.
2. Mở app, bấm Quét. Chỉ vào 3 thẻ trạm: dữ liệu cảm biến tại 3 vị trí. Đặt ngón tay lên MAX30102: HR/SpO2 hiện trên thẻ N1. Hơ nóng đầu dò K: thẻ N2 tăng nhiệt.
3. Đi lần lượt Phòng 1 → 2 → 4 → 3, mỗi phòng dừng 10 s. App đổi tên phòng và ô lưới tương ứng.
4. Mở màn hình Hiệu chuẩn: giải thích REF1M, n tự động từ PEER, bản đồ ma trận ô → phòng.
5. Rút nguồn 1 board: app báo "2/3 trạm · độ tin cậy thấp". Cắm lại: app phục hồi.
6. Trình bày bảng kết quả T4.2 (tỉ lệ đúng phòng, sai số) và đồ thị RSSI theo khoảng cách T4.1.
