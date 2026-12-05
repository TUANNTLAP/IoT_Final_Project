/***************************************************************************//**
 * @file max30102.c
 * @brief Driver MAX30102.
 *
 * Cấu hình chọn:
 *   MODE_CONFIG  = 0x03 : chế độ SpO2 (LED đỏ + IR)
 *   SPO2_CONFIG  = 0x27 : ADC 4096 nA (01), 100 mẫu/s (001), độ rộng xung 411 us
 *                         -> 18 bit
 *   FIFO_CONFIG  = 0x5F : trung bình 4 mẫu (010) => 25 mẫu/s hiệu dụng,
 *                         cho phép ghi vòng (rollover), ngưỡng A_FULL = 15
 *   LED1/LED2_PA = 0x24 : ~7.2 mA mỗi LED (tăng nếu tín hiệu yếu)
 *   INT_ENABLE   = 0x00 : không dùng chân INT, đọc FIFO theo chu kỳ 200 ms
 *                         (FIFO 32 mẫu = 1.28 s ở 25 mẫu/s nên không bị tràn)
 ******************************************************************************/
#include "max30102.h"
#include "i2c.h"
#include "app_log.h"
#include "sl_sleeptimer.h"
#include <stddef.h>

#define CFG_FIFO    0x5Fu
#define CFG_SPO2    0x27u
#define CFG_LED_PA  0x24u
#define CFG_MODE    0x03u
#define MODE_RESET  0x40u

static bool     s_ready = false;
static uint32_t s_overflows = 0;

static bool write_verify(uint8_t reg, uint8_t value)
{
  uint8_t rb = 0;
  I2C_TransferReturn_TypeDef st = i2c_write_register(MAX30102_I2C_ADDRESS, reg, value);
  if (st != i2cTransferDone) {
    app_log_error("MAX30102: ghi reg 0x%02X loi: %s\r\n", reg, i2c_status_str(st));
    return false;
  }
  st = i2c_read_register(MAX30102_I2C_ADDRESS, reg, &rb);
  if ((st != i2cTransferDone) || (rb != value)) {
    app_log_error("MAX30102: reg 0x%02X ghi 0x%02X doc lai 0x%02X\r\n", reg, value, rb);
    return false;
  }
  return true;
}

bool max30102_init(void)
{
  uint8_t part = 0, rev = 0, mode = 0xFF;
  uint8_t i;
  I2C_TransferReturn_TypeDef st;

  s_ready = false;

  // 1) Kiểm tra kết nối
  st = i2c_read_register(MAX30102_I2C_ADDRESS, MAX30102_REG_PART_ID, &part);
  if (st != i2cTransferDone) {
    app_log_error("MAX30102: khong phan hoi (%s)\r\n", i2c_status_str(st));
    return false;
  }
  if (part != MAX30102_PART_ID_VALUE) {
    app_log_error("MAX30102: PART_ID = 0x%02X (can 0x15)\r\n", part);
    return false;
  }
  (void)i2c_read_register(MAX30102_I2C_ADDRESS, MAX30102_REG_REV_ID, &rev);

  // 2) Reset mềm, chờ bit RESET tự xóa
  if (i2c_write_register(MAX30102_I2C_ADDRESS, MAX30102_REG_MODE_CONFIG,
                         MODE_RESET) != i2cTransferDone) {
    return false;
  }
  for (i = 0; i < 10u; i++) {
    sl_sleeptimer_delay_millisecond(10);
    if ((i2c_read_register(MAX30102_I2C_ADDRESS, MAX30102_REG_MODE_CONFIG, &mode)
         == i2cTransferDone) && ((mode & MODE_RESET) == 0u)) {
      break;
    }
  }
  if ((mode & MODE_RESET) != 0u) {
    app_log_error("MAX30102: reset khong hoan tat\r\n");
    return false;
  }

  // 3) Cấu hình
  if (!write_verify(MAX30102_REG_INT_ENABLE1, 0x00u)) return false;
  if (!write_verify(MAX30102_REG_INT_ENABLE2, 0x00u)) return false;
  if (!write_verify(MAX30102_REG_FIFO_CONFIG, CFG_FIFO)) return false;
  if (!write_verify(MAX30102_REG_SPO2_CONFIG, CFG_SPO2)) return false;
  if (!write_verify(MAX30102_REG_LED1_PA, CFG_LED_PA)) return false;
  if (!write_verify(MAX30102_REG_LED2_PA, CFG_LED_PA)) return false;

  // 4) Xóa con trỏ FIFO (thanh ghi con trỏ không đọc lại ổn định nên chỉ ghi)
  (void)i2c_write_register(MAX30102_I2C_ADDRESS, MAX30102_REG_FIFO_WR_PTR, 0x00u);
  (void)i2c_write_register(MAX30102_I2C_ADDRESS, MAX30102_REG_OVF_COUNTER, 0x00u);
  (void)i2c_write_register(MAX30102_I2C_ADDRESS, MAX30102_REG_FIFO_RD_PTR, 0x00u);

  // 5) Bắt đầu đo
  if (!write_verify(MAX30102_REG_MODE_CONFIG, CFG_MODE)) return false;

  s_ready = true;
  app_log_info("MAX30102: san sang (REV_ID=0x%02X)\r\n", rev);
  return true;
}

bool max30102_is_ready(void)
{
  return s_ready;
}

uint32_t max30102_overflow_count(void)
{
  return s_overflows;
}

int max30102_read_fifo(uint32_t *red, uint32_t *ir, uint8_t max_samples)
{
  uint8_t ptr[3];                                  // WR_PTR, OVF_COUNTER, RD_PTR
  static uint8_t raw[MAX30102_FIFO_DEPTH * 6u];
  uint8_t n, i;

  if (!s_ready || (red == NULL) || (ir == NULL)) {
    return -1;
  }
  if (i2c_read_registers(MAX30102_I2C_ADDRESS, MAX30102_REG_FIFO_WR_PTR,
                         ptr, sizeof(ptr)) != i2cTransferDone) {
    s_ready = false;                               // để app khởi tạo lại
    return -1;
  }

  if (ptr[1] != 0u) {
    // FIFO đầy và đã ghi đè mẫu cũ: đọc toàn bộ 32 mẫu
    s_overflows++;
    n = MAX30102_FIFO_DEPTH;
  } else {
    n = (uint8_t)((ptr[0] - ptr[2]) & 0x1Fu);
  }
  if (n == 0u) {
    return 0;
  }
  if (n > max_samples) {
    n = max_samples;
  }

  // Đọc liên tiếp FIFO_DATA: mỗi mẫu 6 byte = RED[23:0] rồi IR[23:0]
  if (i2c_read_registers(MAX30102_I2C_ADDRESS, MAX30102_REG_FIFO_DATA,
                         raw, (size_t)n * 6u) != i2cTransferDone) {
    s_ready = false;
    return -1;
  }
  for (i = 0; i < n; i++) {
    const uint8_t *p = &raw[i * 6u];
    red[i] = (((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]) & 0x3FFFFu;
    ir[i]  = (((uint32_t)p[3] << 16) | ((uint32_t)p[4] << 8) | p[5]) & 0x3FFFFu;
  }
  return (int)n;
}
