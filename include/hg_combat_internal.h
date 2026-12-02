#ifndef HG_COMBAT_INTERNAL_H
#define HG_COMBAT_INTERNAL_H

#include "hg_map_internal.h"

uint32_t       hg_combat_next_rng(HG_MapWorld *w);
void           hg_combat_cell_to_xyz(uint32_t cidx, int *x, int *y, int *z);
bool           hg_combat_step_cell_dir(uint32_t cidx, int8_t dir, uint32_t *out_idx);
const uint8_t *hg_combat_get_mdfn(const HG_MapWorld *w, uint8_t mdfn_idx);
void           hg_combat_put_monster_in_map(HG_MapWorld *w, HG_Monster *m);
void           hg_combat_put_sentry_in_map(HG_MapWorld *w, int s_idx);
int            hg_combat_find_monster_at_cell(const HG_MapWorld *w, uint32_t cidx);
int            hg_combat_find_sentry_at_cell(const HG_MapWorld *w, uint32_t cidx);
int            hg_combat_find_player_at_cell_alive(const HG_MapWorld *w, uint32_t cidx);
bool           hg_combat_damage_monster_internal(HG_MapWorld *w, int m_idx, uint32_t raw_dmg, int attacker_p_idx);
bool           hg_combat_damage_sentry_internal(HG_MapWorld *w, int s_idx, uint32_t raw_dmg, bool raw_is_decr);
bool           hg_combat_add_grenade(HG_MapWorld *w, int p_idx, uint32_t target_cell,
                                     const uint8_t *g_item, int16_t xvel, int16_t yvel, int16_t height);

#endif /* HG_COMBAT_INTERNAL_H */
