/***************************************************************************//**
 * @file max6675.h
 * @brief Driver MAX6675 (cặp nhiệt K) qua SPI phần cứng: USART chế độ đồng bộ,
 *        cấu hình định tuyến chân bằng thanh ghi GPIO->USARTROUTE (như Lab 3).
 *
 * Nối dây (module MAX6675):
 *   VCC -> EXP_20 (3V3)   GND -> EXP_1
 *   SCK -> PD02 (EXP_11)  CS  -> PD03 (EXP_13)  SO -> PC01 (EXP_6)
 *   Đầu dò cặp nhiệt K: dây đỏ (+) / xanh (-) vào cọc vít của module.
 * Ghi chú: PD02/PD03 dùng chung với LED0/LED1 -> 2 LED sẽ nháy khi đọc SPI.
 *
 * Khung dữ liệu 16 bit (MSB trước):
 *   D15 = 0 (dummy) | D14..D3 = nhiệt độ 12 bit, 0.25 °C/LSB
 *   D2  = 1 khi hở mạch cặp nhiệt | D1 = 0 (device ID) | D0 = trạng thái 3
 ******************************************************************************/
#ifndef MAX6675_H
#define MAX6675_H

#include <stdint.h>
#include <stdbool.h>
#include "em_gpio.h"

#define MAX6675_SCK_PORT   gpioPortD
#define MAX6675_SCK_PIN    2u
#define MAX6675_CS_PORT    gpioPortD
#define MAX6675_CS_PIN     3u
#define MAX6675_SO_PORT    gpioPortC
#define MAX6675_SO_PIN     1u
#define MAX6675_SPI_HZ     1000000u     // MAX6675 cho phép tối đa 4.3 MHz
#define MAX6675_CONV_MS    220u         // thời gian chuyển đổi tối đa

/* USART dùng cho SPI: -1 = tự chọn USART đang rảnh (không bị VCOM/LCD chiếm).
 * Gọi max6675_init() SAU khi LCD đã khởi tạo để biết USART nào đã dùng. */
#ifndef MAX6675_USART_INDEX
#define MAX6675_USART_INDEX  (-1)
#endif

typedef enum {
  MAX6675_OK = 0,
  MAX6675_ERR_NOT_INIT,
  MAX6675_ERR_NO_DEVICE,     // đọc được 0xFFFF: SO thả nổi / chưa cắm module
  MAX6675_ERR_BUS,           // đọc được 0x0000: SO bị kéo thấp / chập
  MAX6675_ERR_FRAME,         // bit cố định D15/D1 sai -> lệch khung / nhiễu
  MAX6675_ERR_OPEN,          // hở mạch cặp nhiệt
  MAX6675_ERR_TOO_SOON       // chưa đủ 220 ms từ lần đọc trước
} max6675_status_t;

typedef struct {
  uint32_t ok, no_device, bus, frame, open;
} max6675_stats_t;

bool max6675_init(void);
/** Đọc nhiệt độ, đơn vị 0.01 °C (độ phân giải thật 0.25 °C). */
max6675_status_t max6675_read(int32_t *temp_centi);
const char *max6675_status_str(max6675_status_t st);
const max6675_stats_t *max6675_get_stats(void);
/** Chỉ số USART đang dùng (để in log), -1 nếu chưa khởi tạo. */
int max6675_usart_index(void);

#endif // MAX6675_H
