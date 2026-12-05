/***************************************************************************//**
 * @file ppg_algo.h
 * @brief Tính nhịp tim và SpO2 từ tín hiệu PPG (đỏ + hồng ngoại) của MAX30102.
 *
 * Nguyên lý:
 *  - Mỗi nhịp tim làm thể tích máu ở đầu ngón tay thay đổi -> ánh sáng hấp thụ
 *    dao động (thành phần AC) trên nền hấp thụ tĩnh (thành phần DC).
 *  - Nhịp tim: tìm đỉnh trên tín hiệu IR đã khử trôi nền + làm trơn, lấy trung vị
 *    khoảng cách giữa các đỉnh.
 *  - SpO2: tỉ số R = (AC_red / DC_red) / (AC_ir / DC_ir),
 *          SpO2 = -45.060 R^2 + 30.354 R + 94.845 (công thức thực nghiệm của Maxim).
 *
 * Kết quả chỉ mang tính tham khảo cho đồ án, không dùng cho mục đích y tế.
 * Thuần C, không phụ thuộc phần cứng -> có thể chạy thử trên PC.
 ******************************************************************************/
#ifndef PPG_ALGO_H
#define PPG_ALGO_H

#include <stdint.h>
#include <stdbool.h>

#define PPG_FS_HZ            25u     // Tần số lấy mẫu hiệu dụng (100 sps, trung bình 4)
#define PPG_BUF_LEN          100u    // Cửa sổ phân tích 4 s
#define PPG_CALC_EVERY       25u     // Tính lại mỗi 1 s dữ liệu mới
#define PPG_FINGER_DC_MIN    50000u  // IR DC dưới ngưỡng này => không có ngón tay

typedef struct {
  bool     finger;       // Có ngón tay đặt lên cảm biến
  bool     hr_valid;
  bool     spo2_valid;
  int32_t  hr_bpm;       // nhịp/phút
  int32_t  spo2_d;       // 0.1 %
  uint32_t ir_dc;        // mức DC kênh IR (để debug / đánh giá tiếp xúc)
  uint8_t  peaks;        // số đỉnh tìm được trong cửa sổ
} ppg_result_t;

void ppg_reset(void);
/** Đưa một mẫu (red, ir) vào bộ đệm vòng. */
void ppg_push(uint32_t red, uint32_t ir);
/** Trả về true khi có kết quả mới (mỗi PPG_CALC_EVERY mẫu, khi đã đủ cửa sổ). */
bool ppg_compute(ppg_result_t *out);

#endif // PPG_ALGO_H
