/***************************************************************************//**
 * @file max30102.h
 * @brief Driver MAX30102 (PPG: LED đỏ + hồng ngoại) cấu hình thanh ghi qua I2C.
 *
 * Nối dây: VIN -> EXP_20 (3V3), GND -> EXP_1, SCL -> PB00 (EXP_7),
 *          SDA -> PB01 (EXP_9). Chân INT để trống (driver đọc FIFO bằng polling).
 * ⚠ Nhiều module MAX30102 (bản màu tím) kéo trở SDA/SCL lên 1.8 V: EFR32 chạy
 *   3.3 V sẽ không đọc được mức cao. Cần chuyển jumper/hàn cầu trên module sang 3V3.
 ******************************************************************************/
#ifndef MAX30102_H
#define MAX30102_H

#include <stdint.h>
#include <stdbool.h>

#define MAX30102_I2C_ADDRESS     0x57u
#define MAX30102_PART_ID_VALUE   0x15u

/* Bản đồ thanh ghi (datasheet MAX30102) */
#define MAX30102_REG_INT_STATUS1 0x00u
#define MAX30102_REG_INT_STATUS2 0x01u
#define MAX30102_REG_INT_ENABLE1 0x02u
#define MAX30102_REG_INT_ENABLE2 0x03u
#define MAX30102_REG_FIFO_WR_PTR 0x04u
#define MAX30102_REG_OVF_COUNTER 0x05u
#define MAX30102_REG_FIFO_RD_PTR 0x06u
#define MAX30102_REG_FIFO_DATA   0x07u
#define MAX30102_REG_FIFO_CONFIG 0x08u
#define MAX30102_REG_MODE_CONFIG 0x09u
#define MAX30102_REG_SPO2_CONFIG 0x0Au
#define MAX30102_REG_LED1_PA     0x0Cu   // LED đỏ
#define MAX30102_REG_LED2_PA     0x0Du   // LED hồng ngoại
#define MAX30102_REG_REV_ID      0xFEu
#define MAX30102_REG_PART_ID     0xFFu

#define MAX30102_FIFO_DEPTH      32u

/** Kiểm tra PART_ID, reset, cấu hình chế độ SpO2, đọc lại để xác nhận. */
bool max30102_init(void);
bool max30102_is_ready(void);

/** Đọc mọi mẫu đang có trong FIFO (tối đa max_samples).
 *  Trả về số mẫu đọc được, hoặc -1 nếu lỗi I2C. */
int  max30102_read_fifo(uint32_t *red, uint32_t *ir, uint8_t max_samples);

/** Số lần FIFO bị tràn (mất mẫu do đọc chậm) - dùng để đánh giá. */
uint32_t max30102_overflow_count(void);

#endif // MAX30102_H
