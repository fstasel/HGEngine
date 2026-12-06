#include "hg_combat_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void recalc_weight_after_item_dmg(const HG_MapWorld *w, HG_PlayerState *p) {
    if (!w || !p || !w->items_table) return;
    if (p->spell_wings == 24) {
        p->weight   = 0;
        p->tooheavy = false;
        return;
    }
    uint32_t total = 0;
    for (int slot = -1; slot < 30; slot++) {
        uint8_t id   = (slot < 0) ? p->using_item : p->store_items[slot];
        uint8_t ammo = (slot < 0) ? p->using_ammo : p->store_ammo[slot];
        if (id == 0 || (size_t)id * 286 > w->items_table_sz) continue;
        const uint8_t *it = w->items_table + (size_t)(id - 1) * 286;
        uint16_t wgt = hg_be16(it + 260);
        uint8_t  cat = it[254];
        if (cat == 21) total += (uint32_t)wgt * (uint32_t)(ammo ? ammo : 1);
        else           total += (uint32_t)wgt;
    }
    p->weight = total;
    if ((total / 140U) > (uint32_t)p->physique) {
        p->heavy_count = 50;
        p->tooheavy    = true;
    } else {
        p->tooheavy = false;
    }
}

/* Helper: apply damage_add16 (already shifted into 16-bit item_maxdamage scale) to a single item slot;
 * if destroyed, converts item in-place to Unidentifiable Remains (52=BIGCRATE, 111=SMALLCRATE, 22=other)
 * matching .damage_item in Main.s:1758-1797 and .water_damage in Controls&Movement.s:5874-5918! */
static void apply_single_item_damage(const HG_MapWorld *w, uint8_t *io_item_num, uint8_t *io_item_dmg,
                                     uint16_t damage_add16, bool is_water) {
    uint8_t id = *io_item_num;
    if (id == 0 || !w->items_table || (size_t)id * 286 > w->items_table_sz) return;
    const uint8_t *it = w->items_table + (size_t)(id - 1) * 286;
    if (is_water) {
        uint8_t wdmg = it[257]; /* item_waterdamage */
        if (wdmg == 0) return;
        damage_add16 = (uint16_t)wdmg << 8;
    }
    uint16_t max_dmg = hg_be16(it + 258); /* item_maxdamage */
    if (max_dmg == 0) return; /* .indestructable */

    uint32_t d2 = ((uint32_t)(*io_item_dmg) << 8) + (uint32_t)damage_add16;
    if (d2 >= (uint32_t)max_dmg) {
        /* .destroyed: convert to Unidentifiable Remains based on item_container_type (it[256]) */
        uint8_t cont = it[256];
        if (cont == 6)      *io_item_num = 52;  /* CONT_BIGCRATE -> Item 52 (0-based 51) */
        else if (cont == 5) *io_item_num = 111; /* CONT_SMALLCRATE -> Item 111 (0-based 110) */
        else                *io_item_num = 22;  /* Other -> Item 22 (0-based 21) */
        *io_item_dmg = 0;
    } else {
        *io_item_dmg = (uint8_t)(d2 >> 8);
    }
}

/* Exact damage_inventory (Main.s:1727-1798): called when fireballs/explosions hit a player */
void hg_combat_damage_inventory(HG_MapWorld *w, int p_idx, uint32_t raw_dmg) {
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead) return;

    uint32_t d0 = raw_dmg >> 1;
    int num_items = (p->using_item != 0) ? 1 : 0;
    for (int s = 0; s < 30; s++) {
        if (p->store_items[s] != 0) num_items++;
    }
    if (num_items <= 0) return;
    uint16_t per_item = (uint16_t)(d0 / (uint32_t)num_items);

    apply_single_item_damage(w, &p->using_item, &p->using_damage, per_item, false);
    for (int s = 0; s < 30; s++) {
        apply_single_item_damage(w, &p->store_items[s], &p->store_damage[s], per_item, false);
    }
    recalc_weight_after_item_dmg(w, p);
}

/* Exact water_damage_items (Controls&Movement.s:5853-5919): called every 50 ticks when player is in water depth >= 2 */
void hg_combat_water_damage_items(HG_MapWorld *w, int p_idx) {
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead || p->spell_water == 100) return; /* spell_water == 100 (Watertight) is .water_proof */

    apply_single_item_damage(w, &p->using_item, &p->using_damage, 0, true);
    for (int s = 0; s < 30; s++) {
        apply_single_item_damage(w, &p->store_items[s], &p->store_damage[s], 0, true);
    }
    recalc_weight_after_item_dmg(w, p);
}

bool hg_combat_fire_weapon(HG_MapWorld *w, int p_idx, HG_ScrollyState *scrolly) {
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return false;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead || p->using_item == 0) return false;
    if ((size_t)p->using_item * 286 > w->items_table_sz) return false;

    const uint8_t *item = w->items_table + (size_t)(p->using_item - 1) * 286;
    uint8_t cat = item[254];

    /* 1. Medkit / Food / Repair healing (ItemUsage.s:210-277) */
    if (cat == 5 || cat == 19) {
        bool is_mech = (p->race == 1 || p->race == 4);
        if ((cat == 5 && is_mech) || (cat == 19 && !is_mech)) return false;
        if (p->using_item == 64) {
            /* Exact ItemUsage.s:221-226: Medical Pack (Item 64) also cures poison! */
            p->poisoned_strength = 0;
            p->poisoned          = 0;
            p->poisoned_total    = 0;
        }
        uint16_t boost = hg_be16(item + 274);
        uint32_t nf = (uint32_t)p->fitness + (uint32_t)boost;
        p->fitness = (nf > 65535) ? 65535 : (uint16_t)nf;
        p->fitness_flash_dur = 0;
        p->fitness_flash_vis = false;
        p->using_item = 0; p->using_damage = 0; p->using_ammo = 0; p->using_outlined = 0;
        /* Exact ItemUsage.s:241, 275 -> do_fx (667-668): trigger green screen flash (item_flashcolour == 8, dur = 5)! */
        p->fire_flash_col = item[266];
        p->fire_flash_dur = (item[266] != 0) ? 5 : 0;
        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p_idx & 1, 63, 200, 0);
        if (scrolly) {
            static uint8_t hmsg[96];
            snprintf((char *)hmsg, sizeof(hmsg), "\x01%s RESTORED FITNESS.   ", p->name);
            hg_scrolly_push_msg(scrolly, hmsg);
        }
        return true;
    }

    /* 1b. CAT_MINE (2): Arm mine in hand (ItemUsage.s:190-194) */
    if (cat == 2) {
        uint8_t armed_id = item[282];
        if (armed_id != 0) {
            p->using_item = armed_id;
            p->fire_flash_col = item[266];
            p->fire_flash_dur = (item[266] != 0) ? 5 : 0;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, p_idx & 1, 63, 182, 0);
            return true;
        }
        return false;
    }

    /* 1c. CAT_IMMU (18): Anti-Venom / Immunity Syringe (ItemUsage.s:285-310) */
    if (cat == 18) {
        if (p->race == 1 || p->race == 4) return false;
        p->poisoned_strength = 0;
        p->poisoned          = 0;
        p->poisoned_total    = 0;
        p->spell_immu        = 0xFFFFU;
        p->icon_immu_dur     = hg_be16(item + 274) ? hg_be16(item + 274) : 3000;
        p->using_item = 0; p->using_damage = 0; p->using_ammo = 0; p->using_outlined = 0;
        p->fire_flash_col = item[266];
        p->fire_flash_dur = (item[266] != 0) ? 5 : 0;
        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p_idx & 1, 63, 220, 0);
        return true;
    }

    /* 1d. CAT_GRENADE (21): Thrown Explosive / Stun Grenade (uses selected throw_grenade 0..3, default 3 = G4) */
    if (cat == 21) {
        int dist = (p->throw_grenade >= 0 && p->throw_grenade <= 3) ? (int)p->throw_grenade : 3;
        return hg_combat_throw_grenade(w, p_idx, dist, scrolly);
    }

    /* 1d2. CAT_SENTRY (23): Deploy Automated Sentry Gun 1 cell ahead (.use_sentry in ItemUsage.s:125-183, add_sentry in Main.s:3112-3160) */
    if (cat == 23) {
        if (p->using_ammo == 0) {
            p->using_item = 0; p->using_damage = 0; p->using_outlined = 0;
            return false;
        }
        uint32_t ahead;
        if (!hg_combat_step_cell_dir(p->cell_idx, (int8_t)(p->direction & 3), &ahead)) {
            p->noroom_count = 150;
            return false;
        }
        uint32_t ac1 = hg_map_get_cell1(w, ahead);
        if (ac1 & (KEEP_BLOCK | KEEP_OPAQUE_BIT)) {
            p->noroom_count = 150;
            return false;
        }
        /* Support check (ItemUsage.s:149-162): must have floor in ahead cell (or below) or valid solid block below */
        bool valid_support = ((ac1 & KEEP_FLOOR_BIT) != 0);
        if (!valid_support && ahead >= A_STRIDE) {
            uint32_t bc1 = hg_map_get_cell1(w, ahead - A_STRIDE);
            if (bc1 & KEEP_FLOOR_BIT) {
                valid_support = true;
            } else if (bc1 & KEEP_BLOCK_BIT) {
                uint8_t bblk = (uint8_t)((bc1 >> 11) & 0x3FU);
                if (bblk != 4 && bblk < 20 && !(bblk >= 8 && bblk <= 15)) {
                    valid_support = true;
                }
            }
        }
        if (!valid_support) {
            p->invalid_count = 150;
            return false;
        }
        int slot = -1;
        for (int i = 0; i < HG_MAX_SENTRIES; i++) {
            if (!w->sentries[i].active) { slot = i; break; }
        }
        if (slot < 0) {
            p->noroom_count = 150;
            return false;
        }
        HG_Sentry *s = &w->sentries[slot];
        memset(s, 0, sizeof(*s));
        s->active        = true;
        s->cell_idx      = ahead;
        s->dir           = p->direction & 3U;
        s->type          = p->using_item;
        s->delay         = (int16_t)hg_be16(item + 274);
        s->rounds        = hg_be16(item + 276);
        s->physique      = hg_be16(item + 278);
        /* Allow all deployed auto-sentry kits to rotate and check surroundings 360 degrees */
        s->turn_flag     = 1;
        s->shoot_players = item[281];
        s->range         = item[282];
        s->density       = item[283];
        s->fitness       = 65535;
        s->turn_count    = 50;
        s->owner         = (uint8_t)(p_idx + 1);
        s->white         = 0;
        hg_combat_put_sentry_in_map(w, slot);

        if (p->using_ammo > 1) {
            p->using_ammo--;
        } else {
            p->using_ammo     = 0;
            p->using_item     = 0;
            p->using_damage   = 0;
            p->using_outlined = 0;
        }
        return true;
    }

    /* 1e. CAT_PSIAMP (12): All 29 Psi-Amp Spells (ItemUsage.s:399-425, 1089-2049) */
    if (cat == 12) {
        if (p->fire_duration > 3) return false;
        if (p->using_ammo == 0) {
            p->using_item = 0; p->using_damage = 0; p->using_ammo = 0; p->using_outlined = 0;
            return false;
        }
        uint8_t psi_item_id = p->using_item;
        int spell_idx = (int)psi_item_id - 82;
        if (spell_idx == 28) {
            /* Miracle (110): cast random spell 0..27! (ItemUsage.s:2033-2049) */
            spell_idx = (int)(hg_combat_next_rng(w) % 28U);
            psi_item_id = (uint8_t)(82 + spell_idx);
        }
        if (spell_idx < 0 || spell_idx > 27) return false;

        /* Trigger Psi-Amp SFX & screen flash (do_fx) */
        uint16_t ex_smp = hg_be16(item + 270);
        uint16_t ex_per = hg_be16(item + 272);
        uint8_t  st_smp = item[267];
        uint16_t st_per = hg_be16(item + 268);
        if (ex_smp > 0 && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, ex_smp)) {
            hg_audio_play_player_fire_sfx(p_idx, HG_SFX_BANK_EXTRA, ex_smp, p_idx & 1, 63, ex_per ? ex_per : 200);
        } else if (st_smp > 0) {
            hg_audio_play_player_fire_sfx(p_idx, HG_SFX_BANK_FAST,  st_smp, 0,         63, st_per ? st_per : 300);
        }
        p->fire_flash_col = item[266];
        p->fire_flash_dur = (item[266] != 0) ? 5 : 0;
        p->fire_anim      = item[264];
        p->fire_colour    = hg_be16(item + 262);
        p->fire_duration  = 1;
        p->fire_splat     = 0;
        p->fire_visible   = false;

        bool consume_charge = true;
        switch (spell_idx) {
            case 0: /* Fireball (density 1 forward) */
            case 1: /* Inferno  (density 3 forward) */ {
                int8_t fdir = (int8_t)(p->direction & 3);
                uint32_t launch = p->cell_idx, ahead;
                if (hg_combat_step_cell_dir(p->cell_idx, fdir, &ahead)) {
                    uint32_t ac1 = hg_map_get_cell1(w, ahead);
                    uint8_t ablk = (uint8_t)((ac1 >> 11) & 0x3FU);
                    bool blk_ahead = ((ac1 & KEEP_OPAQUE_BIT) != 0) ||
                                     ((ac1 & KEEP_BLOCK_BIT) && ((ablk == 4 && w->style_num != 0 && w->style_num != 2) ||
                                                                 (ablk >= 16 && ablk <= 21)));
                    if (!blk_ahead) launch = ahead;
                }
                hg_combat_spawn_explosion(w, launch, fdir, 0,
                                          (spell_idx == 0) ? 1 : 3, 1, (int8_t)((fdir + 2) & 3), scrolly);
                break;
            }
            case 2: /* Blast     (density 1 in all 4 directions, decay=1) */
            case 3: /* Devastate (density 3 in all 4 directions, decay=0) */ {
                for (int8_t d = 0; d < 4; d++) {
                    uint32_t launch = p->cell_idx, ahead;
                    if (hg_combat_step_cell_dir(p->cell_idx, d, &ahead)) {
                        uint32_t ac1 = hg_map_get_cell1(w, ahead);
                        uint8_t ablk = (uint8_t)((ac1 >> 11) & 0x3FU);
                        bool blk_ahead = ((ac1 & KEEP_OPAQUE_BIT) != 0) ||
                                         ((ac1 & KEEP_BLOCK_BIT) && ((ablk == 4 && w->style_num != 0 && w->style_num != 2) ||
                                                                     (ablk >= 16 && ablk <= 21)));
                        if (!blk_ahead) launch = ahead;
                    }
                    hg_combat_spawn_explosion(w, launch, d, 0,
                                              (spell_idx == 2) ? 1 : 3,
                                              (spell_idx == 2) ? 1 : 0,
                                              (int8_t)((d + 2) & 3), scrolly);
                }
                break;
            }
            case 4: /* FireShield (86) */
            case 5: /* Shield     (87) */ {
                p->icon_shield_dur = 3000;
                p->spell_shield    = psi_item_id;
                uint32_t sc1 = hg_map_get_cell1(w, p->cell_idx) & ~KEEP_PERSON;
                uint32_t bcode = (uint32_t)(p->head_images + (p->direction & 3));
                uint32_t vcode = (uint32_t)p_idx + ((p->fire_white > 0) ? 8U : 4U);
                hg_map_set_cell1(w, p->cell_idx, sc1 | (bcode << 11) | KEEP_BLOCK_BIT | (vcode << 23));
                break;
            }
            case 6: /* Granite Strength  (+50% physique) */
            case 7: /* Titanium Strength (+100% physique) */ {
                if (p->spell_weights > 0) {
                    p->physique = (p->physique > p->spell_weights) ? (uint16_t)(p->physique - p->spell_weights) : 10;
                    p->spell_weights = 0;
                }
                uint16_t add_p = (spell_idx == 6) ? (p->physique >> 1) : p->physique;
                p->icon_weights_dur = 3000;
                p->spell_weights    = add_p;
                p->physique         = (uint16_t)(p->physique + add_p);
                break;
            }
            case 8: /* Wall (create repulsion forcefield block 5 ahead) */ {
                uint32_t ahead;
                if (hg_combat_step_cell_dir(p->cell_idx, (int8_t)(p->direction & 3), &ahead)) {
                    uint32_t ac1 = hg_map_get_cell1(w, ahead);
                    if (!(ac1 & KEEP_BLOCK_BIT)) {
                        ac1 = (ac1 & ~KEEP_BLOCK) | (5U << 11) | KEEP_BLOCK_BIT;
                        hg_map_set_cell1(w, ahead, ac1);
                    } else {
                        p->invalid_count = 150;
                        consume_charge = false;
                    }
                }
                break;
            }
            case 9: /* Banish Wall (remove repulsion forcefield block 5 ahead) */ {
                uint32_t ahead;
                if (hg_combat_step_cell_dir(p->cell_idx, (int8_t)(p->direction & 3), &ahead)) {
                    uint32_t ac1 = hg_map_get_cell1(w, ahead);
                    if ((ac1 & KEEP_BLOCK) == ((5U << 11) | KEEP_BLOCK_BIT)) {
                        hg_map_set_cell1(w, ahead, ac1 & ~KEEP_BLOCK);
                    } else {
                        p->invalid_count = 150;
                        consume_charge = false;
                    }
                }
                break;
            }
            case 10: /* Bridge (create lift-type floor 2 ahead if no floor and no opaque block below) */ {
                uint32_t ahead;
                if (hg_combat_step_cell_dir(p->cell_idx, (int8_t)(p->direction & 3), &ahead)) {
                    uint32_t ac1 = hg_map_get_cell1(w, ahead);
                    uint32_t bc1 = (ahead >= A_STRIDE) ? hg_map_get_cell1(w, ahead - A_STRIDE) : 0;
                    if (!(ac1 & KEEP_FLOOR_BIT) && !(bc1 & KEEP_OPAQUE_BIT)) {
                        ac1 = (ac1 & ~0x00000601U) | (2U << 9) | KEEP_FLOOR_BIT;
                        hg_map_set_cell1(w, ahead, ac1);
                    } else {
                        p->invalid_count = 150;
                        consume_charge = false;
                    }
                }
                break;
            }
            case 11: /* Float (unused) */
            case 12: /* Feather Fall (weight = 0 for 12000 ticks) */
                p->icon_wings_dur = 12000;
                p->spell_wings    = 24;
                p->weight         = 0;
                p->tooheavy       = false;
                break;
            case 13: /* Sonic Blast (20000 dmg in 7x7x7 cube around caster, shake_power = 17) */
            case 14: /* Shock Blast (40000 dmg in 7x7x7 cube around caster, shake_power = 1) */ {
                uint32_t bdmg = (spell_idx == 13) ? 20000U : 40000U;
                w->shake_power = (spell_idx == 13) ? 17 : 1;
                w->shake_y     = 0;
                for (int dz = -3; dz <= 3; dz++) {
                    for (int dy = -3; dy <= 3; dy++) {
                        for (int dx = -3; dx <= 3; dx++) {
                            if (dx == 0 && dy == 0 && dz == 0) continue;
                            int nx = (int)p->xpos + dx, ny = (int)p->ypos + dy, nz = (int)p->floor + dz;
                            if (nx < 0 || nx >= HG_MAP_WIDTH || ny < 0 || ny >= HG_MAP_DEPTH || nz < 0 || nz >= HG_MAP_HEIGHT) continue;
                            uint32_t c = (uint32_t)nz * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx;
                            int mid = hg_combat_find_monster_at_cell(w, c);
                            if (mid >= 0) hg_combat_damage_monster_internal(w, mid, bdmg, p_idx);
                            int sid = hg_combat_find_sentry_at_cell(w, c);
                            if (sid >= 0) hg_combat_damage_sentry_internal(w, sid, bdmg, false);
                            int pid = hg_combat_find_player_at_cell_alive(w, c);
                            if (pid >= 0 && pid != p_idx) hg_combat_damage_player(w, pid, bdmg, false, true, false, scrolly);
                            uint32_t ec1 = hg_map_get_cell1(w, c);
                            if ((ec1 & KEEP_AUX) == KEEP_AUX_BIT && w->style_num != 4) {
                                hg_combat_hatch_egg(w, c, true);
                            }
                        }
                    }
                }
                break;
            }
            case 15: /* Gills (Water Breathing, spell_water = 97) */
            case 18: /* Water Tight (spell_water = 100) */
                p->icon_water_dur = 12000;
                p->spell_water    = psi_item_id;
                break;
            case 16: /* Part Waves (clear water column along facing ray) */ {
                uint32_t cur = p->cell_idx;
                bool parted = false;
                for (int step = 0; step < 23; step++) {
                    uint32_t c1 = hg_map_get_cell1(w, cur);
                    if (step > 0 && !(c1 & KEEP_WATER_BIT)) break;
                    if (c1 & KEEP_WATER_BIT) {
                        parted = true;
                        uint32_t col = cur;
                        while (col < HG_MAP_TOTAL_CELLS) {
                            uint32_t wc1 = hg_map_get_cell1(w, col);
                            uint32_t wc2 = hg_map_get_cell2(w, col);
                            if (!(wc1 & KEEP_WATER_BIT) && !(wc2 & (1U << 11))) break;
                            hg_map_set_cell1(w, col, wc1 & ~KEEP_WATER);
                            hg_map_set_cell2(w, col, wc2 & ~(1U << 11));
                            col += A_STRIDE;
                        }
                    }
                    uint32_t nxt;
                    if (!hg_combat_step_cell_dir(cur, (int8_t)(p->direction & 3), &nxt)) break;
                    cur = nxt;
                }
                if (!parted) { p->invalid_count = 150; consume_charge = false; }
                break;
            }
            case 17: /* Quench (convert water in cell to consumable item 56) */ {
                uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
                if ((c1 & KEEP_WATER_BIT) && !(c1 & KEEP_AUX_BIT)) {
                    c1 = (c1 & ~KEEP_AUX) | (3U << 28) | KEEP_AUX_BIT;
                    hg_map_set_cell1(w, p->cell_idx, c1);
                    uint32_t c3 = hg_map_get_cell3(w, p->cell_idx);
                    hg_map_set_cell3(w, p->cell_idx, (c3 & ~0x00FFFFFFU) | 56U);
                } else {
                    p->invalid_count = 150;
                    consume_charge = false;
                }
                break;
            }
            case 19: /* Electrify (10000 dmg forward ray) */
            case 20: /* Lightning (30000 dmg forward ray) */
            case 21: /* Fry       (60000 dmg forward ray) */ {
                uint32_t bdmg = (spell_idx == 19) ? 10000U : ((spell_idx == 20) ? 30000U : 60000U);
                uint32_t cur = p->cell_idx;
                for (int step = 0; step < 23; step++) {
                    uint32_t nxt;
                    if (!hg_combat_step_cell_dir(cur, (int8_t)(p->direction & 3), &nxt)) break;
                    cur = nxt;
                    uint32_t c1 = hg_map_get_cell1(w, cur);
                    int mid = hg_combat_find_monster_at_cell(w, cur);
                    if (mid >= 0) { hg_combat_damage_monster_internal(w, mid, bdmg, p_idx); break; }
                    int sid = hg_combat_find_sentry_at_cell(w, cur);
                    if (sid >= 0) { hg_combat_damage_sentry_internal(w, sid, bdmg, false); break; }
                    int pid = hg_combat_find_player_at_cell_alive(w, cur);
                    if (pid >= 0 && pid != p_idx) { hg_combat_damage_player(w, pid, bdmg, false, true, false, scrolly); break; }
                    if ((c1 & KEEP_AUX) == KEEP_AUX_BIT && w->style_num != 4) { hg_combat_hatch_egg(w, cur, true); break; }
                    if (c1 & KEEP_OPAQUE_BIT) break;
                }
                break;
            }
            case 22: /* Farsight (reveal entire current floor on 2D DTS map) */ {
                uint32_t seen_mask = 1U << p->seen_bit_num;
                uint32_t base = (uint32_t)p->floor * A_STRIDE;
                for (uint32_t i = 0; i < A_STRIDE; i++) {
                    uint32_t c2 = hg_map_get_cell2(w, base + i);
                    hg_map_set_cell2(w, base + i, c2 | seen_mask);
                }
                break;
            }
            case 23: /* Teleport (random valid floor cell, up to 100 tries) */
            case 24: /* Shift */ {
                bool ok = false;
                for (int t = 0; t < 100; t++) {
                    uint8_t rx = (uint8_t)(hg_combat_next_rng(w) % HG_MAP_WIDTH);
                    uint8_t ry = (uint8_t)(hg_combat_next_rng(w) % HG_MAP_DEPTH);
                    uint8_t rz = (uint8_t)(hg_combat_next_rng(w) % HG_MAP_HEIGHT);
                    uint32_t tc = (uint32_t)rz * A_STRIDE + (uint32_t)ry * W_STRIDE + (uint32_t)rx;
                    uint32_t tc1 = hg_map_get_cell1(w, tc);
                    if (tc1 & (KEEP_BLOCK_BIT | KEEP_EXPLOSION_BIT | KEEP_OPAQUE_BIT)) continue;
                    bool supp = ((tc1 & KEEP_FLOOR_BIT) != 0);
                    if (!supp && rz > 0) {
                        uint32_t bc1 = hg_map_get_cell1(w, tc - A_STRIDE);
                        if ((bc1 & KEEP_OPAQUE_BIT) && (bc1 & KEEP_BLOCK_BIT)) supp = true;
                    }
                    if (supp) {
                        uint32_t oc1 = hg_map_get_cell1(w, p->cell_idx);
                        hg_map_set_cell1(w, p->cell_idx, oc1 & ~KEEP_PERSON);
                        p->xpos = rx; p->ypos = ry; p->floor = rz;
                        p->cell_idx = tc;
                        if (p->cell_idx != p->old_cell_idx) {
                            memmove(&p->path[0], &p->path[1], 19 * sizeof(uint32_t));
                            p->path[19] = p->cell_idx;
                            p->old_cell_idx = p->cell_idx;
                        }
                        p->scroll_x = (rx < 4) ? 4 : ((rx > 18) ? 18 : rx);
                        p->scroll_y = (ry < 2) ? 2 : ((ry > 20) ? 20 : ry);
                        uint32_t nc1 = hg_map_get_cell1(w, tc) & ~KEEP_PERSON;
                        uint32_t bcode = (uint32_t)(p->head_images + (p->direction & 3));
                        uint32_t vcode = (uint32_t)p_idx + ((p->fire_white > 0) ? 8U : ((p->spell_shield > 0) ? 4U : 0U));
                        hg_map_set_cell1(w, tc, nc1 | (bcode << 11) | KEEP_BLOCK_BIT | (vcode << 23));
                        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 3, p_idx & 1, 63, 683, 0);
                        p->fire_flash_col = 17;
                        p->fire_flash_dur = 10;
                        hg_combat_test_mine(w, p_idx, scrolly);
                        ok = true;
                        break;
                    }
                }
                if (!ok) { p->blocked_count = 150; consume_charge = false; }
                break;
            }
            case 25: /* Cure Poison */
                p->poisoned_strength = 0;
                p->poisoned          = 0;
                p->poisoned_total    = 0;
                break;
            case 26: /* Heal (full 65535 fitness + cure poison) */
                p->fitness           = 65535;
                p->fitness_flash_dur = 0;
                p->fitness_flash_vis = false;
                p->poisoned_strength = 0;
                p->poisoned          = 0;
                p->poisoned_total    = 0;
                break;
            case 27: /* Transmute (convert backpack item at inven_posn into random food/medkit 54..64) */
                if (p->store_items[p->inven_posn] != 0) {
                    p->store_items[p->inven_posn]    = (uint8_t)(54 + (hg_combat_next_rng(w) % 11U));
                    p->store_damage[p->inven_posn]   = 0;
                    p->store_ammo[p->inven_posn]     = 0;
                    p->store_outlined[p->inven_posn] = 0;
                } else {
                    p->invalid_count = 150;
                    consume_charge = false;
                }
                break;
        }
        if (consume_charge) {
            uint32_t xp = (uint32_t)p->experience + 25U;
            p->experience = (xp > 60000) ? 60000 : (uint16_t)xp;
            if (p->using_ammo <= 1) {
                p->using_item = 0; p->using_damage = 0; p->using_ammo = 0; p->using_outlined = 0;
            } else {
                p->using_ammo--;
            }
        }
        return true;
    }

    /* 2. Guns (0), Flamers (15), Launchers (16), Grenade Launchers (20) — CAT_HAND2HAND (1) does nothing! */
    if (cat != 0 && cat != 15 && cat != 16 && cat != 20) return false;

    /* Exact ItemUsage.s:23, 68, 318, 434: prevent firing again while previous burst is still active */
    if (p->fire_duration > 3) return false;

    uint8_t clip1    = item[281];
    int8_t  raw_dur  = (int8_t)item[265];
    uint8_t anim_dur = (raw_dur > 0) ? (uint8_t)raw_dur : 1U;

    if (p->using_ammo == 0) {
        /* Empty click (ItemUsage.s:47-50, 89-99, 370-373) */
        if (clip1 == 49 && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 18)) {
            hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 18, p_idx & 1, 63, 180, 0);
        } else {
            hg_audio_play_sfx(HG_SFX_BANK_FAST,  3,  p_idx & 1, 63, 360, 0);
        }
        return true;
    }

    /* Exact .use_grlauncher (ItemUsage.s:317-373): spawn flat-trajectory in-flight grenade before consuming ammo! */
    if (cat == 20) {
        uint32_t target_cell = p->cell_idx;
        uint32_t ahead;
        if (hg_combat_step_cell_dir(p->cell_idx, (int8_t)(p->direction & 3), &ahead)) {
            if (!(hg_map_get_cell1(w, ahead) & KEEP_OPAQUE_BIT)) {
                target_cell = ahead;
            }
        }
        const uint8_t *g_item = item;
        if (clip1 > 0 && (size_t)clip1 * 286 <= w->items_table_sz) {
            g_item = w->items_table + (size_t)(clip1 - 1) * 286;
        }
        if (!hg_combat_add_grenade(w, p_idx, target_cell, g_item, -1, -1000, 25)) {
            return false;
        }
    }

    uint8_t spent = (cat == 20) ? 1 : ((anim_dur > p->using_ammo) ? p->using_ammo : anim_dur);
    p->using_ammo = (uint8_t)(p->using_ammo - spent);

    /* Weapon SFX (ItemUsage.s:628-654) — replaces any still-playing fire sound from this player! */
    uint16_t ex_smp = hg_be16(item + 270);
    uint16_t ex_per = hg_be16(item + 272);
    uint8_t  st_smp = item[267];
    uint16_t st_per = hg_be16(item + 268);
    if (!w->is_ocs && item[255] == 18 && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 30)) {
        hg_audio_play_player_fire_sfx(p_idx, HG_SFX_BANK_EXTRA, 30, p_idx & 1, 63, 128);
    } else if (ex_smp > 0 && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, ex_smp)) {
        hg_audio_play_player_fire_sfx(p_idx, HG_SFX_BANK_EXTRA, ex_smp, p_idx & 1, 63, ex_per ? ex_per : 200);
    } else if (st_smp > 0) {
        hg_audio_play_player_fire_sfx(p_idx, HG_SFX_BANK_FAST, st_smp, 0, 63, st_per ? st_per : 300);
    }

    /* Exact get_dist (ItemUsage.s:467-540) to measure hit distance (0..4+) for muzzle_hit splat */
    uint8_t hit_dist = 4;
    {
        uint32_t probe = p->cell_idx;
        for (uint8_t step = 0; step < 4; step++) {
            uint32_t nxt;
            if (!hg_combat_step_cell_dir(probe, (int8_t)(p->direction & 3), &nxt)) { hit_dist = step; break; }
            probe = nxt;
            uint32_t pc1 = hg_map_get_cell1(w, probe);
            uint8_t pblk = (uint8_t)((pc1 >> 11) & 0x3FU);
            bool open_d = ((pc1 & KEEP_BLOCK_BIT) && (pblk == 20 || pblk == 21) && (((pc1 >> 23) & 0x1FU) >= 5));
            bool pass_blk = open_d || pblk == 2 || pblk == 5 || pblk == 6 || pblk == 7 || pblk == 22 || pblk == 23 ||
                            (pblk == 4 && (w->style_num == 0 || w->style_num == 2));
            if ((pc1 & KEEP_OPAQUE_BIT) || ((pc1 & KEEP_BLOCK_BIT) && !pass_blk)) {
                hit_dist = step;
                break;
            }
        }
    }

    /* Initialize muzzle flare & impact splat state (do_fx in ItemUsage.s:623-668) */
    p->fire_ricochet     = (ex_smp == 24 || st_smp == 8 || st_smp == 9 || raw_dur <= 0);
    p->fire_against_door = false;
    p->fire_dist_vol     = 63;
    p->fire_dist         = hit_dist;
    p->fire_anim         = item[264];
    p->fire_colour       = hg_be16(item + 262);
    p->fire_accuracy     = item[274];
    p->fire_visible      = false;
    if (raw_dur <= 0) {
        p->fire_splat    = 0;
        p->fire_duration = 1;
    } else {
        p->fire_splat    = 1;
        p->fire_duration = raw_dur;
    }
    p->fire_flash_col = item[266];
    p->fire_flash_dur = (item[266] != 0) ? 1 : 0;

    /* Spawn directional fireballs for Flamers (15) & Launchers (16) (do_fireballs in ItemUsage.s:677-749) */
    if (cat == 15 || cat == 16) {
        static const int8_t k_dir_rel[6] = {0, 2, 1, 3, 5, 4}; /* front, rear, right, left, down, up */
        for (int f = 0; f < 6; f++) {
            uint8_t fd = item[275 + f];
            if (fd == 0) continue;
            int8_t fdir = (f < 4) ? (int8_t)((p->direction + k_dir_rel[f]) & 3) : k_dir_rel[f];
            uint32_t launch = p->cell_idx, ahead;
            if (hg_combat_step_cell_dir(p->cell_idx, fdir, &ahead)) {
                uint32_t ac1 = hg_map_get_cell1(w, ahead);
                uint8_t ablk = (uint8_t)((ac1 >> 11) & 0x3FU);
                bool blk_ahead = ((ac1 & KEEP_OPAQUE_BIT) != 0) ||
                                 ((ac1 & KEEP_BLOCK_BIT) && ((ablk == 4 && w->style_num != 0 && w->style_num != 2) ||
                                                             (ablk >= 16 && ablk <= 21)));
                if (!blk_ahead) launch = ahead;
            }
            int8_t fback = (fdir < 4) ? (int8_t)((fdir + 2) & 3) : -1;
            hg_combat_spawn_explosion(w, launch, fdir, 1, (int8_t)(fd - 1), 1, fback, scrolly);
        }
    }
    if (cat == 15 || cat == 20) return true;

    /* Hitscan raycast (fire_missile in ItemUsage.s:830-956) */
    uint32_t cur = p->cell_idx;
    int vol = 63;
    for (int step = 0; step < 24; step++) {
        uint32_t nxt;
        if (!hg_combat_step_cell_dir(cur, (int8_t)(p->direction & 3), &nxt)) break;
        cur = nxt;

        uint32_t c1 = hg_map_get_cell1(w, cur);
        uint8_t blk = (uint8_t)((c1 >> 11) & 0x3FU);
        bool open_door = ((c1 & KEEP_BLOCK_BIT) && (blk == 20 || blk == 21) && (((c1 >> 23) & 0x1FU) >= 5));
        bool pass_blk = open_door || blk == 2 || blk == 5 || blk == 6 || blk == 7 || blk == 22 || blk == 23 ||
                        (blk == 4 && (w->style_num == 0 || w->style_num == 2));

        if ((c1 & KEEP_BLOCK_BIT) && !pass_blk) {
            p->fire_dist_vol = (uint8_t)vol;
            uint32_t dmg_per = (uint32_t)item[285];
            /* Per-round damage rates for multi-round automatic burst weapons */
            if (p->using_item == 12 && dmg_per < 14)      dmg_per = 14;
            else if (p->using_item == 4  && dmg_per < 14) dmg_per = 14;
            else if (p->using_item == 13 && dmg_per < 9)  dmg_per = 9;
            else if (p->using_item == 28 && dmg_per < 8)  dmg_per = 8;
            else if (p->using_item == 25 && dmg_per < 24) dmg_per = 24;
            uint32_t raw_dmg = dmg_per * (uint32_t)anim_dur * 512U;
            int mid = hg_combat_find_monster_at_cell(w, cur);
            if (mid >= 0) {
                hg_combat_damage_monster_internal(w, mid, raw_dmg, p_idx);
                if (!p->fire_ricochet) hg_audio_play_sfx(HG_SFX_BANK_CHIP, 9, 2, vol, 428, 0);
            } else {
                int sid = hg_combat_find_sentry_at_cell(w, cur);
                if (sid >= 0) {
                    hg_combat_damage_sentry_internal(w, sid, raw_dmg, false);
                    p->fire_against_door = true;
                    if (!p->fire_ricochet) {
                        if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 11)) hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 11, 2, vol, 150, 1);
                        else                                         hg_audio_play_sfx(HG_SFX_BANK_CHIP,   9, 2, vol, 428, 0);
                    }
                } else {
                    int hit_p = hg_combat_find_player_at_cell_alive(w, cur);
                    if (hit_p >= 0 && hit_p != p_idx) {
                        hg_combat_damage_player(w, hit_p, raw_dmg, false, true, false, scrolly);
                        hg_combat_damage_inventory(w, hit_p, raw_dmg);
                    } else {
                        /* Wall or door impact: ColdStartup.s:1715-1744 repeats clash/ricochet/thud on each 12.5Hz muzzle_hit tick! */
                        bool metal = (blk == 20 || blk == 21);
                        p->fire_against_door = metal;
                        if (!p->fire_ricochet) {
                            if (metal && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 11))      hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 11, 2, vol, 150, 1);
                            else if (!metal && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 29)) hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 29, 2, vol, 128, 1);
                            else                                                        hg_audio_play_sfx(HG_SFX_BANK_CHIP,   9, 2, vol, 428, 0);
                        }
                    }
                }
            }
            break;
        }
        if (c1 & KEEP_OPAQUE_BIT) {
            p->fire_dist_vol     = (uint8_t)vol;
            p->fire_against_door = false;
            if (!p->fire_ricochet) {
                if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 29)) hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 29, 2, vol, 128, 1);
                else                                         hg_audio_play_sfx(HG_SFX_BANK_CHIP,   9, 2, vol, 428, 0);
            }
            break;
        }
        if ((c1 & KEEP_AUX) == KEEP_AUX_BIT && w->style_num != 4) {
            /* Shot closed egg -> hatch monster! */
            hg_combat_hatch_egg(w, cur, true);
            break;
        }
        vol -= 10;
        if (vol < 8) vol = 8;
    }
    return true;
}

bool hg_combat_reload_weapon(HG_MapWorld *w, int p_idx, HG_ScrollyState *scrolly) {
    (void)scrolly;
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return false;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead || p->using_item == 0) return false;
    if ((size_t)p->using_item * 286 > w->items_table_sz) return false;

    const uint8_t *item = w->items_table + (size_t)(p->using_item - 1) * 286;
    uint8_t cat = item[254];
    if (cat != 0 && cat != 15 && cat != 16 && cat != 20) return false;

    uint8_t max_rounds = item[284];
    if (p->using_ammo >= max_rounds) return false;

    uint8_t clips[3] = {item[281], item[282], item[283]};
    int found_slot = -1;
    for (int c = 0; c < 3 && found_slot < 0; c++) {
        if (clips[c] == 0) continue;
        for (int s = 0; s < 30; s++) {
            if (p->store_items[s] == clips[c]) { found_slot = s; break; }
        }
    }

    if (found_slot < 0) {
        /* Exact Controls&Movement.s:7460: show NO AMMO overlay for 150 ticks! */
        p->noammo_count = 150;
        hg_audio_play_sfx(HG_SFX_BANK_FAST, 3, p_idx & 1, 63, 360, 0);
        return false;
    }

    int needed = (int)max_rounds - (int)p->using_ammo;
    int clip_ammo = (int)p->store_ammo[found_slot];
    if (clip_ammo == 0) clip_ammo = max_rounds; /* Fallback if clip had 0 stored */

    if (clip_ammo <= needed) {
        p->using_ammo = (uint8_t)(p->using_ammo + clip_ammo);
        /* Remove consumed clip & compact backpack */
        for (int j = found_slot; j < 29; j++) {
            p->store_items[j]    = p->store_items[j + 1];
            p->store_damage[j]   = p->store_damage[j + 1];
            p->store_ammo[j]     = p->store_ammo[j + 1];
            p->store_outlined[j] = p->store_outlined[j + 1];
        }
        p->store_items[29] = 0; p->store_damage[29] = 0; p->store_ammo[29] = 0; p->store_outlined[29] = 0;
        if (p->inven_posn > 0 && p->store_items[p->inven_posn] == 0) p->inven_posn--;
    } else {
        p->store_ammo[found_slot] = (uint8_t)(clip_ammo - needed);
        p->using_ammo = max_rounds;
    }

    /* Authentic reload SFX (Controls&Movement.s:7443-7456 — ExtraSfx #32 is CD32-only; OCS uses Fast #4 GunReLoad.8svx!) */
    uint16_t ex_smp = hg_be16(item + 270);
    if (!w->is_ocs && ex_smp == 22 && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 32)) {
        hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 32, p_idx & 1, 50, 128, 0);
    } else if (clips[0] == 49 && hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 25)) {
        hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 25, p_idx & 1, 63, 271, 0);
    } else {
        hg_audio_play_sfx(HG_SFX_BANK_FAST,  4,  p_idx & 1, 63, 380, 0);
    }
    return true;
}

