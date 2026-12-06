#ifndef HG_SETUP_UI_H
#define HG_SETUP_UI_H

#include "hg_config.h"
#include "hg_importer.h"
#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#define HG_SETUP_MAX_ENTRIES 256

typedef struct {
    char     name[128];
    bool     is_dir;
    bool     is_parent;
    bool     is_media;
    uint8_t  android_action; /* 0 = normal, 1 = SAF file picker, 2 = SAF folder picker */
    uint64_t size;
} HG_SetupDirEntry;

/* Actions returned by hg_setup_ui_handle_event */
#define HG_SETUP_ACT_NONE   0
#define HG_SETUP_ACT_LAUNCH 1
#define HG_SETUP_ACT_CANCEL 2

typedef struct HG_SetupUI HG_SetupUI;
typedef void (*HG_SetupPumpCb)(const HG_SetupUI *ui, const HG_Config *cfg, void *user);

#define HG_SETUP_LOG_LINES 4

struct HG_SetupUI {
    bool             active;
    bool             can_cancel;
    bool             has_valid_assets;
    bool             dirty_reload;
    bool             is_staging;
    bool             is_busy;
    bool             cache_erased;
    int              progress_base_pct;
    char             current_dir[512];
    HG_SetupDirEntry entries[HG_SETUP_MAX_ENTRIES];
    int              entry_count;
    int              scroll_top;
    int              selected_idx;
    int              hover_idx;
    int              hover_btn;
    int              progress_pct;
    char             status_msg[192];
    char             log_lines[HG_SETUP_LOG_LINES][96];
    int              log_count;
    HG_ImportResult  last_report;
    bool             has_import_result;
    bool             import_ok;
    HG_SetupPumpCb   pump_cb;
    void            *pump_user;
    uint64_t         last_pump_ms;
};

void hg_setup_ui_init(HG_SetupUI *ui, const HG_Config *cfg, bool can_cancel);
void hg_setup_ui_refresh_dir(HG_SetupUI *ui);
void hg_setup_ui_push_log(HG_SetupUI *ui, const HG_Config *cfg, int pct, const char *msg);
bool hg_setup_ui_clear_cache(HG_SetupUI *ui, HG_Config *cfg);
bool hg_setup_ui_import_path(HG_SetupUI *ui, HG_Config *cfg, const char *src_path);
int  hg_setup_ui_handle_event(HG_SetupUI *ui, HG_Config *cfg, const SDL_Event *ev, int mx640, int my512);
void hg_setup_ui_render(const HG_SetupUI *ui, const HG_Config *cfg, uint32_t *out_argb_640x512);

/* Render clean-room Play Store feature graphic & UI showcase screenshots (zero copyrighted assets) */
bool hg_setup_render_clean_store_assets(const char *out_dir);

#if defined(HG_PLATFORM_ANDROID)
void hg_android_open_document_picker(void);
void hg_android_open_folder_picker(void);
void hg_android_clear_staging_cache(void);
bool hg_android_poll_import_progress(int *out_pct, char *out_msg, size_t cap);
bool hg_android_poll_import_staged(char *out_dir, size_t out_cap);
bool hg_android_has_surface(void);
#endif

#endif /* HG_SETUP_UI_H */
