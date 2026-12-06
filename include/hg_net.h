#ifndef HG_NET_H
#define HG_NET_H

#include "hg_config.h"
#include "hg_settings.h"
#include "hg_map3d.h"
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdbool.h>

#define HG_NET_DEFAULT_PORT 19930
#define HG_NET_DISCO_PORT   19931
#define HG_NET_MAX_PEERS    4
#define HG_NET_MAX_LAN      4

typedef struct {
    char     host_name[24];
    char     ip_str[32];
    uint16_t port;
    uint8_t  cur_players;
    uint8_t  max_players;
    uint8_t  game_mode; /* 0=Campaign, 1=Short Action, 2=From Saved Game */
    uint8_t  map_num;
    uint32_t last_seen_ms;
} HG_LanServerInfo;

typedef struct {
    bool     occupied;
    bool     ready;
    char     name[24];
    int      char_id;   /* 0..11 in ChSelect */
    bool     char_locked;
    uint64_t asset_hash;
} HG_NetSlot;

/* Return actions from hg_net_gui_handle_key / hg_net_gui_handle_click / hg_net_poll */
#define HG_NET_ACT_NONE          0
#define HG_NET_ACT_BACK_MENU     1
#define HG_NET_ACT_START_CHSEL   2
#define HG_NET_ACT_START_LOAD    3
#define HG_NET_ACT_GOTO_LOBBY    4
#define HG_NET_ACT_HOST_SAVE     5

/* Network wire message types */
#define HG_NMSG_HELLO            1
#define HG_NMSG_LOBBY_STATE      2
#define HG_NMSG_READY_TOGGLE     3
#define HG_NMSG_START_CHSEL      4
#define HG_NMSG_CHSEL_UPDATE     5
#define HG_NMSG_CHSEL_LAUNCH     6
#define HG_NMSG_WMAP_STATE       7
#define HG_NMSG_WMAP_LAUNCH      8
#define HG_NMSG_GAME_ACTION      9
#define HG_NMSG_PAUSE_STATE     10
#define HG_NMSG_RETURN_LOBBY    11
#define HG_NMSG_SAVE_SYNC       12
#define HG_NMSG_WORLD_SYNC      13
#define HG_NMSG_MOUSE_CLICK     14
#define HG_NMSG_RESTART_LEVEL   15
#define HG_NMSG_GOTO_WMAP       16
#define HG_NMSG_WORLD_SYNC_RLE  17
#define HG_NMSG_STATUS_MSG      18
#define HG_NMSG_PING            19

typedef struct {
    bool              active;           /* True when hosting or connected to a host */
    bool              is_host;          /* True if host (slot 0), false if client */
    int               local_slot;       /* 0..3 player slot owned by this instance */
    int               num_players;      /* 1..4 active connected players */
    int               session_num_players; /* Latched player count at match start/load for disconnect auto-save */
    bool              remote_paused;    /* True when any peer has opened Options (Esc) */
    int               paused_by_slot;   /* Slot index (0..3) that paused the game, or -1 */
    bool              local_opt_open;   /* Last sent local settings.open state */

    /* GUI fields */
    char              player_name[24];
    char              ip_port_str[128];
    int               edit_field;       /* 0=none, 1=editing Player Name, 2=editing IP:Port */
    int               edit_cursor;      /* Character insertion/deletion cursor offset in active edit_field */
    int               selected_ctrl;    /* Keyboard focus index in Scene 8 GUI */
    int               game_mode;        /* 0=New Campaign, 1=Short Action, 2=Saved Game Slot */
    int               action_map_idx;   /* Index into action maps for Short Action mode */
    int               mp_save_slot;     /* 0..HG_MAX_SAVE_SLOTS-1 */
    HG_SaveSlotHeader mp_slot_info[HG_MAX_SAVE_SLOTS];
    bool              mp_slot_occupied[HG_MAX_SAVE_SLOTS];
    char              status_msg[80];

    /* Lobby & ChSelect state */
    HG_NetSlot        slots[HG_NET_MAX_PEERS];
    int               chsel_cursor[HG_NET_MAX_PEERS]; /* 0..11 current portrait cursor per player slot */

    /* Auto-detected LAN servers */
    HG_LanServerInfo  lan_servers[HG_NET_MAX_LAN];
    int               lan_count;
    int               selected_lan;

    /* Pending received World Map / Action / Save state */
    bool              has_wmap_sync;
    int               sync_wm_cam_x, sync_wm_cam_y, sync_wm_cur_x, sync_wm_cur_y;
    int               sync_wm_locn, sync_wm_prompt;
    bool              has_goto_wmap;
    int               goto_wm_last_locn;
    uint8_t           goto_wm_completed[32];
    bool              has_restart_level;
    int               restart_map_num;
    bool              has_wmap_launch;
    int               launch_locn_idx;
    bool              has_brief_launch;
    bool              has_chsl_launch;
    int               launch_act_map;
    bool              has_return_lobby;
    bool              pending_disconnect_autosave;

    /* Queued incoming gameplay actions (player_idx, action, arg0, arg1, from_slot, seq) */
    struct {
        uint8_t  player_idx;
        uint8_t  action;
        uint8_t  from_slot;
        uint8_t  pad0;
        int16_t  arg0;
        int16_t  arg1;
        uint32_t seq;
    } act_queue[128];
    int               act_q_head;
    int               act_q_tail;

    /* Client-side input prediction & authoritative sequence acknowledgment */
    uint32_t          local_act_seq;
    uint32_t          host_ack_seq[HG_NET_MAX_PEERS];
    struct {
        uint32_t seq;
        uint8_t  player_idx;
        uint8_t  action;
        int16_t  arg0;
        int16_t  arg1;
    } pred_ring[64];
    int               pred_count;

    /* Initial map RNG seed & live world sync state */
    uint32_t          launch_rng_seed;
    uint64_t          local_asset_hash;
    uint8_t          *world_sync_buf;
    size_t            world_sync_sz;
    bool              has_world_sync;

    /* Sockets & timers */
    int               listen_fd;
    int               client_fds[HG_NET_MAX_PEERS]; /* Used by host (fds for slots 1..3) */
    int               host_fd;                      /* Used by client */
    int               udp_fd;                       /* Non-blocking UDP discovery socket */
    uint32_t          last_beacon_ms;
    uint32_t          last_tx_ms;
    uint32_t          last_rx_ms[HG_NET_MAX_PEERS];

    /* Per-socket stream assembly buffers */
#define HG_NET_RX_CAP 1048576
    uint8_t          *rx_buf[HG_NET_MAX_PEERS];
    int               rx_len[HG_NET_MAX_PEERS];

    /* Incoming full save state buffer from host */
    uint8_t          *incoming_save_buf;
    size_t            incoming_save_sz;
    bool              has_incoming_save;
} HG_NetState;

void hg_net_init(HG_NetState *net);
void hg_net_shutdown(HG_NetState *net);
void hg_net_refresh_mp_slots(HG_NetState *net);
void hg_net_reset_prediction(HG_NetState *net);
void hg_net_set_status(HG_NetState *net, const char *msg);
void hg_net_set_asset_hash(HG_NetState *net, uint64_t hash);
void hg_net_broadcast_status(HG_NetState *net, const char *msg);

/* Host / Join / Disconnect */
bool hg_net_start_host(HG_NetState *net, uint16_t port);
bool hg_net_join_server(HG_NetState *net, const char *ip_port);
void hg_net_disconnect(HG_NetState *net);

/* Poll sockets, LAN UDP discovery beacons, and lobby/game packets (returns HG_NET_ACT_*) */
int  hg_net_poll(HG_NetState *net, int current_scene, bool local_settings_open);

/* Broadcast / Send helpers */
void hg_net_send_chsl_update(HG_NetState *net, int slot, int cursor_cid, bool locked);
void hg_net_send_chsl_launch(HG_NetState *net, int act_map, const int squad_ids[4], int num_players, uint32_t rng_seed);
void hg_net_send_wmap_state(HG_NetState *net, int cam_x, int cam_y, int cur_x, int cur_y, int wm_locn, int prompt_locn);
void hg_net_send_wmap_launch(HG_NetState *net, int locn_idx, bool launch_3d, uint32_t rng_seed);
void hg_net_send_game_action(HG_NetState *net, int player_idx, int action);
void hg_net_send_mouse_click(HG_NetState *net, int sx320, int sy256, bool rmb);
void hg_net_send_return_lobby(HG_NetState *net, const char *reason);
void hg_net_send_restart_level(HG_NetState *net, int map_num, uint32_t rng_seed);
void hg_net_send_goto_wmap(HG_NetState *net, int wm_locn, int wm_last_locn,
                           int cam_x, int cam_y, int cur_x, int cur_y,
                           const uint8_t completed_locns[32]);
void hg_net_broadcast_save_state(HG_NetState *net, const void *save_state, size_t save_sz);
void hg_net_broadcast_world_sync(HG_NetState *net, const void *sync_data, size_t sync_sz);
void hg_net_broadcast_packet(HG_NetState *net, uint8_t type, const void *payload, uint32_t len, int skip_slot);
void hg_net_host_broadcast_lobby(HG_NetState *net);

/* Single-screen 640x420 Online Multiplayer GUI (Options + LAN Discovery + Save Slots + 4-Player Lobby) */
void hg_net_gui_render(const HG_NetState *net, const HG_Config *cfg,
                       const uint8_t *fill_dat, size_t fill_sz,
                       const HG_Font *title_font, const HG_Font *small_font,
                       const uint8_t *phrasebook,
                       uint32_t *out_argb_640x420);

int  hg_net_gui_handle_key(HG_NetState *net, SDL_Keycode sym, const char *text_input);
void hg_net_gui_handle_hover(HG_NetState *net, int x640, int y420);
int  hg_net_gui_handle_click(HG_NetState *net, int x640, int y420);

#endif /* HG_NET_H */
