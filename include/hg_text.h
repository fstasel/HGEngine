#ifndef HG_TEXT_H
#define HG_TEXT_H

#include "hg_video.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* blit_text bytecode opcodes (Macros.i:77-88) */
#define HG_TEXT_ENDTEXT     0
#define HG_TEXT_ENDPHRASE   245
#define HG_TEXT_PHRASEBOOK  246
#define HG_TEXT_CENTREON    247
#define HG_TEXT_SETPEN      248
#define HG_TEXT_SUBSCRIPT   249
#define HG_TEXT_SUPERSCRIPT 250
#define HG_TEXT_ABSPOS      251
#define HG_TEXT_CENTRE      252
#define HG_TEXT_ALIGN       253
#define HG_TEXT_NEWLINE     254
#define HG_TEXT_RELPOS      255

/* Parsed font descriptor corresponding to text_struct in Macros.i */
typedef struct {
    const uint8_t *glyph_data;       /* Base pointer to Glyph 0 (' ', ASCII 32) pixel data */
    uint16_t       width;            /* Glyph cell width in pixels (16, 32, 48, 64) */
    uint16_t       height;           /* Glyph cell height in pixels (6, 8, 16, 22, 33, 44, 66) */
    uint16_t       mask_plane;       /* Mask plane index (0..5, or 6 = no mask) */
    uint16_t       num_planes;       /* Total bitplanes stored per glyph (including mask if mask > 0) */
    uint8_t        spacing;          /* 0 = fixed width, 1 = proportional (uses widths[]) */
    uint8_t        clip;             /* 0 = no clip, 1 = clip to canvas window */
    uint8_t        plane_op[6];      /* Per-plane draw action: 0=NO_DRAW, 1=COPY, 2=CLEAR, 3=SET */
    uint8_t        widths[140];      /* Proportional character advance widths for ASCII 32..171 */
} HG_Font;

/* Parse an Amiga binary text_struct header from raw font bytes.
 * Automatically reads the 32-bit big-endian data offset at +0 (300, 160, or 150)
 * so all 5 Hired Guns font formats decode bit-accurately!
 */
void hg_font_from_amiga(HG_Font *font, const uint8_t *font_bytes);

/* Equivalent of TEXT_COLOUR macro (Macros.i:218):
 * Sets plane_op[0..4] to HG_BOB_SET (3) if the corresponding bit of pen_color5 is 1,
 * or HG_BOB_CLEAR (2) if 0.
 */
void hg_font_set_color5(HG_Font *font, uint8_t pen_color5);

/* Equivalent of SETPEN (248) across all 6 planes (0..5) */
void hg_font_set_color6(HG_Font *font, uint8_t pen_color6);

/*
 * Exact C11 port of blit_text (Sources/Miscroutines.s:1564-1927).
 * Renders a Hired Guns bytecode text stream onto canvas using font and optional phrasebook.
 * Supports recursive PHRASEBOOK (246) / ENDPHRASE (245) expansion, CENTRE (252), CENTREON (247),
 * ABSPOS (251), RELPOS (255), NEWLINE (254), ALIGN (253), SETPEN (248), SUPERSCRIPT (250),
 * SUBSCRIPT (249), foreign character remapping (129..225), and Static screen scale/yoffset.
 */
int hg_blit_text(const HG_BobCanvas *canvas,
                 HG_Font *font,
                 const uint8_t *text_stream,
                 const uint8_t *phrasebook,
                 int16_t x,
                 int16_t y,
                 uint16_t d6_mask,
                 int16_t scale,
                 int16_t yoffset);

/* Number formatting helpers matching Miscroutines.s:3334-3505 */
void hg_itoa_wu(uint16_t val, char out5[5]);  /* 5 chars right-aligned, leading spaces */
void hg_itoa_wuz(uint16_t val, char out5[5]); /* 5 chars right-aligned, leading zeroes */
void hg_itoa_3u(uint16_t val, char out3[3]);  /* 3 chars with leading zeroes */
void hg_itoa_bu(uint16_t val, char out2[2]);  /* 2 chars with leading zeroes */

/*
 * 50Hz Middle Scrolly Ticker State & Engine (Sources/ColdStartup.s:3096-3555).
 * Drives the 384x9x2 (864-byte) planar ticker between the top and bottom viewports.
 */
#define HG_SCROLLY_QUEUE_MAX 16

typedef struct {
    uint8_t        buffer[2 * 48 * 9]; /* 384x9x2 non-interleaved bitplanes (432B/plane) */
    const uint8_t *msg_queue[HG_SCROLLY_QUEUE_MAX];
    int            queue_head;
    int            queue_count;
    const uint8_t *curr_ptr;           /* Current read pointer in active message */
    const uint8_t *ret_name_ptr;       /* Saved return pointer when streaming a mercenary's name */
    uint16_t       ch_width;           /* Remaining pixel shifts for current character */
    uint8_t        colr;               /* Active 2-bit color index (1=$DC3, 2=$FF0, 3=$C52) */
    uint8_t        scrolly_on;         /* Idle row counter (12 = all 6 rows of both planes empty) */
    uint16_t       random_num;         /* PRNG state for \x1b5 random player selection */
    uint16_t       players_alive;      /* Count of talk-capable active players (0..4) */
    const char    *player_names[4];    /* Fixed squad names for direct \x1bp1..4 (scrolld_pl1..4) */
    const char    *active_names[4];    /* Compacted talk-capable names for \x1b1..4 and \x1b5 (scroll_pl1..4) */
    int            lang;               /* Active language index (0=ENG, 1=FRE, 2=GER, 3=ITA, 4=SPA, 5=TUR) */
    uint8_t        tr_bufs[HG_SCROLLY_QUEUE_MAX][160]; /* Translated message buffers for queued slots */
} HG_ScrollyState;

void hg_scrolly_init(HG_ScrollyState *s, const char *p1, const char *p2, const char *p3, const char *p4);
void hg_scrolly_sync_active_players(HG_ScrollyState *s, const char * const active_names[4], int num_active);
bool hg_scrolly_push_msg(HG_ScrollyState *s, const uint8_t *msg);
void hg_scrolly_tick(HG_ScrollyState *s, const HG_Font *game_font);

#endif /* HG_TEXT_H */
