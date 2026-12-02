#ifndef HG_VIEWPORT_H
#define HG_VIEWPORT_H

#include "hg_config.h"
#include "hg_map3d.h"
#include "hg_net.h"
#include "hg_text.h"
#include <SDL2/SDL.h>

#define HG_LV_ANIM_TICKS 8

#define HG_TOUCH_TOP_NONE      0
#define HG_TOUCH_TOP_OPTIONS   1
#define HG_TOUCH_TOP_QUICKSAVE 2
#define HG_TOUCH_TOP_QUICKLOAD 3

typedef struct {
    bool initialized;
    int  cur_main_p;
    int  cur_sw, cur_sh;
    int  anim_tick; /* 0 = idle, 1..HG_LV_ANIM_TICKS = animating */
    int  from_x[4], from_y[4], from_w[4], from_h[4];
    int  to_x[4],   to_y[4],   to_w[4],   to_h[4];
} HG_LargeViewAnim;

void apply_aspect_ratio(SDL_Renderer *ren, bool aspect_full);
void map_mouse_to_640x512(SDL_Renderer *ren, bool aspect_full, int raw_x, int raw_y, int *out_x, int *out_y);
void render_tex_present(SDL_Renderer *ren, bool aspect_full, SDL_Texture *tex, int logical_h);

void hg_viewport_set_touch_bar(bool active, bool allow_quicksave, int lang);
void hg_viewport_set_touch_bar_hold(int hold_btn, int hold_permille);
int  hit_test_game_touch_top_bar(int mx_640, int my_512);
void hg_draw_touch_top_bar(uint32_t *fb_640x512, const HG_Font *font, const uint8_t *phrasebook);
void render_game_touch_4view(const HG_MapWorld *w, const HG_Font *font, const uint8_t *phrasebook,
                             const uint32_t *fb_game_320x256, uint32_t *out_argb_640x512);
void hg_draw_touch_back_badge(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                              const HG_Font *font, const uint8_t *phrasebook, int lang);

bool is_large_viewport_active(const HG_Config *cfg, const HG_MapWorld *w, const HG_NetState *net);
int  get_large_viewport_main_char(const HG_MapWorld *w, const HG_NetState *net);
void update_large_viewport_anim(SDL_Renderer *ren, bool aspect_full,
                                HG_LargeViewAnim *anim, const HG_MapWorld *w, const HG_NetState *net, bool step_tick);
void render_game_large_viewport(SDL_Renderer *ren, bool aspect_full,
                                const HG_MapWorld *w, const HG_NetState *net,
                                const HG_LargeViewAnim *anim,
                                const uint32_t *fb_game_320x256, uint32_t *out_argb_640x512);
int  hit_test_large_viewport_small_slot(SDL_Renderer *ren, bool aspect_full,
                                        const HG_MapWorld *w, const HG_NetState *net,
                                        int mx_640, int my_512);
void map_game_mouse_coords(SDL_Renderer *ren, const HG_Config *cfg, const HG_MapWorld *w, const HG_NetState *net,
                           int mx_640, int my_512, int *out_sx320, int *out_sy256);

#endif /* HG_VIEWPORT_H */
