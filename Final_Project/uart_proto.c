/***************************************************************************//**
 * @file uart_proto.c
 * @brief Nhận/gửi bản tin có khung + checksum qua VCOM (IO Stream: USART "vcom").
 ******************************************************************************/
#include "uart_proto.h"
#include "sl_component_catalog.h"
#include "sl_iostream.h"
#include "sl_iostream_uart.h"
#include "sl_iostream_init_usart_instances.h"
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

static uart_proto_handler_t s_handler = NULL;
static char     s_line[UART_PROTO_MAX_LINE];
static uint16_t s_len = 0;
static bool     s_overflow = false;
static uint32_t s_errors = 0;

static uint8_t checksum(const char *s, size_t n)
{
  uint8_t cs = 0;
  size_t i;
  for (i = 0; i < n; i++) {
    cs ^= (uint8_t)s[i];
  }
  return cs;
}

static int hex_val(char c)
{
  if ((c >= '0') && (c <= '9')) return c - '0';
  if ((c >= 'A') && (c <= 'F')) return c - 'A' + 10;
  if ((c >= 'a') && (c <= 'f')) return c - 'a' + 10;
  return -1;
}

void uart_proto_send(const char *body)
{
  char frame[UART_PROTO_MAX_LINE + 8];
  int n = snprintf(frame, sizeof(frame), "$%s*%02X\r\n",
                   body, checksum(body, strlen(body)));
  if (n > 0) {
    if ((size_t)n >= sizeof(frame)) {
      n = (int)sizeof(frame) - 1;
    }
    (void)sl_iostream_write(sl_iostream_vcom_handle, frame, (size_t)n);
  }
}

static void send_nak(const char *what, const char *reason)
{
  char body[48];
  s_errors++;
  (void)snprintf(body, sizeof(body), "NAK,%s,%s", what, reason);
  uart_proto_send(body);
}

static void process_line(char *line)
{
  char *star;
  char *argv[UART_PROTO_MAX_FIELDS];
  uint8_t argc = 0;
  int h, l;
  char *p;

  // Bỏ qua dòng trống và ký tự rác trước '$'
  p = strchr(line, '$');
  if (p == NULL) {
    return;
  }
  line = p + 1;

  star = strrchr(line, '*');
  if ((star == NULL) || (strlen(star) < 3u)) {
    send_nak("?", "BADFMT");
    return;
  }
  h = hex_val(star[1]);
  l = hex_val(star[2]);
  if ((h < 0) || (l < 0)
      || (checksum(line, (size_t)(star - line)) != (uint8_t)((h << 4) | l))) {
    send_nak("?", "BADCS");
    return;
  }
  *star = '\0';

  // Tách trường theo dấu ','
  p = line;
  while ((p != NULL) && (argc < UART_PROTO_MAX_FIELDS)) {
    argv[argc++] = p;
    p = strchr(p, ',');
    if (p != NULL) {
      *p++ = '\0';
    }
  }
  if ((argc == 0u) || (argv[0][0] == '\0')) {
    send_nak("?", "BADFMT");
    return;
  }
  if (s_handler != NULL) {
    s_handler(argc, argv);
  }
}

void uart_proto_init(uart_proto_handler_t handler)
{
  s_handler = handler;
  s_len = 0;
  s_overflow = false;
  // Đọc không chặn: vòng lặp chính (BLE, LCD, cảm biến) không bị treo chờ PC.
  // Bare-metal: sl_iostream_read() vốn không chặn (trả SL_STATUS_EMPTY khi hết
  // dữ liệu). Hàm set_read_block chỉ tồn tại khi có RTOS (kernel).
#if defined(SL_CATALOG_KERNEL_PRESENT)
  sl_iostream_uart_set_read_block(sl_iostream_uart_vcom_handle, false);
#endif
}

void uart_proto_poll(void)
{
  char buf[32];
  size_t n = 0;
  size_t i;

  while ((sl_iostream_read(sl_iostream_vcom_handle, buf, sizeof(buf), &n)
          == SL_STATUS_OK) && (n > 0u)) {
    for (i = 0; i < n; i++) {
      char c = buf[i];
      if ((c == '\r') || (c == '\n')) {
        if (s_overflow) {
          send_nak("?", "TOOLONG");
        } else if (s_len > 0u) {
          s_line[s_len] = '\0';
          process_line(s_line);
        }
        s_len = 0;
        s_overflow = false;
      } else if (c == '$') {
        // '$' luôn bắt đầu khung mới -> tự đồng bộ lại nếu khung trước bị mất
        s_line[0] = c;
        s_len = 1;
        s_overflow = false;
      } else if (!s_overflow) {
        if (s_len < (UART_PROTO_MAX_LINE - 1u)) {
          s_line[s_len++] = c;
        } else {
          s_overflow = true;
        }
      }
    }
    n = 0;
  }
}

uint32_t uart_proto_error_count(void)
{
  return s_errors;
}
