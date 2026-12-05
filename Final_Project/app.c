/***************************************************************************//**
 * @file app.c
 * @brief Câu 1 - Hệ thống đo nhiệt độ, độ ẩm (Đồ án Thực hành Giao tiếp máy tính
 *        và thu nhận dữ liệu 2026).
 *
 * Luồng chính (bare-metal, không chặn):
 *   Sleeptimer 200 ms   -> cờ s_ppg_due    : đọc FIFO MAX30102 (I2C), đưa vào
 *                                            thuật toán nhịp tim / SpO2
 *   Sleeptimer period   -> cờ s_sample_due : đọc MAX6675 (SPI), lấy kết quả
 *                                            HR/SpO2 mới nhất -> lọc -> gửi $DATA
 *                                            -> vẽ LCD -> cập nhật gói BLE
 *   uart_proto_poll()   : nhận lệnh cấu hình từ PC (checksum, ACK/NAK)
 *   sl_bt_on_event(boot): bắt đầu quảng bá BLE
 ******************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "sl_bluetooth.h"
#include "sl_sleeptimer.h"
#include "app_assert.h"
#include "app_log.h"
#include "app.h"

#include "app_config.h"
#include "cfg_store.h"
#include "uart_proto.h"
#include "max30102.h"
#include "ppg_algo.h"
#include "max6675.h"
#include "data_filter.h"
#include "lcd_view.h"
#include "ble_adv.h"

#define PC_LINK_TIMEOUT_MS     10000u   // Không nhận lệnh/ping trong 10 s => "PC: --"
#define PPG_POLL_MS            200u     // Chu kỳ đọc FIFO MAX30102
#define PPG_RETRY_INTERVAL_MS  5000u    // Thử khởi tạo lại MAX30102 khi lỗi
#define PPG_RESULT_VALID_MS    5000u    // Kết quả HR/SpO2 cũ hơn 5 s coi như hết hạn
#define TC_CACHE_VALID_MS      3000u

/* --------------------------------- Trạng thái ------------------------------ */
typedef enum { CH_TC = 0, CH_HR, CH_SPO2, CH_COUNT } channel_t;

static app_cfg_t     s_cfg;
static app_sample_t  s_sample;
static uint32_t      s_boot_id;
static data_filter_t s_filter[CH_COUNT];

static sl_sleeptimer_timer_handle_t s_sample_timer;
static sl_sleeptimer_timer_handle_t s_ppg_timer;
static volatile bool s_sample_due = false;
static volatile bool s_ppg_due = false;

static uint64_t s_last_pc_rx_ms = 0;
static bool     s_pc_seen = false;

/* MAX30102 / thuật toán */
static uint64_t     s_last_ppg_retry_ms = 0;
static ppg_result_t s_ppg;                 // kết quả thuật toán gần nhất
static uint64_t     s_ppg_ms = 0;          // thời điểm có kết quả đó
static bool         s_ppg_have = false;

/* MAX6675 */
static bool     s_tc_ready = false;
static bool     s_tc_cache_valid = false;
static uint64_t s_tc_cache_ms = 0;
static int32_t  s_tc_cache = 0;

/* --------------------------------- Tiện ích -------------------------------- */
static uint64_t now_ms(void)
{
  uint64_t ms = 0;
  (void)sl_sleeptimer_tick64_to_ms(sl_sleeptimer_get_tick_count64(), &ms);
  return ms;
}

static bool pc_linked(void)
{
  return s_pc_seen && ((now_ms() - s_last_pc_rx_ms) < PC_LINK_TIMEOUT_MS);
}

static void reset_filters(void)
{
  uint8_t i;
  for (i = 0; i < CH_COUNT; i++) {
    data_filter_reset(&s_filter[i]);
  }
}

static int32_t filt(channel_t ch, int32_t v)
{
  return data_filter_apply(&s_filter[ch], v, s_cfg.filter, s_cfg.window);
}

static bool parse_u32(const char *s, uint32_t *out)
{
  char *end = NULL;
  unsigned long v;
  if ((s == NULL) || (*s == '\0')) {
    return false;
  }
  v = strtoul(s, &end, 10);
  if ((end == NULL) || (*end != '\0')) {
    return false;
  }
  *out = (uint32_t)v;
  return true;
}

/* ------------------------------ Gửi bản tin PC ----------------------------- */
static void send_cfg(void)
{
  char body[64];
  (void)snprintf(body, sizeof(body), "CFG,%lu,%u,%u,%u,%u",
                 (unsigned long)s_cfg.period_ms, (unsigned)s_cfg.adv_ms,
                 (unsigned)s_cfg.filter, (unsigned)s_cfg.window,
                 (unsigned)s_cfg.mask);
  uart_proto_send(body);
}

static void fmt_or_na(char *out, size_t n, bool ok, int32_t v)
{
  if (ok) {
    (void)snprintf(out, n, "%ld", (long)v);
  } else {
    (void)snprintf(out, n, "NA");
  }
}

/* $DATA,<boot>,<seq>,<uptime_ms>,<status>,<tcT x100>,<hr>,<spo2 x10> */
static void send_data(const app_sample_t *s)
{
  char body[UART_PROTO_MAX_LINE];
  char t[12], h[12], o[12];
  bool ppg = (s->status & STATUS_PPG_OK) != 0u;
  bool tc  = (s->status & STATUS_TC_OK) != 0u;

  fmt_or_na(t, sizeof(t), tc,  s->tc_temp_c);
  fmt_or_na(h, sizeof(h), ppg, s->hr_bpm);
  fmt_or_na(o, sizeof(o), ppg, s->spo2_d);

  (void)snprintf(body, sizeof(body), "DATA,%lu,%lu,%lu,%u,%s,%s,%s",
                 (unsigned long)s_boot_id, (unsigned long)s->seq,
                 (unsigned long)(uint32_t)s->uptime_ms, (unsigned)s->status,
                 t, h, o);
  uart_proto_send(body);
}

/* ------------------------------ Lấy mẫu cảm biến --------------------------- */
static void sample_timer_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;
  s_sample_due = true;   // Chỉ đặt cờ, xử lý trong vòng lặp chính
}

static void ppg_timer_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;
  s_ppg_due = true;
}

static void restart_sample_timer(void)
{
  sl_status_t sc;
  (void)sl_sleeptimer_stop_timer(&s_sample_timer);
  sc = sl_sleeptimer_start_periodic_timer_ms(&s_sample_timer, s_cfg.period_ms,
                                             sample_timer_cb, NULL, 0, 0);
  app_assert_status(sc);
}

/* Đọc FIFO MAX30102 (gọi mỗi 200 ms) và chạy thuật toán khi đủ dữ liệu. */
static void service_ppg(uint64_t now)
{
  static uint32_t red[MAX30102_FIFO_DEPTH];
  static uint32_t ir[MAX30102_FIFO_DEPTH];
  ppg_result_t r;
  int n, i;

  if ((s_cfg.mask & SENSOR_MASK_PPG) == 0u) {
    return;
  }
  if (!max30102_is_ready()) {
    if ((now - s_last_ppg_retry_ms) >= PPG_RETRY_INTERVAL_MS) {
      s_last_ppg_retry_ms = now;
      app_log_info("MAX30102: thu khoi tao lai...\r\n");
      if (max30102_init()) {
        ppg_reset();
      }
    }
    return;
  }

  n = max30102_read_fifo(red, ir, MAX30102_FIFO_DEPTH);
  if (n < 0) {
    app_log_warning("MAX30102: doc FIFO loi -> se khoi tao lai\r\n");
    s_last_ppg_retry_ms = now;
    return;
  }
  for (i = 0; i < n; i++) {
    ppg_push(red[i], ir[i]);
  }
  if (ppg_compute(&r)) {
    s_ppg = r;
    s_ppg_ms = now;
    s_ppg_have = true;
  }
}

static void read_ppg(app_sample_t *s, uint64_t now)
{
  if (!max30102_is_ready()) {
    s->status |= STATUS_PPG_ERROR;
    return;
  }
  if (!s_ppg_have || ((now - s_ppg_ms) > PPG_RESULT_VALID_MS)) {
    return;                               // đang thu thập 4 s dữ liệu đầu
  }
  if (!s_ppg.finger) {
    s->status |= STATUS_NO_FINGER;
    data_filter_reset(&s_filter[CH_HR]);  // bỏ lịch sử khi rút tay
    data_filter_reset(&s_filter[CH_SPO2]);
    return;
  }
  if (s_ppg.hr_valid && s_ppg.spo2_valid) {
    s->hr_bpm = filt(CH_HR, s_ppg.hr_bpm);
    s->spo2_d = filt(CH_SPO2, s_ppg.spo2_d);
    s->status |= STATUS_PPG_OK;
  }
}

static void read_tc(app_sample_t *s, uint64_t now)
{
  int32_t t = 0;
  max6675_status_t st;

  if (!s_tc_ready) {
    s->status |= STATUS_TC_ERROR;
    return;
  }
  st = max6675_read(&t);
  if (st == MAX6675_OK) {
    s_tc_cache = filt(CH_TC, t);
    s_tc_cache_ms = now;
    s_tc_cache_valid = true;
  } else if (st == MAX6675_ERR_OPEN) {
    s->status |= STATUS_TC_OPEN;
    s_tc_cache_valid = false;
    app_log_warning("MAX6675: %s\r\n", max6675_status_str(st));
  } else if (st != MAX6675_ERR_TOO_SOON) {
    s->status |= STATUS_TC_ERROR;
    app_log_warning("MAX6675: %s\r\n", max6675_status_str(st));
  }

  if (s_tc_cache_valid && ((now - s_tc_cache_ms) <= TC_CACHE_VALID_MS)) {
    s->tc_temp_c = s_tc_cache;
    s->status |= STATUS_TC_OK;
  }
}

static void do_sample(void)
{
  uint64_t now = now_ms();

  s_sample.seq++;
  s_sample.uptime_ms = now;
  s_sample.status = (s_cfg.filter != FILTER_NONE) ? STATUS_FILTER_ON : 0u;

  if ((s_cfg.mask & SENSOR_MASK_PPG) != 0u) {
    read_ppg(&s_sample, now);
  }
  if ((s_cfg.mask & SENSOR_MASK_TC) != 0u) {
    read_tc(&s_sample, now);
  }

  send_data(&s_sample);
  lcd_view_update(&s_sample, &s_cfg, pc_linked());
  (void)ble_adv_update(&s_sample);
}

/* ------------------------------ Lệnh từ PC --------------------------------- */
static void ack(const char *name, uint32_t value)
{
  char body[48];
  (void)snprintf(body, sizeof(body), "ACK,%s,%lu", name, (unsigned long)value);
  uart_proto_send(body);
}

static void nak(const char *name, const char *reason)
{
  char body[48];
  (void)snprintf(body, sizeof(body), "NAK,%s,%s", name, reason);
  uart_proto_send(body);
}

static void handle_set(const char *name, const char *arg)
{
  app_cfg_t next = s_cfg;
  uint32_t v = 0;

  if (strcmp(name, "DEFAULT") == 0) {
    cfg_set_defaults(&next);
  } else {
    if (!parse_u32(arg, &v)) {
      nak(name, "BADFMT");
      return;
    }
    if (strcmp(name, "PERIOD") == 0) {
      next.period_ms = v;
    } else if (strcmp(name, "ADV") == 0) {
      next.adv_ms = (v <= 0xFFFFu) ? (uint16_t)v : 0u;
    } else if (strcmp(name, "FILTER") == 0) {
      next.filter = (v <= 0xFFu) ? (uint8_t)v : 0xFFu;
    } else if (strcmp(name, "WINDOW") == 0) {
      next.window = (v <= 0xFFu) ? (uint8_t)v : 0xFFu;
    } else if (strcmp(name, "MASK") == 0) {
      next.mask = (v <= 0xFFu) ? (uint8_t)v : 0xFFu;
    } else {
      nak(name, "UNKNOWN");
      return;
    }
  }

  if (!cfg_is_valid(&next)) {
    nak(name, "RANGE");
    return;
  }

  // Áp dụng phần thay đổi
  if (next.adv_ms != s_cfg.adv_ms) {
    if (ble_adv_set_interval(next.adv_ms) != SL_STATUS_OK) {
      nak(name, "BLE");
      return;
    }
  }
  if ((next.filter != s_cfg.filter) || (next.window != s_cfg.window)) {
    reset_filters();
  }
  if (((next.mask & SENSOR_MASK_PPG) != 0u) && ((s_cfg.mask & SENSOR_MASK_PPG) == 0u)) {
    ppg_reset();                      // bật lại MAX30102: thu thập cửa sổ mới
    s_ppg_have = false;
  }
  {
    bool period_changed = (next.period_ms != s_cfg.period_ms);
    s_cfg = next;
    if (period_changed) {
      restart_sample_timer();
    }
  }

  if (!cfg_store_save(&s_cfg)) {
    nak(name, "FLASH");   // đã áp dụng nhưng không lưu được
  } else {
    ack(name, v);
  }
  send_cfg();   // PC đồng bộ lại toàn bộ cấu hình
  app_log_info("CFG: period=%lu adv=%u filter=%u win=%u mask=%u\r\n",
               (unsigned long)s_cfg.period_ms, (unsigned)s_cfg.adv_ms,
               (unsigned)s_cfg.filter, (unsigned)s_cfg.window,
               (unsigned)s_cfg.mask);
  lcd_view_update(&s_sample, &s_cfg, true);
}

static void on_pc_frame(uint8_t argc, char *argv[])
{
  char body[48];

  s_last_pc_rx_ms = now_ms();
  s_pc_seen = true;

  if (strcmp(argv[0], "PING") == 0) {
    (void)snprintf(body, sizeof(body), "PONG,%lu,%lu",
                   (unsigned long)s_boot_id, (unsigned long)(uint32_t)now_ms());
    uart_proto_send(body);
  } else if (strcmp(argv[0], "GET") == 0) {
    if ((argc >= 2u) && (strcmp(argv[1], "CFG") == 0)) {
      send_cfg();
    } else {
      nak("GET", "UNKNOWN");
    }
  } else if (strcmp(argv[0], "SET") == 0) {
    if (argc < 2u) {
      nak("SET", "BADFMT");
    } else {
      handle_set(argv[1], (argc >= 3u) ? argv[2] : NULL);
    }
  } else {
    nak(argv[0], "UNKNOWN");
  }
}

/* ------------------------------ API ứng dụng ------------------------------- */
void app_init(void)
{
  app_log("\r\n");
  app_log_info("=== Do an IoT 2026 - Cau 1 (FW %s) ===\r\n", APP_FW_VERSION);

  cfg_store_load(&s_cfg);
  s_boot_id = cfg_store_next_boot_id();
  reset_filters();
  memset(&s_sample, 0, sizeof(s_sample));

  uart_proto_init(on_pc_frame);
  (void)lcd_view_init();            // LCD trước: để MAX6675 biết USART nào đã bị chiếm
  s_tc_ready = max6675_init();
  ppg_reset();
  (void)max30102_init();
  s_last_ppg_retry_ms = now_ms();

  {
    char body[32];
    (void)snprintf(body, sizeof(body), "BOOT,%lu,%s",
                   (unsigned long)s_boot_id, APP_FW_VERSION);
    uart_proto_send(body);
  }
  send_cfg();
  restart_sample_timer();
  app_assert_status(sl_sleeptimer_start_periodic_timer_ms(&s_ppg_timer, PPG_POLL_MS,
                                                          ppg_timer_cb, NULL, 0, 0));
}

void app_process_action(void)
{
  uart_proto_poll();

  if (s_ppg_due) {
    s_ppg_due = false;
    service_ppg(now_ms());
  }
  if (s_sample_due) {
    s_sample_due = false;
    do_sample();
  }
}

/**************************************************************************//**
 * Bluetooth stack event handler.
 *****************************************************************************/
void sl_bt_on_event(sl_bt_msg_t *evt)
{
  sl_status_t sc;
  bd_addr address;
  uint8_t address_type;

  switch (SL_BT_MSG_ID(evt->header)) {
    case sl_bt_evt_system_boot_id:
      sc = sl_bt_system_get_identity_address(&address, &address_type);
      app_assert_status(sc);
      app_log_info("BLE: dia chi %02X:%02X:%02X:%02X:%02X:%02X\r\n",
                   address.addr[5], address.addr[4], address.addr[3],
                   address.addr[2], address.addr[1], address.addr[0]);
      sc = ble_adv_start(s_cfg.adv_ms);
      app_assert_status(sc);
      break;

    default:
      break;
  }
}
