#include "hg_map_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * 67-Cell Frustum Relative Cell Offsets for North (0), East (1), South (2), West (3)
 * (Exact C translation of `north`, `east`, `south`, `west` in Sources/Tables.s:420-498).
 * Each entry is in cell units (multiply by 4 for byte offset).
 */
const FrustumCoord k_frustum_coords[67] = {
    /* Depth 4 (z = 4): i = 0..16 */
    {4, -2, +1}, {4, +2, +1}, {4, -1, +1}, {4, +1, +1}, {4,  0, +1},
    {4, -2, -1}, {4, +2, -1}, {4, -1, -1}, {4, +1, -1}, {4,  0, -1},
    {4, -3,  0}, {4, +3,  0}, {4, -2,  0}, {4, +2,  0}, {4, -1,  0}, {4, +1,  0}, {4,  0,  0},
    /* Depth 3 (z = 3): i = 17..33 */
    {3, -2, +1}, {3, +2, +1}, {3, -1, +1}, {3, +1, +1}, {3,  0, +1},
    {3, -2, -1}, {3, +2, -1}, {3, -1, -1}, {3, +1, -1}, {3,  0, -1},
    {3, -3,  0}, {3, +3,  0}, {3, -2,  0}, {3, +2,  0}, {3, -1,  0}, {3, +1,  0}, {3,  0,  0},
    /* Depth 2 (z = 2): i = 34..48 */
    {2, -2, +1}, {2, +2, +1}, {2, -1, +1}, {2, +1, +1}, {2,  0, +1},
    {2, -2, -1}, {2, +2, -1}, {2, -1, -1}, {2, +1, -1}, {2,  0, -1},
    {2, -2,  0}, {2, +2,  0}, {2, -1,  0}, {2, +1,  0}, {2,  0,  0},
    /* Depth 1 (z = 1): i = 49..57 */
    {1, -1, +1}, {1, +1, +1}, {1,  0, +1},
    {1, -1, -1}, {1, +1, -1}, {1,  0, -1},
    {1, -1,  0}, {1, +1,  0}, {1,  0,  0},
    /* Depth 0 (z = 0): i = 58..66 (66 is player's own cell) */
    {0, -1, +1}, {0, +1, +1}, {0,  0, +1},
    {0, -1, -1}, {0, +1, -1}, {0,  0, -1},
    {0, -1,  0}, {0, +1,  0}, {0,  0,  0}
};

/*
 * CD32 view_offsets table (Sources/Tables.s:29-97):
 * Maps frustum slot i (0..66) -> { actual block_struct index (0..66), back_idx, side_idx, below_idx }
 */
const ViewOffsetEntry k_view_offsets[67] = {
    { 0, -1,  2, -1}, { 4, -1,  3, -1}, { 1, -1,  4, -1}, { 3, -1,  4, -1}, { 2, -1, -1, -1},
    {46, -1,  7, -1}, {50, -1,  8, -1}, {47, -1,  9, -1}, {49, -1,  9, -1}, {48, -1, -1, -1},
    {21, -1, 12, -1}, {27, -1, 13, -1}, {22, -1, 14,  5}, {26, -1, 15,  6}, {23, -1, 16,  7}, {25, -1, 16,  8}, {24, -1, -1,  9},
    { 5,  0, 19, -1}, { 9,  1, 20, -1}, { 6,  2, 21, -1}, { 8,  3, 21, -1}, { 7,  4, -1, -1},
    {51,  5, 24, -1}, {55,  6, 25, -1}, {52,  7, 26, -1}, {54,  8, 26, -1}, {53,  9, -1, -1},
    {28, 10, 29, -1}, {34, 11, 30, -1}, {29, 12, 31, 22}, {33, 13, 32, 23}, {30, 14, 33, 24}, {32, 15, 33, 25}, {31, 16, -1, 26},
    {10, 17, 36, -1}, {14, 18, 37, -1}, {11, 19, 38, -1}, {13, 20, 38, -1}, {12, 21, -1, -1},
    {56, 22, 41, -1}, {60, 23, 42, -1}, {57, 24, 43, -1}, {59, 25, 43, -1}, {58, 26, -1, -1},
    {35, 29, 46, 39}, {39, 30, 47, 40}, {36, 31, 48, 41}, {38, 32, 48, 42}, {37, 33, -1, 43},
    {15, 36, 51, -1}, {17, 37, 51, -1}, {16, 38, -1, -1},
    {61, 41, 54, -1}, {63, 42, 54, -1}, {62, 43, -1, -1},
    {40, 46, 57, 52}, {42, 47, 57, 53}, {41, 48, -1, 54},
    {18, 49, 60, -1}, {20, 50, 60, -1}, {19, 51, -1, -1},
    {64, 52, 63, -1}, {66, 53, 63, -1}, {65, 54, -1, -1},
    {43, 55, 66, 61}, {45, 56, 66, 62}, {44, 57, -1, 63}
};

/* Directional rotation tables from Drawviews.s:3641-3725 */
uint8_t hg_map_rotate_block_code(uint8_t dir, uint8_t blk) {
    dir &= 3;
    if (blk < 8) return blk;
    if ((blk >= 8 && blk <= 15) || (blk >= 32 && blk <= 47)) {
        uint8_t base = (uint8_t)(blk & ~3U);
        uint8_t sub  = (uint8_t)(blk & 3U);
        static const uint8_t rot_person[4][4] = {
            {3, 2, 0, 1}, /* North */
            {1, 3, 2, 0}, /* East */
            {0, 1, 3, 2}, /* South */
            {2, 0, 1, 3}  /* West */
        };
        return (uint8_t)(base + rot_person[dir][sub]);
    }
    if (blk >= 16 && blk <= 19) {
        static const uint8_t rot_stairs2[4][4] = {
            {0, 1, 3, 2}, /* North */
            {2, 0, 1, 3}, /* East */
            {3, 2, 0, 1}, /* South */
            {1, 3, 2, 0}  /* West */
        };
        return (uint8_t)(16 + rot_stairs2[dir][blk - 16]);
    }
    if (blk == 20 || blk == 21) {
        if (dir == 1 || dir == 3) return (blk == 20) ? 21 : 20;
        return blk;
    }
    if (blk >= 24 && blk <= 27) {
        static const uint8_t rot_sentry[4][4] = {
            {2, 0, 3, 1},
            {1, 2, 0, 3},
            {3, 1, 2, 0},
            {0, 3, 1, 2}
        };
        return (uint8_t)(24 + rot_sentry[dir][blk - 24]);
    }
    return blk;
}

uint8_t hg_map_rotate_aux_code(uint8_t dir, uint8_t aux) {
    dir &= 3;
    if (aux >= 8 && aux <= 11) {
        static const uint8_t rot_stairs1[4][4] = {
            {0, 1, 3, 2}, /* North */
            {2, 0, 1, 3}, /* East */
            {3, 2, 0, 1}, /* South */
            {1, 3, 2, 0}  /* West */
        };
        return (uint8_t)(8 + rot_stairs1[dir][aux - 8]);
    }
    if (aux == 12 || aux == 13) {
        if (dir == 1 || dir == 3) return (aux == 12) ? 13 : 12;
        return aux;
    }
    return aux;
}

uint32_t hg_map_get_cell1(const HG_MapWorld *w, uint32_t cell_idx) {
    if (!w || !w->map_data1 || cell_idx >= HG_MAP_TOTAL_CELLS) return 0;
    return hg_be32(w->map_data1 + cell_idx * 4);
}

uint32_t hg_map_get_cell2(const HG_MapWorld *w, uint32_t cell_idx) {
    if (!w || !w->map_data2 || cell_idx >= HG_MAP_TOTAL_CELLS) return 0;
    return hg_be32(w->map_data2 + cell_idx * 4);
}

uint32_t hg_map_get_cell3(const HG_MapWorld *w, uint32_t cell_idx) {
    if (!w || !w->map_data3 || cell_idx >= HG_MAP_TOTAL_CELLS) return 0;
    return hg_be32(w->map_data3 + cell_idx * 4);
}

void hg_map_set_cell1(HG_MapWorld *w, uint32_t cell_idx, uint32_t val) {
    if (!w || !w->map_data1 || cell_idx >= HG_MAP_TOTAL_CELLS) return;
    hg_wbe32(w->map_data1 + cell_idx * 4, val);
}

void hg_map_set_cell2(HG_MapWorld *w, uint32_t cell_idx, uint32_t val) {
    if (!w || !w->map_data2 || cell_idx >= HG_MAP_TOTAL_CELLS) return;
    hg_wbe32(w->map_data2 + cell_idx * 4, val);
}

void hg_map_set_cell3(HG_MapWorld *w, uint32_t cell_idx, uint32_t val) {
    if (!w || !w->map_data3 || cell_idx >= HG_MAP_TOTAL_CELLS) return;
    hg_wbe32(w->map_data3 + cell_idx * 4, val);
}

void hg_map_place_player_head_in_map(HG_MapWorld *w, int p_idx, bool insert) {
    HG_PlayerState *p = &w->players[p_idx];
    if (p->xpos >= HG_MAP_WIDTH || p->ypos >= HG_MAP_DEPTH || p->floor >= HG_MAP_HEIGHT) return;
    p->cell_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)p->ypos * W_STRIDE + (uint32_t)p->xpos;
    /* Exact lay_path (Controls&Movement.s:8044-8059): shift 20-cell breadcrumb history whenever cell_idx changes! */
    if (insert && p->cell_idx != p->old_cell_idx) {
        memmove(&p->path[0], &p->path[1], 19 * sizeof(uint32_t));
        p->path[19] = p->cell_idx;
        p->old_cell_idx = p->cell_idx;
    }
    uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
    c1 &= ~KEEP_PERSON;
    if (insert && !p->dead && p->window_type != 7) {
        uint32_t blk_code = (uint32_t)(p->head_images + (p->direction & 3));
        uint32_t var_code = (uint32_t)p_idx;
        if (p->fire_white > 0)        var_code += 8U;
        else if (p->spell_shield > 0) var_code += 4U;
        c1 |= (blk_code << 11) | KEEP_BLOCK_BIT | (var_code << 23);
    }
    hg_map_set_cell1(w, p->cell_idx, c1);
}

/* Mark visible cells in map_data2 as seen by this player (descan_view in Drawviews.s:2640-2675) */
void hg_map_mark_seen_cells(HG_MapWorld *w, HG_PlayerState *p, const uint32_t view1[67], const int32_t cell_indices[67]) {
    uint32_t seen_mask = 1U << p->seen_bit_num;
    /* Only current-floor cells (dup == 0) update the 2D automap seen bits and award EXP_NEWBLOCK (+1 exp) */
    for (int i = 0; i < 67; i++) {
        if (k_frustum_coords[i].dup != 0) continue;
        if (view1[i] & KEEP_INVISIBLE_BIT) continue;
        int32_t cidx = cell_indices[i];
        if (cidx >= 0 && cidx < HG_MAP_TOTAL_CELLS) {
            uint32_t c2 = hg_map_get_cell2(w, (uint32_t)cidx);
            if ((c2 & seen_mask) == 0) {
                hg_map_set_cell2(w, (uint32_t)cidx, c2 | seen_mask);
                if (p->experience < 60000U) p->experience++;
            }
        }
    }
}

bool hg_map_load_ex(const HG_Config *cfg,
                    HG_MapWorld *world,
                    int map_num,
                    const uint8_t *base_misc_gfx, size_t base_misc_sz,
                    uint8_t * const char_figs[4], const size_t char_fig_sz[4],
                    const uint8_t *characters_dat, size_t characters_sz,
                    const int squad_char_ids[4],
                    uint32_t initial_seed) {
    hg_map_free(world);
    memset(world, 0, sizeof(*world));

    char map_path[64];
    snprintf(map_path, sizeof(map_path), "Maps/%02d.map", map_num);
    if (!hg_asset_load(cfg, map_path, true, &world->raw_file, &world->raw_size) || world->raw_size < 157738) {
        return false;
    }

    world->map_num       = map_num;
    world->locn_base     = world->raw_file;
    world->map_base      = world->raw_file + 542;
    world->horizons      = world->map_base + 666;
    world->text_triggers = world->map_base + 2970;
    world->text_mesgs    = world->map_base + 3274;
    world->buttons       = world->map_base + 8398;
    world->lifts         = world->map_base + 9294;
    world->doors         = world->map_base + 9616;
    world->pushables     = world->map_base + 10002;
    world->texts         = world->map_base + 10196;
    world->map_data1     = world->map_base + 27936;
    world->map_data2     = world->map_data1 + HG_MAP_PART_SIZE;
    world->map_data3     = world->map_data1 + HG_MAP_PART_SIZE * 2;
    world->water_direction = 1;
    world->leader1       = 0;
    world->num_players   = 1;
    world->active_player = 0;
    world->active_player2 = 2;

    world->atmos_num = world->locn_base[529];
    world->mons1_num = world->locn_base[530];
    world->mons2_num = world->locn_base[531];
    world->sky_num   = world->locn_base[532];
    if (world->sky_num > 4) world->sky_num = 0;
    world->style_num = world->locn_base[533];
    if (world->style_num > 5) world->style_num = 0;
    if (initial_seed != 0) {
        world->rng_state    = initial_seed;
        world->session_seed = initial_seed;
    } else {
        uint32_t s = (uint32_t)time(NULL) ^ 0x13572468U ^ ((uint32_t)map_num * 2654435761U);
        if (s == 0) s = 0x54312142U;
        world->rng_state    = s;
        world->session_seed = s;
    }
    uint8_t tlim = world->map_base[143];
    if (tlim > 99) tlim = 99;
    world->action_time_ticks = (int)tlim * 600;
    world->at_trip1          = (int16_t)(tlim / 10);
    world->at_trip2          = (int16_t)(tlim % 10);
    world->at_trip3          = 600;
    world->at_trip1_rot      = 0;
    world->at_trip2_rot      = 0;
    world->action_time_up    = false;
    world->party_chat_timer  = 1500; /* First party banter after 30s, then every 50s */
    world->mouse_char_mask   = 0x0FU;

    /* Load matching Atmos/AtmosXX.sfx and Atmos/Water.sfx ambient loops */
    {
        char apath[64];
        snprintf(apath, sizeof(apath), "Atmos/Atmos%02d.sfx", (int)(world->atmos_num & 7));
        hg_asset_load(cfg, apath, true, &world->atmos_sfx, &world->atmos_sfx_sz);
        hg_asset_load(cfg, "Atmos/Water.sfx", true, &world->water_sfx, &world->water_sfx_sz);
    }

    world->exit_pos[0] = world->map_base[140];
    world->exit_pos[1] = world->map_base[141];
    world->exit_pos[2] = world->map_base[142];

    /* Load matching Styles/Style0X.gfx */
    char style_path[64];
    snprintf(style_path, sizeof(style_path), "Styles/Style%02d.gfx", world->style_num);
    if (!hg_asset_load(cfg, style_path, true, &world->style_gfx, &world->style_gfx_sz)) {
        if (!hg_asset_load(cfg, "Styles/Style00.gfx", true, &world->style_gfx, &world->style_gfx_sz)) {
            hg_map_free(world);
            return false;
        }
    }

    world->is_ocs = (base_misc_sz > 0) ? (base_misc_sz < 150000U) : (cfg->profile == HG_PROFILE_OCS_ECS);

    /* Copy base Misc.gfx and patch in the 4 mercenaries' 3D figures & portraits (copy_figures_to_chip) */
    world->misc_gfx_sz = base_misc_sz;
    world->misc_gfx = (uint8_t *)malloc(base_misc_sz);
    memcpy(world->misc_gfx, base_misc_gfx, base_misc_sz);

    const uint32_t face_table_off = world->is_ocs ? (50U * 4U) : (53U * 4U);
    for (int p = 0; p < 4; p++) {
        if (!char_figs[p] || char_fig_sz[p] < 15350) continue;
        uint32_t fig_dst_off  = hg_be32(world->misc_gfx + p * 16);
        uint32_t face_dst_off = hg_be32(world->misc_gfx + face_table_off + p * 4);
        if (fig_dst_off + 14224 <= world->misc_gfx_sz) {
            memcpy(world->misc_gfx + fig_dst_off, char_figs[p], 14224);
        }
        if (face_dst_off + 1126 <= world->misc_gfx_sz) {
            memcpy(world->misc_gfx + face_dst_off, char_figs[p] + 14224, 1126);
        }
    }

    /* Patch Monster 1 & Monster 2 figures + dead bodies into world->style_gfx (Main.s:6061-6116) */
    bool style_is_ocs = world->is_ocs || (world->style_gfx_sz > 0 && world->style_gfx_sz < 240000U);
    uint8_t mons_ids[2] = {world->mons1_num, world->mons2_num};
    const int mon_fig_idx[2]  = { style_is_ocs ? 12 : 13, style_is_ocs ? 16 : 17 };
    const int mon_dead_idx[2] = { style_is_ocs ? 45 : 46, style_is_ocs ? 46 : 47 };
    for (int m = 0; m < 2; m++) {
        if (mons_ids[m] == 0 || mons_ids[m] > 19) continue;
        char mpath[64];
        snprintf(mpath, sizeof(mpath), "MonstersGfx/Monster%02d.gfx", mons_ids[m]);
        uint8_t *mbuf = NULL;
        size_t msz = 0;
        if (hg_asset_load_cr(cfg, mpath, &mbuf, &msz) && msz >= 14224 + 2486) {
            uint32_t fig_off  = hg_be32(world->style_gfx + mon_fig_idx[m] * 4);
            uint32_t dead_off = hg_be32(world->style_gfx + mon_dead_idx[m] * 4);
            if (fig_off > 0 && fig_off + 14224 <= world->style_gfx_sz) {
                memcpy(world->style_gfx + fig_off, mbuf, 14224);
            }
            if (dead_off > 0 && dead_off + 2486 <= world->style_gfx_sz) {
                memcpy(world->style_gfx + dead_off, mbuf + 14224, 2486);
            }
            if (msz >= 14224 + 2486 + 2592) {
                if (m == 0) { memcpy(world->attack1, mbuf + 14224 + 2486, 2592); world->has_attack1 = true; }
                else        { memcpy(world->attack2, mbuf + 14224 + 2486, 2592); world->has_attack2 = true; }
            }
        }
        free(mbuf);
    }

    /* Initialize the 4 Players at pl1_pos..pl4_pos (+128..+139 in map_base) */
    static const int16_t vx[4] = {0, 160, 0, 160};
    static const int16_t vy[4] = {0, 0, 105, 105};
    /* Character indices in ChSelect/Characters.dat (default Cheule=1, CIM=2, Rorian=6, Jenillee=7) */
    int char_dat_ids[4] = {1, 2, 6, 7};
    if (squad_char_ids) {
        for (int p = 0; p < 4; p++) {
            int cid = squad_char_ids[p];
            if (cid >= 0 && cid < 12) char_dat_ids[p] = cid;
        }
    }
    for (int p = 0; p < 4; p++) world->squad_ids[p] = char_dat_ids[p];
    static const char *default_names[4] = {"Cheule", "CIM", "Rorian", "Jenillee"};
    static const uint8_t default_items[4] = {13, 10, 9, 12};

    for (int p = 0; p < 4; p++) {
        HG_PlayerState *ps = &world->players[p];
        ps->xpos          = world->map_base[128 + p * 3 + 0];
        ps->ypos          = world->map_base[128 + p * 3 + 1];
        ps->floor         = world->map_base[128 + p * 3 + 2];
        /* Exact Main.s:5146-5151: spawn at predefined map pl1..4_pos with random initial facing direction (0..3) */
        world->rng_state  = world->rng_state * 1664525U + 1013904223U;
        ps->direction     = (uint8_t)((world->rng_state >> 16) & 3U);
        ps->window_type   = 0; /* All 4 players start in 3D View! */
        ps->in_team       = 0; /* All 4 players start with Following/Team mode OFF! */
        ps->throw_grenade = 3; /* Default grenade throw range = G4 (longest, ItemUsage.s:108-117) */
        ps->view_xoffset  = vx[p];
        ps->view_yoffset  = vy[p];
        ps->player_num    = (uint16_t)p;
        ps->head_images   = (uint16_t)(32 + p * 4);
        ps->seen_bit_num  = (uint16_t)(6 + p);
        ps->scroll_x      = (ps->xpos < 4) ? 4 : ((ps->xpos > 18) ? 18 : ps->xpos);
        ps->scroll_y      = (ps->ypos < 2) ? 2 : ((ps->ypos > 20) ? 20 : ps->ypos);
        ps->dts_farsight  = false;

        snprintf(ps->name, sizeof(ps->name), "%s", default_names[p]);
        ps->gender        = (p == 0 || p == 3) ? 1 : ((p == 1) ? 2 : 0);
        ps->race          = (p == 1) ? 4 : 0;
        ps->char_class    = (p == 0) ? 4 : ((p == 1) ? 2 : ((p == 2) ? 0 : 17));
        ps->fitness       = 65535;
        ps->physique      = (uint16_t)(130 + p * 15);
        ps->agility       = (uint16_t)(160 + p * 15);
        ps->experience    = (uint16_t)(11340 + p * 950);
        ps->weight        = 34000 + (uint32_t)p * 2000;
        ps->using_item    = default_items[p];
        ps->using_damage  = 0;
        ps->using_ammo    = 120;
        ps->inven_posn    = 0;
        ps->store_items[0]= 16;
        ps->store_items[1]= 26;
        ps->store_items[2]= 41;
        ps->store_items[3]= 80;

        /* Copy authentic stats from Characters.dat if available */
        if (characters_dat && (size_t)(char_dat_ids[p] + 1) * 272 <= characters_sz) {
            const uint8_t *cd = characters_dat + char_dat_ids[p] * 272;
            if (cd[132] != 0) {
                memcpy(ps->name, cd + 132, 16);
                ps->name[16] = '\0';
            }
            ps->gender     = cd[177];
            ps->race       = cd[178];
            ps->char_class = cd[179];
            ps->fitness    = hg_be16(cd + 180);
            ps->physique   = hg_be16(cd + 182);
            ps->agility    = hg_be16(cd + 184);
            ps->experience = hg_be16(cd + 186);
            if (cd[192] != 0) {
                ps->using_item   = cd[192];
                ps->using_damage = cd[193];
                ps->using_ammo   = cd[194];
            }
            memset(ps->store_items,    0, sizeof(ps->store_items));
            memset(ps->store_damage,   0, sizeof(ps->store_damage));
            memset(ps->store_ammo,     0, sizeof(ps->store_ammo));
            memset(ps->store_outlined, 0, sizeof(ps->store_outlined));
            ps->using_outlined = 0;
            int dst_slot = 0;
            for (int k = 0; k < 9; k++) {
                uint8_t it = cd[196 + k * 4];
                if (it != 0) {
                    ps->store_items[dst_slot]  = it;
                    ps->store_damage[dst_slot] = cd[196 + k * 4 + 1];
                    ps->store_ammo[dst_slot]   = cd[196 + k * 4 + 2];
                    dst_slot++;
                }
            }
        }

        ps->old_fitness_band = ps->fitness / 6000U;
        uint32_t start_cidx = (uint32_t)ps->floor * A_STRIDE + (uint32_t)ps->ypos * W_STRIDE + (uint32_t)ps->xpos;
        for (int k = 0; k < 20; k++) ps->path[k] = start_cidx;
        ps->old_cell_idx = start_cidx;
        hg_map_place_player_head_in_map(world, p, true);
    }

    /* Initialize flowing water on map load (force_move_water in Main.s:4516) */
    uint16_t w_speed = hg_be16(world->map_base + 152);
    if (w_speed != 0) {
        uint16_t w_lvl = hg_be16(world->map_base + 144);
        uint32_t qtr   = (w_lvl & 3U);
        uint32_t flr   = (w_lvl >> 2);
        if (flr < HG_MAP_HEIGHT) {
            uint32_t w_bits = (qtr << 17) | KEEP_WATER_BIT;
            for (uint32_t i = 0; i < A_STRIDE; i++) {
                uint32_t idx = flr * A_STRIDE + i;
                uint32_t c2 = hg_map_get_cell2(world, idx);
                if (c2 & (1U << 11)) { /* flowing_bit_num = 11 */
                    uint32_t c1 = hg_map_get_cell1(world, idx);
                    c1 = (c1 & ~KEEP_WATER) | w_bits;
                    hg_map_set_cell1(world, idx, c1);
                }
            }
        }
    }

    return true;
}

bool hg_map_load(const HG_Config *cfg,
                 HG_MapWorld *world,
                 int map_num,
                 const uint8_t *base_misc_gfx, size_t base_misc_sz,
                 uint8_t * const char_figs[4], const size_t char_fig_sz[4],
                 const uint8_t *characters_dat, size_t characters_sz,
                 const int squad_char_ids[4]) {
    return hg_map_load_ex(cfg, world, map_num, base_misc_gfx, base_misc_sz,
                          char_figs, char_fig_sz, characters_dat, characters_sz,
                          squad_char_ids, 0);
}

void hg_map_set_num_players(HG_MapWorld *w, int num_players) {
    if (!w) return;
    if (num_players < 1 || num_players > 4) num_players = 1;
    w->num_players = num_players;
    w->leader1     = 0;
    for (int p = 0; p < 4; p++) {
        w->players[p].in_team = 0;
    }
    if (num_players == 3) {
        /* 3-Player Mode: 3 viewports (2 top, 1 bottom-centered at x=80), 4th char disabled & removed from map */
        w->players[2].view_xoffset = 80;
        w->players[2].view_yoffset = 105;
        hg_map_place_player_head_in_map(w, 3, false);
        w->players[3].dead        = true;
        w->players[3].fitness     = 0;
        w->players[3].window_type = 5;
        w->players[3].in_team     = 0;
        w->active_player          = 0;
        w->active_player2         = 1;
    } else {
        w->players[2].view_xoffset = 0;
        w->players[2].view_yoffset = 105;
        w->active_player           = 0;
        w->active_player2          = 2;
    }
}

void hg_map_free(HG_MapWorld *world) {
    if (!world) return;
    free(world->raw_file);
    free(world->style_gfx);
    free(world->misc_gfx);
    free(world->atmos_sfx);
    free(world->water_sfx);
    memset(world, 0, sizeof(*world));
}

/* Inventory helpers (Controls&Movement.s: insert_item at inven_posn, remove_item, clear_new_items, calc_weight) */
static void clamp_inven_posn(HG_PlayerState *p) {
    int count = 0;
    for (int i = 0; i < 30; i++) {
        if (p->store_items[i] != 0) {
            if (i != count) {
                p->store_items[count]    = p->store_items[i];
                p->store_damage[count]   = p->store_damage[i];
                p->store_ammo[count]     = p->store_ammo[i];
                p->store_outlined[count] = p->store_outlined[i];
                p->store_items[i]        = 0;
                p->store_damage[i]       = 0;
                p->store_ammo[i]         = 0;
                p->store_outlined[i]     = 0;
            }
            count++;
        }
    }
    if (count == 0) {
        p->inven_posn = 0;
    } else if (p->inven_posn >= count) {
        p->inven_posn = (uint8_t)(count - 1);
    }
}

static void clear_new_items(HG_PlayerState *p) {
    p->using_outlined = 0;
    memset(p->store_outlined, 0, sizeof(p->store_outlined));
}

/* Exact Controls&Movement.s:6351-6375: insert item RIGHT AT inven_posn (middle slot on screen!) */
static bool insert_store_item_at_pos(HG_PlayerState *p, uint8_t id, uint8_t dmg, uint8_t ammo, uint8_t outlined) {
    if (id == 0) return true;
    clamp_inven_posn(p);
    if (p->store_items[29] != 0) return false; /* Backpack full */
    int pos = (int)p->inven_posn;
    if (pos < 0) pos = 0;
    if (pos > 29) pos = 29;
    /* If pos is past the end (empty backpack), pos == 0 */
    for (int i = 29; i > pos; i--) {
        p->store_items[i]    = p->store_items[i - 1];
        p->store_damage[i]   = p->store_damage[i - 1];
        p->store_ammo[i]     = p->store_ammo[i - 1];
        p->store_outlined[i] = p->store_outlined[i - 1];
    }
    p->store_items[pos]    = id;
    p->store_damage[pos]   = dmg;
    p->store_ammo[pos]     = ammo;
    p->store_outlined[pos] = outlined;
    return true;
}

static void remove_store_slot(HG_PlayerState *p, int slot) {
    if (slot < 0 || slot >= 30) return;
    p->store_items[slot]    = 0;
    p->store_damage[slot]   = 0;
    p->store_ammo[slot]     = 0;
    p->store_outlined[slot] = 0;
    clamp_inven_posn(p);
}

void hg_map_recalc_player_weight(const HG_MapWorld *w, HG_PlayerState *p) {
    if (!w || !w->items_table || w->items_table_sz < 286) return;
    if (p->spell_wings == 24) {
        /* Feather Fall (spell_wings == 24) sets weight = 0! (Controls&Movement.s:5961-5964) */
        p->weight   = 0;
        p->tooheavy = false;
        return;
    }
    uint32_t total = 0;
    if (p->using_item > 0 && (size_t)p->using_item * 286 <= w->items_table_sz) {
        const uint8_t *it = w->items_table + (size_t)(p->using_item - 1) * 286;
        uint32_t wgt = hg_be16(it + 260);
        uint8_t  cat = it[254];
        /* Exact add_weight (Controls&Movement.s:5995-6002): CAT_AMMO(4), CAT_GRENADE(21), CAT_SENTRY(23) multiply weight by stack count! */
        if ((cat == 4 || cat == 21 || cat == 23) && p->using_ammo > 0) wgt *= p->using_ammo;
        total += wgt;
    }
    for (int i = 0; i < 30; i++) {
        uint8_t id = p->store_items[i];
        if (id > 0 && (size_t)id * 286 <= w->items_table_sz) {
            const uint8_t *it = w->items_table + (size_t)(id - 1) * 286;
            uint32_t wgt = hg_be16(it + 260);
            uint8_t  cat = it[254];
            if ((cat == 4 || cat == 21 || cat == 23) && p->store_ammo[i] > 0) wgt *= p->store_ammo[i];
            total += wgt;
        }
    }
    p->weight = total;
    if ((total / 140U) > (uint32_t)p->physique) {
        p->heavy_count = 50;
        p->tooheavy    = true;
    } else {
        p->tooheavy = false;
    }
}

/* Check if player p is carrying item_id (hands or store), optionally consuming it */
static bool player_has_item(HG_PlayerState *p, uint8_t item_id, bool consume) {
    if (item_id == 0) return true;
    if (p->using_item == item_id) {
        if (consume) { p->using_item = 0; p->using_ammo = 0; p->using_damage = 0; }
        return true;
    }
    for (int i = 0; i < 30; i++) {
        if (p->store_items[i] == item_id) {
            if (consume) {
                remove_store_slot(p, i);
            }
            return true;
        }
    }
    return false;
}

/* Execute button/floor-pad action (exact C port of do_button_action in Controls&Movement.s:6748-7209) */
static void do_button_action(HG_MapWorld *w, uint8_t action, uint32_t data_off, HG_ScrollyState *scrolly) {
    if (!w || !w->map_base || action == 0) return;

    if (action >= 1 && action <= 6) {
        /* Floor / Block ON, OFF, TOGGLE: data_off is offset from map_base into map_data1 (27936..) */
        if (data_off < 27936) return;
        uint32_t cell_idx = (data_off - 27936) >> 2;
        if (cell_idx >= HG_MAP_TOTAL_CELLS) return;
        uint32_t c1 = hg_map_get_cell1(w, cell_idx);
        uint32_t c2 = hg_map_get_cell2(w, cell_idx);

        if (action == 1 || action == 2 || action == 3) {
            bool on = (action == 1) || (action == 3 && !(c1 & KEEP_FLOOR_BIT));
            if (on) {
                if (!(c1 & KEEP_FLOOR_BIT)) {
                    c1 |= KEEP_FLOOR_BIT;
                    hg_combat_play_cell_sfx(w, cell_idx, HG_SFX_BANK_CHIP, 1, 1, 452, 0);
                }
            } else {
                /* Do not remove lift floor (flr == 2); clear floor & any floor aux on removal (Controls&Movement.s:6822) */
                if ((c1 & KEEP_FLOOR_BIT) && (((c1 >> 9) & 3U) != 2)) {
                    c1 &= ~(KEEP_FLOOR_BIT | KEEP_AUX);
                    hg_combat_play_cell_sfx(w, cell_idx, HG_SFX_BANK_CHIP, 1, 1, 452, 0);
                }
            }
            hg_map_set_cell1(w, cell_idx, c1);
            hg_map_set_cell2(w, cell_idx, c2 | KEEP_QUESTION_BIT);
        } else {
            /* BLOCK_ON (4), BLOCK_OFF (5), BLOCK_TOGGLE (6) (Controls&Movement.s:6857-6958) */
            uint8_t blk = (uint8_t)((c1 >> 11) & 0x3F);
            if ((c1 & KEEP_BLOCK_BIT) && (blk == 1 || blk > 6)) return; /* Don't touch pushblocks, doors, stairs, monsters, or players */
            bool has_blk = (c1 & KEEP_BLOCK_BIT) != 0;
            bool make_on = (action == 4) || (action == 6 && !has_blk);
            if (make_on) {
                if (!has_blk) {
                    c1 = (c1 & ~KEEP_BLOCK) | KEEP_BLOCK_BIT | KEEP_OPAQUE_BIT; /* Wall block 0 */
                    hg_combat_play_cell_sfx(w, cell_idx, HG_SFX_BANK_CHIP, 1, 1, 452, 0);
                }
            } else if (has_blk) {
                c1 &= ~(KEEP_BLOCK | KEEP_OPAQUE_BIT | KEEP_PANEL);
                if (cell_idx + A_STRIDE < HG_MAP_TOTAL_CELLS) {
                    uint32_t top_c1 = hg_map_get_cell1(w, cell_idx + A_STRIDE);
                    if (!(top_c1 & KEEP_FLOOR_BIT)) {
                        hg_map_set_cell1(w, cell_idx + A_STRIDE, top_c1 & ~KEEP_AUX);
                    }
                }
                hg_combat_play_cell_sfx(w, cell_idx, HG_SFX_BANK_CHIP, 1, 1, 452, 0);
            }
            hg_map_set_cell1(w, cell_idx, c1);
            hg_map_set_cell2(w, cell_idx, c2 | KEEP_QUESTION_BIT);
        }
    } else if (action == 7) {
        /* BUTTON_HATCH (7): hatch closed monster egg at data_off (Controls&Movement.s:6964-7026) */
        if (data_off < 27936) return;
        uint32_t cell_idx = (data_off - 27936) >> 2;
        if (cell_idx < HG_MAP_TOTAL_CELLS) {
            hg_combat_hatch_egg(w, cell_idx, true);
        }
    } else if (action == 8) {
        /* BUTTON_PSI_EFFECT (8): trigger Psi-Amp effect (82 + data_off) on active player (Controls&Movement.s:7034-7043) */
        int p_idx = (w->active_player >= 0 && w->active_player < 4) ? w->active_player : 0;
        if (data_off <= 28 && !w->players[p_idx].dead) {
            HG_PlayerState *ps = &w->players[p_idx];
            uint8_t saved_item = ps->using_item, saved_ammo = ps->using_ammo, saved_dmg = ps->using_damage, saved_out = ps->using_outlined;
            ps->using_item = (uint8_t)(82 + data_off);
            ps->using_ammo = 2;
            hg_combat_fire_weapon(w, p_idx, scrolly);
            ps->using_item = saved_item; ps->using_ammo = saved_ammo; ps->using_damage = saved_dmg; ps->using_outlined = saved_out;
        }
    } else if (action >= 9 && action <= 12) {
        /* LIFT_UP (9), LIFT_DOWN (10), LIFT_STOP (11), LIFT_TOGGLE (12): data_off is offset into map_base -> lift */
        if (data_off < 9294 || data_off + 10 > 9614) return;
        uint8_t *lift = w->map_base + data_off;
        if (hg_be16(lift + 0) == 0) return;
        if (action == 9)       lift[5] = LIFT_GOING_UP;
        else if (action == 10) lift[5] = LIFT_GOING_DOWN;
        else if (action == 11) lift[5] = LIFT_STOPPED;
        else if (action == 12) {
            if (lift[5] == LIFT_GOING_UP)        lift[5] = LIFT_GOING_DOWN;
            else if (lift[5] == LIFT_GOING_DOWN) lift[5] = LIFT_GOING_UP;
            else if (lift[2] <= lift[3])         lift[5] = LIFT_GOING_UP;   /* height <= min -> up */
            else                                 lift[5] = LIFT_GOING_DOWN;
        }
        if (scrolly) {
            static const uint8_t msg_lift[] = "\x01" "ELEVATOR ENGAGED.   ";
            hg_scrolly_push_msg(scrolly, msg_lift);
        }
    } else if (action >= 14 && action <= 18) {
        /* DOOR_OPEN (14), CLOSE (15), TOGGLE (16), LOCK (17), UNLOCK (18): data_off is offset into map_base -> door */
        if (data_off < 9616 || data_off + 12 > 10000) return;
        uint8_t *door = w->map_base + data_off;
        if (hg_be16(door + 0) == 0) return;
        if (action == 14)      door[2] = 1;
        else if (action == 15) door[2] = 2;
        else if (action == 16) {
            uint16_t dpos = hg_be16(door + 0);
            uint32_t dc1 = hg_map_get_cell1(w, dpos >> 2);
            door[2] = (door[3] == 1 || !(dc1 & KEEP_BLOCK_BIT)) ? 2 : 1;
        } else if (action == 17) {
            if (door[3] != 3) door[2] = 3;
        } else if (action == 18) {
            if (door[3] == 3) door[2] = 4;
        }
    }
}

/* Trigger floor pressure pad when stepping ON (pushed=true) or leaving (pushed=false) (Controls&Movement.s:6435-6520) */
void hg_map_check_floor_pad(HG_MapWorld *w, uint32_t cell_idx, bool pushed, HG_ScrollyState *scrolly) {
    if (!w || !w->buttons || cell_idx < A_STRIDE || cell_idx >= HG_MAP_TOTAL_CELLS) return;
    uint32_t c1 = hg_map_get_cell1(w, cell_idx);
    if ((c1 & KEEP_FLOOR) != ((1U << 9) | KEEP_FLOOR_BIT)) return;

    uint32_t below_c1 = hg_map_get_cell1(w, cell_idx - A_STRIDE);
    uint8_t btn_idx = (uint8_t)((below_c1 >> 23) & 0x1F);
    if (btn_idx >= 32) return;
    const uint8_t *btn = w->buttons + (size_t)btn_idx * 28;
    if ((int8_t)btn[0] != -1) return;

    uint8_t  act  = pushed ? btn[1] : btn[2];
    uint32_t data = hg_be32(btn + (pushed ? 4 : 8));
    do_button_action(w, act, data, scrolly);
}

/* Open a door in map_base->doors[32] when bumped or activated (open_door in Main.s:2890-2968) */
static bool try_open_door(HG_MapWorld *w, int p_idx, uint32_t target_cell_idx, HG_ScrollyState *scrolly) {
    uint32_t c1 = hg_map_get_cell1(w, target_cell_idx);
    uint8_t blk = (uint8_t)((c1 >> 11) & 0x3F);
    if (!(c1 & KEEP_BLOCK_BIT) || (blk != 20 && blk != 21)) return false;

    uint16_t target_byte_off = (uint16_t)(target_cell_idx * 4);
    HG_PlayerState *p = &w->players[p_idx];

    if (w->doors) {
        for (int i = 0; i < 32; i++) {
            uint8_t *door = w->doors + i * 12;
            uint16_t dpos = hg_be16(door + 0);
            if (dpos == 0 || dpos != target_byte_off) continue;

            int8_t button_only = (int8_t)door[11];
            uint8_t dir_state  = door[3];
            uint8_t key_id     = door[10];

            if (button_only == -1) {
                p->lock_key   = 0;
                p->lock_count = 100; /* 2.0s "LOCKED" overlay (Main.s:2915, 2933) */
                if (scrolly) {
                    static const uint8_t msg_btn[] = "\x01" "DOOR CONTROLLED REMOTELY BY SWITCH.   ";
                    hg_scrolly_push_msg(scrolly, msg_btn);
                }
                return true;
            }
            if (dir_state == 3) {
                /* Locked door! Check for matching key item (Main.s:2922-2951) */
                if (key_id != 0 && player_has_item(p, key_id, true)) {
                    door[3] = 0;
                    door[2] = 1; /* Unlock & Open! */
                    p->experience += 15;
                    p->lock_count  = 0;
                    p->used_key    = key_id;
                    p->used_count  = 100; /* 2.0s "USING" + key icon overlay! */
                    hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 17, 1, 63, 136, 0);
                    if (scrolly) {
                        static const uint8_t msg_unl[] = "\x01" "SECURITY LOCK DISENGAGED WITH KEYCARD!   ";
                        hg_scrolly_push_msg(scrolly, msg_unl);
                    }
                } else {
                    p->used_count = 0;
                    p->lock_key   = key_id; /* 0 = "LOCKED", >0 = "REQUIRES" + key icon! */
                    p->lock_count = 100;
                    if (scrolly) {
                        static const uint8_t msg_lck[] = "\x01" "SECURITY BULKHEAD LOCKED - KEY REQUIRED.   ";
                        hg_scrolly_push_msg(scrolly, msg_lck);
                    }
                }
                return true;
            }
            door[2] = 1; /* Trigger smooth animated opening in move_doors! */
            return true;
        }
    }

    /* Fallback if door cell isn't registered in doors[32]: clear block immediately */
    uint32_t open_aux = (blk == 20) ? 12U : 13U;
    c1 &= ~(KEEP_BLOCK | KEEP_OPAQUE_BIT | KEEP_VARIANT);
    c1 = (c1 & ~KEEP_AUX) | (open_aux << 28) | KEEP_AUX_BIT;
    hg_map_set_cell1(w, target_cell_idx, c1);
    return true;
}

/* Move a pushable block from old_idx to new_idx (exact C port of move_pushable in Controls&Movement.s:7726-7865) */
bool hg_map_move_pushable_cell(HG_MapWorld *w, uint32_t old_idx, uint32_t new_idx, HG_ScrollyState *scrolly) {
    if (!w || old_idx >= HG_MAP_TOTAL_CELLS || new_idx >= HG_MAP_TOTAL_CELLS) return false;
    uint32_t nc1 = hg_map_get_cell1(w, new_idx);
    if (nc1 & KEEP_BLOCK_BIT) {
        uint8_t nblk = (uint8_t)((nc1 >> 11) & 0x3FU);
        if (nblk != 6) return false; /* Only teleport block 6 can accept a pushed/falling block! */
        uint32_t tele_idx = (hg_map_get_cell3(w, new_idx) & 0xFFFFU) >> 2;
        if (tele_idx >= HG_MAP_TOTAL_CELLS || (hg_map_get_cell1(w, tele_idx) & KEEP_BLOCK_BIT)) return false;
        new_idx = tele_idx;
        nc1 = hg_map_get_cell1(w, new_idx);
        hg_combat_play_cell_sfx(w, new_idx, HG_SFX_BANK_CHIP, 3, 1, 683, 0);
    }

    hg_map_check_floor_pad(w, old_idx, false, scrolly);
    hg_map_check_floor_pad(w, new_idx, true, scrolly);

    uint32_t oc1 = hg_map_get_cell1(w, old_idx);
    uint32_t push_bits = oc1 & KEEP_BLOCK_FALL;

    /* Crush floor containers/eggs (aux <= 7 or > 13) unless moving straight up */
    if (new_idx != old_idx + A_STRIDE && (nc1 & KEEP_AUX_BIT)) {
        uint8_t naux = (uint8_t)((nc1 >> 28) & 0xFU);
        if (naux <= 7 || naux > 13) {
            nc1 &= ~KEEP_AUX;
        }
    }

    /* Update pushables[32] table entry if present */
    if (w->pushables) {
        uint16_t old_off = (uint16_t)(old_idx * 4);
        uint16_t new_off = (uint16_t)(new_idx * 4);
        for (int i = 0; i < 32; i++) {
            uint8_t *pe = w->pushables + i * 6;
            uint16_t ppos = hg_be16(pe + 0);
            if (ppos == 0) break;
            if (ppos == old_off) {
                hg_wbe16(pe + 0, new_off);
                uint32_t pcell = hg_be32(pe + 2);
                if (pcell != 0) push_bits = pcell;
                break;
            }
        }
    }

    /* Clear pushable block from old cell and write to new cell */
    hg_map_set_cell1(w, old_idx, oc1 & ~KEEP_BLOCK_FALL);
    hg_map_set_cell1(w, new_idx, (nc1 & ~KEEP_BLOCK_FALL) | push_bits);

    /* Exact Controls&Movement.s:7694-7705: if a non-metal secret pushable block is moved for the first time,
     * mark its vacated cell with KEEP_QUESTION_BIT (?) on the 2D DTS automap and set KEEP_NO_QUESTION on the block! */
    uint32_t old_c3 = hg_map_get_cell3(w, old_idx);
    uint32_t new_c3 = hg_map_get_cell3(w, new_idx);
    if ((push_bits & KEEP_BLOCK) != ((1U << 11) | KEEP_BLOCK_BIT)) {
        if (!(old_c3 & KEEP_NO_QUESTION)) {
            uint32_t old_c2 = hg_map_get_cell2(w, old_idx);
            hg_map_set_cell2(w, old_idx, old_c2 | KEEP_QUESTION_BIT);
            old_c3 |= KEEP_NO_QUESTION;
        }
    }
    hg_map_set_cell3(w, new_idx, (new_c3 & ~KEEP_NO_QUESTION) | (old_c3 & KEEP_NO_QUESTION));

    /* Carry any aux item sitting on top of the pushable block (old_idx + A_STRIDE -> new_idx + A_STRIDE) */
    if (old_idx + A_STRIDE < HG_MAP_TOTAL_CELLS && new_idx + A_STRIDE < HG_MAP_TOTAL_CELLS) {
        uint32_t top_old = hg_map_get_cell1(w, old_idx + A_STRIDE);
        if (!(top_old & KEEP_FLOOR_BIT) && (top_old & KEEP_AUX_BIT)) {
            uint32_t aux_bits = top_old & KEEP_AUX;
            hg_map_set_cell1(w, old_idx + A_STRIDE, top_old & ~KEEP_AUX);
            uint32_t top_new = hg_map_get_cell1(w, new_idx + A_STRIDE);
            if (new_idx + A_STRIDE == old_idx || (!(top_new & KEEP_FLOOR_BIT) && !(top_new & KEEP_OPAQUE_BIT))) {
                hg_map_set_cell1(w, new_idx + A_STRIDE, (top_new & ~KEEP_AUX) | aux_bits);
                uint32_t c2o = hg_map_get_cell2(w, old_idx + A_STRIDE);
                uint32_t c2n = hg_map_get_cell2(w, new_idx + A_STRIDE);
                hg_map_set_cell2(w, new_idx + A_STRIDE, (c2n & ~(KEEP_AUX_DATA | KEEP_HATCH_TIME)) | (c2o & (KEEP_AUX_DATA | KEEP_HATCH_TIME)));
                uint32_t c3o = hg_map_get_cell3(w, old_idx + A_STRIDE);
                uint32_t c3n = hg_map_get_cell3(w, new_idx + A_STRIDE);
                hg_map_set_cell3(w, new_idx + A_STRIDE, (c3n & ~KEEP_ITEM_FIELDS) | (c3o & KEEP_ITEM_FIELDS));
            }
        }
    }
    return true;
}

/* Execute a movement step (Forward, Backward, Strafe Right, Strafe Left) with authentic Move.s / Controls&Movement.s rules! */
bool hg_map_execute_step_move(HG_MapWorld *w, int p_idx, int move_action, bool auto_move, HG_ScrollyState *scrolly) {
    HG_PlayerState *p = &w->players[p_idx];
    uint8_t dir = p->direction & 3;

    /* Determine effective cardinal direction of motion (0=N, 1=E, 2=S, 3=W) */
    uint8_t move_dir = dir;
    if (move_action == HG_ACT_BACKWARD)   move_dir = (dir + 2) & 3;
    if (move_action == HG_ACT_STEP_RIGHT) move_dir = (dir + 1) & 3;
    if (move_action == HG_ACT_STEP_LEFT)  move_dir = (dir + 3) & 3;

    static const int8_t k_dx[4] = { 0, +1,  0, -1};
    static const int8_t k_dy[4] = {-1,  0, +1,  0};
    /* Expected stairs1 aux (8..11) for climbing up in move_dir, and stairs2 block (16..19) for descending */
    static const uint8_t k_stairs_up_aux[4]   = {8, 9, 10, 11};
    static const uint8_t k_stairs_dn_blk[4]   = {18, 19, 16, 17};

    int nx = (int)p->xpos + k_dx[move_dir];
    int ny = (int)p->ypos + k_dy[move_dir];
    int nz = (int)p->floor;
    if (nx < 0 || nx >= HG_MAP_WIDTH || ny < 0 || ny >= HG_MAP_DEPTH) return false;

    /* Temporarily remove player's own head from current cell */
    hg_map_place_player_head_in_map(w, p_idx, false);

    uint32_t cur_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)p->ypos * W_STRIDE + (uint32_t)p->xpos;
    uint32_t cur_c1  = hg_map_get_cell1(w, cur_idx);

    /* 1. Support check (.on_floor in Controls&Movement.s:4730) */
    bool supported = ((cur_c1 & KEEP_FLOOR) != 0);
    if (!supported && p->floor > 0) {
        uint32_t below_c1 = hg_map_get_cell1(w, cur_idx - A_STRIDE);
        if ((below_c1 & KEEP_BLOCK) != 0) supported = true;
    }
    if (!supported && p->floor > 1) {
        uint32_t below2_c1 = hg_map_get_cell1(w, cur_idx - 2 * A_STRIDE);
        if ((below2_c1 & KEEP_BLOCK) == ((4U << 11) | KEEP_BLOCK_BIT)) supported = true;
    }
    if (!supported && (cur_c1 & KEEP_WATER) >= 0x00040004U) {
        supported = true; /* Swimming in deep water */
    }
    if (!supported) {
        hg_map_place_player_head_in_map(w, p_idx, true);
        return false;
    }

    /* 2. Stairs Up / Down elevation check (Controls&Movement.s:4745-4781) */
    if ((cur_c1 & KEEP_AUX_BIT) && ((cur_c1 >> 28) & 0xF) == k_stairs_up_aux[move_dir]) {
        if (nz + 1 < HG_MAP_HEIGHT) {
            uint32_t above_c1 = hg_map_get_cell1(w, cur_idx + A_STRIDE);
            if ((above_c1 & (KEEP_BLOCK | KEEP_FLOOR | KEEP_OPAQUE_BIT)) != 0) {
                hg_map_place_player_head_in_map(w, p_idx, true);
                return false;
            }
            nz++;
        }
    } else if (p->floor > 0) {
        uint32_t below_c1 = hg_map_get_cell1(w, cur_idx - A_STRIDE);
        if ((below_c1 & KEEP_BLOCK_BIT) && ((below_c1 >> 11) & 0x3F) == k_stairs_dn_blk[move_dir]) {
            uint32_t same_target_c1 = hg_map_get_cell1(w, (uint32_t)nz * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx);
            if ((same_target_c1 & KEEP_FLOOR) == 0) {
                uint32_t low_target_c1 = hg_map_get_cell1(w, (uint32_t)(nz - 1) * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx);
                uint8_t low_blk = (uint8_t)((low_target_c1 >> 11) & 0x3F);
                bool low_blocked = ((low_target_c1 & (KEEP_BLOCK | KEEP_OPAQUE_BIT)) != 0) && !(low_blk >= 32 && low_blk <= 47);
                if (!low_blocked) {
                    nz--;
                }
            }
        }
    }

    uint32_t dst_idx = (uint32_t)nz * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx;
    uint32_t dst_c1  = hg_map_get_cell1(w, dst_idx);
    if ((dst_c1 & KEEP_BLOCK_BIT) != 0) {
        uint8_t dblk = (uint8_t)((dst_c1 >> 11) & 0x3FU);
        if (dblk >= 8 && dblk <= 15 && hg_combat_finalize_dying_monster_at(w, dst_idx)) {
            dst_c1 = hg_map_get_cell1(w, dst_idx);
        }
    }

    /* 3. Target Cell Obstruction & Door Check (Controls&Movement.s:4785-4821) */
    if ((dst_c1 & (KEEP_BLOCK | KEEP_OPAQUE_BIT)) != 0) {
        uint8_t blk = (uint8_t)((dst_c1 >> 11) & 0x3F);
        bool passable_open_door = false;
        if ((dst_c1 & KEEP_BLOCK_BIT) && (blk == 20 || blk == 21)) {
            /* Open closed door and wait for tick_doors to clear KEEP_BLOCK_BIT at var >= 10 (Controls&Movement.s:4788-4794) */
            try_open_door(w, p_idx, dst_idx, scrolly);
            hg_map_place_player_head_in_map(w, p_idx, true);
            return true;
        }
        /* Exact .bump (Controls&Movement.s:4820-4821): auto_move followers NEVER swap places, teleport, exit, or play bump SFX! */
        if (auto_move) {
            hg_map_place_player_head_in_map(w, p_idx, true);
            return false;
        }
        if (!passable_open_door && (dst_c1 & KEEP_BLOCK_BIT) && blk == 3) {
            /* Level Exit Pad / Beam (exact Controls&Movement.s:4850-4861)!
             * Keep player's position at cur_idx (the cell directly outside the Exit Field) and erase head from map,
             * so returning from exit checks cur_idx rather than the permanently-blocked Exit Field cell dst_idx! */
            p->cell_idx    = cur_idx;
            p->window_type = 7; /* Switch to Window 7 (EXITED) & keep head removed from map! */
            uint32_t nxp = (uint32_t)p->experience + 500U;
            p->experience  = (nxp > 60000U) ? 60000U : (uint16_t)nxp;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p_idx & 1, 63, 683, 0);
            if (scrolly) {
                static uint8_t ex_msg[96];
                snprintf((char *)ex_msg, sizeof(ex_msg), "\x01%s HAS EXITED THE MISSION ZONE!   ", p->name);
                hg_scrolly_push_msg(scrolly, ex_msg);
            }
            return true;
        }
        if (!passable_open_door && (dst_c1 & KEEP_BLOCK_BIT) && blk == 2) {
            /* Exact Controls&Movement.s:8070-8088: Fitness boost field (block 2) boosts fitness,
             * plays ChipSfx #3 (period 200), triggers green screen flash (col 8, dur 5), and stays in dst_idx! */
            uint16_t boost = (uint16_t)hg_map_get_cell3(w, dst_idx);
            uint32_t nf = (uint32_t)p->fitness + (uint32_t)boost;
            p->fitness = (nf > 65535) ? 65535 : (uint16_t)nf;
            p->fire_flash_col = 8;
            p->fire_flash_dur = 5;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p_idx & 1, 50, 200, 0);
            hg_map_place_player_head_in_map(w, p_idx, true);
            return true;
        }
        if (!passable_open_door && (dst_c1 & KEEP_BLOCK_BIT) && blk == 6) {
            /* Exact teleport gate (Controls&Movement.s:8098-8175): destination byte offset is in low 16 bits of map_data3 */
            uint32_t tele_idx = (hg_map_get_cell3(w, dst_idx) & 0xFFFFU) >> 2;
            if (tele_idx < HG_MAP_TOTAL_CELLS) {
                uint32_t tc1 = hg_map_get_cell1(w, tele_idx);
                if (tc1 & KEEP_BLOCK_BIT) {
                    uint8_t tblk = (uint8_t)((tc1 >> 11) & 0x3FU);
                    if (tblk < 8 || (tblk >= 16 && tblk <= 23) || (tblk >= 32 && tblk <= 47)) {
                        /* Destination blocked by player, wall, pushable block, or door! (Controls&Movement.s:8108-8114, 8168-8174) */
                        p->blocked_count = 150;
                        hg_map_place_player_head_in_map(w, p_idx, true);
                        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 9, p_idx & 1, 63, 569, 0);
                        return false;
                    }
                    if (tblk >= 8 && tblk <= 15) {
                        /* Telefrag monster standing on destination! (Controls&Movement.s:8116-8121) */
                        for (int mi = 0; mi < HG_MAX_MONSTERS; mi++) {
                            if (w->monsters[mi].active && w->monsters[mi].cell_idx == tele_idx) {
                                w->monsters[mi].active  = false;
                                w->monsters[mi].fitness = 0;
                            }
                        }
                        hg_map_set_cell1(w, tele_idx, tc1 & ~KEEP_PERSON);
                    } else if (tblk >= 24 && tblk <= 27) {
                        /* Telefrag sentry gun standing on destination! (Controls&Movement.s:8125-8138) */
                        for (int si = 0; si < HG_MAX_SENTRIES; si++) {
                            if (w->sentries[si].active && w->sentries[si].cell_idx == tele_idx) {
                                w->sentries[si].active  = false;
                                w->sentries[si].fitness = 0;
                            }
                        }
                        hg_map_set_cell1(w, tele_idx, tc1 & ~KEEP_PERSON);
                    }
                }
                hg_map_check_floor_pad(w, cur_idx, false, scrolly);
                p->floor = (uint8_t)(tele_idx / A_STRIDE);
                uint32_t rem = tele_idx % A_STRIDE;
                p->ypos  = (uint8_t)(rem / W_STRIDE);
                p->xpos  = (uint8_t)(rem % W_STRIDE);
                p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
                p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
                p->fire_flash_col = 17;
                p->fire_flash_dur = 10;
                hg_map_place_player_head_in_map(w, p_idx, true);
                hg_map_check_floor_pad(w, p->cell_idx, true, scrolly);
                hg_combat_test_mine(w, p_idx, scrolly);
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p_idx & 1, 63, 683, 0);
                return true;
            }
        }
        if (!passable_open_door && (dst_c1 & KEEP_BLOCK_BIT) && (blk >= 32 && blk <= 47)) {
            /* Swap positions with teammate! (Controls&Movement.s:4453-4523) */
            int other_p = (blk - 32) >> 2;
            if (other_p >= 0 && other_p < 4 && other_p != p_idx && !w->players[other_p].dead && w->players[other_p].window_type != 7) {
                hg_map_place_player_head_in_map(w, other_p, false);
                w->players[other_p].xpos  = p->xpos;
                w->players[other_p].ypos  = p->ypos;
                w->players[other_p].floor = p->floor;
                w->players[other_p].scroll_x = (w->players[other_p].xpos < 4) ? 4 : ((w->players[other_p].xpos > 18) ? 18 : w->players[other_p].xpos);
                w->players[other_p].scroll_y = (w->players[other_p].ypos < 2) ? 2 : ((w->players[other_p].ypos > 20) ? 20 : w->players[other_p].ypos);
                p->xpos  = (uint8_t)nx;
                p->ypos  = (uint8_t)ny;
                p->floor = (uint8_t)nz;
                p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
                p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
                hg_map_place_player_head_in_map(w, other_p, true);
                hg_map_place_player_head_in_map(w, p_idx, true);
                /* Controls&Movement.s:4506-4511: push "Excuse me." / "Make room." party message (Banks 0..3) when not in water! */
                if (!(hg_map_get_cell1(w, p->cell_idx) & KEEP_WATER_BIT)) {
                    hg_combat_push_party_mesg(w, p_idx, scrolly);
                }
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 8, p_idx & 1, 55, 290 + p_idx * 25, 1);
                return true;
            }
        }
        if (!passable_open_door) {
            /* Blocked by wall/monster/tree */
            hg_map_place_player_head_in_map(w, p_idx, true);
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 9, p_idx & 1, 50, 428, 1);
            return false;
        }
    }

    /* 4. Target cell floor/ledge check (Controls&Movement.s:4795-4816) */
    if ((dst_c1 & KEEP_FLOOR) == 0 && nz > 0) {
        uint32_t below_dst = hg_map_get_cell1(w, dst_idx - A_STRIDE);
        if (below_dst & KEEP_BLOCK_BIT) {
            uint8_t b_blk = (uint8_t)((below_dst >> 11) & 0x3F);
            if (b_blk == 4 || (b_blk >= 8 && b_blk <= 15) || b_blk >= 22) {
                hg_map_place_player_head_in_map(w, p_idx, true);
                return false;
            }
        } else if (auto_move) {
            /* Exact .going_to_fall (Controls&Movement.s:4813-4815): auto_move followers never walk off cliffs! */
            hg_map_place_player_head_in_map(w, p_idx, true);
            return false;
        }
    }

    /* Commit move + floor pressure pad release/push checks + landmine check */
    hg_map_check_floor_pad(w, cur_idx, false, scrolly);
    p->xpos  = (uint8_t)nx;
    p->ypos  = (uint8_t)ny;
    p->floor = (uint8_t)nz;
    p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
    p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
    hg_map_place_player_head_in_map(w, p_idx, true);
    hg_map_check_floor_pad(w, p->cell_idx, true, scrolly);
    hg_combat_test_mine(w, p_idx, scrolly);
    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 8, p_idx & 1, 52, 280 + p_idx * 24, 1);
    return true;
}

bool hg_map_player_facing_button_or_block(const HG_MapWorld *w, int player_idx, bool *out_is_button, bool *out_is_pushable) {
    if (out_is_button)   *out_is_button   = false;
    if (out_is_pushable) *out_is_pushable = false;
    if (!w || player_idx < 0 || player_idx >= 4) return false;
    const HG_PlayerState *p = &w->players[player_idx];
    if (p->dead) return false;
    static const int8_t k_dx[4] = { 0, +1,  0, -1};
    static const int8_t k_dy[4] = {-1,  0, +1,  0};
    uint8_t dir = p->direction & 3;
    int fx = (int)p->xpos + k_dx[dir];
    int fy = (int)p->ypos + k_dy[dir];
    if (fx < 0 || fx >= HG_MAP_WIDTH || fy < 0 || fy >= HG_MAP_DEPTH) return false;
    uint32_t f_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)fy * W_STRIDE + (uint32_t)fx;
    uint32_t fc1 = hg_map_get_cell1(w, f_idx);
    bool is_push = ((fc1 & KEEP_PUSHABLE_BIT) != 0);
    bool is_btn  = false;
    if (fc1 & KEEP_PANEL_BIT) {
        uint32_t ptype = (fc1 >> 19) & 3U;
        if (ptype == 1 || ptype == 2) is_btn = true;
    }
    if (out_is_button)   *out_is_button   = is_btn;
    if (out_is_pushable) *out_is_pushable = is_push;
    return is_btn || is_push;
}

bool hg_map_player_action(HG_MapWorld *w, int player_idx, int action, HG_ScrollyState *scrolly) {
    if (!w || player_idx < 0 || player_idx >= 4) return false;
    HG_PlayerState *p = &w->players[player_idx];
    if (p->dead) return false;
    if (p->window_type == 7) {
        /* Return from Level Exit on Fire/Activate (or click in exited viewport) */
        if (action == HG_ACT_ACTIVATE) {
            uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
            if (c1 & KEEP_BLOCK_BIT) {
                p->blocked_count = 150;
                hg_audio_play_sfx(HG_SFX_BANK_FAST, 3, player_idx & 1, 63, 360, 0);
                return false;
            }
            p->window_type = 0;
            hg_map_place_player_head_in_map(w, player_idx, true);
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 8, player_idx & 1, 52, 280 + player_idx * 24, 1);
            return true;
        }
        return false;
    }
    /* Exact set_leader (Controls&Movement.s:5739-5782): only Window 0 (3D view) movement/combat actions set leader1! */
    if (p->window_type == 0 && p->in_team &&
        (action == HG_ACT_FORWARD || action == HG_ACT_BACKWARD ||
         action == HG_ACT_TURN_LEFT || action == HG_ACT_TURN_RIGHT ||
         action == HG_ACT_STEP_LEFT || action == HG_ACT_STEP_RIGHT ||
         action == HG_ACT_ACTIVATE || action == HG_ACT_RELOAD ||
         action == HG_ACT_PUSH_BLOCK || action == HG_ACT_PULL_BLOCK ||
         (action >= HG_ACT_THROW_G && action <= HG_ACT_THROW_G1))) {
        uint16_t new_ldr = (uint16_t)(player_idx + 1);
        if (w->leader1 != new_ldr) {
            w->leader1 = new_ldr;
            /* Reset new leader's breadcrumb trail to their current position so followers don't chase
             * stale pre-leadership steps and create extra footsteps when already next to the new leader! */
            for (int k = 0; k < 20; k++) p->path[k] = p->cell_idx;
            p->old_cell_idx = p->cell_idx;
            hg_combat_push_party_mesg(w, 21 + player_idx, scrolly);
        }
    }

    if (action == HG_ACT_VIEW_WIN || action == HG_ACT_STORE_WIN ||
        action == HG_ACT_VDU_WIN  || action == HG_ACT_STATS_WIN) {
        p->tab_interacted = false;
    } else if (p->window_type != 0) {
        p->tab_interacted = true;
    }

    switch (action) {
        case HG_ACT_VIEW_WIN:   if (p->window_type == 1) clear_new_items(p); p->window_type = 0; return true;
        case HG_ACT_STORE_WIN:  p->window_type = 1; return true;
        case HG_ACT_VDU_WIN:
            if (p->window_type == 1) clear_new_items(p);
            p->window_type = 2;
            p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
            p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
            hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 5, player_idx & 1, 63, 360, 0);
            return true;
        case HG_ACT_STATS_WIN:  if (p->window_type == 1) clear_new_items(p); p->window_type = 3; return true;
        case HG_ACT_SUMMON_INFO:if (p->window_type == 1) p->window_type = 6; return true;
        case HG_ACT_LEAVE_INFO: if (p->window_type == 6) p->window_type = 1; return true;
        case HG_ACT_SET_TEAM:
            /* Exact set_team (Controls&Movement.s:5709-5733): toggling team membership clears leader1 */
            p->in_team = !p->in_team;
            w->leader1 = 0;
            if (p->in_team && scrolly && !scrolly->curr_ptr) {
                hg_combat_push_party_mesg(w, 21 + player_idx, scrolly);
            }
            return true;
        case HG_ACT_LOCK_VDU:
            p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
            p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
            return true;
        case HG_ACT_PICK_UP:
        case HG_ACT_PICKUP_INVEN: {
            /* Exact pick_up_into_inven (Controls&Movement.s:5532-5632):
             * Rejects pickup when already overburdened (tooheavy), inserts picked-up item directly into middle
             * inventory slot (inven_posn) with outlined highlight, and supports looting a killed teammate's skeleton (aux == 7)! */
            if (p->tooheavy) {
                p->heavy_count = 150;
                return false;
            }
            uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
            if (!(c1 & KEEP_AUX_BIT)) return false;
            uint8_t aux = (uint8_t)((c1 >> 28) & 0xFU);

            if (aux == 7) {
                /* Loot dead teammate's skeleton (Controls&Movement.s:5544-5582) */
                uint32_t c2 = hg_map_get_cell2(w, p->cell_idx);
                uint8_t dead_p = (uint8_t)((c2 >> 12) & 0xFFU);
                if (dead_p >= 4) return false;
                HG_PlayerState *dp = &w->players[dead_p];

                bool from_using = false;
                uint8_t item_id = 0, item_dmg = 0, item_ammo = 0;
                if (dp->using_item != 0) {
                    from_using = true;
                    item_id    = dp->using_item;
                    item_dmg   = dp->using_damage;
                    item_ammo  = dp->using_ammo;
                } else if (dp->store_items[0] != 0) {
                    item_id    = dp->store_items[0];
                    item_dmg   = dp->store_damage[0];
                    item_ammo  = dp->store_ammo[0];
                } else {
                    return false; /* Corpse has no items left to loot */
                }

                if (!insert_store_item_at_pos(p, item_id, item_dmg, item_ammo, 1)) {
                    p->noroom_count = 150;
                    if (scrolly) {
                        static const uint8_t msg_full[] = "\x01" "INVENTORY FULL!   ";
                        hg_scrolly_push_msg(scrolly, msg_full);
                    }
                    return false;
                }
                if (from_using) {
                    dp->using_item = 0; dp->using_damage = 0; dp->using_ammo = 0; dp->using_outlined = 0;
                } else {
                    remove_store_slot(dp, 0);
                }
                hg_map_recalc_player_weight(w, p);
                if (scrolly) {
                    static uint8_t loot_msg[96];
                    snprintf((char *)loot_msg, sizeof(loot_msg), "\x01%s LOOTED ITEM FROM %s.   ", p->name, dp->name);
                    hg_scrolly_push_msg(scrolly, loot_msg);
                }
                return true;
            }

            if (aux < 2 || aux > 6) return false; /* Only floor item containers (aux 2..6) */
            uint32_t c3 = hg_map_get_cell3(w, p->cell_idx);
            uint8_t item_id   = (uint8_t)(c3 & 0xFFU);
            uint8_t item_dmg  = (uint8_t)((c3 >> 8) & 0xFFU);
            uint8_t item_ammo = (uint8_t)((c3 >> 16) & 0xFFU);
            if (item_id == 0) return false;

            if (!insert_store_item_at_pos(p, item_id, item_dmg, item_ammo, 1)) {
                p->noroom_count = 150;
                if (scrolly) {
                    static const uint8_t msg_full[] = "\x01" "INVENTORY FULL!   ";
                    hg_scrolly_push_msg(scrolly, msg_full);
                }
                return false;
            }
            hg_map_set_cell1(w, p->cell_idx, c1 & ~KEEP_AUX);
            hg_map_set_cell3(w, p->cell_idx, c3 & ~KEEP_ITEM_FIELDS);
            hg_map_recalc_player_weight(w, p);
            return true;
        }
        case HG_ACT_DROP_INVEN:
        case HG_ACT_DROP_ITEM: {
            /* Exact drop_from_inven (Controls&Movement.s:6041-6151):
             * Drops the item at the middle inventory slot (inven_posn) onto the floor or into a skeleton (aux 7)! */
            clamp_inven_posn(p);
            bool drop_from_slot = (action == HG_ACT_DROP_INVEN) || (p->window_type == 1);
            uint8_t drop_id = 0, drop_dmg = 0, drop_ammo = 0;
            if (drop_from_slot) {
                drop_id   = p->store_items[p->inven_posn];
                drop_dmg  = p->store_damage[p->inven_posn];
                drop_ammo = p->store_ammo[p->inven_posn];
            } else {
                drop_id   = p->using_item;
                drop_dmg  = p->using_damage;
                drop_ammo = p->using_ammo;
            }
            if (drop_id == 0) return false;

            uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
            if ((c1 & KEEP_AUX) != 0) {
                /* 1) Style 4 Field Generator (.field_generator in Controls&Movement.s:6116-6117, 6207-6252):
                 *    Standing on aux == 0 in Style 4 and dropping matching CAT_NUKE (cat == 22) arms the nuke receptacle! */
                if (w->style_num == 4 && (c1 & KEEP_AUX) == KEEP_AUX_BIT && w->items_table && (size_t)drop_id * 286 <= w->items_table_sz) {
                    const uint8_t *dit = w->items_table + (size_t)(drop_id - 1) * 286;
                    if (dit[254] == 22) { /* CAT_NUKE == 22 */
                        uint32_t c2 = hg_map_get_cell2(w, p->cell_idx);
                        uint8_t req_nuke = (uint8_t)((c2 >> 12) & 0xFFU);
                        uint8_t item_nuke = dit[284];
                        if (req_nuke == 0 || req_nuke == item_nuke) {
                            hg_map_set_cell1(w, p->cell_idx, (c1 & ~KEEP_AUX) | (1U << 28) | KEEP_AUX_BIT);
                            if (drop_from_slot) remove_store_slot(p, p->inven_posn);
                            else { p->using_item = 0; p->using_damage = 0; p->using_ammo = 0; p->using_outlined = 0; }
                            hg_map_recalc_player_weight(w, p);
                            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, player_idx & 1, 63, 400, 0);
                            if (scrolly) {
                                static const uint8_t msg_nuke[] = "\x01" "NUCLEAR WARHEAD ARMED IN FIELD GENERATOR!   ";
                                hg_scrolly_push_msg(scrolly, msg_nuke);
                            }
                            return true;
                        }
                    }
                }
                /* 2) If standing on a dead teammate's skeleton (aux == 7), store item on corpse (Controls&Movement.s:6118-6150) */
                if ((c1 & KEEP_AUX_BIT) && (((c1 >> 28) & 0xFU) == 7U)) {
                    uint32_t c2 = hg_map_get_cell2(w, p->cell_idx);
                    uint8_t dead_p = (uint8_t)((c2 >> 12) & 0xFFU);
                    if (dead_p < 4) {
                        HG_PlayerState *dp = &w->players[dead_p];
                        bool stored = false;
                        for (int s = 0; s < 30; s++) {
                            if (dp->store_items[s] == 0) {
                                dp->store_items[s]    = drop_id;
                                dp->store_damage[s]   = drop_dmg;
                                dp->store_ammo[s]     = drop_ammo;
                                dp->store_outlined[s] = 0;
                                stored = true;
                                break;
                            }
                        }
                        if (!stored && dp->using_item == 0) {
                            dp->using_item = drop_id; dp->using_damage = drop_dmg;
                            dp->using_ammo = drop_ammo; dp->using_outlined = 0;
                            stored = true;
                        }
                        if (stored) {
                            if (drop_from_slot) remove_store_slot(p, p->inven_posn);
                            else { p->using_item = 0; p->using_damage = 0; p->using_ammo = 0; p->using_outlined = 0; }
                            hg_map_recalc_player_weight(w, p);
                            return true;
                        }
                    }
                }
                p->noroom_count = 150;
                if (scrolly) {
                    static const uint8_t msg_nosp[] = "\x01" "NO ROOM ON FLOOR TO DROP ITEM.   ";
                    hg_scrolly_push_msg(scrolly, msg_nosp);
                }
                return false;
            }
            bool has_support = ((c1 & KEEP_FLOOR_BIT) != 0);
            if (!has_support && p->floor > 0) {
                uint32_t below = hg_map_get_cell1(w, p->cell_idx - A_STRIDE);
                if (below & KEEP_BLOCK_BIT) has_support = true;
            }
            if (!has_support) return false;

            uint8_t container_aux = 2; /* Default box container */
            if (w->items_table && (size_t)drop_id * 286 <= w->items_table_sz) {
                uint8_t ct = w->items_table[(size_t)(drop_id - 1) * 286 + 256];
                if (ct >= 2 && ct <= 6) container_aux = ct;
            }
            c1 = (c1 & ~KEEP_AUX) | ((uint32_t)container_aux << 28) | KEEP_AUX_BIT;
            hg_map_set_cell1(w, p->cell_idx, c1);

            uint32_t c3 = hg_map_get_cell3(w, p->cell_idx);
            uint32_t item_bits = (uint32_t)drop_id |
                                 ((uint32_t)drop_dmg << 8) |
                                 ((uint32_t)drop_ammo << 16);
            hg_map_set_cell3(w, p->cell_idx, (c3 & ~KEEP_ITEM_FIELDS) | item_bits);

            if (drop_from_slot) {
                remove_store_slot(p, p->inven_posn);
            } else {
                p->using_item     = 0;
                p->using_damage   = 0;
                p->using_ammo     = 0;
                p->using_outlined = 0;
            }
            hg_map_recalc_player_weight(w, p);
            return true;
        }
    }

    /* Window-dependent directional actions */
    if (p->window_type == 1) {
        /* Inventory / Store scrolling, equipping & unequipping (Controls&Movement.s:4952-5277) + smooth animation! */
        clamp_inven_posn(p);
        if ((action == HG_ACT_FORWARD || action == HG_ACT_PUSH_BLOCK) && p->inven_posn > 0) {
            p->inven_posn--;
            p->inven_scroll_px = -14;
            return true;
        }
        if ((action == HG_ACT_BACKWARD || action == HG_ACT_PULL_BLOCK) && p->inven_posn + 1 < 30 && p->store_items[p->inven_posn + 1] != 0) {
            p->inven_posn++;
            p->inven_scroll_px = 14;
            return true;
        }
        if (action == HG_ACT_TURN_RIGHT) {
            /* Equip or swap item at inven_posn with using_item */
            if (p->store_items[p->inven_posn] != 0) {
                uint8_t s_id   = p->store_items[p->inven_posn];
                uint8_t s_dmg  = p->store_damage[p->inven_posn];
                uint8_t s_ammo = p->store_ammo[p->inven_posn];
                uint8_t s_out  = p->store_outlined[p->inven_posn];
                if (p->using_item == 0) {
                    p->using_item     = s_id;
                    p->using_damage   = s_dmg;
                    p->using_ammo     = s_ammo;
                    p->using_outlined = s_out;
                    remove_store_slot(p, p->inven_posn);
                    p->inven_swap_ticks  = 6;
                    p->inven_swap_dir    = 1; /* backpack -> hand */
                    p->inven_swap_old_id = 0;
                } else {
                    p->inven_swap_old_id = p->using_item;
                    p->store_items[p->inven_posn]    = p->using_item;
                    p->store_damage[p->inven_posn]   = p->using_damage;
                    p->store_ammo[p->inven_posn]     = p->using_ammo;
                    p->store_outlined[p->inven_posn] = p->using_outlined;
                    p->using_item     = s_id;
                    p->using_damage   = s_dmg;
                    p->using_ammo     = s_ammo;
                    p->using_outlined = s_out;
                    p->inven_swap_ticks = 6;
                    p->inven_swap_dir   = 2; /* 2-way swap backpack <-> hand */
                }
                hg_map_recalc_player_weight(w, p);
                return true;
            }
            return false;
        }
        if (action == HG_ACT_TURN_LEFT) {
            /* Unequip using_item into middle backpack slot (win1_gadgets unuse) */
            if (p->using_item != 0 &&
                insert_store_item_at_pos(p, p->using_item, p->using_damage, p->using_ammo, p->using_outlined)) {
                p->inven_swap_old_id = p->using_item;
                p->using_item     = 0;
                p->using_damage   = 0;
                p->using_ammo     = 0;
                p->using_outlined = 0;
                p->inven_swap_ticks = 6;
                p->inven_swap_dir   = -1; /* hand -> backpack */
                hg_map_recalc_player_weight(w, p);
                return true;
            }
            return false;
        }
        if (action == HG_ACT_ACTIVATE) {
            return hg_map_player_action(w, player_idx, HG_ACT_PICKUP_INVEN, scrolly);
        }
        return false;
    } else if (p->window_type == 2) {
        /* DTS 2D Auto-Mapper panning */
        if ((action == HG_ACT_FORWARD || action == HG_ACT_PUSH_BLOCK)  && p->scroll_y > 2)  { p->scroll_y--; return true; }
        if ((action == HG_ACT_BACKWARD || action == HG_ACT_PULL_BLOCK) && p->scroll_y < 20) { p->scroll_y++; return true; }
        if (action == HG_ACT_TURN_LEFT  && p->scroll_x > 4)  { p->scroll_x--; return true; }
        if (action == HG_ACT_TURN_RIGHT && p->scroll_x < 18) { p->scroll_x++; return true; }
        return false;
    } else if (p->window_type == 0) {
        /* 3D Dungeon View movement & turning
         * Exact Controls&Movement.s:5179-5182 & 5237-5240: turning clears fire_anim (and fire_duration,
         * which ColdStartup.s:1587 .no_anim clears on the very next VBlank when fire_anim == 0!)
         * so the player can immediately fire in the new direction while hg_audio_play_player_fire_sfx
         * prevents any previous fire sound from superimposing! */
        if (action == HG_ACT_TURN_LEFT) {
            p->lock_count = 0; p->used_count = 0; p->fire_anim = 0; p->fire_duration = 0; p->fire_visible = false;
            hg_map_place_player_head_in_map(w, player_idx, false);
            p->direction = (p->direction - 1) & 3;
            hg_map_place_player_head_in_map(w, player_idx, true);
            return true;
        }
        if (action == HG_ACT_TURN_RIGHT) {
            p->lock_count = 0; p->used_count = 0; p->fire_anim = 0; p->fire_duration = 0; p->fire_visible = false;
            hg_map_place_player_head_in_map(w, player_idx, false);
            p->direction = (p->direction + 1) & 3;
            hg_map_place_player_head_in_map(w, player_idx, true);
            return true;
        }
        if (action == HG_ACT_FORWARD || action == HG_ACT_BACKWARD ||
            action == HG_ACT_STEP_LEFT || action == HG_ACT_STEP_RIGHT) {
            return hg_map_execute_step_move(w, player_idx, action, false, scrolly);
        }
        if (action >= HG_ACT_THROW_G && action <= HG_ACT_THROW_G1) {
            bool is_btn = false, is_push = false;
            hg_map_player_facing_button_or_block(w, player_idx, &is_btn, &is_push);
            if (is_push) return false;
            if (is_btn) {
                action = HG_ACT_ACTIVATE;
            } else {
                int dist_idx = (action == HG_ACT_THROW_G) ? (int)p->throw_grenade : (int)(HG_ACT_THROW_G1 - action);
                bool ok = hg_combat_throw_grenade(w, player_idx, dist_idx, scrolly);
                if (ok) hg_map_recalc_player_weight(w, p);
                return ok;
            }
        }
        if (action == HG_ACT_PUSH_BLOCK) {
            /* Fire + Up (or LMB center click on pushable block): push block if facing one, else step forward! */
            static const int8_t k_dx[4] = { 0, +1,  0, -1};
            static const int8_t k_dy[4] = {-1,  0, +1,  0};
            uint8_t dir = p->direction & 3;
            int fx = (int)p->xpos + k_dx[dir];
            int fy = (int)p->ypos + k_dy[dir];
            if (fx >= 0 && fx < HG_MAP_WIDTH && fy >= 0 && fy < HG_MAP_DEPTH) {
                uint32_t f_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)fy * W_STRIDE + (uint32_t)fx;
                uint32_t fc1 = hg_map_get_cell1(w, f_idx);
                if (fc1 & KEEP_PUSHABLE_BIT) {
                    /* Scan row of consecutive pushable blocks in direction dir (Controls&Movement.s:6544-6628) */
                    hg_map_place_player_head_in_map(w, player_idx, false);
                    bool can_push = true;
                    if (p->floor > 0 && !(fc1 & KEEP_FLOOR_BIT)) {
                        uint32_t bc1 = hg_map_get_cell1(w, f_idx - A_STRIDE);
                        uint8_t bblk = (uint8_t)((bc1 >> 11) & 0x3FU);
                        if ((bc1 & KEEP_BLOCK_BIT) && ((bblk >= 8 && bblk <= 15) || (bblk >= 21 && bblk <= 47))) {
                            can_push = false;
                        }
                    }
                    int count = 0;
                    int tx = fx, ty = fy;
                    while (can_push && tx >= 0 && tx < HG_MAP_WIDTH && ty >= 0 && ty < HG_MAP_DEPTH) {
                        uint32_t tidx = (uint32_t)p->floor * A_STRIDE + (uint32_t)ty * W_STRIDE + (uint32_t)tx;
                        uint32_t tc1 = hg_map_get_cell1(w, tidx);
                        if (tc1 & KEEP_PUSHABLE_BIT) {
                            count++;
                            tx += k_dx[dir];
                            ty += k_dy[dir];
                        } else {
                            break;
                        }
                    }
                    if (!can_push || count <= 0 || tx < 0 || tx >= HG_MAP_WIDTH || ty < 0 || ty >= HG_MAP_DEPTH) {
                        p->blocked2_count = 150;
                        hg_map_place_player_head_in_map(w, player_idx, true);
                        return false;
                    }
                    uint32_t end_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)ty * W_STRIDE + (uint32_t)tx;
                    uint32_t end_c1 = hg_map_get_cell1(w, end_idx);
                    if (end_c1 & KEEP_AUX_BIT) {
                        uint8_t eaux = (uint8_t)((end_c1 >> 28) & 0xFU);
                        if (eaux >= 2 && eaux <= 7) {
                            p->blocked2_count = 150;
                            hg_map_place_player_head_in_map(w, player_idx, true);
                            return false;
                        }
                    }
                    bool moved_all = true;
                    for (int step = count; step >= 1; step--) {
                        uint32_t s_idx = (uint32_t)p->floor * A_STRIDE +
                                         (uint32_t)(p->ypos + step * k_dy[dir]) * W_STRIDE +
                                         (uint32_t)(p->xpos + step * k_dx[dir]);
                        uint32_t d_idx = (uint32_t)p->floor * A_STRIDE +
                                         (uint32_t)(p->ypos + (step + 1) * k_dy[dir]) * W_STRIDE +
                                         (uint32_t)(p->xpos + (step + 1) * k_dx[dir]);
                        if (!hg_map_move_pushable_cell(w, s_idx, d_idx, scrolly)) {
                            moved_all = false;
                            break;
                        }
                    }
                    if (!moved_all) {
                        p->blocked2_count = 150;
                        hg_map_place_player_head_in_map(w, player_idx, true);
                        return false;
                    }
                    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 1, 1, 63, 452, 0);
                    hg_map_check_floor_pad(w, p->cell_idx, false, scrolly);
                    p->xpos = (uint8_t)fx;
                    p->ypos = (uint8_t)fy;
                    p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
                    p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
                    hg_map_place_player_head_in_map(w, player_idx, true);
                    hg_map_check_floor_pad(w, p->cell_idx, true, scrolly);
                    hg_combat_test_mine(w, player_idx, scrolly);
                    return true;
                }
            }
            return hg_map_execute_step_move(w, player_idx, HG_ACT_FORWARD, false, scrolly);
        }
        if (action == HG_ACT_PULL_BLOCK) {
            /* Fire + Down (or RMB center click on pushable block): pull block if facing one, else step backward! */
            static const int8_t k_dx[4] = { 0, +1,  0, -1};
            static const int8_t k_dy[4] = {-1,  0, +1,  0};
            uint8_t dir = p->direction & 3;
            int fx = (int)p->xpos + k_dx[dir];
            int fy = (int)p->ypos + k_dy[dir];
            int bx = (int)p->xpos - k_dx[dir];
            int by = (int)p->ypos - k_dy[dir];
            if (fx >= 0 && fx < HG_MAP_WIDTH && fy >= 0 && fy < HG_MAP_DEPTH) {
                uint32_t f_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)fy * W_STRIDE + (uint32_t)fx;
                uint32_t fc1 = hg_map_get_cell1(w, f_idx);
                if (fc1 & KEEP_PUSHABLE_BIT) {
                    if (bx < 0 || bx >= HG_MAP_WIDTH || by < 0 || by >= HG_MAP_DEPTH) {
                        p->blocked2_count = 150;
                        return false;
                    }
                    uint32_t b_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)by * W_STRIDE + (uint32_t)bx;
                    uint32_t bc1 = hg_map_get_cell1(w, b_idx);
                    uint32_t cur_c1 = hg_map_get_cell1(w, p->cell_idx);
                    bool can_pull = !(bc1 & KEEP_BLOCK_BIT);
                    if (can_pull && p->floor > 0 && !(bc1 & KEEP_FLOOR_BIT)) {
                        uint32_t bbelow = hg_map_get_cell1(w, b_idx - A_STRIDE);
                        uint8_t bblk = (uint8_t)((bbelow >> 11) & 0x3FU);
                        if ((bbelow & KEEP_BLOCK_BIT) && ((bblk >= 8 && bblk <= 15) || (bblk >= 21 && bblk <= 47))) {
                            can_pull = false;
                        }
                    }
                    if (can_pull && (cur_c1 & KEEP_AUX_BIT)) {
                        uint8_t caux = (uint8_t)((cur_c1 >> 28) & 0xFU);
                        if (caux >= 2 && caux <= 7) can_pull = false;
                    }
                    if (!can_pull) {
                        p->blocked2_count = 150;
                        return false;
                    }
                    hg_map_place_player_head_in_map(w, player_idx, false);
                    uint32_t old_p_idx = p->cell_idx;
                    if (!hg_map_move_pushable_cell(w, f_idx, old_p_idx, scrolly)) {
                        p->blocked2_count = 150;
                        hg_map_place_player_head_in_map(w, player_idx, true);
                        return false;
                    }
                    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 1, player_idx & 1, 63, 452, 0);
                    p->xpos = (uint8_t)bx;
                    p->ypos = (uint8_t)by;
                    p->scroll_x = (p->xpos < 4) ? 4 : ((p->xpos > 18) ? 18 : p->xpos);
                    p->scroll_y = (p->ypos < 2) ? 2 : ((p->ypos > 20) ? 20 : p->ypos);
                    hg_map_place_player_head_in_map(w, player_idx, true);
                    hg_map_check_floor_pad(w, p->cell_idx, true, scrolly);
                    hg_combat_test_mine(w, player_idx, scrolly);
                    return true;
                }
            }
            return hg_map_execute_step_move(w, player_idx, HG_ACT_BACKWARD, false, scrolly);
        }
        if (action == HG_ACT_ACTIVATE) {
            /* Pressing ONLY Fire does NOT push blocks or open doors: it toggles wall switches or fires/uses held item!
             * Furthermore, when facing a pushable/pullable block (KEEP_PUSHABLE_BIT), Fire alone must NOT fire weapon! */
            static const int8_t k_dx[4] = { 0, +1,  0, -1};
            static const int8_t k_dy[4] = {-1,  0, +1,  0};
            uint8_t dir = p->direction & 3;
            int fx = (int)p->xpos + k_dx[dir];
            int fy = (int)p->ypos + k_dy[dir];
            if (fx >= 0 && fx < HG_MAP_WIDTH && fy >= 0 && fy < HG_MAP_DEPTH) {
                uint32_t f_idx = (uint32_t)p->floor * A_STRIDE + (uint32_t)fy * W_STRIDE + (uint32_t)fx;
                uint32_t fc1 = hg_map_get_cell1(w, f_idx);
                if (fc1 & KEEP_PUSHABLE_BIT) {
                    return false;
                }
                if (fc1 & KEEP_PANEL_BIT) {
                    uint32_t ptype = (fc1 >> 19) & 3U;
                    if (ptype == 1 || ptype == 2) {
                        uint8_t btn_idx = (uint8_t)((fc1 >> 23) & 0x1F);
                        bool pushing_in = (ptype == 2); /* panel 2=out -> push IN; panel 1=in -> push OUT */
                        uint32_t new_ptype = pushing_in ? 1U : 2U;
                        fc1 = (fc1 & ~KEEP_PANEL) | (new_ptype << 19) | KEEP_PANEL_BIT;
                        hg_map_set_cell1(w, f_idx, fc1);

                        if (w->buttons && btn_idx < 32) {
                            const uint8_t *btn = w->buttons + (size_t)btn_idx * 28;
                            if ((int8_t)btn[0] == -1) {
                                uint8_t  act  = pushing_in ? btn[1] : btn[2];
                                uint32_t data = hg_be32(btn + (pushing_in ? 4 : 8));
                                do_button_action(w, act, data, scrolly);
                            }
                        }
                        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, player_idx & 1, 63, 182, 0);
                        return true;
                    }
                }
            }
            return hg_combat_fire_weapon(w, player_idx, scrolly);
        }
        if (action == HG_ACT_RELOAD) {
            return hg_combat_reload_weapon(w, player_idx, scrolly);
        }
    }
    return false;
}

