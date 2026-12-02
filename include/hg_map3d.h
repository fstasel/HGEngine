#ifndef HG_MAP3D_H
#define HG_MAP3D_H

#include "hg_config.h"
#include "hg_video.h"
#include "hg_text.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Map Grid Constants (Equates.i) */
#define HG_MAP_WIDTH       23
#define HG_MAP_DEPTH       23
#define HG_MAP_HEIGHT      20
#define HG_MAP_FLOOR_AREA  (HG_MAP_WIDTH * HG_MAP_DEPTH) /* 529 cells */
#define HG_MAP_TOTAL_CELLS (HG_MAP_FLOOR_AREA * HG_MAP_HEIGHT) /* 10,580 cells */
#define HG_MAP_CELL_SIZE   4
#define HG_MAP_PART_SIZE   43240 /* 10,580 * 4 + 2 * (23 * 5 * 4) */

/* Player Actions (Controls&Movement.s) */
#define HG_ACT_NONE          0
#define HG_ACT_FORWARD       1
#define HG_ACT_BACKWARD      2
#define HG_ACT_TURN_LEFT     3
#define HG_ACT_TURN_RIGHT    4
#define HG_ACT_ACTIVATE      5
#define HG_ACT_RELOAD        6
#define HG_ACT_VIEW_WIN      9
#define HG_ACT_STORE_WIN     10
#define HG_ACT_VDU_WIN       11
#define HG_ACT_STATS_WIN     12
#define HG_ACT_STEP_RIGHT    13
#define HG_ACT_STEP_LEFT     14
#define HG_ACT_PICK_UP       15
#define HG_ACT_SET_TEAM      16
#define HG_ACT_USE_ITEM      17
#define HG_ACT_SUMMON_INFO   19
#define HG_ACT_LOCK_VDU      20
#define HG_ACT_LEAVE_INFO    21
#define HG_ACT_PICKUP_INVEN  22
#define HG_ACT_DROP_ITEM     23
#define HG_ACT_DROP_INVEN    24
#define HG_ACT_THROW_G       25
#define HG_ACT_THROW_G4      26
#define HG_ACT_THROW_G3      27
#define HG_ACT_THROW_G2      28
#define HG_ACT_THROW_G1      29
#define HG_ACT_PUSH_BLOCK    31
#define HG_ACT_PULL_BLOCK    32

/* Per-Player Runtime State (Equates.i:1024-1178) */
typedef struct {
    uint8_t  xpos;           /* 0..22 (West -> East) */
    uint8_t  ypos;           /* 0..22 (North -> South) */
    uint8_t  scroll_x;       /* DTS auto-mapper camera X (4..18) */
    uint8_t  scroll_y;       /* DTS auto-mapper camera Y (2..20) */
    uint8_t  floor;          /* 0..19 (Bottom -> Top) */
    uint8_t  direction;      /* 0=North, 1=East, 2=South, 3=West */
    uint16_t window_type;    /* 0=3D View, 1=Store/Inv, 2=DTS VDU, 3=Stats, 6=Item Info, 7=Exited */
    uint16_t in_team;        /* 1 = following team leader */
    int16_t  view_xoffset;   /* 0 or 160 */
    int16_t  view_yoffset;   /* 0 or 105 */
    uint16_t player_num;     /* 0..3 */
    uint16_t head_images;    /* 32, 36, 40, 44 */
    uint16_t seen_bit_num;   /* 6, 7, 8, 9 */
    uint32_t cell_idx;       /* floor * 529 + ypos * 23 + xpos */
    bool     dts_farsight;   /* true = show full 2D map even if unseen */

    /* Stats & Inventory */
    char     name[17];
    uint8_t  gender;
    uint8_t  race;
    uint8_t  char_class;
    uint16_t fitness;        /* 0..65535 */
    uint16_t physique;
    uint16_t agility;
    uint16_t experience;
    uint32_t weight;         /* in grams */
    uint8_t  using_item;     /* 1-based item ID in hand */
    uint8_t  using_damage;
    uint8_t  using_ammo;
    uint8_t  using_outlined;
    uint8_t  inven_posn;     /* Scroll offset in backpack */
    uint8_t  store_items[30];/* 1-based item IDs in backpack */
    uint8_t  store_damage[30];
    uint8_t  store_ammo[30];
    uint8_t  store_outlined[30]; /* Newly picked-up highlight halo (inven_item_outlined) */

    /* In-viewport warning/door notification overlays (Drawviews.s:713-895, 1076-1230, 50Hz countdowns) */
    uint16_t lock_count;         /* >0: draw LOCKED (lock_key==0) or REQUIRES+icon (lock_key!=0) */
    uint8_t  lock_key;           /* 1-based required key item ID */
    uint16_t used_count;         /* >0: draw USING+icon (used_key) */
    uint8_t  used_key;           /* 1-based key item ID used to unlock */
    uint16_t noroom_count;       /* >0: draw NO ROOM warning */
    uint16_t noammo_count;       /* >0: draw NO AMMO warning */
    uint16_t heavy_count;        /* >0: draw TOO HEAVY warning (heavy_bob=40) */
    uint16_t drowning_count;     /* >0: draw DROWNING warning (drowning_bob=66) */
    uint16_t blocked_count;      /* >0: draw BLOCKED warning (blocked_bob=59) */
    uint16_t blocked2_count;     /* >0: draw BLOCKED2 warning (blocked2_bob=60) */
    uint16_t invalid_count;      /* >0: draw INVALID warning (invalid_bob=61) */
    uint16_t active_count;       /* >0: draw ACTIVE sentry notification (active_bob=6 in exgfx) */
    uint16_t underwater_count;   /* Seconds spent submerged in deep water (>= 2) */
    uint16_t water_fall;         /* Deep-water slow sinking countdown (0..2) */
    uint32_t fall_damage;        /* Accumulated fall damage while falling (Main.s:4080-4094) */
    uint16_t poisoned;           /* Flash state for poisoned_bob (67) */
    uint16_t poisoned_strength;  /* Active poison strength (mdfn_poison * 655) */
    int16_t  poisoned_count;     /* Ticks until next poison damage tick */
    uint16_t poisoned_count_store;/* Period between poison ticks (= physique) */
    uint16_t poisoned_total;     /* Pending poison HP loss */
    uint16_t icon_weights_dur;   /* Remaining ticks for Granite/Titanium Strength (icon2_bob=47) */
    uint16_t spell_weights;      /* Temporary physique bonus added by Granite/Titanium Strength */
    uint16_t icon_immu_dur;      /* Remaining ticks for Immunity (icon5_bob=50) */
    uint16_t spell_immu;         /* Non-zero while immune to poison */
    uint16_t icon_shield_dur;    /* Remaining ticks for Shield/FireShield (icon1_bob=46) */
    uint16_t spell_shield;       /* 86=FireShield, 87=Shield (divides damage by 8 & glows color 6!) */
    uint16_t icon_wings_dur;     /* Remaining ticks for Feather Fall (icon3_bob=48) */
    uint16_t spell_wings;        /* 24=Feather Fall (sets weight=0) */
    uint16_t icon_water_dur;     /* Remaining ticks for Gills/Water Tight (icon4_bob=49) */
    uint16_t spell_water;        /* 97=Gills (water breathing), 100=Water Tight */
    uint8_t  fire_white;         /* >0: draw player figure in solid white when hurt (Drawviews.s:3582) */
    bool     tooheavy;           /* True when weight/140 > physique */
    uint32_t path[20];           /* 20-cell breadcrumb history for follow_leader (Controls&Movement.s:8044) */
    uint32_t old_cell_idx;       /* Previous cell_idx for lay_path */
    uint16_t claw_count;         /* >0: draw claws_bob melee slash overlay */
    uint16_t bigclaw_count;      /* >0: draw bigclaws_bob heavy melee slash overlay */
    uint8_t  claw_xoff;          /* Random 0..127 horizontal slash offset */
    uint16_t monster_attacking;  /* >0: draw close-up attack1/attack2 monster sprite */
    uint8_t  fire_flash_dur;     /* >0: brief weapon/damage screen flash */
    uint8_t  fire_flash_col;     /* 0..31 palette flash color (0 = none) */
    uint8_t  fire_anim;          /* 1..3 = GameChip fireeffects muzzle flare index (0 = idle) */
    int8_t   fire_duration;      /* Remaining weapon fire animation ticks (12.5Hz) */
    uint8_t  fire_frame;         /* 0..4 muzzle flare sprite frame */
    uint8_t  fire_dist;          /* 0..3 target distance for bullet impact splat */
    uint8_t  fire_splat;         /* 1 = show muzzle_hit bullet splat */
    uint8_t  fire_accuracy;      /* Jitter spread from itemgun_accuracy */
    int16_t  fire_x;             /* Current flare jitter X */
    int16_t  fire_y;             /* Current impact splat jitter Y (muzzle_hit only) */
    uint16_t fire_colour;        /* Amiga 12-bit $RGB from item_animcolour */
    bool     fire_visible;       /* True ONLY on the player's active (tick & 3) == p VBlank slot! */
    bool     fire_ricochet;      /* True = disable wall/door ricochet & clash SFX (energy/laser/flame guns) */
    bool     fire_against_door;  /* True = bullet ray hit a closed door (plays metallic clash ExtraSfx #11) */
    uint8_t  fire_dist_vol;      /* 8..63 distance-attenuated volume for muzzle_hit ricochet/clash/thud */
    uint16_t old_fitness_band;   /* fitness / 6000 band (0..10) for under-attack party chat triggers */
    int8_t   inven_swap_ticks;   /* 6..0 countdown for smooth backpack <-> hand swap animation */
    int8_t   inven_swap_dir;     /* 1 = backpack->hand, -1 = hand->backpack, 2 = swap both */
    uint8_t  inven_swap_old_id;  /* Previous item ID sliding during 2-way swap */
    int8_t   inven_scroll_px;    /* Smooth vertical pixel offset (+-14..0) when scrolling backpack */
    uint8_t  fitness_flash_dur;  /* >0: flashes health bar starburst sprite (ColdStartup.s:1761) */
    bool     fitness_flash_vis;  /* True ONLY on player's active (tick & 3) == p VBlank slot! */
    int16_t  throw_grenade;      /* 0..3 selected grenade throw distance (Controls&Movement.s:4664) */
    bool     dead;               /* true = dead_flag (forces window_type == 5 R.I.P.) */
    bool     tab_interacted;     /* true = user interacted inside non-0 HUD tab so next Cycle HUD returns to View (0) */
} HG_PlayerState;

#define HG_MAX_MONSTERS   93
#define HG_MAX_EXPLOSIONS 32
#define HG_MAX_GRENADES   16
#define HG_MAX_SENTRIES   16

typedef struct {
    bool     active;
    uint32_t cell_idx;
    uint8_t  dir;                /* 0=N, 1=E, 2=S, 3=W */
    uint8_t  type;               /* 1-based item ID (30=UNI-D, 33=MULTI-D) */
    uint8_t  density;            /* 1-based fireball density (2 -> density 1) */
    uint16_t rounds;
    int16_t  delay;              /* Ticks remaining before active (starts at 500, -10 per 10 ticks) */
    uint16_t fitness;            /* 0..65535 */
    uint16_t physique;           /* 500 */
    int16_t  turn_count;         /* Starts at 50; when 0, turns 90 deg CW & resets to 60 then -10 */
    uint8_t  turn_flag;          /* 0=UNI-D, 1=MULTI-D */
    uint8_t  shoot_players;      /* 1=shoots players as well as monsters */
    uint8_t  range;              /* 8 (scans range+1 = 9 cells ahead) */
    uint8_t  owner;              /* 1..4 (1-based player index) */
    uint8_t  white;              /* 1=hit-flashing solid white (bit 27 in map_data1) */
} HG_Sentry;

typedef struct {
    bool     active;
    uint32_t cell_idx;
    uint8_t  dir;                /* 0=N, 1=E, 2=S, 3=W */
    uint8_t  type;               /* 0=explosive (blk 22), 1=stun (blk 23) */
    int16_t  xvel;               /* remaining horizontal steps (0..3 for thrown, -1 for launcher) */
    int16_t  yvel;               /* vertical velocity (-5,-20,-16,-9 for thrown, -1000 for launcher) */
    int16_t  height;             /* 0..31 height in cell (<0 drops floor or hits floor) */
    uint16_t radius;
    uint8_t  fire[6];            /* N, E, S, W, Down, Up fireball densities */
    uint8_t  owner;              /* 0..3 player index */
} HG_Grenade;

typedef struct {
    bool     active;
    uint8_t  mdfn_idx;           /* 0..79 index into monsters_defns */
    uint32_t cell_idx;           /* floor * 529 + ypos * 23 + xpos */
    uint16_t fitness;            /* 0..65535 */
    uint8_t  dir;                /* 0=N, 1=E, 2=S, 3=W */
    uint8_t  xpos, ypos, floor;
    int8_t   speed_cnt;
    uint8_t  white_flash;        /* >0 = flash solid bright white */
    uint8_t  stun_cnt;
    uint8_t  dying_ticks;        /* >0 = lethal hit highlight countdown before collapsing into corpse */
} HG_Monster;

typedef struct {
    bool     active;
    uint32_t cell_idx;
    int8_t   dir;                /* -1=stationary, 0=N, 1=E, 2=S, 3=W, 4=Down, 5=Up */
    uint8_t  speed;
    uint8_t  count;
    int8_t   density;            /* 0..3 (explosion1..4_bob) */
    uint8_t  decay;              /* 0=no decay, 1=decay, 2=vanish */
    int8_t   flameback;          /* opposite direction to avoid bouncing straight back */
} HG_Explosion;

/* Complete Loaded 3D Map & Runtime World State */
typedef struct {
    int       map_num;               /* 1..47 */
    uint8_t  *raw_file;              /* 157,738-byte unpacked map buffer (locn + map) */
    size_t    raw_size;
    uint8_t  *locn_base;             /* raw_file + 0 (542 bytes) */
    uint8_t  *map_base;              /* raw_file + 542 (157,196 bytes) */
    uint8_t  *horizons;              /* map_base + 666 (4 * 576 bytes) */
    uint8_t  *text_triggers;         /* map_base + 2970 (50 * 6 bytes) */
    uint8_t  *text_mesgs;            /* map_base + 3274 (3072 bytes) */
    uint8_t  *buttons;               /* map_base + 8398 (32 * 28 bytes) */
    uint8_t  *lifts;                 /* map_base + 9294 (32 * 10 bytes) */
    uint8_t  *doors;                 /* map_base + 9616 (32 * 12 bytes) */
    uint8_t  *pushables;             /* map_base + 10002 (32 * 6 bytes: posn.w, cell.l) */
    uint8_t  *texts;                 /* map_base + 10196 (36 * 480 bytes) */
    uint8_t  *map_data1;             /* map_base + 27936 (42,320 bytes) */
    uint8_t  *map_data2;             /* map_data1 + 43240 */
    uint8_t  *map_data3;             /* map_data1 + 86480 */

    uint8_t   style_num;             /* 0..5 from locn_style (+533) */
    uint8_t   sky_num;               /* 0..4 from locn_sky (+532) */
    uint8_t   mons1_num;             /* 0..19 from locn_mons1 (+530) */
    uint8_t   mons2_num;             /* 0..19 from locn_mons2 (+531) */
    uint8_t   atmos_num;             /* 0..7 from locn_atmos (+529) */
    uint8_t   exit_pos[3];           /* xpos, ypos, floor */

    int             lift_timer;      /* 50Hz tick counter for move_lifts (fires every 50 ticks) */
    int             door_timer;      /* 50Hz tick counter for move_doors (fires every 6 ticks) */
    int             mons_timer;      /* 50Hz tick counter for move_monsters (fires every 10 ticks) */
    int             expl_timer;      /* 50Hz tick counter for move_fireballs (fires every 10 ticks) */
    int             hatch_timer;     /* 50Hz tick counter for hatch_eggs (fires every 5 ticks) */
    int             fall_timer;      /* 50Hz tick counter for stuff_falls (fires every 6 ticks) */
    int             water_timer;     /* 50Hz tick counter for move_water */
    int             drown_timer;     /* 50Hz tick counter for drowning (fires every 50 ticks) */
    int             auto_timer;      /* 50Hz tick counter for follow_leader (fires every 10 ticks) */
    uint16_t        water_direction; /* 0 = dropping, 1 = rising (Main.s:4526-4532) */
    uint16_t        leader1;         /* 1..4 = current team leader (1-based, 0 = none) */
    bool            mission_complete;/* True when all living players have reached window_type == 7 */
    bool            all_dead;        /* True when all 4 players have died */
    bool            is_ocs;          /* True when running OCS/ECS 32-color asset profile */
    uint8_t         completed_locns[32]; /* Persistent World Map completed node flags */
    uint32_t        game_ticks;      /* Total 50Hz ticks elapsed in mission */
    uint32_t        rng_state;
    uint32_t        session_seed;    /* Unique seed identifying this mission session */
    bool            on_a_lift;       /* True while a player is riding an active lift */
    bool            was_on_lift;
    int             squad_ids[4];    /* Selected Characters.dat indices (0..11) for P1..P4 */

    /* Working copies of StyleXX.gfx and Misc.gfx with monster & mercenary figures patched in */
    uint8_t  *style_gfx;
    size_t    style_gfx_sz;
    uint8_t  *misc_gfx;
    size_t    misc_gfx_sz;
    uint8_t   attack1[2592];         /* Monster 1 close-up melee attack BOB */
    uint8_t   attack2[2592];         /* Monster 2 close-up melee attack BOB */
    bool      has_attack1;
    bool      has_attack2;
    uint8_t  *atmos_sfx;             /* Decrunched Atmos/AtmosXX.sfx IFF 8SVX */
    size_t    atmos_sfx_sz;
    uint8_t  *water_sfx;             /* Decrunched Atmos/Water.sfx IFF 8SVX */
    size_t    water_sfx_sz;
    const uint8_t *items_table;      /* GameFast.dat + 103308 (286-byte item definitions) */
    size_t         items_table_sz;
    const uint8_t *monsters_defns;   /* GameFast.dat + 141960 (80 * 22-byte monster definitions) */
    size_t         monsters_defns_sz;
    const uint8_t *ex_gfx;           /* GameFast.dat + 143720 (11,692 B: grenade_bob, stungrenade_bob, sentry1..4_bob, active_bob) */
    size_t         ex_gfx_sz;
    const uint8_t *mesgs_table;      /* GameFast.dat + 135912 (6,048 B: 25 party conversation message banks) */
    size_t         mesgs_table_sz;
    const uint8_t *game_chip;        /* GameChip.dat (49,880 B: miscsfx + mouse sprites + fireeffects) */
    size_t         game_chip_sz;

    bool           is_action_game;   /* True in Short Action or Training mode -> enables countdown timer */
    bool           is_training_game; /* True in Training mode */
    bool           is_campaign_game; /* True in Campaign mode -> enables Return to World Map */
    int            action_time_ticks;/* Remaining 50Hz ticks in Short Action */
    int16_t        at_trip1;         /* Tens digit (0..9) of Short Action odometer timer (Main.s:5106) */
    int16_t        at_trip2;         /* Units digit (0..9) of Short Action odometer timer (Main.s:5108) */
    int16_t        at_trip3;         /* 50Hz countdown (600 ticks = 12.0s per unit) (Main.s:5110) */
    int16_t        at_trip1_rot;     /* Rolling vertical byte offset (-224..0, steps +8/tick) (ColdStartup.s:1367) */
    int16_t        at_trip2_rot;     /* Rolling vertical byte offset (-224..0, steps +8/tick) (ColdStartup.s:1389) */
    bool           action_time_up;   /* True when Short Action countdown reaches 00 */
    int            party_chat_timer; /* 50Hz countdown for periodic party banter (Bank 4) */

    HG_Monster     monsters[HG_MAX_MONSTERS];
    HG_Explosion   explosions[HG_MAX_EXPLOSIONS];
    HG_Grenade     grenades[HG_MAX_GRENADES];
    HG_Sentry      sentries[HG_MAX_SENTRIES];
    int            num_players;      /* 1..4 human players (3 = 2 top + 1 bottom-centered viewport!) */
    int            active_player;    /* 0..3 (P1 active char: 0..3 in 1P, 0..1 in 2P, 0 in 3P/4P) */
    int            active_player2;   /* 2..3 (P2 active char in 2P mode) */
    uint8_t        mouse_char_mask;  /* Bitmask (bits 0..3) of characters controllable by mouse */
    uint8_t        shake_power;      /* Exact Main.s:4604-4657 screen shake step index (1..40, 0=inactive) */
    int16_t        shake_y;          /* Current vertical scanline offset (-14..+16) during explosion/block shake */
    HG_PlayerState players[4];
} HG_MapWorld;

/* Configure 1P..4P multiplayer layout (3P centers bottom viewport at x=80 and deactivates 4th char) */
void hg_map_set_num_players(HG_MapWorld *w, int num_players);

/* Bind GameFast.dat tables (items + monsters_defns) and immediately hatch initial (time==0) eggs! */
void hg_map_bind_game_fast(HG_MapWorld *world, const uint8_t *game_fast, size_t game_fast_sz);
/* Bind GameChip.dat (for CD32 fireeffects muzzle flare & bullet impact sprites at +34112) */
void hg_map_bind_game_chip(HG_MapWorld *world, const uint8_t *game_chip, size_t game_chip_sz);

/* Combat, Monster AI, Fireball/Explosion & Ambient Audio hooks (src/hg_combat.c) */
bool hg_combat_hatch_egg(HG_MapWorld *w, uint32_t cidx, bool play_sfx);
void hg_combat_tick_eggs(HG_MapWorld *w);
void hg_combat_tick_white_flash(HG_MapWorld *w);
void hg_combat_tick_monsters(HG_MapWorld *w, HG_ScrollyState *scrolly);
void hg_combat_tick_sentries(HG_MapWorld *w, HG_ScrollyState *scrolly);
void hg_combat_tick_sentries_fall(HG_MapWorld *w, HG_ScrollyState *scrolly);
void hg_combat_tick_monsters_fall(HG_MapWorld *w, HG_ScrollyState *scrolly);
void hg_combat_damage_inventory(HG_MapWorld *w, int p_idx, uint32_t raw_dmg);
void hg_combat_water_damage_items(HG_MapWorld *w, int p_idx);
void hg_combat_tick_grenades(HG_MapWorld *w, HG_ScrollyState *scrolly);
void hg_combat_tick_explosions(HG_MapWorld *w, HG_ScrollyState *scrolly);
void hg_combat_spawn_explosion(HG_MapWorld *w, uint32_t cidx, int8_t dir, uint8_t speed,
                               int8_t density, uint8_t decay, int8_t flameback, HG_ScrollyState *scrolly);
bool hg_combat_throw_grenade(HG_MapWorld *w, int p_idx, int dist_idx, HG_ScrollyState *scrolly);
bool hg_combat_fire_weapon(HG_MapWorld *w, int p_idx, HG_ScrollyState *scrolly);
bool hg_combat_reload_weapon(HG_MapWorld *w, int p_idx, HG_ScrollyState *scrolly);
void hg_combat_damage_player(HG_MapWorld *w, int p_idx, uint32_t raw_dmg, bool is_melee,
                             bool do_screen_flash, bool raw_is_decr, HG_ScrollyState *scrolly);
bool hg_combat_damage_monster_at(HG_MapWorld *w, uint32_t cidx, uint32_t raw_dmg, bool raw_is_decr, int attacker_p_idx);
bool hg_combat_finalize_dying_monster_at(HG_MapWorld *w, uint32_t cidx);
bool hg_combat_damage_sentry_at(HG_MapWorld *w, uint32_t cidx, uint32_t raw_dmg, bool raw_is_decr);
void hg_combat_test_mine(HG_MapWorld *w, int p_idx, HG_ScrollyState *scrolly);
void hg_combat_push_party_mesg(HG_MapWorld *w, int bank_id, HG_ScrollyState *scrolly);
void hg_combat_update_ambient(HG_MapWorld *w);
int  hg_combat_cell_vol(const HG_MapWorld *w, uint32_t cidx);
void hg_combat_play_cell_sfx(const HG_MapWorld *w, uint32_t cidx, int bank, int sample,
                             int channel, int period, int jitter);

/* Load and initialize a 3D map (e.g. map_num = 1 -> "Maps/01.map"), including its matching
 * Styles/StyleXX.gfx and MonstersGfx/MonsterXX.gfx, and spawn the 4 mercenaries at pl1..4_pos!
 * squad_char_ids (optional, 4 ints in 0..11) selects which Characters.dat entries to use.
 */
bool hg_map_load(const HG_Config *cfg,
                 HG_MapWorld *world,
                 int map_num,
                 const uint8_t *base_misc_gfx, size_t base_misc_sz,
                 uint8_t * const char_figs[4], const size_t char_fig_sz[4],
                 const uint8_t *characters_dat, size_t characters_sz,
                 const int squad_char_ids[4]);

bool hg_map_load_ex(const HG_Config *cfg,
                    HG_MapWorld *world,
                    int map_num,
                    const uint8_t *base_misc_gfx, size_t base_misc_sz,
                    uint8_t * const char_figs[4], const size_t char_fig_sz[4],
                    const uint8_t *characters_dat, size_t characters_sz,
                    const int squad_char_ids[4],
                    uint32_t initial_seed);

void hg_map_free(HG_MapWorld *world);

/* Read/Write 32-bit big-endian cells in map_data1, map_data2, map_data3 */
uint32_t hg_map_get_cell1(const HG_MapWorld *w, uint32_t cell_idx);
uint32_t hg_map_get_cell2(const HG_MapWorld *w, uint32_t cell_idx);
uint32_t hg_map_get_cell3(const HG_MapWorld *w, uint32_t cell_idx);
void     hg_map_set_cell1(HG_MapWorld *w, uint32_t cell_idx, uint32_t val);
void     hg_map_set_cell2(HG_MapWorld *w, uint32_t cell_idx, uint32_t val);
void     hg_map_set_cell3(HG_MapWorld *w, uint32_t cell_idx, uint32_t val);

/* Execute a player action (HG_ACT_FORWARD, BACKWARD, TURN_LEFT, TURN_RIGHT, STEP_LEFT, STEP_RIGHT,
 * ACTIVATE, VIEW_WIN, STORE_WIN, VDU_WIN, STATS_WIN, etc.) with authentic collision, stairs, doors,
 * floor pressure pads, wall switches, lifts & gravity!
 */
bool hg_map_player_action(HG_MapWorld *w, int player_idx, int action, HG_ScrollyState *scrolly);
bool hg_map_player_facing_button_or_block(const HG_MapWorld *w, int player_idx, bool *out_is_button, bool *out_is_pushable);

/* Run 50Hz world tick (gravity / falling players, animated doors, elevators/lifts, proximity text triggers) */
void hg_map_tick_50hz(HG_MapWorld *w, int tick, HG_ScrollyState *scrolly);

#define HG_TOUCH_ZONE_NONE    0
#define HG_TOUCH_ZONE_INSTANT 1
#define HG_TOUCH_ZONE_CENTER  2 /* 3D center: Tap = Fire/Push, Hold = Reload/Pull */
#define HG_TOUCH_ZONE_LOOT    3 /* Bottom-left HUD icon: Tap = Strafe Left, Hold = Loot */
#define HG_TOUCH_ZONE_ALT_RMB 4 /* Store right slot / DTS map: Tap = LMB, Hold = RMB */
#define HG_TOUCH_ZONE_INVEN   5 /* Store/Inventory pane: Slide up/down = Scroll, Tap = Click */

/* Hit-test a click at (screen_x, screen_y) in 320x256 in-game space and dispatch the action!
 * Returns the player index (0..3) whose viewport was clicked, or -1 if outside viewports.
 */
int hg_map_handle_click(HG_MapWorld *w, int screen_x_320, int screen_y_256, bool right_button,
                        HG_ScrollyState *scrolly);
int hg_map_handle_click_ex(HG_MapWorld *w, int screen_x_320, int screen_y_256, bool right_button,
                           HG_ScrollyState *scrolly, int *out_action);

int hg_map_classify_touch_zone(const HG_MapWorld *w, uint8_t touch_char_mask,
                               int screen_x_320, int screen_y_256, int *out_p_idx);

/* Return authentic Amiga hardware mouse sprite index (0..18 from GameChip.dat) for (screen_x_320, screen_y_256)
 * matching get_sprite_image0 & win0..6_gadgets in Sources/ColdStartup.s:2379-2877.
 */
int hg_map_get_cursor_sprite(const HG_MapWorld *w, int screen_x_320, int screen_y_256);

/* Render all 4 player viewports (3D Frustum / Inventory / DTS 2D Auto-Mapper / Character Stats),
 * 50Hz Scrolly Ticker, and Bottom Overscan Logo into a 320x256 ARGB8888 frame!
 */
void hg_map_render_frame(HG_MapWorld *w,
                         const uint8_t *game_fast, size_t game_fast_sz,
                         const uint8_t *items_gfx, size_t items_gfx_sz,
                         const HG_Font *game_font,
                         const uint8_t *phrasebook,
                         const HG_ScrollyState *scrolly,
                         int frame_tick,
                         uint32_t *out_argb_320x256);

void hg_map_render_action_timer_lores(const HG_MapWorld *w, uint32_t *out_argb_320x256);

/* Rebuild all dynamic entity occupancy blocks (players, monsters, sentries, explosions) in map_data1
 * from their authoritative struct arrays so network world sync never leaves ghost/fake characters in the map! */
void hg_map_resync_entities_in_map(HG_MapWorld *w);
void hg_map_place_player_head_in_map(HG_MapWorld *w, int p_idx, bool insert);
void hg_map_recalc_player_weight(const HG_MapWorld *w, HG_PlayerState *p);

#endif /* HG_MAP3D_H */
