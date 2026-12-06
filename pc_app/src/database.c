#include "database.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    int    count;
    double mean;
    double m2;
    double min_v;
    double max_v;
} welford_t;

static void welford_push(welford_t *w, double x)
{
    if (w->count == 0) {
        w->min_v = x;
        w->max_v = x;
    } else {
        if (x < w->min_v) w->min_v = x;
        if (x > w->max_v) w->max_v = x;
    }
    w->count++;
    double delta = x - w->mean;
    w->mean += delta / (double)w->count;
    double delta2 = x - w->mean;
    w->m2 += delta * delta2;
}

static void welford_finish(const welford_t *w, db_metric_stats_t *out)
{
    memset(out, 0, sizeof(*out));
    out->count = w->count;
    if (w->count > 0) {
        out->min_val = w->min_v;
        out->max_val = w->max_v;
        out->avg_val = w->mean;
        out->stddev_val = (w->count > 1) ? sqrt(w->m2 / (double)w->count) : 0.0;
    }
}

bool db_open(db_store_t *db, const char *path)
{
    if (!db || !path) return false;
    memset(db, 0, sizeof(*db));
    InitializeCriticalSection(&db->cs);
    db->cs_init = true;

    if (sqlite3_open(path, &db->conn) != SQLITE_OK) {
        if (db->conn) {
            sqlite3_close(db->conn);
            db->conn = NULL;
        }
        return false;
    }

    sqlite3_busy_timeout(db->conn, 3000);

    const char *schema_sql =
        "PRAGMA journal_mode=WAL;"
        "PRAGMA synchronous=NORMAL;"
        "CREATE TABLE IF NOT EXISTS measurements ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  recorded_at TEXT NOT NULL,"
        "  epoch_sec INTEGER NOT NULL,"
        "  boot_id INTEGER NOT NULL,"
        "  seq INTEGER NOT NULL,"
        "  uptime_ms INTEGER,"
        "  status INTEGER NOT NULL,"
        "  tc_temp REAL,"
        "  heart_rate INTEGER,"
        "  spo2 REAL,"
        "  synced INTEGER NOT NULL DEFAULT 0,"
        "  UNIQUE(boot_id, seq)"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_meas_epoch ON measurements(epoch_sec DESC);"
        "CREATE INDEX IF NOT EXISTS idx_meas_synced ON measurements(synced);"
        "CREATE TABLE IF NOT EXISTS config_log ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  recorded_at TEXT NOT NULL,"
        "  param TEXT NOT NULL,"
        "  value TEXT NOT NULL,"
        "  result TEXT NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS error_log ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  recorded_at TEXT NOT NULL,"
        "  err_type TEXT NOT NULL,"
        "  detail TEXT"
        ");";

    char *errmsg = NULL;
    if (sqlite3_exec(db->conn, schema_sql, NULL, NULL, &errmsg) != SQLITE_OK) {
        if (errmsg) sqlite3_free(errmsg);
        sqlite3_close(db->conn);
        db->conn = NULL;
        return false;
    }
    return true;
}

void db_close(db_store_t *db)
{
    if (!db) return;
    if (db->cs_init) EnterCriticalSection(&db->cs);
    if (db->conn) {
        sqlite3_close(db->conn);
        db->conn = NULL;
    }
    if (db->cs_init) {
        LeaveCriticalSection(&db->cs);
        DeleteCriticalSection(&db->cs);
        db->cs_init = false;
    }
}

db_insert_result_t db_insert_measurement(db_store_t *db, const proto_data_t *d,
                                         const char *iso_utc, int64_t epoch_sec)
{
    if (!db || !db->conn || !d || !iso_utc) return DB_INSERT_ERR;

    EnterCriticalSection(&db->cs);
    const char *sql =
        "INSERT INTO measurements "
        "(recorded_at, epoch_sec, boot_id, seq, uptime_ms, status, tc_temp, heart_rate, spo2, synced) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, 0);";
    sqlite3_stmt *st = NULL;
    db_insert_result_t res = DB_INSERT_ERR;

    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, iso_utc, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 2, (sqlite3_int64)epoch_sec);
        sqlite3_bind_int64(st, 3, (sqlite3_int64)d->boot_id);
        sqlite3_bind_int64(st, 4, (sqlite3_int64)d->seq);
        sqlite3_bind_int64(st, 5, (sqlite3_int64)d->uptime_ms);
        sqlite3_bind_int(st, 6, (int)d->status);
        if (d->has_tc) sqlite3_bind_double(st, 7, d->tc_temp);
        else sqlite3_bind_null(st, 7);
        if (d->has_hr) sqlite3_bind_int(st, 8, d->hr_bpm);
        else sqlite3_bind_null(st, 8);
        if (d->has_spo2) sqlite3_bind_double(st, 9, d->spo2);
        else sqlite3_bind_null(st, 9);

        int rc = sqlite3_step(st);
        if (rc == SQLITE_DONE) {
            res = DB_INSERT_OK;
        } else if (rc == SQLITE_CONSTRAINT ||
                   sqlite3_extended_errcode(db->conn) == SQLITE_CONSTRAINT_UNIQUE) {
            res = DB_INSERT_DUPLICATE;
        } else {
            res = DB_INSERT_ERR;
        }
        sqlite3_finalize(st);
    }

    LeaveCriticalSection(&db->cs);
    return res;
}

void db_log_config(db_store_t *db, const char *iso_utc,
                   const char *param, const char *value, const char *result)
{
    if (!db || !db->conn || !iso_utc || !param || !value || !result) return;

    EnterCriticalSection(&db->cs);
    const char *sql =
        "INSERT INTO config_log (recorded_at, param, value, result) VALUES (?, ?, ?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, iso_utc, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, param, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 3, value, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 4, result, -1, SQLITE_TRANSIENT);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    LeaveCriticalSection(&db->cs);
}

void db_log_error(db_store_t *db, const char *iso_utc,
                  const char *err_type, const char *detail)
{
    if (!db || !db->conn || !iso_utc || !err_type) return;

    EnterCriticalSection(&db->cs);
    const char *sql =
        "INSERT INTO error_log (recorded_at, err_type, detail) VALUES (?, ?, ?);";
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, iso_utc, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 2, err_type, -1, SQLITE_TRANSIENT);
        if (detail) sqlite3_bind_text(st, 3, detail, -1, SQLITE_TRANSIENT);
        else sqlite3_bind_null(st, 3);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    LeaveCriticalSection(&db->cs);
}

static int64_t cutoff_epoch(int minutes_back)
{
    if (minutes_back <= 0) return 0;
    time_t now = time(NULL);
    return (int64_t)now - (int64_t)minutes_back * 60;
}

static void read_point_row(sqlite3_stmt *st, db_point_t *p)
{
    memset(p, 0, sizeof(*p));
    p->id = sqlite3_column_int64(st, 0);
    const unsigned char *rec = sqlite3_column_text(st, 1);
    if (rec) snprintf(p->recorded_at, sizeof(p->recorded_at), "%s", (const char *)rec);
    p->epoch_sec = sqlite3_column_int64(st, 2);
    p->boot_id = (uint32_t)sqlite3_column_int64(st, 3);
    p->seq = (uint32_t)sqlite3_column_int64(st, 4);
    p->status = (uint8_t)sqlite3_column_int(st, 5);
    if (sqlite3_column_type(st, 6) != SQLITE_NULL) {
        p->has_tc = true;
        p->tc_temp = sqlite3_column_double(st, 6);
    }
    if (sqlite3_column_type(st, 7) != SQLITE_NULL) {
        p->has_hr = true;
        p->hr_bpm = sqlite3_column_int(st, 7);
    }
    if (sqlite3_column_type(st, 8) != SQLITE_NULL) {
        p->has_spo2 = true;
        p->spo2 = sqlite3_column_double(st, 8);
    }
}

int db_query_history(db_store_t *db, int minutes_back, db_point_t *out, int max_points)
{
    if (!db || !db->conn || !out || max_points <= 0) return 0;

    EnterCriticalSection(&db->cs);
    int64_t cutoff = cutoff_epoch(minutes_back);
    const char *sql = (cutoff > 0)
        ? "SELECT id, recorded_at, epoch_sec, boot_id, seq, status, tc_temp, heart_rate, spo2 "
          "FROM measurements WHERE epoch_sec >= ? ORDER BY epoch_sec DESC, id DESC LIMIT ?;"
        : "SELECT id, recorded_at, epoch_sec, boot_id, seq, status, tc_temp, heart_rate, spo2 "
          "FROM measurements ORDER BY epoch_sec DESC, id DESC LIMIT ?;";

    sqlite3_stmt *st = NULL;
    int count = 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        if (cutoff > 0) {
            sqlite3_bind_int64(st, 1, (sqlite3_int64)cutoff);
            sqlite3_bind_int(st, 2, max_points);
        } else {
            sqlite3_bind_int(st, 1, max_points);
        }
        while (count < max_points && sqlite3_step(st) == SQLITE_ROW) {
            read_point_row(st, &out[count]);
            count++;
        }
        sqlite3_finalize(st);
    }
    LeaveCriticalSection(&db->cs);

    /* Đảo lại thành thứ tự thời gian tăng dần để vẽ đồ thị */
    for (int i = 0; i < count / 2; i++) {
        db_point_t tmp = out[i];
        out[i] = out[count - 1 - i];
        out[count - 1 - i] = tmp;
    }
    return count;
}

bool db_query_analytics(db_store_t *db, int minutes_back, db_analytics_t *out)
{
    if (!db || !db->conn || !out) return false;
    memset(out, 0, sizeof(*out));

    EnterCriticalSection(&db->cs);
    int64_t cutoff = cutoff_epoch(minutes_back);
    const char *sql = (cutoff > 0)
        ? "SELECT tc_temp, heart_rate, spo2 FROM measurements WHERE epoch_sec >= ?;"
        : "SELECT tc_temp, heart_rate, spo2 FROM measurements;";

    welford_t wt = {0}, wh = {0}, ws = {0};
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        if (cutoff > 0) sqlite3_bind_int64(st, 1, (sqlite3_int64)cutoff);
        while (sqlite3_step(st) == SQLITE_ROW) {
            out->total_samples++;
            if (sqlite3_column_type(st, 0) != SQLITE_NULL) {
                welford_push(&wt, sqlite3_column_double(st, 0));
            }
            if (sqlite3_column_type(st, 1) != SQLITE_NULL) {
                welford_push(&wh, (double)sqlite3_column_int(st, 1));
            }
            if (sqlite3_column_type(st, 2) != SQLITE_NULL) {
                welford_push(&ws, sqlite3_column_double(st, 2));
            }
        }
        sqlite3_finalize(st);
    }
    welford_finish(&wt, &out->tc);
    welford_finish(&wh, &out->hr);
    welford_finish(&ws, &out->spo2);

    /* Thống kê lỗi và hàng đợi đồng bộ */
    if (sqlite3_prepare_v2(db->conn,
            "SELECT COUNT(*) FROM error_log WHERE err_type = 'SEQ_GAP';",
            -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) out->seq_gaps = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
    }
    if (sqlite3_prepare_v2(db->conn,
            "SELECT COUNT(*) FROM error_log;",
            -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) out->total_errors = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
    }
    if (sqlite3_prepare_v2(db->conn,
            "SELECT COUNT(*) FROM measurements WHERE synced = 0;",
            -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) out->pending_sync = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
    }

    LeaveCriticalSection(&db->cs);
    return true;
}

int db_fetch_unsynced(db_store_t *db, db_point_t *out, int max_rows)
{
    if (!db || !db->conn || !out || max_rows <= 0) return 0;

    EnterCriticalSection(&db->cs);
    const char *sql =
        "SELECT id, recorded_at, epoch_sec, boot_id, seq, status, tc_temp, heart_rate, spo2 "
        "FROM measurements WHERE synced = 0 ORDER BY id ASC LIMIT ?;";
    sqlite3_stmt *st = NULL;
    int count = 0;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int(st, 1, max_rows);
        while (count < max_rows && sqlite3_step(st) == SQLITE_ROW) {
            read_point_row(st, &out[count]);
            count++;
        }
        sqlite3_finalize(st);
    }
    LeaveCriticalSection(&db->cs);
    return count;
}

bool db_mark_synced(db_store_t *db, const int64_t *ids, int count)
{
    if (!db || !db->conn || !ids || count <= 0) return false;

    EnterCriticalSection(&db->cs);
    char *errmsg = NULL;
    bool ok = true;
    sqlite3_exec(db->conn, "BEGIN IMMEDIATE;", NULL, NULL, &errmsg);
    if (errmsg) sqlite3_free(errmsg);

    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->conn,
            "UPDATE measurements SET synced = 1 WHERE id = ?;", -1, &st, NULL) == SQLITE_OK) {
        for (int i = 0; i < count; i++) {
            sqlite3_reset(st);
            sqlite3_bind_int64(st, 1, (sqlite3_int64)ids[i]);
            if (sqlite3_step(st) != SQLITE_DONE) {
                ok = false;
                break;
            }
        }
        sqlite3_finalize(st);
    } else {
        ok = false;
    }

    sqlite3_exec(db->conn, ok ? "COMMIT;" : "ROLLBACK;", NULL, NULL, &errmsg);
    if (errmsg) sqlite3_free(errmsg);
    LeaveCriticalSection(&db->cs);
    return ok;
}

int db_count_unsynced(db_store_t *db)
{
    if (!db || !db->conn) return 0;
    EnterCriticalSection(&db->cs);
    int n = 0;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->conn,
            "SELECT COUNT(*) FROM measurements WHERE synced = 0;",
            -1, &st, NULL) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) n = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
    }
    LeaveCriticalSection(&db->cs);
    return n;
}

bool db_export_csv(db_store_t *db, const char *csv_path, int minutes_back)
{
    if (!db || !db->conn || !csv_path) return false;

    FILE *fp = fopen(csv_path, "wb");
    if (!fp) return false;

    /* UTF-8 BOM để Excel hiển thị đúng tiếng Việt */
    const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
    fwrite(bom, 1, 3, fp);
    fprintf(fp, "id,recorded_at,boot_id,seq,uptime_ms,status,tc_temp_c,heart_rate_bpm,spo2_percent,synced\r\n");

    EnterCriticalSection(&db->cs);
    int64_t cutoff = cutoff_epoch(minutes_back);
    const char *sql = (cutoff > 0)
        ? "SELECT id, recorded_at, boot_id, seq, uptime_ms, status, tc_temp, heart_rate, spo2, synced "
          "FROM measurements WHERE epoch_sec >= ? ORDER BY id ASC;"
        : "SELECT id, recorded_at, boot_id, seq, uptime_ms, status, tc_temp, heart_rate, spo2, synced "
          "FROM measurements ORDER BY id ASC;";

    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db->conn, sql, -1, &st, NULL) == SQLITE_OK) {
        if (cutoff > 0) sqlite3_bind_int64(st, 1, (sqlite3_int64)cutoff);
        while (sqlite3_step(st) == SQLITE_ROW) {
            int64_t id = sqlite3_column_int64(st, 0);
            const unsigned char *rec = sqlite3_column_text(st, 1);
            int64_t boot_id = sqlite3_column_int64(st, 2);
            int64_t seq = sqlite3_column_int64(st, 3);
            int64_t up = sqlite3_column_int64(st, 4);
            int status = sqlite3_column_int(st, 5);
            int synced = sqlite3_column_int(st, 9);

            fprintf(fp, "%lld,%s,%lld,%lld,%lld,%d,",
                    (long long)id, rec ? (const char *)rec : "",
                    (long long)boot_id, (long long)seq, (long long)up, status);

            if (sqlite3_column_type(st, 6) != SQLITE_NULL) {
                fprintf(fp, "%.2f,", sqlite3_column_double(st, 6));
            } else {
                fprintf(fp, ",");
            }
            if (sqlite3_column_type(st, 7) != SQLITE_NULL) {
                fprintf(fp, "%d,", sqlite3_column_int(st, 7));
            } else {
                fprintf(fp, ",");
            }
            if (sqlite3_column_type(st, 8) != SQLITE_NULL) {
                fprintf(fp, "%.1f,", sqlite3_column_double(st, 8));
            } else {
                fprintf(fp, ",");
            }
            fprintf(fp, "%d\r\n", synced);
        }
        sqlite3_finalize(st);
    }
    LeaveCriticalSection(&db->cs);

    fclose(fp);
    return true;
}
