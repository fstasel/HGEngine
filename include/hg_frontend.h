#ifndef HG_FRONTEND_H
#define HG_FRONTEND_H

#include "hg_config.h"
#include "hg_video.h"
#include "hg_text.h"
#include "hg_map3d.h"
#include "hg_intro.h"
#include "hg_net.h"
#include <SDL2/SDL.h>

typedef struct {
    uint8_t *phrasebook;     size_t phrasebook_sz;
    uint8_t *game_fast;      size_t game_fast_sz;
    uint8_t *game_chip;      size_t game_chip_sz;
    uint8_t *extra_sfx;      size_t extra_sfx_sz;
    uint8_t *misc_gfx;       size_t misc_gfx_sz;
    uint8_t *items_gfx;      size_t items_gfx_sz;
    uint8_t *all_char_fig[12]; size_t all_char_fig_sz[12];
    uint8_t *static_dat;     size_t static_dat_sz;
    uint8_t *static_pic;     size_t static_pic_sz;
    uint8_t *brief_pic[15];  size_t brief_pic_sz[15];
    uint8_t *static_mod[5];  size_t static_mod_sz[5];
    uint8_t *world_dat;      size_t world_dat_sz;
    uint8_t *world_map_pic;  size_t world_map_sz;
    uint32_t *world_map_argb;/* Pre-decoded 960x384 ARGB world map for silky-smooth 50Hz scrolling */
    uint8_t *locations_dat;  size_t locations_sz;
    uint8_t *chselect_dat;   size_t chselect_sz;
    uint8_t *characters_dat; size_t characters_sz;
    uint8_t *front_dat;      size_t front_dat_sz;
    uint8_t *front_fill_dat; size_t front_fill_sz;
    uint8_t *front_mesg_dat; size_t front_mesg_sz;
    uint8_t *death_dat;      size_t death_dat_sz;
    uint8_t *outro_dat;      size_t outro_dat_sz;
    HG_IntroState intro;

    /* Parsed runtime fonts */
    HG_Font  game_font;
    HG_Font  static_font;
    HG_Font  worldmap_font;
    HG_Font  front_font_s;
    HG_Font  lace_fontb;
    HG_Font  outro_font;

    /* Language-specific buffers & pointer to active 12x272 character bio table */
    uint8_t *game_foreign_font_dat; size_t game_foreign_font_sz;
    uint8_t *front_small_mesg_dat;  size_t front_small_mesg_sz;
    uint8_t *characters_tur_dat;    size_t characters_tur_sz;
    const uint8_t *active_characters_dat;
    int      active_lang;
    bool     is_ocs;
} HG_DemoAssets;

void refresh_worldmap_markers(HG_DemoAssets *a, const uint8_t completed_locns[32]);
void apply_language_assets(const HG_Config *cfg, HG_DemoAssets *a, HG_MapWorld *w);
bool load_demo_assets(const HG_Config *cfg, HG_DemoAssets *a);
void free_demo_assets(HG_DemoAssets *a);

void render_scene_static_briefing(HG_DemoAssets *a, int locn_idx, uint32_t *out_argb_640x442);
int  worldmap_hit_location(const HG_DemoAssets *a, int cur_x, int cur_y);
int  worldmap_hit_location_touch(const HG_DemoAssets *a, int cur_x, int cur_y, int *out_snap_x, int *out_snap_y);
bool worldmap_is_valid_choice(const HG_DemoAssets *a, int current_loc, int target_loc);
void blit_game_mouse_sprite(uint32_t *fb, int fb_w, int fb_h,
                            const uint8_t *game_chip, size_t game_chip_sz,
                            int spr_idx, int cx, int cy, int scale);
void render_scene_worldmap(HG_DemoAssets *a, int wm_cam_x, int wm_cam_y,
                           int wm_cur_x, int wm_cur_y, int hovered_locn,
                           int active_locn, const uint8_t completed_locns[32],
                           int wm_prompt_locn, int tick,
                           uint32_t *out_argb_640x424);
void render_scene_chselect(HG_DemoAssets *a, int chselect_x, const int squad_ids[4], int squad_count,
                           int num_players, const HG_NetState *net, uint32_t *out_argb_640x436);
int  frontend_submenu_count(int front_submenu);
void render_scene_frontend_menu_wipe(HG_DemoAssets *a, int front_submenu, int menu_choice,
                                     int menu_wipe_y, uint32_t *out_argb_640x420);
void render_scene_frontend_menu_ex(HG_DemoAssets *a, int front_submenu, int menu_choice, uint32_t *out_argb_640x420);
void render_scene_frontend_menu(HG_DemoAssets *a, int menu_choice, uint32_t *out_argb_640x420);
void render_scene_death_sequence(const HG_DemoAssets *a, uint32_t *out_argb_640x424);
void render_scene_end_sequence(const HG_DemoAssets *a, int outro_char, uint32_t *out_argb_640x424);

void gather_squad_figs(const HG_DemoAssets *a, const int squad_ids[4],
                       uint8_t *out_figs[4], size_t out_sz[4]);
void sync_scene_audio(int scene, int locn_idx, const HG_DemoAssets *a, HG_MapWorld *w);
void play_menu_nav_sfx(void);
void push_map_welcome_msg(const HG_MapWorld *w, HG_ScrollyState *scrolly);
int  resolve_last_completed_locn(const HG_DemoAssets *a, const HG_MapWorld *w, int cur_locn, int last_locn);
void sync_worldmap_pos_to_locn(const HG_DemoAssets *a, int locn,
                               int *wm_locn, int *wm_last_locn, int *wm_prompt_locn,
                               int *wm_cur_x, int *wm_cur_y, int *wm_cam_x, int *wm_cam_y);
void sync_worldmap_after_load(const HG_DemoAssets *a, const HG_MapWorld *w, int loaded_locn,
                              int *wm_locn, int *wm_last_locn, int *wm_prompt_locn,
                              int *wm_cur_x, int *wm_cur_y, int *wm_cam_x, int *wm_cam_y);
void reset_new_campaign_worldmap(HG_DemoAssets *a, HG_MapWorld *w, int *locn_idx,
                                 int *wm_locn, int *wm_last_locn, int *wm_prompt_locn,
                                 int *wm_cur_x, int *wm_cur_y, int *wm_cam_x, int *wm_cam_y);

#endif /* HG_FRONTEND_H */
