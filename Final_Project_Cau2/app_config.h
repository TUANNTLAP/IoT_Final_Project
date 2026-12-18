/***************************************************************************//**
 * @file app_config.h
 * @brief Cấu hình mặc định và giới hạn của hệ thống - CÂU 2 (định vị trong nhà
 *        bằng quảng bá BLE).
 *
 * Một firmware duy nhất nạp cho cả 3 board (3 "trạm neo" - anchor). Mỗi board
 * được gán NODE ID (1..4) và TỌA ĐỘ ĐẶT BOARD (cm) qua UART, lưu vào flash
 * (NVM3) nên chỉ cần cấu hình một lần.
 *
 * Phần cứng mỗi board: BRD4180B (EFR32xG21) + BRD4001A
 *   - MAX30102 (I2C0, SCL = PB00 / EXP_7, SDA = PB01 / EXP_9) -> nhịp tim + SpO2
 *   - MAX6675  (SPI qua USART: SCK = PD02 / EXP_11, CS = PD03 / EXP_13,
 *               SO = PC01 / EXP_6)                            -> nhiệt độ cặp nhiệt K
 *   - Cảm biến nhiệt độ bên trong chip EFR32 (luôn có)        -> nhiệt độ môi trường
 *   Cảm biến ngoài được TỰ PHÁT HIỆN: board nào cắm cảm biến nào thì quảng bá
 *   dữ liệu cảm biến đó, board không cắm gì vẫn có nhiệt độ chip.
 *   (Không dùng MPU6050.)
 ******************************************************************************/
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>

/* ---------------------------- Thông tin thiết bị --------------------------- */
#define APP_FW_VERSION           "3.0-IPS"
#define APP_NAME_PREFIX          "IPS-N"     // Tên BLE = "IPS-N<id>" (scan response)
#define APP_MAX_NODES            4u          // Hỗ trợ tối đa 4 trạm neo (đề: >= 3)

/* NODE ID mặc định khi flash chưa có cấu hình. Có thể đổi ở đây rồi build riêng
 * cho từng board, NHƯNG cách khuyên dùng là gửi lệnh #SET,NODE,<id> qua UART. */
#ifndef APP_NODE_ID_DEFAULT
#define APP_NODE_ID_DEFAULT      1u
#endif

/* ---------------------------- Cấu hình mặc định ---------------------------- */
#define CFG_DEFAULT_PERIOD_MS    500u        // Chu kỳ đo cảm biến / gửi UART (dữ liệu trên app mới hơn)
#define CFG_DEFAULT_ADV_MS       100u        // Quảng bá nhanh nhất cho phép -> app có nhiều mẫu RSSI, ít trễ
#define CFG_DEFAULT_FILTER       FILTER_MOVING_AVG
#define CFG_DEFAULT_WINDOW       4u
#define CFG_DEFAULT_MASK         SENSOR_MASK_ALL
#define CFG_DEFAULT_TX_DBM       0           // Công suất phát cố định để RSSI ổn định
#define CFG_DEFAULT_REF_RSSI     (-59)       // RSSI đo ở 1 m (hiệu chuẩn lại bằng lệnh REF)
#define CFG_DEFAULT_PEER_SCAN    1u          // Quét các trạm khác để hiệu chuẩn hệ số suy hao

/* Vị trí mặc định theo NODE ID (cm) - tam giác trong phòng 6 m x 6 m.
 * PHẢI đặt lại bằng #SET,POS,<x_cm>,<y_cm> cho đúng chỗ đặt board thực tế. */
#define CFG_DEFAULT_POS_X(id)    ((id) == 2u ? 600u : ((id) == 3u ? 300u : ((id) == 4u ? 600u : 0u)))
#define CFG_DEFAULT_POS_Y(id)    ((id) == 3u ? 600u : ((id) == 4u ? 600u : 0u))

/* ---------------------------- Giới hạn hợp lệ ------------------------------ */
#define CFG_PERIOD_MIN_MS        500u        // MAX6675 cần >= 220 ms/lần chuyển đổi
#define CFG_PERIOD_MAX_MS        60000u
#define CFG_ADV_MIN_MS           100u        // Legacy scannable/non-connectable: >= 100 ms
#define CFG_ADV_MAX_MS           10240u
#define CFG_WINDOW_MIN           1u
#define CFG_WINDOW_MAX           10u
#define CFG_TX_DBM_MIN           (-20)
#define CFG_TX_DBM_MAX           10          // Legacy advertising bị giới hạn <= +10 dBm
#define CFG_REF_RSSI_MIN         (-100)
#define CFG_REF_RSSI_MAX         (-20)
#define CFG_POS_MAX_CM           5000u       // 50 m

/* ---------------------------- Kiểu dữ liệu chung --------------------------- */
typedef enum {
  FILTER_NONE       = 0,
  FILTER_MOVING_AVG = 1,
  FILTER_MEDIAN     = 2
} filter_mode_t;

// Chọn thông tin cần lấy (lệnh SET,MASK)
#define SENSOR_MASK_PPG          0x01u       // MAX30102: nhịp tim + SpO2
#define SENSOR_MASK_TC           0x02u       // MAX6675: nhiệt độ cặp nhiệt K
#define SENSOR_MASK_CHIP         0x04u       // Nhiệt độ trong chip EFR32
#define SENSOR_MASK_ALL          0x07u

// Cờ trạng thái gửi kèm mỗi bản tin dữ liệu / gói quảng bá
#define STATUS_PPG_OK            0x01u
#define STATUS_TC_OK             0x02u
#define STATUS_NO_FINGER         0x04u
#define STATUS_FILTER_ON         0x08u
#define STATUS_PPG_ERROR         0x10u       // Không có / lỗi MAX30102
#define STATUS_TC_ERROR          0x20u       // Không có / lỗi MAX6675
#define STATUS_TC_OPEN           0x40u       // Hở mạch cặp nhiệt
#define STATUS_CHIP_OK           0x80u       // Nhiệt độ chip hợp lệ

typedef struct {
  uint32_t period_ms;
  uint16_t adv_ms;
  uint8_t  filter;        // filter_mode_t
  uint8_t  window;
  uint8_t  mask;          // SENSOR_MASK_*
  uint8_t  node_id;       // 1..APP_MAX_NODES
  int8_t   tx_dbm;        // công suất phát quảng bá (dBm)
  int8_t   ref_rssi;      // RSSI tham chiếu tại 1 m (dBm)
  uint16_t pos_x_cm;      // tọa độ đặt board trên bản đồ (cm)
  uint16_t pos_y_cm;
  uint8_t  peer_scan;     // 1 = quét các trạm khác
  uint8_t  reserved;
} app_cfg_t;

/* Một mẫu đo (số nguyên đã nhân hệ số):
 *   tc_temp_c   : nhiệt độ cặp nhiệt, 0.01 °C
 *   chip_temp_c : nhiệt độ chip EFR32, 0.01 °C
 *   hr_bpm      : nhịp tim, lần/phút
 *   spo2_d      : SpO2, 0.1 %                                                   */
typedef struct {
  uint32_t seq;
  uint64_t uptime_ms;
  int32_t  tc_temp_c;
  int32_t  chip_temp_c;
  int32_t  hr_bpm;
  int32_t  spo2_d;
  uint8_t  status;
} app_sample_t;

#endif // APP_CONFIG_H
