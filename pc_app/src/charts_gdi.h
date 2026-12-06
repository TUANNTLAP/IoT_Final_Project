#ifndef PC_CHARTS_GDI_H
#define PC_CHARTS_GDI_H

#include "database.h"
#include "protocol.h"

#include <stdbool.h>
#include <windows.h>

typedef struct {
    bool         has_sample;
    proto_data_t latest;
    char         last_time_str[16];
    int          minutes_back;
    int          point_count;
    const db_point_t *points;
    db_analytics_t analytics;
    bool         supabase_configured;
    bool         supabase_online;
} gdi_view_state_t;

void gdi_render_kpi(HDC hdc, RECT rect, const gdi_view_state_t *st);
void gdi_render_charts_and_analytics(HDC hdc, RECT rect, const gdi_view_state_t *st);

#endif
