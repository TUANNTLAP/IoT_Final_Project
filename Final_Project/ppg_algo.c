/***************************************************************************//**
 * @file ppg_algo.c
 ******************************************************************************/
#include "ppg_algo.h"
#include <math.h>
#include <string.h>

#define MIN_PEAK_DIST   8u      // 8 mẫu @25 Hz = 0.32 s -> tối đa ~187 bpm
#define SMOOTH_LEN      4u      // làm trơn 4 điểm (lọc thông thấp đơn giản)
#define HR_MIN          40
#define HR_MAX          200
#define PERFUSION_MIN   0.0005f // AC/DC IR tối thiểu: tiếp xúc quá yếu => bỏ

static uint32_t s_red[PPG_BUF_LEN];
static uint32_t s_ir[PPG_BUF_LEN];
static uint16_t s_head = 0;
static uint16_t s_count = 0;
static uint16_t s_new = 0;

/* Bộ đệm làm việc (static để không tốn stack) */
static float w_ir[PPG_BUF_LEN];
static float w_red[PPG_BUF_LEN];
static float w_s[PPG_BUF_LEN];
static float w_red2[PPG_BUF_LEN];

void ppg_reset(void)
{
  s_head = 0;
  s_count = 0;
  s_new = 0;
}

void ppg_push(uint32_t red, uint32_t ir)
{
  s_red[s_head] = red;
  s_ir[s_head]  = ir;
  s_head = (uint16_t)((s_head + 1u) % PPG_BUF_LEN);
  if (s_count < PPG_BUF_LEN) {
    s_count++;
  }
  s_new++;
}

/* Lọc thông dải đơn giản, cùng một bộ lọc cho kênh đỏ và IR (để tỉ số R không
 * bị méo):
 *   1) làm trơn 4 điểm           -> giảm nhiễu tần số cao
 *   2) trừ trung bình trượt 1 s  -> khử trôi nền (DC, hô hấp, cử động chậm)
 * Kết quả hợp lệ trong đoạn [BP_START, BP_END). Trả về DC (trung bình gốc).   */
#define BL_LEN    PPG_FS_HZ                    // cửa sổ đường nền 1 s
#define BP_START  (BL_LEN / 2u)
#define BP_END    (PPG_BUF_LEN - SMOOTH_LEN - (BL_LEN / 2u))

static float bandpass(const float *x, float *y)
{
  static float sm[PPG_BUF_LEN];
  float dc = 0;
  uint16_t i, k;

  for (i = 0; i < PPG_BUF_LEN; i++) {
    dc += x[i];
  }
  dc /= (float)PPG_BUF_LEN;

  for (i = 0; i + SMOOTH_LEN <= PPG_BUF_LEN; i++) {
    float acc = 0;
    for (k = 0; k < SMOOTH_LEN; k++) {
      acc += x[i + k];
    }
    sm[i] = acc / (float)SMOOTH_LEN;
  }
  for (i = BP_START; i < BP_END; i++) {
    float base = 0;
    for (k = 0; k < BL_LEN; k++) {
      base += sm[i - BP_START + k];
    }
    y[i] = sm[i] - (base / (float)BL_LEN);
  }
  return dc;
}

static float rms(const float *x)
{
  float s = 0;
  uint16_t i;
  for (i = BP_START; i < BP_END; i++) {
    s += x[i] * x[i];
  }
  return sqrtf(s / (float)(BP_END - BP_START));
}

static void sort_u16(uint16_t *a, uint8_t n)
{
  uint8_t i, j;
  for (i = 1; i < n; i++) {
    uint16_t k = a[i];
    j = i;
    while ((j > 0u) && (a[j - 1u] > k)) {
      a[j] = a[j - 1u];
      j--;
    }
    a[j] = k;
  }
}

bool ppg_compute(ppg_result_t *out)
{
  const uint16_t n = PPG_BUF_LEN;
  uint16_t i, j, start;
  float dc_ir, dc_red, ac_ir, ac_red, smin, smax, th, r;
  uint16_t peaks[PPG_BUF_LEN / MIN_PEAK_DIST + 2u];
  uint16_t intervals[PPG_BUF_LEN / MIN_PEAK_DIST + 2u];
  uint8_t np = 0, ni = 0;

  if ((s_count < PPG_BUF_LEN) || (s_new < PPG_CALC_EVERY)) {
    return false;
  }
  s_new = 0;
  memset(out, 0, sizeof(*out));

  // Sao chép bộ đệm vòng ra mảng tuyến tính (cũ -> mới)
  start = s_head;
  for (i = 0; i < n; i++) {
    j = (uint16_t)((start + i) % PPG_BUF_LEN);
    w_ir[i]  = (float)s_ir[j];
    w_red[i] = (float)s_red[j];
  }

  dc_ir  = bandpass(w_ir, w_s);      // w_s  : IR đã lọc
  dc_red = bandpass(w_red, w_red2);  // w_red2: đỏ đã lọc
  out->ir_dc = (uint32_t)dc_ir;
  out->finger = (dc_ir >= (float)PPG_FINGER_DC_MIN);
  if (!out->finger || (dc_red <= 0.0f)) {
    return true;
  }

  ac_ir  = rms(w_s);
  ac_red = rms(w_red2);
  if ((ac_ir / dc_ir) < PERFUSION_MIN) {
    return true;   // tín hiệu quá yếu: ngón tay đặt lỏng hoặc chưa ổn định
  }

  // --- Nhịp tim: đảo dấu IR (lúc tâm thu máu hấp thụ nhiều -> tín hiệu giảm)
  for (i = BP_START; i < BP_END; i++) {
    w_s[i] = -w_s[i];
  }
  smin = w_s[BP_START];
  smax = w_s[BP_START];
  for (i = BP_START; i < BP_END; i++) {
    if (w_s[i] < smin) smin = w_s[i];
    if (w_s[i] > smax) smax = w_s[i];
  }
  th = smin + (0.6f * (smax - smin));

  for (i = BP_START + 1u; i + 1u < BP_END; i++) {
    if ((w_s[i] > th) && (w_s[i] >= w_s[i - 1u]) && (w_s[i] > w_s[i + 1u])) {
      if ((np > 0u) && ((uint16_t)(i - peaks[np - 1u]) < MIN_PEAK_DIST)) {
        if (w_s[i] > w_s[peaks[np - 1u]]) {
          peaks[np - 1u] = i;   // giữ đỉnh cao hơn
        }
      } else if (np < (uint8_t)(sizeof(peaks) / sizeof(peaks[0]))) {
        peaks[np++] = i;
      }
    }
  }
  out->peaks = np;

  for (i = 1; i < np; i++) {
    intervals[ni++] = (uint16_t)(peaks[i] - peaks[i - 1u]);
  }
  if (ni >= 2u) {
    uint16_t med, used = 0;
    uint32_t sum = 0;
    sort_u16(intervals, ni);
    med = intervals[ni / 2u];
    // Trung bình các khoảng nằm trong ±25 % trung vị (loại đỉnh sai/bỏ sót)
    for (i = 0; i < ni; i++) {
      if ((intervals[i] * 4u >= med * 3u) && (intervals[i] * 4u <= med * 5u)) {
        sum += intervals[i];
        used++;
      }
    }
    if ((med > 0u) && (used > 0u)) {
      int32_t hr = (int32_t)(((60.0f * (float)PPG_FS_HZ * (float)used) / (float)sum) + 0.5f);
      if ((hr >= HR_MIN) && (hr <= HR_MAX)) {
        out->hr_bpm = hr;
        out->hr_valid = true;
      }
    }
  }

  // --- SpO2 từ tỉ số R
  r = (ac_red / dc_red) / (ac_ir / dc_ir);
  if ((r > 0.2f) && (r < 1.4f)) {
    float spo2 = (-45.060f * r * r) + (30.354f * r) + 94.845f;
    if (spo2 > 100.0f) {
      spo2 = 100.0f;
    }
    if (spo2 >= 70.0f) {
      out->spo2_d = (int32_t)((spo2 * 10.0f) + 0.5f);
      out->spo2_valid = true;
    }
  }
  return true;
}
