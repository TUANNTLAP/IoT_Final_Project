/***************************************************************************//**
 * @file ble_adv.h
 * @brief Quảng bá BLE (legacy, non-connectable) chứa tên thiết bị + dữ liệu
 *        cảm biến trong trường Manufacturer Specific Data (theo cấu trúc Lab 5).
 *
 * Gói quảng bá (31 byte tối đa):
 *   [02 01 06]                               Flags
 *   [0B FF FF 02 ID SEQ ST TT TT HR OO OO]   Manufacturer Specific Data
 *       FF 02    : Company ID 0x02FF (little-endian, giống Lab 5)
 *       ID       : APP_DEVICE_ID
 *       SEQ      : 8 bit thấp của số thứ tự mẫu
 *       ST       : cờ trạng thái (STATUS_*)
 *       TT TT    : nhiệt độ cặp nhiệt (MAX6675), int16 LE, x0.01 °C  (0x7FFF = không có)
 *       HR       : nhịp tim, uint8, bpm                               (0xFF = không có)
 *       OO OO    : SpO2, uint16 LE, x0.1 %                            (0xFFFF = không có)
 *   [LL 09 'I' 'O' 'T' ...]                  Complete Local Name
 ******************************************************************************/
#ifndef BLE_ADV_H
#define BLE_ADV_H

#include <stdint.h>
#include "sl_status.h"
#include "app_config.h"

/** Gọi khi nhận sự kiện system_boot. */
sl_status_t ble_adv_start(uint16_t interval_ms);
/** Đổi chu kỳ quảng bá (dừng - đặt lại timing - chạy lại). */
sl_status_t ble_adv_set_interval(uint16_t interval_ms);
/** Cập nhật dữ liệu cảm biến trong gói quảng bá (không cần dừng quảng bá). */
sl_status_t ble_adv_update(const app_sample_t *s);

#endif // BLE_ADV_H
