#ifndef HG_VIDEO_H
#define HG_VIDEO_H

#include "hg_config.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Per-plane draw actions matching Macros.i (lines 43-47) */
#define HG_BOB_NO_DRAW 0
#define HG_BOB_COPY    1
#define HG_BOB_CLEAR   2
#define HG_BOB_SET     3
#define HG_BOB_CLEAR2  4

/* Runtime BOB target canvas descriptor matching bob_info in Miscroutines.s */
typedef struct {
    uint8_t *plane_address;  /* Base address of bitplane 0 */
    uint16_t plane_width;    /* Row stride in bytes (e.g. 40 for 320px, 80 for 640px) */
    uint32_t plane_size;     /* Byte distance between consecutive bitplanes (plane_width * height) */
    uint16_t num_planes;     /* Number of bitplanes in destination buffer (1..8) */
    int16_t  window_start_x; /* Clip rectangle left (inclusive) */
    int16_t  window_start_y; /* Clip rectangle top (inclusive) */
    int16_t  window_end_x;   /* Clip rectangle right (exclusive) */
    int16_t  window_end_y;   /* Clip rectangle bottom (exclusive) */
} HG_BobCanvas;

/* Parsed 18-byte bob_struct (from Amiga memory or constructed on the fly) */
typedef struct {
    const uint8_t *image_data;
    uint16_t       width;       /* Width in pixels (multiple of 16) */
    uint16_t       height;      /* Height in pixels */
    uint16_t       mask_plane;  /* Plane index of 1-bit mask (0..5, 6=no_mask, 7=mask at plane 6) */
    uint8_t        control;     /* 0=unflipped, 1=flipped vertically */
    uint8_t        clip;        /* 0=no clip, 1=clip to canvas window */
    uint8_t        plane_op[6]; /* HG_BOB_NO_DRAW / COPY / CLEAR / SET for planes 0..5 */
} HG_Bob;

/* Set up a canvas descriptor (BOB_INFO macro equivalent) */
void hg_bob_set_canvas(HG_BobCanvas *canvas, uint8_t *planes, uint16_t width_bytes, uint16_t height,
                       uint16_t num_planes, int16_t wx0, int16_t wy0, int16_t wx1, int16_t wy1);

/* Parse an 18-byte big-endian Amiga bob_struct from buffer base + offset */
void hg_bob_from_amiga(HG_Bob *bob, const uint8_t *struct_ptr, const uint8_t *data_base);

/*
 * Exact C port of cpu_bob / blit_bob (Sources/Miscroutines.s:560-1467).
 * Draws a planar BOB onto canvas at (x, y) with active plane mask d6_mask (bits 0..5 enable planes 0..5,
 * bit 6 forces clipping on).
 */
void hg_draw_bob(const HG_BobCanvas *canvas, const HG_Bob *bob, int16_t x, int16_t y, uint16_t d6_mask);

/* Exact C port of blit_block / block_draw (Sources/Drawviews.s:3741-3892). */
void hg_blit_block(const HG_BobCanvas *canvas, const uint8_t *bob_base, int block_index,
                   int16_t x, int16_t y, uint16_t redraw_temp);

/* Animated sliding door / block variant blit (passes cell_data1 & frustum_slot for .mirror split) */
void hg_blit_block_ex(const HG_BobCanvas *canvas, const uint8_t *bob_base, int block_index,
                      int16_t x, int16_t y, uint16_t redraw_temp,
                      uint32_t cell_data1, int frustum_slot);

/*
 * Convert a standard non-interleaved planar buffer (1..8 bitplanes) to ARGB8888.
 */
void hg_planar_to_argb(const uint8_t *planes, int width, int height, int num_planes,
                       const uint32_t *palette, uint32_t *out_argb, int out_stride);

/*
 * Decode an Amiga HAM8 buffer (8 bitplanes where planes 2..7 are index/value and planes 0..1 are control,
 * or Hired Guns' Static/World.pic & World/Map.pic where planes 0..5 are value [bits 2..7] and planes 6..7
 * are control/LSBs depending on BPLxPT wiring!) into ARGB8888.
 *
 * Note from StaticCD32.s (lines 196-211) & WorldCD32.s (lines 219-234):
 * Hired Guns wires BPL3..BPL8 to the first 6 planes in the file, and BPL1..BPL2 to the last 2 planes in the file!
 * That means in the file:
 *   File Planes 0..5 -> Hardware BPL3..BPL8 (the 6-bit HAM8 color index or 6-bit R/G/B modify value!)
 *   File Planes 6..7 -> Hardware BPL1..BPL2 (the 2-bit HAM8 control code: 00=palette[0..63], 01=modify Blue, 10=modify Red, 11=modify Green!)
 */
void hg_ham8_to_argb(const uint8_t *planes, int x_offset_pixels, int width, int height, int plane_stride_bytes,
                     const uint32_t palette64[64], uint32_t *out_argb, int out_stride);

/*
 * Composite a full 4-Player In-Game 320x256 frame (Top viewports 320x104, 9-line Scrolly ticker,
 * Bottom viewports 320x104, and 15-line Bottom Overscan DMA Design Logo) using the authentic
 * GameCD32.s scanline Copper palette schedule!
 */
void hg_composite_game_frame_ex(const uint8_t *views_buffer,
                                const uint8_t *exp_mask,
                                const uint8_t *flash_mask,
                                const uint8_t *scrolly_buffer,
                                const uint8_t *logo_buffer,
                                int field_scroll_pos,
                                int sky_type,
                                const bool is_3d_view[4],
                                const bool has_sky[4],
                                bool three_player_center,
                                bool is_ocs,
                                uint32_t *out_argb_320x256);

void hg_composite_game_frame_cd32_ex(const uint8_t *views_buffer,
                                     const uint8_t *exp_mask,
                                     const uint8_t *flash_mask,
                                     const uint8_t *scrolly_buffer,
                                     const uint8_t *logo_buffer,
                                     int field_scroll_pos,
                                     int sky_type,
                                     const bool is_3d_view[4],
                                     const bool has_sky[4],
                                     bool three_player_center,
                                     uint32_t *out_argb_320x256);

void hg_composite_game_frame_cd32(const uint8_t *views_buffer,
                                  const uint8_t *exp_mask,
                                  const uint8_t *scrolly_buffer,
                                  const uint8_t *logo_buffer,
                                  int field_scroll_pos,
                                  int sky_type,
                                  const bool is_3d_view[4],
                                  const bool has_sky[4],
                                  bool three_player_center,
                                  uint32_t *out_argb_320x256);

#endif /* HG_VIDEO_H */
