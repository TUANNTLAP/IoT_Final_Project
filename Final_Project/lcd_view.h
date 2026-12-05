/***************************************************************************//**
 * @file lcd_view.h
 * @brief Hiển thị dữ liệu cảm biến + chu kỳ đo lên Memory LCD 128x128.
 *
 * Yêu cầu component: "GLIB Graphics Library", "GLIB driver for Memory LCD",
 *                    "Memory LCD with usart SPI driver", Board Control -> Enable Display.
 ******************************************************************************/
#ifndef LCD_VIEW_H
#define LCD_VIEW_H

#include <stdbool.h>
#include "app_config.h"

bool lcd_view_init(void);
/** Vẽ lại toàn màn hình (~vài ms), gọi sau mỗi lần đo hoặc đổi cấu hình. */
void lcd_view_update(const app_sample_t *s, const app_cfg_t *cfg, bool pc_linked);

#endif // LCD_VIEW_H
