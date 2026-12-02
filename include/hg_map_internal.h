#ifndef HG_MAP_INTERNAL_H
#define HG_MAP_INTERNAL_H

#include "hg_map3d.h"
#include "hg_assets.h"
#include "hg_audio.h"
#include "hg_endian.h"

/* Bitmasks for map_data1 (Equates.i:587-652) */
#define KEEP_FLOOR_BIT      0x00000001U
#define KEEP_BLOCK_BIT      0x00000002U
#define KEEP_WATER_BIT      0x00000004U
#define KEEP_PANEL_BIT      0x00000008U
#define KEEP_EXPLOSION_BIT  0x00000010U
#define KEEP_AUX_BIT        0x00000020U
#define KEEP_OPAQUE_BIT     0x00000040U
#define KEEP_INVISIBLE_BIT  0x00000080U
#define KEEP_PUSHABLE_BIT   0x00000100U

#define KEEP_FLOOR          0x00000601U
#define KEEP_BLOCK          0x0001F802U
#define KEEP_WATER          0x00060004U
#define KEEP_PANEL          0x00180008U
#define KEEP_EXPLOSION      0x00600010U
#define KEEP_VARIANT        0x0F800000U
#define KEEP_AUX            0xF0000020U
#define KEEP_PERSON         (KEEP_BLOCK | KEEP_VARIANT)

/* Bitmasks for map_data2 & map_data3 */
#define KEEP_2D_BLOCK       0x0000003FU
#define KEEP_QUESTION_BIT   0x00000400U
#define KEEP_AUX_DATA       0x000FF000U
#define KEEP_HATCH_TIME     0xFFF00000U
#define KEEP_ITEM_FIELDS    0x00FFFFFFU
#define KEEP_REMOVE_EGG     0x10000000U
#define KEEP_NO_MONSTER     0x20000000U
#define KEEP_NO_QUESTION    0x40000000U
#define KEEP_LIGHT_BIT      0x80000000U
#define KEEP_BLOCK_FALL     (KEEP_BLOCK | KEEP_PANEL | KEEP_OPAQUE_BIT | KEEP_PUSHABLE_BIT)

/* Lift direction states (Equates.i:370-375) */
#define LIFT_STOPPED        0
#define LIFT_GOING_UP       1
#define LIFT_GOING_DOWN     2
#define LIFT_AUTOMOVE_UP    3
#define LIFT_AUTOMOVE_DOWN  4

#define W_STRIDE  23
#define A_STRIDE  (23 * 23) /* 529 */

typedef struct {
    int8_t dfwd;   /* Steps forward (0..4) */
    int8_t dright; /* Steps right (-3..+3) */
    int8_t dup;    /* Steps up (+1, -1, 0) */
} FrustumCoord;

typedef struct {
    int8_t actual;
    int8_t back;
    int8_t side;
    int8_t below;
} ViewOffsetEntry;

extern const FrustumCoord    k_frustum_coords[67];
extern const ViewOffsetEntry k_view_offsets[67];

uint8_t hg_map_rotate_block_code(uint8_t dir, uint8_t blk);
uint8_t hg_map_rotate_aux_code(uint8_t dir, uint8_t aux);
void    hg_map_place_player_head_in_map(HG_MapWorld *w, int p_idx, bool insert);
void    hg_map_mark_seen_cells(HG_MapWorld *w, HG_PlayerState *p, const uint32_t view1[67], const int32_t cell_indices[67]);
void    hg_map_check_floor_pad(HG_MapWorld *w, uint32_t cell_idx, bool pushed, HG_ScrollyState *scrolly);
bool    hg_map_move_pushable_cell(HG_MapWorld *w, uint32_t old_idx, uint32_t new_idx, HG_ScrollyState *scrolly);
bool    hg_map_execute_step_move(HG_MapWorld *w, int p_idx, int move_action, bool auto_move, HG_ScrollyState *scrolly);
void    hg_map_recalc_player_weight(const HG_MapWorld *w, HG_PlayerState *p);

#endif /* HG_MAP_INTERNAL_H */
