#include "hg_save.h"
#include "hg_audio.h"
#include "hg_endian.h"
#include "hg_map_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
typedef struct {
    uint16_t wYear;
    uint16_t wMonth;
    uint16_t wDayOfWeek;
    uint16_t wDay;
    uint16_t wHour;
    uint16_t wMinute;
    uint16_t wSecond;
    uint16_t wMilliseconds;
} HG_WinSystemTime;
extern void GetLocalTime(HG_WinSystemTime *lpSystemTime);
#endif

static void format_local_save_datetime(char *out_buf, size_t cap) {
#if defined(_WIN32)
    HG_WinSystemTime st;
    memset(&st, 0, sizeof(st));
    GetLocalTime(&st);
    if (st.wYear >= 1970) {
        snprintf(out_buf, cap, "%04u-%02u-%02u %02u:%02u",
                 (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
                 (unsigned)st.wHour, (unsigned)st.wMinute);
        return;
    }
#else
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt) {
        snprintf(out_buf, cap, "%04d-%02d-%02d %02d:%02d",
                 lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday,
                 lt->tm_hour, lt->tm_min);
        return;
    }
#endif
    snprintf(out_buf, cap, "---- -- -- --:--");
}

void broadcast_live_world_sync(HG_NetState *net, const HG_MapWorld *w) {
    if (!net || !net->active || !net->is_host || !w) return;
    HG_WorldSyncPacket *ws = (HG_WorldSyncPacket *)calloc(1, sizeof(HG_WorldSyncPacket));
    if (!ws) return;
    ws->magic             = HG_SAVE_MAGIC;
    ws->map_num           = w->map_num;
    ws->game_ticks        = w->game_ticks;
    ws->rng_state         = w->rng_state;
    ws->session_seed      = w->session_seed;
    for (int i = 0; i < 4; i++) {
        ws->squad_ids[i] = w->squad_ids[i];
        ws->ack_seq[i]   = net->host_ack_seq[i];
    }
    ws->water_direction   = w->water_direction;
    ws->leader1           = w->leader1;
    ws->lift_timer        = w->lift_timer;
    ws->door_timer        = w->door_timer;
    ws->fall_timer        = w->fall_timer;
    ws->water_timer       = w->water_timer;
    ws->drown_timer       = w->drown_timer;
    ws->hatch_timer       = w->hatch_timer;
    ws->expl_timer        = w->expl_timer;
    ws->mons_timer        = w->mons_timer;
    ws->auto_timer        = w->auto_timer;
    ws->action_time_ticks = w->action_time_ticks;
    ws->at_trip1          = w->at_trip1;
    ws->at_trip2          = w->at_trip2;
    ws->at_trip3          = w->at_trip3;
    ws->at_trip1_rot      = w->at_trip1_rot;
    ws->at_trip2_rot      = w->at_trip2_rot;
    ws->on_a_lift         = w->on_a_lift ? 1 : 0;
    if (w->map_base)      memcpy(ws->map_vars,      w->map_base + 140, sizeof(ws->map_vars));
    memcpy(ws->players,    w->players,    sizeof(ws->players));
    memcpy(ws->monsters,   w->monsters,   sizeof(ws->monsters));
    memcpy(ws->explosions, w->explosions, sizeof(ws->explosions));
    memcpy(ws->grenades,   w->grenades,   sizeof(ws->grenades));
    memcpy(ws->sentries,   w->sentries,   sizeof(ws->sentries));
    if (w->text_triggers) memcpy(ws->text_triggers, w->text_triggers, sizeof(ws->text_triggers));
    if (w->buttons)       memcpy(ws->buttons,       w->buttons,       sizeof(ws->buttons));
    if (w->lifts)         memcpy(ws->lifts,         w->lifts,         sizeof(ws->lifts));
    if (w->doors)         memcpy(ws->doors,         w->doors,         sizeof(ws->doors));
    if (w->pushables)     memcpy(ws->pushables,     w->pushables,     sizeof(ws->pushables));
    if (w->map_data1)     memcpy(ws->map_data1,     w->map_data1,     sizeof(ws->map_data1));
    if (w->map_data2)     memcpy(ws->map_data2,     w->map_data2,     sizeof(ws->map_data2));
    if (w->map_data3)     memcpy(ws->map_data3,     w->map_data3,     sizeof(ws->map_data3));
    hg_net_broadcast_world_sync(net, ws, sizeof(*ws));
    free(ws);
}


bool save_game_slot_ex(int slot, bool is_mp_slot, const HG_MapWorld *w, int locn_idx, const int squad_ids[4],
                              HG_ScrollyState *scrolly, HG_SettingsUI *settings, HG_NetState *net) {
    if (net && net->active && !net->is_host) return false;
    if (!w || !w->raw_file || w->raw_size < 157738) return false;
    if (slot < 0 || slot >= HG_MAX_SAVE_SLOTS) slot = 0;
    HG_SaveState *sv = (HG_SaveState *)calloc(1, sizeof(HG_SaveState));
    if (!sv) return false;
    sv->hdr.magic       = HG_SAVE_MAGIC;
    sv->hdr.map_num     = w->map_num;
    sv->hdr.locn_idx    = locn_idx;
    uint8_t alive = 0;
    int max_p = (w->num_players == 3) ? 3 : 4;
    for (int p = 0; p < max_p; p++) if (!w->players[p].dead) alive++;
    sv->hdr.alive_count = alive;
    int np = (is_mp_slot && net && net->session_num_players >= 1 && net->session_num_players <= 4)
             ? net->session_num_players
             : ((net && net->active) ? net->num_players : w->num_players);
    sv->hdr.num_players = (uint8_t)((np >= 1 && np <= 4) ? np : 1);
    snprintf(sv->hdr.map_name, sizeof(sv->hdr.map_name), "%s", hg_settings_map_name(w->map_num));
    format_local_save_datetime(sv->hdr.timestamp, sizeof(sv->hdr.timestamp));
    memcpy(sv->squad_ids, squad_ids, sizeof(sv->squad_ids));
    memcpy(sv->completed_locns, w->completed_locns, sizeof(sv->completed_locns));
    sv->active_player   = w->active_player;
    sv->game_ticks      = w->game_ticks;
    sv->rng_state       = w->rng_state;
    sv->water_direction = w->water_direction;
    sv->leader1         = w->leader1;
    memcpy(sv->players,    w->players,    sizeof(sv->players));
    memcpy(sv->monsters,   w->monsters,   sizeof(sv->monsters));
    memcpy(sv->explosions, w->explosions, sizeof(sv->explosions));
    memcpy(sv->grenades,   w->grenades,   sizeof(sv->grenades));
    memcpy(sv->sentries,   w->sentries,   sizeof(sv->sentries));
    memcpy(sv->raw_map,    w->raw_file,   157738);

    char path[512];
    hg_get_save_slot_path(slot, is_mp_slot, path, sizeof(path));
    FILE *f = fopen(path, "wb");
    bool ok = false;
    if (f) {
        ok = (fwrite(sv, sizeof(HG_SaveState), 1, f) == 1);
        fclose(f);
    }
    if (ok && settings) {
        hg_settings_refresh_slots(settings);
        char stmsg[64];
        snprintf(stmsg, sizeof(stmsg), "Saved %sSlot %d: %.24s", is_mp_slot ? "MP " : "", slot + 1, sv->hdr.map_name);
        hg_settings_set_status(settings, stmsg);
    }
    if (ok && net) {
        hg_net_refresh_mp_slots(net);
        if (is_mp_slot && net->active && net->is_host) {
            hg_net_host_broadcast_lobby(net);
        }
    }
    free(sv);
    if (ok && scrolly) {
        static uint8_t smsg[128];
        snprintf((char *)smsg, sizeof(smsg), "\x01GAME SAVED TO %sSLOT %d (%s).   ",
                 is_mp_slot ? "MP " : "", slot + 1, hg_settings_map_name(w->map_num));
        hg_scrolly_push_msg(scrolly, smsg);
    }
    return ok;
}

bool apply_loaded_save_state(const HG_SaveState *sv, const HG_Config *cfg, HG_DemoAssets *assets,
                                    HG_MapWorld *w, int *locn_idx, int squad_ids[4],
                                    uint8_t *sq_figs[4], size_t sq_sz[4], HG_ScrollyState *scrolly) {
    if (!sv || sv->hdr.magic != HG_SAVE_MAGIC) return false;
    *locn_idx = sv->hdr.locn_idx;
    memcpy(squad_ids, sv->squad_ids, 4 * sizeof(int));
    gather_squad_figs(assets, squad_ids, sq_figs, sq_sz);
    if (!hg_map_load(cfg, w, sv->hdr.map_num,
                     assets->misc_gfx, assets->misc_gfx_sz,
                     sq_figs, sq_sz,
                     assets->characters_dat, assets->characters_sz,
                     squad_ids)) {
        return false;
    }
    hg_map_bind_game_fast(w, assets->game_fast, assets->game_fast_sz);
    hg_map_bind_game_chip(w, assets->game_chip, assets->game_chip_sz);
    memcpy(w->completed_locns, sv->completed_locns, sizeof(w->completed_locns));
    w->num_players      = (sv->hdr.num_players >= 1 && sv->hdr.num_players <= 4) ? sv->hdr.num_players : 1;
    w->is_training_game = (sv->hdr.map_num >= 43 && sv->hdr.map_num <= 47);
    w->is_action_game   = (sv->hdr.map_num >= 23 && sv->hdr.map_num <= 47);
    w->is_campaign_game = (sv->hdr.map_num >= 1  && sv->hdr.map_num <= 21);
    w->active_player    = sv->active_player;
    w->game_ticks       = sv->game_ticks;
    w->rng_state        = sv->rng_state;
    w->session_seed     = sv->rng_state ? sv->rng_state : 0x54312142U;
    w->water_direction  = sv->water_direction;
    w->leader1          = sv->leader1;
    memcpy(w->players,    sv->players,    sizeof(w->players));
    if (w->num_players == 3) {
        w->players[2].view_xoffset = 80;
        w->players[2].view_yoffset = 105;
    }
    memcpy(w->monsters,   sv->monsters,   sizeof(w->monsters));
    memcpy(w->explosions, sv->explosions, sizeof(w->explosions));
    memcpy(w->grenades,   sv->grenades,   sizeof(w->grenades));
    memcpy(w->sentries,   sv->sentries,   sizeof(w->sentries));
    memcpy(w->raw_file,   sv->raw_map,    157738);
    hg_map_resync_entities_in_map(w);
    if (scrolly) {
        static uint8_t lmsg[128];
        snprintf((char *)lmsg, sizeof(lmsg), "\x01LOADED SAVE (%s).   ", sv->hdr.map_name);
        hg_scrolly_push_msg(scrolly, lmsg);
    }
    return true;
}

bool delete_game_slot(int slot, bool is_mp_slot, HG_SettingsUI *settings, HG_NetState *net) {
    if (net && net->active && !net->is_host) return false;
    if (slot < 0 || slot >= HG_MAX_SAVE_SLOTS) return false;
    char path[512];
    hg_get_save_slot_path(slot, is_mp_slot, path, sizeof(path));
    bool ok = (remove(path) == 0);
    if (settings) {
        hg_settings_refresh_slots(settings);
        char stmsg[64];
        snprintf(stmsg, sizeof(stmsg), ok ? "Deleted %sSave Slot %d" : "%sSlot %d is already empty",
                 is_mp_slot ? "MP " : "", slot + 1);
        hg_settings_set_status(settings, stmsg);
    }
    if (net) {
        hg_net_refresh_mp_slots(net);
        if (is_mp_slot && net->active && net->is_host) {
            hg_net_host_broadcast_lobby(net);
        }
    }
    return ok;
}

bool load_game_slot_ex(int slot, bool is_mp_slot, const HG_Config *cfg, HG_DemoAssets *assets,
                              HG_MapWorld *w, int *locn_idx, int squad_ids[4],
                              uint8_t *sq_figs[4], size_t sq_sz[4], HG_ScrollyState *scrolly,
                              HG_SettingsUI *settings, HG_NetState *net) {
    if (net && net->active && !net->is_host) return false;
    if (slot < 0 || slot >= HG_MAX_SAVE_SLOTS) slot = 0;
    char path[512];
    hg_get_save_slot_path(slot, is_mp_slot, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (scrolly) {
            static uint8_t emsg[96];
            snprintf((char *)emsg, sizeof(emsg), "\x01SAVE SLOT %d IS EMPTY.   ", slot + 1);
            hg_scrolly_push_msg(scrolly, emsg);
        }
        return false;
    }
    HG_SaveState *sv = (HG_SaveState *)malloc(sizeof(HG_SaveState));
    if (!sv) { fclose(f); return false; }
    bool ok = (fread(sv, sizeof(HG_SaveState), 1, f) == 1) && (sv->hdr.magic == HG_SAVE_MAGIC);
    fclose(f);
    if (!ok) { free(sv); return false; }
    if (is_mp_slot && net && net->active && sv->hdr.num_players != net->num_players) {
        char emsg[80];
        snprintf(emsg, sizeof(emsg), "Player count mismatch! Save requires %uP, Lobby has %dP.",
                 (unsigned)sv->hdr.num_players, net->num_players);
        hg_net_set_status(net, emsg);
        if (settings) hg_settings_set_status(settings, emsg);
        free(sv);
        return false;
    }
    ok = apply_loaded_save_state(sv, cfg, assets, w, locn_idx, squad_ids, sq_figs, sq_sz, scrolly);
    if (ok && is_mp_slot && net && net->active && net->is_host) {
        hg_net_broadcast_save_state(net, sv, sizeof(HG_SaveState));
    }
    free(sv);
    return ok;
}

void apply_incoming_world_sync(HG_MapWorld *w, const HG_DemoAssets *assets, HG_NetState *net, const HG_WorldSyncPacket *ws) {
    if (!w || !ws || ws->magic != HG_SAVE_MAGIC || ws->map_num != w->map_num) return;
    if (ws->session_seed != 0 && w->session_seed != 0 && ws->session_seed != w->session_seed) return;

    /* Ensure client 3D figures & HUD portraits match authoritative squad_ids[0..3] even if selection packets raced! */
    bool squad_changed = false;
    for (int i = 0; i < 4; i++) {
        int cid = ws->squad_ids[i];
        if (cid >= 0 && cid < 12 && w->squad_ids[i] != cid) {
            w->squad_ids[i] = cid;
            squad_changed = true;
        }
    }
    if (squad_changed && assets && w->misc_gfx && assets->misc_gfx && w->misc_gfx_sz == assets->misc_gfx_sz) {
        int sids[4] = { w->squad_ids[0], w->squad_ids[1], w->squad_ids[2], w->squad_ids[3] };
        uint8_t *sfigs[4]; size_t ssz[4];
        gather_squad_figs(assets, sids, sfigs, ssz);
        memcpy(w->misc_gfx, assets->misc_gfx, assets->misc_gfx_sz);
        const uint32_t face_table_off = w->is_ocs ? (50U * 4U) : (53U * 4U);
        for (int p = 0; p < 4; p++) {
            if (!sfigs[p] || ssz[p] < 15350) continue;
            uint32_t fig_dst_off  = hg_be32(w->misc_gfx + p * 16);
            uint32_t face_dst_off = hg_be32(w->misc_gfx + face_table_off + p * 4);
            if (fig_dst_off + 14224 <= w->misc_gfx_sz) {
                memcpy(w->misc_gfx + fig_dst_off, sfigs[p], 14224);
            }
            if (face_dst_off + 1126 <= w->misc_gfx_sz) {
                memcpy(w->misc_gfx + face_dst_off, sfigs[p] + 14224, 1126);
            }
        }
    }
    w->game_ticks        = ws->game_ticks;
    w->rng_state         = ws->rng_state;
    w->water_direction   = ws->water_direction;
    w->leader1           = ws->leader1;
    w->lift_timer        = ws->lift_timer;
    w->door_timer        = ws->door_timer;
    w->fall_timer        = ws->fall_timer;
    w->water_timer       = ws->water_timer;
    w->drown_timer       = ws->drown_timer;
    w->hatch_timer       = ws->hatch_timer;
    w->expl_timer        = ws->expl_timer;
    w->mons_timer        = ws->mons_timer;
    w->auto_timer        = ws->auto_timer;
    w->action_time_ticks = ws->action_time_ticks;
    w->at_trip1          = ws->at_trip1;
    w->at_trip2          = ws->at_trip2;
    w->at_trip3          = ws->at_trip3;
    w->at_trip1_rot      = ws->at_trip1_rot;
    w->at_trip2_rot      = ws->at_trip2_rot;
    w->on_a_lift         = (ws->on_a_lift != 0);
    int16_t local_throw_gren[4];
    for (int i = 0; i < 4; i++) local_throw_gren[i] = w->players[i].throw_grenade;

    if (w->map_base)      memcpy(w->map_base + 140, ws->map_vars, sizeof(ws->map_vars));
    memcpy(w->players,    ws->players,    sizeof(w->players));
    if (net && net->active && !net->is_host) {
        uint8_t my_bits = (net->num_players == 1) ? 0x0FU :
                          ((net->num_players == 2) ? ((net->local_slot == 0) ? 0x03U : 0x0CU) :
                                                     (uint8_t)(1U << (net->local_slot & 3)));
        for (int p = 0; p < 4; p++) {
            if ((my_bits >> p) & 1U) w->players[p].throw_grenade = local_throw_gren[p];
        }
    }
    memcpy(w->monsters,   ws->monsters,   sizeof(w->monsters));
    memcpy(w->explosions, ws->explosions, sizeof(w->explosions));
    memcpy(w->grenades,   ws->grenades,   sizeof(w->grenades));
    memcpy(w->sentries,   ws->sentries,   sizeof(w->sentries));
    if (w->text_triggers) memcpy(w->text_triggers, ws->text_triggers, sizeof(ws->text_triggers));
    if (w->buttons)       memcpy(w->buttons,       ws->buttons,       sizeof(ws->buttons));
    if (w->lifts)         memcpy(w->lifts,         ws->lifts,         sizeof(ws->lifts));
    if (w->doors)         memcpy(w->doors,         ws->doors,         sizeof(ws->doors));
    if (w->pushables)     memcpy(w->pushables,     ws->pushables,     sizeof(ws->pushables));
    if (w->map_data1)     memcpy(w->map_data1,     ws->map_data1,     sizeof(ws->map_data1));
    if (w->map_data2)     memcpy(w->map_data2,     ws->map_data2,     sizeof(ws->map_data2));
    if (w->map_data3)     memcpy(w->map_data3,     ws->map_data3,     sizeof(ws->map_data3));
    hg_map_resync_entities_in_map(w);

    /* Replay any unacknowledged client-side predicted inputs on top of the authoritative Host snapshot
     * so client movement never stutters or rubberbands (A -> B -> A -> B) while an older sync was in flight! */
    if (net && net->active && !net->is_host && net->pred_count > 0) {
        uint32_t ack = ws->ack_seq[net->local_slot & 3];
        int keep = 0;
        for (int i = 0; i < net->pred_count; i++) {
            if ((int32_t)(net->pred_ring[i].seq - ack) > 0) {
                if (keep != i) net->pred_ring[keep] = net->pred_ring[i];
                keep++;
            }
        }
        net->pred_count = keep;
        if (keep > 0) {
            int      saved_vol  = hg_audio_get_sfx_volume();
            uint8_t  saved_mask = w->mouse_char_mask;
            uint32_t auth_rng   = w->rng_state;
            hg_audio_set_sfx_volume(0);
            w->mouse_char_mask = 0x0FU;
            for (int i = 0; i < keep; i++) {
                uint8_t rp = net->pred_ring[i].player_idx;
                uint8_t ra = net->pred_ring[i].action;
                if (rp < 4) {
                    /* Only replay deterministic, RNG-free movement / HUD / inventory actions;
                     * never re-fire weapons or re-throw grenades on top of an intermediate snapshot! */
                    bool can_replay = (ra != HG_ACT_ACTIVATE ||
                                       w->players[rp].window_type == 1 ||
                                       w->players[rp].window_type == 7) &&
                                      (ra != HG_ACT_RELOAD) &&
                                      !(ra >= HG_ACT_THROW_G && ra <= HG_ACT_THROW_G1);
                    if (can_replay) {
                        hg_map_player_action(w, (int)rp, (int)ra, NULL);
                    }
                }
            }
            w->rng_state       = auth_rng;
            w->mouse_char_mask = saved_mask;
            hg_audio_set_sfx_volume(saved_vol);
        }
    }
}
