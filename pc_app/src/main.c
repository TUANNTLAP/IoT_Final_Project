#include "charts_gdi.h"
#include "database.h"
#include "protocol.h"
#include "serial_win.h"
#include "supabase_win.h"

#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

#define MAX_CHART_POINTS   300
#define MAX_CMD_QUEUE      16

#define WM_APP_DATA        (WM_APP + 1)
#define WM_APP_CFG         (WM_APP + 2)
#define WM_APP_STATUS      (WM_APP + 3)
#define WM_APP_CMD_STATUS  (WM_APP + 4)
#define WM_APP_SYNC        (WM_APP + 5)

enum {
    IDC_COMBO_PORT = 101,
    IDC_BTN_REFRESH,
    IDC_BTN_CONNECT,
    IDC_BTN_EXPORT,
    IDC_EDIT_PERIOD,
    IDC_EDIT_ADV,
    IDC_COMBO_FILTER,
    IDC_EDIT_WINDOW,
    IDC_COMBO_MASK,
    IDC_BTN_APPLY,
    IDC_BTN_DEFAULT,
    IDC_BTN_R5,
    IDC_BTN_R15,
    IDC_BTN_R60,
    IDC_BTN_RALL,
    IDC_LBL_CONN_STATUS,
    IDC_LBL_CMD_STATUS,
    IDC_LBL_COM,
    IDC_LBL_PERIOD,
    IDC_LBL_ADV,
    IDC_LBL_FILTER,
    IDC_LBL_WINDOW,
    IDC_LBL_MASK,
    IDC_LBL_CHART_TITLE
};

typedef struct {
    char name[16];
    char body[64];
    char param_val[32];
} queued_cmd_t;

static HWND g_hwnd = NULL;
static HFONT g_ui_font = NULL;
static HFONT g_ui_bold = NULL;
static HBRUSH g_bg_brush = NULL;

/* Controls */
static HWND g_combo_port, g_btn_refresh, g_btn_connect, g_btn_export, g_lbl_conn;
static HWND g_edit_period, g_edit_adv, g_combo_filter, g_edit_window, g_combo_mask;
static HWND g_btn_apply, g_btn_default, g_lbl_cmd;
static HWND g_btn_r5, g_btn_r15, g_btn_r60, g_btn_rall;

/* Paths & State */
static char g_exe_dir[MAX_PATH];
static db_store_t g_db;
static supabase_cfg_t g_supa;

static CRITICAL_SECTION g_state_cs;
static volatile LONG g_running = 1;
static HANDLE g_serial_thread = NULL;
static HANDLE g_sync_thread = NULL;
static HANDLE g_sync_event = NULL;

/* Serial control state (guarded by g_state_cs) */
static bool g_want_connect = false;
static bool g_uart_connected = false;
static bool g_reconnecting = false;
static char g_target_port[16] = "";
static char g_uart_msg[128] = "Chưa kết nối";

/* Latest data & config (guarded by g_state_cs) */
static bool g_has_sample = false;
static proto_data_t g_latest_sample;
static char g_last_time_str[16] = "--:--:--";
static proto_cfg_t g_device_cfg = { 1000, 1000, 1, 4, 3 };
static bool g_supa_online = false;

/* Command queue (guarded by g_state_cs) */
static queued_cmd_t g_cmd_q[MAX_CMD_QUEUE];
static int g_cmd_head = 0, g_cmd_tail = 0, g_cmd_count = 0;

/* UI view cache */
static int g_minutes_back = 15;
static db_point_t g_chart_pts[MAX_CHART_POINTS];
static int g_chart_cnt = 0;
static db_analytics_t g_analytics;

static void get_utc_iso_and_local_hms(char *iso_out, size_t iso_cap,
                                      char *hms_out, size_t hms_cap,
                                      int64_t *epoch_out)
{
    time_t now = time(NULL);
    if (epoch_out) *epoch_out = (int64_t)now;

    struct tm utc_tm;
    gmtime_s(&utc_tm, &now);
    strftime(iso_out, iso_cap, "%Y-%m-%dT%H:%M:%SZ", &utc_tm);

    if (hms_out && hms_cap > 0) {
        struct tm loc_tm;
        localtime_s(&loc_tm, &now);
        strftime(hms_out, hms_cap, "%H:%M:%S", &loc_tm);
    }
}

static void set_wide_text(HWND hw, const char *utf8)
{
    if (!hw) return;
    wchar_t wbuf[512];
    wbuf[0] = L'\0';
    if (utf8) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wbuf, 512);
    SetWindowTextW(hw, wbuf);
}

static void enqueue_cmd(const char *name, const char *body, const char *val)
{
    EnterCriticalSection(&g_state_cs);
    if (g_cmd_count < MAX_CMD_QUEUE) {
        queued_cmd_t *c = &g_cmd_q[g_cmd_tail];
        snprintf(c->name, sizeof(c->name), "%s", name);
        snprintf(c->body, sizeof(c->body), "%s", body);
        snprintf(c->param_val, sizeof(c->param_val), "%s", val);
        g_cmd_tail = (g_cmd_tail + 1) % MAX_CMD_QUEUE;
        g_cmd_count++;
    }
    LeaveCriticalSection(&g_state_cs);
}

static bool dequeue_cmd(queued_cmd_t *out)
{
    bool has = false;
    EnterCriticalSection(&g_state_cs);
    if (g_cmd_count > 0) {
        *out = g_cmd_q[g_cmd_head];
        g_cmd_head = (g_cmd_head + 1) % MAX_CMD_QUEUE;
        g_cmd_count--;
        has = true;
    }
    LeaveCriticalSection(&g_state_cs);
    return has;
}

static void clear_cmd_queue(void)
{
    EnterCriticalSection(&g_state_cs);
    g_cmd_head = g_cmd_tail = g_cmd_count = 0;
    LeaveCriticalSection(&g_state_cs);
}

static void post_msg_str(UINT msg, const char *utf8)
{
    if (!g_hwnd || !InterlockedCompareExchange(&g_running, 1, 1)) return;
    char *copy = _strdup(utf8 ? utf8 : "");
    if (!PostMessageW(g_hwnd, msg, 0, (LPARAM)copy)) {
        free(copy);
    }
}

typedef struct {
    bool      active;
    queued_cmd_t cmd;
    int       attempt;
    ULONGLONG sent_tick;
    bool      got_ack;
    bool      got_nak;
    char      nak_reason[24];
} pending_cmd_t;

static void handle_parsed_msg(const proto_msg_t *msg,
                              serial_port_t *sp,
                              pending_cmd_t *pend,
                              uint32_t *last_boot_id,
                              uint32_t *last_seq,
                              bool *has_last_seq,
                              ULONGLONG *last_data_tick,
                              bool *timeout_logged)
{
    char iso[32], hms[16];
    int64_t epoch = 0;
    get_utc_iso_and_local_hms(iso, sizeof(iso), hms, sizeof(hms), &epoch);

    switch (msg->type) {
    case MSG_BOOT:
        *last_boot_id = msg->u.boot.boot_id;
        *has_last_seq = false;
        *timeout_logged = false;
        break;

    case MSG_CFG:
        EnterCriticalSection(&g_state_cs);
        g_device_cfg = msg->u.cfg;
        LeaveCriticalSection(&g_state_cs);
        if (g_hwnd) PostMessageW(g_hwnd, WM_APP_CFG, 0, 0);
        break;

    case MSG_DATA: {
        *last_data_tick = GetTickCount64();
        *timeout_logged = false;

        if (!proto_validate_sample(&msg->u.data)) {
            char det[64];
            snprintf(det, sizeof(det), "boot=%lu seq=%lu",
                     (unsigned long)msg->u.data.boot_id,
                     (unsigned long)msg->u.data.seq);
            db_log_error(&g_db, iso, "OUTOFRANGE", det);
            break;
        }

        if (*has_last_seq && *last_boot_id == msg->u.data.boot_id &&
            msg->u.data.seq > *last_seq + 1) {
            char det[64];
            snprintf(det, sizeof(det), "boot=%lu expected=%lu got=%lu",
                     (unsigned long)msg->u.data.boot_id,
                     (unsigned long)(*last_seq + 1),
                     (unsigned long)msg->u.data.seq);
            db_log_error(&g_db, iso, "SEQ_GAP", det);
        }
        *last_boot_id = msg->u.data.boot_id;
        *last_seq = msg->u.data.seq;
        *has_last_seq = true;

        db_insert_result_t ins = db_insert_measurement(&g_db, &msg->u.data, iso, epoch);
        if (ins == DB_INSERT_DUPLICATE) {
            char det[64];
            snprintf(det, sizeof(det), "boot=%lu seq=%lu",
                     (unsigned long)msg->u.data.boot_id,
                     (unsigned long)msg->u.data.seq);
            db_log_error(&g_db, iso, "DUPLICATE", det);
        }

        EnterCriticalSection(&g_state_cs);
        g_has_sample = true;
        g_latest_sample = msg->u.data;
        snprintf(g_last_time_str, sizeof(g_last_time_str), "%s", hms);
        LeaveCriticalSection(&g_state_cs);

        if (g_sync_event) SetEvent(g_sync_event);
        if (g_hwnd) PostMessageW(g_hwnd, WM_APP_DATA, 0, 0);
        (void)sp;
        break;
    }

    case MSG_ACK:
        if (pend->active && strcmp(pend->cmd.name, msg->u.ack.name) == 0) {
            pend->got_ack = true;
        }
        break;

    case MSG_NAK:
        if (pend->active && strcmp(pend->cmd.name, msg->u.nak.name) == 0) {
            pend->got_nak = true;
            snprintf(pend->nak_reason, sizeof(pend->nak_reason), "%s", msg->u.nak.reason);
        }
        break;

    case MSG_PONG:
        *last_data_tick = GetTickCount64();
        break;

    default:
        break;
    }
}

static DWORD WINAPI serial_worker_proc(LPVOID param)
{
    (void)param;
    serial_port_t sp;
    memset(&sp, 0, sizeof(sp));
    sp.handle = INVALID_HANDLE_VALUE;

    pending_cmd_t pend = {0};
    uint32_t last_boot_id = 0, last_seq = 0;
    bool has_last_seq = false;
    ULONGLONG last_data_tick = 0;
    ULONGLONG last_reconnect_try = 0;
    bool timeout_logged = false;

    while (InterlockedCompareExchange(&g_running, 1, 1)) {
        bool want = false;
        char port[16] = "";
        EnterCriticalSection(&g_state_cs);
        want = g_want_connect;
        snprintf(port, sizeof(port), "%s", g_target_port);
        LeaveCriticalSection(&g_state_cs);

        if (!want) {
            if (sp.is_open) {
                serial_close(&sp);
                clear_cmd_queue();
                pend.active = false;
                EnterCriticalSection(&g_state_cs);
                g_uart_connected = false;
                g_reconnecting = false;
                snprintf(g_uart_msg, sizeof(g_uart_msg), "Đã ngắt kết nối");
                LeaveCriticalSection(&g_state_cs);
                if (g_hwnd) PostMessageW(g_hwnd, WM_APP_STATUS, 0, 0);
            }
            Sleep(60);
            continue;
        }

        if (!sp.is_open) {
            ULONGLONG now = GetTickCount64();
            if (last_reconnect_try != 0 && (now - last_reconnect_try) < 2000) {
                Sleep(80);
                continue;
            }
            last_reconnect_try = now;

            if (serial_open(&sp, port, 115200)) {
                last_data_tick = GetTickCount64();
                timeout_logged = false;
                has_last_seq = false;
                EnterCriticalSection(&g_state_cs);
                g_uart_connected = true;
                g_reconnecting = false;
                snprintf(g_uart_msg, sizeof(g_uart_msg), "Đã kết nối %s", port);
                LeaveCriticalSection(&g_state_cs);
                if (g_hwnd) PostMessageW(g_hwnd, WM_APP_STATUS, 0, 0);

                char frame[64];
                int fn = proto_build_frame(frame, sizeof(frame), "GET,CFG");
                if (fn > 0) serial_write_all(&sp, frame, (size_t)fn);
            } else {
                EnterCriticalSection(&g_state_cs);
                g_uart_connected = false;
                g_reconnecting = true;
                snprintf(g_uart_msg, sizeof(g_uart_msg), "Chờ kết nối lại %s...", port);
                LeaveCriticalSection(&g_state_cs);
                if (g_hwnd) PostMessageW(g_hwnd, WM_APP_STATUS, 0, 0);
            }
            continue;
        }

        /* Đọc dữ liệu UART */
        char line[512];
        int r = serial_read_line(&sp, line, sizeof(line));
        if (r < 0) {
            char iso[32];
            get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
            db_log_error(&g_db, iso, "DISCONNECT", port);

            serial_close(&sp);
            pend.active = false;
            last_reconnect_try = GetTickCount64();
            EnterCriticalSection(&g_state_cs);
            g_uart_connected = false;
            g_reconnecting = true;
            snprintf(g_uart_msg, sizeof(g_uart_msg), "Mất kết nối %s — tự thử lại...", port);
            LeaveCriticalSection(&g_state_cs);
            if (g_hwnd) PostMessageW(g_hwnd, WM_APP_STATUS, 0, 0);
            continue;
        }

        if (r > 0) {
            proto_msg_t msg;
            proto_parse_result_t pr = proto_parse_line(line, &msg);
            if (pr == PROTO_OK) {
                handle_parsed_msg(&msg, &sp, &pend, &last_boot_id, &last_seq,
                                  &has_last_seq, &last_data_tick, &timeout_logged);
            } else if (pr == PROTO_ERR_BADCS) {
                char iso[32];
                get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
                db_log_error(&g_db, iso, "BADCS", line);
            } else if (pr == PROTO_ERR_BADFMT) {
                char iso[32];
                get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
                db_log_error(&g_db, iso, "BADFMT", line);
            }
        }

        /* Xử lý hàng đợi lệnh cấu hình với ACK 1s + retry 3 lần */
        if (!pend.active) {
            queued_cmd_t next_cmd;
            if (dequeue_cmd(&next_cmd)) {
                pend.active = true;
                pend.cmd = next_cmd;
                pend.attempt = 1;
                pend.got_ack = false;
                pend.got_nak = false;
                pend.nak_reason[0] = '\0';

                char frame[128];
                int fn = proto_build_frame(frame, sizeof(frame), pend.cmd.body);
                if (fn > 0) serial_write_all(&sp, frame, (size_t)fn);
                pend.sent_tick = GetTickCount64();
            }
        } else {
            char iso[32];
            if (pend.got_ack) {
                get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
                db_log_config(&g_db, iso, pend.cmd.name, pend.cmd.param_val, "ACK");
                char fb[96];
                snprintf(fb, sizeof(fb), "OK: %s = %s", pend.cmd.name, pend.cmd.param_val);
                post_msg_str(WM_APP_CMD_STATUS, fb);
                pend.active = false;
            } else if (pend.got_nak) {
                get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
                char res[48];
                snprintf(res, sizeof(res), "NAK:%s", pend.nak_reason);
                db_log_config(&g_db, iso, pend.cmd.name, pend.cmd.param_val, res);
                char fb[96];
                snprintf(fb, sizeof(fb), "Lỗi từ chối %s (%s)", pend.cmd.name, pend.nak_reason);
                post_msg_str(WM_APP_CMD_STATUS, fb);
                pend.active = false;
            } else if ((GetTickCount64() - pend.sent_tick) >= 1000) {
                if (pend.attempt < 3) {
                    pend.attempt++;
                    char frame[128];
                    int fn = proto_build_frame(frame, sizeof(frame), pend.cmd.body);
                    if (fn > 0) serial_write_all(&sp, frame, (size_t)fn);
                    pend.sent_tick = GetTickCount64();
                } else {
                    get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
                    db_log_config(&g_db, iso, pend.cmd.name, pend.cmd.param_val, "NOACK");
                    db_log_error(&g_db, iso, "NOACK", pend.cmd.body);
                    char fb[96];
                    snprintf(fb, sizeof(fb), "Mạch không phản hồi %s (NOACK)", pend.cmd.name);
                    post_msg_str(WM_APP_CMD_STATUS, fb);
                    pend.active = false;
                }
            }
        }

        /* Cảnh báo mất dữ liệu quá 3 chu kỳ */
        uint32_t period_ms = 1000;
        EnterCriticalSection(&g_state_cs);
        period_ms = g_device_cfg.period_ms;
        LeaveCriticalSection(&g_state_cs);
        ULONGLONG timeout_ms = (ULONGLONG)period_ms * 3ULL;
        if (timeout_ms < 4000ULL) timeout_ms = 4000ULL;

        if (!timeout_logged && (GetTickCount64() - last_data_tick) > timeout_ms) {
            timeout_logged = true;
            char iso[32];
            get_utc_iso_and_local_hms(iso, sizeof(iso), NULL, 0, NULL);
            db_log_error(&g_db, iso, "TIMEOUT", "Qua 3 chu ky khong co $DATA");
            char frame[64];
            int fn = proto_build_frame(frame, sizeof(frame), "PING");
            if (fn > 0) serial_write_all(&sp, frame, (size_t)fn);
        }
    }

    if (sp.is_open) serial_close(&sp);
    return 0;
}

static DWORD WINAPI sync_worker_proc(LPVOID param)
{
    (void)param;
    char err[192];

    if (g_supa.configured) {
        bool ok = supabase_probe(&g_supa, err, sizeof(err));
        EnterCriticalSection(&g_state_cs);
        g_supa_online = ok;
        LeaveCriticalSection(&g_state_cs);
        if (g_hwnd) PostMessageW(g_hwnd, WM_APP_SYNC, 0, 0);
    }

    db_point_t batch[25];
    int64_t ids[25];

    while (InterlockedCompareExchange(&g_running, 1, 1)) {
        WaitForSingleObject(g_sync_event, 3000);
        if (!InterlockedCompareExchange(&g_running, 1, 1)) break;
        if (!g_supa.configured) continue;

        int n = db_fetch_unsynced(&g_db, batch, 25);
        if (n <= 0) continue;

        if (supabase_upload_batch(&g_supa, batch, n, err, sizeof(err))) {
            for (int i = 0; i < n; i++) ids[i] = batch[i].id;
            db_mark_synced(&g_db, ids, n);
            EnterCriticalSection(&g_state_cs);
            g_supa_online = true;
            LeaveCriticalSection(&g_state_cs);
        } else {
            EnterCriticalSection(&g_state_cs);
            g_supa_online = false;
            LeaveCriticalSection(&g_state_cs);
        }
        if (g_hwnd) PostMessageW(g_hwnd, WM_APP_SYNC, 0, 0);
    }
    return 0;
}

static void refresh_com_ports(void)
{
    char prev[16] = "";
    int sel = (int)SendMessageW(g_combo_port, CB_GETCURSEL, 0, 0);
    if (sel >= 0) {
        wchar_t wprev[16] = L"";
        SendMessageW(g_combo_port, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)wprev);
        WideCharToMultiByte(CP_UTF8, 0, wprev, -1, prev, sizeof(prev), NULL, NULL);
    }

    SendMessageW(g_combo_port, CB_RESETCONTENT, 0, 0);
    char ports[32][16];
    int n = serial_list_ports(ports, 32);
    int new_sel = 0;
    for (int i = 0; i < n; i++) {
        wchar_t wp[16];
        MultiByteToWideChar(CP_UTF8, 0, ports[i], -1, wp, 16);
        SendMessageW(g_combo_port, CB_ADDSTRING, 0, (LPARAM)wp);
        if (prev[0] && strcmp(prev, ports[i]) == 0) new_sel = i;
    }
    if (n > 0) SendMessageW(g_combo_port, CB_SETCURSEL, (WPARAM)new_sel, 0);
}

static void refresh_db_view_cache(void)
{
    g_chart_cnt = db_query_history(&g_db, g_minutes_back, g_chart_pts, MAX_CHART_POINTS);
    db_query_analytics(&g_db, g_minutes_back, &g_analytics);
}

static void update_status_bar_text(void)
{
    char umsg[128];
    bool connected = false, supa_on = false;
    EnterCriticalSection(&g_state_cs);
    snprintf(umsg, sizeof(umsg), "%s", g_uart_msg);
    connected = g_uart_connected || g_reconnecting;
    supa_on = g_supa_online;
    LeaveCriticalSection(&g_state_cs);

    int pending = db_count_unsynced(&g_db);
    char supa_txt[64];
    if (!g_supa.configured) snprintf(supa_txt, sizeof(supa_txt), "Supabase: Chưa cấu hình");
    else if (supa_on) snprintf(supa_txt, sizeof(supa_txt), "Supabase: Đã kết nối");
    else snprintf(supa_txt, sizeof(supa_txt), "Supabase: Chờ đồng bộ (%d)", pending);

    char full[256];
    snprintf(full, sizeof(full), "UART: %s   |   %s", umsg, supa_txt);
    set_wide_text(g_lbl_conn, full);
    set_wide_text(g_btn_connect, connected ? "Ngắt kết nối" : "Kết nối");
}

static void sync_cfg_inputs_from_device(void)
{
    proto_cfg_t c;
    EnterCriticalSection(&g_state_cs);
    c = g_device_cfg;
    LeaveCriticalSection(&g_state_cs);

    char buf[32];
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)c.period_ms);
    set_wide_text(g_edit_period, buf);
    snprintf(buf, sizeof(buf), "%u", (unsigned)c.adv_ms);
    set_wide_text(g_edit_adv, buf);
    snprintf(buf, sizeof(buf), "%u", (unsigned)c.window);
    set_wide_text(g_edit_window, buf);

    if (c.filter <= 2) SendMessageW(g_combo_filter, CB_SETCURSEL, c.filter, 0);
    if (c.mask >= 1 && c.mask <= 3) SendMessageW(g_combo_mask, CB_SETCURSEL, c.mask - 1, 0);
}

static uint32_t read_edit_u32(HWND hw, bool *ok)
{
    wchar_t wbuf[32] = L"";
    GetWindowTextW(hw, wbuf, 32);
    char abuf[32] = "";
    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, abuf, sizeof(abuf), NULL, NULL);
    char *end = NULL;
    if (abuf[0] == '\0' || abuf[0] == '-') {
        *ok = false;
        return 0;
    }
    unsigned long v = strtoul(abuf, &end, 10);
    if (!end || *end != '\0') {
        *ok = false;
        return 0;
    }
    *ok = true;
    return (uint32_t)v;
}

static void on_apply_config(void)
{
    bool conn = false;
    EnterCriticalSection(&g_state_cs);
    conn = g_uart_connected;
    LeaveCriticalSection(&g_state_cs);
    if (!conn) {
        set_wide_text(g_lbl_cmd, "Hãy kết nối cổng COM trước");
        return;
    }

    bool ok1 = false, ok2 = false, ok3 = false;
    uint32_t period = read_edit_u32(g_edit_period, &ok1);
    uint32_t adv    = read_edit_u32(g_edit_adv, &ok2);
    uint32_t win    = read_edit_u32(g_edit_window, &ok3);
    int filter_sel  = (int)SendMessageW(g_combo_filter, CB_GETCURSEL, 0, 0);
    int mask_sel    = (int)SendMessageW(g_combo_mask, CB_GETCURSEL, 0, 0);

    if (!ok1 || period < CFG_PERIOD_MIN || period > CFG_PERIOD_MAX) {
        set_wide_text(g_lbl_cmd, "Chu kỳ đo phải từ 500 - 60000 ms");
        return;
    }
    if (!ok2 || adv < CFG_ADV_MIN || adv > CFG_ADV_MAX) {
        set_wide_text(g_lbl_cmd, "Chu kỳ BLE phải từ 100 - 10240 ms");
        return;
    }
    if (!ok3 || win < CFG_WINDOW_MIN || win > CFG_WINDOW_MAX) {
        set_wide_text(g_lbl_cmd, "Cửa sổ lọc phải từ 1 - 10 mẫu");
        return;
    }
    uint32_t filter = (filter_sel >= 0 && filter_sel <= 2) ? (uint32_t)filter_sel : 1;
    uint32_t mask   = (mask_sel >= 0 && mask_sel <= 2) ? (uint32_t)(mask_sel + 1) : 3;

    proto_cfg_t cur;
    EnterCriticalSection(&g_state_cs);
    cur = g_device_cfg;
    LeaveCriticalSection(&g_state_cs);

    int queued = 0;
    char body[64], val[24];

    if (period != cur.period_ms) {
        snprintf(body, sizeof(body), "SET,PERIOD,%lu", (unsigned long)period);
        snprintf(val, sizeof(val), "%lu", (unsigned long)period);
        enqueue_cmd("PERIOD", body, val);
        queued++;
    }
    if (adv != cur.adv_ms) {
        snprintf(body, sizeof(body), "SET,ADV,%lu", (unsigned long)adv);
        snprintf(val, sizeof(val), "%lu", (unsigned long)adv);
        enqueue_cmd("ADV", body, val);
        queued++;
    }
    if (filter != cur.filter) {
        snprintf(body, sizeof(body), "SET,FILTER,%lu", (unsigned long)filter);
        snprintf(val, sizeof(val), "%lu", (unsigned long)filter);
        enqueue_cmd("FILTER", body, val);
        queued++;
    }
    if (win != cur.window) {
        snprintf(body, sizeof(body), "SET,WINDOW,%lu", (unsigned long)win);
        snprintf(val, sizeof(val), "%lu", (unsigned long)win);
        enqueue_cmd("WINDOW", body, val);
        queued++;
    }
    if (mask != cur.mask) {
        snprintf(body, sizeof(body), "SET,MASK,%lu", (unsigned long)mask);
        snprintf(val, sizeof(val), "%lu", (unsigned long)mask);
        enqueue_cmd("MASK", body, val);
        queued++;
    }

    if (queued == 0) {
        /* Gửi lại chu kỳ hiện tại để xác nhận kết nối 2 chiều */
        snprintf(body, sizeof(body), "SET,PERIOD,%lu", (unsigned long)period);
        snprintf(val, sizeof(val), "%lu", (unsigned long)period);
        enqueue_cmd("PERIOD", body, val);
    }
    set_wide_text(g_lbl_cmd, "Đang gửi cấu hình xuống mạch...");
}

static void on_export_csv(void)
{
    wchar_t path[MAX_PATH] = L"iot_export.csv";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"csv";

    if (!GetSaveFileNameW(&ofn)) return;

    char apath[MAX_PATH];
    WideCharToMultiByte(CP_UTF8, 0, path, -1, apath, MAX_PATH, NULL, NULL);
    if (db_export_csv(&g_db, apath, g_minutes_back)) {
        MessageBoxW(g_hwnd, L"Đã xuất dữ liệu ra file CSV thành công.",
                    L"Xuất CSV", MB_OK | MB_ICONINFORMATION);
    } else {
        MessageBoxW(g_hwnd, L"Không thể ghi file CSV.",
                    L"Lỗi", MB_OK | MB_ICONERROR);
    }
}

static void update_range_buttons(void)
{
    set_wide_text(g_btn_r5,   (g_minutes_back == 5)  ? "[5 phút]"  : "5 phút");
    set_wide_text(g_btn_r15,  (g_minutes_back == 15) ? "[15 phút]" : "15 phút");
    set_wide_text(g_btn_r60,  (g_minutes_back == 60) ? "[1 giờ]"   : "1 giờ");
    set_wide_text(g_btn_rall, (g_minutes_back == 0)  ? "[Tất cả]"  : "Tất cả");
}

static void layout_controls(int w, int h)
{
    (void)h;
    int x = 16;

    /* Hàng 1: Thanh kết nối */
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_COM), x, 15, 36, 20, TRUE);
    MoveWindow(g_combo_port,  x + 38,  12, 92,  200, TRUE);
    MoveWindow(g_btn_refresh, x + 136, 11, 78,  26,  TRUE);
    MoveWindow(g_btn_connect, x + 220, 11, 102, 26,  TRUE);
    MoveWindow(g_btn_export,  w - 108, 11, 92,  26,  TRUE);
    MoveWindow(g_lbl_conn,    x + 334, 15, w - 108 - (x + 344), 20, TRUE);

    /* Hàng 2: Dải cấu hình 2 chiều */
    int cy = 176;
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_PERIOD), x,       cy + 4, 72, 20, TRUE);
    MoveWindow(g_edit_period,                      x + 74,  cy,     62, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_ADV),    x + 146, cy + 4, 76, 20, TRUE);
    MoveWindow(g_edit_adv,                         x + 224, cy,     62, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_FILTER), x + 296, cy + 4, 30, 20, TRUE);
    MoveWindow(g_combo_filter,                     x + 328, cy,     98, 160, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_WINDOW), x + 436, cy + 4, 48, 20, TRUE);
    MoveWindow(g_edit_window,                      x + 486, cy,     38, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_MASK),   x + 534, cy + 4, 62, 20, TRUE);
    MoveWindow(g_combo_mask,                       x + 598, cy,     96, 160, TRUE);
    MoveWindow(g_btn_apply,                        x + 704, cy - 1, 78, 26, TRUE);
    MoveWindow(g_btn_default,                      x + 788, cy - 1, 78, 26, TRUE);
    MoveWindow(g_lbl_cmd,                          x + 876, cy + 4, w - 16 - (x + 876), 20, TRUE);

    /* Hàng 3: Khoảng thời gian đồ thị */
    int ry = 216;
    MoveWindow(GetDlgItem(g_hwnd, IDC_LBL_CHART_TITLE), x, ry + 4, 240, 22, TRUE);
    int bx = w - 16 - (74 * 4 + 6 * 3);
    MoveWindow(g_btn_r5,   bx,             ry, 74, 26, TRUE);
    MoveWindow(g_btn_r15,  bx + 80,        ry, 74, 26, TRUE);
    MoveWindow(g_btn_r60,  bx + 160,       ry, 74, 26, TRUE);
    MoveWindow(g_btn_rall, bx + 240,       ry, 74, 26, TRUE);
}

static HWND make_ctrl(const wchar_t *cls, const wchar_t *txt, DWORD style, int id)
{
    HWND hw = CreateWindowW(cls, txt, WS_CHILD | WS_VISIBLE | style,
                            0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)id,
                            GetModuleHandle(NULL), NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_ui_font, TRUE);
    return hw;
}

static void create_controls(HWND hwnd)
{
    g_hwnd = hwnd;
    g_ui_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_ui_bold = CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    g_bg_brush = CreateSolidBrush(RGB(248, 250, 252));

    make_ctrl(L"STATIC", L"COM:", 0, IDC_LBL_COM);
    g_combo_port  = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, IDC_COMBO_PORT);
    g_btn_refresh = make_ctrl(L"BUTTON", L"Làm mới", BS_PUSHBUTTON, IDC_BTN_REFRESH);
    g_btn_connect = make_ctrl(L"BUTTON", L"Kết nối", BS_PUSHBUTTON, IDC_BTN_CONNECT);
    g_lbl_conn    = make_ctrl(L"STATIC", L"UART: Chưa kết nối", SS_ENDELLIPSIS, IDC_LBL_CONN_STATUS);
    g_btn_export  = make_ctrl(L"BUTTON", L"Xuất CSV", BS_PUSHBUTTON, IDC_BTN_EXPORT);

    make_ctrl(L"STATIC", L"Chu kỳ (ms):", 0, IDC_LBL_PERIOD);
    g_edit_period = make_ctrl(L"EDIT", L"1000", WS_BORDER | ES_NUMBER, IDC_EDIT_PERIOD);
    make_ctrl(L"STATIC", L"BLE (ms):", 0, IDC_LBL_ADV);
    g_edit_adv    = make_ctrl(L"EDIT", L"1000", WS_BORDER | ES_NUMBER, IDC_EDIT_ADV);
    make_ctrl(L"STATIC", L"Lọc:", 0, IDC_LBL_FILTER);
    g_combo_filter = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST, IDC_COMBO_FILTER);
    SendMessageW(g_combo_filter, CB_ADDSTRING, 0, (LPARAM)L"Không lọc");
    SendMessageW(g_combo_filter, CB_ADDSTRING, 0, (LPARAM)L"TB trượt");
    SendMessageW(g_combo_filter, CB_ADDSTRING, 0, (LPARAM)L"Trung vị");
    SendMessageW(g_combo_filter, CB_SETCURSEL, 1, 0);

    make_ctrl(L"STATIC", L"Cửa sổ:", 0, IDC_LBL_WINDOW);
    g_edit_window = make_ctrl(L"EDIT", L"4", WS_BORDER | ES_NUMBER, IDC_EDIT_WINDOW);
    make_ctrl(L"STATIC", L"Cảm biến:", 0, IDC_LBL_MASK);
    g_combo_mask  = make_ctrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST, IDC_COMBO_MASK);
    SendMessageW(g_combo_mask, CB_ADDSTRING, 0, (LPARAM)L"Cả hai");
    SendMessageW(g_combo_mask, CB_ADDSTRING, 0, (LPARAM)L"MAX30102");
    SendMessageW(g_combo_mask, CB_ADDSTRING, 0, (LPARAM)L"MAX6675");
    SendMessageW(g_combo_mask, CB_SETCURSEL, 0, 0);

    g_btn_apply   = make_ctrl(L"BUTTON", L"Áp dụng", BS_PUSHBUTTON, IDC_BTN_APPLY);
    g_btn_default = make_ctrl(L"BUTTON", L"Mặc định", BS_PUSHBUTTON, IDC_BTN_DEFAULT);
    g_lbl_cmd     = make_ctrl(L"STATIC", L"", SS_ENDELLIPSIS, IDC_LBL_CMD_STATUS);

    HWND hdr = make_ctrl(L"STATIC", L"Đồ thị & Phân tích dữ liệu", 0, IDC_LBL_CHART_TITLE);
    SendMessageW(hdr, WM_SETFONT, (WPARAM)g_ui_bold, TRUE);

    g_btn_r5   = make_ctrl(L"BUTTON", L"5 phút", BS_PUSHBUTTON, IDC_BTN_R5);
    g_btn_r15  = make_ctrl(L"BUTTON", L"[15 phút]", BS_PUSHBUTTON, IDC_BTN_R15);
    g_btn_r60  = make_ctrl(L"BUTTON", L"1 giờ", BS_PUSHBUTTON, IDC_BTN_R60);
    g_btn_rall = make_ctrl(L"BUTTON", L"Tất cả", BS_PUSHBUTTON, IDC_BTN_RALL);

    refresh_com_ports();
    update_range_buttons();
    update_status_bar_text();
}

static void invalidate_visuals(void)
{
    RECT cr;
    GetClientRect(g_hwnd, &cr);
    RECT r_kpi = { 0, 44, cr.right, 164 };
    RECT r_charts = { 0, 250, cr.right, cr.bottom };
    InvalidateRect(g_hwnd, &r_kpi, FALSE);
    InvalidateRect(g_hwnd, &r_charts, FALSE);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        create_controls(hwnd);
        return 0;

    case WM_SIZE:
        layout_controls(LOWORD(lp), HIWORD(lp));
        invalidate_visuals();
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lp;
        mmi->ptMinTrackSize.x = 960;
        mmi->ptMinTrackSize.y = 660;
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        SetBkColor(hdc, RGB(248, 250, 252));
        SetTextColor(hdc, RGB(15, 23, 42));
        return (LRESULT)g_bg_brush;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT cr;
        GetClientRect(hwnd, &cr);

        gdi_view_state_t vst;
        memset(&vst, 0, sizeof(vst));
        EnterCriticalSection(&g_state_cs);
        vst.has_sample = g_has_sample;
        vst.latest = g_latest_sample;
        snprintf(vst.last_time_str, sizeof(vst.last_time_str), "%s", g_last_time_str);
        vst.supabase_configured = g_supa.configured;
        vst.supabase_online = g_supa_online;
        LeaveCriticalSection(&g_state_cs);

        vst.minutes_back = g_minutes_back;
        vst.points = g_chart_pts;
        vst.point_count = g_chart_cnt;
        vst.analytics = g_analytics;

        RECT r_kpi = { 0, 46, cr.right, 164 };
        gdi_render_kpi(hdc, r_kpi, &vst);

        RECT r_charts = { 0, 250, cr.right, cr.bottom - 4 };
        gdi_render_charts_and_analytics(hdc, r_charts, &vst);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_BTN_REFRESH) {
            refresh_com_ports();
        } else if (id == IDC_BTN_CONNECT) {
            bool active = false;
            EnterCriticalSection(&g_state_cs);
            active = g_want_connect;
            LeaveCriticalSection(&g_state_cs);

            if (active) {
                EnterCriticalSection(&g_state_cs);
                g_want_connect = false;
                LeaveCriticalSection(&g_state_cs);
            } else {
                int sel = (int)SendMessageW(g_combo_port, CB_GETCURSEL, 0, 0);
                if (sel < 0) {
                    MessageBoxW(hwnd, L"Không tìm thấy cổng COM nào. Hãy cắm cáp USB kit EFR32 rồi bấm Làm mới.",
                                L"Thông báo", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                wchar_t wport[16] = L"";
                SendMessageW(g_combo_port, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)wport);
                char aport[16] = "";
                WideCharToMultiByte(CP_UTF8, 0, wport, -1, aport, sizeof(aport), NULL, NULL);

                EnterCriticalSection(&g_state_cs);
                snprintf(g_target_port, sizeof(g_target_port), "%s", aport);
                g_want_connect = true;
                LeaveCriticalSection(&g_state_cs);
            }
            update_status_bar_text();
        } else if (id == IDC_BTN_APPLY) {
            on_apply_config();
        } else if (id == IDC_BTN_DEFAULT) {
            bool conn = false;
            EnterCriticalSection(&g_state_cs);
            conn = g_uart_connected;
            LeaveCriticalSection(&g_state_cs);
            if (!conn) {
                set_wide_text(g_lbl_cmd, "Hãy kết nối cổng COM trước");
            } else {
                enqueue_cmd("DEFAULT", "SET,DEFAULT", "DEFAULT");
                set_wide_text(g_lbl_cmd, "Đang khôi phục mặc định...");
            }
        } else if (id == IDC_BTN_EXPORT) {
            on_export_csv();
        } else if (id == IDC_BTN_R5 || id == IDC_BTN_R15 || id == IDC_BTN_R60 || id == IDC_BTN_RALL) {
            g_minutes_back = (id == IDC_BTN_R5) ? 5
                           : (id == IDC_BTN_R15) ? 15
                           : (id == IDC_BTN_R60) ? 60 : 0;
            update_range_buttons();
            refresh_db_view_cache();
            invalidate_visuals();
        }
        return 0;
    }

    case WM_APP_DATA:
        refresh_db_view_cache();
        update_status_bar_text();
        invalidate_visuals();
        return 0;

    case WM_APP_CFG:
        sync_cfg_inputs_from_device();
        return 0;

    case WM_APP_STATUS:
    case WM_APP_SYNC:
        refresh_db_view_cache();
        update_status_bar_text();
        invalidate_visuals();
        return 0;

    case WM_APP_CMD_STATUS: {
        char *txt = (char *)lp;
        if (txt) {
            set_wide_text(g_lbl_cmd, txt);
            free(txt);
        }
        return 0;
    }

    case WM_CLOSE:
        InterlockedExchange(&g_running, 0);
        if (g_sync_event) SetEvent(g_sync_event);
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static void init_exe_dir(void)
{
    GetModuleFileNameA(NULL, g_exe_dir, MAX_PATH);
    char *slash = strrchr(g_exe_dir, '\\');
    if (slash) *slash = '\0';
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show)
{
    (void)hPrev;
    (void)cmd;

    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    InitializeCriticalSection(&g_state_cs);

    init_exe_dir();

    char db_path[MAX_PATH + 32], env_path[MAX_PATH + 32];
    snprintf(db_path, sizeof(db_path), "%s\\iot_data.db", g_exe_dir);
    snprintf(env_path, sizeof(env_path), "%s\\.env", g_exe_dir);

    if (!db_open(&g_db, db_path)) {
        MessageBoxW(NULL, L"Không thể mở cơ sở dữ liệu SQLite (iot_data.db).",
                    L"Lỗi khởi động", MB_OK | MB_ICONERROR);
        return 1;
    }
    supabase_load_env(&g_supa, env_path);
    refresh_db_view_cache();

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(248, 250, 252));
    wc.lpszClassName = L"IoTPcMonitorWnd";
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowW(
        L"IoTPcMonitorWnd",
        L"IoT Monitor — UART, SQLite & Supabase (Câu 1)",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1180, 780,
        NULL, NULL, hInst, NULL);
    if (!hwnd) {
        db_close(&g_db);
        return 1;
    }

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    g_sync_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_serial_thread = CreateThread(NULL, 0, serial_worker_proc, NULL, 0, NULL);
    g_sync_thread = CreateThread(NULL, 0, sync_worker_proc, NULL, 0, NULL);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    InterlockedExchange(&g_running, 0);
    if (g_sync_event) SetEvent(g_sync_event);
    if (g_serial_thread) {
        WaitForSingleObject(g_serial_thread, 2500);
        CloseHandle(g_serial_thread);
    }
    if (g_sync_thread) {
        WaitForSingleObject(g_sync_thread, 2500);
        CloseHandle(g_sync_thread);
    }
    if (g_sync_event) CloseHandle(g_sync_event);

    db_close(&g_db);
    if (g_ui_font) DeleteObject(g_ui_font);
    if (g_ui_bold) DeleteObject(g_ui_bold);
    if (g_bg_brush) DeleteObject(g_bg_brush);
    DeleteCriticalSection(&g_state_cs);
    return 0;
}
