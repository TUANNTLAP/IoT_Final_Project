/***************************************************************************//**
 * @file i2c.h
 * @brief Lớp đọc/ghi thanh ghi qua I2C (dùng driver I2CSPM của Simplicity).
 *
 * Yêu cầu: component "I2CSPM" với INSTANCE NAME = "sensor"
 *          (I2C0, SCL = PB00, SDA = PB01, Fast mode 400 kbit/s).
 ******************************************************************************/
#ifndef APP_I2C_H
#define APP_I2C_H

#include <stdint.h>
#include <stddef.h>
#include "em_i2c.h"

// Đổi macro này nếu đặt tên instance I2CSPM khác "sensor".
#ifndef APP_I2C_INSTANCE
#define APP_I2C_INSTANCE  sl_i2cspm_sensor
#endif

/** Ghi 1 byte vào thanh ghi reg của thiết bị có địa chỉ 7-bit addr. */
I2C_TransferReturn_TypeDef i2c_write_register(uint8_t addr, uint8_t reg,
                                              uint8_t value);

/** Đọc len byte liên tiếp bắt đầu từ thanh ghi reg (repeated start). */
I2C_TransferReturn_TypeDef i2c_read_registers(uint8_t addr, uint8_t reg,
                                              uint8_t *data, size_t len);

/** Đọc 1 thanh ghi. */
I2C_TransferReturn_TypeDef i2c_read_register(uint8_t addr, uint8_t reg,
                                             uint8_t *value);

/** Chuỗi mô tả mã lỗi I2C (để in log). */
const char *i2c_status_str(I2C_TransferReturn_TypeDef status);

#endif // APP_I2C_H
