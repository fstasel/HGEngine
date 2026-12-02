#ifndef HG_IMPORTER_H
#define HG_IMPORTER_H

#include "hg_config.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    bool       success;
    bool       complete;
    bool       partial_needed;
    HG_Profile detected_profile;
    int        files_imported;
    int        maps_count;
    int        sources_scanned;
    bool       has_tables;
    char       status_msg[256];
} HG_ImportResult;

typedef void (*HG_ImportProgressCb)(int pct_0_100, const char *stage, void *user);

/* Returns default writable imported_assets directory inside user_data_dir */
void hg_importer_get_default_dir(const HG_Config *cfg, char *out_dir, size_t out_cap);

/* Check whether assets_dir contains a complete valid imported asset set and detect its profile */
bool hg_importer_has_valid_assets(const char *assets_dir, HG_Profile *out_profile);

/* Erase all imported asset files/tables inside dest_assets_dir cleanly */
bool hg_importer_clear_assets(const char *dest_assets_dir);

/* Auto-detect & import game data from 1 or more paths (ISO, BIN, LHA, ZIP, ADFs, or folders).
 * Automatically prioritizes AGA/CD32 over OCS/ECS when both are available. */
bool hg_importer_import_paths(const char *const *paths, int num_paths,
                              const char *dest_assets_dir,
                              HG_ImportProgressCb progress_cb, void *progress_user,
                              HG_ImportResult *out_res);

/* Scan executable adjacent ./gamedata directory if no imported_assets exist yet */
bool hg_importer_try_auto_nearby(HG_Config *cfg);

#endif /* HG_IMPORTER_H */
