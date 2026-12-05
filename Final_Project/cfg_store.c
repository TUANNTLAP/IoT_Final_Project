/***************************************************************************//**
 * @file cfg_store.c
 * @brief Lưu cấu hình bằng NVM3 (component "NVM3 Default Instance" có sẵn
 *        trong project Bluetooth - SoC Empty).
 *
 * Bluetooth stack dùng vùng key 0x40000-0x4FFFF; ứng dụng dùng 0x0xxxx.
 ******************************************************************************/
#include "cfg_store.h"
#include "nvm3_default.h"
#include "app_log.h"

#define NVM3_KEY_CFG      0x00001u
#define NVM3_KEY_BOOT_ID  0x00002u
#define CFG_MAGIC         0x43464731u   // "CFG1"

typedef struct {
  uint32_t  magic;
  app_cfg_t cfg;
} stored_cfg_t;

void cfg_set_defaults(app_cfg_t *cfg)
{
  cfg->period_ms = CFG_DEFAULT_PERIOD_MS;
  cfg->adv_ms    = CFG_DEFAULT_ADV_MS;
  cfg->filter    = (uint8_t)CFG_DEFAULT_FILTER;
  cfg->window    = CFG_DEFAULT_WINDOW;
  cfg->mask      = CFG_DEFAULT_MASK;
}

bool cfg_is_valid(const app_cfg_t *cfg)
{
  return (cfg->period_ms >= CFG_PERIOD_MIN_MS) && (cfg->period_ms <= CFG_PERIOD_MAX_MS)
         && (cfg->adv_ms >= CFG_ADV_MIN_MS) && (cfg->adv_ms <= CFG_ADV_MAX_MS)
         && (cfg->filter <= (uint8_t)FILTER_MEDIAN)
         && (cfg->window >= CFG_WINDOW_MIN) && (cfg->window <= CFG_WINDOW_MAX)
         && (cfg->mask != 0u) && ((cfg->mask & ~SENSOR_MASK_ALL) == 0u);
}

void cfg_store_load(app_cfg_t *cfg)
{
  stored_cfg_t s;
  Ecode_t ec = nvm3_readData(nvm3_defaultHandle, NVM3_KEY_CFG, &s, sizeof(s));

  if ((ec == ECODE_NVM3_OK) && (s.magic == CFG_MAGIC) && cfg_is_valid(&s.cfg)) {
    *cfg = s.cfg;
    app_log_info("CFG: nap tu flash\r\n");
  } else {
    cfg_set_defaults(cfg);
    app_log_info("CFG: dung mac dinh (ec=0x%lx)\r\n", (unsigned long)ec);
  }
}

bool cfg_store_save(const app_cfg_t *cfg)
{
  stored_cfg_t s;
  Ecode_t ec;

  s.magic = CFG_MAGIC;
  s.cfg   = *cfg;
  ec = nvm3_writeData(nvm3_defaultHandle, NVM3_KEY_CFG, &s, sizeof(s));
  if (ec != ECODE_NVM3_OK) {
    app_log_error("CFG: luu flash loi 0x%lx\r\n", (unsigned long)ec);
    return false;
  }
  return true;
}

uint32_t cfg_store_next_boot_id(void)
{
  uint32_t boot_id = 0u;
  if (nvm3_readData(nvm3_defaultHandle, NVM3_KEY_BOOT_ID,
                    &boot_id, sizeof(boot_id)) != ECODE_NVM3_OK) {
    boot_id = 0u;
  }
  boot_id++;
  (void)nvm3_writeData(nvm3_defaultHandle, NVM3_KEY_BOOT_ID,
                       &boot_id, sizeof(boot_id));
  return boot_id;
}
