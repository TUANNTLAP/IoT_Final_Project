#ifndef PC_SUPABASE_WIN_H
#define PC_SUPABASE_WIN_H

#include "database.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <windows.h>

typedef struct {
    bool     configured;
    char     url[256];
    char     key[512];
    wchar_t  host[128];
    wchar_t  base_path[128];
    uint16_t port;
    bool     use_https;
} supabase_cfg_t;

bool supabase_load_env(supabase_cfg_t *cfg, const char *env_path);
bool supabase_probe(const supabase_cfg_t *cfg, char *err_buf, size_t err_cap);
bool supabase_upload_batch(const supabase_cfg_t *cfg, const db_point_t *rows,
                           int count, char *err_buf, size_t err_cap);

#endif
