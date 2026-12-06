# IoT BLE Monitor (Android App)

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
