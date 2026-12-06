#ifndef PC_PROTOCOL_H
#define PC_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Cờ trạng thái từ Final_Project/app_config.h */
#define STATUS_PPG_OK     0x01u
#define STATUS_TC_OK      0x02u
#define STATUS_NO_FINGER  0x04u
#define STATUS_FILTER_ON  0x08u
#define STATUS_PPG_ERROR  0x10u
#define STATUS_TC_ERROR   0x20u
#define STATUS_TC_OPEN    0x40u

/* Giới hạn cấu hình từ Final_Project/app_config.h */
#define CFG_PERIOD_MIN    500u
#define CFG_PERIOD_MAX    60000u
#define CFG_ADV_MIN       100u
#define CFG_ADV_MAX       10240u
#define CFG_FILTER_MIN    0u
#define CFG_FILTER_MAX    2u
#define CFG_WINDOW_MIN    1u
#define CFG_WINDOW_MAX    10u
#define CFG_MASK_MIN      1u
#define CFG_MASK_MAX      3u

typedef enum {
    PROTO_OK = 0,
    PROTO_IGNORED,      /* Dòng log thường của MCU (không bắt đầu bằng '$') */
    PROTO_ERR_BADFMT,
    PROTO_ERR_BADCS
} proto_parse_result_t;

typedef enum {
    MSG_NONE = 0,
    MSG_BOOT,
    MSG_CFG,
    MSG_DATA,
    MSG_ACK,
    MSG_NAK,
    MSG_PONG
} proto_msg_type_t;

typedef struct {
    uint32_t boot_id;
    char     fw[24];
} proto_boot_t;

typedef struct {
    uint32_t period_ms;
    uint16_t adv_ms;
    uint8_t  filter;
    uint8_t  window;
    uint8_t  mask;
} proto_cfg_t;

typedef struct {
    uint32_t boot_id;
    uint32_t seq;
    uint32_t uptime_ms;
    uint8_t  status;
    bool     has_tc;
    double   tc_temp;
    bool     has_hr;
    int      hr_bpm;
    bool     has_spo2;
    double   spo2;
} proto_data_t;

typedef struct {
    char     name[24];
    uint32_t value;
} proto_ack_t;

typedef struct {
    char name[24];
    char reason[24];
} proto_nak_t;

typedef struct {
    uint32_t boot_id;
    uint32_t uptime_ms;
} proto_pong_t;

typedef struct {
    proto_msg_type_t type;
    union {
        proto_boot_t boot;
        proto_cfg_t  cfg;
        proto_data_t data;
        proto_ack_t  ack;
        proto_nak_t  nak;
        proto_pong_t pong;
    } u;
} proto_msg_t;

uint8_t proto_checksum(const char *body);
int proto_build_frame(char *out, size_t out_cap, const char *body);
proto_parse_result_t proto_parse_line(const char *line, proto_msg_t *out);
bool proto_validate_sample(const proto_data_t *d);

#endif
