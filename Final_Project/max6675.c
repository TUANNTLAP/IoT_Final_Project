/***************************************************************************//**
 * @file max6675.c
 ******************************************************************************/
#include "max6675.h"
#include "em_cmu.h"
#include "em_usart.h"
#include "sl_sleeptimer.h"
#include "app_log.h"
#include <stddef.h>

static USART_TypeDef *s_usart = NULL;
static int      s_index = -1;
static uint64_t s_last_ms = 0;
static bool     s_has_read = false;
static max6675_stats_t s_stats;

static uint64_t now_ms(void)
{
  uint64_t ms = 0;
  (void)sl_sleeptimer_tick64_to_ms(sl_sleeptimer_get_tick_count64(), &ms);
  return ms;
}

static USART_TypeDef *usart_from_index(int i, CMU_Clock_TypeDef *clk)
{
  switch (i) {
    case 0: *clk = cmuClock_USART0; return USART0;
#if USART_COUNT > 1
    case 1: *clk = cmuClock_USART1; return USART1;
#endif
#if USART_COUNT > 2
    case 2: *clk = cmuClock_USART2; return USART2;
#endif
    default: return NULL;
  }
}

/* USART "rảnh" = chưa được driver nào định tuyến chân (ROUTEEN = 0). */
static int pick_free_usart(void)
{
  int i;
  for (i = (int)USART_COUNT - 1; i >= 0; i--) {
    if (GPIO->USARTROUTE[i].ROUTEEN == 0u) {
      return i;
    }
  }
  return -1;
}

bool max6675_init(void)
{
  USART_InitSync_TypeDef init = USART_INITSYNC_DEFAULT;
  CMU_Clock_TypeDef clk = cmuClock_USART0;
  int idx = MAX6675_USART_INDEX;

  if (idx < 0) {
    idx = pick_free_usart();
  }
  s_usart = usart_from_index(idx, &clk);
  if (s_usart == NULL) {
    app_log_error("MAX6675: khong con USART trong cho SPI\r\n");
    return false;
  }
  s_index = idx;

  CMU_ClockEnable(cmuClock_GPIO, true);
  CMU_ClockEnable(clk, true);

  // CS tích cực mức thấp -> để mức cao khi rảnh
  GPIO_PinModeSet(MAX6675_CS_PORT, MAX6675_CS_PIN, gpioModePushPull, 1);
  GPIO_PinModeSet(MAX6675_SCK_PORT, MAX6675_SCK_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(MAX6675_SO_PORT, MAX6675_SO_PIN, gpioModeInputPull, 1);  // kéo lên: thả nổi => 0xFFFF

  // SPI master, mode 0 (CPOL=0, CPHA=0): MAX6675 đổi SO ở sườn xuống, ta lấy mẫu ở sườn lên
  init.enable    = usartEnable;
  init.baudrate  = MAX6675_SPI_HZ;
  init.databits  = usartDatabits8;
  init.master    = true;
  init.msbf      = true;
  init.clockMode = usartClockMode0;
  USART_InitSync(s_usart, &init);

  // Định tuyến chân bằng thanh ghi: SCK và RX (MISO). Không dùng TX (MAX6675 chỉ xuất dữ liệu)
  GPIO->USARTROUTE[idx].CLKROUTE =
      ((uint32_t)MAX6675_SCK_PORT << _GPIO_USART_CLKROUTE_PORT_SHIFT)
      | ((uint32_t)MAX6675_SCK_PIN << _GPIO_USART_CLKROUTE_PIN_SHIFT);
  GPIO->USARTROUTE[idx].RXROUTE =
      ((uint32_t)MAX6675_SO_PORT << _GPIO_USART_RXROUTE_PORT_SHIFT)
      | ((uint32_t)MAX6675_SO_PIN << _GPIO_USART_RXROUTE_PIN_SHIFT);
  GPIO->USARTROUTE[idx].ROUTEEN = GPIO_USART_ROUTEEN_CLKPEN | GPIO_USART_ROUTEEN_RXPEN;

  s_last_ms = now_ms();       // chờ lần chuyển đổi đầu tiên
  s_has_read = true;
  app_log_info("MAX6675: SPI tren USART%d @ %lu Hz\r\n", idx,
               (unsigned long)MAX6675_SPI_HZ);
  return true;
}

int max6675_usart_index(void)
{
  return s_index;
}

max6675_status_t max6675_read(int32_t *temp_centi)
{
  uint16_t raw;
  uint8_t hi, lo;
  uint64_t now;
  max6675_status_t st;

  if ((s_usart == NULL) || (temp_centi == NULL)) {
    return MAX6675_ERR_NOT_INIT;
  }
  now = now_ms();
  if (s_has_read && ((now - s_last_ms) < MAX6675_CONV_MS)) {
    return MAX6675_ERR_TOO_SOON;    // đọc sớm sẽ hủy lần chuyển đổi đang chạy
  }
  s_last_ms = now;
  s_has_read = true;

  // Hạ CS -> D15 xuất hiện trên SO -> đọc 16 bit -> nâng CS (bắt đầu chuyển đổi mới)
  GPIO_PinOutClear(MAX6675_CS_PORT, MAX6675_CS_PIN);
  hi = USART_SpiTransfer(s_usart, 0x00);
  lo = USART_SpiTransfer(s_usart, 0x00);
  GPIO_PinOutSet(MAX6675_CS_PORT, MAX6675_CS_PIN);
  raw = (uint16_t)(((uint16_t)hi << 8) | lo);

  if (raw == 0xFFFFu) {
    st = MAX6675_ERR_NO_DEVICE;
    s_stats.no_device++;
  } else if (raw == 0x0000u) {
    st = MAX6675_ERR_BUS;
    s_stats.bus++;
  } else if ((raw & 0x8002u) != 0u) {
    st = MAX6675_ERR_FRAME;           // D15 và D1 luôn phải bằng 0
    s_stats.frame++;
  } else if ((raw & 0x0004u) != 0u) {
    st = MAX6675_ERR_OPEN;
    s_stats.open++;
  } else {
    *temp_centi = (int32_t)((raw >> 3) & 0x0FFFu) * 25;   // 0.25 °C = 25 x 0.01 °C
    st = MAX6675_OK;
    s_stats.ok++;
  }
  return st;
}

const char *max6675_status_str(max6675_status_t st)
{
  switch (st) {
    case MAX6675_OK:            return "OK";
    case MAX6675_ERR_NOT_INIT:  return "chua khoi tao";
    case MAX6675_ERR_NO_DEVICE: return "khong co cam bien (0xFFFF)";
    case MAX6675_ERR_BUS:       return "SO bi keo thap (0x0000)";
    case MAX6675_ERR_FRAME:     return "sai khung (bit D15/D1)";
    case MAX6675_ERR_OPEN:      return "ho mach cap nhiet";
    case MAX6675_ERR_TOO_SOON:  return "chua du 220 ms";
    default:                    return "?";
  }
}

const max6675_stats_t *max6675_get_stats(void)
{
  return &s_stats;
}
