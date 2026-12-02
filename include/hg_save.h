#ifndef HG_SAVE_H
#define HG_SAVE_H

#include "hg_frontend.h"
#include "hg_settings.h"

/* Complete Online Multiplayer World Sync packet (includes all timers, buttons, lifts, doors, pushables, and map_data1/2/3
 * so elevators, lift floor/pillar bits, switches/buttons, doors, and entity blocks stay 100% in lockstep!) */
typedef struct {
    uint32_t          magic;
    int32_t           map_num;
    uint32_t          game_ticks;
    uint32_t          rng_state;
    uint32_t          session_seed;
    int32_t           squad_ids[4];
    uint32_t          ack_seq[4];
    uint16_t          water_direction;
    uint16_t          leader1;
    uint16_t          lift_timer;
    uint16_t          door_timer;
    uint16_t          fall_timer;
    uint16_t          water_timer;
    uint16_t          drown_timer;
    uint16_t          hatch_timer;
    uint16_t          expl_timer;
    uint16_t          mons_timer;
    uint16_t          auto_timer;
    int32_t           action_time_ticks;
    int16_t           at_trip1;
    int16_t           at_trip2;
    int16_t           at_trip3;
    int16_t           at_trip1_rot;
    int16_t           at_trip2_rot;
    uint8_t           on_a_lift;
    uint8_t           map_vars[24];
    HG_PlayerState    players[4];
    HG_Monster        monsters[HG_MAX_MONSTERS];
    HG_Explosion      explosions[HG_MAX_EXPLOSIONS];
    HG_Grenade        grenades[HG_MAX_GRENADES];
    HG_Sentry         sentries[HG_MAX_SENTRIES];
    uint8_t           text_triggers[300];
    uint8_t           buttons[896];
    uint8_t           lifts[322];
    uint8_t           doors[386];
    uint8_t           pushables[194];
    uint8_t           map_data1[HG_MAP_TOTAL_CELLS * 4];
    uint8_t           map_data2[HG_MAP_TOTAL_CELLS * 4];
    uint8_t           map_data3[HG_MAP_TOTAL_CELLS * 4];
} HG_WorldSyncPacket;

/* Named Save / Load Slot System (save_slot1..5.bin & mp_save_slot1..5.bin) */
typedef struct {
    HG_SaveSlotHeader hdr;
    int               squad_ids[4];
    uint8_t           completed_locns[32];
    int               active_player;
    uint32_t          game_ticks;
    uint32_t          rng_state;
    uint16_t          water_direction;
    uint16_t          leader1;
    HG_PlayerState    players[4];
    HG_Monster        monsters[HG_MAX_MONSTERS];
    HG_Explosion      explosions[HG_MAX_EXPLOSIONS];
    HG_Grenade        grenades[HG_MAX_GRENADES];
    HG_Sentry         sentries[HG_MAX_SENTRIES];
    uint8_t           raw_map[157738];
} HG_SaveState;

void broadcast_live_world_sync(HG_NetState *net, const HG_MapWorld *w);
void apply_incoming_world_sync(HG_MapWorld *w, const HG_DemoAssets *assets, HG_NetState *net, const HG_WorldSyncPacket *ws);

bool save_game_slot_ex(int slot, bool is_mp_slot, const HG_MapWorld *w, int locn_idx, const int squad_ids[4],
                       HG_ScrollyState *scrolly, HG_SettingsUI *settings, HG_NetState *net);
bool apply_loaded_save_state(const HG_SaveState *sv, const HG_Config *cfg, HG_DemoAssets *assets,
                             HG_MapWorld *w, int *locn_idx, int squad_ids[4],
                             uint8_t *sq_figs[4], size_t sq_sz[4], HG_ScrollyState *scrolly);
bool delete_game_slot(int slot, bool is_mp_slot, HG_SettingsUI *settings, HG_NetState *net);
bool load_game_slot_ex(int slot, bool is_mp_slot, const HG_Config *cfg, HG_DemoAssets *assets,
                       HG_MapWorld *w, int *locn_idx, int squad_ids[4],
                       uint8_t *sq_figs[4], size_t sq_sz[4], HG_ScrollyState *scrolly,
                       HG_SettingsUI *settings, HG_NetState *net);

#endif /* HG_SAVE_H */
