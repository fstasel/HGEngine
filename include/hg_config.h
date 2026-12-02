#ifndef HG_CONFIG_H
#define HG_CONFIG_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    HG_PROFILE_AGA_CD32 = 0, /* Default 1st Release: 64-col viewports + lighting, 256-col HAM8 static/worldmap, ExtraSfx */
    HG_PROFILE_OCS_ECS  = 1, /* Classic WHDLoad/Floppy: 32-col viewports + horizontal sky splits, HAM6 worldmap, EHB static */
    HG_PROFILE_ENHANCED = 2  /* Future AI-Enhanced GFX/SFX pack with fallback to AGA/CD32 */
} HG_Profile;

typedef enum {
    HG_LANG_ENGLISH = 0,
    HG_LANG_FRENCH  = 1,
    HG_LANG_GERMAN  = 2,
    HG_LANG_ITALIAN = 3,
    HG_LANG_SPANISH = 4,
    HG_LANG_TURKISH = 5,
    HG_LANG_COUNT   = 6
} HG_Language;

typedef struct {
    HG_Profile  profile;
    HG_Language language;
    char        assets_root[512];
    char        whdload_root[512];
    char        enhanced_root[512];
    bool        headless;
    char        dump_png_path[512];
    int         window_scale;
    bool        fullscreen;     /* Desktop only: false = Windowed, true = Fullscreen Desktop */
    bool        aspect_full;    /* false = Original (4:3 / 5:4), true = Full window stretch */
    bool        large_viewport; /* true = 1 | 2;3;4 maximized left viewport + 3 right stacked viewports + bottom conversation bar */
    char        user_data_dir[512];
} HG_Config;

void hg_config_init_defaults(HG_Config *cfg);
void hg_get_config_file_path(char *out_path, size_t out_cap);
void hg_get_save_slot_path(int slot_idx, bool is_mp_slot, char *out_path, size_t out_cap);

#endif /* HG_CONFIG_H */
