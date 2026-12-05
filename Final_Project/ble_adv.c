/***************************************************************************//**
 * @file ble_adv.c
 ******************************************************************************/
#include "ble_adv.h"
#include "sl_bt_api.h"
#include "app_log.h"
#include <string.h>
#include <stdbool.h>

#define ADV_NO_DATA       0x7FFF
#define COMPANY_ID_LO     0xFFu
#define COMPANY_ID_HI     0x02u
#define ADV_MAX_LEN       31u

static uint8_t  s_handle = 0xFF;
static uint16_t s_interval_ms = CFG_DEFAULT_ADV_MS;
static bool     s_running = false;
static uint8_t  s_adv[ADV_MAX_LEN];
static uint8_t  s_adv_len = 0;

static void put_i16(uint8_t *p, int32_t v)
{
  if (v > 32767) {
    v = 32767;
  }
  if (v < -32768) {
    v = -32768;
  }
  p[0] = (uint8_t)((uint16_t)v & 0xFFu);
  p[1] = (uint8_t)(((uint16_t)v >> 8) & 0xFFu);
}

static void build_packet(const app_sample_t *s)
{
  uint8_t i = 0;
  const char *name = APP_DEVICE_NAME;
  uint8_t name_len = (uint8_t)strlen(name);
  bool ppg = (s != NULL) && ((s->status & STATUS_PPG_OK) != 0u);
  bool tc  = (s != NULL) && ((s->status & STATUS_TC_OK) != 0u);
  uint16_t spo2 = ppg ? (uint16_t)s->spo2_d : 0xFFFFu;

  // Flags: LE General Discoverable, BR/EDR not supported
  s_adv[i++] = 0x02; s_adv[i++] = 0x01; s_adv[i++] = 0x06;

  // Manufacturer Specific Data: 1 (type) + 2 (company) + 8 (payload) = 11
  s_adv[i++] = 11;
  s_adv[i++] = 0xFF;
  s_adv[i++] = COMPANY_ID_LO;
  s_adv[i++] = COMPANY_ID_HI;
  s_adv[i++] = APP_DEVICE_ID;
  s_adv[i++] = (s != NULL) ? (uint8_t)(s->seq & 0xFFu) : 0u;
  s_adv[i++] = (s != NULL) ? s->status : 0u;
  put_i16(&s_adv[i], tc ? s->tc_temp_c : ADV_NO_DATA); i += 2;
  s_adv[i++] = (ppg && (s->hr_bpm >= 0) && (s->hr_bpm < 255)) ? (uint8_t)s->hr_bpm : 0xFFu;
  s_adv[i++] = (uint8_t)(spo2 & 0xFFu);
  s_adv[i++] = (uint8_t)(spo2 >> 8);

  // Local name: Complete (0x09) nếu đủ chỗ, ngược lại Shortened (0x08)
  {
    uint8_t room = (uint8_t)(ADV_MAX_LEN - i - 2u);
    uint8_t type = 0x09;
    if (name_len > room) {
      name_len = room;
      type = 0x08;
    }
    s_adv[i++] = (uint8_t)(name_len + 1u);
    s_adv[i++] = type;
    memcpy(&s_adv[i], name, name_len);
    i = (uint8_t)(i + name_len);
  }
  s_adv_len = i;
}

static sl_status_t apply_timing(uint16_t interval_ms)
{
  // Đơn vị 0.625 ms: ms * 1.6
  uint32_t units = ((uint32_t)interval_ms * 16u) / 10u;
  return sl_bt_advertiser_set_timing(s_handle, units, units, 0, 0);
}

sl_status_t ble_adv_start(uint16_t interval_ms)
{
  sl_status_t sc;

  if (s_handle == 0xFF) {
    sc = sl_bt_advertiser_create_set(&s_handle);
    if (sc != SL_STATUS_OK) {
      app_log_error("BLE: create_set loi 0x%04lx\r\n", (unsigned long)sc);
      return sc;
    }
  }
  s_interval_ms = interval_ms;
  sc = apply_timing(interval_ms);
  if (sc != SL_STATUS_OK) {
    app_log_error("BLE: set_timing loi 0x%04lx\r\n", (unsigned long)sc);
    return sc;
  }
  build_packet(NULL);
  sc = sl_bt_legacy_advertiser_set_data(s_handle,
                                        sl_bt_advertiser_advertising_data_packet,
                                        s_adv_len, s_adv);
  if (sc != SL_STATUS_OK) {
    app_log_error("BLE: set_data loi 0x%04lx\r\n", (unsigned long)sc);
    return sc;
  }
  sc = sl_bt_legacy_advertiser_start(s_handle,
                                     sl_bt_legacy_advertiser_non_connectable);
  if (sc == SL_STATUS_OK) {
    s_running = true;
    app_log_info("BLE: quang ba '%s', chu ky %u ms\r\n",
                 APP_DEVICE_NAME, (unsigned)interval_ms);
  } else {
    app_log_error("BLE: start loi 0x%04lx\r\n", (unsigned long)sc);
  }
  return sc;
}

sl_status_t ble_adv_set_interval(uint16_t interval_ms)
{
  sl_status_t sc;

  if (!s_running) {
    s_interval_ms = interval_ms;
    return SL_STATUS_OK;   // sẽ áp dụng khi boot xong
  }
  (void)sl_bt_advertiser_stop(s_handle);
  sc = apply_timing(interval_ms);
  if (sc == SL_STATUS_OK) {
    s_interval_ms = interval_ms;
  } else {
    (void)apply_timing(s_interval_ms);   // giữ cấu hình cũ nếu lỗi
  }
  (void)sl_bt_legacy_advertiser_set_data(s_handle,
                                         sl_bt_advertiser_advertising_data_packet,
                                         s_adv_len, s_adv);
  (void)sl_bt_legacy_advertiser_start(s_handle,
                                      sl_bt_legacy_advertiser_non_connectable);
  return sc;
}

sl_status_t ble_adv_update(const app_sample_t *s)
{
  if (!s_running) {
    return SL_STATUS_INVALID_STATE;
  }
  build_packet(s);
  return sl_bt_legacy_advertiser_set_data(s_handle,
                                          sl_bt_advertiser_advertising_data_packet,
                                          s_adv_len, s_adv);
}
