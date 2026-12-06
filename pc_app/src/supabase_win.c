#include "supabase_win.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winhttp.h>

static void trim_inplace(char *s)
{
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' ||
                       s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    char *start = s;
    while (*start == ' ' || *start == '\t') start++;
    if (start != s) memmove(s, start, strlen(start) + 1);

    len = strlen(s);
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') ||
                     (s[0] == '\'' && s[len - 1] == '\''))) {
        s[len - 1] = '\0';
        memmove(s, s + 1, len - 1);
    }
}

bool supabase_load_env(supabase_cfg_t *cfg, const char *env_path)
{
    if (!cfg) return false;
    memset(cfg, 0, sizeof(*cfg));
    if (!env_path) return false;

    FILE *fp = fopen(env_path, "r");
    if (!fp) return false;

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        trim_inplace(line);
        if (line[0] == '\0' || line[0] == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = line;
        char *v = eq + 1;
        trim_inplace(k);
        trim_inplace(v);
        if (strcmp(k, "SUPABASE_URL") == 0) {
            snprintf(cfg->url, sizeof(cfg->url), "%s", v);
        } else if (strcmp(k, "SUPABASE_KEY") == 0) {
            snprintf(cfg->key, sizeof(cfg->key), "%s", v);
        }
    }
    fclose(fp);

    size_t ulen = strlen(cfg->url);
    while (ulen > 0 && cfg->url[ulen - 1] == '/') {
        cfg->url[--ulen] = '\0';
    }
    if (cfg->url[0] == '\0' || cfg->key[0] == '\0') {
        return false;
    }

    wchar_t wurl[256];
    if (MultiByteToWideChar(CP_UTF8, 0, cfg->url, -1, wurl, 256) <= 0) {
        return false;
    }

    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = cfg->host;
    uc.dwHostNameLength = (DWORD)(sizeof(cfg->host) / sizeof(wchar_t));
    uc.lpszUrlPath = cfg->base_path;
    uc.dwUrlPathLength = (DWORD)(sizeof(cfg->base_path) / sizeof(wchar_t));

    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) {
        return false;
    }
    cfg->port = uc.nPort;
    cfg->use_https = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    cfg->configured = (cfg->host[0] != L'\0');
    return cfg->configured;
}

static bool winhttp_request(const supabase_cfg_t *cfg,
                            const wchar_t *method,
                            const wchar_t *rel_path,
                            const wchar_t *extra_headers,
                            const char *body,
                            DWORD body_len,
                            DWORD *status_out,
                            char *err_buf, size_t err_cap)
{
    if (err_buf && err_cap > 0) err_buf[0] = '\0';
    if (!cfg || !cfg->configured) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Chua cau hinh Supabase");
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"IoT-PC-App/1.0",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "WinHttpOpen loi (%lu)", GetLastError());
        return false;
    }

    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 8000);

    HINTERNET hConnect = WinHttpConnect(hSession, cfg->host, cfg->port, 0);
    if (!hConnect) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "WinHttpConnect loi (%lu)", GetLastError());
        WinHttpCloseHandle(hSession);
        return false;
    }

    wchar_t full_path[512];
    swprintf(full_path, 512, L"%ls%ls", cfg->base_path, rel_path);

    DWORD flags = cfg->use_https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, method, full_path, NULL,
                                            WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "WinHttpOpenRequest loi (%lu)", GetLastError());
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    wchar_t wkey[512];
    MultiByteToWideChar(CP_UTF8, 0, cfg->key, -1, wkey, 512);

    wchar_t headers[1536];
    swprintf(headers, 1536,
             L"apikey: %ls\r\nAuthorization: Bearer %ls\r\n%ls",
             wkey, wkey, extra_headers ? extra_headers : L"");

    BOOL ok = WinHttpSendRequest(hRequest,
                                 headers, (DWORD)-1L,
                                 (LPVOID)(body ? body : ""), body_len, body_len, 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, NULL);

    if (!ok) {
        if (err_buf && err_cap > 0) {
            snprintf(err_buf, err_cap, "Loi mang HTTP (%lu)", GetLastError());
        }
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD status = 0;
    DWORD status_sz = sizeof(status);
    WinHttpQueryHeaders(hRequest,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &status_sz, WINHTTP_NO_HEADER_INDEX);
    if (status_out) *status_out = status;

    bool success = (status >= 200 && status < 300);
    if (!success && err_buf && err_cap > 0) {
        char resp_snippet[160] = {0};
        DWORD avail = 0;
        if (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
            DWORD to_read = (avail < sizeof(resp_snippet) - 1) ? avail : (sizeof(resp_snippet) - 1);
            DWORD nread = 0;
            WinHttpReadData(hRequest, resp_snippet, to_read, &nread);
            resp_snippet[nread] = '\0';
        }
        snprintf(err_buf, err_cap, "HTTP %lu %s", (unsigned long)status, resp_snippet);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return success;
}

bool supabase_probe(const supabase_cfg_t *cfg, char *err_buf, size_t err_cap)
{
    DWORD status = 0;
    return winhttp_request(cfg, L"GET",
                           L"/rest/v1/sensor_measurements?select=id&limit=1",
                           NULL, NULL, 0, &status, err_buf, err_cap);
}

bool supabase_upload_batch(const supabase_cfg_t *cfg, const db_point_t *rows,
                           int count, char *err_buf, size_t err_cap)
{
    if (!rows || count <= 0) return true;

    size_t cap = (size_t)count * 320 + 16;
    char *json = (char *)malloc(cap);
    if (!json) {
        if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "Het bo nho");
        return false;
    }

    size_t pos = 0;
    json[pos++] = '[';
    for (int i = 0; i < count; i++) {
        const db_point_t *r = &rows[i];
        char tc_buf[32], hr_buf[32], sp_buf[32];
        if (r->has_tc) snprintf(tc_buf, sizeof(tc_buf), "%.2f", r->tc_temp);
        else snprintf(tc_buf, sizeof(tc_buf), "null");
        if (r->has_hr) snprintf(hr_buf, sizeof(hr_buf), "%d", r->hr_bpm);
        else snprintf(hr_buf, sizeof(hr_buf), "null");
        if (r->has_spo2) snprintf(sp_buf, sizeof(sp_buf), "%.1f", r->spo2);
        else snprintf(sp_buf, sizeof(sp_buf), "null");

        int n = snprintf(json + pos, cap - pos,
                         "%s{\"recorded_at\":\"%s\",\"device_name\":\"IOT-N01\","
                         "\"device_id\":1,\"seq\":%u,\"status\":%u,"
                         "\"tc_temp\":%s,\"heart_rate\":%s,\"spo2\":%s,\"source\":\"uart\"}",
                         (i > 0) ? "," : "",
                         r->recorded_at,
                         (unsigned)(r->seq & 0xFFu),
                         (unsigned)r->status,
                         tc_buf, hr_buf, sp_buf);
        if (n < 0 || pos + (size_t)n >= cap - 2) {
            free(json);
            if (err_buf && err_cap > 0) snprintf(err_buf, err_cap, "JSON qua dai");
            return false;
        }
        pos += (size_t)n;
    }
    json[pos++] = ']';
    json[pos] = '\0';

    DWORD status = 0;
    bool ok = winhttp_request(cfg, L"POST",
                              L"/rest/v1/sensor_measurements",
                              L"Content-Type: application/json\r\nPrefer: return=minimal\r\n",
                              json, (DWORD)pos, &status, err_buf, err_cap);
    free(json);
    return ok;
}
