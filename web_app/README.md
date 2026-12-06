# IoT Monitor — Web App (Điểm cộng Câu 1 & Hỗ trợ Cloud DB)

Ứng dụng web gọn nhẹ phục vụ đồng thời 2 ý điểm cộng của Câu 1:
1. **Bắt dữ liệu quảng bá BLE (`IOT-N01`)** từ kit EFR32xG21 qua Bluetooth của PC (`bleak`), giải mã đúng định dạng trong `Final_Project/ble_adv.c` và hiển thị trực tiếp thông số + Raw Hex.
2. **Lưu trữ & Phân tích dữ liệu trực quan qua đồ thị**: tự động đồng bộ lên **Supabase (PostgreSQL Cloud)** (hoặc chạy ngay với Bộ nhớ tạm nếu chưa cấu hình Supabase), vẽ 3 đồ thị tách riêng theo thời gian và tính toán Min / Max / Trung bình / Độ lệch chuẩn.

---

## 1. Chạy thử ngay (không cần cấu hình trước)

- **Cách nhanh nhất (Windows):** Nhấn đúp file `run.bat`. Trình duyệt sẽ tự mở tại `http://127.0.0.1:8000`.
- **Hoặc chạy bằng terminal** tại thư mục `web_app/`:
  ```powershell
  python -m venv .venv
  .venv\Scripts\pip install -r requirements.txt
  .venv\Scripts\python -m uvicorn app:app --host 127.0.0.1 --port 8000
  ```
- **Kiểm tra khi chưa có mạch thật:** Bấm nút **Giả lập** ở góc trên bên phải để xem dữ liệu BLE, 3 đồ thị và bảng phân tích hoạt động trực tiếp.
- **Khi demo với kit EFR32xG21:** Bật Bluetooth trên Windows, nạp firmware trong `Final_Project/`, rồi bấm **Quét BLE** (app cũng tự bật quét khi khởi động).

---

## 2. Kết nối Supabase trong 3 bước

Khi cần lưu dữ liệu thật lên Cloud và bật tính năng phân tích SQL trên PostgreSQL:

1. **Tạo project Supabase:** Vào [supabase.com](https://supabase.com) → *New Project* (miễn phí).
2. **Tạo bảng & hàm phân tích SQL:** Mở **SQL Editor** trong Supabase Dashboard, dán toàn bộ nội dung file [`schema.sql`](schema.sql) rồi bấm **Run**.
3. **Điền cấu hình kết nối:**
   - Vào **Project Settings → API** (hoặc *Data API*), copy **Project URL** và **anon public key**.
   - Tạo file `.env` trong `web_app/` từ `.env.example`:
     ```env
     SUPABASE_URL=https://your-project-ref.supabase.co
     SUPABASE_KEY=your-anon-public-key
     BLE_DEVICE_NAME=IOT-N01
     PORT=8000
     ```
   - Khởi động lại app: góc trên sẽ hiện **`Supabase · Đã kết nối`** và phần phân tích chuyển sang **`Phân tích SQL trên Supabase`**.
