/***************************************************************************//**
 * @file uart_proto.h
 * @brief Giao thức đóng khung bản tin UART giữa EFR32 và PC.
 *
 * Định dạng (kiểu NMEA, đọc được trên MobaXterm):
 *     $<TRƯỜNG1>,<TRƯỜNG2>,...*<CS>\r\n
 *   CS = XOR tất cả ký tự giữa '$' và '*', viết 2 chữ số hex in hoa.
 *   Dòng không bắt đầu bằng '$' là log (app_log) -> PC chỉ hiển thị, không xử lý.
 *
 * PC -> MCU:
 *   $PING                     -> $PONG,<boot_id>,<uptime_ms>
 *   $GET,CFG                  -> $CFG,<period>,<adv>,<filter>,<window>,<mask>
 *   $SET,PERIOD,<ms>          (500..60000)
 *   $SET,ADV,<ms>             (100..10240)
 *   $SET,FILTER,<0|1|2>       0 = không lọc, 1 = trung bình trượt, 2 = trung vị
 *   $SET,WINDOW,<n>           (1..10)
 *   $SET,MASK,<1|2|3>         bit0 = MAX30102 (HR/SpO2), bit1 = MAX6675 (cặp nhiệt)
 *   $SET,DEFAULT              khôi phục cấu hình mặc định
 *   Mỗi lệnh SET thành công -> $ACK,<tên>,<giá trị> rồi $CFG,... (đồng bộ)
 *   Lỗi -> $NAK,<tên>,<lý do>   (BADCS | BADFMT | UNKNOWN | RANGE | TOOLONG | FLASH)
 *
 * MCU -> PC (mỗi chu kỳ đo):
 *   $DATA,<boot>,<seq>,<uptime_ms>,<status>,<tcT>,<hr>,<spo2>
 *     tcT: x0.01 °C ; hr: bpm ; spo2: x0.1 % ; "NA" nếu tắt/không có
 *   $BOOT,<boot_id>,<fw_version>  khi khởi động
 ******************************************************************************/
#ifndef UART_PROTO_H
#define UART_PROTO_H

#include <stdint.h>

#define UART_PROTO_MAX_LINE   96u
#define UART_PROTO_MAX_FIELDS 8u

/** Callback nhận một bản tin hợp lệ (đã kiểm tra checksum), đã tách trường. */
typedef void (*uart_proto_handler_t)(uint8_t argc, char *argv[]);

void uart_proto_init(uart_proto_handler_t handler);

/** Gọi trong vòng lặp chính: đọc byte có sẵn, ráp dòng, kiểm tra, gọi handler. */
void uart_proto_poll(void);

/** Gửi một bản tin: body không gồm '$' và '*CS' (vd "ACK,PERIOD,1000"). */
void uart_proto_send(const char *body);

/** Số khung lỗi checksum/định dạng đã nhận (thống kê). */
uint32_t uart_proto_error_count(void);

#endif // UART_PROTO_H
