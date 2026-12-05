/***************************************************************************//**
 * @file app_config.h
 * @brief Cấu hình mặc định và giới hạn của hệ thống (Câu 1).
 *
 * Phần cứng: BRD4180B (EFR32xG21) + BRD4001A
 *   - Cảm biến 1: MAX30102  (I2C0, SCL = PB00 / EXP_7, SDA = PB01 / EXP_9)
 *                 -> nhịp tim (bpm) + SpO2 (%)
 *   - Cảm biến 2: MAX6675   (SPI bằng USART đồng bộ: SCK = PD02 / EXP_11,
 *                 CS = PD03 / EXP_13, SO = PC01 / EXP_6) -> nhiệt độ cặp nhiệt K
 *   - LCD Memory 128x128 trên mainboard (SPI riêng, component GLIB)
 *   - UART VCOM nối PC qua USB
 ******************************************************************************/
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>

/* ---------------------------- Thông tin thiết bị --------------------------- */
#define APP_DEVICE_NAME          "IOT-N01"   // Tên quảng bá BLE (tối đa 8 ký tự)
#define APP_FW_VERSION           "2.0"
#define APP_DEVICE_ID            0x01u       // ID thiết bị (dùng lại ở Câu 2)

/* ---------------------------- Cấu hình mặc định ---------------------------- */
#define CFG_DEFAULT_PERIOD_MS    1000u       // Chu kỳ đo / gửi dữ liệu
#define CFG_DEFAULT_ADV_MS       1000u       // Chu kỳ quảng bá BLE
#define CFG_DEFAULT_FILTER       FILTER_MOVING_AVG
#define CFG_DEFAULT_WINDOW       4u          // Số mẫu của bộ lọc
#define CFG_DEFAULT_MASK         (SENSOR_MASK_PPG | SENSOR_MASK_TC)

/* ---------------------------- Giới hạn hợp lệ ------------------------------ */
#define CFG_PERIOD_MIN_MS        500u        // MAX6675 cần >= 220 ms/lần chuyển đổi
#define CFG_PERIOD_MAX_MS        60000u
#define CFG_ADV_MIN_MS           100u        // Non-connectable adv: >= 100 ms
#define CFG_ADV_MAX_MS           10240u
#define CFG_WINDOW_MIN           1u
#define CFG_WINDOW_MAX           10u

/* ---------------------------- Kiểu dữ liệu chung --------------------------- */
typedef enum {
  FILTER_NONE       = 0,   // Không lọc
  FILTER_MOVING_AVG = 1,   // Trung bình trượt
  FILTER_MEDIAN     = 2    // Trung vị (loại nhiễu xung)
} filter_mode_t;

// Chọn thông tin cần lấy (lệnh SET,MASK)
#define SENSOR_MASK_PPG          0x01u       // MAX30102: nhịp tim + SpO2
#define SENSOR_MASK_TC           0x02u       // MAX6675: nhiệt độ cặp nhiệt K
#define SENSOR_MASK_ALL          0x03u

// Cờ trạng thái gửi kèm mỗi bản tin dữ liệu / gói quảng bá
#define STATUS_PPG_OK            0x01u       // Nhịp tim + SpO2 hợp lệ
#define STATUS_TC_OK             0x02u       // Nhiệt độ cặp nhiệt hợp lệ
#define STATUS_NO_FINGER         0x04u       // Không đặt ngón tay lên MAX30102
#define STATUS_FILTER_ON         0x08u
#define STATUS_PPG_ERROR         0x10u       // Lỗi I2C / MAX30102
#define STATUS_TC_ERROR          0x20u       // Lỗi SPI / khung MAX6675
#define STATUS_TC_OPEN           0x40u       // Hở mạch cặp nhiệt (chưa cắm đầu dò)

typedef struct {
  uint32_t period_ms;
  uint16_t adv_ms;
  uint8_t  filter;        // filter_mode_t
  uint8_t  window;
  uint8_t  mask;          // SENSOR_MASK_*
} app_cfg_t;

/* Một mẫu đo, lưu dạng số nguyên đã nhân hệ số (không dùng float khi truyền):
 *   tc_temp_c : nhiệt độ cặp nhiệt, 0.01 °C (độ phân giải thật 0.25 °C)
 *   hr_bpm    : nhịp tim, lần/phút
 *   spo2_d    : SpO2, 0.1 %                                                     */
typedef struct {
  uint32_t seq;
  uint64_t uptime_ms;
  int32_t  tc_temp_c;
  int32_t  hr_bpm;
  int32_t  spo2_d;
  uint8_t  status;
} app_sample_t;

#endif // APP_CONFIG_H
