#include "protocol.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool parse_u32_str(const char *s, uint32_t *out)
{
    char *end = NULL;
    unsigned long v;
    if (!s || *s == '\0') return false;
    if (*s == '-') return false;
    v = strtoul(s, &end, 10);
    if (!end || *end != '\0') return false;
    *out = (uint32_t)v;
    return true;
}

static bool parse_i32_str(const char *s, int32_t *out)
{
    char *end = NULL;
    long v;
    if (!s || *s == '\0') return false;
    v = strtol(s, &end, 10);
    if (!end || *end != '\0') return false;
    *out = (int32_t)v;
    return true;
}

uint8_t proto_checksum(const char *body)
{
    uint8_t cs = 0;
    if (!body) return 0;
    for (size_t i = 0; body[i] != '\0'; i++) {
        cs ^= (uint8_t)body[i];
    }
    return cs;
}

int proto_build_frame(char *out, size_t out_cap, const char *body)
{
    if (!out || out_cap == 0 || !body) return -1;
    uint8_t cs = proto_checksum(body);
    int n = snprintf(out, out_cap, "$%s*%02X\r\n", body, (unsigned)cs);
    if (n < 0 || (size_t)n >= out_cap) return -1;
    return n;
}

proto_parse_result_t proto_parse_line(const char *line, proto_msg_t *out)
{
    if (!line || !out) return PROTO_ERR_BADFMT;
    memset(out, 0, sizeof(*out));

    const char *dollar = strchr(line, '$');
    if (!dollar) {
        return PROTO_IGNORED;
    }

    const char *body_start = dollar + 1;
    const char *star = strrchr(body_start, '*');
    if (!star || star == body_start) {
        return PROTO_ERR_BADFMT;
    }

    int h = hex_val(star[1]);
    int l = hex_val(star[2]);
    if (h < 0 || l < 0) {
        return PROTO_ERR_BADFMT;
    }
    if (star[3] != '\0' && star[3] != '\r' && star[3] != '\n' && star[3] != ' ') {
        return PROTO_ERR_BADFMT;
    }

    size_t body_len = (size_t)(star - body_start);
    if (body_len == 0 || body_len >= 256) {
        return PROTO_ERR_BADFMT;
    }

    char buf[256];
    memcpy(buf, body_start, body_len);
    buf[body_len] = '\0';

    uint8_t expected_cs = (uint8_t)((h << 4) | l);
    if (proto_checksum(buf) != expected_cs) {
        return PROTO_ERR_BADCS;
    }

    /* Tách trường theo dấu ',' */
    char *fields[12];
    int argc = 0;
    char *p = buf;
    while (p && argc < 12) {
        fields[argc++] = p;
        char *comma = strchr(p, ',');
        if (comma) {
            *comma = '\0';
            p = comma + 1;
        } else {
            p = NULL;
        }
    }
    if (argc < 1 || fields[0][0] == '\0') {
        return PROTO_ERR_BADFMT;
    }

    if (strcmp(fields[0], "BOOT") == 0) {
        uint32_t boot_id = 0;
        if (argc < 3 || !parse_u32_str(fields[1], &boot_id)) {
            return PROTO_ERR_BADFMT;
        }
        out->type = MSG_BOOT;
        out->u.boot.boot_id = boot_id;
        snprintf(out->u.boot.fw, sizeof(out->u.boot.fw), "%s", fields[2]);
        return PROTO_OK;
    }

    if (strcmp(fields[0], "CFG") == 0) {
        uint32_t period = 0, adv = 0, filter = 0, win = 0, mask = 0;
        if (argc < 6 ||
            !parse_u32_str(fields[1], &period) ||
            !parse_u32_str(fields[2], &adv) ||
            !parse_u32_str(fields[3], &filter) ||
            !parse_u32_str(fields[4], &win) ||
            !parse_u32_str(fields[5], &mask)) {
            return PROTO_ERR_BADFMT;
        }
        out->type = MSG_CFG;
        out->u.cfg.period_ms = period;
        out->u.cfg.adv_ms = (uint16_t)adv;
        out->u.cfg.filter = (uint8_t)filter;
        out->u.cfg.window = (uint8_t)win;
        out->u.cfg.mask = (uint8_t)mask;
        return PROTO_OK;
    }

    if (strcmp(fields[0], "DATA") == 0) {
        uint32_t boot_id = 0, seq = 0, uptime = 0, status = 0;
        if (argc < 8 ||
            !parse_u32_str(fields[1], &boot_id) ||
            !parse_u32_str(fields[2], &seq) ||
            !parse_u32_str(fields[3], &uptime) ||
            !parse_u32_str(fields[4], &status)) {
            return PROTO_ERR_BADFMT;
        }
        out->type = MSG_DATA;
        out->u.data.boot_id = boot_id;
        out->u.data.seq = seq;
        out->u.data.uptime_ms = uptime;
        out->u.data.status = (uint8_t)status;

        if (strcmp(fields[5], "NA") != 0) {
            int32_t raw = 0;
            if (!parse_i32_str(fields[5], &raw)) return PROTO_ERR_BADFMT;
            out->u.data.has_tc = true;
            out->u.data.tc_temp = (double)raw / 100.0;
        }
        if (strcmp(fields[6], "NA") != 0) {
            int32_t raw = 0;
            if (!parse_i32_str(fields[6], &raw)) return PROTO_ERR_BADFMT;
            out->u.data.has_hr = true;
            out->u.data.hr_bpm = (int)raw;
        }
        if (strcmp(fields[7], "NA") != 0) {
            int32_t raw = 0;
            if (!parse_i32_str(fields[7], &raw)) return PROTO_ERR_BADFMT;
            out->u.data.has_spo2 = true;
            out->u.data.spo2 = (double)raw / 10.0;
        }
        return PROTO_OK;
    }

    if (strcmp(fields[0], "ACK") == 0) {
        uint32_t val = 0;
        if (argc < 3 || !parse_u32_str(fields[2], &val)) {
            return PROTO_ERR_BADFMT;
        }
        out->type = MSG_ACK;
        snprintf(out->u.ack.name, sizeof(out->u.ack.name), "%s", fields[1]);
        out->u.ack.value = val;
        return PROTO_OK;
    }

    if (strcmp(fields[0], "NAK") == 0) {
        if (argc < 3) return PROTO_ERR_BADFMT;
        out->type = MSG_NAK;
        snprintf(out->u.nak.name, sizeof(out->u.nak.name), "%s", fields[1]);
        snprintf(out->u.nak.reason, sizeof(out->u.nak.reason), "%s", fields[2]);
        return PROTO_OK;
    }

    if (strcmp(fields[0], "PONG") == 0) {
        uint32_t boot_id = 0, uptime = 0;
        if (argc < 3 || !parse_u32_str(fields[1], &boot_id) || !parse_u32_str(fields[2], &uptime)) {
            return PROTO_ERR_BADFMT;
        }
        out->type = MSG_PONG;
        out->u.pong.boot_id = boot_id;
        out->u.pong.uptime_ms = uptime;
        return PROTO_OK;
    }

    return PROTO_ERR_BADFMT;
}

bool proto_validate_sample(const proto_data_t *d)
{
    if (!d) return false;
    if (d->has_tc && (d->tc_temp < -200.0 || d->tc_temp > 1200.0)) return false;
    if (d->has_hr && (d->hr_bpm < 20 || d->hr_bpm > 250)) return false;
    if (d->has_spo2 && (d->spo2 < 50.0 || d->spo2 > 100.0)) return false;
    return true;
}
