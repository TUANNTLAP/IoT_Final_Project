#ifndef PC_DATABASE_H
#define PC_DATABASE_H

#include "protocol.h"

#include <stdbool.h>
#include <stdint.h>
#include <sqlite3.h>
#include <windows.h>

typedef enum {
    DB_INSERT_OK = 0,
    DB_INSERT_DUPLICATE,
    DB_INSERT_ERR
} db_insert_result_t;

typedef struct {
    int64_t  id;
    char     recorded_at[32];
    int64_t  epoch_sec;
    uint32_t boot_id;
    uint32_t seq;
    uint8_t  status;
    bool     has_tc;
    double   tc_temp;
    bool     has_hr;
    int      hr_bpm;
    bool     has_spo2;
    double   spo2;
} db_point_t;

typedef struct {
    int    count;
    double min_val;
    double max_val;
    double avg_val;
    double stddev_val;
} db_metric_stats_t;

typedef struct {
    int               total_samples;
    db_metric_stats_t tc;
    db_metric_stats_t hr;
    db_metric_stats_t spo2;
    int               seq_gaps;
    int               total_errors;
    int               pending_sync;
} db_analytics_t;

typedef struct {
    sqlite3          *conn;
    CRITICAL_SECTION  cs;
    bool              cs_init;
} db_store_t;

bool db_open(db_store_t *db, const char *path);
void db_close(db_store_t *db);

db_insert_result_t db_insert_measurement(db_store_t *db, const proto_data_t *d,
                                         const char *iso_utc, int64_t epoch_sec);
void db_log_config(db_store_t *db, const char *iso_utc,
                   const char *param, const char *value, const char *result);
void db_log_error(db_store_t *db, const char *iso_utc,
                  const char *err_type, const char *detail);

int  db_query_history(db_store_t *db, int minutes_back, db_point_t *out, int max_points);
bool db_query_analytics(db_store_t *db, int minutes_back, db_analytics_t *out);

int  db_fetch_unsynced(db_store_t *db, db_point_t *out, int max_rows);
bool db_mark_synced(db_store_t *db, const int64_t *ids, int count);
int  db_count_unsynced(db_store_t *db);

bool db_export_csv(db_store_t *db, const char *csv_path, int minutes_back);

#endif
