#include "hg_combat_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t hg_combat_next_rng(HG_MapWorld *w) {
    uint32_t x = w->rng_state ? w->rng_state : 0x2468ACE1U;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    w->rng_state = x;
    return x;
}

void hg_combat_cell_to_xyz(uint32_t cidx, int *x, int *y, int *z) {
    *z = (int)(cidx / A_STRIDE);
    uint32_t rem = cidx % A_STRIDE;
    *y = (int)(rem / W_STRIDE);
    *x = (int)(rem % W_STRIDE);
}

int hg_combat_cell_vol(const HG_MapWorld *w, uint32_t cidx) {
    int cx, cy, cz;
    hg_combat_cell_to_xyz(cidx, &cx, &cy, &cz);
    int best = 0;
    for (int p = 0; p < 4; p++) {
        if (w->players[p].dead) continue;
        int v = hg_audio_calc_3d_vol(cx - (int)w->players[p].xpos,
                                     cy - (int)w->players[p].ypos,
                                     cz - (int)w->players[p].floor);
        if (v > best) best = v;
    }
    return best;
}

void hg_combat_play_cell_sfx(const HG_MapWorld *w, uint32_t cidx, int bank, int sample,
                             int channel, int period, int jitter) {
    if (bank == HG_SFX_BANK_CHIP && (sample == 4 || sample == 7)) {
        hg_audio_stop_door_sfx();
    }
    int vol = hg_combat_cell_vol(w, cidx);
    if (vol > 0) {
        hg_audio_play_sfx(bank, sample, channel, vol, period, jitter);
    }
}

const uint8_t *hg_combat_get_mdfn(const HG_MapWorld *w, uint8_t mdfn_idx) {
    if (!w || !w->monsters_defns || (size_t)(mdfn_idx + 1) * 22 > w->monsters_defns_sz) return NULL;
    return w->monsters_defns + (size_t)mdfn_idx * 22;
}

/* Write monster block (8..11 for mons1/20, 12..15 for mons2) + hit-flash/outline bits into map_data1 */
void hg_combat_put_monster_in_map(HG_MapWorld *w, HG_Monster *m) {
    if (!m->active || m->cell_idx >= HG_MAP_TOTAL_CELLS) return;
    const uint8_t *md = hg_combat_get_mdfn(w, m->mdfn_idx);
    uint8_t mnum = md ? md[8] : w->mons1_num;
    uint32_t blk = ((mnum == 20 || mnum == w->mons1_num) ? 8U : 12U) + (uint32_t)(m->dir & 3);

    uint32_t c1 = hg_map_get_cell1(w, m->cell_idx);
    c1 &= ~KEEP_PERSON;
    c1 |= (blk << 11) | KEEP_BLOCK_BIT;
    if (m->white_flash > 0) {
        c1 |= (1U << 23); /* m_flashed -> solid white strobe */
    } else if (md && md[20] != 0) {
        c1 |= (1U << 24); /* m_outlined */
    }
    hg_map_set_cell1(w, m->cell_idx, c1);
}

int hg_combat_find_monster_at_cell(const HG_MapWorld *w, uint32_t cidx) {
    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        if (w->monsters[i].active && w->monsters[i].dying_ticks == 0 && w->monsters[i].cell_idx == cidx) return i;
    }
    return -1;
}

static void finalize_monster_death(HG_MapWorld *w, HG_Monster *m) {
    if (!w || !m || !m->active) return;
    if (m->cell_idx < HG_MAP_TOTAL_CELLS) {
        const uint8_t *md = hg_combat_get_mdfn(w, m->mdfn_idx);
        uint32_t c1 = hg_map_get_cell1(w, m->cell_idx);
        uint8_t blk = (uint8_t)((c1 >> 11) & 0x3FU);
        /* Only clear KEEP_PERSON if the cell still contains a monster block (8..15), never a player head! */
        if ((c1 & KEEP_BLOCK_BIT) && blk >= 8 && blk <= 15) {
            c1 &= ~KEEP_PERSON;
        }
        if ((c1 & KEEP_AUX_BIT) == 0) {
            bool can_corpse = ((c1 & KEEP_FLOOR_BIT) != 0);
            if (!can_corpse && m->floor > 0) {
                uint32_t below = hg_map_get_cell1(w, m->cell_idx - A_STRIDE);
                if ((below & KEEP_BLOCK_BIT) && ((below >> 11) & 0x3FU) <= 1) can_corpse = true;
            }
            if (can_corpse) {
                uint8_t mnum = md ? md[8] : w->mons1_num;
                uint32_t dead_aux = (mnum == 20 || mnum == w->mons1_num) ? 14U : 15U;
                c1 |= (dead_aux << 28) | KEEP_AUX_BIT;
            }
        }
        hg_map_set_cell1(w, m->cell_idx, c1);
    }
    m->active      = false;
    m->fitness     = 0;
    m->white_flash = 0;
    m->dying_ticks = 0;
}

bool hg_combat_finalize_dying_monster_at(HG_MapWorld *w, uint32_t cidx) {
    if (!w) return false;
    bool any = false;
    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        if (w->monsters[i].active && w->monsters[i].dying_ticks > 0 && w->monsters[i].cell_idx == cidx) {
            finalize_monster_death(w, &w->monsters[i]);
            any = true;
        }
    }
    return any;
}

int hg_combat_find_player_at_cell_alive(const HG_MapWorld *w, uint32_t cidx) {
    for (int p = 0; p < 4; p++) {
        if (!w->players[p].dead && w->players[p].cell_idx == cidx) return p;
    }
    return -1;
}

/* Spawn a monster from an egg cell (add_monster in MonsterMovement.s:138-199) */
bool hg_combat_hatch_egg(HG_MapWorld *w, uint32_t cidx, bool play_sfx) {
    if (!w || !w->monsters_defns || cidx >= HG_MAP_TOTAL_CELLS) return false;
    uint32_t c1 = hg_map_get_cell1(w, cidx);
    if ((c1 & KEEP_AUX) != KEEP_AUX_BIT) return false; /* Must be closed egg (aux == 0) */
    if (c1 & KEEP_BLOCK_BIT) return false;             /* Occupied */

    uint32_t c2 = hg_map_get_cell2(w, cidx);
    uint8_t mdfn_idx = (uint8_t)((c2 >> 12) & 0xFFU);
    const uint8_t *md = hg_combat_get_mdfn(w, mdfn_idx);
    if (!md) return false;

    int slot = -1;
    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        if (!w->monsters[i].active) { slot = i; break; }
    }
    if (slot < 0) return false;

    int mx, my, mz;
    hg_combat_cell_to_xyz(cidx, &mx, &my, &mz);

    HG_Monster *m = &w->monsters[slot];
    memset(m, 0, sizeof(*m));
    m->active    = true;
    m->mdfn_idx  = mdfn_idx;
    m->cell_idx  = cidx;
    m->fitness   = 65535;
    m->dir       = (uint8_t)(hg_combat_next_rng(w) & 3U);
    m->xpos      = (uint8_t)mx;
    m->ypos      = (uint8_t)my;
    m->floor     = (uint8_t)mz;
    m->speed_cnt = (int8_t)md[4]; /* mdfn_speed */

    /* Clear closed egg; convert to open egg (aux 1) unless remove_egg bit 28 is set */
    uint32_t c3 = hg_map_get_cell3(w, cidx);
    c1 &= ~KEEP_AUX;
    if (!(c3 & KEEP_REMOVE_EGG)) {
        c1 |= (1U << 28) | KEEP_AUX_BIT;
    }
    hg_map_set_cell1(w, cidx, c1);
    hg_map_set_cell2(w, cidx, c2 & ~KEEP_AUX_DATA);
    hg_combat_put_monster_in_map(w, m);

    if (play_sfx) {
        hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_FAST, 5, 0, 360, 0);
    }
    return true;
}

void hg_map_bind_game_fast(HG_MapWorld *w, const uint8_t *game_fast, size_t game_fast_sz) {
    if (!w || !game_fast) return;
    if (game_fast_sz > 103308) {
        w->items_table    = game_fast + 103308;
        w->items_table_sz = game_fast_sz - 103308;
    }
    if (game_fast_sz >= 141960 + 1760) {
        w->monsters_defns    = game_fast + 141960;
        w->monsters_defns_sz = 1760;
    }
    if (game_fast_sz >= 143720 + 11692) {
        w->ex_gfx    = game_fast + 143720;
        w->ex_gfx_sz = 11692;
    }
    if (game_fast_sz >= 135912 + 6048) {
        w->mesgs_table    = game_fast + 135912;
        w->mesgs_table_sz = 6048;
    }
    if (w->items_table) {
        for (int p = 0; p < 4; p++) {
            hg_map_recalc_player_weight(w, &w->players[p]);
        }
    }
    if (!w->map_data1 || !w->monsters_defns) return;

    /* Immediately hatch all initial (hatch_time == 0) eggs (skip style 4 generator aux 0!) */
    if (w->style_num == 4) return;
    for (uint32_t cidx = 0; cidx < HG_MAP_TOTAL_CELLS; cidx++) {
        uint32_t c1 = hg_map_get_cell1(w, cidx);
        if ((c1 & KEEP_AUX) != KEEP_AUX_BIT) continue;
        uint32_t c2 = hg_map_get_cell2(w, cidx);
        uint32_t htime = (c2 >> 20) & 0xFFFU;
        if (htime == 0) {
            hg_combat_hatch_egg(w, cidx, false);
        }
    }
}

void hg_combat_tick_eggs(HG_MapWorld *w) {
    if (!w || !w->monsters_defns || w->style_num == 4) return;
    for (uint32_t cidx = 0; cidx < HG_MAP_TOTAL_CELLS; cidx++) {
        uint32_t c1 = hg_map_get_cell1(w, cidx);
        if ((c1 & KEEP_AUX) != KEEP_AUX_BIT) continue;
        if (c1 & KEEP_BLOCK_BIT) continue;
        uint32_t c2 = hg_map_get_cell2(w, cidx);
        uint32_t htime = (c2 >> 20) & 0xFFFU;
        if (htime == 4093 || htime == 4095) continue; /* Switch/shot only */
        if (htime == 4094) {
            if ((hg_combat_next_rng(w) & 0x3FFU) != 0) continue;
        } else {
            if (htime * 1000U > w->game_ticks) continue;
        }
        hg_combat_hatch_egg(w, cidx, true);
    }
}

/* Find a valid floor cell for the dead player's skeleton body (exact handle_dead in Main.s:1234-1378) */
static bool find_skeleton_cell(const HG_MapWorld *w, uint32_t start_cidx, uint32_t *out_cidx) {
    uint32_t cidx = start_cidx;
    for (int iter = 0; iter < 32; iter++) {
        if (cidx >= HG_MAP_TOTAL_CELLS) return false;
        int x, y, z;
        hg_combat_cell_to_xyz(cidx, &x, &y, &z);

        /* Step 1: Check block below for stairs or solid support */
        bool on_floor = false;
        if (z > 0) {
            uint32_t below = hg_map_get_cell1(w, cidx - A_STRIDE);
            if (below & KEEP_BLOCK_BIT) {
                uint8_t bblk = (uint8_t)((below >> 11) & 0x3FU);
                if (bblk == 16 && y + 1 < HG_MAP_DEPTH) { cidx += W_STRIDE; continue; }      /* stairs N -> push S */
                if (bblk == 17 && x > 0)                { cidx -= 1;        continue; }      /* stairs E -> push W */
                if (bblk == 18 && y > 0)                { cidx -= W_STRIDE; continue; }      /* stairs S -> push N */
                if (bblk == 19 && x + 1 < HG_MAP_WIDTH) { cidx += 1;        continue; }      /* stairs W -> push E */
                if (bblk <= 6) on_floor = true;
            }
        }
        uint32_t c1 = hg_map_get_cell1(w, cidx);
        if (c1 & KEEP_FLOOR_BIT) on_floor = true;

        if (!on_floor) {
            if (z == 0) { *out_cidx = cidx; return true; }
            cidx -= A_STRIDE; /* Fall down to next floor */
            continue;
        }

        /* Step 2: Avoid placing skeleton directly inside a door frame (aux 12/13) or stair top (aux 8..11) */
        if (c1 & KEEP_AUX_BIT) {
            uint8_t aux = (uint8_t)((c1 >> 28) & 0xFU);
            if (aux == 12) { /* N-S door: try N then S */
                if (y > 0 && !(hg_map_get_cell1(w, cidx - W_STRIDE) & KEEP_OPAQUE_BIT)) { cidx -= W_STRIDE; continue; }
                if (y + 1 < HG_MAP_DEPTH && !(hg_map_get_cell1(w, cidx + W_STRIDE) & KEEP_OPAQUE_BIT)) { cidx += W_STRIDE; continue; }
                return false;
            }
            if (aux == 13) { /* E-W door: try W then E */
                if (x > 0 && !(hg_map_get_cell1(w, cidx - 1) & KEEP_OPAQUE_BIT)) { cidx -= 1; continue; }
                if (x + 1 < HG_MAP_WIDTH && !(hg_map_get_cell1(w, cidx + 1) & KEEP_OPAQUE_BIT)) { cidx += 1; continue; }
                return false;
            }
            if (aux == 8  && y + 1 < HG_MAP_DEPTH) { cidx += W_STRIDE; continue; }
            if (aux == 9  && x > 0)                { cidx -= 1;        continue; }
            if (aux == 10 && y > 0)                { cidx -= W_STRIDE; continue; }
            if (aux == 11 && x + 1 < HG_MAP_WIDTH) { cidx += 1;        continue; }
        }
        *out_cidx = cidx;
        return true;
    }
    *out_cidx = start_cidx;
    return true;
}

/* Exact Amiga damage_fitness / punch_fitness / decr_fitness / handle_dead (Main.s:1207-1522)
 * raw_dmg is pre-physique raw hit value (unless raw_is_decr == true, where raw_dmg is passed directly to decr_fitness):
 *   - Monster melee: mdfn_modifier << 5
 *   - Fireball:      (density + 1) * 4000
 *   - Gun hit:       dmg_per_hit * anim_duration * 512
 */
static void damage_player_raw_ex(HG_MapWorld *w, int p_idx, uint32_t raw_dmg, bool is_melee,
                                 bool do_screen_flash, bool raw_is_decr, HG_ScrollyState *scrolly) {
    if (p_idx < 0 || p_idx >= 4) return;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead || p->window_type == 7) return;

    uint32_t d0 = raw_dmg;
    uint32_t scaled = 0;
    if (!raw_is_decr) {
        /* Exact Main.s:1418-1420 & 1432-1434: Psi-Amp Shield (spell_shield == 87) divides incoming damage by 8! */
        if (p->spell_shield == 87) d0 >>= 3;
        uint16_t pphys = p->physique ? p->physique : 100;
        scaled = d0 / (uint32_t)pphys;
        d0 = scaled * 100U;
    }

    /* Exact Main.s:1468: st.b fire_white(a0) — highlight damaged player figure in solid white in 3D viewports! */
    p->fire_white = 12; /* Keep active across all 4 viewports (including shooter's viewport after muzzle flash) */
    if (p->window_type == 4) {
        /* If caught resting (window 4), damage * 4 and wake up to 3D view (Main.s:1469-1474) */
        d0 <<= 2;
        p->window_type = 0;
    }

    /* Update map cell immediately so damaged player's white flash bit (+8 variant) is visible right away */
    if (p->cell_idx < HG_MAP_TOTAL_CELLS) {
        uint32_t pc1 = hg_map_get_cell1(w, p->cell_idx);
        pc1 &= ~KEEP_PERSON;
        uint32_t bcode = (uint32_t)(p->head_images + (p->direction & 3));
        uint32_t vcode = (uint32_t)p_idx + 8U;
        hg_map_set_cell1(w, p->cell_idx, pc1 | (bcode << 11) | KEEP_BLOCK_BIT | (vcode << 23));
    }

    uint32_t loss = d0 >> 1; /* Exact Main.s:1506 lsr.l #1,d0 in decr_fitness! */

    /* Exact Main.s:1475-1479 (verified in cd32_iso/Hired Guns +0x1c9de):
     * health bar starburst flashes proportional to HP loss ((d0 >> 9) + 1) */
    uint32_t fadd = (d0 >> 9) + 1U;
    uint32_t fnew = (uint32_t)p->fitness_flash_dur + fadd;
    p->fitness_flash_dur = (fnew > 255U) ? 255U : (uint8_t)fnew;

    if (is_melee) {
        uint16_t add_claws = (uint16_t)(scaled < 16 ? 16 : (scaled > 40 ? 40 : scaled));
        p->claw_xoff = (uint8_t)(hg_combat_next_rng(w) & 0x7FU);
        if (hg_combat_next_rng(w) & 1U) p->claw_count    = (uint16_t)(p->claw_count + add_claws);
        else                  p->bigclaw_count = (uint16_t)(p->bigclaw_count + add_claws);
        p->monster_attacking = 25;
    } else if (do_screen_flash) {
        /* Exact ItemUsage.s:932-933 / 1065-1066: white flash ONLY on gun/psi hit (not fireballs!) */
        p->fire_flash_col = 1;
        p->fire_flash_dur = 5;
    }

    /* Gendered / racial hurt grunt (Main.s:1487-1497) */
    int grunt_sfx = (p->race == 1 || p->race == 4) ? 11 : ((p->gender == 1) ? 7 : 10);
    int grunt_per = (p->race == 1 || p->race == 4) ? 128 : 262;
    hg_audio_play_sfx(HG_SFX_BANK_EXTRA, grunt_sfx, 2, 63, grunt_per, 1);

    bool died = (loss >= (uint32_t)p->fitness);
    if (!died) {
        p->fitness = (uint16_t)(p->fitness - (uint16_t)loss);
        if ((p->fitness / 655U) == 0) died = true; /* Exact Main.s:1515-1517 divu #655,d0 / beq .dead */
    }

    if (died) {
        if (p->old_fitness_band != 0 && !(hg_map_get_cell1(w, p->cell_idx) & KEEP_WATER_BIT)) {
            p->old_fitness_band = 0;
            hg_combat_push_party_mesg(w, 5 + p_idx * 4 + 0, scrolly);
        }
        p->fitness           = 0;
        p->dead              = true;
        p->window_type       = 5; /* MIA / R.I.P. screen */
        p->claw_count        = 0;
        p->bigclaw_count     = 0;
        p->fire_anim         = 0;
        p->fire_duration     = 0;
        p->fire_flash_dur    = 0;
        p->fitness_flash_dur = 0;
        p->fitness_flash_vis = false;
        p->monster_attacking = 0;

        /* Remove living mercenary head from map (Main.s:1230-1232) */
        uint32_t c1 = hg_map_get_cell1(w, p->cell_idx);
        c1 &= ~KEEP_PERSON;
        hg_map_set_cell1(w, p->cell_idx, c1);

        /* Place lootable skeleton_bob (aux 7) on solid floor cell with map_data2 aux_data = player_num (Main.s:1234-1284) */
        uint32_t skel_cidx = p->cell_idx;
        if (find_skeleton_cell(w, p->cell_idx, &skel_cidx)) {
            uint32_t sc1 = hg_map_get_cell1(w, skel_cidx);
            sc1 = (sc1 & ~KEEP_AUX) | (7U << 28) | KEEP_AUX_BIT;
            hg_map_set_cell1(w, skel_cidx, sc1);

            uint32_t sc2 = hg_map_get_cell2(w, skel_cidx);
            sc2 = (sc2 & ~KEEP_AUX_DATA) | ((uint32_t)p_idx << 12);
            hg_map_set_cell2(w, skel_cidx, sc2);
        }

        if (p->gender == 1) {
            hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 6, p_idx & 1, 63, 180, 0);
        } else {
            hg_audio_play_sfx(HG_SFX_BANK_EXTRA, 10, p_idx & 1, 63, 210, 0);
        }
        if (scrolly) {
            static uint8_t rip_msg[96];
            snprintf((char *)rip_msg, sizeof(rip_msg), "\x01%s HAS BEEN KILLED IN ACTION!   ", p->name);
            hg_scrolly_push_msg(scrolly, rip_msg);
        }
    }
}

static void damage_player_raw(HG_MapWorld *w, int p_idx, uint32_t raw_dmg, bool is_melee, bool do_screen_flash, HG_ScrollyState *scrolly) {
    damage_player_raw_ex(w, p_idx, raw_dmg, is_melee, do_screen_flash, false, scrolly);
}

void hg_combat_damage_player(HG_MapWorld *w, int p_idx, uint32_t raw_dmg, bool is_melee,
                             bool do_screen_flash, bool raw_is_decr, HG_ScrollyState *scrolly) {
    damage_player_raw_ex(w, p_idx, raw_dmg, is_melee, do_screen_flash, raw_is_decr, scrolly);
}

static bool damage_monster_ex(HG_MapWorld *w, int m_idx, uint32_t raw_dmg, bool raw_is_decr, int attacker_p_idx) {
    if (m_idx < 0 || m_idx >= HG_MAX_MONSTERS || !w->monsters[m_idx].active) return false;
    HG_Monster *m = &w->monsters[m_idx];
    if (m->dying_ticks > 0) return false;
    const uint8_t *md = hg_combat_get_mdfn(w, m->mdfn_idx);
    uint16_t phys = md ? hg_be16(md + 0) : 100;
    if (phys < 10) phys = 10;

    /* Exact MonsterMovement.s damage_monster_fitness: (raw_dmg / mdfn_physique) * 100 (or direct decr_monster_fitness) */
    uint32_t hp_loss = raw_is_decr ? raw_dmg : ((raw_dmg / (uint32_t)phys) * 100U);

    /* Set 50Hz white hit-flash countdown (32 ticks = 640ms; 45 ticks = 900ms if currently inside an explosion cell) */
    bool in_expl = (m->cell_idx < HG_MAP_TOTAL_CELLS && (hg_map_get_cell1(w, m->cell_idx) & KEEP_EXPLOSION_BIT) != 0);
    uint8_t flash_ticks = in_expl ? 45 : 32;
    if (m->white_flash < flash_ticks) m->white_flash = flash_ticks;

    if (hp_loss >= (uint32_t)m->fitness) {
        /* Monster Death (MonsterMovement.s:1054-1089):
         * Award XP & play death SFX immediately, and hold monster in pure bright white highlight for 15 ticks (300ms)
         * before collapsing into a corpse so even 1-shot kills on weak monsters clearly highlight white first! */
        if (attacker_p_idx >= 0 && attacker_p_idx < 4) {
            uint32_t xp = (uint32_t)w->players[attacker_p_idx].experience + (uint32_t)(phys / 10);
            w->players[attacker_p_idx].experience = (xp > 60000) ? 60000 : (uint16_t)xp;
        }
        if (md && hg_be16(md + 14) > 0) {
            hg_combat_play_cell_sfx(w, m->cell_idx, HG_SFX_BANK_EXTRA, hg_be16(md + 14), 2, hg_be16(md + 16), 1);
        }
        m->fitness     = 0;
        m->dying_ticks = 15;
        m->white_flash = 15;
        hg_combat_put_monster_in_map(w, m);
        return true;
    } else {
        m->fitness = (uint16_t)(m->fitness - (uint16_t)hp_loss);
        hg_combat_put_monster_in_map(w, m);
        /* Exact MonsterMovement.s:1092-1099: stun monster on hit if mdfn_stunned (md[21]) != 0 */
        if (md && md[21] != 0) {
            uint32_t st = hp_loss / 5000U;
            if (st > 127U) st = 127U;
            m->stun_cnt = (uint8_t)st;
        }
        return false;
    }
}

bool hg_combat_damage_monster_internal(HG_MapWorld *w, int m_idx, uint32_t raw_dmg, int attacker_p_idx) {
    return damage_monster_ex(w, m_idx, raw_dmg, false, attacker_p_idx);
}

bool hg_combat_damage_monster_at(HG_MapWorld *w, uint32_t cidx, uint32_t raw_dmg, bool raw_is_decr, int attacker_p_idx) {
    int mid = hg_combat_find_monster_at_cell(w, cidx);
    if (mid < 0) return false;
    return damage_monster_ex(w, mid, raw_dmg, raw_is_decr, attacker_p_idx);
}

/* Helper: find active sentry gun at cell_idx (or -1) (find_sentries_owner in Main.s:3162-3183) */
int hg_combat_find_sentry_at_cell(const HG_MapWorld *w, uint32_t cidx) {
    if (!w || cidx >= HG_MAP_TOTAL_CELLS) return -1;
    uint32_t c1 = hg_map_get_cell1(w, cidx);
    if (c1 & KEEP_BLOCK_BIT) {
        uint8_t blk = (uint8_t)((c1 >> 11) & 0x3FU);
        if (blk >= 24 && blk <= 27) {
            int s_idx = (int)((c1 >> 23) & 0xFU);
            if (s_idx >= 0 && s_idx < HG_MAX_SENTRIES && w->sentries[s_idx].active) {
                return s_idx;
            }
        }
    }
    for (int i = 0; i < HG_MAX_SENTRIES; i++) {
        if (w->sentries[i].active && w->sentries[i].cell_idx == cidx) return i;
    }
    return -1;
}

/* Exact put_sentry_in_map (Main.s:3205-3236): write Block 24..27 + slot variant (0..15) + white flash bit (16<<23) */
void hg_combat_put_sentry_in_map(HG_MapWorld *w, int s_idx) {
    if (!w || s_idx < 0 || s_idx >= HG_MAX_SENTRIES || !w->sentries[s_idx].active) return;
    const HG_Sentry *s = &w->sentries[s_idx];
    if (s->cell_idx >= HG_MAP_TOTAL_CELLS) return;
    uint32_t c1 = hg_map_get_cell1(w, s->cell_idx);
    c1 &= ~KEEP_PERSON;
    uint32_t blk = 24U + (uint32_t)(s->dir & 3U);
    uint32_t var = (uint32_t)(s_idx & 0xF) | (s->white ? 16U : 0U);
    c1 |= (blk << 11) | KEEP_BLOCK_BIT | (var << 23);
    hg_map_set_cell1(w, s->cell_idx, c1);
}

/* Exact damage_sentry_fitness / decr_sentry_fitness (Main.s:3481-3511) */
bool hg_combat_damage_sentry_internal(HG_MapWorld *w, int s_idx, uint32_t raw_dmg, bool raw_is_decr) {
    if (!w || s_idx < 0 || s_idx >= HG_MAX_SENTRIES || !w->sentries[s_idx].active) return false;
    HG_Sentry *s = &w->sentries[s_idx];
    uint16_t phys = s->physique ? s->physique : 500;
    uint32_t hp_loss = raw_is_decr ? raw_dmg : ((raw_dmg / (uint32_t)phys) * 100U);

    bool in_expl = (s->cell_idx < HG_MAP_TOTAL_CELLS && (hg_map_get_cell1(w, s->cell_idx) & KEEP_EXPLOSION_BIT) != 0);
    uint8_t flash_ticks = in_expl ? 36 : 26;
    if (s->white < flash_ticks) s->white = flash_ticks;
    hg_combat_put_sentry_in_map(w, s_idx);

    if (hp_loss >= (uint32_t)s->fitness) {
        uint32_t c1 = hg_map_get_cell1(w, s->cell_idx);
        hg_map_set_cell1(w, s->cell_idx, c1 & ~KEEP_PERSON);
        s->active  = false;
        s->fitness = 0;
        return true;
    } else {
        s->fitness = (uint16_t)(s->fitness - (uint16_t)hp_loss);
        return false;
    }
}

bool hg_combat_damage_sentry_at(HG_MapWorld *w, uint32_t cidx, uint32_t raw_dmg, bool raw_is_decr) {
    int sid = hg_combat_find_sentry_at_cell(w, cidx);
    if (sid < 0) return false;
    return hg_combat_damage_sentry_internal(w, sid, raw_dmg, raw_is_decr);
}

/* Exact Main.s:3870-3963 test_mine & trigger_mine: check if cell has an armed mine (CAT_ARMED_MINE == 13) */
void hg_combat_test_mine(HG_MapWorld *w, int p_idx, HG_ScrollyState *scrolly) {
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead || p->window_type == 7) return;
    uint32_t cidx = p->cell_idx;
    uint32_t c1 = hg_map_get_cell1(w, cidx);
    if (!(c1 & KEEP_AUX_BIT)) return;
    uint8_t aux = (uint8_t)((c1 >> 28) & 0xFU);
    if (aux < 2 || aux > 6) return;
    uint32_t c3 = hg_map_get_cell3(w, cidx);
    uint8_t item_id = (uint8_t)(c3 & 0xFFU);
    if (item_id == 0 || (size_t)item_id * 286 > w->items_table_sz) return;
    const uint8_t *item = w->items_table + (size_t)(item_id - 1) * 286;
    if (item[254] != 13) return; /* CAT_ARMED_MINE == 13 */

    /* Clear armed mine from floor and detonate directional fireballs! */
    hg_map_set_cell1(w, cidx, c1 & ~KEEP_AUX);
    hg_map_set_cell3(w, cidx, c3 & ~0x00FFFFFFU);
    static const int8_t k_mine_dirs[6] = {0, 2, 1, 3, 5, 4};
    for (int f = 0; f < 6; f++) {
        uint8_t fd = item[274 + f];
        if (fd > 0) {
            hg_combat_spawn_explosion(w, cidx, k_mine_dirs[f], 1, (int8_t)(fd - 1), 1, -1, scrolly);
        }
    }
    hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_FAST, 7, 0, 550, 0);
    w->shake_power = 17; /* Exact Main.s:3938: move.b #17,shake_power(a5) */
    w->shake_y     = 0;
    uint32_t mine_dmg = (uint32_t)hg_be16(item + 280) << 11;
    if (mine_dmg > 0) {
        damage_player_raw(w, p_idx, mine_dmg, false, false, scrolly);
        p->fire_flash_col = 9;
        p->fire_flash_dur = 15;
    }
}

static void apply_explosion_hit(HG_MapWorld *w, uint32_t cidx, int density, HG_ScrollyState *scrolly) {
    if (cidx >= HG_MAP_TOTAL_CELLS) return;
    int pid = hg_combat_find_player_at_cell_alive(w, cidx);
    if (pid >= 0) {
        /* Exact Main.s:2778-2795: Fireball damage = (density + 1) * 4000;
         * FireShield (spell_shield == 86) divides damage by 8 (lsr.l #3, d0);
         * damages BOTH player fitness (damage_fitness) AND carried items (damage_inventory)! */
        uint32_t d0 = (uint32_t)(density + 1) * 4000U;
        if (w->players[pid].spell_shield == 86) {
            d0 >>= 3;
        }
        damage_player_raw(w, pid, d0, false, false, scrolly);
        hg_combat_damage_inventory(w, pid, d0);
    }
    int mid = hg_combat_find_monster_at_cell(w, cidx);
    if (mid >= 0) {
        /* Exact Main.s:2823-2829: raw_dmg = (density + 1) * 7000 -> damage_monster_fitness! */
        hg_combat_damage_monster_internal(w, mid, (uint32_t)(density + 1) * 7000U, -1);
    }
    int sid = hg_combat_find_sentry_at_cell(w, cidx);
    if (sid >= 0) {
        /* Exact Main.s:2798-2816: raw_dmg = (density + 1) * 5500 -> damage_sentry_fitness! */
        hg_combat_damage_sentry_internal(w, sid, (uint32_t)(density + 1) * 5500U, false);
    }
    uint32_t c1 = hg_map_get_cell1(w, cidx);
    if ((c1 & KEEP_AUX) == KEEP_AUX_BIT && w->style_num != 4) {
        hg_combat_hatch_egg(w, cidx, true);
    } else if (c1 & KEEP_AUX_BIT) {
        /* Exact Main.s:2748-2765 (fball_hits -> trigger_mine): if fireball enters a cell containing an armed mine, detonate it! */
        uint8_t aux = (uint8_t)((c1 >> 28) & 0xFU);
        if (aux >= 2 && aux <= 6 && w->items_table) {
            uint32_t c3 = hg_map_get_cell3(w, cidx);
            uint8_t item_id = (uint8_t)(c3 & 0xFFU);
            if (item_id > 0 && (size_t)item_id * 286 <= w->items_table_sz) {
                const uint8_t *item = w->items_table + (size_t)(item_id - 1) * 286;
                if (item[254] == 13) { /* CAT_ARMED_MINE == 13 */
                    hg_map_set_cell1(w, cidx, c1 & ~KEEP_AUX);
                    hg_map_set_cell3(w, cidx, c3 & ~0x00FFFFFFU);
                    static const int8_t k_mine_dirs[6] = {0, 2, 1, 3, 5, 4};
                    for (int f = 0; f < 6; f++) {
                        uint8_t fd = item[274 + f];
                        if (fd > 0) {
                            hg_combat_spawn_explosion(w, cidx, k_mine_dirs[f], 1, (int8_t)(fd - 1), 1, -1, scrolly);
                        }
                    }
                    hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_FAST, 7, 0, 550, 0);
                    w->shake_power = 17;
                    w->shake_y     = 0;
                }
            }
        }
    }
}

void hg_combat_spawn_explosion(HG_MapWorld *w, uint32_t cidx, int8_t dir, uint8_t speed,
                               int8_t density, uint8_t decay, int8_t flameback, HG_ScrollyState *scrolly) {
    if (!w || cidx >= HG_MAP_TOTAL_CELLS) return;
    int slot = -1;
    for (int i = 0; i < HG_MAX_EXPLOSIONS; i++) {
        if (!w->explosions[i].active) { slot = i; break; }
    }
    if (slot < 0) return;

    if (density < 0) density = 0;
    if (density > 3) density = 3;

    HG_Explosion *e = &w->explosions[slot];
    e->active    = true;
    e->cell_idx  = cidx;
    e->dir       = dir;
    e->speed     = speed;
    e->count     = 0;
    e->density   = density;
    e->decay     = decay;
    e->flameback = flameback;

    uint32_t c1 = hg_map_get_cell1(w, cidx);
    c1 = (c1 & ~KEEP_EXPLOSION) | ((uint32_t)density << 21) | KEEP_EXPLOSION_BIT;
    hg_map_set_cell1(w, cidx, c1);

    if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 26)) {
        hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_EXTRA, 26, 2, 256 + density * 20, 1);
    } else {
        hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_FAST,  7,  0, 550, 0);
    }
    apply_explosion_hit(w, cidx, density, scrolly);
}

bool hg_combat_step_cell_dir(uint32_t cidx, int8_t dir, uint32_t *out_idx) {
    int x, y, z;
    hg_combat_cell_to_xyz(cidx, &x, &y, &z);
    if (dir == 0) y--;
    else if (dir == 1) x++;
    else if (dir == 2) y++;
    else if (dir == 3) x--;
    else if (dir == 4) z--;
    else if (dir == 5) z++;
    else return false;
    if (x < 0 || x >= HG_MAP_WIDTH || y < 0 || y >= HG_MAP_DEPTH || z < 0 || z >= HG_MAP_HEIGHT) return false;
    *out_idx = (uint32_t)z * A_STRIDE + (uint32_t)y * W_STRIDE + (uint32_t)x;
    return true;
}

void hg_combat_tick_explosions(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1) return;
    for (int i = 0; i < HG_MAX_EXPLOSIONS; i++) {
        HG_Explosion *e = &w->explosions[i];
        if (!e->active) continue;

        if (e->count < e->speed) {
            e->count++;
            continue;
        }
        e->count = 0;

        /* Clear old cell explosion bits */
        uint32_t old_c1 = hg_map_get_cell1(w, e->cell_idx);
        hg_map_set_cell1(w, e->cell_idx, old_c1 & ~KEEP_EXPLOSION);

        uint32_t next_idx = e->cell_idx;
        bool blocked = (e->dir < 0) || !hg_combat_step_cell_dir(e->cell_idx, e->dir, &next_idx);
        if (!blocked) {
            uint32_t cur_c1 = hg_map_get_cell1(w, e->cell_idx);
            uint32_t nc1 = hg_map_get_cell1(w, next_idx);
            uint8_t blk = (uint8_t)((nc1 >> 11) & 0x3FU);
            /* Exact Main.s:2479-2650 fireball collision rules:
             *   - Down (dir == 4) is blocked if current cell has KEEP_FLOOR_BIT
             *   - Up   (dir == 5) is blocked if target cell above has KEEP_FLOOR_BIT
             *   - Any direction is blocked by KEEP_OPAQUE_BIT, trees (blk==4 when style!=0 && style!=2), or stairs/doors (blk 16..21)
             *   - Monsters (8..15) and players (32..47) do NOT block fireballs; the fireball enters their cell and fball_hits damages them! */
            if (e->dir == 4 && (cur_c1 & KEEP_FLOOR_BIT)) blocked = true;
            else if (e->dir == 5 && (nc1 & KEEP_FLOOR_BIT)) blocked = true;
            else if (nc1 & KEEP_OPAQUE_BIT) blocked = true;
            else if (nc1 & KEEP_BLOCK_BIT) {
                if (blk == 4 && w->style_num != 0 && w->style_num != 2) blocked = true;
                else if (blk >= 16 && blk <= 21) blocked = true;
            }
        }

        if (blocked) {
            if (e->decay == 2) {
                /* Exact Main.s:2681-2684 EXPL_VANISH: play explosion SFX & kill fireball */
                if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 26)) {
                    hg_combat_play_cell_sfx(w, e->cell_idx, HG_SFX_BANK_EXTRA, 26, 2, 256 + e->density * 20, 1);
                } else {
                    hg_combat_play_cell_sfx(w, e->cell_idx, HG_SFX_BANK_FAST,  7,  0, 550, 0);
                }
                e->active = false;
                continue;
            }
            if (e->decay == 1) {
                e->density--;
                if (e->density < 0) {
                    e->active = false;
                    continue;
                }
                if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 26)) {
                    hg_combat_play_cell_sfx(w, e->cell_idx, HG_SFX_BANK_EXTRA, 26, 2, 256 + e->density * 20, 1);
                } else {
                    hg_combat_play_cell_sfx(w, e->cell_idx, HG_SFX_BANK_FAST,  7,  0, 550, 0);
                }
            }
            /* Pick random bounce direction avoiding flameback (when decay != 0 / EXPL_NO_DECAY) */
            int8_t nd = (int8_t)(hg_combat_next_rng(w) % 6U);
            if (e->decay != 0 && e->flameback >= 0 && nd == e->flameback) {
                nd = (int8_t)((nd + 1) % 6);
            }
            e->dir = nd;
            apply_explosion_hit(w, e->cell_idx, e->density, scrolly);
        } else {
            e->cell_idx = next_idx;
            apply_explosion_hit(w, e->cell_idx, e->density, scrolly);
        }

        uint32_t c1 = hg_map_get_cell1(w, e->cell_idx);
        c1 = (c1 & ~KEEP_EXPLOSION) | ((uint32_t)e->density << 21) | KEEP_EXPLOSION_BIT;
        hg_map_set_cell1(w, e->cell_idx, c1);
    }
}

/* Exact put_grenade_in_map (Main.s:3833-3860): write Block 22 (explosive) or Block 23 (stun) + height variant (0..31) */
static void put_grenade_in_map(HG_MapWorld *w, const HG_Grenade *g) {
    if (!w || !g || !g->active || g->cell_idx >= HG_MAP_TOTAL_CELLS) return;
    uint32_t c1 = hg_map_get_cell1(w, g->cell_idx);
    c1 &= ~(KEEP_BLOCK | KEEP_VARIANT);
    uint32_t var = (uint32_t)(g->height & 0x1F) << 23;
    uint32_t blk = (g->type != 0) ? 23U : 22U;
    c1 |= (blk << 11) | KEEP_BLOCK_BIT | var;
    hg_map_set_cell1(w, g->cell_idx, c1);
}

/* Exact add_grenade (Main.s:3048-3100): spawn in-flight 3D grenade projectile */
bool hg_combat_add_grenade(HG_MapWorld *w, int p_idx, uint32_t target_cell,
                        const uint8_t *g_item, int16_t xvel, int16_t yvel, int16_t height) {
    if (!w || !g_item || target_cell >= HG_MAP_TOTAL_CELLS) return false;
    uint32_t c1 = hg_map_get_cell1(w, target_cell);
    uint32_t bbits = c1 & KEEP_BLOCK;
    if (bbits == ((22U << 11) | KEEP_BLOCK_BIT) || bbits == ((23U << 11) | KEEP_BLOCK_BIT)) {
        return false; /* Cell already contains an in-flight grenade */
    }
    int slot = -1;
    for (int i = 0; i < HG_MAX_GRENADES; i++) {
        if (!w->grenades[i].active) { slot = i; break; }
    }
    if (slot < 0) return false;

    HG_Grenade *g = &w->grenades[slot];
    memset(g, 0, sizeof(*g));
    g->active   = true;
    g->cell_idx = target_cell;
    g->dir      = w->players[p_idx].direction & 3U;
    g->type     = g_item[282]; /* itemgrenade_type: 0=explosive, 1=stun */
    g->xvel     = xvel;
    g->yvel     = yvel;
    g->height   = height;
    g->radius   = hg_be16(g_item + 280);
    memcpy(g->fire, g_item + 274, 6);
    g->owner    = (uint8_t)p_idx;

    /* Exact Main.s:3083-3089: only write Block 22/23 if cell is not already occupied by a block/wall;
     * if occupied, skipping put_grenade_in_map causes move_grenades to immediately detonate on the next tick! */
    if (!(c1 & (KEEP_BLOCK_BIT | KEEP_OPAQUE_BIT))) {
        put_grenade_in_map(w, g);
    }
    return true;
}

/* Exact grenade detonation (.explosion in Main.s:3628-3805) */
static void detonate_grenade(HG_MapWorld *w, HG_Grenade *g, uint32_t cidx, HG_ScrollyState *scrolly) {
    if (!w || !g || cidx >= HG_MAP_TOTAL_CELLS) return;

    /* 1. Spawn directional fireballs from gr_firenorth..gr_fireup with EXPL_VANISH (decay=2) (Main.s:3632-3639, 3967-4006)
     *    Note: itemgrenade_fire* at +274..+279 are stored as: 0=North(0), 1=East(1), 2=South(2), 3=West(3), 4=Down(4), 5=Up(5) */
    for (int f = 0; f < 6; f++) {
        uint8_t fd = g->fire[f];
        if (fd > 0) {
            hg_combat_spawn_explosion(w, cidx, (int8_t)f, 1, (int8_t)(fd - 1), 2, -1, scrolly);
        }
    }

    int gx, gy, gz;
    hg_combat_cell_to_xyz(cidx, &gx, &gy, &gz);

    if (g->type != 0) {
        /* Stun grenade (Main.s:3637-3653): spawns directional EXPL_VANISH fireballs above, plays explosion #7, sets shake_power = 20! */
        hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_FAST, 7, 0, 550, 0);
        w->shake_power = 20;
        w->shake_y     = 0;
    } else {
        /* Explosive grenade 27-cell 3D volumetric shrapnel blast (Main.s:3655-3805):
         *   sets shake_power = 17 (Main.s:3656)!
         *   center: 240,000 | 6 cardinal (N/S/E/W/Up/Down): 160,000 | 12 2D/3D edges: 100,000 | 8 3D corners: 60,000
         *   wound_monster multiplies d3 by 2 (lsl.l #1, d0); wound_player divides d3 by 2 (lsr.l #1, d0)! */
        w->shake_power = 17;
        w->shake_y     = 0;
        static const uint32_t k_dist_dmg[4] = {240000U, 160000U, 100000U, 60000U};
        for (int dz = -1; dz <= 1; dz++) {
            int nz = gz + dz;
            if (nz < 0 || nz >= HG_MAP_HEIGHT) continue;
            for (int dy = -1; dy <= 1; dy++) {
                int ny = gy + dy;
                if (ny < 0 || ny >= HG_MAP_DEPTH) continue;
                for (int dx = -1; dx <= 1; dx++) {
                    int nx = gx + dx;
                    if (nx < 0 || nx >= HG_MAP_WIDTH) continue;
                    int manhattan = abs(dx) + abs(dy) + abs(dz);
                    uint32_t d3 = k_dist_dmg[manhattan];
                    uint32_t c = (uint32_t)nz * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx;
                    int mid = hg_combat_find_monster_at_cell(w, c);
                    if (mid >= 0) {
                        hg_combat_damage_monster_internal(w, mid, d3 << 1, (int)g->owner);
                    }
                    int sid = hg_combat_find_sentry_at_cell(w, c);
                    if (sid >= 0) {
                        hg_combat_damage_sentry_internal(w, sid, d3 << 1, false);
                    }
                    int pid = hg_combat_find_player_at_cell_alive(w, c);
                    if (pid >= 0) {
                        damage_player_raw(w, pid, d3 >> 1, false, true, scrolly);
                    }
                }
            }
        }
        hg_combat_play_cell_sfx(w, cidx, HG_SFX_BANK_FAST, 7, 1, 550, 0);
    }
    g->active = false;
}

/* Exact move_grenades (Main.s:3520-3624): runs every 10 PAL ticks inside move_fireballs */
void hg_combat_tick_grenades(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1) return;
    static const int8_t k_dx[4] = { 0, +1,  0, -1};
    static const int8_t k_dy[4] = {-1,  0, +1,  0};

    for (int i = 0; i < HG_MAX_GRENADES; i++) {
        HG_Grenade *g = &w->grenades[i];
        if (!g->active) continue;

        uint32_t c1 = hg_map_get_cell1(w, g->cell_idx);
        uint32_t expected_blk = ((g->type != 0) ? 23U : 22U) << 11;
        if ((c1 & KEEP_BLOCK) != (expected_blk | KEEP_BLOCK_BIT)) {
            /* Overwritten by monster/player or spawned directly on an occupied cell -> detonate! */
            detonate_grenade(w, g, g->cell_idx, scrolly);
            continue;
        }

        /* Remove grenade block from current cell (Main.s:3541) */
        c1 &= ~(KEEP_BLOCK | KEEP_OPAQUE_BIT | KEEP_VARIANT);
        hg_map_set_cell1(w, g->cell_idx, c1);

        int gx, gy, gz;
        hg_combat_cell_to_xyz(g->cell_idx, &gx, &gy, &gz);
        int dx = 0, dy = 0, dz = 0;

        if (g->xvel != 0) {
            uint8_t d = g->dir & 3U;
            dx = k_dx[d];
            dy = k_dy[d];
            g->xvel--;
        }

        /* .retest_height (Main.s:3567-3573): check if grenade fell below floor level of current cell */
        bool hit_floor = false;
        while (g->height < 0) {
            if ((c1 & KEEP_FLOOR_BIT) != 0 || (gz + dz) <= 0) {
                hit_floor = true;
                break;
            }
            dz--;
            g->height = (int16_t)(g->height + 32);
        }
        if (hit_floor) {
            detonate_grenade(w, g, g->cell_idx, scrolly);
            continue;
        }

        int nx = gx + dx, ny = gy + dy, nz = gz + dz;
        if (nx < 0 || nx >= HG_MAP_WIDTH || ny < 0 || ny >= HG_MAP_DEPTH || nz < 0 || nz >= HG_MAP_HEIGHT) {
            detonate_grenade(w, g, g->cell_idx, scrolly);
            continue;
        }

        uint32_t dst_idx = (uint32_t)nz * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx;
        uint32_t d2 = hg_map_get_cell1(w, dst_idx);
        if (d2 & KEEP_OPAQUE_BIT) {
            /* Hit opaque wall -> detonate in current cell before entering wall (Main.s:3576-3577) */
            detonate_grenade(w, g, g->cell_idx, scrolly);
            continue;
        }
        if (d2 & KEEP_BLOCK_BIT) {
            uint8_t dblk = (uint8_t)((d2 >> 11) & 0x3FU);
            if (dblk >= 16 && dblk <= 21) {
                /* Hit stairs down or closed door -> detonate in current cell (Main.s:3579-3582) */
                detonate_grenade(w, g, g->cell_idx, scrolly);
                continue;
            }
        }

        /* Advance grenade to dst_idx (Main.s:3585-3589) */
        g->cell_idx = dst_idx;
        if ((d2 & KEEP_BLOCK) != 0) {
            /* Hit monster, player, pushable block, or sentry in dst_idx -> detonate on dst_idx! */
            detonate_grenade(w, g, g->cell_idx, scrolly);
            continue;
        }

        /* Low-flying grenade hitting a closed monster egg destroys/opens the egg and detonates (Main.s:3591-3607) */
        if (w->style_num != 4 && (g->height & 31) <= 16) {
            if ((d2 & KEEP_AUX) == KEEP_AUX_BIT) {
                hg_map_set_cell1(w, g->cell_idx, (d2 & ~KEEP_AUX) | (1U << 28) | KEEP_AUX_BIT);
                detonate_grenade(w, g, g->cell_idx, scrolly);
                continue;
            }
        }

        put_grenade_in_map(w, g);

        /* Vertical gravity step (Main.s:3612-3620: -1000 is flat trajectory for Grenade Launcher) */
        if (g->yvel != -1000) {
            g->height = (int16_t)(g->height + g->yvel);
            g->yvel   = (int16_t)(g->yvel - 8);
            if (g->yvel < -16) g->yvel = -16;
        }
    }
}

/* Exact throw_g / throw_g1..4 (Controls&Movement.s:4627-4714) */
bool hg_combat_throw_grenade(HG_MapWorld *w, int p_idx, int dist_idx, HG_ScrollyState *scrolly) {
    (void)scrolly;
    if (!w || p_idx < 0 || p_idx >= 4 || !w->items_table) return false;
    HG_PlayerState *p = &w->players[p_idx];
    if (p->dead || p->window_type != 0 || p->using_item == 0) return false;
    if ((size_t)p->using_item * 286 > w->items_table_sz) return false;

    const uint8_t *item = w->items_table + (size_t)(p->using_item - 1) * 286;
    if (item[254] != 21) return false; /* Must be CAT_GRENADE (21) */

    if (dist_idx >= 0 && dist_idx <= 3) {
        p->throw_grenade = (int16_t)dist_idx;
    }
    int d3 = p->throw_grenade;
    if (d3 < 0 || d3 > 3) d3 = 3;

    /* Initial cell is 1 step ahead in facing direction unless that cell is an opaque wall (Controls&Movement.s:4634-4655) */
    uint32_t target_cell = p->cell_idx;
    uint32_t ahead;
    if (hg_combat_step_cell_dir(p->cell_idx, (int8_t)(p->direction & 3), &ahead)) {
        if (!(hg_map_get_cell1(w, ahead) & KEEP_OPAQUE_BIT)) {
            target_cell = ahead;
        }
    }

    static const int16_t k_throw_yvel[4] = {-5, -20, -16, -9};
    int16_t xvel   = (int16_t)d3;
    int16_t yvel   = k_throw_yvel[d3];
    int16_t height = 25;

    if (!hg_combat_add_grenade(w, p_idx, target_cell, item, xvel, yvel, height)) {
        return false;
    }

    /* Decrement stack count in using_ammo; only clear item when ammo reaches 0 (Controls&Movement.s:4690-4694) */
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

void hg_combat_tick_white_flash(HG_MapWorld *w) {
    if (!w || !w->map_data1) return;
    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        HG_Monster *m = &w->monsters[i];
        if (!m->active) continue;
        if (m->dying_ticks > 0) {
            m->dying_ticks--;
            if (m->dying_ticks == 0 || hg_combat_find_player_at_cell_alive(w, m->cell_idx) >= 0) {
                finalize_monster_death(w, m);
            } else {
                m->white_flash = m->dying_ticks;
                hg_combat_put_monster_in_map(w, m);
            }
            continue;
        }
        if (m->white_flash > 0) {
            m->white_flash--;
            hg_combat_put_monster_in_map(w, m);
        }
    }
    for (int i = 0; i < HG_MAX_SENTRIES; i++) {
        HG_Sentry *s = &w->sentries[i];
        if (!s->active) continue;
        if (s->white > 0) {
            s->white--;
            hg_combat_put_sentry_in_map(w, i);
        }
    }
}

void hg_combat_tick_monsters(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1 || !w->monsters_defns) return;

    static const int8_t k_dx[4] = { 0, +1,  0, -1};
    static const int8_t k_dy[4] = {-1,  0, +1,  0};

    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        HG_Monster *m = &w->monsters[i];
        if (!m->active) continue;
        if (m->dying_ticks > 0) {
            hg_combat_put_monster_in_map(w, m);
            continue;
        }

        hg_combat_put_monster_in_map(w, m);

        const uint8_t *md = hg_combat_get_mdfn(w, m->mdfn_idx);
        if (!md) continue;

        if (m->stun_cnt > 0) { m->stun_cnt--; continue; }

        int8_t mdfn_spd = (int8_t)md[4];
        if (mdfn_spd >= 0) {
            if (m->speed_cnt > 0) { m->speed_cnt--; continue; }
            m->speed_cnt = mdfn_spd;
        }

        /* 1. Find closest alive player within dx^2 + dy^2 + (4*dz)^2 < 100 */
        int best_p = -1, best_d2 = 100;
        for (int p = 0; p < 4; p++) {
            if (w->players[p].dead || w->players[p].window_type == 7) continue;
            int dx = (int)w->players[p].xpos  - (int)m->xpos;
            int dy = (int)w->players[p].ypos  - (int)m->ypos;
            int dz = ((int)w->players[p].floor - (int)m->floor) * 4;
            int d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < best_d2) { best_d2 = d2; best_p = p; }
        }
        if (best_p < 0) continue;

        /* 2. Ranged fireball attack check (exact MonsterMovement.s:259-273, 845-933):
         *    Walking monsters (mdfn_spd >= 0) skip fireball scan when adjacent (best_d2 <= 1) to attack hand-to-hand!
         *    Line-of-sight scan checks mdfn_maxdist + 1 cells (dbf d2,.loop) and sees through trees (in styles 0 & 2),
         *    repulsion fields (blk 5), and lift hydraulics (blk 7)! */
        uint8_t fb_dens = md[5];
        if (fb_dens > 0 && (mdfn_spd < 0 || best_d2 > 1)) {
            uint8_t maxd = md[7];
            uint32_t cur = m->cell_idx;
            bool fired = false;
            for (int step = 0; step <= (int)maxd; step++) {
                uint32_t nxt;
                if (!hg_combat_step_cell_dir(cur, (int8_t)m->dir, &nxt)) break;
                cur = nxt;
                uint32_t nc1 = hg_map_get_cell1(w, cur);
                if (nc1 == KEEP_OPAQUE_BIT) break;
                if (nc1 & KEEP_BLOCK_BIT) {
                    uint8_t nblk = (uint8_t)((nc1 >> 11) & 0x3FU);
                    if (nblk > 31 || (nblk >= 24 && nblk <= 27)) {
                        uint32_t launch_cell = m->cell_idx;
                        hg_combat_step_cell_dir(m->cell_idx, (int8_t)m->dir, &launch_cell);
                        if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 8)) {
                            hg_combat_play_cell_sfx(w, m->cell_idx, HG_SFX_BANK_EXTRA, 8, 1, 95, 0);
                        } else {
                            hg_combat_play_cell_sfx(w, m->cell_idx, HG_SFX_BANK_FAST,  1, 1, 340, 0);
                        }
                        hg_combat_spawn_explosion(w, launch_cell, (int8_t)m->dir,
                                                  md[18],
                                                  (int8_t)(fb_dens - 1), md[19],
                                                  (int8_t)((m->dir + 2) & 3), scrolly);
                        fired = true;
                        break;
                    }
                    if (nblk == 4 && (w->style_num == 0 || w->style_num == 2)) continue;
                    if (nblk == 5 || nblk == 7) continue;
                    break;
                }
            }
            if (fired) continue;
        }

        if (mdfn_spd < 0) {
            /* Stationary turret: slowly rotate toward player */
            int dx = (int)w->players[best_p].xpos - (int)m->xpos;
            int dy = (int)w->players[best_p].ypos - (int)m->ypos;
            uint8_t want_dir = (abs(dx) >= abs(dy)) ? ((dx > 0) ? 1 : 3) : ((dy > 0) ? 2 : 0);
            if (m->dir != want_dir) {
                m->dir = want_dir;
                hg_combat_put_monster_in_map(w, m);
            }
            continue;
        }

        /* 3. Choose direction toward (or away if fitness < bravery) target player */
        uint16_t bravery = hg_be16(md + 12);
        bool flee = (m->fitness < bravery);
        int dx = (int)w->players[best_p].xpos - (int)m->xpos;
        int dy = (int)w->players[best_p].ypos - (int)m->ypos;
        if (flee) { dx = -dx; dy = -dy; }

        uint8_t pref[4];
        if (abs(dx) >= abs(dy)) {
            pref[0] = (dx >= 0) ? 1 : 3;
            pref[1] = (dy >= 0) ? 2 : 0;
            pref[2] = (uint8_t)((pref[1] + 2) & 3);
            pref[3] = (uint8_t)((pref[0] + 2) & 3);
        } else {
            pref[0] = (dy >= 0) ? 2 : 0;
            pref[1] = (dx >= 0) ? 1 : 3;
            pref[2] = (uint8_t)((pref[1] + 2) & 3);
            pref[3] = (uint8_t)((pref[0] + 2) & 3);
        }

        /* Check if target player is immediately in front -> Melee Claw Attack! */
        int fx = (int)m->xpos + k_dx[m->dir];
        int fy = (int)m->ypos + k_dy[m->dir];
        if (fx >= 0 && fx < HG_MAP_WIDTH && fy >= 0 && fy < HG_MAP_DEPTH) {
            uint32_t fidx = (uint32_t)m->floor * A_STRIDE + (uint32_t)fy * W_STRIDE + (uint32_t)fx;
            int hit_p = hg_combat_find_player_at_cell_alive(w, fidx);
            if (hit_p >= 0 && !flee) {
                uint16_t mod = hg_be16(md + 2);
                uint16_t eff = hg_be16(md + 14);
                uint16_t per = hg_be16(md + 16);
                if (eff > 0) {
                    hg_combat_play_cell_sfx(w, m->cell_idx, HG_SFX_BANK_EXTRA, eff, 1, per ? per : 250, 1);
                }
                /* Exact MonsterMovement.s:590-611: Poison infection check (mdfn_poison = md[6]) */
                uint8_t mpoison = md[6];
                HG_PlayerState *hp = &w->players[hit_p];
                if (mpoison > 0 && hp->spell_immu == 0 && hp->gender <= 1 && hp->race != 1 && hp->race != 4) {
                    if ((hg_combat_next_rng(w) & 0xFU) <= mpoison) {
                        uint16_t pstr = (uint16_t)mpoison * 655U;
                        if (pstr > hp->poisoned_strength) {
                            hp->poisoned_count       = (int16_t)hp->physique;
                            hp->poisoned_count_store = hp->physique;
                            hp->poisoned_strength    = pstr;
                        }
                    }
                }
                /* Exact MonsterMovement.s:583-584 + Main.s punch_fitness: raw_dmg = mdfn_modifier << 5 */
                damage_player_raw(w, hit_p, (uint32_t)mod << 5, true, false, scrolly);
                continue;
            }
            /* Exact MonsterMovement.s:618-634: if facing a deployed Sentry Gun (Blocks 24..27), melee attack it! */
            int hit_s = hg_combat_find_sentry_at_cell(w, fidx);
            if (hit_s >= 0 && !flee) {
                uint16_t mod = hg_be16(md + 2);
                uint16_t eff = hg_be16(md + 14);
                uint16_t per = hg_be16(md + 16);
                if (eff > 0) {
                    hg_combat_play_cell_sfx(w, m->cell_idx, HG_SFX_BANK_EXTRA, eff, 1, per ? per : 250, 1);
                }
                hg_combat_damage_sentry_internal(w, hit_s, (uint32_t)mod << 3, true);
                continue;
            }
        }

        /* If not facing preferred direction, turn 90 deg toward pref[0] first */
        if (m->dir != pref[0]) {
            if (((m->dir + 1) & 3) == pref[0])      m->dir = pref[0];
            else if (((m->dir + 3) & 3) == pref[0]) m->dir = pref[0];
            else                                    m->dir = (uint8_t)((m->dir + 1) & 3);
            hg_combat_put_monster_in_map(w, m);
            continue;
        }

        /* Try stepping forward in pref[0], or fallback to open perpendicular direction */
        for (int attempt = 0; attempt < 2; attempt++) {
            uint8_t try_d = (attempt == 0) ? m->dir : pref[1];
            int nx = (int)m->xpos + k_dx[try_d];
            int ny = (int)m->ypos + k_dy[try_d];
            if (nx < 0 || nx >= HG_MAP_WIDTH || ny < 0 || ny >= HG_MAP_DEPTH) continue;
            uint32_t nidx = (uint32_t)m->floor * A_STRIDE + (uint32_t)ny * W_STRIDE + (uint32_t)nx;
            uint32_t nc1 = hg_map_get_cell1(w, nidx);
            uint32_t nc3 = hg_map_get_cell3(w, nidx);

            if (nc3 & KEEP_NO_MONSTER) continue;
            if (md[10] != 0 && ((nc1 & KEEP_WATER) < 0x00060004U)) continue; /* water_only */

            /* Open unlocked door if bumped by monster */
            uint8_t nblk = (uint8_t)((nc1 >> 11) & 0x3FU);
            if ((nc1 & KEEP_BLOCK_BIT) && (nblk == 20 || nblk == 21) && (((nc1 >> 23) & 0x1FU) < 5)) {
                uint16_t doff = (uint16_t)(nidx * 4);
                if (w->doors) {
                    for (int d = 0; d < 32; d++) {
                        uint8_t *dr = w->doors + d * 12;
                        if (hg_be16(dr + 0) == doff && dr[3] != 3 && (int8_t)dr[11] != -1) {
                            dr[2] = 1;
                            break;
                        }
                    }
                }
                break;
            }

            if (nc1 & (KEEP_OPAQUE_BIT | KEEP_BLOCK_BIT)) continue;
            bool supp = ((nc1 & KEEP_FLOOR_BIT) != 0);
            if (!supp && m->floor > 0) {
                uint32_t below = hg_map_get_cell1(w, nidx - A_STRIDE);
                if ((below & KEEP_BLOCK_BIT) && (((below >> 11) & 0x3FU) < 4)) supp = true;
            }
            if (!supp) continue;

            /* Commit monster move + test_mine_monster (MonsterMovement.s:683, 1340-1353) */
            uint32_t old_c1 = hg_map_get_cell1(w, m->cell_idx);
            hg_map_set_cell1(w, m->cell_idx, old_c1 & ~KEEP_PERSON);
            m->dir      = try_d;
            m->xpos     = (uint8_t)nx;
            m->ypos     = (uint8_t)ny;
            m->cell_idx = nidx;
            hg_combat_put_monster_in_map(w, m);
            if ((nc1 & KEEP_AUX_BIT) && w->items_table) {
                uint8_t maux = (uint8_t)((nc1 >> 28) & 0xFU);
                if (maux >= 2 && maux <= 6) {
                    uint32_t mc3 = hg_map_get_cell3(w, nidx);
                    uint8_t mid_item = (uint8_t)(mc3 & 0xFFU);
                    if (mid_item > 0 && (size_t)mid_item * 286 <= w->items_table_sz) {
                        const uint8_t *mit = w->items_table + (size_t)(mid_item - 1) * 286;
                        if (mit[254] == 13) { /* CAT_ARMED_MINE == 13 */
                            uint32_t cur_mc1 = hg_map_get_cell1(w, nidx);
                            hg_map_set_cell1(w, nidx, cur_mc1 & ~KEEP_AUX);
                            hg_map_set_cell3(w, nidx, mc3 & ~0x00FFFFFFU);
                            static const int8_t k_mine_dirs[6] = {0, 2, 1, 3, 5, 4};
                            for (int f = 0; f < 6; f++) {
                                uint8_t fd = mit[274 + f];
                                if (fd > 0) {
                                    hg_combat_spawn_explosion(w, nidx, k_mine_dirs[f], 1, (int8_t)(fd - 1), 1, -1, scrolly);
                                }
                            }
                            hg_combat_play_cell_sfx(w, nidx, HG_SFX_BANK_FAST, 7, 0, 550, 0);
                            w->shake_power = 17;
                            w->shake_y     = 0;
                            uint32_t mine_dmg = (uint32_t)hg_be16(mit + 280) << 11;
                            if (mine_dmg > 0) {
                                hg_combat_damage_monster_internal(w, i, mine_dmg, -1);
                            }
                        }
                    }
                }
            }
            break;
        }
    }
}

/* Exact move_sentries & sentry_fire (Main.s:3352-3477): runs every 10 PAL ticks inside move_monsters */
void hg_combat_tick_sentries(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1) return;
    for (int i = 0; i < HG_MAX_SENTRIES; i++) {
        HG_Sentry *s = &w->sentries[i];
        if (!s->active) continue;

        /* 1. Activation countdown (sn_delay starts at 500 = 10s, decrements by 10 every 10 ticks) */
        if (s->delay > 0) {
            s->delay = (int16_t)(s->delay - 10);
            if (s->delay > 0) {
                hg_combat_put_sentry_in_map(w, i);
                continue;
            }
            s->delay = 0;
            if (s->owner >= 1 && s->owner <= 4) {
                w->players[s->owner - 1].active_count = 150; /* Show "ACTIVE" plaque for 3.0s! */
            }
        }

        /* 2. MULTI-D rotation (sn_turn_flag != 0: rotates 90 deg CW every 50 ticks) */
        if (s->turn_flag != 0) {
            if (s->turn_count <= 0) {
                s->dir = (uint8_t)((s->dir + 1) & 3U);
                s->turn_count = 60;
            }
            s->turn_count = (int16_t)(s->turn_count - 10);
        }

        /* 3. Target scan & fireball launch (sentry_fire in Main.s:3403-3477) */
        uint32_t cur = s->cell_idx;
        int max_steps = (int)s->range + 1;
        for (int step = 0; step < max_steps; step++) {
            uint32_t nxt;
            if (!hg_combat_step_cell_dir(cur, (int8_t)(s->dir & 3U), &nxt)) break;
            cur = nxt;
            uint32_t c1 = hg_map_get_cell1(w, cur);
            if (c1 == KEEP_OPAQUE_BIT) break;
            if (!(c1 & KEEP_BLOCK_BIT)) continue;
            uint8_t blk = (uint8_t)((c1 >> 11) & 0x3FU);
            if (blk == 4 && (w->style_num == 0 || w->style_num == 2)) continue;
            if (blk == 5 || blk == 7) continue;
            bool is_target = (blk >= 8 && blk <= 15) || (s->shoot_players != 0 && blk >= 32 && blk <= 47);
            if (is_target) {
                if (hg_audio_has_sfx(HG_SFX_BANK_EXTRA, 8)) {
                    hg_combat_play_cell_sfx(w, s->cell_idx, HG_SFX_BANK_EXTRA, 8, 1, 95, 0);
                } else {
                    hg_combat_play_cell_sfx(w, s->cell_idx, HG_SFX_BANK_FAST,  1, 1, 340, 0);
                }
                uint32_t launch = s->cell_idx;
                uint32_t ahead;
                if (hg_combat_step_cell_dir(s->cell_idx, (int8_t)(s->dir & 3U), &ahead)) {
                    uint32_t ac1 = hg_map_get_cell1(w, ahead);
                    uint8_t ablk = (uint8_t)((ac1 >> 11) & 0x3FU);
                    bool blocked_launch = ((ac1 & KEEP_OPAQUE_BIT) != 0) ||
                                          ((ac1 & KEEP_BLOCK_BIT) &&
                                           ((ablk == 4 && w->style_num != 0 && w->style_num != 2) ||
                                            (ablk == 20 || ablk == 21)));
                    if (!blocked_launch) launch = ahead;
                }
                int8_t dens = (s->density > 0) ? (int8_t)(s->density - 1) : 1;
                hg_combat_spawn_explosion(w, launch, (int8_t)(s->dir & 3U), 1, dens, 1,
                                          (int8_t)((s->dir + 2) & 3U), scrolly);
            }
            break; /* Stop scan at first non-transparent block */
        }

        hg_combat_put_sentry_in_map(w, i);
    }
}

/* Exact sentries_fall (Main.s:3245-3343): runs every 6 PAL ticks inside stuff_falls */
void hg_combat_tick_sentries_fall(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1) return;
    for (int i = 0; i < HG_MAX_SENTRIES; i++) {
        HG_Sentry *s = &w->sentries[i];
        if (!s->active || s->cell_idx < A_STRIDE || s->cell_idx >= HG_MAP_TOTAL_CELLS) continue;
        uint32_t c1 = hg_map_get_cell1(w, s->cell_idx);
        if (c1 & KEEP_FLOOR_BIT) continue;

        uint32_t below_idx = s->cell_idx - A_STRIDE;
        uint32_t bc1 = hg_map_get_cell1(w, below_idx);
        if ((bc1 & KEEP_BLOCK) == 0) {
            uint32_t person_bits = c1 & KEEP_PERSON;
            hg_map_set_cell1(w, s->cell_idx, c1 & ~KEEP_PERSON);
            hg_map_set_cell1(w, below_idx, (bc1 & ~KEEP_PERSON) | person_bits);
            s->cell_idx = below_idx;
        } else {
            uint8_t bblk = (uint8_t)((bc1 >> 11) & 0x3FU);
            if (bblk >= 8 && bblk <= 15) {
                hg_combat_damage_monster_at(w, below_idx, 2500U << 6, false, -1);
            } else if (bblk >= 32 && bblk <= 47) {
                int sp = (bblk - 32) >> 2;
                if (sp >= 0 && sp < 4) hg_combat_damage_player(w, sp, 2500U, false, false, false, scrolly);
            } else if (bblk >= 24 && bblk <= 27) {
                hg_combat_damage_sentry_at(w, below_idx, 2500U, false);
            }
        }
    }
}

/* Exact monsters_fall & teleport_monster (MonsterMovement.s:1164-1330): runs every 6 PAL ticks inside stuff_falls */
void hg_combat_tick_monsters_fall(HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_data1) return;
    for (int i = 0; i < HG_MAX_MONSTERS; i++) {
        HG_Monster *m = &w->monsters[i];
        if (!m->active || m->dying_ticks > 0 || m->floor == 0 || m->cell_idx < A_STRIDE || m->cell_idx >= HG_MAP_TOTAL_CELLS) continue;
        uint32_t c1 = hg_map_get_cell1(w, m->cell_idx);
        if (c1 & KEEP_FLOOR_BIT) continue;

        uint32_t below_idx = m->cell_idx - A_STRIDE;
        uint32_t bc1 = hg_map_get_cell1(w, below_idx);
        if (!(bc1 & KEEP_BLOCK_BIT)) {
            hg_map_set_cell1(w, m->cell_idx, c1 & ~KEEP_PERSON);
            m->floor--;
            m->cell_idx = below_idx;
            hg_combat_put_monster_in_map(w, m);
        } else {
            uint8_t bblk = (uint8_t)((bc1 >> 11) & 0x3FU);
            if (bblk == 6) {
                /* Exact teleport_monster (MonsterMovement.s:1205-1213, 1294-1330): monster fell onto teleport gate! */
                uint32_t tele_idx = (hg_map_get_cell3(w, below_idx) & 0xFFFFU) >> 2;
                if (tele_idx < HG_MAP_TOTAL_CELLS && !(hg_map_get_cell1(w, tele_idx) & KEEP_BLOCK_BIT)) {
                    hg_map_set_cell1(w, m->cell_idx, c1 & ~KEEP_PERSON);
                    m->floor    = (uint8_t)(tele_idx / A_STRIDE);
                    uint32_t r  = tele_idx % A_STRIDE;
                    m->ypos     = (uint8_t)(r / W_STRIDE);
                    m->xpos     = (uint8_t)(r % W_STRIDE);
                    m->cell_idx = tele_idx;
                    hg_combat_put_monster_in_map(w, m);
                    hg_combat_play_cell_sfx(w, tele_idx, HG_SFX_BANK_CHIP, 3, 1, 683, 0);
                }
            } else if (bblk >= 8 && bblk <= 15) {
                hg_combat_damage_monster_at(w, below_idx, 2500U << 6, false, -1);
            } else if (bblk >= 32 && bblk <= 47) {
                int sp = (bblk - 32) >> 2;
                if (sp >= 0 && sp < 4) hg_combat_damage_player(w, sp, 2500U, false, false, false, scrolly);
            } else if (bblk >= 24 && bblk <= 27) {
                hg_combat_damage_sentry_at(w, below_idx, 2500U, false);
            }
        }
    }
}

/* Helper: recalc player carried weight after item destruction by fire/water (Controls&Movement.s:5927-6012) */

static bool is_player_talk_capable(const HG_MapWorld *w, int p) {
    int max_p = (w->num_players == 3) ? 3 : 4;
    if (p < 0 || p >= max_p) return false;
    const HG_PlayerState *ps = &w->players[p];
    if (ps->dead || ps->window_type == 7 || ps->window_type == 4) return false;
    if (ps->cell_idx < HG_MAP_TOTAL_CELLS && (hg_map_get_cell1(w, ps->cell_idx) & KEEP_WATER_BIT)) return false;
    return true;
}

void hg_combat_push_party_mesg(HG_MapWorld *w, int bank_id, HG_ScrollyState *scrolly) {
    if (!w || !scrolly || !w->mesgs_table || w->mesgs_table_sz < 104 || bank_id < 0 || bank_id >= 25) return;
    int max_p = (w->num_players == 3) ? 3 : 4;
    const char *active_ptrs[4] = {NULL, NULL, NULL, NULL};
    int alive = 0;
    for (int p = 0; p < max_p; p++) {
        if (is_player_talk_capable(w, p)) {
            active_ptrs[alive++] = w->players[p].name;
        }
    }
    hg_scrolly_sync_active_players(scrolly, active_ptrs, alive);
    if (alive <= 0) return;
    /* ColdStartup.s:745-746: random party banter (Bank 4) requires > 1 talk-capable player */
    if (bank_id == 4 && alive <= 1) return;

    const uint8_t *tbl = w->mesgs_table;
    uint16_t count   = hg_be16(tbl + bank_id * 4);
    uint16_t ptr_off = hg_be16(tbl + bank_id * 4 + 2);
    if (count == 0 || (size_t)ptr_off + (size_t)count * 2 > w->mesgs_table_sz) return;

    for (int tries = 0; tries < 8; tries++) {
        uint16_t idx = (uint16_t)(hg_combat_next_rng(w) % count);
        uint16_t node_off = hg_be16(tbl + ptr_off + idx * 2);
        if ((size_t)node_off + 9 >= w->mesgs_table_sz) continue;
        const uint8_t *txt = tbl + node_off + 8;
        /* Ensure referenced mercenary tokens (\x1b'1'..'4' or \x1bp'1'..'4') are talk-capable (ColdStartup.s:3497-3555) */
        bool ok = true;
        for (size_t i = 0; (size_t)node_off + 8 + i < w->mesgs_table_sz && txt[i] != 0; i++) {
            if (txt[i] == 0x1B) {
                uint8_t c1 = txt[i + 1];
                if (c1 == 'p') {
                    uint8_t c2 = txt[i + 2];
                    int dp = (c2 >= '1' && c2 <= '4') ? (c2 - '1') : -1;
                    /* Allow dying scream (band == 0: banks 5, 9, 13, 17) even on the frame fitness reaches 0 */
                    bool is_death_bank = (bank_id == 5 || bank_id == 9 || bank_id == 13 || bank_id == 17);
                    if (dp < 0 || dp >= max_p) { ok = false; break; }
                    if (!is_death_bank && !is_player_talk_capable(w, dp)) { ok = false; break; }
                } else if (c1 >= '1' && c1 <= '4') {
                    int spk = c1 - '1';
                    if (spk >= alive) { ok = false; break; }
                }
            }
        }
        if (ok) {
            hg_scrolly_push_msg(scrolly, txt);
            return;
        }
    }
}

void hg_combat_update_ambient(HG_MapWorld *w) {
    if (!w || !w->map_data1) return;

    /* Check if any living mercenary is in water (Main.s:796-826) */
    int water_lvl = -1;
    for (int p = 0; p < 4; p++) {
        if (w->players[p].dead) continue;
        uint32_t c1 = hg_map_get_cell1(w, w->players[p].cell_idx);
        if (c1 & KEEP_WATER_BIT) {
            int lvl = (int)((c1 >> 17) & 3U);
            if (lvl > water_lvl) water_lvl = lvl;
        }
    }

    if (water_lvl >= 0 && w->water_sfx) {
        hg_audio_set_ambient(w->water_sfx, w->water_sfx_sz, 63, 284 + (water_lvl << 5));
    } else if (w->atmos_sfx) {
        static const uint16_t k_atmos_per[8] = {360, 1100, 360, 180, 325, 369, 856, 713};
        static const uint8_t  k_atmos_vol[8] = { 63,   20,  63,  63,  40,  40,  30,  30};
        int a = (w->atmos_num < 8) ? w->atmos_num : 0;
        hg_audio_set_ambient(w->atmos_sfx, w->atmos_sfx_sz, k_atmos_vol[a], k_atmos_per[a]);
    }
}
