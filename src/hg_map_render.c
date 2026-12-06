#include "hg_map_internal.h"
#include "hg_tables.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Map CD32 Misc.gfx / StyleXX.gfx table indices to OCS indices cleanly */
static inline int misc_idx(const HG_MapWorld *w, int cd32_idx) {
    if (w && w->is_ocs) {
        if (cd32_idx >= 20 && cd32_idx <= 22) return -1; /* No light1..3_bob in OCS */
        if (cd32_idx >= 23) return cd32_idx - 3;
    }
    return cd32_idx;
}

static inline int style_idx(const HG_MapWorld *w, int cd32_idx) {
    if (w && (w->is_ocs || (w->style_gfx_sz > 0 && w->style_gfx_sz < 240000U))) {
        if (cd32_idx == 4) return -1;
        if (cd32_idx >= 5) return cd32_idx - 1;
    }
    return cd32_idx;
}

/* Helper to draw an indexed object from a pointer table inside style_gfx or misc_gfx */
static void draw_table_block_ex(const HG_BobCanvas *canvas,
                                const uint8_t *gfx_base, size_t gfx_sz,
                                int table_index, int sub_index,
                                int block_pos,
                                int16_t vx, int16_t vy,
                                uint16_t redraw_temp, bool lit,
                                uint32_t cell_data1, int frustum_slot) {
    if (table_index < 0 || !gfx_base) return;
    int ptr_idx = table_index + sub_index;
    if (ptr_idx < 0 || (size_t)(ptr_idx + 1) * 4 > gfx_sz) return;
    uint32_t obj_off = hg_be32(gfx_base + ptr_idx * 4);
    if (obj_off == 0 || obj_off + 18 + (size_t)(block_pos + 1) * 14 > gfx_sz) return;

    if (lit) redraw_temp |= 0x8000U;
    hg_blit_block_ex(canvas, gfx_base + obj_off, block_pos, vx, vy, redraw_temp, cell_data1, frustum_slot);
}

static void draw_table_block(const HG_BobCanvas *canvas,
                             const uint8_t *gfx_base, size_t gfx_sz,
                             int table_index, int sub_index,
                             int block_pos,
                             int16_t vx, int16_t vy,
                             uint16_t redraw_temp, bool lit) {
    draw_table_block_ex(canvas, gfx_base, gfx_sz, table_index, sub_index, block_pos, vx, vy, redraw_temp, lit, 0, 66);
}

/* Render Window 0 (3D Dungeon Viewport) for player p using the authentic 67-cell frustum & occlusion table! */
static void render_player_window0_3d(HG_MapWorld *w, const HG_PlayerState *p, uint8_t *views_buf, uint8_t *exp_mask, uint8_t *flash_mask) {
    int16_t vx = p->view_xoffset;
    int16_t vy = p->view_yoffset;
    int16_t dx0 = (int16_t)(vx + 2);
    int16_t dy0 = (int16_t)(vy + 14);

    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6, dx0, dy0, (int16_t)(dx0 + 142), (int16_t)(dy0 + 84));
    HG_BobCanvas exp_canvas;
    hg_bob_set_canvas(&exp_canvas, exp_mask, 40, 212, 1, dx0, dy0, (int16_t)(dx0 + 142), (int16_t)(dy0 + 84));
    HG_BobCanvas flash_canvas;
    hg_bob_set_canvas(&flash_canvas, flash_mask, 40, 212, 1, dx0, dy0, (int16_t)(dx0 + 142), (int16_t)(dy0 + 84));
    bool had_exp   = false;
    bool had_flash = false;

    uint8_t dir = p->direction & 3;
    static const int8_t fwd_x[4]   = { 0, +1,  0, -1};
    static const int8_t fwd_y[4]   = {-1,  0, +1,  0};
    static const int8_t right_x[4] = {+1,  0, -1,  0};
    static const int8_t right_y[4] = { 0, +1,  0, -1};

    /* 1. Gather 67 cells around (xpos, ypos, floor) into view1[67] and view3[67] (scan_view in Drawviews.s:2687) */
    uint32_t view1[67];
    uint32_t view3[67];
    int32_t  cell_indices[67];

    for (int i = 0; i < 67; i++) {
        int cx = (int)p->xpos  + k_frustum_coords[i].dfwd * fwd_x[dir] + k_frustum_coords[i].dright * right_x[dir];
        int cy = (int)p->ypos  + k_frustum_coords[i].dfwd * fwd_y[dir] + k_frustum_coords[i].dright * right_y[dir];
        int cz = (int)p->floor + k_frustum_coords[i].dup;

        if (cx >= 0 && cx < HG_MAP_WIDTH && cy >= 0 && cy < HG_MAP_DEPTH && cz >= 0 && cz < HG_MAP_HEIGHT) {
            uint32_t idx = (uint32_t)cz * A_STRIDE + (uint32_t)cy * W_STRIDE + (uint32_t)cx;
            cell_indices[i] = (int32_t)idx;
            view1[i] = hg_map_get_cell1(w, idx);
            view3[i] = hg_map_get_cell3(w, idx);
        } else {
            cell_indices[i] = -1;
            view1[i] = 0;
            view3[i] = 0;
        }
    }

    /* Exact 67-cell occlusion culling (block_removal in Drawviews.s:2714-2754) before descan_view & drawing! */
    for (int cell = 0; cell < 67; cell++) {
        for (int c = 0; c < 8; c++) {
            int8_t k0 = g_block_removal[cell][c][0];
            if (k0 < 0) break; /* No more occlusion clauses for this cell */
            if ((view1[k0] & KEEP_OPAQUE_BIT) == 0) continue;

            int8_t k1 = g_block_removal[cell][c][1];
            if (k1 >= 0 && (view1[k1] & KEEP_OPAQUE_BIT) == 0) continue;

            int8_t k2 = g_block_removal[cell][c][2];
            if (k2 >= 0 && (view1[k2] & KEEP_OPAQUE_BIT) == 0) continue;

            int8_t k3 = g_block_removal[cell][c][3];
            if (k3 >= 0 && (view1[k3] & KEEP_OPAQUE_BIT) == 0) continue;

            /* All blockers in this clause are opaque -> cull this frustum cell! */
            view1[cell] = KEEP_INVISIBLE_BIT;
            break;
        }
    }

    /* Mark visible current-floor cells in map_data2 as seen on the 2D DTS automap */
    hg_map_mark_seen_cells(w, (HG_PlayerState *)p, view1, cell_indices);

    /* 2. Draw Horizon & Sky / Black Backdrop (draw_horizon in Drawviews.s:915-1004; called with vx, vy!) */
    uint32_t player_c3 = view3[66];
    bool has_sky = ((player_c3 >> (24 + dir)) & 1U) != 0;

    static const uint8_t dummy_blank[16 * 104] = {0};
    if (!has_sky) {
        /* black_out_window: clear all 6 planes in 142x84 viewport */
        HG_Bob blk_bob = {dummy_blank, 160, 103, 6, 0, 1, {2, 2, 2, 2, 2, 2}};
        hg_draw_bob(&canvas, &blk_bob, vx, vy, 0x3F);
    } else {
        /* skyline_window: top 56 lines filled with Color 38 {2,3,3,2,2,3}, bottom 56 lines cleared {2,2,2,2,2,2} */
        HG_Bob sky_top = {dummy_blank, 160, 56, 6, 0, 1, {2, 3, 3, 2, 2, 3}};
        HG_Bob sky_bot = {dummy_blank, 160, 56, 6, 0, 1, {2, 2, 2, 2, 2, 2}};
        hg_draw_bob(&canvas, &sky_top, vx, vy, 0x3F);
        hg_draw_bob(&canvas, &sky_bot, vx, (int16_t)(vy + 56), 0x3F);

        /* If facing South (dir == 2), draw planet_bob (index 45 in Misc.gfx, 42 in OCS) at (vx+22, vy+14) on plane 4 -> Color 54/22! */
        if (dir == 2) {
            draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 45), 0, 0,
                             (int16_t)(vx + 22), (int16_t)(vy + 14), 0x4090, false);
        }

        if (!w->is_ocs) {
            /* CD32 distant horizon layer: horizons[(dir + 2) & 3] (144x32x1) at (vx+2, vy+24) -> Color 22 (scotch_mist!) */
            HG_Bob hbob1 = {w->horizons + ((dir + 2) & 3) * 576, 144, 32, 0, 0, 1, {2, 3, 3, 2, 3, 2}};
            hg_draw_bob(&canvas, &hbob1, (int16_t)(vx + 2), (int16_t)(vy + 24), 0x30);
        }

        /* Near horizon silhouette: horizons[dir] (144x32x1) at (vx+2, vy+24 on CD32 / vy+26 on OCS) -> Color 0 (Black) */
        HG_Bob hbob2 = {w->horizons + dir * 576, 144, 32, 0, 0, 1, {2, 2, 2, 2, 2, 2}};
        hg_draw_bob(&canvas, &hbob2, (int16_t)(vx + 2), (int16_t)(vy + (w->is_ocs ? 26 : 24)), 0x36);
    }

    /* 3. Back-to-Front 67-Cell Frustum Rendering (blit_view in Drawviews.s:2825-3523) */
    /* Misc.gfx table base indices (Equates.i:208-292):
     *   player_addresses = 0 (16 entries)
     *   water_addresses  = 16 (4 entries)
     *   light_addresses  = 20 (3 entries on CD32)
     *   explosion_addrs  = 23 (4 entries)
     *   foam_bob         = 27
     *   compass_n_bob    = 28 (4 entries: 28..31)
     *   skeleton_bob     = 62
     * StyleXX.gfx table base indices (Equates.i:148-206):
     *   floor_addresses  = 0 (5 entries)
     *   block_addresses  = 5 (24 entries)
     *   panel_addresses  = 29 (3 entries)
     *   aux_addresses    = 32 (16 entries)
     */
    for (int i = 0; i < 67; i++) {
        uint32_t d1 = view1[i];
        if (d1 & KEEP_INVISIBLE_BIT) continue;
        uint32_t d4 = view3[i];
        bool lit = !w->is_ocs && ((d4 & KEEP_LIGHT_BIT) != 0);

        int pos = k_view_offsets[i].actual;
        uint32_t block_rear  = (k_view_offsets[i].back  >= 0) ? view1[k_view_offsets[i].back]  : 0;
        uint32_t block_side  = (k_view_offsets[i].side  >= 0) ? view3[k_view_offsets[i].side]  : 0;
        uint32_t block_below = (k_view_offsets[i].below >= 0) ? view1[k_view_offsets[i].below] : 0;

        if (pos <= 20) {
            /* === .blocks_above (Floor Above player, pos 0..20) === */
            if (lit && !w->is_ocs) {
                uint32_t br = block_rear & (KEEP_BLOCK_BIT | KEEP_BLOCK);
                if (br == KEEP_BLOCK_BIT || br == (KEEP_BLOCK_BIT | (1U << 11))) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 20, 1, pos, dx0, dy0, 0x8020, true);
                }
            }
            if (d1 & KEEP_AUX_BIT) {
                uint8_t aux = (uint8_t)((d1 >> 28) & 0xF);
                if (aux == 7) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 62), 0, pos, dx0, dy0, 0x003F, lit);
                    if (had_exp) draw_table_block(&exp_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 62), 0, pos, dx0, dy0, 0x2001, false);
                } else {
                    aux = hg_map_rotate_aux_code(dir, aux);
                    draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 32), aux, pos, dx0, dy0, 0x003F, lit);
                    if (had_exp) draw_table_block(&exp_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 32), aux, pos, dx0, dy0, 0x2001, false);
                }
            }
            if (d1 & KEEP_BLOCK_BIT) {
                uint8_t blk = hg_map_rotate_block_code(dir, (uint8_t)((d1 >> 11) & 0x3F));
                if (blk >= 32 && blk <= 47) {
                    /* Don't draw player's own head in their own cell */
                    if (!(i == 58 || i == 59 || i == 60)) {
                        int op = (blk - 32) >> 2;
                        uint16_t prt = 0x003F;
                        if (op >= 0 && op < 4) {
                            if (w->players[op].spell_shield > 0)    prt |= (1U << 11);
                            else if (w->players[op].fire_white > 0) prt |= (1U << 10);
                        }
                        draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 0, blk - 32, pos, dx0, dy0, prt, lit);
                        if (had_exp) draw_table_block(&exp_canvas, w->misc_gfx, w->misc_gfx_sz, 0, blk - 32, pos, dx0, dy0, 0x2001, false);
                    }
                } else if ((blk == 22 || blk == 23) && w->ex_gfx) {
                    /* Exact .draw_grenade (Drawviews.s:2973-2977, 3525-3560): height-shifted grenade BOB from exgfx! */
                    uint8_t g_var = (uint8_t)((d1 >> 23) & 0x1FU);
                    int16_t scale = (i <= 16) ? 18 : ((i <= 33) ? 26 : ((i <= 48) ? 38 : 62));
                    int16_t y_shift = (int16_t)(((int)g_var * (int)scale) / 31);
                    draw_table_block(&canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, (int16_t)(dy0 - y_shift), 0x003F, false);
                    if (had_exp) draw_table_block(&exp_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, (int16_t)(dy0 - y_shift), 0x2001, false);
                } else if (blk >= 24 && blk <= 27 && w->ex_gfx) {
                    uint16_t srt = (d1 & (16U << 23)) ? 0x043FU : 0x003FU;
                    draw_table_block(&canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, srt, lit);
                    if (srt & 0x0400U) { draw_table_block(&flash_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, 0x1001, false); had_flash = true; }
                    else if (had_flash) draw_table_block(&flash_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, 0x2001, false);
                    if (had_exp) draw_table_block(&exp_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, 0x2001, false);
                } else if (blk <= 21) {
                    uint16_t rt = 0x003F;
                    if (blk >= 8 && blk <= 15) {
                        if (d1 & (1U << 23))      rt |= (1U << 10); /* m_flashed -> solid pure white hit-flash! */
                        else if (d1 & (1U << 24)) rt |= (1U << 12); /* m_outlined -> color 6 outline shield (Drawviews.s:3603)! */
                    }
                    draw_table_block_ex(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, rt, lit, d1, i);
                    if (rt & (1U << 10)) { draw_table_block_ex(&flash_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, 0x1001, false, d1, i); had_flash = true; }
                    else if (had_flash)  draw_table_block_ex(&flash_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, 0x2001, false, d1, i);
                    if (had_exp) draw_table_block_ex(&exp_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, 0x2001, false, d1, i);
                }
            }
            if (d1 & KEEP_PANEL_BIT) {
                uint8_t pan = (uint8_t)((d1 >> 19) & 0x3);
                draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 29), pan, pos, dx0, dy0, 0x003F, lit);
                /* Exact Drawviews.s:3316-3360: when facing a text/picture panel directly ahead (pan == 0, slot 57),
                 * OR the 2-bitplane 48x40 graphic from map+texts[variant * 480] (e.g. elevator floor numbers & wall signs)! */
                if (pan == 0 && i == 57 && w->texts) {
                    uint8_t variant = (uint8_t)((d1 >> 23) & 0x1F);
                    size_t txt_off = (size_t)variant * 480U;
                    if (w->texts + txt_off + 480U <= w->raw_file + w->raw_size) {
                        const uint8_t *txt = w->texts + txt_off;
                        const uint32_t plane_sz = 40U * 212U;
                        uint32_t dst_base = (uint32_t)dy0 * 40U + (uint32_t)((dx0 - 2) >> 3) + 886U;
                        for (int pl = 0; pl < 2; pl++) {
                            uint8_t *dst = views_buf + (uint32_t)pl * plane_sz + dst_base;
                            const uint8_t *src = txt + (size_t)pl * 240U;
                            for (int row = 0; row < 40; row++) {
                                for (int b = 0; b < 6; b++) {
                                    dst[b] |= src[b];
                                }
                                src += 6;
                                dst += 40;
                            }
                        }
                    }
                }
            }
            if (d1 & KEEP_WATER_BIT) {
                uint8_t wat = (uint8_t)((d1 >> 17) & 0x3);
                draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 16, wat, pos, dx0, dy0, 0x0030, lit);
            }
            if (d1 & KEEP_EXPLOSION_BIT) {
                uint8_t exp = (uint8_t)((d1 >> 21) & 0x3);
                draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 23), exp, pos, dx0, dy0, 0x403F, false);
                draw_table_block(&exp_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 23), exp, pos, dx0, dy0, 0x1001, false);
                had_exp = true;
            }
            if (!w->is_ocs && (block_side & KEEP_LIGHT_BIT)) {
                uint32_t bs = d1 & (KEEP_BLOCK_BIT | KEEP_BLOCK);
                if (bs == KEEP_BLOCK_BIT || bs == (KEEP_BLOCK_BIT | (1U << 11))) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 20, 0, pos, dx0, dy0, 0x8020, true);
                }
            }
            if (d1 & KEEP_FLOOR_BIT) {
                uint8_t flr = (uint8_t)((d1 >> 9) & 0x3);
                if (flr == 3 && (d1 & (KEEP_BLOCK_BIT | KEEP_BLOCK)) == KEEP_BLOCK_BIT) {
                    /* Ceiling light bulb (floor index 4) */
                    draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, 0, 4, pos, dx0, dy0, 0x803F, true);
                } else {
                    draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, 0, flr, pos, dx0, dy0, 0x003F, false);
                }
            }
        } else {
            /* === .blocks_below (Floor Below & Current Floor, pos 21..66) === */
            if (lit && !w->is_ocs) {
                uint32_t br = block_rear & (KEEP_BLOCK_BIT | KEEP_BLOCK);
                if (br == KEEP_BLOCK_BIT || br == (KEEP_BLOCK_BIT | (1U << 11))) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 20, 1, pos, dx0, dy0, 0x8020, true);
                }
            }
            bool skip_light_floor = false;
            if (d1 & KEEP_FLOOR_BIT) {
                uint8_t flr = (uint8_t)((d1 >> 9) & 0x3);
                draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, 0, flr, pos, dx0, dy0, 0x003F, lit);
                if (flr == 0 || flr == 2) skip_light_floor = true;
            }
            if (!skip_light_floor && lit && !w->is_ocs) {
                uint32_t bb = block_below & (KEEP_BLOCK_BIT | KEEP_BLOCK);
                if (bb == KEEP_BLOCK_BIT || bb == (KEEP_BLOCK_BIT | (1U << 11))) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 20, 2, pos, dx0, dy0, 0x8020, true);
                }
            }
            if (d1 & KEEP_AUX_BIT) {
                uint8_t aux = (uint8_t)((d1 >> 28) & 0xF);
                if (!(i == 66 && aux >= 2 && aux <= 7)) {
                    if (aux == 7) {
                        draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 62), 0, pos, dx0, dy0, 0x003F, lit);
                        if (had_exp) draw_table_block(&exp_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 62), 0, pos, dx0, dy0, 0x2001, false);
                    } else {
                        aux = hg_map_rotate_aux_code(dir, aux);
                        draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 32), aux, pos, dx0, dy0, 0x003F, lit);
                        if (had_exp) draw_table_block(&exp_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 32), aux, pos, dx0, dy0, 0x2001, false);
                    }
                }
            }
            if (d1 & KEEP_WATER_BIT) {
                uint8_t wat = (uint8_t)((d1 >> 17) & 0x3);
                if (wat < 3) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 16, wat, pos, dx0, dy0, 0x0030, lit);
                }
            }
            if ((d1 & KEEP_BLOCK_BIT) && i != 66) {
                uint8_t blk = hg_map_rotate_block_code(dir, (uint8_t)((d1 >> 11) & 0x3F));
                if (blk >= 32 && blk <= 47) {
                    int op = (blk - 32) >> 2;
                    uint16_t prt = 0x003F;
                    if (op >= 0 && op < 4) {
                        if (w->players[op].spell_shield > 0)    prt |= (1U << 11);
                        else if (w->players[op].fire_white > 0) prt |= (1U << 10);
                    }
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 0, blk - 32, pos, dx0, dy0, prt, lit);
                    if (had_exp) draw_table_block(&exp_canvas, w->misc_gfx, w->misc_gfx_sz, 0, blk - 32, pos, dx0, dy0, 0x2001, false);
                } else if ((blk == 22 || blk == 23) && w->ex_gfx) {
                    /* Exact .draw_grenade (Drawviews.s:2973-2977, 3525-3560): height-shifted grenade BOB from exgfx! */
                    uint8_t g_var = (uint8_t)((d1 >> 23) & 0x1FU);
                    int16_t scale = (i <= 16) ? 18 : ((i <= 33) ? 26 : ((i <= 48) ? 38 : 62));
                    int16_t y_shift = (int16_t)(((int)g_var * (int)scale) / 31);
                    draw_table_block(&canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, (int16_t)(dy0 - y_shift), 0x003F, false);
                    if (had_exp) draw_table_block(&exp_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, (int16_t)(dy0 - y_shift), 0x2001, false);
                } else if (blk >= 24 && blk <= 27 && w->ex_gfx) {
                    uint16_t srt = (d1 & (16U << 23)) ? 0x043FU : 0x003FU;
                    draw_table_block(&canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, srt, lit);
                    if (srt & 0x0400U) { draw_table_block(&flash_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, 0x1001, false); had_flash = true; }
                    else if (had_flash) draw_table_block(&flash_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, 0x2001, false);
                    if (had_exp) draw_table_block(&exp_canvas, w->ex_gfx, w->ex_gfx_sz, 0, blk - 22, pos, dx0, dy0, 0x2001, false);
                } else if (blk <= 21) {
                    uint16_t rt = 0x003F;
                    if (blk >= 8 && blk <= 15) {
                        if (d1 & (1U << 23))      rt |= (1U << 10); /* m_flashed -> solid pure white hit-flash! */
                        else if (d1 & (1U << 24)) rt |= (1U << 12); /* m_outlined -> color 6 outline shield (Drawviews.s:3603)! */
                    }
                    if (p->monster_attacking > 0 && i == 57 && blk == 8 && w->has_attack1 && w->style_num != 4) {
                        hg_blit_block(&canvas, w->attack1, 0, vx, vy, (uint16_t)(rt | (lit ? 0x8000U : 0)));
                        if (rt & (1U << 10)) { hg_blit_block(&flash_canvas, w->attack1, 0, vx, vy, 0x1001); had_flash = true; }
                        else if (had_flash)  hg_blit_block(&flash_canvas, w->attack1, 0, vx, vy, 0x2001);
                        if (had_exp) hg_blit_block(&exp_canvas, w->attack1, 0, vx, vy, 0x2001);
                    } else if (p->monster_attacking > 0 && i == 57 && blk == 12 && w->has_attack2) {
                        hg_blit_block(&canvas, w->attack2, 0, vx, vy, (uint16_t)(rt | (lit ? 0x8000U : 0)));
                        if (rt & (1U << 10)) { hg_blit_block(&flash_canvas, w->attack2, 0, vx, vy, 0x1001); had_flash = true; }
                        else if (had_flash)  hg_blit_block(&flash_canvas, w->attack2, 0, vx, vy, 0x2001);
                        if (had_exp) hg_blit_block(&exp_canvas, w->attack2, 0, vx, vy, 0x2001);
                    } else {
                        draw_table_block_ex(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, rt, lit, d1, i);
                        if (rt & (1U << 10)) { draw_table_block_ex(&flash_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, 0x1001, false, d1, i); had_flash = true; }
                        else if (had_flash)  draw_table_block_ex(&flash_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, 0x2001, false, d1, i);
                        if (had_exp) draw_table_block_ex(&exp_canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 5), blk, pos, dx0, dy0, 0x2001, false, d1, i);
                    }
                }
            }
            if (d1 & KEEP_PANEL_BIT) {
                uint8_t pan = (uint8_t)((d1 >> 19) & 0x3);
                draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 29), pan, pos, dx0, dy0, 0x003F, lit);
                /* Exact Drawviews.s:3316-3360: when facing a text/picture panel directly ahead (pan == 0, slot 57),
                 * OR the 2-bitplane 48x40 graphic from map+texts[variant * 480] (e.g. elevator floor numbers & wall signs)! */
                if (pan == 0 && i == 57 && w->texts) {
                    uint8_t variant = (uint8_t)((d1 >> 23) & 0x1F);
                    size_t txt_off = (size_t)variant * 480U;
                    if (w->texts + txt_off + 480U <= w->raw_file + w->raw_size) {
                        const uint8_t *txt = w->texts + txt_off;
                        const uint32_t plane_sz = 40U * 212U;
                        uint32_t dst_base = (uint32_t)dy0 * 40U + (uint32_t)((dx0 - 2) >> 3) + 886U;
                        for (int pl = 0; pl < 2; pl++) {
                            uint8_t *dst = views_buf + (uint32_t)pl * plane_sz + dst_base;
                            const uint8_t *src = txt + (size_t)pl * 240U;
                            for (int row = 0; row < 40; row++) {
                                for (int b = 0; b < 6; b++) {
                                    dst[b] |= src[b];
                                }
                                src += 6;
                                dst += 40;
                            }
                        }
                    }
                }
            }
            if (d1 & KEEP_EXPLOSION_BIT) {
                uint8_t exp = (uint8_t)((d1 >> 21) & 0x3);
                draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 23), exp, pos, dx0, dy0, 0x403F, false);
                draw_table_block(&exp_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 23), exp, pos, dx0, dy0, 0x1001, false);
                had_exp = true;
            }
            if ((d1 & KEEP_AUX_BIT) && i == 66) {
                /* Exact bottom-left loot/container HUD panel (pos = 66): draw with lit = true (Plane 5 = 1)
                 * so it renders at 100% full HUD palette brightness instead of the 62% darkened 3D shadow palette! */
                uint8_t aux = (uint8_t)((d1 >> 28) & 0xF);
                if (aux >= 2 && aux <= 6) {
                    aux = hg_map_rotate_aux_code(dir, aux);
                    draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 32), aux, pos, dx0, dy0, 0x003F, true);
                } else if (aux == 7 && cell_indices[i] >= 0) {
                    /* Exact Drawviews.s:3415-3456 (.skel_below2):
                     * When standing on a dead mercenary's corpse (aux == 7), look up the next lootable item
                     * (using_item first, else store_items[0]) and render its item_container_type (2..6) at pos 66! */
                    uint32_t c2 = hg_map_get_cell2(w, (uint32_t)cell_indices[i]);
                    uint8_t dead_p = (uint8_t)((c2 >> 12) & 0xFFU);
                    if (dead_p < 4) {
                        const HG_PlayerState *dp = &w->players[dead_p];
                        uint8_t loot_id = (dp->using_item != 0) ? dp->using_item : dp->store_items[0];
                        if (loot_id != 0 && w->items_table && (size_t)loot_id * 286 <= w->items_table_sz) {
                            uint8_t ctype = w->items_table[(size_t)(loot_id - 1) * 286 + 256];
                            if (ctype >= 2 && ctype <= 6) {
                                draw_table_block(&canvas, w->style_gfx, w->style_gfx_sz, style_idx(w, 32), ctype, pos, dx0, dy0, 0x003F, true);
                            }
                        }
                    }
                }
            }
            if (d1 & KEEP_WATER_BIT) {
                uint8_t wat = (uint8_t)((d1 >> 17) & 0x3);
                if (wat == 3) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 16, wat, pos, dx0, dy0, 0x0030, lit);
                }
            }
            if (!w->is_ocs && (block_side & KEEP_LIGHT_BIT)) {
                uint32_t bs = d1 & (KEEP_BLOCK_BIT | KEEP_BLOCK);
                if (bs == KEEP_BLOCK_BIT || bs == (KEEP_BLOCK_BIT | (1U << 11))) {
                    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, 20, 0, pos, dx0, dy0, 0x8020, true);
                }
            }
        }
    }

    /* 4. Draw water foam if player is standing in water (.draw_foam in Drawviews.s:2864) */
    uint32_t self_c1 = view1[66];
    if (self_c1 & KEEP_WATER_BIT) {
        uint8_t wlvl = (uint8_t)((self_c1 >> 17) & 0x3);
        draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 27), 0, wlvl, dx0, dy0, 0x005F, true);
    }

    /* 5. Overlay Compass (N/E/S/W = index 28..31 in Misc.gfx) at (dx0, dy0) with full HUD brightness */
    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 28), dir, 0, dx0, dy0, 0x003F, true);
}

/* Check if player carries item_id without consuming it (carrying_item in Drawviews.s:1646-1656) */
static bool player_carrying_item(const HG_PlayerState *p, uint8_t item_id) {
    if (!p || item_id == 0) return false;
    if (p->using_item == item_id) return true;
    for (int i = 0; i < 30; i++) {
        if (p->store_items[i] == item_id) return true;
    }
    return false;
}

/* Render Window 2 (DTS 2D Auto-Mapper VDU) for player p using real map_data1/2/3 cells!
 * (Exact C port of window3 & white_out_window in Drawviews.s:1644-2024, 2546-2569)
 */
static void render_player_window2_dts(HG_MapWorld *w, const HG_PlayerState *p,
                                      const HG_Font *game_font, const uint8_t *phrasebook,
                                      int frame_tick,
                                      uint8_t *views_buf) {
    int16_t vx = p->view_xoffset;
    int16_t vy = p->view_yoffset;

    /* Exact Drawviews.s:1645-1666: check item 80 (Farsight DTS) or item 79 (Standard DTS) */
    bool has_farsight = player_carrying_item(p, 80);
    bool has_dts      = has_farsight || player_carrying_item(p, 79);

    if (!has_dts) {
        /* Exact white_out_window (Drawviews.s:1772-1784, 2546-2569):
         * Fill bitplane 0 ONLY with 50Hz random TV static inside (vx+13..vx+140, vy+16..vy+94)! */
        uint32_t rng = ((uint32_t)frame_tick * 2654435761U) ^ ((uint32_t)(p->player_num + 1) * 0x9E3779B9U) ^ 0xA511E9B3U;
        for (int y = vy + 16; y < vy + 16 + 79; y++) {
            if (y < 0 || y >= 212) continue;
            uint8_t *row0 = views_buf + (uint32_t)y * 40U;
            for (int x = vx + 13; x < vx + 13 + 128; x++) {
                if (x < 0 || x >= 320) continue;
                rng ^= rng << 13;
                rng ^= rng >> 17;
                rng ^= rng << 5;
                uint8_t mask = (uint8_t)(0x80U >> (x & 7));
                if (rng & 1U) row0[x >> 3] |= mask;
                else          row0[x >> 3] &= (uint8_t)~mask;
            }
        }
        return;
    }

    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6,
                      (int16_t)(vx + 13), (int16_t)(vy + 16),
                      (int16_t)(vx + 141), (int16_t)(vy + 95));

    uint32_t mapblocks_off = hg_be32(w->style_gfx + (size_t)style_idx(w, 48) * 4U);
    uint32_t seen_mask = 1U << p->seen_bit_num;
    bool use_farsight = has_farsight || p->dts_farsight;

    for (int dy = -2; dy <= 2; dy++) {
        for (int dx = -4; dx <= 4; dx++) {
            int mx = (int)p->scroll_x + dx;
            int my = (int)p->scroll_y + dy;
            int16_t px = (int16_t)(vx + 69 + dx * 16);
            int16_t py = (int16_t)(vy + 48 + dy * 16);

            uint32_t tile_id = 0;
            bool lit = false;

            if (mx >= 0 && mx < HG_MAP_WIDTH && my >= 0 && my < HG_MAP_DEPTH && p->floor < HG_MAP_HEIGHT) {
                uint32_t idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)my * W_STRIDE + (uint32_t)mx;
                uint32_t c1  = hg_map_get_cell1(w, idx);
                uint32_t c2  = hg_map_get_cell2(w, idx);
                uint32_t c3  = hg_map_get_cell3(w, idx);

                lit = ((c3 & KEEP_LIGHT_BIT) != 0);
                if (use_farsight || ((c2 & seen_mask) != 0)) {
                    tile_id = c2 & KEEP_2D_BLOCK;
                    if (c2 & KEEP_QUESTION_BIT) {
                        tile_id = 31;
                    }
                    if (c1 & KEEP_PUSHABLE_BIT) {
                        tile_id = ((c1 & KEEP_BLOCK) == ((1U << 11) | KEEP_BLOCK_BIT)) ? 15 : 23;
                    }
                    tile_id &= 0x3FU;
                    if (tile_id == 0) {
                        uint32_t c_below = (p->floor > 0) ? hg_map_get_cell1(w, idx - A_STRIDE) : 0;
                        if ((c_below & KEEP_BLOCK) == ((1U << 11) | KEEP_BLOCK_BIT)) {
                            tile_id = 63;
                        } else {
                            lit = false;
                        }
                    }
                } else {
                    tile_id = 0;
                    lit = false;
                }
            }

            if (mapblocks_off + 18 + (tile_id + 1) * 128 <= w->style_gfx_sz) {
                HG_Bob mbob;
                hg_bob_from_amiga(&mbob, w->style_gfx + mapblocks_off, w->style_gfx + mapblocks_off);
                mbob.width      = 16;
                mbob.height     = 16;
                mbob.image_data = w->style_gfx + mapblocks_off + 18 + tile_id * 128;
                mbob.plane_op[5]= lit ? HG_BOB_SET : HG_BOB_CLEAR;
                uint16_t d6 = 0x2F;
                if (tile_id == 39) {
                    mbob.plane_op[5] = HG_BOB_CLEAR;
                    d6 = 0x3F;
                }
                hg_draw_bob(&canvas, &mbob, px, py, d6);
            }
        }
    }

    /* Overlay VDU crosshairs (vertline=32, horizline=33) & directional arrow (rotations=52) at player's offset from scroll! */
    int16_t off_x = (int16_t)(((int)p->xpos - (int)p->scroll_x) * 16);
    int16_t off_y = (int16_t)(((int)p->ypos - (int)p->scroll_y) * 16);

    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 32), 0, 0, (int16_t)(vx + off_x), vy, 0x402F, false);
    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 33), 0, 0, vx, (int16_t)(vy + off_y), 0x402F, false);
    draw_table_block(&canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 52), 0, p->direction & 3,
                     (int16_t)(vx + off_x - 7), (int16_t)(vy + off_y - 7), 0x406F, false);

    /* Compute 3D Euclidean range to map exit_pos and display at (vx+144, vy+52) in Color 9 ($F44 Red) */
    int dx = ((int)w->exit_pos[0] - (int)p->xpos) * 2;
    int dy = ((int)w->exit_pos[1] - (int)p->ypos) * 2;
    int dz = ((int)w->exit_pos[2] - (int)p->floor) * 2;
    uint32_t sq = (uint32_t)(dx * dx + dy * dy + dz * dz);
    uint16_t dist = 0;
    while ((dist + 1) * (dist + 1) <= sq && dist < 99) dist++;

    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6, vx, vy, (int16_t)(vx + 160), (int16_t)(vy + 103));
    HG_Font gf = *game_font;
    hg_font_set_color5(&gf, 9);
    char rbuf[3] = {0, 0, 0};
    hg_itoa_bu(dist, rbuf);
    hg_blit_text(&canvas, &gf, (const uint8_t *)rbuf, phrasebook, (int16_t)(vx + 144), (int16_t)(vy + 52), 0x4F, 1, 0);
}

/* Blit a Store item icon with authentic drop shadow (normal) or 4-way white highlight halo (newly picked up)!
 * (Exact port of .draw_item & .outline in Drawviews.s:1428-1504)
 */
static void blit_store_item_icon(const HG_BobCanvas *canvas, const uint8_t *items_gfx,
                                 uint8_t img_idx, int16_t x, int16_t y, bool outlined) {
    const uint8_t *blk_ptr = items_gfx + 18 + (size_t)img_idx * 14;
    int16_t bw = hg_sbe16(blk_ptr + 0), bh = hg_sbe16(blk_ptr + 2);
    int16_t xpos = hg_sbe16(blk_ptr + 4), ypos = hg_sbe16(blk_ptr + 6);
    int16_t ctrl = hg_sbe16(blk_ptr + 8);
    if (ctrl == 3 || bw <= 0 || bh <= 0) return;

    HG_Bob bob;
    hg_bob_from_amiga(&bob, items_gfx, items_gfx);
    bob.width      = (uint16_t)bw;
    bob.height     = (uint16_t)bh;
    bob.control    = (ctrl == 1) ? 1 : 0;
    bob.image_data = items_gfx + hg_be32(blk_ptr + 10);
    int16_t dx = (int16_t)(x + xpos);
    int16_t dy = (int16_t)(y + ypos);

    if (!outlined) {
        /* Authentic +2,+2 dark teal shadow (color 20: {2,2,3,2,3,2}) */
        bob.plane_op[0] = HG_BOB_CLEAR; bob.plane_op[1] = HG_BOB_CLEAR;
        bob.plane_op[2] = HG_BOB_SET;   bob.plane_op[3] = HG_BOB_CLEAR;
        bob.plane_op[4] = HG_BOB_SET;   bob.plane_op[5] = HG_BOB_CLEAR;
        hg_draw_bob(canvas, &bob, (int16_t)(dx + 2), (int16_t)(dy + 2), 0x407F);
    } else {
        /* Authentic 4-way crisp off-white highlight halo (color 1: {3,2,2,2,2,2}) */
        bob.plane_op[0] = HG_BOB_SET;   bob.plane_op[1] = HG_BOB_CLEAR;
        bob.plane_op[2] = HG_BOB_CLEAR; bob.plane_op[3] = HG_BOB_CLEAR;
        bob.plane_op[4] = HG_BOB_CLEAR; bob.plane_op[5] = HG_BOB_CLEAR;
        hg_draw_bob(canvas, &bob, (int16_t)(dx - 1), dy,               0x407F);
        hg_draw_bob(canvas, &bob, dx,                (int16_t)(dy - 1), 0x407F);
        hg_draw_bob(canvas, &bob, (int16_t)(dx + 1), dy,               0x407F);
        hg_draw_bob(canvas, &bob, dx,                (int16_t)(dy + 1), 0x407F);
    }

    int img_planes = (bob.mask_plane >= 1 && bob.mask_plane <= 5) ? bob.mask_plane : 5;
    for (int i = 0; i < img_planes; i++) bob.plane_op[i] = HG_BOB_COPY;
    for (int i = img_planes; i < 6; i++) bob.plane_op[i] = HG_BOB_CLEAR;
    hg_draw_bob(canvas, &bob, dx, dy, 0x407F);
}

/* Render Window 1 (Inventory / Store) or Window 6 (Item Info) for player p */
static void render_player_window1_store(HG_MapWorld *w, const HG_PlayerState *p,
                                        const uint8_t *game_fast, size_t game_fast_sz,
                                        const uint8_t *items_gfx, size_t items_gfx_sz,
                                        const HG_Font *game_font, const uint8_t *phrasebook,
                                        uint8_t *views_buf) {
    (void)items_gfx_sz;
    int16_t vx = p->view_xoffset;
    int16_t vy = p->view_yoffset;
    HG_BobCanvas canvas;

    /* 1. Draw backpack items on the left (Drawviews.s:1316-1395: inven_posn centered at vy+55, clipped to vx..vx+80, vy+18..vy+93) */
    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6,
                      vx, (int16_t)(vy + 18),
                      (int16_t)(vx + 80), (int16_t)(vy + 93));
    for (int rel = -3; rel <= 3; rel++) {
        int slot = (int)p->inven_posn + rel;
        if (slot >= 0 && slot < 30 && p->store_items[slot] != 0) {
            /* If middle slot is currently gliding from hand->backpack during swap animation, draw it in step 2b across full pane */
            if (rel == 0 && p->inven_swap_ticks > 0 && (p->inven_swap_dir == -1 || p->inven_swap_dir == 2)) continue;
            uint8_t item_id = p->store_items[slot];
            uint8_t img_idx = (uint8_t)(item_id - 1);
            if (game_fast_sz >= 103308 + (size_t)item_id * 286) {
                img_idx = (game_fast + 103308 + (item_id - 1) * 286)[255];
            }
            blit_store_item_icon(&canvas, items_gfx, img_idx,
                                 (int16_t)(vx + 33), (int16_t)(vy + 55 + rel * 14 + p->inven_scroll_px),
                                 p->store_outlined[slot] != 0);
        }
    }

    /* 2. Draw equipped item in hand on the right + smooth backpack<->hand swap glide + header/footer text */
    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6,
                      (int16_t)(vx + 2), (int16_t)(vy + 18),
                      (int16_t)(vx + 148), (int16_t)(vy + 93));
    if (p->inven_swap_ticks > 0 && (p->inven_swap_dir == -1 || p->inven_swap_dir == 2)) {
        /* Item gliding from hand (vx+116) into middle backpack slot (vx+33) */
        uint8_t s_id = p->store_items[p->inven_posn];
        if (s_id != 0 && game_fast_sz >= 103308 + (size_t)s_id * 286) {
            uint8_t s_img = (game_fast + 103308 + (s_id - 1) * 286)[255];
            int16_t anim_x = (int16_t)(vx + 33 + ((int)p->inven_swap_ticks * 83) / 6);
            blit_store_item_icon(&canvas, items_gfx, s_img, anim_x, (int16_t)(vy + 55), p->store_outlined[p->inven_posn] != 0);
        }
    }
    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6, 0, 0, 320, 211);
    if (p->using_item != 0 && game_fast_sz >= 103308 + (size_t)p->using_item * 286) {
        const uint8_t *item_rec = (game_fast + 103308) + (p->using_item - 1) * 286;
        uint8_t img_idx = item_rec[255];
        int16_t hand_x = (int16_t)(vx + 116);
        if (p->inven_swap_ticks > 0 && (p->inven_swap_dir == 1 || p->inven_swap_dir == 2)) {
            /* Item gliding from middle backpack slot (vx+33) into hand (vx+116) */
            hand_x = (int16_t)(vx + 116 - ((int)p->inven_swap_ticks * 83) / 6);
        }
        blit_store_item_icon(&canvas, items_gfx, img_idx, hand_x, (int16_t)(vy + 54), p->using_outlined != 0);

        uint8_t h1[16], h2[16], f1[16], f2[16];
        memcpy(h1, item_rec + 0,  16); h1[15] = 0;
        memcpy(h2, item_rec + 16, 16); h2[15] = 0;
        memcpy(f1, item_rec + 32, 16); f1[15] = 0;
        memcpy(f2, item_rec + 48, 16); f2[15] = 0;

        HG_Font gf = *game_font;
        hg_font_set_color5(&gf, 17);
        gf.plane_op[5] = HG_BOB_SET;

        hg_blit_text(&canvas, &gf, h1, phrasebook, (int16_t)(vx + 2), (int16_t)(vy + 22), 0x7F, 1, 0);
        hg_blit_text(&canvas, &gf, h2, phrasebook, (int16_t)(vx + 2), (int16_t)(vy + 29), 0x7F, 1, 0);

        if (f1[2] != '~') {
            if (f1[2] != 127 && f1[2] != '*') {
                if (f1[3] == ' ')      f1[2] = (uint8_t)('0' + (p->using_ammo % 10));
                else if (f1[4] == ' ') hg_itoa_bu(p->using_ammo, (char *)(f1 + 2));
                else if (f1[5] == ' ') hg_itoa_3u(p->using_ammo, (char *)(f1 + 2));
            }
            hg_blit_text(&canvas, &gf, f1, phrasebook, (int16_t)(vx + 2), (int16_t)(vy + 76), 0x7F, 1, 0);
        }
        if (f2[2] != '~') {
            if (f2[2] != 127) {
                /* Exact Drawviews.s:1628-1633: ((inven_item_damage << 8) * 100) / item_maxdamage */
                uint16_t max_dmg = hg_be16(item_rec + 258);
                uint16_t pct = (max_dmg > 0) ? (uint16_t)((((uint32_t)p->using_damage << 8) * 100U) / (uint32_t)max_dmg) : 0;
                if (pct > 99) pct = 99;
                hg_itoa_bu(pct, (char *)(f2 + 2));
            }
            hg_blit_text(&canvas, &gf, f2, phrasebook, (int16_t)(vx + 2), (int16_t)(vy + 83), 0x7F, 1, 0);
        }

        /* 3. If window_type == 6 (Item Info Encyclopedia Overlay), draw window 5 & 10 info lines! */
        if (p->window_type == 6) {
            const uint8_t *windows_base = game_fast + 58024;
            uint32_t win5_off = hg_be32(windows_base + 5 * 4);
            hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6,
                              (int16_t)(vx + 1), (int16_t)(vy + 18),
                              (int16_t)(vx + 80), (int16_t)(vy + 93));
            HG_Bob w5bob;
            hg_bob_from_amiga(&w5bob, windows_base + win5_off, windows_base + win5_off);
            hg_draw_bob(&canvas, &w5bob, vx, (int16_t)(vy + 18), 0x3F);

            hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6, 0, 0, 320, 211);
            HG_Font inf_f = *game_font;
            hg_font_set_color5(&inf_f, 1); /* Color 1 Off-White */
            for (int line = 0; line < 10; line++) {
                uint8_t info_line[20];
                memcpy(info_line, item_rec + 64 + line * 19, 19);
                info_line[19] = 0;
                for (int c = 2; c < 19; c++) {
                    if (info_line[c] == 127) info_line[c] = ' ';
                }
                hg_blit_text(&canvas, &inf_f, info_line, phrasebook,
                             (int16_t)(vx + 1), (int16_t)(vy + 20 + line * 7), 0x5F, 1, 0);
            }
        }
    }
}

/* Render Window 3 (Character Status & 4-pass Embossed 3D Silhouette) for player p */
static void render_player_window3_stats(HG_MapWorld *w, const HG_PlayerState *p,
                                        const HG_Font *game_font, const uint8_t *phrasebook,
                                        uint8_t *views_buf) {
    int16_t vx = p->view_xoffset;
    int16_t vy = p->view_yoffset;
    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, views_buf, 40, 212, 6,
                      (int16_t)(vx + 2), (int16_t)(vy + 14),
                      (int16_t)(vx + 158), (int16_t)(vy + 98));

    uint32_t pl_off = hg_be32(w->misc_gfx + p->player_num * 16);
    if (pl_off + 18 + 45 * 14 <= w->misc_gfx_sz) {
        const uint8_t *pl_bob_ptr = w->misc_gfx + pl_off;
        const uint8_t *blk44 = pl_bob_ptr + 18 + 44 * 14;
        HG_Bob hbob;
        hg_bob_from_amiga(&hbob, pl_bob_ptr, pl_bob_ptr);
        hbob.width      = hg_be16(blk44 + 0);
        hbob.height     = hg_be16(blk44 + 2);
        hbob.control    = 0;
        hbob.image_data = pl_bob_ptr + hg_be32(blk44 + 10);
        hbob.plane_op[5]= HG_BOB_NO_DRAW;

        hbob.plane_op[0] = 3; hbob.plane_op[1] = 2; hbob.plane_op[2] = 3; hbob.plane_op[3] = 2; hbob.plane_op[4] = 3;
        hg_draw_bob(&canvas, &hbob, (int16_t)(vx + 19), (int16_t)(vy + 25), 0x5F);

        hbob.plane_op[0] = 2; hbob.plane_op[1] = 2; hbob.plane_op[2] = 3; hbob.plane_op[3] = 2; hbob.plane_op[4] = 3;
        hg_draw_bob(&canvas, &hbob, (int16_t)(vx + 18), (int16_t)(vy + 24), 0x5F);

        hbob.plane_op[0] = 3; hbob.plane_op[1] = 3; hbob.plane_op[2] = 2; hbob.plane_op[3] = 2; hbob.plane_op[4] = 3;
        hg_draw_bob(&canvas, &hbob, (int16_t)(vx + 17), (int16_t)(vy + 23), 0x5F);

        hbob.plane_op[0] = 1; hbob.plane_op[1] = 1; hbob.plane_op[2] = 1; hbob.plane_op[3] = 1; hbob.plane_op[4] = 2;
        hg_draw_bob(&canvas, &hbob, (int16_t)(vx + 16), (int16_t)(vy + 22), 0x5F);
    }

    HG_Font gf = *game_font;
    /* 1. Name (+55, +20) in Color 2 ($A98 Tan) */
    hg_font_set_color5(&gf, 2);
    hg_blit_text(&canvas, &gf, (const uint8_t *)p->name, phrasebook, (int16_t)(vx + 55), (int16_t)(vy + 20), 0x5F, 1, 0);

    /* 2. Sex (+113, +20) in Color 17 ($8BA Cyan): PHRASE 246..248 */
    hg_font_set_color5(&gf, 17);
    uint8_t sex_phrase = (uint8_t)(246 + (p->gender <= 2 ? p->gender : 2));
    const uint8_t sex_str[] = {HG_TEXT_PHRASEBOOK, 0, sex_phrase, HG_TEXT_ENDTEXT};
    hg_blit_text(&canvas, &gf, sex_str, phrasebook, (int16_t)(vx + 113), (int16_t)(vy + 20), 0x5F, 1, 0);

    /* 3. Class (+55, +29) in Color 13 ($962 Gold) */
    hg_font_set_color5(&gf, 13);
    if (p->char_class <= 10) {
        const uint8_t cls_str[] = {HG_TEXT_PHRASEBOOK, 0, (uint8_t)(249 + p->char_class), HG_TEXT_ENDTEXT};
        hg_blit_text(&canvas, &gf, cls_str, phrasebook, (int16_t)(vx + 55), (int16_t)(vy + 29), 0x5F, 1, 0);
    } else if (p->char_class == 11) {
        const uint8_t cls_str[] = {HG_TEXT_PHRASEBOOK, 0, 255, HG_TEXT_ENDTEXT};
        hg_blit_text(&canvas, &gf, cls_str, phrasebook, (int16_t)(vx + 55), (int16_t)(vy + 29), 0x5F, 1, 0);
    } else if (p->char_class == 12 || p->char_class == 13) {
        uint16_t pid = (uint16_t)(260 + (p->char_class - 12));
        const uint8_t cls_str[] = {HG_TEXT_PHRASEBOOK, (uint8_t)(pid >> 8), (uint8_t)(pid & 0xFFU), HG_TEXT_ENDTEXT};
        hg_blit_text(&canvas, &gf, cls_str, phrasebook, (int16_t)(vx + 55), (int16_t)(vy + 29), 0x5F, 1, 0);
    } else {
        static const char *extra_cls[4] = {"Porn King", "Borg", "Early Cyborg", "Barbarella"};
        hg_blit_text(&canvas, &gf, (const uint8_t *)extra_cls[(p->char_class - 14) & 3], phrasebook,
                     (int16_t)(vx + 55), (int16_t)(vy + 29), 0x5F, 1, 0);
    }

    /* 4. Race (+113, +29) in Color 17 ($8BA Cyan): PHRASE 241..245 */
    hg_font_set_color5(&gf, 17);
    if (p->race <= 4) {
        const uint8_t race_str[] = {HG_TEXT_PHRASEBOOK, 0, (uint8_t)(241 + p->race), HG_TEXT_ENDTEXT};
        hg_blit_text(&canvas, &gf, race_str, phrasebook, (int16_t)(vx + 113), (int16_t)(vy + 29), 0x5F, 1, 0);
    }

    /* 5..9. Numeric Stats in Color 1 ($EDC Off-White), or Color 9 (Red) when poisoned/overburdened (Drawviews.s:2205-2244) */
    char num_buf[7] = {' ', ' ', ' ', ' ', ' ', ' ', 0};

    hg_font_set_color5(&gf, (p->poisoned_strength > 0) ? 9 : 1);
    hg_itoa_wu((uint16_t)(p->fitness / 655), num_buf);
    hg_blit_text(&canvas, &gf, (const uint8_t *)num_buf, phrasebook, (int16_t)(vx + 111), (int16_t)(vy + 41), 0x5F, 1, 0);

    hg_font_set_color5(&gf, 1);
    hg_itoa_wu(p->physique, num_buf);
    hg_blit_text(&canvas, &gf, (const uint8_t *)num_buf, phrasebook, (int16_t)(vx + 114), (int16_t)(vy + 51), 0x5F, 1, 0);

    hg_itoa_wu(p->agility, num_buf);
    hg_blit_text(&canvas, &gf, (const uint8_t *)num_buf, phrasebook, (int16_t)(vx + 114), (int16_t)(vy + 61), 0x5F, 1, 0);

    hg_itoa_wu(p->experience, num_buf);
    hg_blit_text(&canvas, &gf, (const uint8_t *)num_buf, phrasebook, (int16_t)(vx + 114), (int16_t)(vy + 71), 0x5F, 1, 0);

    hg_font_set_color5(&gf, p->tooheavy ? 9 : 1);
    hg_itoa_wu((uint16_t)(p->weight / 1000), num_buf);
    hg_blit_text(&canvas, &gf, (const uint8_t *)num_buf, phrasebook, (int16_t)(vx + 104), (int16_t)(vy + 81), 0x5F, 1, 0);
}

void hg_map_render_frame(HG_MapWorld *w,
                         const uint8_t *game_fast, size_t game_fast_sz,
                         const uint8_t *items_gfx, size_t items_gfx_sz,
                         const HG_Font *game_font,
                         const uint8_t *phrasebook,
                         const HG_ScrollyState *scrolly,
                         int frame_tick,
                         uint32_t *out_argb_320x256) {
    if (game_fast && game_fast_sz > 103308) {
        w->items_table    = game_fast + 103308;
        w->items_table_sz = game_fast_sz - 103308;
    }

    static uint8_t views_buf[6 * 40 * 212];
    static uint8_t exp_mask[40 * 212];
    static uint8_t flash_mask[40 * 212];
    memset(views_buf, 0, sizeof(views_buf));
    memset(exp_mask, 0, sizeof(exp_mask));
    memset(flash_mask, 0, sizeof(flash_mask));

    const uint8_t *windows_base = game_fast + 58024;
    uint32_t win_offs[6];
    for (int i = 0; i < 6; i++) win_offs[i] = hg_be32(windows_base + i * 4);

    HG_BobCanvas full_canvas;
    hg_bob_set_canvas(&full_canvas, views_buf, 40, 212, 6, 0, 0, 320, 212);

    const uint32_t face_table_off = (uint32_t)misc_idx(w, 53) * 4U;
    int max_p = (w->num_players == 3) ? 3 : 4;

    for (int p = 0; p < max_p; p++) {
        const HG_PlayerState *ps = &w->players[p];
        int16_t vx = ps->view_xoffset;
        int16_t vy = ps->view_yoffset;

        /* 1. Draw outer window frame (0=3D View, 1=Store, 2=DTS, 3=Stats, 5=R.I.P. & 7=EXITED use frame 4) */
        int frame_win = (ps->window_type == 6) ? 1 :
                        ((ps->window_type == 5 || ps->window_type == 7) ? 4 : (ps->window_type <= 3 ? ps->window_type : 0));
        HG_Bob wbob;
        hg_bob_from_amiga(&wbob, windows_base + win_offs[frame_win], windows_base + win_offs[frame_win]);
        if (ps->window_type == 5 || ps->window_type == 7) {
            /* set_window5_colour(%101) (Drawviews.s:1048-1072): window 4 is a solid mask drawn in colour 5 */
            wbob.plane_op[0] = HG_BOB_SET;   wbob.plane_op[1] = HG_BOB_CLEAR;
            wbob.plane_op[2] = HG_BOB_SET;   wbob.plane_op[3] = HG_BOB_CLEAR;
            wbob.plane_op[4] = HG_BOB_CLEAR; wbob.plane_op[5] = HG_BOB_CLEAR;
        }
        hg_draw_bob(&full_canvas, &wbob, vx, vy, 0x3F);

        /* 2. Draw window content */
        if (ps->window_type == 5) {
            /* R.I.P. Tombstone (window6 in Drawviews.s:2350-2390: rip_bob = index 44 at vx+23, vy+22) */
            draw_table_block(&full_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 44), 0, 0,
                             (int16_t)(vx + 23), (int16_t)(vy + 22), 0x003F, true);
        } else if (ps->window_type == 7) {
            /* Level Exit (window7 in Drawviews.s:2393-2501: exit_bob = index 63 at vx, vy+22) */
            draw_table_block(&full_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 63), 0, 0,
                             vx, (int16_t)(vy + 22), 0x003F, true);
            HG_Font gf = *game_font;
            hg_font_set_color5(&gf, 20);
            static const uint8_t line1[] = "FIRE OR CLICK";
            static const uint8_t line2[] = "TO RETURN";
            hg_blit_text(&full_canvas, &gf, line1, phrasebook, (int16_t)(vx + 38), (int16_t)(vy + 79), 0x5F, 1, 0);
            hg_blit_text(&full_canvas, &gf, line2, phrasebook, (int16_t)(vx + 48), (int16_t)(vy + 87), 0x5F, 1, 0);
            if (ps->blocked_count > 0) {
                draw_table_block(&full_canvas, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 59), 0, 0,
                                 (int16_t)(vx + 3), (int16_t)(vy + 60), 0x00FF, true);
            }
        } else if (ps->window_type == 0) {
            if (ps->fire_flash_dur > 0 && ps->fire_flash_col != 0) {
                /* Exact Drawviews.s:573-584 & 1005-1029 (flash_view):
                 * Fill 142x84 3D interior with fire_flash_col BEFORE drawing compass & face portrait! */
                static const uint8_t k_blank_flash[20 * 84] = {0};
                HG_BobCanvas fcanv;
                hg_bob_set_canvas(&fcanv, views_buf, 40, 212, 6,
                                  (int16_t)(vx + 2), (int16_t)(vy + 14),
                                  (int16_t)(vx + 144), (int16_t)(vy + 98));
                HG_Bob fbob;
                memset(&fbob, 0, sizeof(fbob));
                fbob.image_data = k_blank_flash;
                fbob.width      = 160;
                fbob.height     = 84;
                fbob.mask_plane = 6;
                fbob.clip       = 1;
                uint8_t fc = ps->fire_flash_col;
                for (int pl = 0; pl < 5; pl++) fbob.plane_op[pl] = ((fc >> pl) & 1U) ? HG_BOB_SET : HG_BOB_CLEAR;
                fbob.plane_op[5] = (fc == 9) ? HG_BOB_CLEAR : HG_BOB_SET; /* Full bright color (9->$F00 red, 8->$371 green, 1->$EDC white) */
                hg_draw_bob(&fcanv, &fbob, (int16_t)(vx + 2), (int16_t)(vy + 14), 0x3F);

                /* Keep compass visible on top of flash (Drawviews.s:584 -> .no_view -> compass at dx0=vx+2, dy0=vy+14) */
                draw_table_block(&fcanv, w->misc_gfx, w->misc_gfx_sz,
                                 misc_idx(w, 28), ps->direction & 3, 0,
                                 (int16_t)(vx + 2), (int16_t)(vy + 14), 0x003F, true);
            } else {
                render_player_window0_3d(w, ps, views_buf, exp_mask, flash_mask);
            }
            /* Claws / Big Claws melee slash overlays (Drawviews.s:636-667: redraw_temp=%1111111 -> lit=false -> color 9 $F00 pure red!) */
            if (ps->claw_count > 0 || ps->bigclaw_count > 0) {
                HG_BobCanvas ccanv;
                hg_bob_set_canvas(&ccanv, views_buf, 40, 212, 6,
                                  (int16_t)(vx + 2), (int16_t)(vy + 14),
                                  (int16_t)(vx + 144), (int16_t)(vy + 98));
                if (ps->claw_count > 0) {
                    draw_table_block(&ccanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 42), 0, 0,
                                     (int16_t)(vx + 2 - 20 + ps->claw_xoff), (int16_t)(vy + 14), 0x007F, false);
                }
                if (ps->bigclaw_count > 0) {
                    draw_table_block(&ccanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 43), 0, 0,
                                     (int16_t)(vx + 2 - 32 + ps->claw_xoff), (int16_t)(vy + 16), 0x007F, false);
                }
            }
        } else if (ps->window_type == 1 || ps->window_type == 6) {
            render_player_window1_store(w, ps, game_fast, game_fast_sz, items_gfx, items_gfx_sz,
                                        game_font, phrasebook, views_buf);
        } else if (ps->window_type == 2) {
            render_player_window2_dts(w, ps, game_font, phrasebook, frame_tick, views_buf);
        } else if (ps->window_type == 3) {
            render_player_window3_stats(w, ps, game_font, phrasebook, views_buf);
        }

        /* 2b. Authentic in-viewport Psi-Amp Status Icons (icon1..5_bob = 46..50) & LOCKED / REQUIRES / USING / WARNING overlays (Drawviews.s:688-895, 1076-1230) */
        if (ps->window_type == 0) {
            HG_BobCanvas ocanv;
            hg_bob_set_canvas(&ocanv, views_buf, 40, 212, 6,
                              (int16_t)(vx + 2), (int16_t)(vy + 14),
                              (int16_t)(vx + 144), (int16_t)(vy + 98));

            /* Draw active Psi-Amp status icons right-to-left starting at vx, vy (Drawviews.s:685-711) */
            int16_t ix = vx;
            const bool active_icons[5] = {
                ps->spell_shield != 0,
                ps->spell_weights != 0,
                ps->spell_wings != 0,
                ps->spell_water != 0,
                ps->spell_immu != 0
            };
            for (int ic = 0; ic < 5; ic++) {
                if (active_icons[ic]) {
                    draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 46 + ic), 0, 0, ix, vy, 0x003F, true);
                    ix = (int16_t)(ix - 17);
                }
            }
            if (ps->lock_count > 0) {
                if (ps->lock_key == 0) {
                    /* locked2_bob (index 39): "LOCKED" */
                    draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 39), 0, 0,
                                     (int16_t)(vx - 45), (int16_t)(vy + 23), 0x00FF, true);
                } else {
                    /* locked_bob (index 38): "REQUIRES" + required key item icon */
                    draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 38), 0, 0,
                                     (int16_t)(vx - 46), (int16_t)(vy + 23), 0x00FF, true);
                    if (items_gfx && w->items_table && (size_t)ps->lock_key * 286 <= w->items_table_sz) {
                        uint8_t img_idx = w->items_table[(size_t)(ps->lock_key - 1) * 286 + 255];
                        const uint8_t *blk_ptr = items_gfx + 18 + (size_t)img_idx * 14;
                        int16_t bw = hg_sbe16(blk_ptr + 0), bh = hg_sbe16(blk_ptr + 2);
                        int16_t bx = hg_sbe16(blk_ptr + 4), by = hg_sbe16(blk_ptr + 6);
                        if (bw > 0 && bh > 0) {
                            HG_Bob kbob;
                            hg_bob_from_amiga(&kbob, items_gfx, items_gfx);
                            kbob.width = (uint16_t)bw; kbob.height = (uint16_t)bh;
                            kbob.control = (hg_sbe16(blk_ptr + 8) == 1) ? 1 : 0;
                            kbob.image_data = items_gfx + hg_be32(blk_ptr + 10);
                            kbob.plane_op[0] = HG_BOB_SET;   kbob.plane_op[1] = HG_BOB_CLEAR;
                            kbob.plane_op[2] = HG_BOB_SET;   kbob.plane_op[3] = HG_BOB_CLEAR;
                            kbob.plane_op[4] = HG_BOB_CLEAR; kbob.plane_op[5] = HG_BOB_SET;
                            hg_draw_bob(&ocanv, &kbob, (int16_t)(vx + 29 + bx), (int16_t)(vy + 84 + by), 0x00FF);
                            int img_p = (kbob.mask_plane >= 1 && kbob.mask_plane <= 5) ? kbob.mask_plane : 5;
                            for (int kp = 0; kp < img_p; kp++) kbob.plane_op[kp] = HG_BOB_COPY;
                            for (int kp = img_p; kp < 5; kp++) kbob.plane_op[kp] = HG_BOB_CLEAR;
                            kbob.plane_op[5] = HG_BOB_SET;
                            hg_draw_bob(&ocanv, &kbob, (int16_t)(vx + 27 + bx), (int16_t)(vy + 82 + by), 0x00FF);
                        }
                    }
                }
            }
            if (ps->used_count > 0) {
                /* locked_bob (38) + used_bob (58): "USING" + used key item icon */
                draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 38), 0, 0,
                                 (int16_t)(vx - 46), (int16_t)(vy + 23), 0x00FF, true);
                draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, misc_idx(w, 58), 0, 0,
                                 (int16_t)(vx - 46), (int16_t)(vy + 23), 0x00FF, true);
                if (ps->used_key != 0 && items_gfx && w->items_table && (size_t)ps->used_key * 286 <= w->items_table_sz) {
                    uint8_t img_idx = w->items_table[(size_t)(ps->used_key - 1) * 286 + 255];
                    const uint8_t *blk_ptr = items_gfx + 18 + (size_t)img_idx * 14;
                    int16_t bw = hg_sbe16(blk_ptr + 0), bh = hg_sbe16(blk_ptr + 2);
                    int16_t bx = hg_sbe16(blk_ptr + 4), by = hg_sbe16(blk_ptr + 6);
                    if (bw > 0 && bh > 0) {
                        HG_Bob kbob;
                        hg_bob_from_amiga(&kbob, items_gfx, items_gfx);
                        kbob.width = (uint16_t)bw; kbob.height = (uint16_t)bh;
                        kbob.control = (hg_sbe16(blk_ptr + 8) == 1) ? 1 : 0;
                        kbob.image_data = items_gfx + hg_be32(blk_ptr + 10);
                        kbob.plane_op[0] = HG_BOB_SET;   kbob.plane_op[1] = HG_BOB_CLEAR;
                        kbob.plane_op[2] = HG_BOB_SET;   kbob.plane_op[3] = HG_BOB_CLEAR;
                        kbob.plane_op[4] = HG_BOB_CLEAR; kbob.plane_op[5] = HG_BOB_SET;
                        hg_draw_bob(&ocanv, &kbob, (int16_t)(vx + 29 + bx), (int16_t)(vy + 84 + by), 0x00FF);
                        int img_p = (kbob.mask_plane >= 1 && kbob.mask_plane <= 5) ? kbob.mask_plane : 5;
                        for (int kp = 0; kp < img_p; kp++) kbob.plane_op[kp] = HG_BOB_COPY;
                        for (int kp = img_p; kp < 5; kp++) kbob.plane_op[kp] = HG_BOB_CLEAR;
                        kbob.plane_op[5] = HG_BOB_SET;
                        hg_draw_bob(&ocanv, &kbob, (int16_t)(vx + 27 + bx), (int16_t)(vy + 82 + by), 0x00FF);
                    }
                }
            }
        }
        if (ps->window_type == 0 || ps->window_type == 1) {
            HG_BobCanvas ocanv;
            hg_bob_set_canvas(&ocanv, views_buf, 40, 212, 6,
                              (int16_t)(vx + 2), (int16_t)(vy + 14),
                              (int16_t)(vx + 144), (int16_t)(vy + 98));
            /* Row 1 (vy+26): NO AMMO (51), NO ROOM (41), or TOO HEAVY (40) */
            int row1_bob = (ps->noammo_count > 0) ? misc_idx(w, 51) :
                           ((ps->noroom_count > 0) ? misc_idx(w, 41) :
                            ((ps->heavy_count > 0 || ps->tooheavy) ? misc_idx(w, 40) : -1));
            if (row1_bob >= 0) {
                draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, row1_bob, 0, 0,
                                 (int16_t)(vx + 3), (int16_t)(vy + 26), 0x00FF, true);
            }
            if (ps->window_type == 0) {
                /* Row 2 (vy+43): DROWNING (66), POISONED (67), or LOW FITNESS WARNING (37) */
                bool low_fit_warn = (ps->fitness <= 20U * 655U) && ((frame_tick & 0x3F) >= 32);
                int row2_bob = (ps->drowning_count > 0) ? misc_idx(w, 66) :
                               ((ps->poisoned != 0) ? misc_idx(w, 67) :
                                (low_fit_warn ? misc_idx(w, 37) : -1));
                if (row2_bob >= 0) {
                    draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, row2_bob, 0, 0,
                                     (int16_t)(vx + 3), (int16_t)(vy + 43), 0x00FF, true);
                }
                /* Row 3 (vy+60): ACTIVE sentry (active_bob=6 in exgfx), BLOCKED (59), BLOCKED2 (60), or INVALID (61) */
                if (ps->active_count > 0 && w->ex_gfx) {
                    draw_table_block(&ocanv, w->ex_gfx, w->ex_gfx_sz, 6, 0, 0,
                                     (int16_t)(vx + 3), (int16_t)(vy + 60), 0x00FF, true);
                } else {
                    int row3_bob = (ps->blocked_count > 0) ? misc_idx(w, 59) :
                                   ((ps->blocked2_count > 0) ? misc_idx(w, 60) :
                                    ((ps->invalid_count > 0) ? misc_idx(w, 61) : -1));
                    if (row3_bob >= 0) {
                        draw_table_block(&ocanv, w->misc_gfx, w->misc_gfx_sz, row3_bob, 0, 0,
                                         (int16_t)(vx + 3), (int16_t)(vy + 60), 0x00FF, true);
                    }
                }
            }
        }

        /* 3. Draw mercenary portrait tab, leader badge, and fitness bar ONLY for living non-exited players (Drawviews.s:278-332, Main.s:1585-1591)!
         *    When dead (window_type == 5 MIA/R.I.P.) or exited (window_type == 7), NONE of these are drawn!
         */
        if (ps->window_type != 5 && ps->window_type != 7 && !ps->dead) {
            uint32_t face_off = hg_be32(w->misc_gfx + face_table_off + p * 4);
            int face_blk = (ps->window_type == 0) ? 0 : 1;
            if (ps->window_type == 1 || ps->window_type == 6) {
                HG_BobCanvas fcanv;
                hg_bob_set_canvas(&fcanv, views_buf, 40, 212, 6, vx, vy, (int16_t)(vx + 32), (int16_t)(vy + 10));
                hg_blit_block(&fcanv, w->misc_gfx + face_off, face_blk, vx, vy, 0x007F);
            } else if (ps->window_type == 2) {
                HG_BobCanvas fcanv;
                hg_bob_set_canvas(&fcanv, views_buf, 40, 212, 6, vx, vy, (int16_t)(vx + 48), (int16_t)(vy + 10));
                hg_blit_block(&fcanv, w->misc_gfx + face_off, face_blk, vx, vy, 0x00DF);
            } else {
                hg_blit_block(&full_canvas, w->misc_gfx + face_off, face_blk, vx, vy, 0x80BF);
            }

            uint32_t leader_off = hg_be32(w->misc_gfx + (size_t)misc_idx(w, ps->in_team ? 35 : 36) * 4U);
            HG_Bob lbob;
            hg_bob_from_amiga(&lbob, w->misc_gfx + leader_off, w->misc_gfx + leader_off);
            lbob.image_data = w->misc_gfx + leader_off + 18;
            int16_t lx_off = (frame_win == 0) ? 145 : ((frame_win == 2) ? 143 : 147);
            hg_draw_bob(&full_canvas, &lbob, (int16_t)(vx + lx_off), (int16_t)(vy + 11), 0x1F);

            /* 4. Draw green/red fitness bar at (vx+112, vy+5) */
            const uint32_t plane_sz = 40 * 212;
            uint32_t bar_off = (uint32_t)vy * 40 + (uint32_t)(vx >> 3) + 5 * 40 + 14;
            int health_bits = (ps->fitness * 31) / 65535;
            uint32_t red_mask = (health_bits >= 31) ? 0 : (0xFFFFFFFFU >> (health_bits + 1));
            hg_wbe32(views_buf + 3 * plane_sz + bar_off,      0xFFFFFFFFU);
            hg_wbe32(views_buf + 3 * plane_sz + bar_off + 40, 0xFFFFFFFFU);
            hg_wbe32(views_buf + 0 * plane_sz + bar_off,      red_mask);
            hg_wbe32(views_buf + 0 * plane_sz + bar_off + 40, red_mask);
        }
    }

    uint32_t logo_off = hg_be32(w->misc_gfx + (size_t)misc_idx(w, 57) * 4U);
    const uint8_t *logo_plane = (logo_off + 600 <= w->misc_gfx_sz) ? (w->misc_gfx + logo_off) : NULL;

    bool is_3d_view[4] = {false, false, false, false};
    bool has_sky[4]    = {false, false, false, false};
    for (int p = 0; p < max_p; p++) {
        is_3d_view[p] = (w->players[p].window_type == 0 && !w->players[p].dead);
        uint32_t pc3 = hg_map_get_cell3(w, w->players[p].cell_idx);
        bool flash_active = (w->players[p].fire_flash_dur > 0 && w->players[p].fire_flash_col != 0);
        has_sky[p] = is_3d_view[p] && !flash_active && (((pc3 >> (24 + (w->players[p].direction & 3))) & 1U) != 0);
    }
    hg_composite_game_frame_ex(views_buf, exp_mask, flash_mask, scrolly ? scrolly->buffer : NULL, logo_plane,
                               frame_tick % 90, w->sky_num, is_3d_view, has_sky, (w->num_players == 3),
                               w->is_ocs, out_argb_320x256);

    /* Authentic CD32 Hardware Health Bar Flash (Sprites 6 & 7, 32x17 starburst at GameChip+49576)
     * + Weapon Fire Flare (muzzle_flash 64x40) & Bullet Impact Splat (muzzle_hit 16x16)
     * from GameChip.dat + 34112 (ColdStartup.s:1464-1791) + optional weapon/damage viewport flash!
     */
    for (int p = 0; p < max_p; p++) {
        HG_PlayerState *ps = &w->players[p];
        if (ps->dead) { ps->fire_visible = false; ps->fitness_flash_vis = false; continue; }
        int vy_scr = (ps->view_yoffset < 100) ? ps->view_yoffset : (ps->view_yoffset + 9); /* Bottom viewports: out_y = src_y + 9 (113 - 104) */

        /* 0. Health bar starburst flash (ColdStartup.s:1761-1791): works on ANY window (3D, Store, DTS, Stats)! */
        if (ps->fitness_flash_vis && w->game_chip) {
            static const uint32_t k_fit_pal[4] = {
                0x00000000U,
                0xFFFFFFFFU, /* color29 = $FFF bright white starburst */
                0xFF330000U, /* color30 = $300 */
                0xFF550000U  /* color31 = $500 */
            };
            bool fit_ocs = w->is_ocs || (w->game_chip_sz < 45000U);
            int fx_bar = ps->view_xoffset + 112;
            int fy_bar = vy_scr - 2;
            if (fit_ocs && w->game_chip_sz >= 31376U + 7834U) {
                const uint8_t *s67 = w->game_chip + 31376U + 50U + 3U * 1680U + 36U * 72U;
                for (int half = 0; half < 2; half++) {
                    const uint8_t *spr = s67 + (size_t)half * 76U;
                    int hx = fx_bar + half * 16;
                    for (int r = 0; r < 17; r++) {
                        int py = fy_bar + r;
                        if (py < 0 || py >= 256) continue;
                        uint16_t p0 = hg_be16(spr + 4 + r * 4 + 0);
                        uint16_t p1 = hg_be16(spr + 4 + r * 4 + 2);
                        if ((p0 | p1) == 0) continue;
                        uint32_t *dst_row = out_argb_320x256 + py * 320;
                        for (int c = 0; c < 16; c++) {
                            int bit = 15 - c;
                            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                            if (col == 0) continue;
                            int px = hx + c;
                            if (px >= 0 && px < 320) dst_row[px] = k_fit_pal[col];
                        }
                    }
                }
            } else if (!fit_ocs && w->game_chip_sz >= 49576U + 304U) {
                const uint8_t *s67 = w->game_chip + 49576U;
                for (int half = 0; half < 2; half++) {
                    const uint8_t *spr = s67 + (size_t)half * 152U;
                    int hx = fx_bar + half * 16;
                    for (int r = 0; r < 17; r++) {
                        int py = fy_bar + r;
                        if (py < 0 || py >= 256) continue;
                        uint32_t p0 = hg_be32(spr + 8 + r * 8 + 0);
                        uint32_t p1 = hg_be32(spr + 8 + r * 8 + 4);
                        if ((p0 | p1) == 0) continue;
                        uint32_t *dst_row = out_argb_320x256 + py * 320;
                        for (int c = 0; c < 16; c++) {
                            int bit = 31 - c;
                            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                            if (col == 0) continue;
                            int px = hx + c;
                            if (px >= 0 && px < 320) dst_row[px] = k_fit_pal[col];
                        }
                    }
                }
            }
            ps->fitness_flash_vis = false;
        }

        if (ps->window_type != 0) { ps->fire_visible = false; continue; }
        int fx0     = ps->view_xoffset + 2;
        int fy0_scr = vy_scr + 14;
        int fx1     = fx0 + 142;
        int fy1_scr = fy0_scr + 84;

        /* 2. Authentic CD32 Hardware Sprite Muzzle Flare (64x40) & Impact Splat (16x16)
         *    ONLY drawn when ps->fire_visible is true (1 frame ON, 3 frames OFF at 50Hz per ColdStartup.s hud!)
         *    muzzle_flash Y is FIXED (vy_scr + 58) — ONLY shifts horizontally by fire_x (ColdStartup.s:1596-1608)!
         */
        if (ps->fire_visible && ps->fire_anim >= 1 && ps->fire_anim <= 3 && w->game_chip) {
            /* Compute exact ColdStartup.s:1475-1517 gun_palette (col2 = fire_colour, col1 = fire_colour + $333, col3 = $FFF) */
            uint16_t fc2 = ps->fire_colour ? ps->fire_colour : 0xFF0;
            uint16_t r1 = (fc2 >> 8) & 0xF; if (r1) { r1 += 3; if (r1 > 0xF) r1 = 0xF; }
            uint16_t g1 = (fc2 >> 4) & 0xF; if (g1) { g1 += 3; if (g1 > 0xF) g1 = 0xF; }
            uint16_t b1 = (fc2     ) & 0xF; if (b1) { b1 += 3; if (b1 > 0xF) b1 = 0xF; }
            uint16_t fc1 = (uint16_t)((r1 << 8) | (g1 << 4) | b1);
            uint32_t gpal[4] = {
                0x00000000U,
                hg_amiga12_to_argb(fc1),
                hg_amiga12_to_argb(fc2),
                0xFFFFFFFFU
            };

            bool fe_ocs = w->is_ocs || (w->game_chip_sz < 45000U);
            if (fe_ocs && w->game_chip_sz >= 31376U + 7834U) {
                /* OCS fireeffects starts at GameChip+31376 with a 50-byte blank sprite header ($43f3e - $43f0c = 50)! */
                const uint8_t *fe_base = w->game_chip + 31376U;
                size_t mf_off = 50U + (size_t)(ps->fire_anim - 1) * 1680U + (size_t)(ps->fire_frame % 5) * 336U;
                int sx0 = ps->view_xoffset + 73 - 16 + ps->fire_x;
                int sy0 = vy_scr + 51 + 8;

                /* OCS Left 16x40 half (+0) and Right 16x40 half (+168) */
                for (int half = 0; half < 2; half++) {
                    const uint8_t *spr = fe_base + mf_off + (size_t)half * 168U;
                    int hx = sx0 + half * 16;
                    for (int r = 0; r < 40; r++) {
                        int py = sy0 + r;
                        if (py < fy0_scr || py >= fy1_scr || py < 0 || py >= 256) continue;
                        uint16_t p0 = hg_be16(spr + 4 + r * 4 + 0);
                        uint16_t p1 = hg_be16(spr + 4 + r * 4 + 2);
                        if ((p0 | p1) == 0) continue;
                        uint32_t *dst_row = out_argb_320x256 + py * 320;
                        for (int c = 0; c < 16; c++) {
                            int bit = 15 - c;
                            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                            if (col == 0) continue;
                            int px = hx + c;
                            if (px >= fx0 && px < fx1) dst_row[px] = gpal[col];
                        }
                    }
                }
                if (ps->fire_splat && ps->fire_dist < 4) {
                    int ox = ps->fire_x, oy = ps->fire_y;
                    int dir9 = 8, dx_s = ox - 8, dy_s = oy - 8;
                    if (ox <= -8) {
                        if (oy <= -8)      { dir9 = 7; dx_s = ox - 16; dy_s = oy - 16; }
                        else if (oy >= 8)  { dir9 = 5; dx_s = ox - 16; dy_s = oy;      }
                        else               { dir9 = 6; dx_s = ox - 16; dy_s = oy - 8;  }
                    } else if (ox >= 8) {
                        if (oy <= -8)      { dir9 = 1; dx_s = ox;      dy_s = oy - 16; }
                        else if (oy >= 8)  { dir9 = 3; dx_s = ox;      dy_s = oy;      }
                        else               { dir9 = 2; dx_s = ox;      dy_s = oy - 8;  }
                    } else {
                        if (oy <= -8)      { dir9 = 0; dx_s = ox - 8;  dy_s = oy - 16; }
                        else if (oy >= 8)  { dir9 = 4; dx_s = ox - 8;  dy_s = oy;      }
                        else               { dir9 = 8; dx_s = ox - 8;  dy_s = oy - 8;  }
                    }
                    size_t hit_off = 50U + 3U * 1680U + (size_t)(ps->fire_dist * 9 + dir9) * 72U;
                    const uint8_t *hspr = fe_base + hit_off;
                    int hx0 = ps->view_xoffset + 73 + dx_s;
                    int hy0 = vy_scr + 57 + dy_s;
                    for (int r = 0; r < 16; r++) {
                        int py = hy0 + r;
                        if (py < fy0_scr || py >= fy1_scr || py < 0 || py >= 256) continue;
                        uint16_t p0 = hg_be16(hspr + 4 + r * 4 + 0);
                        uint16_t p1 = hg_be16(hspr + 4 + r * 4 + 2);
                        if ((p0 | p1) == 0) continue;
                        uint32_t *dst_row = out_argb_320x256 + py * 320;
                        for (int c = 0; c < 16; c++) {
                            int bit = 15 - c;
                            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                            if (col == 0) continue;
                            int px = hx0 + c;
                            if (px >= fx0 && px < fx1) dst_row[px] = gpal[col];
                        }
                    }
                }
                ps->fire_visible = false;
            } else if (!fe_ocs && w->game_chip_sz >= 34112U + 15464U) {
                const uint8_t *fe_base = w->game_chip + 34112U;
                size_t mf_off = 200U + (size_t)(ps->fire_anim - 1) * 3360U + (size_t)(ps->fire_frame % 5) * 672U;
                int sx0 = ps->view_xoffset + 73 - 32 + ps->fire_x;
                int sy0 = vy_scr + 51 - 1 + 8; /* Exact ColdStartup.s:1598-1608: NO fire_y on muzzle_flash! */

                /* Left 32x40 half (+0) and Right 32x40 half (+336) */
                for (int half = 0; half < 2; half++) {
                    const uint8_t *spr = fe_base + mf_off + (size_t)half * 336U;
                    int hx = sx0 + half * 32;
                    for (int r = 0; r < 40; r++) {
                        int py = sy0 + r;
                        if (py < fy0_scr || py >= fy1_scr || py < 0 || py >= 256) continue;
                        uint32_t p0 = hg_be32(spr + 8 + r * 8 + 0);
                        uint32_t p1 = hg_be32(spr + 8 + r * 8 + 4);
                        if ((p0 | p1) == 0) continue;
                        uint32_t *dst_row = out_argb_320x256 + py * 320;
                        for (int c = 0; c < 32; c++) {
                            int bit = 31 - c;
                            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                            if (col == 0) continue;
                            int px = hx + c;
                            if (px >= fx0 && px < fx1) dst_row[px] = gpal[col];
                        }
                    }
                }

                /* Bullet impact splat (muzzle_hit 16x16 sprite, ColdStartup.s:1628-1710) */
                if (ps->fire_splat && ps->fire_dist < 4) {
                    int ox = ps->fire_x, oy = ps->fire_y;
                    int dir9 = 8, dx_s = ox - 8, dy_s = oy - 8;
                    if (ox <= -8) {
                        if (oy <= -8)      { dir9 = 7; dx_s = ox - 16; dy_s = oy - 16; }
                        else if (oy >= 8)  { dir9 = 5; dx_s = ox - 16; dy_s = oy;      }
                        else               { dir9 = 6; dx_s = ox - 16; dy_s = oy - 8;  }
                    } else if (ox >= 8) {
                        if (oy <= -8)      { dir9 = 1; dx_s = ox;      dy_s = oy - 16; }
                        else if (oy >= 8)  { dir9 = 3; dx_s = ox;      dy_s = oy;      }
                        else               { dir9 = 2; dx_s = ox;      dy_s = oy - 8;  }
                    } else {
                        if (oy <= -8)      { dir9 = 0; dx_s = ox - 8;  dy_s = oy - 16; }
                        else if (oy >= 8)  { dir9 = 4; dx_s = ox - 8;  dy_s = oy;      }
                        else               { dir9 = 8; dx_s = ox - 8;  dy_s = oy - 8;  }
                    }
                    size_t hit_off = 200U + 3U * 3360U + (size_t)(ps->fire_dist * 9 + dir9) * 144U;
                    const uint8_t *hspr = fe_base + hit_off;
                    int hx0 = ps->view_xoffset + 73 + dx_s;
                    int hy0 = vy_scr + 57 + dy_s;
                    for (int r = 0; r < 16; r++) {
                        int py = hy0 + r;
                        if (py < fy0_scr || py >= fy1_scr || py < 0 || py >= 256) continue;
                        uint32_t p0 = hg_be32(hspr + 8 + r * 8 + 0);
                        uint32_t p1 = hg_be32(hspr + 8 + r * 8 + 4);
                        if ((p0 | p1) == 0) continue;
                        uint32_t *dst_row = out_argb_320x256 + py * 320;
                        for (int c = 0; c < 16; c++) {
                            int bit = 31 - c;
                            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                            if (col == 0) continue;
                            int px = hx0 + c;
                            if (px >= fx0 && px < fx1) dst_row[px] = gpal[col];
                        }
                    }
                }
                /* Clear one-shot visibility after rendering so flare is strictly 1 frame ON / 3 frames OFF! */
                ps->fire_visible = false;
            }
        }
    }

    /* Highlight active viewport(s) in 1P (green on active_player) and 2P (green on P1, cyan on P2);
     * in 3P & 4P each human player has a dedicated fixed viewport so no switching bar is needed. */
    if (w->num_players <= 1 && w->active_player >= 0 && w->active_player < 4) {
        int ax0 = w->players[w->active_player].view_xoffset;
        int ay0 = (w->active_player >= 2) ? 113 : 0;
        for (int x = ax0; x < ax0 + 160; x++) {
            out_argb_320x256[ay0 * 320 + x] = 0xFF44FF44U;
        }
    } else if (w->num_players == 2) {
        if (w->active_player >= 0 && w->active_player < 2) {
            int ax0 = w->players[w->active_player].view_xoffset;
            for (int x = ax0; x < ax0 + 160; x++) out_argb_320x256[0 * 320 + x] = 0xFF44FF44U;
        }
        if (w->active_player2 >= 2 && w->active_player2 < 4) {
            int ax0 = w->players[w->active_player2].view_xoffset;
            for (int x = ax0; x < ax0 + 160; x++) out_argb_320x256[113 * 320 + x] = 0xFF44CCFFU;
        }
    }

    /* Apply vertical Copper screen shake offset (w->shake_y in -14..+16 scanlines, Main.s:4638-4656)! */
    if (w->shake_y > 0) {
        int dy = (w->shake_y > 32) ? 32 : (int)w->shake_y;
        memmove(out_argb_320x256 + (size_t)dy * 320U, out_argb_320x256, (size_t)(256 - dy) * 320U * sizeof(uint32_t));
        for (int i = 0; i < dy * 320; i++) out_argb_320x256[i] = 0xFF000000U;
    } else if (w->shake_y < 0) {
        int dy = (-w->shake_y > 32) ? 32 : (int)(-w->shake_y);
        memmove(out_argb_320x256, out_argb_320x256 + (size_t)dy * 320U, (size_t)(256 - dy) * 320U * sizeof(uint32_t));
        for (int i = (256 - dy) * 320; i < 256 * 320; i++) out_argb_320x256[i] = 0xFF000000U;
    }
}

void hg_map_render_action_timer_lores(const HG_MapWorld *w, uint32_t *out_argb_320x256) {
    if (!w || !out_argb_320x256) return;
    int didx = misc_idx(w, 64);
    if ((w->is_action_game || w->is_training_game) && w->map_base && w->map_base[143] > 0 &&
        w->misc_gfx && didx >= 0 && w->misc_gfx_sz >= (size_t)(didx + 1) * 4U) {
        uint32_t dig_off = hg_be32(w->misc_gfx + (size_t)didx * 4U);
        int t1 = (w->at_trip1 >= 0 && w->at_trip1 <= 9) ? w->at_trip1 : 0;
        int t2 = (w->at_trip2 >= 0 && w->at_trip2 <= 9) ? w->at_trip2 : 0;
        if (w->is_ocs && dig_off > 0 && dig_off + 680U <= w->misc_gfx_sz) {
            const uint8_t *strip = w->misc_gfx + dig_off + 64U;
            int off1 = (10 - t1) * 56 + (int)w->at_trip1_rot;
            int off2 = (10 - t2) * 56 + (int)w->at_trip2_rot;
            if (off1 < 0) off1 = 0; else if (off1 > 10 * 56) off1 = 10 * 56;
            if (off2 < 0) off2 = 0; else if (off2 > 10 * 56) off2 = 10 * 56;
            const uint8_t *a1 = strip + off1;
            const uint8_t *a2 = strip + off2;
            for (int r = 0; r < 14; r++) {
                int py = 101 + r;
                if (py < 0 || py >= 256) continue;
                uint16_t p0 = (uint16_t)((hg_be16(a1 + r * 4 + 0) & 0xFF00U) | (hg_be16(a2 + r * 4 + 0) >> 8));
                uint16_t p1 = (uint16_t)((hg_be16(a1 + r * 4 + 2) & 0xFF00U) | (hg_be16(a2 + r * 4 + 2) >> 8));
                uint32_t *dst_row = out_argb_320x256 + py * 320;
                for (int c = 0; c < 16; c++) {
                    int bit = 15 - c;
                    uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                    if (col == 0) continue;
                    int px = 148 + c;
                    if (px >= 0 && px < 320) dst_row[px] = (col == 1) ? 0xFFFFFFFFU : 0xFF000000U;
                }
            }
        } else if (!w->is_ocs && dig_off > 0 && dig_off + 2704U <= w->misc_gfx_sz) {
            const uint8_t *strip = w->misc_gfx + dig_off + 240U;
            int off1 = (10 - t1) * 224 + (int)w->at_trip1_rot;
            int off2 = (10 - t2) * 224 + (int)w->at_trip2_rot;
            if (off1 < 0) off1 = 0; else if (off1 > 10 * 224) off1 = 10 * 224;
            if (off2 < 0) off2 = 0; else if (off2 > 10 * 224) off2 = 10 * 224;
            const uint8_t *a1 = strip + off1;
            const uint8_t *a2 = strip + off2;

            for (int r = 0; r < 14; r++) {
                int py = 101 + r;
                if (py < 0 || py >= 256) continue;
                uint32_t p0_e = (hg_be32(a1 + (r * 2 + 0) * 8 + 0) & 0xFFFF0000U) | (hg_be32(a2 + (r * 2 + 0) * 8 + 0) >> 16);
                uint32_t p1_e = (hg_be32(a1 + (r * 2 + 0) * 8 + 4) & 0xFFFF0000U) | (hg_be32(a2 + (r * 2 + 0) * 8 + 4) >> 16);
                uint32_t p0_o = (hg_be32(a1 + (r * 2 + 1) * 8 + 0) & 0xFFFF0000U) | (hg_be32(a2 + (r * 2 + 1) * 8 + 0) >> 16);
                uint32_t p1_o = (hg_be32(a1 + (r * 2 + 1) * 8 + 4) & 0xFFFF0000U) | (hg_be32(a2 + (r * 2 + 1) * 8 + 4) >> 16);
                uint32_t *dst_row = out_argb_320x256 + py * 320;
                for (int c = 0; c < 16; c++) {
                    int bit = 31 - (c * 2);
                    uint8_t ce = (uint8_t)(((p0_e >> bit) & 1U) | (((p1_e >> bit) & 1U) << 1));
                    uint8_t co = (uint8_t)(((p0_o >> bit) & 1U) | (((p1_o >> bit) & 1U) << 1));
                    uint8_t col = (ce == 1 || co == 1) ? 1 : ((ce != 0) ? ce : co);
                    if (col == 0) continue;
                    int px = 148 + c;
                    if (px >= 0 && px < 320) {
                        dst_row[px] = (col == 1) ? 0xFFFFFFFFU : 0xFF000000U;
                    }
                }
            }
        }
    }
}

void hg_map_resync_entities_in_map(HG_MapWorld *w) {
    if (!w || !w->map_data1) return;

    /* 1. Clear all dynamic person/projectile blocks (monsters 8..15, grenades/sentries 22..27, players 32..47) and explosion bits from map_data1 */
    for (uint32_t i = 0; i < HG_MAP_TOTAL_CELLS; i++) {
        uint32_t c1 = hg_map_get_cell1(w, i);
        uint32_t orig = c1;
        if (c1 & KEEP_BLOCK_BIT) {
            uint8_t blk = (uint8_t)((c1 >> 11) & 0x3FU);
            if ((blk >= 8 && blk <= 15) || (blk >= 22 && blk <= 27) || (blk >= 32 && blk <= 47)) {
                c1 &= ~KEEP_PERSON;
            }
        }
        if (c1 & KEEP_EXPLOSION_BIT) {
            c1 &= ~KEEP_EXPLOSION;
        }
        if (c1 != orig) {
            hg_map_set_cell1(w, i, c1);
        }
    }

    /* 2. Re-place active monsters into map_data1 */
    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        HG_Monster *m = &w->monsters[i];
        if (!m->active || m->cell_idx >= HG_MAP_TOTAL_CELLS) continue;
        const uint8_t *md = (w->monsters_defns && (size_t)(m->mdfn_idx + 1) * 22 <= w->monsters_defns_sz)
                            ? (w->monsters_defns + (size_t)m->mdfn_idx * 22) : NULL;
        uint8_t mnum = md ? md[8] : w->mons1_num;
        uint32_t blk = ((mnum == 20 || mnum == w->mons1_num) ? 8U : 12U) + (uint32_t)(m->dir & 3);
        uint32_t c1 = hg_map_get_cell1(w, m->cell_idx);
        c1 &= ~KEEP_PERSON;
        c1 |= (blk << 11) | KEEP_BLOCK_BIT;
        if (m->white_flash > 0) {
            c1 |= (1U << 23);
        } else if (md && md[20] != 0) {
            c1 |= (1U << 24);
        }
        hg_map_set_cell1(w, m->cell_idx, c1);
    }

    /* 3. Re-place active sentries and grenades into map_data1 */
    for (int i = 0; i < HG_MAX_SENTRIES; i++) {
        HG_Sentry *s = &w->sentries[i];
        if (!s->active || s->cell_idx >= HG_MAP_TOTAL_CELLS) continue;
        uint32_t blk = 24U + (uint32_t)(s->dir & 3);
        uint32_t c1 = hg_map_get_cell1(w, s->cell_idx);
        c1 &= ~KEEP_PERSON;
        c1 |= (blk << 11) | KEEP_BLOCK_BIT;
        if (s->white) c1 |= (1U << 27);
        hg_map_set_cell1(w, s->cell_idx, c1);
    }
    for (int i = 0; i < HG_MAX_GRENADES; i++) {
        HG_Grenade *g = &w->grenades[i];
        if (!g->active || g->cell_idx >= HG_MAP_TOTAL_CELLS) continue;
        uint32_t blk = (g->type == 1) ? 23U : 22U;
        uint32_t h_var = (uint32_t)((g->height < 0) ? 0 : ((g->height > 31) ? 31 : g->height));
        uint32_t c1 = hg_map_get_cell1(w, g->cell_idx);
        if (!(c1 & KEEP_BLOCK_BIT)) {
            c1 = (c1 & ~KEEP_PERSON) | (blk << 11) | KEEP_BLOCK_BIT | (h_var << 23);
            hg_map_set_cell1(w, g->cell_idx, c1);
        }
    }

    /* 4. Re-place active explosions into map_data1 */
    for (int i = 0; i < HG_MAX_EXPLOSIONS; i++) {
        HG_Explosion *e = &w->explosions[i];
        if (!e->active || e->cell_idx >= HG_MAP_TOTAL_CELLS) continue;
        uint32_t c1 = hg_map_get_cell1(w, e->cell_idx);
        uint32_t stage = (e->density < 0) ? 0U : ((e->density > 3) ? 3U : (uint32_t)e->density);
        c1 = (c1 & ~KEEP_EXPLOSION) | (stage << 21) | KEEP_EXPLOSION_BIT;
        hg_map_set_cell1(w, e->cell_idx, c1);
    }

    /* 5. Re-place all living non-exited players into map_data1 */
    int max_p = (w->num_players == 3) ? 3 : 4;
    for (int p = 0; p < max_p; p++) {
        hg_map_place_player_head_in_map(w, p, true);
    }
}
