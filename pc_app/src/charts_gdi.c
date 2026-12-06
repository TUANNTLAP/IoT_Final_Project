#include "charts_gdi.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLR_BG          RGB(248, 250, 252)
#define CLR_CARD        RGB(255, 255, 255)
#define CLR_SOFT        RGB(241, 245, 249)
#define CLR_BORDER      RGB(226, 232, 240)
#define CLR_GRID        RGB(241, 245, 249)
#define CLR_TEXT        RGB(15, 23, 42)
#define CLR_MUTED       RGB(100, 116, 139)

#define CLR_TEMP        RGB(234, 88, 12)
#define CLR_HR          RGB(225, 29, 72)
#define CLR_SPO2        RGB(2, 132, 199)

#define CLR_OK_BG       RGB(220, 252, 231)
#define CLR_OK_FG       RGB(22, 101, 52)
#define CLR_WARN_BG     RGB(254, 243, 199)
#define CLR_WARN_FG     RGB(146, 64, 14)
#define CLR_ERR_BG      RGB(254, 226, 226)
#define CLR_ERR_FG      RGB(153, 27, 27)
#define CLR_INFO_BG     RGB(224, 242, 254)
#define CLR_INFO_FG     RGB(7, 89, 133)
#define CLR_MUTED_BG    RGB(241, 245, 249)
#define CLR_MUTED_FG    RGB(71, 85, 105)

static HFONT make_font(int pt_height, int weight)
{
    return CreateFontW(
        -pt_height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

static void utf8_to_wide(const char *s, wchar_t *out, int cap)
{
    if (!out || cap <= 0) return;
    out[0] = L'\0';
    if (!s || !s[0]) return;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static void draw_round_card(HDC hdc, RECT r, COLORREF bg, COLORREF border, COLORREF top_accent, int has_accent)
{
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);

    RoundRect(hdc, r.left, r.top, r.right, r.bottom, 12, 12);

    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);

    if (has_accent) {
        RECT acc = { r.left + 1, r.top + 1, r.right - 1, r.top + 5 };
        HBRUSH abr = CreateSolidBrush(top_accent);
        FillRect(hdc, &acc, abr);
        DeleteObject(abr);
    }
}

static void draw_pill(HDC hdc, int right_x, int top_y, const wchar_t *text,
                      COLORREF bg, COLORREF fg, HFONT font)
{
    HGDIOBJ old_font = SelectObject(hdc, font);
    SIZE sz = {0};
    GetTextExtentPoint32W(hdc, text, (int)wcslen(text), &sz);

    int w = sz.cx + 18;
    int h = sz.cy + 8;
    RECT pr = { right_x - w, top_y, right_x, top_y + h };

    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, bg);
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    RoundRect(hdc, pr.left, pr.top, pr.right, pr.bottom, h, h);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);

    SetTextColor(hdc, fg);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, old_font);
}

static void draw_text_rect(HDC hdc, RECT r, const wchar_t *text, COLORREF fg, HFONT font, UINT fmt)
{
    HGDIOBJ old_font = SelectObject(hdc, font);
    SetTextColor(hdc, fg);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text, -1, &r, fmt);
    SelectObject(hdc, old_font);
}

void gdi_render_kpi(HDC hdc_out, RECT rect, const gdi_view_state_t *st)
{
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 0 || h <= 0) return;

    HDC memdc = CreateCompatibleDC(hdc_out);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_out, w, h);
    HGDIOBJ old_bmp = SelectObject(memdc, bmp);

    RECT local = { 0, 0, w, h };
    HBRUSH bg_br = CreateSolidBrush(CLR_BG);
    FillRect(memdc, &local, bg_br);
    DeleteObject(bg_br);

    HFONT f_label = make_font(14, FW_SEMIBOLD);
    HFONT f_val   = make_font(36, FW_BOLD);
    HFONT f_unit  = make_font(16, FW_SEMIBOLD);
    HFONT f_sub   = make_font(12, FW_NORMAL);
    HFONT f_pill  = make_font(12, FW_SEMIBOLD);

    int gap = 14;
    int pad_x = 16;
    int card_w = (w - 2 * pad_x - 2 * gap) / 3;
    int card_h = h - 4;

    for (int idx = 0; idx < 3; idx++) {
        int x0 = pad_x + idx * (card_w + gap);
        RECT cr = { x0, 2, x0 + card_w, 2 + card_h };
        COLORREF accent = (idx == 0) ? CLR_TEMP : (idx == 1 ? CLR_HR : CLR_SPO2);
        draw_round_card(memdc, cr, CLR_CARD, CLR_BORDER, accent, 1);

        const wchar_t *title = L"";
        const wchar_t *unit = L"";
        const wchar_t *sub = L"";
        wchar_t val_buf[32] = L"--";
        const wchar_t *pill_txt = L"Chờ dữ liệu";
        COLORREF pill_bg = CLR_MUTED_BG;
        COLORREF pill_fg = CLR_MUTED_FG;

        uint8_t sflags = st->has_sample ? st->latest.status : 0;

        if (idx == 0) {
            title = L"Nhiệt độ cặp nhiệt K";
            unit = L"°C";
            sub = L"Cảm biến MAX6675 (SPI)";
            if (st->has_sample && st->latest.has_tc) {
                swprintf(val_buf, 32, L"%.2f", st->latest.tc_temp);
                pill_txt = L"Hợp lệ";
                pill_bg = CLR_OK_BG; pill_fg = CLR_OK_FG;
            } else if (st->has_sample && (sflags & STATUS_TC_OPEN)) {
                wcscpy(val_buf, L"--.--");
                pill_txt = L"Hở mạch đầu dò";
                pill_bg = CLR_WARN_BG; pill_fg = CLR_WARN_FG;
            } else if (st->has_sample && (sflags & STATUS_TC_ERROR)) {
                wcscpy(val_buf, L"--.--");
                pill_txt = L"Lỗi SPI";
                pill_bg = CLR_ERR_BG; pill_fg = CLR_ERR_FG;
            } else {
                wcscpy(val_buf, L"--.--");
            }
        } else if (idx == 1) {
            title = L"Nhịp tim";
            unit = L"bpm";
            sub = L"Cảm biến MAX30102 (I2C)";
            if (st->has_sample && st->latest.has_hr) {
                swprintf(val_buf, 32, L"%d", st->latest.hr_bpm);
                pill_txt = L"Hợp lệ";
                pill_bg = CLR_OK_BG; pill_fg = CLR_OK_FG;
            } else if (st->has_sample && (sflags & STATUS_NO_FINGER)) {
                wcscpy(val_buf, L"--");
                pill_txt = L"Chưa đặt ngón tay";
                pill_bg = CLR_WARN_BG; pill_fg = CLR_WARN_FG;
            } else if (st->has_sample && (sflags & STATUS_PPG_ERROR)) {
                wcscpy(val_buf, L"--");
                pill_txt = L"Lỗi I2C";
                pill_bg = CLR_ERR_BG; pill_fg = CLR_ERR_FG;
            } else if (st->has_sample) {
                wcscpy(val_buf, L"--");
                pill_txt = L"Đang đo...";
            } else {
                wcscpy(val_buf, L"--");
            }
        } else {
            title = L"Nồng độ Oxy SpO2";
            unit = L"%";
            sub = L"Cảm biến MAX30102 (I2C)";
            if (st->has_sample && st->latest.has_spo2) {
                swprintf(val_buf, 32, L"%.1f", st->latest.spo2);
                pill_txt = L"Hợp lệ";
                pill_bg = CLR_OK_BG; pill_fg = CLR_OK_FG;
            } else if (st->has_sample && (sflags & STATUS_NO_FINGER)) {
                wcscpy(val_buf, L"--.-");
                pill_txt = L"Chưa đặt ngón tay";
                pill_bg = CLR_WARN_BG; pill_fg = CLR_WARN_FG;
            } else if (st->has_sample && (sflags & STATUS_PPG_ERROR)) {
                wcscpy(val_buf, L"--.-");
                pill_txt = L"Lỗi I2C";
                pill_bg = CLR_ERR_BG; pill_fg = CLR_ERR_FG;
            } else if (st->has_sample) {
                wcscpy(val_buf, L"--.-");
                pill_txt = L"Đang đo...";
            } else {
                wcscpy(val_buf, L"--.-");
            }
        }

        RECT r_title = { cr.left + 16, cr.top + 14, cr.right - 130, cr.top + 36 };
        draw_text_rect(memdc, r_title, title, CLR_MUTED, f_label, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_pill(memdc, cr.right - 14, cr.top + 12, pill_txt, pill_bg, pill_fg, f_pill);

        HGDIOBJ old_f = SelectObject(memdc, f_val);
        SIZE vsz = {0};
        GetTextExtentPoint32W(memdc, val_buf, (int)wcslen(val_buf), &vsz);
        SelectObject(memdc, old_f);

        RECT r_val = { cr.left + 16, cr.top + 42, cr.left + 16 + vsz.cx + 6, cr.top + 84 };
        draw_text_rect(memdc, r_val, val_buf, accent, f_val, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);

        RECT r_unit = { r_val.right + 4, cr.top + 52, cr.right - 14, cr.top + 80 };
        draw_text_rect(memdc, r_unit, unit, CLR_MUTED, f_unit, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);

        wchar_t sub_full[96];
        if (st->has_sample && idx == 0) {
            wchar_t tstr[16];
            utf8_to_wide(st->last_time_str, tstr, 16);
            swprintf(sub_full, 96, L"%ls · Boot %u · Seq %u (%ls)",
                     sub, st->latest.boot_id, st->latest.seq, tstr);
        } else {
            wcscpy(sub_full, sub);
        }
        RECT r_sub = { cr.left + 16, cr.bottom - 24, cr.right - 14, cr.bottom - 6 };
        draw_text_rect(memdc, r_sub, sub_full, CLR_MUTED, f_sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    BitBlt(hdc_out, rect.left, rect.top, w, h, memdc, 0, 0, SRCCOPY);

    SelectObject(memdc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(memdc);
    DeleteObject(f_label);
    DeleteObject(f_val);
    DeleteObject(f_unit);
    DeleteObject(f_sub);
    DeleteObject(f_pill);
}

static void draw_single_chart(HDC hdc, RECT cr, int sensor_idx,
                              const db_point_t *pts, int count,
                              HFONT f_title, HFONT f_axis)
{
    draw_round_card(hdc, cr, CLR_CARD, CLR_BORDER, 0, 0);

    const wchar_t *title = (sensor_idx == 0) ? L"Nhiệt độ (°C)"
                         : (sensor_idx == 1) ? L"Nhịp tim (bpm)"
                                             : L"SpO2 (%)";
    COLORREF line_col = (sensor_idx == 0) ? CLR_TEMP
                      : (sensor_idx == 1) ? CLR_HR
                                          : CLR_SPO2;

    RECT r_title = { cr.left + 14, cr.top + 8, cr.right - 14, cr.top + 28 };
    draw_text_rect(hdc, r_title, title, CLR_TEXT, f_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT plot = { cr.left + 48, cr.top + 34, cr.right - 16, cr.bottom - 22 };
    if (plot.right - plot.left < 40 || plot.bottom - plot.top < 40) return;

    /* Thu thập giá trị hợp lệ */
    double min_v = 0.0, max_v = 100.0;
    int valid_cnt = 0;
    for (int i = 0; i < count; i++) {
        bool ok = (sensor_idx == 0) ? pts[i].has_tc
                : (sensor_idx == 1) ? pts[i].has_hr
                                    : pts[i].has_spo2;
        if (!ok) continue;
        double v = (sensor_idx == 0) ? pts[i].tc_temp
                 : (sensor_idx == 1) ? (double)pts[i].hr_bpm
                                     : pts[i].spo2;
        if (valid_cnt == 0) {
            min_v = max_v = v;
        } else {
            if (v < min_v) min_v = v;
            if (v > max_v) max_v = v;
        }
        valid_cnt++;
    }

    if (valid_cnt == 0) {
        draw_text_rect(hdc, plot, L"Chưa có dữ liệu", CLR_MUTED, f_axis,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    if (sensor_idx == 2) {
        if (min_v > 90.0) min_v = 90.0;
        if (max_v < 100.0) max_v = 100.0;
    }
    double span = max_v - min_v;
    if (span < 1.0) {
        double pad = (sensor_idx == 1) ? 5.0 : 1.0;
        min_v -= pad;
        max_v += pad;
    } else {
        min_v -= span * 0.12;
        max_v += span * 0.12;
    }
    if (sensor_idx == 2 && max_v > 100.5) max_v = 100.5;
    span = max_v - min_v;
    if (span <= 0.001) span = 1.0;

    /* Vẽ 3 đường lưới ngang và nhãn trục Y */
    HPEN grid_pen = CreatePen(PS_SOLID, 1, CLR_GRID);
    HGDIOBJ old_pen = SelectObject(hdc, grid_pen);
    for (int g = 0; g <= 2; g++) {
        int gy = plot.top + (plot.bottom - plot.top) * g / 2;
        MoveToEx(hdc, plot.left, gy, NULL);
        LineTo(hdc, plot.right, gy);

        double tv = max_v - span * (double)g / 2.0;
        wchar_t lbl[16];
        if (sensor_idx == 1) swprintf(lbl, 16, L"%.0f", tv);
        else swprintf(lbl, 16, L"%.1f", tv);
        RECT rl = { cr.left + 4, gy - 9, plot.left - 6, gy + 9 };
        draw_text_rect(hdc, rl, lbl, CLR_MUTED, f_axis, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(hdc, old_pen);
    DeleteObject(grid_pen);

    /* Vẽ đường biểu đồ */
    HPEN line_pen = CreatePen(PS_SOLID, 2, line_col);
    old_pen = SelectObject(hdc, line_pen);
    int prev_valid = 0;
    int last_x = plot.left, last_y = plot.bottom;
    int pw = plot.right - plot.left;
    int ph = plot.bottom - plot.top;

    for (int i = 0; i < count; i++) {
        bool ok = (sensor_idx == 0) ? pts[i].has_tc
                : (sensor_idx == 1) ? pts[i].has_hr
                                    : pts[i].has_spo2;
        if (!ok) {
            prev_valid = 0;
            continue;
        }
        double v = (sensor_idx == 0) ? pts[i].tc_temp
                 : (sensor_idx == 1) ? (double)pts[i].hr_bpm
                                     : pts[i].spo2;
        int px = (count > 1) ? (plot.left + (int)((double)i * (double)pw / (double)(count - 1)))
                             : (plot.left + pw / 2);
        double norm = (v - min_v) / span;
        if (norm < 0.0) norm = 0.0;
        if (norm > 1.0) norm = 1.0;
        int py = plot.bottom - (int)(norm * (double)ph);

        if (prev_valid) {
            LineTo(hdc, px, py);
        } else {
            MoveToEx(hdc, px, py, NULL);
        }
        prev_valid = 1;
        last_x = px;
        last_y = py;
    }
    SelectObject(hdc, old_pen);
    DeleteObject(line_pen);

    /* Điểm nổi bật mới nhất */
    HBRUSH dot_br = CreateSolidBrush(line_col);
    HPEN dot_pen = CreatePen(PS_SOLID, 1, CLR_CARD);
    HGDIOBJ ob = SelectObject(hdc, dot_br);
    HGDIOBJ op = SelectObject(hdc, dot_pen);
    Ellipse(hdc, last_x - 4, last_y - 4, last_x + 4, last_y + 4);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(dot_br);
    DeleteObject(dot_pen);

    /* Nhãn thời gian đầu/cuối dưới trục X */
    if (count > 0) {
        wchar_t t0[16], t1[16];
        const char *s0 = pts[0].recorded_at;
        const char *s1 = pts[count - 1].recorded_at;
        utf8_to_wide((strlen(s0) >= 19) ? s0 + 11 : s0, t0, 16);
        utf8_to_wide((strlen(s1) >= 19) ? s1 + 11 : s1, t1, 16);
        t0[8] = L'\0'; t1[8] = L'\0';
        RECT rx0 = { plot.left, plot.bottom + 2, plot.left + 70, cr.bottom - 2 };
        RECT rx1 = { plot.right - 70, plot.bottom + 2, plot.right, cr.bottom - 2 };
        draw_text_rect(hdc, rx0, t0, CLR_MUTED, f_axis, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_text_rect(hdc, rx1, t1, CLR_MUTED, f_axis, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
}

static void draw_stat_card(HDC hdc, RECT cr, int sensor_idx, const db_metric_stats_t *m,
                           HFONT f_title, HFONT f_avg, HFONT f_lbl, HFONT f_pill)
{
    draw_round_card(hdc, cr, CLR_CARD, CLR_BORDER, 0, 0);

    const wchar_t *title = (sensor_idx == 0) ? L"Phân tích Nhiệt độ (°C)"
                         : (sensor_idx == 1) ? L"Phân tích Nhịp tim (bpm)"
                                             : L"Phân tích SpO2 (%)";

    const wchar_t *eval_txt = L"Chưa có dữ liệu";
    COLORREF eval_bg = CLR_MUTED_BG, eval_fg = CLR_MUTED_FG;
    if (m->count > 0) {
        if (sensor_idx == 0) {
            if ((m->max_val - m->min_val) <= 2.0) {
                eval_txt = L"Ổn định"; eval_bg = CLR_OK_BG; eval_fg = CLR_OK_FG;
            } else {
                eval_txt = L"Đang biến thiên"; eval_bg = CLR_INFO_BG; eval_fg = CLR_INFO_FG;
            }
        } else if (sensor_idx == 1) {
            if (m->avg_val >= 60.0 && m->avg_val <= 100.0) {
                eval_txt = L"Bình thường"; eval_bg = CLR_OK_BG; eval_fg = CLR_OK_FG;
            } else if (m->avg_val > 100.0) {
                eval_txt = L"Nhịp nhanh"; eval_bg = CLR_WARN_BG; eval_fg = CLR_WARN_FG;
            } else {
                eval_txt = L"Nhịp chậm"; eval_bg = CLR_WARN_BG; eval_fg = CLR_WARN_FG;
            }
        } else {
            if (m->avg_val >= 95.0) {
                eval_txt = L"Bình thường"; eval_bg = CLR_OK_BG; eval_fg = CLR_OK_FG;
            } else if (m->avg_val >= 90.0) {
                eval_txt = L"Hơi thấp"; eval_bg = CLR_WARN_BG; eval_fg = CLR_WARN_FG;
            } else {
                eval_txt = L"Thấp"; eval_bg = CLR_ERR_BG; eval_fg = CLR_ERR_FG;
            }
        }
    }

    RECT r_t = { cr.left + 14, cr.top + 10, cr.right - 120, cr.top + 32 };
    draw_text_rect(hdc, r_t, title, CLR_TEXT, f_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_pill(hdc, cr.right - 12, cr.top + 8, eval_txt, eval_bg, eval_fg, f_pill);

    /* Hộp Trung bình nổi bật */
    RECT avg_box = { cr.left + 14, cr.top + 38, cr.right - 14, cr.top + 74 };
    HBRUSH sbr = CreateSolidBrush(CLR_SOFT);
    HPEN spen = CreatePen(PS_SOLID, 1, CLR_SOFT);
    HGDIOBJ ob = SelectObject(hdc, sbr);
    HGDIOBJ op = SelectObject(hdc, spen);
    RoundRect(hdc, avg_box.left, avg_box.top, avg_box.right, avg_box.bottom, 8, 8);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(sbr);
    DeleteObject(spen);

    RECT r_al = { avg_box.left + 12, avg_box.top, avg_box.left + 120, avg_box.bottom };
    draw_text_rect(hdc, r_al, L"Trung bình", CLR_MUTED, f_lbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    wchar_t avg_str[32], min_str[24], max_str[24], std_str[24], cnt_str[24];
    if (m->count == 0) {
        wcscpy(avg_str, L"--"); wcscpy(min_str, L"--");
        wcscpy(max_str, L"--"); wcscpy(std_str, L"--");
        wcscpy(cnt_str, L"0");
    } else if (sensor_idx == 0) {
        swprintf(avg_str, 32, L"%.2f °C", m->avg_val);
        swprintf(min_str, 24, L"%.2f °C", m->min_val);
        swprintf(max_str, 24, L"%.2f °C", m->max_val);
        swprintf(std_str, 24, L"%.2f", m->stddev_val);
        swprintf(cnt_str, 24, L"%d", m->count);
    } else if (sensor_idx == 1) {
        swprintf(avg_str, 32, L"%.1f bpm", m->avg_val);
        swprintf(min_str, 24, L"%.0f bpm", m->min_val);
        swprintf(max_str, 24, L"%.0f bpm", m->max_val);
        swprintf(std_str, 24, L"%.1f", m->stddev_val);
        swprintf(cnt_str, 24, L"%d", m->count);
    } else {
        swprintf(avg_str, 32, L"%.1f %%", m->avg_val);
        swprintf(min_str, 24, L"%.1f %%", m->min_val);
        swprintf(max_str, 24, L"%.1f %%", m->max_val);
        swprintf(std_str, 24, L"%.1f", m->stddev_val);
        swprintf(cnt_str, 24, L"%d", m->count);
    }

    RECT r_av = { avg_box.left + 110, avg_box.top, avg_box.right - 12, avg_box.bottom };
    draw_text_rect(hdc, r_av, avg_str, CLR_TEXT, f_avg, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    int col_w = (cr.right - cr.left - 36) / 2;
    int y1 = cr.top + 82;
    int y2 = cr.top + 106;
    const wchar_t *k[4] = { L"Thấp nhất", L"Cao nhất", L"Độ lệch chuẩn", L"Mẫu hợp lệ" };
    const wchar_t *v[4] = { min_str, max_str, std_str, cnt_str };

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        int rx = cr.left + 14 + col * (col_w + 10);
        int ry = (row == 0) ? y1 : y2;
        RECT rk = { rx, ry, rx + col_w / 2 + 12, ry + 20 };
        RECT rv = { rx + col_w / 2, ry, rx + col_w, ry + 20 };
        draw_text_rect(hdc, rk, k[i], CLR_MUTED, f_lbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_text_rect(hdc, rv, v[i], CLR_TEXT, f_title, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
}

void gdi_render_charts_and_analytics(HDC hdc_out, RECT rect, const gdi_view_state_t *st)
{
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 0 || h <= 0) return;

    HDC memdc = CreateCompatibleDC(hdc_out);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_out, w, h);
    HGDIOBJ old_bmp = SelectObject(memdc, bmp);

    RECT local = { 0, 0, w, h };
    HBRUSH bg_br = CreateSolidBrush(CLR_BG);
    FillRect(memdc, &local, bg_br);
    DeleteObject(bg_br);

    HFONT f_title = make_font(14, FW_SEMIBOLD);
    HFONT f_axis  = make_font(11, FW_NORMAL);
    HFONT f_avg   = make_font(20, FW_BOLD);
    HFONT f_lbl   = make_font(13, FW_NORMAL);
    HFONT f_pill  = make_font(12, FW_SEMIBOLD);

    int pad_x = 16;
    int gap = 14;
    int col_w = (w - 2 * pad_x - 2 * gap) / 3;
    int footer_h = 24;
    int stat_h = 136;
    int chart_h = h - stat_h - footer_h - 18;
    if (chart_h < 140) chart_h = 140;

    for (int i = 0; i < 3; i++) {
        int x0 = pad_x + i * (col_w + gap);
        RECT c_rect = { x0, 2, x0 + col_w, 2 + chart_h };
        draw_single_chart(memdc, c_rect, i, st->points, st->point_count, f_title, f_axis);

        RECT s_rect = { x0, c_rect.bottom + 10, x0 + col_w, c_rect.bottom + 10 + stat_h };
        const db_metric_stats_t *m = (i == 0) ? &st->analytics.tc
                                   : (i == 1) ? &st->analytics.hr
                                              : &st->analytics.spo2;
        draw_stat_card(memdc, s_rect, i, m, f_title, f_avg, f_lbl, f_pill);
    }

    const wchar_t *sb_status = !st->supabase_configured ? L"Chưa cấu hình (.env)"
                             : st->supabase_online      ? L"Đã đồng bộ Supabase"
                                                        : L"Mất mạng (đang lưu chờ)";
    wchar_t footer[256];
    swprintf(footer, 256,
             L"Cơ sở dữ liệu SQLite (iot_data.db) · Tổng mẫu: %d  |  Mất gói (SEQ_GAP): %d  |  Lỗi log: %d  |  Cloud: %ls (Chờ gửi: %d)",
             st->analytics.total_samples,
             st->analytics.seq_gaps,
             st->analytics.total_errors,
             sb_status,
             st->analytics.pending_sync);

    RECT r_foot = { pad_x, h - footer_h, w - pad_x, h - 2 };
    draw_text_rect(memdc, r_foot, footer, CLR_MUTED, f_lbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    BitBlt(hdc_out, rect.left, rect.top, w, h, memdc, 0, 0, SRCCOPY);

    SelectObject(memdc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(memdc);
    DeleteObject(f_title);
    DeleteObject(f_axis);
    DeleteObject(f_avg);
    DeleteObject(f_lbl);
    DeleteObject(f_pill);
}
