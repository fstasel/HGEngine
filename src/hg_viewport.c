#include "hg_viewport.h"
#include "hg_video.h"
#include "hg_endian.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool g_touch_bar_active    = false;
static bool g_touch_bar_quicksave = true;
static int  g_touch_hold_btn      = HG_TOUCH_TOP_NONE;
static int  g_touch_hold_permille = 0;

void hg_viewport_set_touch_bar(bool active, bool allow_quicksave, int lang) {
    (void)lang;
    g_touch_bar_active    = active;
    g_touch_bar_quicksave = allow_quicksave;
    if (!active || !allow_quicksave) {
        g_touch_hold_btn      = HG_TOUCH_TOP_NONE;
        g_touch_hold_permille = 0;
    }
}

void hg_viewport_set_touch_bar_hold(int hold_btn, int hold_permille) {
    g_touch_hold_btn      = hold_btn;
    g_touch_hold_permille = (hold_permille < 0) ? 0 : ((hold_permille > 1000) ? 1000 : hold_permille);
}

int hit_test_game_touch_top_bar(int mx_640, int my_512) {
    if (!g_touch_bar_active) return HG_TOUCH_TOP_NONE;
    if (my_512 < 0 || my_512 >= 30) return HG_TOUCH_TOP_NONE;
    if (mx_640 >= 0 && mx_640 <= 64) return HG_TOUCH_TOP_OPTIONS;
    if (g_touch_bar_quicksave) {
        if (mx_640 >= 534 && mx_640 < 586)  return HG_TOUCH_TOP_QUICKSAVE;
        if (mx_640 >= 586 && mx_640 <= 640) return HG_TOUCH_TOP_QUICKLOAD;
    }
    return HG_TOUCH_TOP_NONE;
}

/* Crisp 16x16 pixel-art HUD symbol icons (Settings Gear, Quick Save Disk+DownArrow, Quick Load Folder+UpArrow, Back Arrow) */
static const uint16_t k_sym_gear[16] = {
    0x0180, /* .......##....... */
    0x1998, /* ...##..##..##... */
    0x3FFE, /* ..############.. */
    0x3E7C, /* ..#####..#####.. */
    0x1C38, /* ...###....###... */
    0x781E, /* .####......####. */
    0xF00F, /* ####........#### */
    0xF00F, /* ####........#### */
    0xF00F, /* ####........#### */
    0xF00F, /* ####........#### */
    0x781E, /* .####......####. */
    0x1C38, /* ...###....###... */
    0x3E7C, /* ..#####..#####.. */
    0x3FFE, /* ..############.. */
    0x1998, /* ...##..##..##... */
    0x0180  /* .......##....... */
};

/* Quick Save symbol: Floppy Disk with Downward Save Arrow into slot */
static const uint16_t k_sym_quicksave[16] = {
    0x7FF8, /* .############... */
    0x618C, /* .##....##....##. */
    0x618E, /* .##....##....### */
    0x618F, /* .##....##...#### */
    0x67EF, /* .##..######.#### */
    0x63CF, /* .##...####..#### */
    0x618F, /* .##....##...#### */
    0x600F, /* .##.........#### */
    0x7FFF, /* .############### */
    0x781F, /* .####......##### */
    0x7BDF, /* .####.####.##### */
    0x781F, /* .####......##### */
    0x7BDF, /* .####.####.##### */
    0x781F, /* .####......##### */
    0x7FFF, /* .############### */
    0x0000  /* ................ */
};

/* Quick Load symbol: Open Disk/Folder Tray with Bold Upward Load Arrow */
static const uint16_t k_sym_quickload[16] = {
    0x0180, /* .......##....... */
    0x03C0, /* ......####...... */
    0x07E0, /* .....######..... */
    0x0FF0, /* ....########.... */
    0x0180, /* .......##....... */
    0x0180, /* .......##....... */
    0x0180, /* .......##....... */
    0x799E, /* .####..##..####. */
    0x6186, /* .##....##....##. */
    0x6006, /* .##..........##. */
    0x67E6, /* .##..######..##. */
    0x6006, /* .##..........##. */
    0x7FFE, /* .##############. */
    0x7FFE, /* .##############. */
    0x3FFC, /* ..############.. */
    0x0000  /* ................ */
};

static const uint16_t k_sym_back[16] = {
    0x0000, /* ................ */
    0x0180, /* .......##....... */
    0x0380, /* ......###....... */
    0x0780, /* .....####....... */
    0x0F00, /* ....####........ */
    0x1FFF, /* ...############# */
    0x3FFF, /* ..############## */
    0x7FFF, /* .############### */
    0x7FFF, /* .############### */
    0x3FFF, /* ..############## */
    0x1FFF, /* ...############# */
    0x0F00, /* ....####........ */
    0x0780, /* .....####....... */
    0x0380, /* ......###....... */
    0x0180, /* .......##....... */
    0x0000  /* ................ */
};

static void draw_symbol_badge(uint32_t *fb, int fb_w, int fb_h,
                              int bx, int by, int bw, int bh, const uint16_t sym16[16]) {
    if (!fb || !sym16) return;
    for (int y = by; y < by + bh; y++) {
        if (y < 0 || y >= fb_h) continue;
        uint32_t *row = fb + y * fb_w;
        for (int x = bx; x < bx + bw; x++) {
            if (x < 0 || x >= fb_w) continue;
            bool top = (y == by || y == by + 1), bot = (y == by + bh - 1 || y == by + bh - 2);
            bool lft = (x == bx || x == bx + 1), rgt = (x == bx + bw - 1 || x == bx + bw - 2);
            if ((y == by) || (x == bx))                     row[x] = 0xFF88BBC8U;
            else if ((y == by + bh - 1) || (x == bx + bw - 1)) row[x] = 0xFF101C22U;
            else if (top || lft)                            row[x] = 0xFF558896U;
            else if (bot || rgt)                            row[x] = 0xFF182A34U;
            else                                            row[x] = 0xFF223A46U;
        }
    }
    int ix = bx + (bw - 16) / 2;
    int iy = by + (bh - 16) / 2;
    for (int r = 0; r < 16; r++) {
        uint16_t bits = sym16[r];
        if (!bits) continue;
        int py = iy + r;
        if (py < 0 || py >= fb_h) continue;
        for (int c = 0; c < 16; c++) {
            if ((bits >> (15 - c)) & 1U) {
                int px = ix + c;
                if (px + 1 >= 0 && px + 1 < fb_w && py + 1 < fb_h) {
                    fb[(py + 1) * fb_w + (px + 1)] = 0xFF0A1418U;
                }
                if (px >= 0 && px < fb_w) {
                    fb[py * fb_w + px] = 0xFFE6FFF6U;
                }
            }
        }
    }
}

static void draw_badge_progress_outline(uint32_t *fb, int fb_w, int fb_h,
                                        int bx, int by, int bw, int bh,
                                        int permille, uint32_t prog_col) {
    if (!fb || permille <= 0) return;
    /* Outer ring (x0..x1, y0..y1) is (bw+2) x (bh+2), 2px thick inward onto the badge border */
    int x0 = bx - 1, y0 = by - 1;
    int x1 = bx + bw, y1 = by + bh;
    int w_steps = x1 - x0; /* 43 */
    int h_steps = y1 - y0; /* 23 */
    int perim   = 2 * w_steps + 2 * h_steps; /* 132 clockwise steps */
    int filled  = (permille * perim + 999) / 1000;
    if (filled > perim) filled = perim;

    int start_top = w_steps / 2; /* Start at top-center and sweep clockwise */
    for (int s = 0; s < perim; s++) {
        int idx = (start_top + s) % perim;
        int ox = 0, oy = 0, ix = 0, iy = 0;
        if (idx < w_steps) {
            /* Top edge: left -> right */
            ox = x0 + idx; oy = y0;
            ix = ox;       iy = y0 + 1;
        } else if (idx < w_steps + h_steps) {
            /* Right edge: top -> bottom */
            int k = idx - w_steps;
            ox = x1;     oy = y0 + k;
            ix = x1 - 1; iy = oy;
        } else if (idx < 2 * w_steps + h_steps) {
            /* Bottom edge: right -> left */
            int k = idx - (w_steps + h_steps);
            ox = x1 - k; oy = y1;
            ix = ox;     iy = y1 - 1;
        } else {
            /* Left edge: bottom -> top */
            int k = idx - (2 * w_steps + h_steps);
            ox = x0;     oy = y1 - k;
            ix = x0 + 1; iy = oy;
        }
        uint32_t col = (s < filled) ? prog_col : 0xFF14242CU;
        if (ox >= 0 && ox < fb_w && oy >= 0 && oy < fb_h) fb[oy * fb_w + ox] = col;
        if (s < filled && ix >= 0 && ix < fb_w && iy >= 0 && iy < fb_h) fb[iy * fb_w + ix] = col;
    }
}

void hg_draw_touch_top_bar(uint32_t *fb_640x512, const HG_Font *font, const uint8_t *phrasebook) {
    (void)font; (void)phrasebook;
    if (!g_touch_bar_active || !fb_640x512) return;
    draw_symbol_badge(fb_640x512, 640, 512,   8, 2, 42, 22, k_sym_gear);
    if (g_touch_bar_quicksave) {
        draw_symbol_badge(fb_640x512, 640, 512, 538, 2, 42, 22, k_sym_quicksave);
        draw_symbol_badge(fb_640x512, 640, 512, 590, 2, 42, 22, k_sym_quickload);
        if (g_touch_hold_btn == HG_TOUCH_TOP_QUICKSAVE && g_touch_hold_permille > 0) {
            draw_badge_progress_outline(fb_640x512, 640, 512, 538, 2, 42, 22, g_touch_hold_permille, 0xFF55FF88U);
        } else if (g_touch_hold_btn == HG_TOUCH_TOP_QUICKLOAD && g_touch_hold_permille > 0) {
            draw_badge_progress_outline(fb_640x512, 640, 512, 590, 2, 42, 22, g_touch_hold_permille, 0xFF55DDFFU);
        }
    }
}

void hg_draw_touch_back_badge(uint32_t *fb, int fb_w, int fb_h, int x, int y,
                              const HG_Font *font, const uint8_t *phrasebook, int lang) {
    (void)font; (void)phrasebook; (void)lang;
    if (!fb) return;
    draw_symbol_badge(fb, fb_w, fb_h, x, y, 42, 22, k_sym_back);
}

void apply_aspect_ratio(SDL_Renderer *ren, bool aspect_full) {
    if (!ren) return;
    static SDL_Renderer *s_last_ren = NULL;
    static int s_last_full = -1;
    int want = aspect_full ? 1 : 0;
    if (ren == s_last_ren && want == s_last_full) return;
    s_last_ren  = ren;
    s_last_full = want;
    if (aspect_full) {
        SDL_RenderSetLogicalSize(ren, 0, 0);
    } else {
        SDL_RenderSetLogicalSize(ren, 640, 512);
    }
}

void map_mouse_to_640x512(SDL_Renderer *ren, bool aspect_full, int raw_x, int raw_y, int *out_x, int *out_y) {
    if (!aspect_full || !ren) {
        *out_x = raw_x;
        *out_y = raw_y;
        return;
    }
    int rw = 640, rh = 512;
    SDL_GetRendererOutputSize(ren, &rw, &rh);
    if (rw <= 0) rw = 640;
    if (rh <= 0) rh = 512;
    *out_x = (raw_x * 640) / rw;
    *out_y = (raw_y * 512) / rh;
}

void render_tex_present(SDL_Renderer *ren, bool aspect_full, SDL_Texture *tex, int logical_h) {
    if (aspect_full) {
        int rw = 640, rh = 512;
        SDL_GetRendererOutputSize(ren, &rw, &rh);
        SDL_Rect dst = {0, 0, rw, rh};
        SDL_RenderCopy(ren, tex, NULL, &dst);
    } else {
        SDL_Rect dst = {0, (512 - logical_h) / 2, 640, logical_h};
        SDL_RenderCopy(ren, tex, NULL, &dst);
    }
}

/* Large Viewport Layout (exact 160:103 aspect ratio for all viewports, small viewports total height == large viewport height,
 * maximized together as a unified 640x309 block!) when cfg.large_viewport && (1P or Online MP):
 *   - Selected / owned character's viewport is scaled 3x on the left keeping exact 160:103 aspect ratio:
 *     x = 0..479, y = 92..400 (480x309, ratio 480/309 = 160/103 = 1.5534 exact!)
 *   - The other 3 characters' viewports are stacked vertically on the right at 1x keeping exact 160:103 aspect ratio,
 *     with their total height (3 * 103 = 309) exactly matching the 309px height of the large viewport:
 *     x = 480..639 (160x103 each at y = 92..194, y = 195..297, y = 298..400; in 3P mode with 2 small viewports, centered at y = 143, 246)
 *   - Uses Edge-Preserving 2xEPX / Scale2x + Sub-Pixel Anti-Aliased Resampling (blit_scaled_rect_epx_smooth)
 *     so the 3x large viewport has zero jagged diagonal stair-stepping while keeping HUD & walls razor-sharp!
 *   - Conversation bar (scrolly) is placed at the very bottom: x = 0..639, y = 492..511 (640x20),
 *     with the Short Action time counter (digits_bob) drawn LAST on top at x = 296..327, y = 484..511!
 */

/* Compute display-aware Large Viewport geometry in 640x512 buffer space so that on the physical screen
 * (whether Aspect Ratio is Full on e.g. 1280x800 / 1920x1080 or Original 640x512), every viewport maintains
 * its exact 160:103 physical aspect ratio, the 3 small viewports' total height equals the large viewport's
 * height (3 * sh), the combined (4 * sw) x (3 * sh) block is maximized together, and the Conversation Bar
 * (scrolly, 20px tall) sits directly below the bottom border of the game-field! */
static void compute_large_viewport_geom(SDL_Renderer *ren, bool aspect_full,
                                        int *out_x0, int *out_y0, int *out_sw, int *out_sh) {
    int rw = 640, rh = 512;
    if (aspect_full && ren) {
        SDL_GetRendererOutputSize(ren, &rw, &rh);
        if (rw <= 0) rw = 640;
        if (rh <= 0) rh = 512;
    }
    const int top_rsv = g_touch_bar_active ? 28 : 2;
    const int avail_w = 640;
    const int avail_h = 512 - top_rsv - 24; /* Leave room for top bar/bezel + 2px bottom bezel + 20px scrolly + 2px bottom bezel */
    int sw = avail_w / 4;    /* 160 */
    int sh = (103 * rw * 4 + (5 * rh) / 2) / (5 * rh);
    if (sh < 60) sh = 60;
    if (3 * sh > avail_h) {
        sh = avail_h / 3;
        sw = (sh * 200 * rh + (103 * rw) / 2) / (103 * rw);
        if (sw < 60) sw = 60;
        if (4 * sw > avail_w) sw = avail_w / 4;
    }
    *out_x0 = (avail_w - 4 * sw) / 2;
    /* Center the combined (3 * sh game-field + 2px bezel + 20px scrolly) vertically below top_rsv */
    *out_y0 = top_rsv + ((512 - top_rsv) - (3 * sh + 22)) / 2;
    if (*out_y0 < top_rsv) *out_y0 = top_rsv;
    *out_sw = sw;
    *out_sh = sh;
}

static void compute_large_viewport_targets(SDL_Renderer *ren, bool aspect_full, int main_p, int max_p,
                                           int out_x[4], int out_y[4], int out_w[4], int out_h[4]) {
    int bx0 = 0, by0 = 92, sw = 160, sh = 103;
    compute_large_viewport_geom(ren, aspect_full, &bx0, &by0, &sw, &sh);
    int lw = 3 * sw, lh = 3 * sh;
    int sx0 = bx0 + lw;
    int stack_slot = 0;
    int small_top = (max_p == 3) ? (by0 + sh / 2) : by0;
    for (int p = 0; p < 4; p++) {
        if (p >= max_p) {
            out_x[p] = sx0; out_y[p] = by0 + 2 * sh; out_w[p] = 0; out_h[p] = 0;
            continue;
        }
        if (p == main_p) {
            out_x[p] = bx0; out_y[p] = by0; out_w[p] = lw; out_h[p] = lh;
        } else {
            out_x[p] = sx0; out_y[p] = small_top + stack_slot * sh; out_w[p] = sw; out_h[p] = sh;
            stack_slot++;
        }
    }
}

static void eval_large_viewport_rects(SDL_Renderer *ren, bool aspect_full,
                                      const HG_LargeViewAnim *anim, int main_p, int max_p,
                                      int cur_x[4], int cur_y[4], int cur_w[4], int cur_h[4]) {
    if (!anim || !anim->initialized || anim->anim_tick <= 0) {
        compute_large_viewport_targets(ren, aspect_full, main_p, max_p, cur_x, cur_y, cur_w, cur_h);
        return;
    }
    /* Smooth quadratic ease-out parameter u in [0..256] as anim_tick steps from HG_LV_ANIM_TICKS down to 1 */
    int done = HG_LV_ANIM_TICKS - anim->anim_tick + 1;
    if (done < 0) done = 0;
    if (done > HG_LV_ANIM_TICKS) done = HG_LV_ANIM_TICKS;
    int rem = HG_LV_ANIM_TICKS - done;
    int u256 = 256 - (rem * rem * 256) / (HG_LV_ANIM_TICKS * HG_LV_ANIM_TICKS);
    for (int p = 0; p < 4; p++) {
        cur_x[p] = anim->from_x[p] + ((anim->to_x[p] - anim->from_x[p]) * u256) / 256;
        cur_y[p] = anim->from_y[p] + ((anim->to_y[p] - anim->from_y[p]) * u256) / 256;
        cur_w[p] = anim->from_w[p] + ((anim->to_w[p] - anim->from_w[p]) * u256) / 256;
        cur_h[p] = anim->from_h[p] + ((anim->to_h[p] - anim->from_h[p]) * u256) / 256;
    }
}

bool is_large_viewport_active(const HG_Config *cfg, const HG_MapWorld *w, const HG_NetState *net) {
    if (!cfg || !w || !cfg->large_viewport) return false;
    return (w->num_players <= 1) || (net && net->active);
}

int get_large_viewport_main_char(const HG_MapWorld *w, const HG_NetState *net) {
    if (net && net->active) {
        if (net->num_players == 1) {
            int ap = w ? w->active_player : 0;
            return (ap >= 0 && ap < 4) ? ap : 0;
        } else if (net->num_players == 2) {
            if (net->local_slot == 0) return (w && w->active_player  == 1) ? 1 : 0;
            else                      return (w && w->active_player2 == 3) ? 3 : 2;
        }
        int s = net->local_slot;
        if (s >= 0 && s < 4) return s;
    }
    int ap = w ? w->active_player : 0;
    return (ap >= 0 && ap < 4) ? ap : 0;
}

void update_large_viewport_anim(SDL_Renderer *ren, bool aspect_full,
                                       HG_LargeViewAnim *anim, const HG_MapWorld *w, const HG_NetState *net, bool step_tick) {
    if (!anim || !w) return;
    int main_p = get_large_viewport_main_char(w, net);
    int max_p  = (w->num_players == 3) ? 3 : 4;
    int bx0 = 0, by0 = 92, sw = 160, sh = 103;
    compute_large_viewport_geom(ren, aspect_full, &bx0, &by0, &sw, &sh);
    if (!anim->initialized || anim->cur_sw != sw || anim->cur_sh != sh) {
        anim->initialized = true;
        anim->cur_main_p  = main_p;
        anim->cur_sw      = sw;
        anim->cur_sh      = sh;
        anim->anim_tick   = 0;
        compute_large_viewport_targets(ren, aspect_full, main_p, max_p, anim->to_x, anim->to_y, anim->to_w, anim->to_h);
        memcpy(anim->from_x, anim->to_x, sizeof(anim->from_x));
        memcpy(anim->from_y, anim->to_y, sizeof(anim->from_y));
        memcpy(anim->from_w, anim->to_w, sizeof(anim->from_w));
        memcpy(anim->from_h, anim->to_h, sizeof(anim->from_h));
        return;
    }
    if (main_p != anim->cur_main_p) {
        /* Capture current interpolated rectangles as the new starting point and trigger quick 8-tick animation! */
        eval_large_viewport_rects(ren, aspect_full, anim, anim->cur_main_p, max_p,
                                  anim->from_x, anim->from_y, anim->from_w, anim->from_h);
        compute_large_viewport_targets(ren, aspect_full, main_p, max_p,
                                       anim->to_x, anim->to_y, anim->to_w, anim->to_h);
        anim->cur_main_p = main_p;
        anim->anim_tick  = HG_LV_ANIM_TICKS;
    } else if (step_tick && anim->anim_tick > 0) {
        anim->anim_tick--;
    }
}

static void get_viewport_src_rect_320x256(const HG_MapWorld *w, int p_idx, int *out_sx, int *out_sy) {
    if (p_idx == 0)      { *out_sx = 0;   *out_sy = 0;   }
    else if (p_idx == 1) { *out_sx = 160; *out_sy = 0;   }
    else if (p_idx == 2) { *out_sx = (w && w->num_players == 3) ? 80 : 0; *out_sy = 113; }
    else                 { *out_sx = 160; *out_sy = 113; }
}

static void blit_scaled_rect_nn(const uint32_t *src, int src_stride, int sx0, int sy0, int sw, int sh,
                                uint32_t *dst, int dst_stride, int dx0, int dy0, int dw, int dh) {
    if (dw <= 0 || dh <= 0) return;
    for (int dy = 0; dy < dh; dy++) {
        int yy = dy0 + dy;
        if (yy < 0 || yy >= 512) continue;
        int sy = sy0 + (dy * sh) / dh;
        const uint32_t *srow = src + sy * src_stride;
        uint32_t *drow = dst + yy * dst_stride;
        for (int dx = 0; dx < dw; dx++) {
            int xx = dx0 + dx;
            if (xx < 0 || xx >= 640) continue;
            int sx = sx0 + (dx * sw) / dw;
            drow[xx] = srow[sx];
        }
    }
}

/* Edge-Preserving 2xEPX (Scale2x) + Sharp Pixel-AA (Sub-Pixel Area Box Filter) retro upscaler for 160x103 viewports!
 *   Step 1: Expand 160x103 source viewport to 320x206 using AdvMAME Scale2x / LucasArts EPX diagonal edge reconstruction
 *           so diagonal edges on 3D monsters, weapons, and HUD icons are reconstructed without stair-stepping.
 *   Step 2: Resample the 320x206 EPX buffer to (dw x dh) using exact sub-pixel area-coverage box integration
 *           (Sharp Bilinear / Pixel-AA), eliminating non-integer column/row jitter while keeping pixels crisp!
 */
static void blit_scaled_rect_epx_smooth(const uint32_t *src, int src_stride, int sx0, int sy0, int sw, int sh,
                                        uint32_t *dst, int dst_stride, int dx0, int dy0, int dw, int dh) {
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0 || sw > 160 || sh > 103) {
        blit_scaled_rect_nn(src, src_stride, sx0, sy0, sw, sh, dst, dst_stride, dx0, dy0, dw, dh);
        return;
    }
    static uint32_t epx[320 * 206];
    const int ew = sw * 2;
    const int eh = sh * 2;
    for (int y = 0; y < sh; y++) {
        int ym1 = (y > 0) ? (y - 1) : 0;
        int yp1 = (y + 1 < sh) ? (y + 1) : (sh - 1);
        const uint32_t *row_u = src + (sy0 + ym1) * src_stride + sx0;
        const uint32_t *row_c = src + (sy0 + y)   * src_stride + sx0;
        const uint32_t *row_d = src + (sy0 + yp1) * src_stride + sx0;
        uint32_t *out0 = epx + (y * 2 + 0) * ew;
        uint32_t *out1 = epx + (y * 2 + 1) * ew;
        for (int x = 0; x < sw; x++) {
            int xm1 = (x > 0) ? (x - 1) : 0;
            int xp1 = (x + 1 < sw) ? (x + 1) : (sw - 1);
            uint32_t P = row_c[x];
            uint32_t A = row_u[x];
            uint32_t B = row_c[xp1];
            uint32_t C = row_c[xm1];
            uint32_t D = row_d[x];
            uint32_t E0 = P, E1 = P, E2 = P, E3 = P;
            if (C != B && A != D) {
                if (A == C) E0 = A;
                if (A == B) E1 = B;
                if (D == C) E2 = C;
                if (D == B) E3 = D;
            }
            out0[x * 2 + 0] = E0;
            out0[x * 2 + 1] = E1;
            out1[x * 2 + 0] = E2;
            out1[x * 2 + 1] = E3;
        }
    }

    /* Sub-pixel area-coverage box filter (Sharp Pixel-AA) from (ew x eh) -> (dw x dh) in 8-bit fixed point */
    for (int dy = 0; dy < dh; dy++) {
        int yy = dy0 + dy;
        if (yy < 0 || yy >= 512) continue;
        int sy_fp0 = (dy * eh * 256) / dh;
        int sy_fp1 = ((dy + 1) * eh * 256) / dh;
        int iy0 = sy_fp0 >> 8;
        int iy1 = (sy_fp1 - 1) >> 8;
        if (iy0 < 0) iy0 = 0;
        if (iy0 >= eh) iy0 = eh - 1;
        if (iy1 < 0) iy1 = 0;
        if (iy1 >= eh) iy1 = eh - 1;
        int wy = 0;
        if (iy0 != iy1) {
            int span_y = sy_fp1 - sy_fp0;
            if (span_y > 0) wy = (((iy0 + 1) << 8) - sy_fp0) * 256 / span_y;
            if (wy < 0) wy = 0; else if (wy > 256) wy = 256;
        } else {
            wy = 256;
        }
        const uint32_t *erow0 = epx + iy0 * ew;
        const uint32_t *erow1 = epx + iy1 * ew;
        uint32_t *drow = dst + yy * dst_stride;

        for (int dx = 0; dx < dw; dx++) {
            int xx = dx0 + dx;
            if (xx < 0 || xx >= 640) continue;
            int sx_fp0 = (dx * ew * 256) / dw;
            int sx_fp1 = ((dx + 1) * ew * 256) / dw;
            int ix0 = sx_fp0 >> 8;
            int ix1 = (sx_fp1 - 1) >> 8;
            if (ix0 < 0) ix0 = 0;
            if (ix0 >= ew) ix0 = ew - 1;
            if (ix1 < 0) ix1 = 0;
            if (ix1 >= ew) ix1 = ew - 1;

            if (ix0 == ix1 && iy0 == iy1) {
                drow[xx] = erow0[ix0];
            } else {
                int wx = 256;
                if (ix0 != ix1) {
                    int span_x = sx_fp1 - sx_fp0;
                    if (span_x > 0) wx = (((ix0 + 1) << 8) - sx_fp0) * 256 / span_x;
                    if (wx < 0) wx = 0; else if (wx > 256) wx = 256;
                }
                uint32_t c00 = erow0[ix0], c10 = erow0[ix1];
                uint32_t c01 = erow1[ix0], c11 = erow1[ix1];
                int w00 = (wx * wy) >> 8;
                int w10 = ((256 - wx) * wy) >> 8;
                int w01 = (wx * (256 - wy)) >> 8;
                int w11 = 256 - w00 - w10 - w01;
                uint32_t r = (((c00 >> 16) & 0xFF) * w00 + ((c10 >> 16) & 0xFF) * w10 + ((c01 >> 16) & 0xFF) * w01 + ((c11 >> 16) & 0xFF) * w11) >> 8;
                uint32_t g = (((c00 >>  8) & 0xFF) * w00 + ((c10 >>  8) & 0xFF) * w10 + ((c01 >>  8) & 0xFF) * w01 + ((c11 >>  8) & 0xFF) * w11) >> 8;
                uint32_t b = (( c00        & 0xFF) * w00 + ( c10        & 0xFF) * w10 + ( c01        & 0xFF) * w01 + ( c11        & 0xFF) * w11) >> 8;
                drow[xx] = 0xFF000000U | (r << 16) | (g << 8) | b;
            }
        }
    }
}

/* Render Short Action / Training countdown timer (digits_bob at Misc.gfx[64] CD32 / [61] OCS) directly at 640x512 high-res (32x28)
 * centered horizontally at x = 296..327 (corresponding to lores x = 148..163) and y = y_top..y_top+27 on top of all viewports! */
static void render_action_timer_640x512(const HG_MapWorld *w, uint32_t *out_argb_640x512, int y_top) {
    if (!w || (!w->is_action_game && !w->is_training_game) || !w->map_base || w->map_base[143] == 0) return;
    int didx = w->is_ocs ? 61 : 64;
    if (!w->misc_gfx || w->misc_gfx_sz < (size_t)(didx + 1) * 4U) return;
    uint32_t dig_off = hg_be32(w->misc_gfx + (size_t)didx * 4U);
    int t1 = (w->at_trip1 >= 0 && w->at_trip1 <= 9) ? w->at_trip1 : 0;
    int t2 = (w->at_trip2 >= 0 && w->at_trip2 <= 9) ? w->at_trip2 : 0;

    if (w->is_ocs) {
        if (dig_off == 0 || dig_off + 680U > w->misc_gfx_sz) return;
        const uint8_t *strip = w->misc_gfx + dig_off + 64U;
        int off1 = (10 - t1) * 56 + (int)w->at_trip1_rot;
        int off2 = (10 - t2) * 56 + (int)w->at_trip2_rot;
        if (off1 < 0) off1 = 0; else if (off1 > 10 * 56) off1 = 10 * 56;
        if (off2 < 0) off2 = 0; else if (off2 > 10 * 56) off2 = 10 * 56;
        const uint8_t *a1 = strip + off1;
        const uint8_t *a2 = strip + off2;

        for (int hr = 0; hr < 28; hr++) {
            int py = y_top + hr;
            if (py < 0 || py >= 512) continue;
            int r = hr >> 1;
            uint16_t p0 = (uint16_t)((hg_be16(a1 + r * 4 + 0) & 0xFF00U) | (hg_be16(a2 + r * 4 + 0) >> 8));
            uint16_t p1 = (uint16_t)((hg_be16(a1 + r * 4 + 2) & 0xFF00U) | (hg_be16(a2 + r * 4 + 2) >> 8));
            uint32_t *dst_row = out_argb_640x512 + py * 640;
            for (int hc = 0; hc < 32; hc++) {
                int bit = 15 - (hc >> 1);
                uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                if (col == 0) continue;
                int px = 296 + hc;
                if (px >= 0 && px < 640) {
                    dst_row[px] = (col == 1) ? 0xFFFFFFFFU : 0xFF000000U;
                }
            }
        }
        return;
    }

    if (dig_off == 0 || dig_off + 2704U > w->misc_gfx_sz) return;
    const uint8_t *strip = w->misc_gfx + dig_off + 240U;
    int off1 = (10 - t1) * 224 + (int)w->at_trip1_rot;
    int off2 = (10 - t2) * 224 + (int)w->at_trip2_rot;
    if (off1 < 0) off1 = 0; else if (off1 > 10 * 224) off1 = 10 * 224;
    if (off2 < 0) off2 = 0; else if (off2 > 10 * 224) off2 = 10 * 224;
    const uint8_t *a1 = strip + off1;
    const uint8_t *a2 = strip + off2;

    for (int hr = 0; hr < 28; hr++) {
        int py = y_top + hr;
        if (py < 0 || py >= 512) continue;
        uint32_t p0 = (hg_be32(a1 + hr * 8 + 0) & 0xFFFF0000U) | (hg_be32(a2 + hr * 8 + 0) >> 16);
        uint32_t p1 = (hg_be32(a1 + hr * 8 + 4) & 0xFFFF0000U) | (hg_be32(a2 + hr * 8 + 4) >> 16);
        uint32_t *dst_row = out_argb_640x512 + py * 640;
        for (int hc = 0; hc < 32; hc++) {
            int bit = 31 - hc;
            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
            if (col == 0) continue;
            int px = 296 + hc;
            if (px >= 0 && px < 640) {
                dst_row[px] = (col == 1) ? 0xFFFFFFFFU : 0xFF000000U;
            }
        }
    }
}

void render_game_large_viewport(SDL_Renderer *ren, bool aspect_full,
                                       const HG_MapWorld *w, const HG_NetState *net,
                                       const HG_LargeViewAnim *anim,
                                       const uint32_t *fb_game_320x256, uint32_t *out_argb_640x512) {
    /* Subtle dark slate background for letterbox regions above/below the maximized viewport block */
    for (int i = 0; i < 640 * 512; i++) out_argb_640x512[i] = 0xFF0A0D12U;

    int main_p = get_large_viewport_main_char(w, net);
    int max_p  = (w && w->num_players == 3) ? 3 : 4;

    int bx0 = 0, by0 = 81, sw = 160, sh = 103;
    compute_large_viewport_geom(ren, aspect_full, &bx0, &by0, &sw, &sh);
    int by1 = by0 + 3 * sh;
    int scrolly_y = by1 + 2;
    if (scrolly_y + 20 > 512) scrolly_y = 512 - 20;

    int cx[4], cy[4], cw[4], ch[4];
    eval_large_viewport_rects(ren, aspect_full, anim, main_p, max_p, cx, cy, cw, ch);

    /* Top & bottom bezel trim framing the unified viewport block and conversation bar */
    for (int x = bx0; x < bx0 + 4 * sw; x++) {
        if (x < 0 || x >= 640) continue;
        if (by0 - 2 >= 0) out_argb_640x512[(by0 - 2) * 640 + x] = 0xFF556677U;
        if (by0 - 1 >= 0) out_argb_640x512[(by0 - 1) * 640 + x] = 0xFF222830U;
        if (by1     < 512) out_argb_640x512[by1       * 640 + x] = 0xFF556677U;
        if (by1 + 1 < 512) out_argb_640x512[(by1 + 1) * 640 + x] = 0xFF182028U;
        if (scrolly_y + 20 < 512) out_argb_640x512[(scrolly_y + 20) * 640 + x] = 0xFF556677U;
        if (scrolly_y + 21 < 512) out_argb_640x512[(scrolly_y + 21) * 640 + x] = 0xFF182028U;
    }

    /* 1. Draw the 3 non-main viewports first using 2xEPX + Sharp Pixel-AA filter */
    for (int p = 0; p < max_p; p++) {
        if (p == main_p) continue;
        int ssx = 0, ssy = 0;
        get_viewport_src_rect_320x256(w, p, &ssx, &ssy);
        blit_scaled_rect_epx_smooth(fb_game_320x256, 320, ssx, ssy, 160, 103,
                                    out_argb_640x512, 640, cx[p], cy[p], cw[p], ch[p]);
    }

    /* 2. Draw the active main viewport on top using 2xEPX + Sharp Pixel-AA filter */
    if (main_p >= 0 && main_p < max_p) {
        int msx = 0, msy = 0;
        get_viewport_src_rect_320x256(w, main_p, &msx, &msy);
        blit_scaled_rect_epx_smooth(fb_game_320x256, 320, msx, msy, 160, 103,
                                    out_argb_640x512, 640, cx[main_p], cy[main_p], cw[main_p], ch[main_p]);
    }

    /* 3. Draw Conversation Bar (scrolly at y = 103..112 in 320x256) immediately below the game-field border! */
    for (int y = scrolly_y; y < scrolly_y + 20 && y < 512; y++) {
        memset(out_argb_640x512 + y * 640, 0, 640 * sizeof(uint32_t));
    }
    blit_scaled_rect_nn(fb_game_320x256, 320, 0, 103, 320, 10,
                        out_argb_640x512, 640, bx0, scrolly_y, 4 * sw, 20);

    /* 4. Draw Short Action / Training Time Counter LAST (on top of game-field border and conversation bar)
     *    so its top segment is never covered by any viewport! */
    render_action_timer_640x512(w, out_argb_640x512, scrolly_y - 8);
    hg_draw_touch_top_bar(out_argb_640x512, NULL, NULL);
}

void render_game_touch_4view(const HG_MapWorld *w, const HG_Font *font, const uint8_t *phrasebook,
                             const uint32_t *fb_game_320x256, uint32_t *out_argb_640x512) {
    (void)w;
    for (int i = 0; i < 640 * 512; i++) out_argb_640x512[i] = 0xFF000000U;
    /* Blit active 320x243 rows of fb_game at 2x into y = 26..511 so top HUD tabs are 100% uncovered! */
    const int y_off = 26;
    const int src_rows = (512 - y_off) / 2; /* 243 rows (covers all 216 viewport rows + action timer) */
    for (int sy = 0; sy < src_rows && sy < 256; sy++) {
        const uint32_t *srow = fb_game_320x256 + sy * 320;
        uint32_t *drow0 = out_argb_640x512 + (y_off + sy * 2 + 0) * 640;
        uint32_t *drow1 = out_argb_640x512 + (y_off + sy * 2 + 1) * 640;
        for (int sx = 0; sx < 320; sx++) {
            uint32_t p = srow[sx];
            drow0[sx * 2 + 0] = p;
            drow0[sx * 2 + 1] = p;
            drow1[sx * 2 + 0] = p;
            drow1[sx * 2 + 1] = p;
        }
    }
    hg_draw_touch_top_bar(out_argb_640x512, font, phrasebook);
}

int hit_test_large_viewport_small_slot(SDL_Renderer *ren, bool aspect_full,
                                              const HG_MapWorld *w, const HG_NetState *net,
                                              int mx_640, int my_512) {
    int bx0 = 0, by0 = 81, sw = 160, sh = 103;
    compute_large_viewport_geom(ren, aspect_full, &bx0, &by0, &sw, &sh);
    int sx0 = bx0 + 3 * sw;
    if (mx_640 < sx0 || mx_640 >= sx0 + sw) return -1;
    int main_p = get_large_viewport_main_char(w, net);
    int max_p  = (w && w->num_players == 3) ? 3 : 4;
    int cur_s  = 0;
    int small_top = (max_p == 3) ? (by0 + sh / 2) : by0;
    for (int p = 0; p < max_p; p++) {
        if (p == main_p) continue;
        int sy0 = small_top + cur_s * sh;
        if (my_512 >= sy0 && my_512 < sy0 + sh) {
            return p;
        }
        cur_s++;
    }
    return -1;
}

void map_game_mouse_coords(SDL_Renderer *ren, const HG_Config *cfg, const HG_MapWorld *w, const HG_NetState *net,
                                  int mx_640, int my_512, int *out_sx320, int *out_sy256) {
    if (g_touch_bar_active && my_512 < 26) {
        *out_sx320 = -1;
        *out_sy256 = -1;
        return;
    }
    if (!is_large_viewport_active(cfg, w, net)) {
        *out_sx320 = mx_640 / 2;
        *out_sy256 = (my_512 - (g_touch_bar_active ? 26 : 0)) / 2;
        return;
    }
    int main_p = get_large_viewport_main_char(w, net);
    int bx0 = 0, by0 = 81, sw = 160, sh = 103;
    compute_large_viewport_geom(ren, true, &bx0, &by0, &sw, &sh);
    int lw = 3 * sw, lh = 3 * sh;
    int scrolly_y = by0 + lh + 2;
    if (scrolly_y + 20 > 512) scrolly_y = 512 - 20;
    if (my_512 >= scrolly_y && my_512 < scrolly_y + 20) {
        *out_sx320 = mx_640 / 2;
        *out_sy256 = 103 + (my_512 - scrolly_y) / 2;
        return;
    }
    if (mx_640 >= bx0 && mx_640 < bx0 + lw && my_512 >= by0 && my_512 < by0 + lh) {
        int msx = 0, msy = 0;
        get_viewport_src_rect_320x256(w, main_p, &msx, &msy);
        *out_sx320 = msx + ((mx_640 - bx0) * 160) / lw;
        *out_sy256 = msy + ((my_512 - by0) * 103) / lh;
        return;
    }
    /* Small viewports on the right only switch viewports; they do not map to 3D/HUD actions! */
    *out_sx320 = -1;
    *out_sy256 = -1;
}

