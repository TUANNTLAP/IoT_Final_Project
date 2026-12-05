/***************************************************************************//**
 * @file lcd_view.c
 ******************************************************************************/
#include "lcd_view.h"
#include "sl_board_control.h"
#include "dmd.h"
#include "glib.h"
#include "app_log.h"
#include <stdio.h>
#include <stdlib.h>

static GLIB_Context_t s_glib;
static bool s_ready = false;

static const char *filter_name(uint8_t f)
{
  switch (f) {
    case FILTER_NONE:       return "Khong loc";
    case FILTER_MOVING_AVG: return "TB truot";
    case FILTER_MEDIAN:     return "Trung vi";
    default:                return "?";
  }
}

/* In số nguyên có hệ số 10^dec thành chuỗi có dấu thập phân (không dùng float
 * trong printf vì newlib-nano mặc định tắt %f). */
static void fmt_fixed(char *out, size_t n, int32_t v, uint8_t dec)
{
  int32_t div = (dec == 2u) ? 100 : 10;
  const char *sign = (v < 0) ? "-" : "";
  int32_t a = abs(v);
  if (dec == 2u) {
    (void)snprintf(out, n, "%s%ld.%02ld", sign, (long)(a / div), (long)(a % div));
  } else {
    (void)snprintf(out, n, "%s%ld.%01ld", sign, (long)(a / div), (long)(a % div));
  }
}

static void line(uint8_t row, const char *text)
{
  (void)GLIB_drawStringOnLine(&s_glib, text, row, GLIB_ALIGN_LEFT, 2, 2, true);
}

bool lcd_view_init(void)
{
  EMSTATUS st;

  (void)sl_board_enable_display();
  st = DMD_init(0);
  if (st != DMD_OK) {
    app_log_error("LCD: DMD_init loi %ld\r\n", (long)st);
    return false;
  }
  st = GLIB_contextInit(&s_glib);
  if (st != GLIB_OK) {
    app_log_error("LCD: GLIB_contextInit loi %ld\r\n", (long)st);
    return false;
  }
  s_glib.backgroundColor = White;
  s_glib.foregroundColor = Black;
  GLIB_setFont(&s_glib, (GLIB_Font_t *)&GLIB_FontNarrow6x8);
  GLIB_clear(&s_glib);
  line(0, "DO AN IOT 2026 - CAU 1");
  line(2, "Dang khoi dong...");
  DMD_updateDisplay();
  s_ready = true;
  return true;
}

void lcd_view_update(const app_sample_t *s, const app_cfg_t *cfg, bool pc_linked)
{
  char a[16], b[16], txt[32];
  uint8_t row = 0;

  if (!s_ready) {
    return;
  }
  GLIB_clear(&s_glib);
  // Font 6x8 + giãn dòng => tối đa ~12 dòng trên màn 128 px
  line(row++, "DO AN IOT 2026 - CAU 1");

  if ((cfg->mask & SENSOR_MASK_TC) != 0u) {
    if ((s->status & STATUS_TC_OK) != 0u) {
      fmt_fixed(a, sizeof(a), s->tc_temp_c, 2);
      (void)snprintf(txt, sizeof(txt), "Nhiet do K: %s C", a);
    } else if ((s->status & STATUS_TC_OPEN) != 0u) {
      (void)snprintf(txt, sizeof(txt), "Nhiet do K: ho mach");
    } else {
      (void)snprintf(txt, sizeof(txt), "MAX6675: LOI");
    }
    line(row++, txt);
  }

  if ((cfg->mask & SENSOR_MASK_PPG) != 0u) {
    if ((s->status & STATUS_PPG_OK) != 0u) {
      (void)snprintf(txt, sizeof(txt), "Nhip tim : %ld bpm", (long)s->hr_bpm);
      line(row++, txt);
      fmt_fixed(b, sizeof(b), s->spo2_d, 1);
      (void)snprintf(txt, sizeof(txt), "SpO2     : %s %%", b);
      line(row++, txt);
    } else if ((s->status & STATUS_PPG_ERROR) != 0u) {
      line(row++, "MAX30102: LOI");
      row++;
    } else if ((s->status & STATUS_NO_FINGER) != 0u) {
      line(row++, "Dat ngon tay len");
      line(row++, "cam bien MAX30102");
    } else {
      line(row++, "Nhip tim : dang do...");
      line(row++, "SpO2     : giu yen tay");
    }
  }
  row++;

  (void)snprintf(txt, sizeof(txt), "Chu ky do: %lu ms", (unsigned long)cfg->period_ms);
  line(row++, txt);
  (void)snprintf(txt, sizeof(txt), "Chu ky BLE: %u ms", (unsigned)cfg->adv_ms);
  line(row++, txt);
  (void)snprintf(txt, sizeof(txt), "Loc: %s n=%u", filter_name(cfg->filter),
                 (unsigned)cfg->window);
  line(row++, txt);
  (void)snprintf(txt, sizeof(txt), "Mau #%lu  PC:%s", (unsigned long)s->seq,
                 pc_linked ? "OK" : "--");
  line(row++, txt);

  DMD_updateDisplay();
}
