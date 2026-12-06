#ifndef HG_SETTINGS_H
#define HG_SETTINGS_H

#include "hg_config.h"
#include "hg_text.h"
#include <stdint.h>
#include <stdbool.h>

#define HG_MAX_SAVE_SLOTS  5
#define HG_SAVE_MAGIC      0x48475338U /* "HGS8" - Named save slot with map name, timestamp & num_players */

/* Virtual gamepad trigger & analog stick IDs for bindings */
#define HG_PAD_UNASSIGNED (-1)
#define HG_PAD_BTN_LT      100
#define HG_PAD_BTN_RT      101
#define HG_PAD_AXIS_LU     102
#define HG_PAD_AXIS_LD     103
#define HG_PAD_AXIS_LL     104
#define HG_PAD_AXIS_LR     105
#define HG_PAD_AXIS_RU     106
#define HG_PAD_AXIS_RD     107
#define HG_PAD_AXIS_RL     108
#define HG_PAD_AXIS_RR     109

typedef enum {
    HG_OPT_MAIN      = 0,
    HG_OPT_CONTROLS  = 1,
    HG_OPT_KEYS      = 2,
    HG_OPT_SAVELOAD  = 3,
    HG_OPT_GAMEPAD   = 4
} HG_SettingsPage;

typedef enum {
    HG_CTRL_MOUSE    = 0,
    HG_CTRL_MOUSE_KB = 1,
    HG_CTRL_KEYBOARD = 2,
    HG_CTRL_GAMEPAD1 = 3,
    HG_CTRL_GAMEPAD2 = 4,
    HG_CTRL_GAMEPAD3 = 5,
    HG_CTRL_GAMEPAD4 = 6,
    HG_CTRL_TOUCH    = 7,
    HG_CTRL_COUNT    = 8
} HG_CtrlType;

typedef enum {
    HG_BIND_FORWARD      = 0,
    HG_BIND_BACKWARD     = 1,
    HG_BIND_TURN_LEFT    = 2,
    HG_BIND_TURN_RIGHT   = 3,
    HG_BIND_STRAFE_LEFT  = 4,
    HG_BIND_STRAFE_RIGHT = 5,
    HG_BIND_ACTIVATE     = 6,
    HG_BIND_RELOAD       = 7,
    HG_BIND_CYCLE_HUD    = 8,
    HG_BIND_PICKUP       = 9,
    HG_BIND_DROP         = 10,
    HG_BIND_NEXT_MERC    = 11,
    HG_BIND_FOLLOW_MODE  = 12,
    HG_BIND_COUNT        = 13
} HG_BindAction;

/* Lightweight header stored at byte 0 of save_slot1..5.bin for instant named slot listing */
typedef struct {
    uint32_t magic;
    int32_t  map_num;
    int32_t  locn_idx;
    uint8_t  alive_count;
    uint8_t  num_players; /* 1..4 */
    uint8_t  reserved[2];
    char     map_name[48];
    char     timestamp[32];
} HG_SaveSlotHeader;

/* Return actions from hg_settings_handle_key / hg_settings_handle_click */
#define HG_SET_ACT_NONE       0
#define HG_SET_ACT_RESUME     1
#define HG_SET_ACT_MAINMENU   2
#define HG_SET_ACT_QUIT       3
#define HG_SET_ACT_SAVE       4
#define HG_SET_ACT_LOAD       5
#define HG_SET_ACT_ASPECT     6
#define HG_SET_ACT_DELETE     7
#define HG_SET_ACT_RESTART    8
#define HG_SET_ACT_WORLDMAP   9
#define HG_SET_ACT_LANG       10
#define HG_SET_ACT_DISCONNECT 11
#define HG_SET_ACT_FULLSCREEN 12
#define HG_SET_ACT_IMPORT     13

typedef struct {
    bool              open;
    int               page;             /* HG_SettingsPage */
    bool              load_only;        /* true when opened from Main Menu "Continue" (Load only, no Save) */
    bool              direct_saveload;  /* true when opened directly into Save/Load from in-game shortcut/button */
    bool              is_campaign;      /* true when in-game campaign mode (shows Return to World Map) */
    bool              is_training;      /* true when in-game training mode (hides Save / Load Game) */
    bool              net_active;       /* true when in an Online Multiplayer session */
    bool              net_is_host;      /* true when local player is the Online Multiplayer Host */
    int               selected_row;
    int               keys_profile;     /* 0..3 = Player 1..4, 4 = Common & P1 Char Shortcuts */
    int               pad_profile;      /* 0..3 = Player 1..4 Gamepad profile */
    int               pad_edit_col;     /* 0 = Primary slot, 1 = Alternate slot on HG_OPT_GAMEPAD */
    bool              listening_for_key;/* Waiting for next keypress to rebind */
    bool              listening_for_pad;/* Waiting for next gamepad button/trigger to rebind */
    int               save_slot;        /* 0..HG_MAX_SAVE_SLOTS-1 */
    int               save_btn;         /* load_only: 0=Load, 1=Back; full: 0=Save, 1=Load, 2=Delete, 3=Back */
    int               return_scene;
    int               num_gamepads;

    HG_CtrlType       player_ctrl[4];
    int               key_binds[4][HG_BIND_COUNT];     /* Individual per-player SDL_Keycode bindings */
    int               pad_binds[4][HG_BIND_COUNT];     /* Primary per-player gamepad button/trigger/axis bindings */
    int               pad_binds_alt[4][HG_BIND_COUNT]; /* Optional alternate per-player gamepad bindings (-1 = unassigned) */
    int               p1_char_keys[4];             /* Player 1 direct char select shortcuts (default 1..4) */
    int               quick_save_key;              /* Common Quick Save to Slot 1 shortcut (default F5) */
    int               quick_load_key;              /* Common Quick Load from Slot 1 shortcut (default F9) */

    HG_SaveSlotHeader slot_info[HG_MAX_SAVE_SLOTS];
    bool              slot_occupied[HG_MAX_SAVE_SLOTS];
    char              status_msg[80];
} HG_SettingsUI;

void hg_settings_init(HG_SettingsUI *ui, HG_Config *cfg);
void hg_settings_save_config(const HG_SettingsUI *ui, const HG_Config *cfg);
void hg_settings_refresh_slots(HG_SettingsUI *ui);
void hg_settings_open(HG_SettingsUI *ui, int current_scene, int initial_page, bool load_only, bool is_campaign, int num_gamepads);
void hg_settings_set_status(HG_SettingsUI *ui, const char *msg);
int  hg_settings_go_back(HG_SettingsUI *ui);

void hg_settings_reset_controls(HG_SettingsUI *ui, const HG_Config *cfg);
void hg_settings_reset_keys(HG_SettingsUI *ui, const HG_Config *cfg);
void hg_settings_reset_gamepad(HG_SettingsUI *ui, const HG_Config *cfg);

/* Match an SDL_Keycode against active human players (0..num_players-1). */
bool hg_settings_match_player_key(const HG_SettingsUI *ui, int sdl_keycode, int num_players,
                                  int *out_human_p, int *out_action);

/* Match a gamepad button/trigger/axis against active human players. */
int  hg_settings_match_pad_human(const HG_SettingsUI *ui, int pad_slot, int num_players);
int  hg_settings_get_pad_owner_strict(const HG_SettingsUI *ui, int pad_slot, int num_players);
bool hg_settings_match_gamepad_button(const HG_SettingsUI *ui, int pad_slot, int pad_btn, int num_players,
                                      int *out_human_p, int *out_action);
int  hg_settings_get_pad_bind(const HG_SettingsUI *ui, int human_p, int bind_action);
int  hg_settings_get_pad_bind_alt(const HG_SettingsUI *ui, int human_p, int bind_action);
bool hg_settings_pad_action_uses_input(const HG_SettingsUI *ui, int human_p, int bind_action, int pad_btn);
int  hg_settings_handle_pad_button(HG_SettingsUI *ui, HG_Config *cfg, int pad_btn);

/* Return 4-bit mask (bits 0..3) of characters controllable by pointer (Mouse / Mouse+Keys / Touch) */
uint8_t hg_settings_get_mouse_char_mask(const HG_SettingsUI *ui, int num_players);
/* Return 4-bit mask (bits 0..3) of characters specifically controlled by Mouse / Mouse+Keys */
uint8_t hg_settings_get_mouse_only_char_mask(const HG_SettingsUI *ui, int num_players);
/* Return 4-bit mask (bits 0..3) of characters specifically controlled by Touch Mode (HG_CTRL_TOUCH) */
uint8_t hg_settings_get_touch_char_mask(const HG_SettingsUI *ui, int num_players);
bool    hg_settings_has_touch_player(const HG_SettingsUI *ui, int num_players);

const char *hg_settings_map_name(int map_num);
const char *hg_settings_map_name_lang(int map_num, int lang);

int  hg_settings_handle_key(HG_SettingsUI *ui, HG_Config *cfg, int sdl_keycode);
int  hg_settings_handle_click(HG_SettingsUI *ui, HG_Config *cfg, int x640, int y420);
void hg_settings_handle_hover(HG_SettingsUI *ui, int x640, int y420);

void hg_settings_render(const HG_SettingsUI *ui, const HG_Config *cfg,
                        const uint8_t *front_fill_dat, size_t front_fill_sz,
                        const HG_Font *title_font, const HG_Font *small_font,
                        const uint8_t *phrasebook,
                        uint32_t *out_argb_640x420);

#endif /* HG_SETTINGS_H */
