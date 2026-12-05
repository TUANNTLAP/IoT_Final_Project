/***************************************************************************//**
 * @file data_filter.h
 * @brief Bộ lọc số cho từng kênh đo: không lọc / trung bình trượt / trung vị.
 ******************************************************************************/
#ifndef DATA_FILTER_H
#define DATA_FILTER_H

#include <stdint.h>

#define FILTER_MAX_WINDOW  10u

typedef struct {
  int32_t buf[FILTER_MAX_WINDOW];
  uint8_t count;   // số mẫu hợp lệ trong buffer
  uint8_t head;    // vị trí ghi tiếp theo
} data_filter_t;

void    data_filter_reset(data_filter_t *f);
/** Đưa mẫu mới vào và trả về giá trị sau lọc. */
int32_t data_filter_apply(data_filter_t *f, int32_t sample,
                          uint8_t mode, uint8_t window);

#endif // DATA_FILTER_H
