#include "hg_map_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Move animated sliding doors (exact C port of move_doors in Main.s:2230-2425) */
static void tick_doors(HG_MapWorld *w) {
    if (!w || !w->doors) return;
    bool any_door_moving = false;
    for (int i = 0; i < 32; i++) {
        uint8_t *door = w->doors + i * 12;
        uint16_t dpos = hg_be16(door + 0);
        if (dpos == 0) continue;
        uint32_t cidx = (uint32_t)(dpos >> 2);
        if (cidx >= HG_MAP_TOTAL_CELLS) continue;

        int8_t delay = (int8_t)door[8];
        if (delay >= 0) {
            uint32_t c1 = hg_map_get_cell1(w, cidx);
            if (!(c1 & KEEP_BLOCK_BIT)) {
                door[9]++;
                if ((int8_t)door[9] >= delay) {
                    door[9] = 0;
                    door[2] = 2; /* Trigger auto-close */
                }
            }
        }

        uint8_t trig = door[2];
        if (trig == 1) {
            door[2] = 0;
            if (door[3] != 3 && door[3] != 1) door[3] = 1;
        } else if (trig == 2) {
            door[2] = 0;
            if (door[3] != 3 && door[3] != 2) door[3] = 2;
        } else if (trig == 3) {
            if (door[3] == 0) { door[3] = 3; door[2] = 0; }
        } else if (trig == 4) {
            if (door[3] == 3) { door[3] = 0; door[2] = 0; }
        }

        if (door[3] == 1) {
            /* Opening (exact Main.s:2330-2358: never touch KEEP_OPAQUE_BIT on doors!) */
            uint32_t c1 = hg_map_get_cell1(w, cidx);
            if (!(c1 & KEEP_BLOCK_BIT)) { door[3] = 0; hg_audio_stop_door_sfx(); continue; }
            uint8_t blk = (uint8_t)((c1 >> 11) & 0x3F);
            if (blk != 20 && blk != 21) { door[3] = 0; hg_audio_stop_door_sfx(); continue; }
            uint8_t var = (uint8_t)((c1 >> 23) & 0x1F);
            if (var >= 10) {
                door[9] = 0;
                door[3] = 0;
                c1 &= ~(KEEP_BLOCK | KEEP_VARIANT);
                hg_map_set_cell1(w, cidx, c1);
                hg_audio_stop_door_sfx();
                hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_CHIP, 4, 2, 568, 0);
            } else {
                if (var == 0) hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_CHIP, 5, 2, 428, 0);
                var++;
                c1 = (c1 & ~KEEP_VARIANT) | ((uint32_t)var << 23);
                hg_map_set_cell1(w, cidx, c1);
                any_door_moving = true;
            }
        } else if (door[3] == 2) {
            /* Closing (exact Main.s:2404-2408: NEVER set KEEP_OPAQUE_BIT so cells above/below door are never occluded!) */
            uint32_t c1 = hg_map_get_cell1(w, cidx);
            uint32_t dtype = hg_be32(door + 4);
            uint8_t var = 10;
            if (c1 & KEEP_BLOCK_BIT) {
                uint8_t blk = (uint8_t)((c1 >> 11) & 0x3F);
                if (blk != 20 && blk != 21) { door[3] = 0; hg_audio_stop_door_sfx(); continue; } /* Obstructed by player/monster */
                var = (uint8_t)((c1 >> 23) & 0x1F);
                if (var == 0) {
                    door[3] = 0;
                    hg_audio_stop_door_sfx();
                    continue;
                }
            }
            if (var == 10) hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_CHIP, 5, 2, 428, 0);
            var--;
            c1 = (c1 & ~(KEEP_BLOCK | KEEP_VARIANT)) | dtype | ((uint32_t)var << 23);
            hg_map_set_cell1(w, cidx, c1);
            if (var == 0) {
                door[3] = 0;
                hg_audio_stop_door_sfx();
                hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_CHIP, 4, 2, 568, 0);
            } else {
                any_door_moving = true;
            }
        }
    }
    if (!any_door_moving) {
        hg_audio_stop_door_sfx();
    }
}

/* Helper: find player standing at cell_idx (or -1) */
static int find_player_at_cell(const HG_MapWorld *w, uint32_t cell_idx) {
    for (int p = 0; p < 4; p++) {
        if (w->players[p].cell_idx == cell_idx) return p;
    }
    return -1;
}

/* Move elevators / lifts (exact C port of move_lifts in Main.s:1807-2205) */
static void tick_lifts(HG_MapWorld *w) {
    if (!w || !w->lifts) return;
    w->on_a_lift = false;

    for (int i = 0; i < 32; i++) {
        uint8_t *lift = w->lifts + i * 10;
        uint16_t lpos = hg_be16(lift + 0);
        if (lpos == 0) continue;

        uint32_t cidx = (uint32_t)(lpos >> 2);
        if (cidx >= HG_MAP_TOTAL_CELLS) continue;
        uint32_t d0 = hg_map_get_cell1(w, cidx);

        uint8_t dir = lift[5];
        if (dir == LIFT_AUTOMOVE_UP) {
            dir = (d0 & KEEP_BLOCK_BIT) ? LIFT_GOING_UP : LIFT_STOPPED;
            lift[5] = dir;
        } else if (dir == LIFT_AUTOMOVE_DOWN) {
            dir = (d0 & KEEP_BLOCK_BIT) ? LIFT_GOING_DOWN : LIFT_STOPPED;
            lift[5] = dir;
        }

        if (dir == LIFT_GOING_UP) {
            if (lift[2] >= lift[4]) {
                lift[5] = lift[7]; /* reached max_height -> lift_up next state */
                dir = lift[5];
            } else if (cidx + A_STRIDE < HG_MAP_TOTAL_CELLS) {
                uint32_t dst = cidx + A_STRIDE;
                uint32_t dst_c1 = hg_map_get_cell1(w, dst);
                if ((dst_c1 & (KEEP_BLOCK | KEEP_PANEL | KEEP_FLOOR)) == 0) {
                    bool has_obj = ((d0 & (KEEP_BLOCK | KEEP_AUX)) != 0);
                    bool can_carry = true;
                    if (d0 & KEEP_BLOCK) {
                        if (lift[6] == 0) {
                            can_carry = false;
                        } else if (!(d0 & KEEP_PUSHABLE_BIT)) {
                            uint8_t blk = (uint8_t)((d0 >> 11) & 0x3F);
                            if (!((blk >= 8 && blk <= 15) || (blk >= 24 && blk <= 27) || (blk >= 32 && blk <= 47))) {
                                can_carry = false;
                            }
                        }
                    }
                    if (can_carry) {
                        lift[2]++;
                        hg_wbe16(lift + 0, (uint16_t)(lpos + A_STRIDE * 4));
                        if (!has_obj) {
                            hg_map_set_cell1(w, cidx, (d0 & ~KEEP_FLOOR) | (7U << 11) | KEEP_BLOCK_BIT);
                            hg_map_set_cell1(w, dst,  (dst_c1 & ~KEEP_FLOOR) | (d0 & KEEP_FLOOR));
                        } else {
                            uint32_t move_mask = KEEP_BLOCK_FALL | KEEP_FLOOR | KEEP_VARIANT | KEEP_AUX;
                            uint8_t sblk = (uint8_t)((d0 >> 11) & 0x3FU);
                            if ((d0 & KEEP_BLOCK_BIT) && (sblk == 22 || sblk == 23)) {
                                /* Main.s:1914-1924: leave in-flight grenade block untouched when lift moves! */
                                move_mask = KEEP_FLOOR | KEEP_AUX;
                            }
                            hg_map_set_cell1(w, cidx, (d0 & ~move_mask) | (7U << 11) | KEEP_BLOCK_BIT);
                            hg_map_set_cell1(w, dst,  (dst_c1 & ~move_mask) | (d0 & move_mask));

                            if ((d0 & KEEP_PUSHABLE_BIT) && w->pushables) {
                                /* Main.s:1890 move_pushable_address: update pushables[32] when lift carries a pushable block! */
                                uint16_t old_off = (uint16_t)(cidx * 4);
                                uint16_t new_off = (uint16_t)(dst * 4);
                                for (int pi = 0; pi < 32; pi++) {
                                    uint8_t *pe = w->pushables + pi * 6;
                                    uint16_t ppos = hg_be16(pe + 0);
                                    if (ppos == 0) break;
                                    if (ppos == old_off) { hg_wbe16(pe + 0, new_off); break; }
                                }
                            }

                            uint32_t c2_src = hg_map_get_cell2(w, cidx);
                            uint32_t c2_dst = hg_map_get_cell2(w, dst);
                            hg_map_set_cell2(w, dst, (c2_dst & ~(KEEP_AUX_DATA | KEEP_HATCH_TIME)) |
                                                     (c2_src &  (KEEP_AUX_DATA | KEEP_HATCH_TIME)));

                            uint32_t c3_src = hg_map_get_cell3(w, cidx);
                            uint32_t c3_dst = hg_map_get_cell3(w, dst);
                            hg_map_set_cell3(w, dst, (c3_dst & ~(KEEP_ITEM_FIELDS | KEEP_NO_QUESTION)) |
                                                     (c3_src &  (KEEP_ITEM_FIELDS | KEEP_NO_QUESTION)));

                            int pid = find_player_at_cell(w, cidx);
                            if (pid >= 0) {
                                w->players[pid].floor++;
                                w->players[pid].cell_idx = dst;
                                hg_map_place_player_head_in_map(w, pid, true);
                                w->on_a_lift = true;
                            }
                            for (int si = 0; si < HG_MAX_SENTRIES; si++) {
                                if (w->sentries[si].active && w->sentries[si].cell_idx == cidx) {
                                    w->sentries[si].cell_idx = dst;
                                }
                            }
                            for (int mi = 0; mi < HG_MAX_MONSTERS; mi++) {
                                if (w->monsters[mi].active && w->monsters[mi].cell_idx == cidx) {
                                    w->monsters[mi].floor++;
                                    w->monsters[mi].cell_idx = dst;
                                }
                            }
                        }
                        continue;
                    }
                }
            }
        } else if (dir == LIFT_GOING_DOWN) {
            if (lift[2] <= lift[3]) {
                lift[5] = lift[8]; /* reached min_height -> lift_down next state */
                dir = lift[5];
            } else if (cidx >= A_STRIDE) {
                uint32_t dst = cidx - A_STRIDE;
                lift[2]--;
                hg_wbe16(lift + 0, (uint16_t)(lpos - A_STRIDE * 4));

                if ((d0 & (KEEP_AUX | KEEP_BLOCK)) == 0) {
                    uint32_t dst_c1 = hg_map_get_cell1(w, dst);
                    hg_map_set_cell1(w, cidx, d0 & ~KEEP_FLOOR);
                    hg_map_set_cell1(w, dst,  (dst_c1 & ~(KEEP_BLOCK_FALL | KEEP_FLOOR | KEEP_VARIANT)) | (d0 & KEEP_FLOOR));
                } else {
                    uint32_t s_cur = cidx;
                    uint32_t d_cur = dst;
                    while (s_cur < HG_MAP_TOTAL_CELLS) {
                        uint32_t sc1 = hg_map_get_cell1(w, s_cur);
                        if ((sc1 & (KEEP_AUX | KEEP_BLOCK)) == 0) break;
                        uint32_t flr_bits = sc1 & KEEP_FLOOR;
                        if (flr_bits != 0 && flr_bits != ((2U << 9) | KEEP_FLOOR_BIT)) break;

                        uint32_t dc1 = hg_map_get_cell1(w, d_cur);
                        uint32_t c2_src = hg_map_get_cell2(w, s_cur);
                        uint32_t c2_dst = hg_map_get_cell2(w, d_cur);
                        hg_map_set_cell2(w, d_cur, (c2_dst & ~(KEEP_AUX_DATA | KEEP_HATCH_TIME)) |
                                                   (c2_src &  (KEEP_AUX_DATA | KEEP_HATCH_TIME)));
                        uint32_t c3_src = hg_map_get_cell3(w, s_cur);
                        uint32_t c3_dst = hg_map_get_cell3(w, d_cur);
                        hg_map_set_cell3(w, d_cur, (c3_dst & ~(KEEP_ITEM_FIELDS | KEEP_NO_QUESTION)) |
                                                   (c3_src &  (KEEP_ITEM_FIELDS | KEEP_NO_QUESTION)));

                        if (sc1 & KEEP_OPAQUE_BIT) {
                            hg_map_set_cell1(w, s_cur, sc1 & ~KEEP_FLOOR);
                            hg_map_set_cell1(w, d_cur, (dc1 & ~(KEEP_BLOCK_FALL | KEEP_FLOOR | KEEP_VARIANT)) | (sc1 & KEEP_FLOOR));
                            break;
                        }
                        uint32_t move_mask = KEEP_BLOCK_FALL | KEEP_FLOOR | KEEP_VARIANT | KEEP_AUX;
                        uint8_t sblk = (uint8_t)((sc1 >> 11) & 0x3FU);
                        if ((sc1 & KEEP_BLOCK_BIT) && (sblk == 22 || sblk == 23)) {
                            /* Main.s:2075-2084: leave in-flight grenade block untouched when lift moves! */
                            move_mask = KEEP_FLOOR | KEEP_AUX;
                        }
                        hg_map_set_cell1(w, s_cur, sc1 & ~move_mask);
                        hg_map_set_cell1(w, d_cur, (dc1 & ~move_mask) | (sc1 & move_mask));

                        if ((sc1 & KEEP_PUSHABLE_BIT) && w->pushables) {
                            /* Main.s:2059 move_pushable_address: update pushables[32] when lift carries a pushable block! */
                            uint16_t old_off = (uint16_t)(s_cur * 4);
                            uint16_t new_off = (uint16_t)(d_cur * 4);
                            for (int pi = 0; pi < 32; pi++) {
                                uint8_t *pe = w->pushables + pi * 6;
                                uint16_t ppos = hg_be16(pe + 0);
                                if (ppos == 0) break;
                                if (ppos == old_off) { hg_wbe16(pe + 0, new_off); break; }
                            }
                        }

                        int pid = find_player_at_cell(w, s_cur);
                        if (pid >= 0) {
                            if (w->players[pid].floor > 0) w->players[pid].floor--;
                            w->players[pid].cell_idx = d_cur;
                            hg_map_place_player_head_in_map(w, pid, true);
                            w->on_a_lift = true;
                        }
                        for (int si = 0; si < HG_MAX_SENTRIES; si++) {
                            if (w->sentries[si].active && w->sentries[si].cell_idx == s_cur) {
                                w->sentries[si].cell_idx = d_cur;
                            }
                        }
                        for (int mi = 0; mi < HG_MAX_MONSTERS; mi++) {
                            if (w->monsters[mi].active && w->monsters[mi].cell_idx == s_cur) {
                                if (w->monsters[mi].floor > 0) w->monsters[mi].floor--;
                                w->monsters[mi].cell_idx = d_cur;
                            }
                        }
                        s_cur += A_STRIDE;
                        d_cur += A_STRIDE;
                    }
                }
                continue;
            }
        }

        /* Stopped + Automove check (Main.s:2148-2198) */
        uint8_t automove = lift[9];
        if (automove != 0) {
            uint16_t cur_pos = hg_be16(lift + 0);
            uint32_t cur_c = hg_map_get_cell1(w, cur_pos >> 2);
            uint8_t blk = (uint8_t)((cur_c >> 11) & 0x3F);
            bool has_rider = ((cur_c & KEEP_PUSHABLE_BIT) != 0) ||
                             ((cur_c & KEEP_BLOCK_BIT) &&
                              ((blk >= 8 && blk <= 15) || (blk >= 24 && blk <= 27) || (blk >= 32 && blk <= 47)));
            if (has_rider) {
                if (automove == 1) {
                    if (lift[2] <= lift[3]) lift[5] = LIFT_AUTOMOVE_UP;
                } else if (automove == 2) {
                    if (lift[2] >= lift[4]) lift[5] = LIFT_AUTOMOVE_DOWN;
                } else {
                    if (lift[2] <= lift[3])      lift[5] = LIFT_AUTOMOVE_UP;
                    else if (lift[2] >= lift[4]) lift[5] = LIFT_AUTOMOVE_DOWN;
                }
            }
        }
    }
}

/* Check proximity text triggers and push authentic mission messages to scrolly (Main.s:552-615) */
static void tick_text_triggers(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->text_triggers || !w->text_mesgs || !scrolly) return;
    for (int i = 0; i < 50; i++) {
        uint8_t *trig = w->text_triggers + i * 6;
        int32_t tpos = (int32_t)hg_be32(trig + 0);
        if (tpos == 0) break;
        if (tpos < 0) continue;
        uint32_t tidx = (uint32_t)(tpos >> 2);
        for (int p = 0; p < 4; p++) {
            if (!w->players[p].dead && w->players[p].window_type != 7 && w->players[p].cell_idx == tidx) {
                uint16_t moff = hg_be16(trig + 4);
                if (moff + 16 < 3072) {
                    /* Exact Main.s:600-612: scroll_node_text is at node + 8!
                     * Check speaker constraint at scroll_node_text + 4 (moff + 12):
                     *   if <= '4', only triggers when stepped on by that specific player ('1' + p);
                     *   if == '6', patches '1' + p into scroll_node_text + 4! */
                    uint8_t *txt = w->text_mesgs + moff + 8;
                    uint8_t p_chr = (uint8_t)('1' + p);
                    if (txt[4] <= '4' && txt[4] >= '1' && txt[4] != p_chr) {
                        continue;
                    }
                    if (txt[4] == '6') {
                        txt[4] = p_chr;
                    }
                    hg_wbe32(trig + 0, 0xFFFFFFFFU); /* Mark triggered */
                    hg_scrolly_push_msg(scrolly, txt);
                }
                break;
            }
        }
    }
}

void hg_map_bind_game_chip(HG_MapWorld *world, const uint8_t *game_chip, size_t game_chip_sz) {
    if (!world) return;
    world->game_chip    = game_chip;
    world->game_chip_sz = game_chip_sz;
}

/* Exact blocks_fall (Main.s:4221-4380): drop unsupported pushable blocks 1 floor down every 6 ticks & crush monsters/players below! */
static void tick_blocks_fall(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->pushables) return;
    for (int i = 0; i < 32; i++) {
        uint8_t *pe = w->pushables + i * 6;
        uint16_t ppos = hg_be16(pe + 0);
        if (ppos == 0) continue;
        uint32_t cidx = (uint32_t)(ppos >> 2);
        if (cidx < A_STRIDE || cidx >= HG_MAP_TOTAL_CELLS) continue;

        uint32_t c1 = hg_map_get_cell1(w, cidx);
        if (c1 & KEEP_FLOOR_BIT) continue;
        uint32_t below_idx = cidx - A_STRIDE;
        uint32_t bc1 = hg_map_get_cell1(w, below_idx);
        if (bc1 & KEEP_BLOCK_BIT) {
            /* Exact Main.s:4416-4477:
             * - If block below is a Teleport Gate (bblk == 6), fall into it so move_pushable_cell teleports the block!
             * - If block below is a downward stair (bblk == 16..19), slide diagonally down the stair direction if clear! */
            uint8_t bblk = (uint8_t)((bc1 >> 11) & 0x3FU);
            if (bblk >= 16 && bblk <= 19) {
                static const int32_t k_stair_slide[4] = { W_STRIDE, -1, -W_STRIDE, +1 };
                int32_t slide_idx = (int32_t)cidx + k_stair_slide[bblk - 16];
                if (slide_idx >= A_STRIDE && slide_idx < HG_MAP_TOTAL_CELLS) {
                    uint32_t sc1 = hg_map_get_cell1(w, (uint32_t)slide_idx);
                    if (!(sc1 & (KEEP_BLOCK_BIT | KEEP_FLOOR_BIT | KEEP_OPAQUE_BIT))) {
                        below_idx = (uint32_t)slide_idx - A_STRIDE;
                        bc1 = hg_map_get_cell1(w, below_idx);
                        bblk = (bc1 & KEEP_BLOCK_BIT) ? (uint8_t)((bc1 >> 11) & 0x3FU) : 0;
                    }
                }
            }
            if ((bc1 & KEEP_BLOCK_BIT) && bblk != 6) {
                /* If standing on a monster or player directly below, squash them for 2500 raw damage! (Main.s:4478-4496) */
                if (bblk >= 8 && bblk <= 15) {
                    hg_combat_damage_monster_at(w, below_idx, 2500U << 6, false, -1);
                } else if (bblk >= 24 && bblk <= 27) {
                    hg_combat_damage_sentry_at(w, below_idx, 2500U, false);
                } else if (bblk >= 32 && bblk <= 47) {
                    int sp = (bblk - 32) >> 2;
                    if (sp >= 0 && sp < 4) hg_combat_damage_player(w, sp, 2500U, false, false, false, scrolly);
                }
                continue;
            }
        }

        if (!hg_map_move_pushable_cell(w, cidx, below_idx, scrolly)) continue;
        uint32_t land_c1 = hg_map_get_cell1(w, below_idx);
        bool hit_sound = ((land_c1 & KEEP_FLOOR_BIT) != 0);
        if (below_idx >= A_STRIDE) {
            uint32_t under_idx = below_idx - A_STRIDE;
            uint32_t uc1 = hg_map_get_cell1(w, under_idx);
            if (uc1 & KEEP_OPAQUE_BIT) hit_sound = true;
            if (uc1 & KEEP_BLOCK_BIT) {
                uint8_t ublk = (uint8_t)((uc1 >> 11) & 0x3FU);
                if (ublk >= 8 && ublk <= 15) {
                    hg_combat_damage_monster_at(w, under_idx, 20000U, true, -1);
                } else if (ublk >= 24 && ublk <= 27) {
                    hg_combat_damage_sentry_at(w, under_idx, 20000U, true);
                } else if (ublk >= 32 && ublk <= 47) {
                    int sp = (ublk - 32) >> 2;
                    if (sp >= 0 && sp < 4) hg_combat_damage_player(w, sp, 20000U, false, false, true, scrolly);
                } else {
                    hit_sound = true;
                }
            }
        }
        if (hit_sound) {
            hg_combat_play_cell_sfx(w, below_idx, HG_SFX_BANK_EXTRA, 28, 1, 153, 0);
            w->shake_power = 1; /* Exact Main.s:4307: move.b #1,shake_power(a5) */
            w->shake_y     = 0;
        }
    }
}

/* Players gravity & falling (players_fall in Main.s:4014-4209) */
static void tick_players_fall(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    for (int p = 0; p < 4; p++) {
        HG_PlayerState *ps = &w->players[p];
        if (ps->dead || ps->window_type == 7) continue;

        uint32_t cidx = (uint32_t)ps->floor * A_STRIDE + (uint32_t)ps->ypos * W_STRIDE + (uint32_t)ps->xpos;
        ps->cell_idx = cidx;
        uint32_t c1 = hg_map_get_cell1(w, cidx);

        /* 1. Deep water slow-sinking check (Main.s:4046-4059) */
        if ((c1 & KEEP_WATER_BIT) && (((c1 >> 17) & 3U) >= 2U)) {
            if (ps->water_fall > 0) {
                ps->water_fall--;
                ps->fall_damage = 0;
                continue;
            }
            ps->water_fall  = 2;
            ps->fall_damage = 0;
        } else {
            ps->water_fall = 0;
        }

        /* 2. Support check: current floor, 2-story tree below, or solid block below (Main.s:4060-4074) */
        bool end_fall = false;
        if ((c1 & KEEP_FLOOR_BIT) || ps->floor == 0) {
            end_fall = true;
        } else if (ps->floor > 1) {
            uint32_t c_below2 = hg_map_get_cell1(w, cidx - 2 * A_STRIDE);
            if ((c_below2 & KEEP_BLOCK) == ((4U << 11) | KEEP_BLOCK_BIT)) {
                end_fall = true;
            }
        }

        if (!end_fall) {
            uint32_t below_idx = cidx - A_STRIDE;
            uint32_t c_below = hg_map_get_cell1(w, below_idx);
            if (c_below & KEEP_BLOCK_BIT) {
                uint8_t bblk = (uint8_t)((c_below >> 11) & 0x3FU);
                bool open_door_below = ((bblk == 20 || bblk == 21) && (((c_below >> 23) & 0x1FU) >= 5));
                if (!open_door_below) {
                    if (bblk == 6) {
                        /* Teleport gate below (Main.s:4130-4139) */
                        uint32_t tele_idx = (hg_map_get_cell3(w, below_idx) & 0xFFFFU) >> 2;
                        if (tele_idx < HG_MAP_TOTAL_CELLS) {
                            hg_map_place_player_head_in_map(w, p, false);
                            uint32_t tc1 = hg_map_get_cell1(w, tele_idx);
                            bool tele_blocked = false;
                            if (tc1 & KEEP_BLOCK_BIT) {
                                uint8_t tblk = (uint8_t)((tc1 >> 11) & 0x3FU);
                                if (tblk < 8 || (tblk >= 16 && tblk <= 23) || (tblk >= 32 && tblk <= 47)) {
                                    tele_blocked = true;
                                } else if (tblk >= 8 && tblk <= 15) {
                                    for (int mi = 0; mi < HG_MAX_MONSTERS; mi++) {
                                        if (w->monsters[mi].active && w->monsters[mi].cell_idx == tele_idx) {
                                            w->monsters[mi].active = false; w->monsters[mi].fitness = 0;
                                        }
                                    }
                                    hg_map_set_cell1(w, tele_idx, tc1 & ~KEEP_PERSON);
                                } else if (tblk >= 24 && tblk <= 27) {
                                    for (int si = 0; si < HG_MAX_SENTRIES; si++) {
                                        if (w->sentries[si].active && w->sentries[si].cell_idx == tele_idx) {
                                            w->sentries[si].active = false; w->sentries[si].fitness = 0;
                                        }
                                    }
                                    hg_map_set_cell1(w, tele_idx, tc1 & ~KEEP_PERSON);
                                }
                            }
                            if (tele_blocked) {
                                ps->blocked_count = 150;
                                ps->fall_damage   = 0;
                                hg_map_place_player_head_in_map(w, p, true);
                                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 9, p & 1, 63, 569, 0);
                                continue;
                            }
                            hg_map_check_floor_pad(w, cidx, false, scrolly);
                            ps->floor = (uint8_t)(tele_idx / A_STRIDE);
                            uint32_t rem = tele_idx % A_STRIDE;
                            ps->ypos  = (uint8_t)(rem / W_STRIDE);
                            ps->xpos  = (uint8_t)(rem % W_STRIDE);
                            ps->scroll_x = (ps->xpos < 4) ? 4 : ((ps->xpos > 18) ? 18 : ps->xpos);
                            ps->scroll_y = (ps->ypos < 2) ? 2 : ((ps->ypos > 20) ? 20 : ps->ypos);
                            ps->fall_damage = 0;
                            ps->fire_flash_col = 17;
                            ps->fire_flash_dur = 10;
                            hg_map_place_player_head_in_map(w, p, true);
                            hg_map_check_floor_pad(w, ps->cell_idx, true, scrolly);
                            hg_combat_test_mine(w, p, scrolly);
                            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p & 1, 63, 683, 0);
                            continue;
                        }
                    } else if (bblk >= 8 && bblk <= 15) {
                        /* Squash monster below for 2500 << 6 raw damage (Main.s:4161-4176)! */
                        hg_combat_damage_monster_at(w, below_idx, 2500U << 6, false, p);
                    } else if (bblk >= 24 && bblk <= 27) {
                        /* Squash sentry below for 2500 raw damage (Main.s:4154-4155, 4198-4211)! */
                        hg_combat_damage_sentry_at(w, below_idx, 2500U, false);
                    } else if (bblk >= 32 && bblk <= 47) {
                        /* Squash teammate below for 2500 raw damage (Main.s:4180-4194)! */
                        int sp = (bblk - 32) >> 2;
                        if (sp >= 0 && sp < 4 && sp != p) {
                            hg_combat_damage_player(w, sp, 2500U, false, false, false, scrolly);
                        }
                    }
                    end_fall = true;
                }
            }
        }

        if (!end_fall) {
            /* 3. Fall 1 floor down and accumulate exponential fall_damage (Main.s:4075-4100) */
            hg_map_place_player_head_in_map(w, p, false);
            hg_map_check_floor_pad(w, cidx, false, scrolly);
            ps->floor--;
            uint32_t d0 = ps->fall_damage;
            if (d0 == 0) {
                uint16_t agi = ps->agility ? ps->agility : 100;
                uint32_t w_div_a = (ps->spell_wings == 24) ? 0U : (ps->weight / (uint32_t)agi);
                d0 = (w_div_a + (uint32_t)ps->physique) << 5;
            }
            d0 <<= 1;
            if (d0 > 0x01000000U) d0 = 0x01000000U;
            ps->fall_damage = d0;

            hg_map_place_player_head_in_map(w, p, true);
            hg_map_check_floor_pad(w, ps->cell_idx, true, scrolly);
            hg_combat_test_mine(w, p, scrolly);
        } else {
            /* 4. Landed! Apply accumulated fall_damage with water cushioning (Main.s:4102-4125) */
            if (ps->fall_damage > 0) {
                uint32_t d0 = ps->fall_damage;
                ps->fall_damage = 0;
                bool skip_dmg = false;
                if (c1 & KEEP_WATER_BIT) {
                    uint32_t wlvl = (c1 >> 17) & 3U;
                    if (wlvl >= 1U) {
                        skip_dmg = true; /* >= 0.50 water completely cushions fall! */
                    } else {
                        d0 >>= 2;        /* 0.25 puddle quarters fall damage! */
                    }
                }
                if (!skip_dmg && d0 > 0) {
                    hg_combat_damage_player(w, p, d0, false, false, false, scrolly);
                }
            }
            if ((c1 & KEEP_WATER_BIT) && (((c1 >> 17) & 3U) >= 2U)) {
                ps->fall_damage = 0;
            }
        }
    }
}

/* Exact move_water (Main.s:4506-4595): oscillate flowing water level between low_water_level and hi_water_level */
static void tick_move_water(HG_MapWorld *w) {
    if (!w || !w->map_base) return;
    uint16_t w_speed = hg_be16(w->map_base + 152);
    if (w_speed == 0 || w_speed == 99) return;
    w->water_timer++;
    if (w->water_timer < (int)w_speed) return;
    w->water_timer = 0;

    uint16_t w_lvl  = hg_be16(w->map_base + 144);
    uint16_t lo_lvl = hg_be16(w->map_base + 146);
    uint16_t hi_lvl = hg_be16(w->map_base + 148);
    if (w_lvl == lo_lvl) w->water_direction = 1;
    if (w_lvl == hi_lvl) w->water_direction = 0;
    if (w->water_direction != 0) w_lvl++;
    else if (w_lvl > 0)          w_lvl--;
    hg_wbe16(w->map_base + 144, w_lvl);

    uint32_t qtr = (w_lvl & 3U);
    uint32_t flr = (w_lvl >> 2);
    if (flr >= HG_MAP_HEIGHT) return;
    uint32_t w_bits = (qtr << 17) | KEEP_WATER_BIT;
    for (uint32_t i = 0; i < A_STRIDE; i++) {
        uint32_t idx = flr * A_STRIDE + i;
        uint32_t c2 = hg_map_get_cell2(w, idx);
        if (c2 & (1U << 11)) {
            if (w->water_direction == 0 && qtr == 3 && flr + 1 < HG_MAP_HEIGHT) {
                uint32_t ac1 = hg_map_get_cell1(w, idx + A_STRIDE);
                hg_map_set_cell1(w, idx + A_STRIDE, ac1 & ~KEEP_WATER);
            }
            uint32_t c1 = hg_map_get_cell1(w, idx);
            hg_map_set_cell1(w, idx, (c1 & ~KEEP_WATER) | w_bits);
        }
    }
}

/* Exact drowning (Main.s:623-690): runs every 50 PAL ticks (1.0s) */
static void tick_drowning(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    for (int p = 0; p < 4; p++) {
        HG_PlayerState *ps = &w->players[p];
        if (ps->dead || ps->window_type == 7) continue;
        uint32_t c1 = hg_map_get_cell1(w, ps->cell_idx);
        if (!(c1 & KEEP_WATER_BIT) || (((c1 >> 17) & 3U) < 2U)) {
            ps->underwater_count = 0;
            continue;
        }
        /* Exact Main.s:663: apply water damage to carried items BEFORE checking Mech / Gills! */
        hg_combat_water_damage_items(w, p);

        /* Mechs (race 1 or 4) and players with Gills (spell_water == 97) do not drown! */
        if (ps->race == 1 || ps->race == 4 || ps->spell_water == 97) {
            ps->underwater_count = 0;
            continue;
        }
        ps->underwater_count++;
        uint32_t cap = ((uint32_t)ps->physique * (uint32_t)(ps->fitness / 655U)) / 400U;
        if ((uint32_t)ps->underwater_count > cap) {
            ps->drowning_count = 150;
            hg_combat_damage_player(w, p, (uint32_t)ps->underwater_count * 200U, false, false, false, scrolly);
        }
    }
}

/* Exact follow_leader (Controls&Movement.s:4146-4445): runs every 10 PAL ticks (200ms) */
static void tick_follow_leader(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || w->leader1 == 0 || w->leader1 > 4) return;
    int l_idx = (int)w->leader1 - 1;
    const HG_PlayerState *leader = &w->players[l_idx];
    if (leader->dead || leader->window_type == 7) return;

    static const int8_t k_dx[4] = { 0, +1,  0, -1};
    static const int8_t k_dy[4] = {-1,  0, +1,  0};
    /* Exact neighbor scan order in Controls&Movement.s:4257-4294: North(0), South(2), West(3), East(1) */
    static const int k_scan_dirs[4] = {0, 2, 3, 1};

    for (int p = 0; p < 4; p++) {
        if (p == l_idx) continue;
        HG_PlayerState *f = &w->players[p];
        if (f->dead || f->window_type != 0 || !f->in_team) continue;
        if (f->cell_idx == leader->cell_idx) continue;

        /* If follower is already cardinally adjacent to the leader on the same floor
         * (or diagonally adjacent with both shared cardinal cells blocked), face toward the leader and wait. */
        if (f->floor == leader->floor) {
            int ldx = (int)leader->xpos - (int)f->xpos;
            int ldy = (int)leader->ypos - (int)f->ypos;
            int manhattan = abs(ldx) + abs(ldy);
            if (manhattan == 1) {
                uint8_t d_ldr = (ldy < 0) ? 0 : ((ldx > 0) ? 1 : ((ldy > 0) ? 2 : 3));
                uint8_t cur_d = f->direction & 3;
                if (cur_d != d_ldr) {
                    hg_map_place_player_head_in_map(w, p, false);
                    if (((cur_d + 1) & 3) == d_ldr) f->direction = (cur_d + 1) & 3;
                    else                            f->direction = (cur_d + 3) & 3;
                    hg_map_place_player_head_in_map(w, p, true);
                }
                continue;
            }
            if (abs(ldx) == 1 && abs(ldy) == 1) {
                uint32_t cx_idx = (uint32_t)f->floor * A_STRIDE + (uint32_t)f->ypos * W_STRIDE + (uint32_t)leader->xpos;
                uint32_t cy_idx = (uint32_t)f->floor * A_STRIDE + (uint32_t)leader->ypos * W_STRIDE + (uint32_t)f->xpos;
                uint32_t cx_c1  = hg_map_get_cell1(w, cx_idx);
                uint32_t cy_c1  = hg_map_get_cell1(w, cy_idx);
                bool cx_blocked = ((cx_c1 & (KEEP_OPAQUE_BIT | KEEP_BLOCK_BIT)) != 0);
                bool cy_blocked = ((cy_c1 & (KEEP_OPAQUE_BIT | KEEP_BLOCK_BIT)) != 0);
                if (cx_blocked && cy_blocked) {
                    uint8_t d_ldr = (ldy < 0) ? 0 : 2;
                    uint8_t cur_d = f->direction & 3;
                    if (cur_d != d_ldr) {
                        hg_map_place_player_head_in_map(w, p, false);
                        if (((cur_d + 1) & 3) == d_ldr) f->direction = (cur_d + 1) & 3;
                        else                            f->direction = (cur_d + 3) & 3;
                        hg_map_place_player_head_in_map(w, p, true);
                    }
                    continue;
                }
            }
        }

        /* Wait until the leader has stepped at least once */
        bool leader_moved = false;
        for (int k = 0; k < 20; k++) {
            if (leader->path[k] != leader->cell_idx) { leader_moved = true; break; }
        }
        if (!leader_moved) continue;

        /* Scan leader's 20-cell breadcrumb path (on_path in Controls&Movement.s:4253-4356) */
        int best_step = -1;
        int best_dir  = -1;
        for (int k = 19; k >= 0; k--) {
            if (leader->path[k] == f->cell_idx) {
                if (k >= best_step) { best_step = k; best_dir = -1; }
                break;
            }
        }
        for (int dz = 0; dz <= 2; dz++) {
            int tz = (int)f->floor + ((dz == 0) ? 0 : ((dz == 1) ? +1 : -1));
            if (tz < 0 || tz >= HG_MAP_HEIGHT) continue;
            for (int di = 0; di < 4; di++) {
                int d = k_scan_dirs[di];
                int tx = (int)f->xpos + k_dx[d];
                int ty = (int)f->ypos + k_dy[d];
                if (tx < 0 || tx >= HG_MAP_WIDTH || ty < 0 || ty >= HG_MAP_DEPTH) continue;
                uint32_t ncell = (uint32_t)tz * A_STRIDE + (uint32_t)ty * W_STRIDE + (uint32_t)tx;
                for (int k = 19; k >= 0; k--) {
                    if (leader->path[k] == ncell) {
                        if (k > best_step) {
                            best_step = k;
                            best_dir  = d;
                        }
                        break;
                    }
                }
            }
        }

        /* Fallback when follower is completely off the leader's path (best_step == -1, e.g. diagonal 2x2 or 1x4 spawn):
         * Check if any passable cardinal neighbor on the same floor is within 1 cardinal step of the leader's path
         * (or advances along another teamed follower's breadcrumb path) so all 3 followers funnel onto the leader's trail! */
        if (best_step < 0) {
            int tz = (int)f->floor;
            for (int di = 0; di < 4; di++) {
                int d = k_scan_dirs[di];
                int tx = (int)f->xpos + k_dx[d];
                int ty = (int)f->ypos + k_dy[d];
                if (tx < 0 || tx >= HG_MAP_WIDTH || ty < 0 || ty >= HG_MAP_DEPTH) continue;
                uint32_t ncell = (uint32_t)tz * A_STRIDE + (uint32_t)ty * W_STRIDE + (uint32_t)tx;
                uint32_t nc1 = hg_map_get_cell1(w, ncell);
                if (nc1 & KEEP_OPAQUE_BIT) continue;
                if (nc1 & KEEP_BLOCK_BIT) {
                    uint8_t nblk = (uint8_t)((nc1 >> 11) & 0x3F);
                    if (!(nblk == 20 || nblk == 21)) continue;
                }
                /* 1) Check if ncell is cardinally adjacent to leader->path[k] */
                for (int di2 = 0; di2 < 4; di2++) {
                    int d2 = k_scan_dirs[di2];
                    int tx2 = tx + k_dx[d2];
                    int ty2 = ty + k_dy[d2];
                    if (tx2 < 0 || tx2 >= HG_MAP_WIDTH || ty2 < 0 || ty2 >= HG_MAP_DEPTH) continue;
                    uint32_t ncell2 = (uint32_t)tz * A_STRIDE + (uint32_t)ty2 * W_STRIDE + (uint32_t)tx2;
                    for (int k = 19; k >= 0; k--) {
                        if (leader->path[k] == ncell2) {
                            if (k > best_step) {
                                best_step = k;
                                best_dir  = d;
                            }
                            break;
                        }
                    }
                }
            }
            /* 2) Or if still not found, follow another teamed player who has already moved */
            if (best_step < 0) {
                for (int tp = 0; tp < 4; tp++) {
                    if (tp == p || tp == l_idx || !w->players[tp].in_team || w->players[tp].dead) continue;
                    int tp_cur_step = -1;
                    for (int k = 19; k >= 0; k--) {
                        if (w->players[tp].path[k] == f->cell_idx) { tp_cur_step = k; break; }
                    }
                    for (int di = 0; di < 4; di++) {
                        int d = k_scan_dirs[di];
                        int tx = (int)f->xpos + k_dx[d];
                        int ty = (int)f->ypos + k_dy[d];
                        if (tx < 0 || tx >= HG_MAP_WIDTH || ty < 0 || ty >= HG_MAP_DEPTH) continue;
                        uint32_t ncell = (uint32_t)tz * A_STRIDE + (uint32_t)ty * W_STRIDE + (uint32_t)tx;
                        uint32_t nc1 = hg_map_get_cell1(w, ncell);
                        if (nc1 & (KEEP_OPAQUE_BIT | KEEP_BLOCK_BIT)) continue;
                        for (int k = 19; k >= 0; k--) {
                            if (w->players[tp].path[k] == ncell) {
                                if (k > tp_cur_step && k > best_step) {
                                    best_step = k;
                                    best_dir  = d;
                                }
                                break;
                            }
                        }
                    }
                }
            }
        }

        if (best_dir >= 0) {
            uint8_t cur_d = f->direction & 3;
            if (cur_d == (uint8_t)best_dir) {
                hg_map_execute_step_move(w, p, HG_ACT_FORWARD, true, scrolly);
            } else if (((cur_d + 1) & 3) == (uint8_t)best_dir) {
                /* Target is 90 degrees clockwise -> turn_right (Controls&Movement.s:4360-4444) */
                hg_map_place_player_head_in_map(w, p, false);
                f->direction = (cur_d + 1) & 3;
                hg_map_place_player_head_in_map(w, p, true);
            } else {
                /* Target is 90 degrees counter-clockwise or 180 degrees opposite -> turn_left (Controls&Movement.s:4360-4444) */
                hg_map_place_player_head_in_map(w, p, false);
                f->direction = (cur_d + 3) & 3;
                hg_map_place_player_head_in_map(w, p, true);
            }
        }
    }
}

void hg_map_tick_50hz(HG_MapWorld *w, int tick, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1) return;
    w->game_ticks++;

    /* 0. Decrement per-player notification & combat overlay timers */
    for (int p = 0; p < 4; p++) {
        HG_PlayerState *ps = &w->players[p];
        if (ps->lock_count > 0)        ps->lock_count--;
        if (ps->used_count > 0)        ps->used_count--;
        if (ps->noroom_count > 0)      ps->noroom_count--;
        if (ps->noammo_count > 0)      ps->noammo_count--;
        if (ps->heavy_count > 0)       ps->heavy_count--;
        if (ps->drowning_count > 0)    ps->drowning_count--;
        if (ps->blocked_count > 0)     ps->blocked_count--;
        if (ps->blocked2_count > 0)    ps->blocked2_count--;
        if (ps->invalid_count > 0)     ps->invalid_count--;
        if (ps->active_count > 0)      ps->active_count--;
        if (ps->claw_count > 0)        ps->claw_count--;
        if (ps->bigclaw_count > 0)     ps->bigclaw_count--;
        if (ps->monster_attacking > 0) ps->monster_attacking--;
        if (ps->fire_white > 0) {
            ps->fire_white--;
            hg_map_place_player_head_in_map(w, p, true);
        }

        /* Decrement Psi-Amp status effect timers & expire spells (ColdStartup.s:1008-1039, Main.s:1600-1637) */
        if (ps->icon_weights_dur > 0) {
            ps->icon_weights_dur--;
            if (ps->icon_weights_dur == 0 && ps->spell_weights > 0) {
                ps->physique = (ps->physique > ps->spell_weights) ? (uint16_t)(ps->physique - ps->spell_weights) : 10;
                ps->spell_weights = 0;
                hg_map_recalc_player_weight(w, ps);
            }
        }
        if (ps->icon_immu_dur > 0) {
            ps->icon_immu_dur--;
            if (ps->icon_immu_dur == 0) ps->spell_immu = 0;
        }
        if (ps->icon_shield_dur > 0) {
            ps->icon_shield_dur--;
            if (ps->icon_shield_dur == 0 && ps->spell_shield > 0) {
                ps->spell_shield = 0;
                hg_map_place_player_head_in_map(w, p, true);
            }
        }
        if (ps->icon_water_dur > 0) {
            ps->icon_water_dur--;
            if (ps->icon_water_dur == 0) ps->spell_water = 0;
        }
        if (ps->icon_wings_dur > 0) {
            ps->icon_wings_dur--;
            if (ps->icon_wings_dur == 0 && ps->spell_wings > 0) {
                ps->spell_wings = 0;
                hg_map_recalc_player_weight(w, ps);
            }
        }

        /* Poison damage tick & blinking poisoned_bob indicator (ColdStartup.s:827-854, Main.s:1593-1599, 1685-1700) */
        if (!ps->dead && ps->window_type != 7 && ps->poisoned_strength > 0) {
            ps->poisoned_count--;
            if (ps->poisoned_count < 0) {
                ps->poisoned_count = (int16_t)(ps->poisoned_count_store ? ps->poisoned_count_store : 100);
                ps->poisoned_total = (uint16_t)(ps->poisoned_total + ps->poisoned_strength);
            }
            if (ps->poisoned_total > 0) {
                uint32_t pdmg = ps->poisoned_total;
                ps->poisoned_total = 0;
                hg_combat_damage_player(w, p, pdmg, false, false, true, scrolly);
            }
            ps->poisoned = ((tick & 0x3F) >= 32) ? 1 : 0;
        } else {
            ps->poisoned = 0;
        }
        /* Decrement fire_flash_dur every 50Hz PAL tick so weapon muzzle flash is a crisp 1-2 frame flash
         * that immediately reveals the white-highlighted enemy in the firing player's viewport! */
        if (ps->fire_flash_dur > 0) ps->fire_flash_dur--;
        if (ps->inven_swap_ticks > 0) ps->inven_swap_ticks--;
        if (ps->inven_scroll_px > 0) {
            ps->inven_scroll_px = (ps->inven_scroll_px > 4) ? (int8_t)(ps->inven_scroll_px - 4) : 0;
        } else if (ps->inven_scroll_px < 0) {
            ps->inven_scroll_px = (ps->inven_scroll_px < -4) ? (int8_t)(ps->inven_scroll_px + 4) : 0;
        }

        /* Exact Main.s:1650-1665: trigger under-attack / hurt / dying party messages (Banks 5..20) when fitness/6000 drops into 0..3! */
        if (!ps->dead && ps->window_type != 7) {
            uint16_t band = ps->fitness / 6000U;
            if (band != ps->old_fitness_band) {
                ps->old_fitness_band = band;
                if (band <= 3 && !(hg_map_get_cell1(w, ps->cell_idx) & KEEP_WATER_BIT)) {
                    hg_combat_push_party_mesg(w, 5 + p * 4 + (int)band, scrolly);
                }
            }
        }

        /* 12.5Hz VBlank sprite multiplexer (ColdStartup.s:1436-1588, 1715-1791) */
        if (!ps->dead && ((tick & 3) == p)) {
            if (ps->fitness_flash_dur > 0) {
                ps->fitness_flash_dur--;
                ps->fitness_flash_vis = true;
            }
            if (ps->fire_anim > 0 && ps->fire_duration > 0) {
                ps->fire_duration--;
                ps->fire_visible = true;
                ps->fire_frame = (uint8_t)((ps->fire_frame + 1) % 5);
                if (ps->fire_accuracy > 0) {
                    w->rng_state = w->rng_state * 1664525U + 1013904223U;
                    int mask = ((int)ps->fire_accuracy << 1) - 1;
                    ps->fire_x = (int16_t)((int)ps->fire_accuracy - (int)((w->rng_state >> 16) & (uint32_t)mask));
                    w->rng_state = w->rng_state * 1664525U + 1013904223U;
                    ps->fire_y = (int16_t)((int)ps->fire_accuracy - (int)((w->rng_state >> 16) & (uint32_t)mask));
                } else {
                    ps->fire_x = 0;
                    ps->fire_y = 0;
                }
                /* Exact ColdStartup.s:1715-1744 muzzle_hit: repeat door metallic clash / wall ricochet / thud on each 12.5Hz splat! */
                if (ps->fire_splat && ps->fire_dist < 4 && !ps->fire_ricochet) {
                    w->rng_state = w->rng_state * 1664525U + 1013904223U;
                    uint16_t r16 = (uint16_t)(w->rng_state >> 16);
                    if (ps->fire_against_door && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 11)) {
                        hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 11, 2, ps->fire_dist_vol, 150, 1);
                    } else if (!ps->fire_against_door && r16 <= 20000U && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 29)) {
                        hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 29, 2, ps->fire_dist_vol, 128, 1);
                    } else {
                        hg_audio_play_sfx(HG_SFX_BANK_CHIP,   9, 2, ps->fire_dist_vol, 428, 0);
                    }
                }
            } else {
                ps->fire_anim     = 0;
                ps->fire_duration = 0;
                ps->fire_visible  = false;
            }
        }
    }

    /* 0b. Decrement monster & sentry 50Hz white hit-flash timers */
    hg_combat_tick_white_flash(w);

    /* 1. Proximity mission radio triggers */
    tick_text_triggers(w, scrolly);

    /* 2. Animated sliding doors (every 6 PAL ticks, Main.s:2230) */
    w->door_timer++;
    if (w->door_timer >= 6) {
        w->door_timer -= 6;
        tick_doors(w);
    }

    /* 3. Elevators / lifts (every 50 PAL ticks = 1.0s, Main.s:1809) */
    w->lift_timer++;
    if (w->lift_timer >= 50) {
        w->lift_timer -= 50;
        tick_lifts(w);
        if (w->on_a_lift && !w->was_on_lift) {
            hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 9, 2, 40, 412, 0);
        } else if (!w->on_a_lift && w->was_on_lift) {
            hg_audio_stop_sfx_channel(2);
        }
        w->was_on_lift = w->on_a_lift;
    }

    /* 3b. Egg hatching (every 5 PAL ticks), Fireballs/Explosions & Monster/Sentry AI (every 10 PAL ticks)
     * Exact Main.s:311-312 order: move_fireballs (explosions + grenades) MUST run BEFORE move_monsters (monsters + sentries)
     * so fireballs spawned by sentries/monsters remain visible on their initial launch cell for a full 10 ticks! */
    w->hatch_timer++;
    if (w->hatch_timer >= 5) {
        w->hatch_timer -= 5;
        hg_combat_tick_eggs(w);
    }
    w->expl_timer++;
    if (w->expl_timer >= 10) {
        w->expl_timer -= 10;
        hg_combat_tick_grenades(w, scrolly);
        hg_combat_tick_explosions(w, scrolly);
    }
    w->mons_timer++;
    if (w->mons_timer >= 10) {
        w->mons_timer -= 10;
        hg_combat_tick_monsters(w, scrolly);
        hg_combat_tick_sentries(w, scrolly);
        hg_combat_update_ambient(w);
    }

    /* 4. Gravity / falling check every 6 PAL ticks (stuff_falls: blocks_fall + players_fall + monsters_fall + sentries_fall in Main.s:366-376, 4014) */
    w->fall_timer++;
    if (w->fall_timer >= 6) {
        w->fall_timer -= 6;
        tick_blocks_fall(w, scrolly);
        tick_players_fall(w, scrolly);
        hg_combat_tick_monsters_fall(w, scrolly);
        hg_combat_tick_sentries_fall(w, scrolly);
    }

    /* 5. Wave oscillation (move_water in Main.s:4506), Drowning (every 50 ticks, Main.s:623), Follow-Leader AI (every 10 ticks) */
    tick_move_water(w);
    w->drown_timer++;
    if (w->drown_timer >= 50) {
        w->drown_timer -= 50;
        tick_drowning(w, scrolly);
    }
    w->auto_timer++;
    if (w->auto_timer >= 10) {
        w->auto_timer -= 10;
        tick_follow_leader(w, scrolly);
    }

    /* 6. Short Action / Training Game Odometer Countdown Timer (ColdStartup.s:1316-1429, Main.s:463-509)
     *    & Periodic Party Conversation Banter (Messages.s) */
    if ((w->is_action_game || w->is_training_game) && w->map_base[143] > 0 && !w->action_time_up) {
        int16_t rot_init = w->is_ocs ? -56 : -224;
        int16_t rot_step = w->is_ocs ? 4 : 8;
        if (w->at_trip1_rot < 0) {
            w->at_trip1_rot = (int16_t)(w->at_trip1_rot + rot_step);
            if (w->at_trip1_rot > 0) w->at_trip1_rot = 0;
        }
        if (w->at_trip2_rot < 0) {
            w->at_trip2_rot = (int16_t)(w->at_trip2_rot + rot_step);
            if (w->at_trip2_rot > 0) w->at_trip2_rot = 0;
        }
        w->at_trip3--;
        if (w->at_trip3 < 0) {
            w->at_trip3     = 600;
            w->at_trip2_rot = rot_init; /* -14*4 (OCS) or -28*8 (CD32) bytes rolling animation */
            w->at_trip2--;
            if (w->at_trip2 < 0) {
                w->at_trip2     = 9;
                w->at_trip1_rot = rot_init;
                if (w->at_trip1 > 0) w->at_trip1--;
            }
        }
        if (w->action_time_ticks > 0) w->action_time_ticks--;
        if (w->at_trip1 == 0 && w->at_trip2 == 0 && w->at_trip1_rot == 0 && w->at_trip2_rot == 0) {
            w->action_time_up = true;
        }
    }
    if (scrolly) {
        /* Exact .reorganise_players (ColdStartup.s:3497-3555): sync talk-capable players every tick */
        int max_sp = (w->num_players == 3) ? 3 : 4;
        const char *active_ptrs[4] = {NULL, NULL, NULL, NULL};
        int active_cnt = 0;
        for (int p = 0; p < max_sp; p++) {
            const HG_PlayerState *ps = &w->players[p];
            if (!ps->dead && ps->window_type != 7 && ps->window_type != 4 &&
                !(ps->cell_idx < HG_MAP_TOTAL_CELLS && (hg_map_get_cell1(w, ps->cell_idx) & KEEP_WATER_BIT))) {
                active_ptrs[active_cnt++] = ps->name;
            }
        }
        hg_scrolly_sync_active_players(scrolly, active_ptrs, active_cnt);

        if (w->party_chat_timer > 0) {
            w->party_chat_timer--;
        } else {
            w->party_chat_timer = 2500; /* Every 50 seconds */
            if (!scrolly->curr_ptr && active_cnt > 1) {
                hg_combat_push_party_mesg(w, 4, scrolly);
            }
        }
    }

    /* 7. Check Mission Exit / All Dead state (check_exit in Main.s:427-545) */
    int max_p = (w->num_players == 3) ? 3 : 4;
    int dead_cnt = 0, done_cnt = 0, exit_cnt = 0;
    for (int p = 0; p < max_p; p++) {
        if (w->players[p].dead) {
            dead_cnt++;
            done_cnt++;
        } else if (w->players[p].window_type == 7) {
            done_cnt++;
            exit_cnt++;
        }
    }
    w->all_dead = (dead_cnt == max_p);
    if (w->is_action_game && !w->is_training_game && w->locn_base && w->locn_base[8] == 1) {
        /* 1-Mercenary Action race ("First participant to reach exit point will win", Main.s:481-484) */
        w->mission_complete = (!w->all_dead && exit_cnt >= 1);
    } else {
        w->mission_complete = (!w->all_dead && done_cnt == max_p);
    }

    /* 8. Exact shake_screen (Main.s:4604-4657, ColdStartup.s:540):
     *    Step shake_power (1..39) through the authentic 40-step vertical screen shake oscillation table!
     *    - Falling pushable block starts at shake_power = 1 (full 39-tick heavy rumble: +12,+16,+12,0,-10,-14...)
     *    - Explosive grenade & landmine start at shake_power = 17 (23-tick explosion shake: +6,+8,+6,0,-6,0,+5...)
     *    - Stun grenade starts at shake_power = 20 (20-tick stun blast shake: 0,-6,0,+5,0,-4...)
     */
    if (w->shake_power > 0) {
        static const int8_t k_shake_table[41] = {
            0,
             12,  16,  12,   0,
            -10, -14, -10,   0,
              8,  12,   8,   0,
             -7, -11,  -7,   0,
              6,   8,   6,   0,
             -6,   0,
              5,   0,
             -4,   0,
              3,   0,
             -2,   0,
              1,   0,
             -1,   0,
              1,   0,
             -1,   0,
            -127
        };
        if (w->shake_power >= 40 || k_shake_table[w->shake_power] == -127) {
            w->shake_y     = 0;
            w->shake_power = 0;
        } else {
            w->shake_y = (int16_t)k_shake_table[w->shake_power];
            w->shake_power++;
        }
    } else {
        w->shake_y = 0;
    }
}

static bool player_using_hand_grenade(const HG_MapWorld *w, int p_idx) {
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return false;
    uint8_t id = w->players[p_idx].using_item;
    if (id == 0 || (size_t)id * 286 > w->items_table_sz) return false;
    return w->items_table[(size_t)(id - 1) * 286 + 254] == 21; /* CAT_GRENADE == 21 */
}

int hg_map_handle_click_ex(HG_MapWorld *w, int screen_x_320, int screen_y_256, bool right_button,
                           HG_ScrollyState *scrolly, int *out_action) {
    if (out_action) *out_action = HG_ACT_NONE;
    if (!w) return -1;
    int p_idx = -1;
    int lx = 0, ly = 0;

    if (screen_y_256 >= 0 && screen_y_256 < 103) {
        p_idx = (screen_x_320 < 160) ? 0 : 1;
        lx = screen_x_320 - ((p_idx == 1) ? 160 : 0);
        ly = screen_y_256;
    } else if (screen_y_256 >= 113 && screen_y_256 < 216) {
        if (w->num_players == 3) {
            if (screen_x_320 < 80 || screen_x_320 >= 240) return -1;
            p_idx = 2;
            lx = screen_x_320 - 80;
            ly = screen_y_256 - 113;
        } else {
            p_idx = (screen_x_320 < 160) ? 2 : 3;
            lx = screen_x_320 - ((p_idx == 3) ? 160 : 0);
            ly = screen_y_256 - 113;
        }
    } else {
        return -1;
    }

    /* Enforce mouse player ownership: mouse can ONLY control characters belonging to the human player using Mouse / Mouse+Keys! */
    if (((w->mouse_char_mask >> p_idx) & 1U) == 0) {
        return -1;
    }

    if (w->num_players <= 1) {
        w->active_player = p_idx;
    } else if (w->num_players == 2) {
        if (p_idx < 2) w->active_player  = p_idx;
        else           w->active_player2 = p_idx;
    }
    HG_PlayerState *p = &w->players[p_idx];
    int act = HG_ACT_NONE;

    /* Clicking anywhere in an exited viewport returns the mercenary to the map */
    if (p->window_type == 7) {
        act = HG_ACT_ACTIVATE;
    } else if (ly >= 0 && ly <= 13 && lx < 108) {
        /* Top HUD Tabs (ColdStartup.s:2590-2750, expanded by 1px vertically for clean touch hits) */
        if (lx < 38)       act = HG_ACT_VIEW_WIN;
        else if (lx < 60)  act = HG_ACT_STORE_WIN;
        else if (lx < 80)  act = HG_ACT_VDU_WIN;
        else               act = HG_ACT_STATS_WIN;
    } else if (lx >= 138 && lx <= 159 && ly >= 8 && ly <= 25) {
        /* Leader / Follow badge (142..156, 10..22, with comfortable touch margin 138..159, 8..25) */
        act = HG_ACT_SET_TEAM;
    } else if (p->window_type == 0) {
        /* 3D View movement & action zones (win0_gadgets / win0_gadgets_no_aux_grenade in ColdStartup.s:2591, 2790-2828) */
        if (lx >= 38 && lx <= 107 && ly >= 14 && ly <= 41) {
            act = HG_ACT_FORWARD;
        } else if (lx >= 38 && lx <= 107 && ly >= 77 && ly <= 102) {
            uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
            uint8_t aux = (c1 & KEEP_AUX_BIT) ? (uint8_t)((c1 >> 28) & 0xFU) : 0;
            act = (right_button && aux >= 2 && aux <= 7) ? HG_ACT_PICKUP_INVEN : HG_ACT_BACKWARD;
        } else if (lx >= 0 && lx <= 37 && ly >= 14 && ly <= 75) {
            act = HG_ACT_TURN_LEFT;
        } else if (lx >= 108 && lx <= 159 && ly >= 14 && ly <= 75) {
            act = HG_ACT_TURN_RIGHT;
        } else if (lx >= 0 && lx <= 37 && ly >= 76 && ly <= 102) {
            act = right_button ? HG_ACT_PICKUP_INVEN : HG_ACT_STEP_LEFT;
        } else if (lx >= 108 && lx <= 159 && ly >= 76 && ly <= 102) {
            act = HG_ACT_STEP_RIGHT;
        } else if (lx >= 38 && lx <= 107 && ly >= 41 && ly <= 76) {
            bool facing_button = false, facing_pushable = false;
            hg_map_player_facing_button_or_block(w, p_idx, &facing_button, &facing_pushable);
            if (facing_pushable) {
                act = right_button ? HG_ACT_PULL_BLOCK : HG_ACT_PUSH_BLOCK;
            } else if (facing_button) {
                act = right_button ? HG_ACT_RELOAD : HG_ACT_ACTIVATE;
            } else if (!right_button && player_using_hand_grenade(w, p_idx)) {
                act = (ly <= 50) ? HG_ACT_THROW_G4 :
                      ((ly <= 59) ? HG_ACT_THROW_G3 :
                      ((ly <= 68) ? HG_ACT_THROW_G2 : HG_ACT_THROW_G1));
            } else {
                act = right_button ? HG_ACT_RELOAD : HG_ACT_ACTIVATE;
            }
        }
    } else if (p->window_type == 1) {
        /* Store / Inventory click boxes (exact win1_gadgets in ColdStartup.s:2831-2841) */
        if (lx >= 0 && lx <= 65 && ly >= 17 && ly <= 43) {
            act = HG_ACT_FORWARD;
        } else if (lx >= 0 && lx <= 65 && ly >= 44 && ly <= 66) {
            act = HG_ACT_TURN_RIGHT;
        } else if (lx >= 0 && lx <= 65 && ly >= 67 && ly <= 93) {
            act = HG_ACT_BACKWARD;
        } else if (lx >= 84 && lx <= 149 && ly >= 36 && ly <= 74) {
            /* Exact win1_gadgets unuse (ColdStartup.s:2836): LMB unequips to backpack, RMB uses held item! */
            act = right_button ? HG_ACT_ACTIVATE : HG_ACT_TURN_LEFT;
        } else if (lx >= 66 && lx <= 83 && ly >= 33 && ly <= 58) {
            act = HG_ACT_PICKUP_INVEN;
        } else if (lx >= 66 && lx <= 83 && ly >= 59 && ly <= 84) {
            act = HG_ACT_DROP_INVEN;
        } else if (lx >= 66 && lx <= 83 && ly >= 10 && ly <= 32) {
            act = HG_ACT_SUMMON_INFO;
        }
    } else if (p->window_type == 6) {
        act = HG_ACT_LEAVE_INFO;
    } else if (p->window_type == 2) {
        /* DTS Map Pan boxes (win2_gadgets in ColdStartup.s:2715) */
        p->tab_interacted = true;
        if (right_button) {
            act = HG_ACT_LOCK_VDU;
        } else if (lx >= 55 && lx <= 98 && ly >= 15 && ly <= 55) {
            act = HG_ACT_FORWARD;
        } else if (lx >= 55 && lx <= 98 && ly >= 56 && ly <= 96) {
            act = HG_ACT_BACKWARD;
        } else if (lx >= 12 && lx <= 54 && ly >= 15 && ly <= 96) {
            act = HG_ACT_TURN_LEFT;
        } else if (lx >= 99 && lx <= 141 && ly >= 15 && ly <= 96) {
            act = HG_ACT_TURN_RIGHT;
        }
    } else if (p->window_type != 0) {
        p->tab_interacted = true;
    }

    if (act != HG_ACT_NONE) {
        hg_map_player_action(w, p_idx, act, scrolly);
        if (out_action) *out_action = act;
    }
    return p_idx;
}

int hg_map_handle_click(HG_MapWorld *w, int screen_x_320, int screen_y_256, bool right_button,
                        HG_ScrollyState *scrolly) {
    return hg_map_handle_click_ex(w, screen_x_320, screen_y_256, right_button, scrolly, NULL);
}

int hg_map_classify_touch_zone(const HG_MapWorld *w, uint8_t touch_char_mask,
                               int screen_x_320, int screen_y_256, int *out_p_idx) {
    if (out_p_idx) *out_p_idx = -1;
    if (!w || screen_x_320 < 0 || screen_y_256 < 0) return HG_TOUCH_ZONE_NONE;

    int p_idx = -1, lx = 0, ly = 0;
    if (screen_y_256 >= 0 && screen_y_256 < 103) {
        p_idx = (screen_x_320 < 160) ? 0 : 1;
        lx = screen_x_320 - ((p_idx == 1) ? 160 : 0);
        ly = screen_y_256;
    } else if (screen_y_256 >= 113 && screen_y_256 < 216) {
        if (w->num_players == 3) {
            if (screen_x_320 < 80 || screen_x_320 >= 240) return HG_TOUCH_ZONE_NONE;
            p_idx = 2;
            lx = screen_x_320 - 80;
            ly = screen_y_256 - 113;
        } else {
            p_idx = (screen_x_320 < 160) ? 2 : 3;
            lx = screen_x_320 - ((p_idx == 3) ? 160 : 0);
            ly = screen_y_256 - 113;
        }
    } else {
        return HG_TOUCH_ZONE_NONE;
    }

    if (((touch_char_mask >> p_idx) & 1U) == 0 || ((w->mouse_char_mask >> p_idx) & 1U) == 0) {
        return HG_TOUCH_ZONE_NONE;
    }
    if (out_p_idx) *out_p_idx = p_idx;

    const HG_PlayerState *p = &w->players[p_idx];
    if (p->window_type == 7) return HG_TOUCH_ZONE_INSTANT;
    if (ly >= 0 && ly <= 13 && lx < 108) return HG_TOUCH_ZONE_INSTANT;
    if (lx >= 138 && lx <= 159 && ly >= 8 && ly <= 25) return HG_TOUCH_ZONE_INSTANT;

    if (p->window_type == 0) {
        if (lx >= 38 && lx <= 107 && ly >= 41 && ly <= 76) return HG_TOUCH_ZONE_CENTER;
        if (lx >= 0  && lx <= 37  && ly >= 76 && ly <= 102) return HG_TOUCH_ZONE_LOOT;
        return HG_TOUCH_ZONE_INSTANT;
    }
    if (p->window_type == 1) {
        if (lx >= 84 && lx <= 149 && ly >= 36 && ly <= 74) return HG_TOUCH_ZONE_ALT_RMB;
        return HG_TOUCH_ZONE_INVEN;
    }
    if (p->window_type == 2 && lx >= 12 && lx <= 141 && ly >= 15 && ly <= 96) {
        return HG_TOUCH_ZONE_ALT_RMB;
    }
    return HG_TOUCH_ZONE_INSTANT;
}

typedef struct {
    int16_t x0, y0, x1, y1;
    uint8_t spr;
} HG_GadgetZone;

static int match_gadget_zones(const HG_GadgetZone *zones, int lx, int ly) {
    for (int i = 0; zones[i].x0 >= 0; i++) {
        if (lx >= zones[i].x0 && lx <= zones[i].x1 && ly >= zones[i].y0 && ly <= zones[i].y1) {
            return (int)zones[i].spr;
        }
    }
    return 0;
}

/* Exact ColdStartup.s:2761-2877 gadget zone -> Amiga hardware mouse sprite index (0..18) */
int hg_map_get_cursor_sprite(const HG_MapWorld *w, int screen_x_320, int screen_y_256) {
    if (!w) return 0;
    int p_idx = -1, lx = 0, ly = 0;
    if (screen_y_256 >= 0 && screen_y_256 < 103) {
        p_idx = (screen_x_320 < 160) ? 0 : 1;
        lx = screen_x_320 - ((p_idx == 1) ? 160 : 0);
        ly = screen_y_256;
    } else if (screen_y_256 >= 113 && screen_y_256 < 216) {
        if (w->num_players == 3) {
            if (screen_x_320 < 80 || screen_x_320 >= 240) return 0;
            p_idx = 2;
            lx = screen_x_320 - 80;
            ly = screen_y_256 - 113;
        } else {
            p_idx = (screen_x_320 < 160) ? 2 : 3;
            lx = screen_x_320 - ((p_idx == 3) ? 160 : 0);
            ly = screen_y_256 - 113;
        }
    } else {
        return 0;
    }

    if (((w->mouse_char_mask >> p_idx) & 1U) == 0) {
        return 0;
    }

    static const HG_GadgetZone k_win0[] = {
        { 38, 14, 107, 41,  1}, /* forward */
        {108, 14, 143, 75,  4}, /* turn right */
        {  2, 14,  37, 75,  3}, /* turn left */
        {108, 76, 143, 97, 13}, /* sidestep right */
        {  2, 76,  37, 97, 14}, /* sidestep left */
        { 38, 42, 107, 76,  5}, /* fire / activate crosshair */
        { 38, 77, 107, 97,  2}, /* backwards */
        { 38,  0,  59,  9, 10}, /* select store */
        { 60,  0,  79,  9, 10}, /* select dts */
        { 80,  0,  99,  9, 10}, /* select stats */
        {144, 10, 151, 19, 10}, /* select leader */
        { -1, -1,  -1, -1,  0}
    };
    static const HG_GadgetZone k_win1[] = {
        {  0, 17,  65, 43,  1}, /* scroll up */
        {  0, 67,  65, 93,  2}, /* scroll down */
        { 66, 33,  83, 58,  6}, /* pick up */
        { 66, 59,  83, 84,  7}, /* drop */
        {  0, 44,  65, 66, 13}, /* use / equip */
        { 84, 36, 149, 74, 14}, /* unuse */
        { 66, 10,  83, 32,  9}, /* info */
        {  0,  0,  31,  9, 10}, /* select view */
        { 58,  0,  79,  9, 10}, /* select dts */
        { 80,  0,  99,  9, 10}, /* select stats */
        {146, 10, 153, 19, 10}, /* select leader */
        { -1, -1,  -1, -1,  0}
    };
    static const HG_GadgetZone k_win2[] = {
        {  0,  0,  39,  9, 10}, /* select view */
        { 40,  0,  51,  9, 10}, /* select store */
        { 78,  0,  99,  9, 10}, /* select stats */
        { 55, 15,  98, 55, 11}, /* pan north */
        { 99, 15, 141, 96, 13}, /* pan east */
        { 12, 15,  54, 96, 14}, /* pan west */
        { 55, 56,  98, 96, 12}, /* pan south */
        {142, 10, 149, 19, 10}, /* select leader */
        { -1, -1,  -1, -1,  0}
    };
    static const HG_GadgetZone k_win3[] = {
        {  0,  0,  39, 11, 10}, /* select view */
        { 40,  0,  59, 11, 10}, /* select store */
        { 60,  0,  71, 11, 10}, /* select dts */
        {146, 10, 153, 19, 10}, /* select leader */
        { -1, -1,  -1, -1,  0}
    };
    static const HG_GadgetZone k_win6[] = {
        {  0,  0, 153, 99,  8}, /* exit info */
        { -1, -1,  -1, -1,  0}
    };

    int wt = w->players[p_idx].window_type;
    if (wt == 0) {
        /* Exact win0_gadgets_no_aux_grenade (ColdStartup.s:2790-2828): 4-band throw distance cursors (15..18),
         * except when directly facing a wall button or pushable block! */
        bool facing_btn = false, facing_push = false;
        hg_map_player_facing_button_or_block(w, p_idx, &facing_btn, &facing_push);
        if (!facing_btn && !facing_push && player_using_hand_grenade(w, p_idx) && lx >= 38 && lx <= 107 && ly >= 41 && ly <= 77) {
            if (ly <= 50) return 18;
            if (ly <= 59) return 17;
            if (ly <= 68) return 16;
            return 15;
        }
        return match_gadget_zones(k_win0, lx, ly);
    }
    if (wt == 1) return match_gadget_zones(k_win1, lx, ly);
    if (wt == 2) return match_gadget_zones(k_win2, lx, ly);
    if (wt == 3) return match_gadget_zones(k_win3, lx, ly);
    if (wt == 6) return match_gadget_zones(k_win6, lx, ly);
    return 0;
}

