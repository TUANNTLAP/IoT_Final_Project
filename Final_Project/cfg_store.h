/***************************************************************************//**
 * @file cfg_store.h
 * @brief Lưu cấu hình và bộ đếm khởi động vào flash (NVM3) để giữ qua reset.
 ******************************************************************************/
#ifndef CFG_STORE_H
#define CFG_STORE_H

#include <stdbool.h>
#include <stdint.h>
#include "app_config.h"

/** Nạp cấu hình đã lưu; nếu không có/hỏng thì dùng mặc định. */
void     cfg_store_load(app_cfg_t *cfg);
/** Lưu cấu hình hiện tại. */
bool     cfg_store_save(const app_cfg_t *cfg);
/** Tăng và trả về số lần khởi động (boot_id) - giúp PC phân biệt phiên đo. */
uint32_t cfg_store_next_boot_id(void);
/** Kiểm tra một cấu hình có nằm trong giới hạn cho phép. */
bool     cfg_is_valid(const app_cfg_t *cfg);
void     cfg_set_defaults(app_cfg_t *cfg);

#endif // CFG_STORE_H
