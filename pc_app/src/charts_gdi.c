#include "charts_gdi.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CLR_BG          RGB(248, 250, 252)
#define CLR_CARD        RGB(255, 255, 255)
#define CLR_BORDER      RGB(226, 232, 240)
#define CLR_PLOT_BG     RGB(249, 251, 255)
#define CLR_PLOT_BORDER RGB(196, 208, 224)
#define CLR_GRID_MAJOR  RGB(214, 223, 235)
#define CLR_GRID_VMINOR RGB(238, 243, 249)
#define CLR_GRID_HMINOR RGB(236, 241, 248)
#define CLR_AVG_LINE    RGB(30, 41, 59)
#define CLR_TEXT        RGB(15, 23, 42)
#define CLR_MUTED       RGB(100, 116, 139)

#define CLR_TEMP        RGB(234, 88, 12)
#define CLR_HR          RGB(225, 29, 72)
#define CLR_SPO2        RGB(2, 132, 199)

#define CLR_TEMP_SOFT   RGB(255, 247, 237)
#define CLR_HR_SOFT     RGB(255, 241, 242)
#define CLR_SPO2_SOFT   RGB(240, 249, 255)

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

static SIZE measure_text(HDC hdc, HFONT font, const wchar_t *text)
{
    SIZE sz = {0, 0};
    HGDIOBJ old_font = SelectObject(hdc, font);
    GetTextExtentPoint32W(hdc, text, (int)wcslen(text), &sz);
    SelectObject(hdc, old_font);
    return sz;
}

static int draw_pill(HDC hdc, int right_x, int top_y, const wchar_t *text,
                     COLORREF bg, COLORREF fg, HFONT font, int pad_v)
{
    SIZE sz = measure_text(hdc, font, text);
    int w = sz.cx + 18;
    int h = sz.cy + pad_v;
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

    HGDIOBJ old_font = SelectObject(hdc, font);
    SetTextColor(hdc, fg);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, old_font);
    return w;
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
    if (w <= 0 || h <= 0 || !st) return;

    HDC memdc = CreateCompatibleDC(hdc_out);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_out, w, h);
    HGDIOBJ old_bmp = SelectObject(memdc, bmp);

    RECT local = { 0, 0, w, h };
    HBRUSH bg_br = CreateSolidBrush(CLR_BG);
    FillRect(memdc, &local, bg_br);
    DeleteObject(bg_br);

    HFONT f_label = make_font(14, FW_SEMIBOLD);
    HFONT f_val   = make_font(32, FW_BOLD);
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

        int pill_w = draw_pill(memdc, cr.right - 14, cr.top + 8, pill_txt, pill_bg, pill_fg, f_pill, 6);
        RECT r_title = { cr.left + 16, cr.top + 10, cr.right - 14 - pill_w - 8, cr.top + 30 };
        draw_text_rect(memdc, r_title, title, CLR_MUTED, f_label,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        SIZE vsz = measure_text(memdc, f_val, val_buf);

        RECT r_val = { cr.left + 16, cr.top + 32, cr.left + 16 + vsz.cx + 6, cr.top + 72 };
        draw_text_rect(memdc, r_val, val_buf, accent, f_val, DT_LEFT | DT_BOTTOM | DT_SINGLELINE);

        RECT r_unit = { r_val.right + 4, cr.top + 42, cr.right - 14, cr.top + 68 };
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
        RECT r_sub = { cr.left + 16, cr.bottom - 22, cr.right - 14, cr.bottom - 5 };
        draw_text_rect(memdc, r_sub, sub_full, CLR_MUTED, f_sub,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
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

typedef struct {
    HFONT title;
    HFONT meta;
    HFONT axis;
    HFONT badge;
    HFONT pill;
} chart_fonts_t;

static bool sensor_point_value(const db_point_t *pt, int sensor_idx, double *out_v)
{
    if (sensor_idx == 0) {
        if (!pt->has_tc) return false;
        *out_v = pt->tc_temp;
        return true;
    }
    if (sensor_idx == 1) {
        if (!pt->has_hr) return false;
        *out_v = (double)pt->hr_bpm;
        return true;
    }
    if (!pt->has_spo2) return false;
    *out_v = pt->spo2;
    return true;
}

static void format_local_time(const db_point_t *pt, wchar_t *out, int cap)
{
    if (!out || cap <= 0) return;
    out[0] = L'\0';
    if (pt->epoch_sec > 0) {
        time_t ts = (time_t)pt->epoch_sec;
        struct tm tmv;
        if (localtime_s(&tmv, &ts) == 0) {
            char buf[16];
            if (strftime(buf, sizeof(buf), "%H:%M:%S", &tmv) > 0) {
                utf8_to_wide(buf, out, cap);
                return;
            }
        }
    }
    const char *s = pt->recorded_at;
    utf8_to_wide((strlen(s) >= 19) ? (s + 11) : s, out, cap);
    if (cap > 8) out[8] = L'\0';
}

static void eval_metric_status(int sensor_idx, const db_metric_stats_t *m,
                               const wchar_t **txt, COLORREF *bg, COLORREF *fg)
{
    *txt = L"Chưa có dữ liệu";
    *bg = CLR_MUTED_BG;
    *fg = CLR_MUTED_FG;
    if (!m || m->count <= 0) return;

    if (sensor_idx == 0) {
        if ((m->max_val - m->min_val) <= 2.0) {
            *txt = L"Ổn định"; *bg = CLR_OK_BG; *fg = CLR_OK_FG;
        } else {
            *txt = L"Đang biến thiên"; *bg = CLR_INFO_BG; *fg = CLR_INFO_FG;
        }
    } else if (sensor_idx == 1) {
        if (m->avg_val >= 60.0 && m->avg_val <= 100.0) {
            *txt = L"Bình thường"; *bg = CLR_OK_BG; *fg = CLR_OK_FG;
        } else if (m->avg_val > 100.0) {
            *txt = L"Nhịp nhanh"; *bg = CLR_WARN_BG; *fg = CLR_WARN_FG;
        } else {
            *txt = L"Nhịp chậm"; *bg = CLR_WARN_BG; *fg = CLR_WARN_FG;
        }
    } else {
        if (m->avg_val >= 95.0) {
            *txt = L"Bình thường"; *bg = CLR_OK_BG; *fg = CLR_OK_FG;
        } else if (m->avg_val >= 90.0) {
            *txt = L"Hơi thấp"; *bg = CLR_WARN_BG; *fg = CLR_WARN_FG;
        } else {
            *txt = L"Thấp"; *bg = CLR_ERR_BG; *fg = CLR_ERR_FG;
        }
    }
}

static void format_sensor_avg_label(int sensor_idx, double avg_v,
                                    const wchar_t *prefix, wchar_t *out, int cap)
{
    if (sensor_idx == 0) {
        swprintf(out, (size_t)cap, L"%ls%.2f °C", prefix, avg_v);
    } else if (sensor_idx == 1) {
        swprintf(out, (size_t)cap, L"%ls%.1f bpm", prefix, avg_v);
    } else {
        swprintf(out, (size_t)cap, L"%ls%.1f %%", prefix, avg_v);
    }
}

static void draw_chart_header(HDC hdc, RECT cr, int sensor_idx,
                              const db_metric_stats_t *m,
                              int valid_cnt, double avg_v,
                              COLORREF line_col, const chart_fonts_t *f)
{
    const wchar_t *title = (sensor_idx == 0) ? L"Nhiệt độ cặp nhiệt K (°C)"
                         : (sensor_idx == 1) ? L"Nhịp tim (bpm)"
                                             : L"SpO2 (%)";

    int hdr_top = cr.top + 8;
    int hdr_bot = cr.top + 30;
    int hdr_mid = (hdr_top + hdr_bot) / 2;

    const wchar_t *eval_txt = NULL;
    COLORREF eval_bg = CLR_MUTED_BG, eval_fg = CLR_MUTED_FG;
    eval_metric_status(sensor_idx, m, &eval_txt, &eval_bg, &eval_fg);

    SIZE pill_sz = measure_text(hdc, f->pill, eval_txt);
    int pill_top = hdr_mid - (pill_sz.cy + 6) / 2;
    if (pill_top < hdr_top) pill_top = hdr_top;
    int pill_w = draw_pill(hdc, cr.right - 14, pill_top, eval_txt, eval_bg, eval_fg, f->pill, 6);
    int pill_left = cr.right - 14 - pill_w;

    wchar_t meta_buf[128];
    if (!m || m->count <= 0) {
        wcscpy(meta_buf, L"Min: -- · Max: -- · SD: -- · n=0");
    } else if (sensor_idx == 0) {
        swprintf(meta_buf, 128, L"Min: %.2f · Max: %.2f · SD: %.2f · n=%d",
                 m->min_val, m->max_val, m->stddev_val, m->count);
    } else if (sensor_idx == 1) {
        swprintf(meta_buf, 128, L"Min: %.0f · Max: %.0f · SD: %.1f · n=%d",
                 m->min_val, m->max_val, m->stddev_val, m->count);
    } else {
        swprintf(meta_buf, 128, L"Min: %.1f · Max: %.1f · SD: %.1f · n=%d",
                 m->min_val, m->max_val, m->stddev_val, m->count);
    }

    SIZE meta_sz = measure_text(hdc, f->meta, meta_buf);
    int meta_right = pill_left - 10;
    int meta_left = meta_right - meta_sz.cx;
    int left_limit = meta_left - 12;

    /* Colored indicator dot */
    HBRUSH dot_br = CreateSolidBrush(line_col);
    HPEN dot_pen = CreatePen(PS_SOLID, 1, line_col);
    HGDIOBJ ob = SelectObject(hdc, dot_br);
    HGDIOBJ op = SelectObject(hdc, dot_pen);
    Ellipse(hdc, cr.left + 14, hdr_mid - 4, cr.left + 22, hdr_mid + 4);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(dot_br);
    DeleteObject(dot_pen);

    int x_cur = cr.left + 28;
    SIZE title_sz = measure_text(hdc, f->title, title);
    int title_right = x_cur + title_sz.cx + 2;
    if (left_limit < x_cur + 40) {
        left_limit = pill_left - 10;
        meta_left = pill_left - 10;
    }
    if (meta_right > meta_left + 10) {
        RECT r_meta = { meta_left, hdr_top, meta_right, hdr_bot };
        draw_text_rect(hdc, r_meta, meta_buf, CLR_MUTED, f->meta,
                       DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    if (title_right > left_limit) title_right = left_limit;
    RECT r_title = { x_cur, hdr_top, title_right, hdr_bot };
    draw_text_rect(hdc, r_title, title, CLR_TEXT, f->title,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    x_cur = title_right + 14;

    /* Compact inline legend: solid series line + dashed average */
    const wchar_t *leg1 = L"— Giá trị";
    SIZE l1_sz = measure_text(hdc, f->meta, leg1);
    if (x_cur + l1_sz.cx <= left_limit) {
        RECT r_l1 = { x_cur, hdr_top, x_cur + l1_sz.cx + 2, hdr_bot };
        draw_text_rect(hdc, r_l1, leg1, line_col, f->meta,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        x_cur += l1_sz.cx + 12;
    }

    if (valid_cnt > 0) {
        wchar_t leg2[64];
        format_sensor_avg_label(sensor_idx, avg_v, L"-- TB (Avg): ", leg2, 64);
        SIZE l2_sz = measure_text(hdc, f->meta, leg2);
        if (x_cur + l2_sz.cx <= left_limit) {
            RECT r_l2 = { x_cur, hdr_top, x_cur + l2_sz.cx + 2, hdr_bot };
            draw_text_rect(hdc, r_l2, leg2, CLR_AVG_LINE, f->meta,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }
}

static void draw_plot_grid(HDC hdc, RECT plot, int v_divs)
{
    HBRUSH plot_bg = CreateSolidBrush(CLR_PLOT_BG);
    FillRect(hdc, &plot, plot_bg);
    DeleteObject(plot_bg);

    int pw = plot.right - plot.left;
    int ph = plot.bottom - plot.top;

    /* Minor vertical midpoint lines */
    HPEN vm_pen = CreatePen(PS_SOLID, 1, CLR_GRID_VMINOR);
    HGDIOBJ old_pen = SelectObject(hdc, vm_pen);
    for (int g = 0; g < v_divs; g++) {
        int gx = plot.left + (int)(((double)g + 0.5) * (double)pw / (double)v_divs + 0.5);
        MoveToEx(hdc, gx, plot.top + 1, NULL);
        LineTo(hdc, gx, plot.bottom - 1);
    }
    SelectObject(hdc, old_pen);
    DeleteObject(vm_pen);

    /* Minor horizontal midpoint lines (only when plot is tall enough) */
    if (ph >= 84) {
        HPEN hm_pen = CreatePen(PS_SOLID, 1, CLR_GRID_HMINOR);
        old_pen = SelectObject(hdc, hm_pen);
        for (int g = 0; g < 4; g++) {
            int gy = plot.top + (int)(((double)g + 0.5) * (double)ph / 4.0 + 0.5);
            MoveToEx(hdc, plot.left + 1, gy, NULL);
            LineTo(hdc, plot.right - 1, gy);
        }
        SelectObject(hdc, old_pen);
        DeleteObject(hm_pen);
    }

    /* Major vertical & horizontal gridlines */
    HPEN maj_pen = CreatePen(PS_SOLID, 1, CLR_GRID_MAJOR);
    old_pen = SelectObject(hdc, maj_pen);
    for (int g = 1; g < v_divs; g++) {
        int gx = plot.left + (int)((double)g * (double)pw / (double)v_divs + 0.5);
        MoveToEx(hdc, gx, plot.top + 1, NULL);
        LineTo(hdc, gx, plot.bottom - 1);
    }
    for (int g = 1; g <= 3; g++) {
        int gy = plot.top + ph * g / 4;
        MoveToEx(hdc, plot.left + 1, gy, NULL);
        LineTo(hdc, plot.right - 1, gy);
    }
    SelectObject(hdc, old_pen);
    DeleteObject(maj_pen);

    /* Crisp 1px plot border */
    HPEN bpen = CreatePen(PS_SOLID, 1, CLR_PLOT_BORDER);
    HGDIOBJ ob = SelectObject(hdc, GetStockObject(HOLLOW_BRUSH));
    old_pen = SelectObject(hdc, bpen);
    Rectangle(hdc, plot.left, plot.top, plot.right, plot.bottom);
    SelectObject(hdc, ob);
    SelectObject(hdc, old_pen);
    DeleteObject(bpen);
}

static void draw_y_axis_labels(HDC hdc, RECT cr, RECT plot, int sensor_idx,
                               double min_v, double span, HFONT f_axis)
{
    int ph = plot.bottom - plot.top;
    int step = (ph < 70) ? 2 : 1;

    for (int g = 0; g <= 4; g += step) {
        double tv = min_v + span * (double)(4 - g) / 4.0;
        wchar_t lbl[16];
        if (sensor_idx == 1) swprintf(lbl, 16, L"%.0f", tv);
        else swprintf(lbl, 16, L"%.1f", tv);

        int gy = plot.top + ph * g / 4;
        RECT rl;
        UINT fmt = DT_RIGHT | DT_SINGLELINE;
        if (g == 0) {
            rl.left = cr.left + 4;
            rl.top = plot.top - 2;
            rl.right = plot.left - 6;
            rl.bottom = plot.top + 13;
            fmt |= DT_TOP;
        } else if (g == 4) {
            rl.left = cr.left + 4;
            rl.top = plot.bottom - 13;
            rl.right = plot.left - 6;
            rl.bottom = plot.bottom + 1;
            fmt |= DT_BOTTOM;
        } else {
            rl.left = cr.left + 4;
            rl.top = gy - 7;
            rl.right = plot.left - 6;
            rl.bottom = gy + 7;
            fmt |= DT_VCENTER;
        }
        draw_text_rect(hdc, rl, lbl, CLR_MUTED, f_axis, fmt);
    }
}

static void draw_x_axis_labels(HDC hdc, RECT cr, RECT plot,
                               const db_point_t *pts, int count,
                               int v_divs, HFONT f_axis)
{
    if (count <= 0) return;

    int pw = plot.right - plot.left;
    const int lbl_w = 58;
    int y_top = plot.bottom + 2;
    int y_bot = cr.bottom - 2;

    if (count == 1) {
        wchar_t tbuf[16];
        format_local_time(&pts[0], tbuf, 16);
        int cx = plot.left + pw / 2;
        RECT rx = { cx - lbl_w / 2, y_top, cx + lbl_w / 2, y_bot };
        if (rx.left < plot.left) { rx.left = plot.left; rx.right = plot.left + lbl_w; }
        if (rx.right > plot.right) { rx.right = plot.right; rx.left = plot.right - lbl_w; }
        draw_text_rect(hdc, rx, tbuf, CLR_MUTED, f_axis, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    int last_cx = -10000;
    for (int g = 0; g <= v_divs; g++) {
        int gx = plot.left + (int)((double)g * (double)pw / (double)v_divs + 0.5);
        int left = gx - lbl_w / 2;
        if (left < plot.left) left = plot.left;
        if (left + lbl_w > plot.right) left = plot.right - lbl_w;
        int cx = left + lbl_w / 2;

        if (g > 0 && (cx - last_cx) < 72) continue;
        if (g > 0 && g < v_divs && ((plot.right - lbl_w / 2) - cx) < 72) continue;

        int idx = (int)((double)g * (double)(count - 1) / (double)v_divs + 0.5);
        if (idx < 0) idx = 0;
        if (idx >= count) idx = count - 1;

        wchar_t tbuf[16];
        format_local_time(&pts[idx], tbuf, 16);
        RECT rx = { left, y_top, left + lbl_w, y_bot };
        draw_text_rect(hdc, rx, tbuf, CLR_MUTED, f_axis, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        last_cx = cx;
    }
}

static void draw_isolated_dot(HDC hdc, int x, int y, COLORREF col)
{
    HBRUSH br = CreateSolidBrush(col);
    HPEN pen = CreatePen(PS_SOLID, 1, col);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    Ellipse(hdc, x - 3, y - 3, x + 3, y + 3);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void draw_avg_badge(HDC hdc, RECT plot, int sensor_idx, double avg_v,
                           int avg_y, HFONT f_badge)
{
    wchar_t badge_txt[48];
    format_sensor_avg_label(sensor_idx, avg_v, L"Avg: ", badge_txt, 48);

    SIZE bsz = measure_text(hdc, f_badge, badge_txt);
    int bw = bsz.cx + 12;
    int bh = bsz.cy + 4;
    if (bh < 16) bh = 16;

    int min_top = plot.top + 3;
    int max_top = plot.bottom - ((bh > 16) ? (bh + 3) : 19);
    if (max_top < min_top) max_top = min_top;

    int b_top = avg_y - bh / 2;
    if (b_top < min_top) b_top = min_top;
    if (b_top > max_top) b_top = max_top;

    RECT br_rect = { plot.right - 6 - bw, b_top, plot.right - 6, b_top + bh };
    COLORREF soft_bg = (sensor_idx == 0) ? CLR_TEMP_SOFT
                     : (sensor_idx == 1) ? CLR_HR_SOFT
                                         : CLR_SPO2_SOFT;

    HBRUSH br = CreateSolidBrush(soft_bg);
    HPEN pen = CreatePen(PS_SOLID, 1, CLR_AVG_LINE);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    RoundRect(hdc, br_rect.left, br_rect.top, br_rect.right, br_rect.bottom, bh, bh);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    draw_text_rect(hdc, br_rect, badge_txt, CLR_TEXT, f_badge,
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_horizontal_chart(HDC hdc, RECT cr, int sensor_idx,
                                  const db_point_t *pts, int count,
                                  const db_metric_stats_t *m,
                                  const chart_fonts_t *f)
{
    COLORREF line_col = (sensor_idx == 0) ? CLR_TEMP
                      : (sensor_idx == 1) ? CLR_HR
                                          : CLR_SPO2;
    draw_round_card(hdc, cr, CLR_CARD, CLR_BORDER, line_col, 1);

    /* Scan valid points first so header legend & Y scaling share exact avg_v */
    double min_v = 0.0, max_v = 100.0, sum_v = 0.0;
    int valid_cnt = 0;
    int last_valid_idx = -1;
    for (int i = 0; i < count; i++) {
        double v = 0.0;
        if (!sensor_point_value(&pts[i], sensor_idx, &v)) continue;
        if (valid_cnt == 0) {
            min_v = max_v = v;
        } else {
            if (v < min_v) min_v = v;
            if (v > max_v) max_v = v;
        }
        sum_v += v;
        valid_cnt++;
        last_valid_idx = i;
    }
    double avg_v = (valid_cnt > 0) ? (sum_v / (double)valid_cnt) : 0.0;

    draw_chart_header(hdc, cr, sensor_idx, m, valid_cnt, avg_v, line_col, f);

    RECT plot = { cr.left + 54, cr.top + 34, cr.right - 16, cr.bottom - 22 };
    int pw = plot.right - plot.left;
    int ph = plot.bottom - plot.top;
    if (pw < 40 || ph < 30) return;

    int v_divs = pw / 110;
    if (v_divs < 6) v_divs = 6;
    if (v_divs > 12) v_divs = 12;

    draw_plot_grid(hdc, plot, v_divs);

    if (valid_cnt == 0) {
        draw_text_rect(hdc, plot, L"Chưa có dữ liệu", CLR_MUTED, f->axis,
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
    if (avg_v < min_v) min_v = avg_v;
    if (avg_v > max_v) max_v = avg_v;
    span = max_v - min_v;
    if (span <= 0.001) span = 1.0;

    draw_y_axis_labels(hdc, cr, plot, sensor_idx, min_v, span, f->axis);

    double avg_norm = (avg_v - min_v) / span;
    if (avg_norm < 0.0) avg_norm = 0.0;
    if (avg_norm > 1.0) avg_norm = 1.0;
    int avg_y = (plot.bottom - 2) - (int)(avg_norm * (double)(ph - 4) + 0.5);

    int saved = SaveDC(hdc);
    IntersectClipRect(hdc, plot.left + 1, plot.top + 1, plot.right - 1, plot.bottom - 1);

    /* Horizontal dashed Average line */
    LOGBRUSH lb_avg = { BS_SOLID, CLR_AVG_LINE, 0 };
    DWORD dashes[2] = { 6, 4 };
    HPEN avg_pen = ExtCreatePen(PS_GEOMETRIC | PS_USERSTYLE | PS_ENDCAP_FLAT, 2,
                                &lb_avg, 2, dashes);
    HGDIOBJ old_pen = SelectObject(hdc, avg_pen);
    MoveToEx(hdc, plot.left + 1, avg_y, NULL);
    LineTo(hdc, plot.right - 1, avg_y);
    SelectObject(hdc, old_pen);
    DeleteObject(avg_pen);

    /* Smooth-join series curve */
    LOGBRUSH lb_line = { BS_SOLID, line_col, 0 };
    HPEN line_pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND,
                                 2, &lb_line, 0, NULL);
    old_pen = SelectObject(hdc, line_pen);

    int seg_len = 0;
    int prev_x = plot.left, prev_y = plot.bottom;
    int last_x = plot.left + pw / 2, last_y = plot.bottom - ph / 2;

    for (int i = 0; i < count; i++) {
        double v = 0.0;
        if (!sensor_point_value(&pts[i], sensor_idx, &v)) {
            if (seg_len == 1 && (i - 1) != last_valid_idx) {
                draw_isolated_dot(hdc, prev_x, prev_y, line_col);
            }
            seg_len = 0;
            continue;
        }
        int px = (count > 1)
            ? (plot.left + 1 + (int)((double)i * (double)(pw - 2) / (double)(count - 1) + 0.5))
            : (plot.left + pw / 2);
        double norm = (v - min_v) / span;
        if (norm < 0.0) norm = 0.0;
        if (norm > 1.0) norm = 1.0;
        int py = (plot.bottom - 2) - (int)(norm * (double)(ph - 4) + 0.5);

        if (seg_len > 0) {
            LineTo(hdc, px, py);
        } else {
            MoveToEx(hdc, px, py, NULL);
        }
        seg_len++;
        prev_x = px;
        prev_y = py;
        last_x = px;
        last_y = py;
    }
    SelectObject(hdc, old_pen);
    DeleteObject(line_pen);

    /* Crisp white-rimmed marker at latest valid point */
    HBRUSH dot_br = CreateSolidBrush(line_col);
    HPEN dot_pen = CreatePen(PS_SOLID, 1, CLR_CARD);
    HGDIOBJ ob = SelectObject(hdc, dot_br);
    HGDIOBJ op = SelectObject(hdc, dot_pen);
    Ellipse(hdc, last_x - 4, last_y - 4, last_x + 4, last_y + 4);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(dot_br);
    DeleteObject(dot_pen);

    RestoreDC(hdc, saved);

    /* Average badge/pill drawn after curve so it stays crisp and legible */
    draw_avg_badge(hdc, plot, sensor_idx, avg_v, avg_y, f->badge);

    draw_x_axis_labels(hdc, cr, plot, pts, count, v_divs, f->axis);
}

void gdi_render_charts_and_analytics(HDC hdc_out, RECT rect, const gdi_view_state_t *st)
{
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 0 || h <= 0 || !st) return;

    HDC memdc = CreateCompatibleDC(hdc_out);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_out, w, h);
    HGDIOBJ old_bmp = SelectObject(memdc, bmp);

    RECT local = { 0, 0, w, h };
    HBRUSH bg_br = CreateSolidBrush(CLR_BG);
    FillRect(memdc, &local, bg_br);
    DeleteObject(bg_br);

    chart_fonts_t fonts = {
        .title = make_font(14, FW_BOLD),
        .meta  = make_font(12, FW_NORMAL),
        .axis  = make_font(11, FW_NORMAL),
        .badge = make_font(11, FW_BOLD),
        .pill  = make_font(11, FW_SEMIBOLD)
    };
    HFONT f_lbl = make_font(13, FW_NORMAL);

    int pad_x = 16;
    int card_w = w - 2 * pad_x;
    int gap_y = 10;
    int footer_h = 24;
    int card_h = (h - footer_h - 8 - 2 * gap_y) / 3;
    if (card_h < 105) card_h = 105;

    for (int i = 0; i < 3; i++) {
        int y0 = 2 + i * (card_h + gap_y);
        RECT c_rect = { pad_x, y0, pad_x + card_w, y0 + card_h };
        const db_metric_stats_t *m = (i == 0) ? &st->analytics.tc
                                   : (i == 1) ? &st->analytics.hr
                                              : &st->analytics.spo2;
        draw_horizontal_chart(memdc, c_rect, i, st->points, st->point_count, m, &fonts);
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
    draw_text_rect(memdc, r_foot, footer, CLR_MUTED, f_lbl,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    BitBlt(hdc_out, rect.left, rect.top, w, h, memdc, 0, 0, SRCCOPY);

    SelectObject(memdc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(memdc);
    DeleteObject(fonts.title);
    DeleteObject(fonts.meta);
    DeleteObject(fonts.axis);
    DeleteObject(fonts.badge);
    DeleteObject(fonts.pill);
    DeleteObject(f_lbl);
}
