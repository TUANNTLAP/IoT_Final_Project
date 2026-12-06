#include "database.h"
#include "protocol.h"
#include "supabase_win.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void test_protocol_frames(void)
{
    char buf[128];

    assert(proto_build_frame(buf, sizeof(buf), "PING") > 0);
    assert(strcmp(buf, "$PING*10\r\n") == 0);

    assert(proto_build_frame(buf, sizeof(buf), "GET,CFG") > 0);
    assert(strcmp(buf, "$GET,CFG*38\r\n") == 0);

    assert(proto_build_frame(buf, sizeof(buf), "SET,PERIOD,1000") > 0);
    assert(strcmp(buf, "$SET,PERIOD,1000*46\r\n") == 0);

    assert(proto_build_frame(buf, sizeof(buf), "SET,DEFAULT") > 0);
    assert(strcmp(buf, "$SET,DEFAULT*25\r\n") == 0);

    proto_msg_t msg;
    assert(proto_parse_line("[I] MAX30102: san sang", &msg) == PROTO_IGNORED);
    assert(proto_parse_line("$DATA,3,1,1001,11,2875,72,975*08", &msg) == PROTO_OK);
    assert(msg.type == MSG_DATA);
    assert(msg.u.data.boot_id == 3);
    assert(msg.u.data.seq == 1);
    assert(msg.u.data.uptime_ms == 1001);
    assert(msg.u.data.status == 11);
    assert(msg.u.data.has_tc && fabs(msg.u.data.tc_temp - 28.75) < 0.001);
    assert(msg.u.data.has_hr && msg.u.data.hr_bpm == 72);
    assert(msg.u.data.has_spo2 && fabs(msg.u.data.spo2 - 97.5) < 0.001);
    assert(proto_validate_sample(&msg.u.data));

    /* Test NA values */
    char na_body[] = "DATA,12,5,5068,44,NA,NA,NA";
    proto_build_frame(buf, sizeof(buf), na_body);
    assert(proto_parse_line(buf, &msg) == PROTO_OK);
    assert(msg.type == MSG_DATA);
    assert(!msg.u.data.has_tc && !msg.u.data.has_hr && !msg.u.data.has_spo2);

    /* Test CFG, BOOT, ACK, NAK, BADCS, BADFMT */
    proto_build_frame(buf, sizeof(buf), "CFG,1000,500,2,4,3");
    assert(proto_parse_line(buf, &msg) == PROTO_OK && msg.type == MSG_CFG);
    assert(msg.u.cfg.period_ms == 1000 && msg.u.cfg.adv_ms == 500 &&
           msg.u.cfg.filter == 2 && msg.u.cfg.window == 4 && msg.u.cfg.mask == 3);

    proto_build_frame(buf, sizeof(buf), "BOOT,12,2.0");
    assert(proto_parse_line(buf, &msg) == PROTO_OK && msg.type == MSG_BOOT);
    assert(msg.u.boot.boot_id == 12 && strcmp(msg.u.boot.fw, "2.0") == 0);

    proto_build_frame(buf, sizeof(buf), "ACK,PERIOD,1000");
    assert(proto_parse_line(buf, &msg) == PROTO_OK && msg.type == MSG_ACK);
    assert(strcmp(msg.u.ack.name, "PERIOD") == 0 && msg.u.ack.value == 1000);

    proto_build_frame(buf, sizeof(buf), "NAK,ADV,RANGE");
    assert(proto_parse_line(buf, &msg) == PROTO_OK && msg.type == MSG_NAK);
    assert(strcmp(msg.u.nak.name, "ADV") == 0 && strcmp(msg.u.nak.reason, "RANGE") == 0);

    assert(proto_parse_line("$DATA,3,1,1001,11,2875,72,975*FF", &msg) == PROTO_ERR_BADCS);
    assert(proto_parse_line("$DATA,3,1", &msg) == PROTO_ERR_BADFMT);

    printf("[PASS] test_protocol_frames\n");
}

static void test_database_and_analytics(void)
{
    const char *db_path = "test_temp_iot.db";
    const char *csv_path = "test_temp_export.csv";
    remove(db_path);
    remove(csv_path);

    db_store_t db;
    assert(db_open(&db, db_path));

    int64_t now = (int64_t)time(NULL);
    proto_data_t d1 = { .boot_id = 1, .seq = 1, .uptime_ms = 1000, .status = 11,
                        .has_tc = true, .tc_temp = 28.00, .has_hr = true, .hr_bpm = 70,
                        .has_spo2 = true, .spo2 = 98.0 };
    proto_data_t d2 = { .boot_id = 1, .seq = 2, .uptime_ms = 2000, .status = 11,
                        .has_tc = true, .tc_temp = 32.00, .has_hr = true, .hr_bpm = 80,
                        .has_spo2 = false, .spo2 = 0.0 };

    assert(db_insert_measurement(&db, &d1, "2026-12-06T04:00:00Z", now - 10) == DB_INSERT_OK);
    assert(db_insert_measurement(&db, &d1, "2026-12-06T04:00:00Z", now - 10) == DB_INSERT_DUPLICATE);
    assert(db_insert_measurement(&db, &d2, "2026-12-06T04:00:01Z", now - 5) == DB_INSERT_OK);

    db_log_config(&db, "2026-12-06T04:00:02Z", "PERIOD", "1000", "ACK");
    db_log_error(&db, "2026-12-06T04:00:03Z", "SEQ_GAP", "test");

    db_point_t hist[10];
    int n = db_query_history(&db, 15, hist, 10);
    assert(n == 2);
    assert(hist[0].seq == 1 && hist[1].seq == 2);

    db_analytics_t ana;
    assert(db_query_analytics(&db, 15, &ana));
    assert(ana.total_samples == 2);
    assert(ana.tc.count == 2 && fabs(ana.tc.min_val - 28.0) < 0.001 &&
           fabs(ana.tc.max_val - 32.0) < 0.001 && fabs(ana.tc.avg_val - 30.0) < 0.001);
    assert(ana.hr.count == 2 && fabs(ana.hr.avg_val - 75.0) < 0.001);
    assert(ana.spo2.count == 1 && fabs(ana.spo2.avg_val - 98.0) < 0.001);
    assert(ana.seq_gaps == 1 && ana.total_errors == 1 && ana.pending_sync == 2);

    db_point_t unsynced[10];
    assert(db_fetch_unsynced(&db, unsynced, 10) == 2);
    int64_t ids[2] = { unsynced[0].id, unsynced[1].id };
    assert(db_mark_synced(&db, ids, 2));
    assert(db_count_unsynced(&db) == 0);

    assert(db_export_csv(&db, csv_path, 15));
    FILE *fp = fopen(csv_path, "rb");
    assert(fp != NULL);
    fclose(fp);

    db_close(&db);
    remove(db_path);
    remove("test_temp_iot.db-wal");
    remove("test_temp_iot.db-shm");
    remove(csv_path);

    printf("[PASS] test_database_and_analytics\n");
}

static void test_supabase_probe(void)
{
    supabase_cfg_t cfg;
    if (!supabase_load_env(&cfg, ".env")) {
        printf("[SKIP] test_supabase_probe (.env not configured)\n");
        return;
    }
    char err[192];
    bool ok = supabase_probe(&cfg, err, sizeof(err));
    if (!ok) {
        printf("[FAIL] test_supabase_probe: %s\n", err);
    }
    assert(ok);
    printf("[PASS] test_supabase_probe (WinHTTP -> Supabase OK)\n");
}

int main(void)
{
    test_protocol_frames();
    test_database_and_analytics();
    test_supabase_probe();
    printf("ALL_TESTS_PASSED\n");
    return 0;
}
