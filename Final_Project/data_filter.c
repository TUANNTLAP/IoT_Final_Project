/***************************************************************************//**
 * @file data_filter.c
 ******************************************************************************/
#include "data_filter.h"
#include "app_config.h"
#include <string.h>

void data_filter_reset(data_filter_t *f)
{
  memset(f, 0, sizeof(*f));
}

int32_t data_filter_apply(data_filter_t *f, int32_t sample,
                          uint8_t mode, uint8_t window)
{
  int32_t tmp[FILTER_MAX_WINDOW];
  uint8_t n, i, j;
  uint8_t start;

  if (window < 1u) {
    window = 1u;
  }
  if (window > FILTER_MAX_WINDOW) {
    window = FILTER_MAX_WINDOW;
  }

  f->buf[f->head] = sample;
  f->head = (uint8_t)((f->head + 1u) % FILTER_MAX_WINDOW);
  if (f->count < FILTER_MAX_WINDOW) {
    f->count++;
  }

  if ((mode == FILTER_NONE) || (window == 1u)) {
    return sample;
  }

  // Lấy 'n' mẫu mới nhất
  n = (f->count < window) ? f->count : window;
  start = (uint8_t)((f->head + FILTER_MAX_WINDOW - n) % FILTER_MAX_WINDOW);
  for (i = 0u; i < n; i++) {
    tmp[i] = f->buf[(start + i) % FILTER_MAX_WINDOW];
  }

  if (mode == FILTER_MEDIAN) {
    // Sắp xếp chèn (n <= 10)
    for (i = 1u; i < n; i++) {
      int32_t key = tmp[i];
      j = i;
      while ((j > 0u) && (tmp[j - 1u] > key)) {
        tmp[j] = tmp[j - 1u];
        j--;
      }
      tmp[j] = key;
    }
    if ((n % 2u) == 0u) {
      return (tmp[(n / 2u) - 1u] + tmp[n / 2u]) / 2;
    }
    return tmp[n / 2u];
  }

  // FILTER_MOVING_AVG (làm tròn đến gần nhất)
  {
    int64_t sum = 0;
    for (i = 0u; i < n; i++) {
      sum += tmp[i];
    }
    if (sum >= 0) {
      return (int32_t)((sum + (n / 2)) / n);
    }
    return (int32_t)((sum - (n / 2)) / n);
  }
}
