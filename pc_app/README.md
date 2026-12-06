# Ứng dụng PC bằng ngôn ngữ C (`pc_app`)

Ứng dụng Windows GUI viết **100% bằng ngôn ngữ C** (Win32 API + GDI + SQLite3 + WinHTTP), đáp ứng đồng thời:
- **Mục C (1,5đ):** Giao tiếp UART hai chiều (`$DATA`, `$CFG`, `$SET`, `$PING`, checksum XOR, chờ `ACK` 1 giây + gửi lại tối đa 3 lần, tự kết nối lại khi rút/cắm cáp USB).
- **Mục F (1,5đ):** Lưu dữ liệu cục bộ vào **SQLite (`iot_data.db`)** chống trùng `(boot_id, seq)`, ghi log `config_log` & `error_log` (`BADCS`, `BADFMT`, `DUPLICATE`, `OUTOFRANGE`, `SEQ_GAP`, `TIMEOUT`, `DISCONNECT`, `NOACK`), đồng thời tự đồng bộ lên **Supabase PostgreSQL** qua **WinHTTP** (mất mạng tự lưu chờ, có mạng tự đẩy bù).
- **Điểm cộng 1 (+0,5đ):** Vẽ trực tiếp **3 đồ thị đường** tách riêng (Nhiệt độ K, Nhịp tim, SpO2) và tính **Min / Max / Trung bình / Độ lệch chuẩn** theo khoảng thời gian (`5 phút / 15 phút / 1 giờ / Tất cả`), kèm nút **Xuất CSV**.

## Cách sử dụng
1. Chạy trực tiếp `iot_pc.exe` (hoặc chạy `build.bat` để biên dịch lại từ `src/`).
2. Chọn cổng **COM** của kit EFR32 (`JLink CDC UART Port`) → bấm **Kết nối**.
3. Dùng dải cấu hình ở giữa để đổi Chu kỳ đo, Chu kỳ BLE, Bộ lọc, Cửa sổ lọc hoặc Cảm biến rồi bấm **Áp dụng** (hoặc **Mặc định**).
4. *(Tùy chọn Supabase)* Copy `.env.example` thành `.env`, điền `SUPABASE_URL` và `SUPABASE_KEY` (đã chạy `schema.sql` trên Supabase) rồi mở lại `iot_pc.exe`.
