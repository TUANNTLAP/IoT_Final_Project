# IoT BLE Monitor (Android App)

App gồm 2 chế độ, chọn ở màn hình đầu tiên:

- **Câu 1 – Giám sát cảm biến**: phần bên dưới, giữ nguyên như trước.
- **Câu 2 – Định vị trong nhà**: xem mục *Câu 2* ở cuối file và kế hoạch `docs/KE_HOACH_CAU2_APP.md`.

Ứng dụng Android thu và giải mã trực tiếp gói tin BLE Advertising (`Company ID: 0x02FF`) từ nút cảm biến **EFR32xG21 (`IOT-N01`)** mà không cần kết nối GATT.

## Đáp ứng Tiêu chí E (`Phieu_danh_gia_do_an_2026.pdf`)

- **Quét và hiển thị dữ liệu thời gian thực trên điện thoại Android:** giải mã đầy đủ nhiệt độ cặp nhiệt (`MAX6675`), nhịp tim (`HR`), `SpO2` (`MAX30102`), RSSI, các cờ trạng thái (`status`) và khung hex thô (`FF 02 ...`) khớp 100% firmware `Final_Project/ble_adv.c`.
- **Đánh giá độ ổn định truyền BLE:** tự động theo dõi số gói nhận được, số mẫu duy nhất, số gói thiếu theo bộ đếm `seq` (8-bit wrap-around), tỷ lệ ổn định (%) và chu kỳ quảng bá / chu kỳ lấy mẫu đo được thực tế.

## Cách cài đặt APK

### Cách 1: Tải sẵn `app-debug.apk` từ GitHub Actions (không cần cài Android Studio)
1. Mở tab **Actions** trên GitHub repository → chọn workflow **Build Android APK** (lần chạy thành công gần nhất).
2. Ở mục **Artifacts**, tải gói **`iot-ble-monitor-debug-apk`** và giải nén để lấy file `app-debug.apk`.
3. Chép `app-debug.apk` sang điện thoại Android (Android 8.0 / API 26 trở lên), bật cho phép cài đặt từ nguồn không xác định và cài đặt.

### Cách 2: Build cục bộ bằng Android Studio
1. Mở thư mục `android_app/` trong Android Studio (JDK 17, Android SDK 35).
2. Chờ Gradle đồng bộ xong, chọn **Build → Build Bundle(s) / APK(s) → Build APK(s)** hoặc chạy lệnh `gradle testDebugUnitTest assembleDebug` trong thư mục `android_app/`.
3. File APK đầu ra nằm tại `android_app/app/build/outputs/apk/debug/app-debug.apk`.

## Mẹo demo nhanh

1. **Bật Bluetooth** trên điện thoại (với Android 11 trở xuống, bật thêm **Vị trí / Location**).
2. Mở ứng dụng, **cấp quyền quét BLE** khi được hỏi, sau đó bấm nút **`Quét BLE`**.
3. Trong lúc đang quét, gửi lệnh UART **`$SET,ADV,500`** tới mạch EFR32xG21 — quan sát chỉ số **chu kỳ quảng bá đo được** trên màn hình điện thoại cập nhật ngay sang ~500 ms.


## Câu 2 – Định vị trong nhà bằng quảng bá BLE

Màn hình **Câu 2** quét 3 trạm neo `IPS-N1..N3` (firmware `Final_Project_Cau2`). App ước lượng vị trí người dùng trên bản đồ lưới 8 × 8 ô (0,75 m/ô, 4 phòng) và hiển thị dữ liệu cảm biến tại từng trạm.

### Cấu trúc code

```
app/src/main/java/com/iot/blemonitor/
  LauncherActivity.kt        màn hình chọn Câu 1 / Câu 2
  BleScannerController.kt    bộ quét dùng chung (thêm onRawPacket cho Câu 2)
  ips/core/                  Kotlin thuần, có unit test
    IpsPacketDecoder.kt      giải mã gói 22 byte (VER 0x02)
    RssiFilter.kt            lọc ngoại lai theo trung vị 2 s + Kalman 1D
    PathLossModel.kt         RSSI → khoảng cách; tự tính n từ RSSI giữa các trạm (PEER)
    PositionSolver.kt        tìm kiếm trên lưới 0,1 m, cực tiểu J(p) có trọng số
    HouseMap.kt              bản đồ ô → phòng, RoomTracker chống nhảy phòng
    IpsEngine.kt             gộp toàn bộ, tick() mỗi 500 ms → IpsSnapshot
    Ref1mMeter.kt            đo RSSI tại 1 m trong 10 s
    SyntheticRssi.kt         sinh dữ liệu giả lập (test + chế độ mô phỏng)
  ips/data/                  SharedPreferences, JSON bản đồ, ghi log CSV
  ips/ui/                    IndoorActivity, CalibrationActivity, HouseMapView, thẻ trạm
app/src/main/assets/house_map.json   bản đồ mặc định
```

### Dùng app

1. **Chuẩn bị board.** Bật 3 board đã nạp firmware Câu 2 và gán `#SET,NODE` / `#SET,POS` cho từng board.
2. **Bắt đầu quét.** Mở app → **Câu 2 – Định vị trong nhà** → **Quét BLE**. Thanh tóm tắt hiện `3/3 trạm · n = …`.
3. **Hiệu chuẩn** (nên làm trước demo):
   - **REF1M:** chọn trạm, đặt điện thoại cách trạm đúng 1 m, bấm **Đo 1 m (10 s)** rồi **Lưu REF1M**. Giá trị chỉ áp dụng cho điện thoại này.
   - **Hệ số n:** chọn Tự động (từ RSSI giữa các trạm) hoặc nhập tay.
   - **Bản đồ:** sửa JSON nếu nhà khác bố cục mặc định. Quy ước: `rects = [xMin, yMin, xMax, yMax]` theo ô; gốc (0, 0) ở góc trên bên trái.
4. **Ghi log** (nút trên màn hình định vị). App ghi CSV vào `Download/IoT_IPS/` (Android 10+) để dùng cho phần kết quả trong báo cáo. Mỗi tick ghi 1 dòng cho mỗi trạm.
5. **Chế độ mô phỏng** (chỉ có ở bản debug, bật trong màn hình Hiệu chuẩn). App tự sinh dữ liệu 3 trạm với nhiễu 4 dB. Chạm lên bản đồ để đặt vị trí thật, đánh dấu bằng dấu ×. Dùng khi phát triển giao diện mà không có board.

### Kiểm thử

`gradle testDebugUnitTest` chạy các test trong `app/src/test/java/com/iot/blemonitor/ips/`. Test `PositionSolverTest.printAccuracyTable` in ra bảng sai số theo mức nhiễu để đưa vào báo cáo. Kết quả một lần giải, chưa qua bộ lọc:

| Nhiễu σ (dB) | Sai số trung vị (m) | Tỉ lệ đúng phòng |
| --- | --- | --- |
| 0 | 0,05 | 98% |
| 2 | 0,88 | 74% |
| 4 | 1,56 | 55% |
| 6 | 2,12 | 45% |

Khi chạy qua toàn bộ `IpsEngine` (lọc RSSI 2 s, làm mượt, chống nhảy phòng; đứng yên 8 s; 100 điểm ngẫu nhiên), mô phỏng cho kết quả: σ = 2 dB → đúng phòng 92%, sai số trung vị 0,28 m; σ = 4 dB → 86%, 0,42 m; σ = 6 dB → 72%, 0,78 m.

Đây là số liệu mô phỏng với nhiễu độc lập giữa các gói. Ngoài thực tế, phản xạ và người che chắn tạo nhiễu kéo dài, nên kết quả đo thật (việc T4.2 trong kế hoạch) sẽ kém hơn.
