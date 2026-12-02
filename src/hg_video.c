#include "hg_video.h"
#include "hg_endian.h"
#include "hg_tables.h"
#include <string.h>

void hg_bob_set_canvas(HG_BobCanvas *canvas, uint8_t *planes, uint16_t width_bytes, uint16_t height,
                       uint16_t num_planes, int16_t wx0, int16_t wy0, int16_t wx1, int16_t wy1) {
    canvas->plane_address  = planes;
    canvas->plane_width    = width_bytes;
    canvas->plane_size     = (uint32_t)width_bytes * (uint32_t)height;
    canvas->num_planes     = num_planes;
    canvas->window_start_x = wx0;
    canvas->window_start_y = wy0;
    canvas->window_end_x   = wx1;
    canvas->window_end_y   = wy1;
}

void hg_bob_from_amiga(HG_Bob *bob, const uint8_t *struct_ptr, const uint8_t *data_base) {
    uint32_t rel_addr = hg_be32(struct_ptr + 0);
    bob->image_data   = (data_base ? data_base : struct_ptr) + rel_addr;
    bob->width        = hg_be16(struct_ptr + 4);
    bob->height       = hg_be16(struct_ptr + 6);
    bob->mask_plane   = hg_be16(struct_ptr + 8);
    bob->control      = struct_ptr[10];
    bob->clip         = struct_ptr[11];
    for (int i = 0; i < 6; i++) {
        bob->plane_op[i] = struct_ptr[12 + i];
    }
}

static const uint16_t k_left_masks[17] = {
    0xFFFF, 0x7FFF, 0x3FFF, 0x1FFF,
    0x0FFF, 0x07FF, 0x03FF, 0x01FF,
    0x00FF, 0x007F, 0x003F, 0x001F,
    0x000F, 0x0007, 0x0003, 0x0001,
    0x0000
};

static const uint16_t k_right_masks[17] = {
    0xFFFF, 0xFFFE, 0xFFFC, 0xFFF8,
    0xFFF0, 0xFFE0, 0xFFC0, 0xFF80,
    0xFF00, 0xFE00, 0xFC00, 0xF800,
    0xF000, 0xE000, 0xC000, 0x8000,
    0x0000
};

/*
 * Faithful C port of cpu_bob (Sources/Miscroutines.s lines 560-1467)
 */
void hg_draw_bob(const HG_BobCanvas *canvas, const HG_Bob *bob, int16_t d5_x, int16_t d7_y, uint16_t d6_mask) {
    if (!canvas || !canvas->plane_address || !bob || !bob->image_data) return;

    int16_t  image_width   = (int16_t)bob->width;
    int16_t  image_height  = (int16_t)bob->height;
    if (image_width <= 0 || image_height <= 0) return;

    const uint8_t *image_address = bob->image_data;
    int16_t  source_modulo = -2;
    uint16_t left_mask     = 0xFFFF;
    uint16_t right_mask    = 0xFFFF;
    bool     flipped       = (bob->control == 1);

    bool do_clip = ((d6_mask & (1U << 6)) != 0) || (bob->clip != 0);
    if (do_clip) {
        /* 1. Top clip (cpu_clip_top) */
        int16_t clip_top = canvas->window_start_y - d7_y;
        if (clip_top >= 0) {
            if (!flipped) {
                image_height -= clip_top;
                if (image_height <= 0) return;
                d7_y += clip_top;
                image_address += (int32_t)(image_width >> 3) * clip_top;
            } else {
                image_height -= clip_top;
                if (image_height <= 0) return;
            }
        }

        /* 2. Bottom clip (cpu_clip_bottom) */
        int16_t clip_bot = (d7_y + image_height) - canvas->window_end_y;
        if (clip_bot >= 0) {
            if (!flipped) {
                image_height -= clip_bot;
                if (image_height <= 0) return;
            } else {
                image_height -= clip_bot;
                if (image_height <= 0) return;
                d7_y -= clip_bot;
                image_address += (int32_t)(image_width >> 3) * clip_bot;
            }
        }

        /* 3. Right clip (cpu_clip_right) */
        int16_t clip_right = (d5_x + image_width) - canvas->window_end_x;
        if (clip_right > 0) {
            int16_t words_clip = clip_right & ~0x0F;
            int16_t pix_clip   = clip_right - words_clip;
            image_width -= words_clip;
            if (image_width <= 0) return;
            source_modulo += (words_clip >> 3);
            if (pix_clip > 0 && pix_clip <= 16) {
                right_mask = k_right_masks[pix_clip];
            }
        }

        /* 4. Left clip (cpu_clip_left) */
        int16_t clip_left = canvas->window_start_x - d5_x;
        if (clip_left >= 0) {
            int16_t pix_clip   = clip_left & 0x0F;
            int16_t words_clip = clip_left & ~0x0F;
            if (words_clip != 0) {
                image_width -= words_clip;
                if (image_width <= 0) return;
                d5_x += words_clip;
                int16_t bytes_clip = words_clip >> 3;
                source_modulo += bytes_clip;
                image_address += bytes_clip;
            }
            if (pix_clip > 0 && pix_clip <= 16) {
                left_mask = k_left_masks[pix_clip];
            }
        }
    }

    /* Pixel shift and word-aligned X byte offset (lines 605-615) */
    int16_t pixel_shift;
    if (d5_x < 0) {
        pixel_shift = (d5_x & 0x0F); /* In 2's complement, d5 & 0x0F is identical to negative_xco + 16 */
    } else {
        pixel_shift = d5_x & 0x0F;
    }
    int16_t byte_x = (int16_t)((d5_x & ~0x0F) >> 3);

    uint32_t bob_plane_size = (uint32_t)(bob->width >> 3) * (uint32_t)bob->height;
    uint32_t mask_offset;
    if (bob->mask_plane == 7) {
        mask_offset = bob_plane_size * 6;
    } else {
        mask_offset = bob_plane_size * bob->mask_plane;
    }

    const uint8_t *src_planes_base = image_address;
    const uint8_t *mask_base       = image_address + mask_offset;
    bool use_mask = (bob->mask_plane == 7) || (bob->mask_plane != 6);

    int16_t words_per_row = image_width >> 4;
    if (words_per_row <= 0) return;

    int16_t src_row_step = (image_width >> 3) + (source_modulo + 2);
    /* Exact Miscroutines.s:655-656: flipped start row uses ORIGINAL bob->height - 1 (since cpu_clip_bottom already adjusted d7_y!) */
    int16_t dst_y_start  = flipped ? (d7_y + (int16_t)bob->height - 1) : d7_y;

    int max_planes = (canvas->num_planes < 6) ? canvas->num_planes : 6;
    const uint8_t *a3_plane = src_planes_base;

    for (int p = 0; p < 6; p++) {
        uint8_t op = bob->plane_op[p];
        bool plane_enabled = ((d6_mask & (1U << p)) != 0) && (p < max_planes);

        if (op == HG_BOB_NO_DRAW) {
            continue;
        }

        if (plane_enabled) {
            uint8_t *dst_plane = canvas->plane_address + (uint32_t)p * canvas->plane_size;
            const uint8_t *src_row  = a3_plane;
            const uint8_t *mask_row = mask_base;
            int16_t cur_y = dst_y_start;

            for (int16_t row = 0; row < image_height; row++) {
                if (cur_y >= 0 && (uint32_t)cur_y * canvas->plane_width < canvas->plane_size) {
                    uint8_t *dst_ptr = dst_plane + (int32_t)cur_y * canvas->plane_width + byte_x;
                    uint32_t prev_src  = 0;
                    uint32_t prev_mask = 0;

                    for (int16_t w = 0; w < words_per_row; w++) {
                        uint16_t s_word = (op == HG_BOB_COPY) ? hg_be16(src_row + w * 2) : 0;
                        uint16_t m_word = use_mask ? hg_be16(mask_row + w * 2) : 0xFFFF;
                        if (w == 0)                 m_word &= left_mask;
                        if (w == words_per_row - 1) m_word &= right_mask;

                        uint32_t comb_s = (prev_src  << 16) | s_word;
                        uint32_t comb_m = (prev_mask << 16) | m_word;
                        prev_src  = s_word;
                        prev_mask = m_word;

                        uint16_t sh_s = (uint16_t)(comb_s >> pixel_shift);
                        uint16_t sh_m = (uint16_t)(comb_m >> pixel_shift);

                        uint8_t *d_word_ptr = dst_ptr + w * 2;
                        if (d_word_ptr >= dst_plane && d_word_ptr + 1 < dst_plane + canvas->plane_size) {
                            uint16_t d_val = hg_be16(d_word_ptr);
                            if (op == HG_BOB_COPY) {
                                d_val = (uint16_t)((d_val & ~sh_m) | (sh_s & sh_m));
                            } else if (op == HG_BOB_CLEAR || op == HG_BOB_CLEAR2) {
                                d_val = (uint16_t)(d_val & ~sh_m);
                            } else if (op == HG_BOB_SET) {
                                d_val = (uint16_t)(d_val | sh_m);
                            }
                            hg_wbe16(d_word_ptr, d_val);
                        }
                    }

                    /* Trailing shifted carry word when pixel_shift > 0 */
                    if (pixel_shift > 0) {
                        uint16_t sh_s = (uint16_t)((prev_src  << 16) >> pixel_shift);
                        uint16_t sh_m = (uint16_t)((prev_mask << 16) >> pixel_shift);
                        uint8_t *d_word_ptr = dst_ptr + words_per_row * 2;
                        if (d_word_ptr >= dst_plane && d_word_ptr + 1 < dst_plane + canvas->plane_size) {
                            uint16_t d_val = hg_be16(d_word_ptr);
                            if (op == HG_BOB_COPY) {
                                d_val = (uint16_t)((d_val & ~sh_m) | (sh_s & sh_m));
                            } else if (op == HG_BOB_CLEAR || op == HG_BOB_CLEAR2) {
                                d_val = (uint16_t)(d_val & ~sh_m);
                            } else if (op == HG_BOB_SET) {
                                d_val = (uint16_t)(d_val | sh_m);
                            }
                            hg_wbe16(d_word_ptr, d_val);
                        }
                    }
                }

                src_row  += src_row_step;
                mask_row += src_row_step;
                cur_y    += (flipped ? -1 : 1);
            }
        }

        /* Note from Miscroutines.s: In COPY mode (or unmasked), a3 advances to the next source bitplane! */
        if (op == HG_BOB_COPY || !use_mask) {
            a3_plane += bob_plane_size;
        }
    }
}

static void hg_block_draw_single(const HG_BobCanvas *canvas, const uint8_t *bob_base,
                                 const uint8_t *blk_ptr, uint8_t flipped,
                                 int16_t x, int16_t y, uint16_t redraw_temp) {
    HG_Bob bob;
    hg_bob_from_amiga(&bob, bob_base, bob_base);
    bob.width      = hg_be16(blk_ptr + 0);
    bob.height     = hg_be16(blk_ptr + 2);
    bob.control    = flipped;
    uint32_t data_off = hg_be32(blk_ptr + 10);
    bob.image_data = bob_base + data_off;

    /* Outlined monster shield mode (Drawviews.s:3601-3605, Miscroutines.s:101-128):
     *   bit 12 (0x1000): first draw solid Color 6 shifted 1px up (y - 1), then draw normal monster sprite at (x, y)! */
    if ((redraw_temp & (1U << 12)) != 0 && (redraw_temp & 0x003F) == 0x003F) {
        HG_Bob obob = bob;
        uint8_t col = 6U;
        for (int p = 0; p < 5; p++) {
            obob.plane_op[p] = ((col >> p) & 1U) ? HG_BOB_SET : HG_BOB_CLEAR;
        }
        obob.plane_op[5] = HG_BOB_CLEAR;
        hg_draw_bob(canvas, &obob, x, (int16_t)(y - 1), 0x003F);
        redraw_temp &= (uint16_t)~(1U << 12);
    }

    /* 1-bit mask-only blit modes (bit 12 = SET plane 0, bit 13 = CLEAR plane 0) for explosion core mask tracking */
    if ((redraw_temp & ((1U << 12) | (1U << 13))) != 0) {
        bob.plane_op[0] = (redraw_temp & (1U << 12)) ? HG_BOB_SET : HG_BOB_CLEAR;
        for (int p = 1; p < 6; p++) bob.plane_op[p] = HG_BOB_NO_DRAW;
        hg_draw_bob(canvas, &bob, x, y, 0x0001);
        return;
    }

    /* Solid silhouette fill / glow modes (Drawviews.s:3577-3607, Miscroutines.s:428-434):
     *   bit 10: solid white (Color 1: plane 0 SET, planes 1..4 CLEAR, plane 5 SET) for m_flashed / fire_white
     *   bit 11: solid shield/outline glow (Color 6: planes 1..2 SET, planes 0,3,4,5 CLEAR) for spell_shield / m_outlined
     *           Note: Plane 5 MUST be CLEAR for Color 6 so pixel index is 6 (the 21-band scrolling copper rainbow
     *           pal[6] / shade_row6 in hg_composite_game_frame_cd32) rather than 38 (static pal[38])!
     */
    if ((redraw_temp & ((1U << 10) | (1U << 11))) != 0) {
        uint8_t col = (redraw_temp & (1U << 11)) ? 6U : 1U;
        for (int p = 0; p < 5; p++) {
            bob.plane_op[p] = ((col >> p) & 1U) ? HG_BOB_SET : HG_BOB_CLEAR;
        }
        bob.plane_op[5] = (col == 6U) ? HG_BOB_CLEAR : HG_BOB_SET;
        hg_draw_bob(canvas, &bob, x, y, (uint16_t)(redraw_temp | 0x003F));
        return;
    }

    /* CD32 6th-bitplane dynamic lighting control (Drawviews.s:3873-3883) */
    if ((redraw_temp & (1U << 14)) == 0) {
        bob.plane_op[5] = HG_BOB_CLEAR;
        if ((redraw_temp & 0xFF) == 0x30) {
            bob.plane_op[5] = HG_BOB_NO_DRAW;
        }
        if ((redraw_temp & (1U << 15)) != 0) {
            bob.plane_op[5] = HG_BOB_SET;
        }
    }

    hg_draw_bob(canvas, &bob, x, y, redraw_temp);
}

void hg_blit_block_ex(const HG_BobCanvas *canvas, const uint8_t *bob_base, int block_index,
                      int16_t x, int16_t y, uint16_t redraw_temp,
                      uint32_t cell_data1, int frustum_slot) {
    if (!canvas || !bob_base || block_index < 0) return;
    const uint8_t *blk_ptr = bob_base + 18 + (size_t)block_index * 14;

    int16_t bw   = hg_sbe16(blk_ptr + 0);
    int16_t bh   = hg_sbe16(blk_ptr + 2);
    int16_t xpos = hg_sbe16(blk_ptr + 4);
    int16_t ypos = hg_sbe16(blk_ptr + 6);
    int16_t ctrl = hg_sbe16(blk_ptr + 8);

    if (ctrl == 3 || bw <= 0 || bh <= 0) return;

    x += xpos;
    y += ypos;

    if (ctrl == 2) {
        /* Eye-level vertical mirror: draw top half unflipped, then bottom half flipped! */
        hg_block_draw_single(canvas, bob_base, blk_ptr, 0, x, y, redraw_temp);
        hg_block_draw_single(canvas, bob_base, blk_ptr, 1, x, (int16_t)(y + bh), redraw_temp);
    } else if (ctrl > 3) {
        /* Animated vertical-split sliding door (.mirror in Drawviews.s:3767-3845) */
        HG_BobCanvas door_canvas = *canvas;
        uint8_t variant = (uint8_t)((cell_data1 >> 23) & 0x1F);
        int16_t open_shift = 0;

        if (variant > 0) {
            if (variant > 11) variant = 11;
            static const uint8_t k_dist1[11] = {2, 6, 9, 12, 14, 16, 18, 20, 21, 22, 23};
            static const uint8_t k_dist2[11] = {1, 3, 5,  6,  7,  9, 10, 11, 11, 12, 13};
            static const uint8_t k_dist3[11] = {0, 2, 3,  5,  6,  6,  7,  8,  9,  9, 10};
            static const uint8_t k_dist4[11] = {0, 1, 2,  3,  3,  4,  4,  5,  5,  4,  6};

            int16_t d2_top = y;
            int16_t d1_bot = (int16_t)(y + 52);
            if (frustum_slot <= 16) {
                open_shift = k_dist4[variant - 1];
                d1_bot -= 38;
            } else if (frustum_slot <= 33) {
                open_shift = k_dist3[variant - 1];
                d1_bot -= 30;
            } else if (frustum_slot <= 48) {
                open_shift = k_dist2[variant - 1];
                d1_bot -= 22;
            } else {
                open_shift = k_dist1[variant - 1];
            }
            if (d2_top > door_canvas.window_start_y) door_canvas.window_start_y = d2_top;
            if (d1_bot < door_canvas.window_end_y)   door_canvas.window_end_y   = d1_bot;
        }

        hg_block_draw_single(&door_canvas, bob_base, blk_ptr, 0, x, (int16_t)(y - open_shift), redraw_temp);
        hg_block_draw_single(&door_canvas, bob_base, blk_ptr, 1, x, (int16_t)(y + ctrl + open_shift), redraw_temp);
    } else {
        uint8_t flip = (ctrl == 1) ? 1 : 0;
        hg_block_draw_single(canvas, bob_base, blk_ptr, flip, x, y, redraw_temp);
    }
}

void hg_blit_block(const HG_BobCanvas *canvas, const uint8_t *bob_base, int block_index,
                   int16_t x, int16_t y, uint16_t redraw_temp) {
    hg_blit_block_ex(canvas, bob_base, block_index, x, y, redraw_temp, 0, 66);
}

void hg_planar_to_argb(const uint8_t *planes, int width, int height, int num_planes,
                       const uint32_t *palette, uint32_t *out_argb, int out_stride) {
    int row_bytes = width >> 3;
    uint32_t plane_size = (uint32_t)row_bytes * (uint32_t)height;

    for (int y = 0; y < height; y++) {
        uint32_t *dst_row = out_argb + y * out_stride;
        for (int bx = 0; bx < row_bytes; bx++) {
            uint8_t p_bytes[8] = {0};
            uint32_t byte_off = (uint32_t)y * (uint32_t)row_bytes + (uint32_t)bx;
            for (int p = 0; p < num_planes && p < 8; p++) {
                p_bytes[p] = planes[(uint32_t)p * plane_size + byte_off];
            }
            for (int bit = 7; bit >= 0; bit--) {
                uint8_t idx = 0;
                for (int p = 0; p < num_planes && p < 8; p++) {
                    idx |= (uint8_t)(((p_bytes[p] >> bit) & 1U) << p);
                }
                *dst_row++ = palette[idx];
            }
        }
    }
}

/*
 * Decode Hired Guns' AGA/CD32 HAM8 planar layout (Static-pic and World/Map.pic).
 * As shown in StaticCD32.s (lines 196-211) & WorldCD32.s (lines 219-234):
 *   File planes 0..5 are loaded into BPL3..BPL8 (the 6-bit base color index or 6-bit R/G/B modify value).
 *   File planes 6..7 are loaded into BPL1..BPL2 (the 2-bit HAM8 control code):
 *     00 = Lookup base palette64[val6]
 *     01 = Modify Blue  upper 6 bits (B = (val6 << 2) | (B & 0x03))
 *     10 = Modify Red   upper 6 bits (R = (val6 << 2) | (R & 0x03))
 *     11 = Modify Green upper 6 bits (G = (val6 << 2) | (G & 0x03))
 */
void hg_ham8_to_argb(const uint8_t *planes, int x_offset_pixels, int width, int height, int plane_stride_bytes,
                     const uint32_t palette64[64], uint32_t *out_argb, int out_stride) {
    uint32_t plane_size = (uint32_t)plane_stride_bytes * (uint32_t)height;
    int total_bytes = (x_offset_pixels + width) >> 3;
    if (total_bytes > plane_stride_bytes) total_bytes = plane_stride_bytes;

    for (int y = 0; y < height; y++) {
        uint32_t *dst_row = out_argb + y * out_stride;
        /* Pre-run HAM8 state from x=0 across any scrolled-off left margin pixels
         * so horizontal scrolling never causes left-edge HAM color fringing! */
        uint32_t cur_color = palette64[0];
        uint32_t r = (cur_color >> 16) & 0xFF;
        uint32_t g = (cur_color >> 8)  & 0xFF;
        uint32_t b = cur_color & 0xFF;

        int px = 0;
        for (int bx = 0; bx < total_bytes; bx++) {
            uint8_t p_bytes[8];
            uint32_t byte_off = (uint32_t)y * (uint32_t)plane_stride_bytes + (uint32_t)bx;
            for (int p = 0; p < 8; p++) {
                p_bytes[p] = planes[(uint32_t)p * plane_size + byte_off];
            }

            for (int bit = 7; bit >= 0; bit--, px++) {
                uint8_t val6 = 0;
                for (int p = 0; p < 6; p++) {
                    val6 |= (uint8_t)(((p_bytes[p] >> bit) & 1U) << p);
                }
                uint8_t ctrl = (uint8_t)((((p_bytes[6] >> bit) & 1U) << 0) |
                                         (((p_bytes[7] >> bit) & 1U) << 1));

                switch (ctrl) {
                    case 0: {
                        uint32_t c = palette64[val6];
                        r = (c >> 16) & 0xFF;
                        g = (c >> 8)  & 0xFF;
                        b = c & 0xFF;
                        break;
                    }
                    case 1: /* Modify Blue */
                        b = ((uint32_t)val6 << 2) | (b & 0x03U);
                        break;
                    case 2: /* Modify Red */
                        r = ((uint32_t)val6 << 2) | (r & 0x03U);
                        break;
                    case 3: /* Modify Green */
                        g = ((uint32_t)val6 << 2) | (g & 0x03U);
                        break;
                }
                if (px >= x_offset_pixels && (px - x_offset_pixels) < width) {
                    *dst_row++ = 0xFF000000U | (r << 16) | (g << 8) | b;
                }
            }
        }
    }
}

/* Base 32-color game_palette from Main.s:7389 */
static const uint16_t k_game_palette32[32] = {
    0x000, 0xEDC, 0xA98, 0x654, 0x432, 0x000, 0xFFF, 0x251,
    0x4F4, 0xF44, 0x130, 0x620, 0x841, 0x962, 0x400, 0x300,
    0x122, 0x8BA, 0x487, 0x255, 0x033, 0x122, 0xFF0, 0x052,
    0x072, 0xB23, 0x100, 0x900, 0x700, 0xFFF, 0x300, 0x500
};

/* Force-field 90-entry HSV rainbow cycle from ColdStartup.s:2949 */
static const uint16_t k_field_cols[90] = {
    0xF00,0xF10,0xF20,0xF30,0xF40,0xF50,0xF60,0xF70,0xF80,0xF90,0xFA0,0xFB0,0xFC0,0xFD0,0xFE0,
    0xFF0,0xEF0,0xDF0,0xCF0,0xBF0,0xAF0,0x9F0,0x8F0,0x7F0,0x6F0,0x5F0,0x4F0,0x3F0,0x2F0,0x1F0,
    0x0F0,0x0F1,0x0F2,0x0F3,0x0F4,0x0F5,0x0F6,0x0F7,0x0F8,0x0F9,0x0FA,0x0FB,0x0FC,0x0FD,0x0FE,
    0x0FF,0x0EF,0x0DF,0x0CF,0x0BF,0x0AF,0x09F,0x08F,0x07F,0x06F,0x05F,0x04F,0x03F,0x02F,0x01F,
    0x00F,0x10F,0x20F,0x30F,0x40F,0x50F,0x60F,0x70F,0x80F,0x90F,0xA0F,0xB0F,0xC0F,0xD0F,0xE0F,
    0xF0F,0xF0E,0xF0D,0xF0C,0xF0B,0xF0A,0xF09,0xF08,0xF07,0xF06,0xF05,0xF04,0xF03,0xF02,0xF01
};

/* 3D Viewport 32-color palette (GameCD32.s col_wait1 overrides applied to k_game_palette32) */
static const uint16_t k_vp_palette32[32] = {
    0x000, 0xEDC, 0xA98, 0x654, 0x432, 0x000, 0xFFF, 0x251,
    0x371, 0xF00, 0x130, 0x620, 0x841, 0x962, 0x400, 0x300,
    0x122, 0x8BA, 0x487, 0x255, 0x033, 0x122, 0xD70, 0x052,
    0x072, 0xB23, 0x032, 0x444, 0x554, 0x654, 0x333, 0x222
};

static uint32_t hg_darken_argb(uint32_t c, uint32_t num256) {
    uint32_t r = (((c >> 16) & 0xFFU) * num256) >> 8;
    uint32_t g = (((c >>  8) & 0xFFU) * num256) >> 8;
    uint32_t b = (( c        & 0xFFU) * num256) >> 8;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

static inline uint32_t hg_quantize_ocs12(uint32_t c) {
    uint32_t hi = c & 0x00F0F0F0U;
    return 0xFF000000U | hi | (hi >> 4);
}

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
                                uint32_t *out_argb_320x256) {
    if (sky_type < 0 || sky_type >= 5) sky_type = 0;
    const bool v3d[4] = {
        is_3d_view ? is_3d_view[0] : true,
        is_3d_view ? is_3d_view[1] : true,
        is_3d_view ? is_3d_view[2] : true,
        is_3d_view ? is_3d_view[3] : true
    };
    const bool vsky[4] = {
        has_sky ? has_sky[0] : true,
        has_sky ? has_sky[1] : true,
        has_sky ? has_sky[2] : true,
        has_sky ? has_sky[3] : true
    };

    /* OCS Flat base palette for LIT 3D tiles (plane 5 == 1) & HUD/Store/DTS/Stats,
     * plus 62% darkened shade palette for SHADED 3D tiles (plane 5 == 0) in AGA/CD32 mode. */
    uint32_t vp_pal[32];
    uint32_t vp_shade[32];
    uint32_t pal[64];
    for (int i = 0; i < 32; i++) {
        vp_pal[i]   = hg_amiga12_to_argb(k_vp_palette32[i]);
        vp_shade[i] = is_ocs ? vp_pal[i] : hg_darken_argb(vp_pal[i], 158);
        pal[i]      = hg_amiga12_to_argb(k_game_palette32[i]);
        pal[32 + i] = vp_pal[i];
    }
    /* Keep color 9 ($F00 pure bright red) unshaded on BOTH unlit (idx 9) and lit (idx 41) blood/corpses/claws,
     * while applying GameCD32.s:125, 158 ($F95/$FFA = #FF9F5A blazing orange-yellow core) exclusively to
     * explosion1..4_bob pixels marked in exp_mask so lit dead monster/skeleton blood never turns brownish! */
    vp_shade[9] = hg_amiga12_to_argb(0xF00);
    pal[32 + 9] = hg_amiga12_to_argb(0xF00);
    const uint32_t exp_core_col = hg_aga24_to_argb(0xF95, 0xFFA);

    const uint32_t views_plane_size = 40 * 212;
    memset(out_argb_320x256, 0, 320 * 256 * sizeof(uint32_t));

    /*
     * 1. Top Viewports (PAL lines 39..141 -> output y = 0..103, 104 lines)
     *    - y = 0..10: Top HUD bar palette
     *    - y = 11..98: 3D Viewport palette (col_wait1 at PAL line 50 -> y = 11)
     *    - y = 14..55: 42-scanline AGA 24-bit Copper Sky (color38), Planet (color54), and Mist (color22)
     *                  applied ONLY inside outdoor (has_sky[q]) 3D viewports so indoor/HUD colors stay pure!
     *    - y = 99..103: Bottom HUD border restore (col_wait2 at PAL line 138 -> y = 99)
     */
    for (int y = 0; y < 104; y++) {
        if (y == 0 || y == 99) {
            for (int i = 0; i < 32; i++) pal[i] = hg_amiga12_to_argb(k_game_palette32[i]);
            pal[25] = hg_amiga12_to_argb(0xFFF);
        } else if (y == 11) {
            for (int i = 0; i < 32; i++) pal[i] = vp_pal[i];
        }
        uint32_t shade_row6 = vp_shade[6];
        if (y >= 14 && y < 98) {
            int step = (y - 14) >> 2;
            uint32_t fcol = hg_amiga12_to_argb(k_field_cols[(field_scroll_pos + step) % 90]);
            pal[6] = fcol;
            shade_row6 = fcol; /* Keep glowing PSI forcefield at full vibrancy */
        }

        bool in_3d_y  = (y >= 14 && y < 98);
        bool in_sky_y = (y >= 14 && y < 56);
        int  sy       = in_sky_y ? (y - 14) : 0;
        uint32_t sky_c38 = in_sky_y ? g_sky_grad[sky_type][sy]    : vp_pal[6];
        uint32_t sky_c54 = in_sky_y ? g_planet_grad[sky_type][sy] : vp_pal[22];
        uint32_t sky_c22 = in_sky_y ? g_mist_grad[sky_type][sy]   : vp_shade[22];
        if (in_sky_y && is_ocs) {
            sky_c38 = hg_quantize_ocs12(sky_c38);
            sky_c54 = hg_quantize_ocs12(sky_c54);
            sky_c22 = hg_quantize_ocs12(sky_c22);
        }

        uint32_t *dst_row = out_argb_320x256 + y * 320;
        for (int bx = 0; bx < 40; bx++) {
            uint8_t pb[6];
            uint32_t off = (uint32_t)y * 40 + (uint32_t)bx;
            for (int p = 0; p < 6; p++) pb[p] = views_buffer[p * views_plane_size + off];
            int base_x = bx << 3;
            for (int bit = 7; bit >= 0; bit--) {
                int x = base_x + (7 - bit);
                uint8_t idx = (uint8_t)((((pb[0] >> bit) & 1U) << 0) |
                                        (((pb[1] >> bit) & 1U) << 1) |
                                        (((pb[2] >> bit) & 1U) << 2) |
                                        (((pb[3] >> bit) & 1U) << 3) |
                                        (((pb[4] >> bit) & 1U) << 4) |
                                        (((pb[5] >> bit) & 1U) << 5));
                if (in_3d_y) {
                    int q = (x >= 160) ? 1 : 0;
                    int lx = x - q * 160;
                    if (v3d[q] && lx >= 2 && lx < 144) {
                        if ((idx == 33 || (is_ocs && idx == 1)) && flash_mask && ((flash_mask[off] >> bit) & 1U)) {
                            *dst_row++ = 0xFFFFFFFFU;
                            continue;
                        }
                        if (in_sky_y && vsky[q]) {
                            if (idx == 38) { *dst_row++ = sky_c38; continue; }
                            if (idx == 54) { *dst_row++ = sky_c54; continue; }
                            if (idx == 22) { *dst_row++ = sky_c22; continue; }
                        }
                        if ((idx == 41 || (is_ocs && idx == 9)) && exp_mask && ((exp_mask[off] >> bit) & 1U)) {
                            *dst_row++ = exp_core_col;
                            continue;
                        }
                        if (idx < 32) {
                            *dst_row++ = (idx == 6) ? shade_row6 : vp_shade[idx];
                            continue;
                        }
                    }
                }
                *dst_row++ = pal[idx];
            }
        }
    }

    /*
     * 2. Middle 9-Line Scrolly Ticker (PAL lines 142..150 -> output y = 104..112)
     */
    const uint16_t scrolly_bg[9] = {0x156, 0x156, 0x145, 0x134, 0x124, 0x124, 0x124, 0x124, 0x124};
    uint32_t spal[4];
    spal[1] = hg_amiga12_to_argb(0xAA3);
    spal[2] = hg_amiga12_to_argb(0xFF0);
    spal[3] = hg_amiga12_to_argb(0xF44);

    for (int sy = 0; sy < 9; sy++) {
        spal[0] = hg_amiga12_to_argb(scrolly_bg[sy]);
        uint32_t *dst_row = out_argb_320x256 + (104 + sy) * 320;
        if (scrolly_buffer) {
            for (int bx = 0; bx < 40; bx++) {
                uint32_t off = (uint32_t)sy * 48 + (uint32_t)bx;
                uint8_t p0 = scrolly_buffer[off];
                uint8_t p1 = scrolly_buffer[48 * 9 + off];
                for (int bit = 7; bit >= 0; bit--) {
                    uint8_t idx = (uint8_t)((((p0 >> bit) & 1U) << 0) | (((p1 >> bit) & 1U) << 1));
                    *dst_row++ = spal[idx];
                }
            }
        } else {
            for (int x = 0; x < 320; x++) *dst_row++ = spal[0];
        }
    }

    /*
     * 3. Bottom Viewports (PAL lines 151..254 -> output y = 113..216, reading views_buffer lines 104..207)
     */
    for (int by = 0; by < 104; by++) {
        int out_y = 113 + by;
        int src_y = 104 + by;
        if (by == 0 || by == 100) {
            for (int i = 0; i < 32; i++) pal[i] = hg_amiga12_to_argb(k_game_palette32[i]);
            pal[25] = hg_amiga12_to_argb(0xFFF);
        } else if (by == 12) {
            for (int i = 0; i < 32; i++) pal[i] = vp_pal[i];
        }
        uint32_t shade_row6 = vp_shade[6];
        if (by >= 15 && by < 99) {
            int step = (by - 15) >> 2;
            uint32_t fcol = hg_amiga12_to_argb(k_field_cols[(field_scroll_pos + step) % 90]);
            pal[6] = fcol;
            shade_row6 = fcol;
        }

        bool in_3d_y  = (by >= 15 && by < 99);
        bool in_sky_y = (by >= 15 && by < 57);
        int  sy       = in_sky_y ? (by - 15) : 0;
        uint32_t sky_c38 = in_sky_y ? g_sky_grad[sky_type][sy]    : vp_pal[6];
        uint32_t sky_c54 = in_sky_y ? g_planet_grad[sky_type][sy] : vp_pal[22];
        uint32_t sky_c22 = in_sky_y ? g_mist_grad[sky_type][sy]   : vp_shade[22];
        if (in_sky_y && is_ocs) {
            sky_c38 = hg_quantize_ocs12(sky_c38);
            sky_c54 = hg_quantize_ocs12(sky_c54);
            sky_c22 = hg_quantize_ocs12(sky_c22);
        }

        uint32_t *dst_row = out_argb_320x256 + out_y * 320;
        for (int bx = 0; bx < 40; bx++) {
            uint8_t pb[6];
            uint32_t off = (uint32_t)src_y * 40 + (uint32_t)bx;
            for (int p = 0; p < 6; p++) pb[p] = views_buffer[p * views_plane_size + off];
            int base_x = bx << 3;
            for (int bit = 7; bit >= 0; bit--) {
                int x = base_x + (7 - bit);
                uint8_t idx = (uint8_t)((((pb[0] >> bit) & 1U) << 0) |
                                        (((pb[1] >> bit) & 1U) << 1) |
                                        (((pb[2] >> bit) & 1U) << 2) |
                                        (((pb[3] >> bit) & 1U) << 3) |
                                        (((pb[4] >> bit) & 1U) << 4) |
                                        (((pb[5] >> bit) & 1U) << 5));
                if (in_3d_y) {
                    int q = three_player_center ? 2 : ((x >= 160) ? 3 : 2);
                    int lx = three_player_center ? (x - 80) : (x - ((q & 1) ? 160 : 0));
                    if (v3d[q] && lx >= 2 && lx < 144) {
                        if ((idx == 33 || (is_ocs && idx == 1)) && flash_mask && ((flash_mask[off] >> bit) & 1U)) {
                            *dst_row++ = 0xFFFFFFFFU;
                            continue;
                        }
                        if (in_sky_y && vsky[q]) {
                            if (idx == 38) { *dst_row++ = sky_c38; continue; }
                            if (idx == 54) { *dst_row++ = sky_c54; continue; }
                            if (idx == 22) { *dst_row++ = sky_c22; continue; }
                        }
                        if ((idx == 41 || (is_ocs && idx == 9)) && exp_mask && ((exp_mask[off] >> bit) & 1U)) {
                            *dst_row++ = exp_core_col;
                            continue;
                        }
                        if (idx < 32) {
                            *dst_row++ = (idx == 6) ? shade_row6 : vp_shade[idx];
                            continue;
                        }
                    }
                }
                *dst_row++ = pal[idx];
            }
        }
    }

    /*
     * 4. Bottom Overscan Gradient & 15-Line DMA Design Logo (output y = 217..255, 39 lines)
     */
    const uint16_t logo_fg[15] = {
        0x889, 0x668, 0x668, 0x557, 0x557, 0x446, 0x335, 0x335,
        0x445, 0x445, 0x666, 0x666, 0x666, 0x666, 0x666
    };
    for (int oy = 217; oy < 256; oy++) {
        int rel = oy - 217;
        uint32_t blue_val = (uint32_t)((rel * 69) / 39);
        uint32_t bg_col = 0xFF000000U | blue_val;
        uint32_t *dst_row = out_argb_320x256 + oy * 320;

        int logo_y = rel - 9;
        if (logo_buffer && logo_y >= 0 && logo_y < 15) {
            uint32_t fg_col = hg_amiga12_to_argb(logo_fg[logo_y]);
            for (int bx = 0; bx < 40; bx++) {
                uint8_t b = logo_buffer[logo_y * 40 + bx];
                for (int bit = 7; bit >= 0; bit--) {
                    *dst_row++ = ((b >> bit) & 1U) ? fg_col : bg_col;
                }
            }
        } else {
            for (int x = 0; x < 320; x++) *dst_row++ = bg_col;
        }
    }
}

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
                                     uint32_t *out_argb_320x256) {
    hg_composite_game_frame_ex(views_buffer, exp_mask, flash_mask, scrolly_buffer, logo_buffer,
                               field_scroll_pos, sky_type, is_3d_view, has_sky, three_player_center,
                               false, out_argb_320x256);
}

void hg_composite_game_frame_cd32(const uint8_t *views_buffer,
                                  const uint8_t *exp_mask,
                                  const uint8_t *scrolly_buffer,
                                  const uint8_t *logo_buffer,
                                  int field_scroll_pos,
                                  int sky_type,
                                  const bool is_3d_view[4],
                                  const bool has_sky[4],
                                  bool three_player_center,
                                  uint32_t *out_argb_320x256) {
    hg_composite_game_frame_cd32_ex(views_buffer, exp_mask, NULL, scrolly_buffer, logo_buffer,
                                    field_scroll_pos, sky_type, is_3d_view, has_sky, three_player_center, out_argb_320x256);
}
