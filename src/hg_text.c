#include "hg_text.h"
#include "hg_scrolly_tr.h"
#include "hg_endian.h"
#include <string.h>

/* 97-byte foreign character remapping table for bytes 129..225 (Miscroutines.s:1848-1857) */
static const uint8_t s_foreign_table[97] = {
    129,130,131,132,133,134,134,135,135,136,
    137,138,139,140,140,141,141,141,142,143,
    144,145,146,146,147,148,148,148,148,148,
    148,149,150,151,152,153,154,155,155,156,
    156,156,156,156,157,157,157,157,157,157,
    157,157,157,157,157,157,157,157,157,157,
    157,157,157,157,157,157,157,157,157,157,
    157,157,157,157,157,157,157,157,157,157,
    157,157,157,157,157,157,157,157,157,157,
    157,157,157,157,157,157,158
};

void hg_font_from_amiga(HG_Font *font, const uint8_t *font_bytes) {
    memset(font, 0, sizeof(*font));
    if (!font_bytes) return;

    uint32_t data_off   = hg_be32(font_bytes + 0);
    uint16_t width      = hg_be16(font_bytes + 4);
    uint16_t height     = hg_be16(font_bytes + 6);
    uint16_t mask_plane = hg_be16(font_bytes + 8);
    uint16_t num_planes = hg_be16(font_bytes + 10);
    if (data_off < 20U || data_off > 4096U ||
        width == 0 || width > 128 ||
        height == 0 || height > 128 ||
        num_planes == 0 || num_planes > 8) {
        return;
    }

    font->glyph_data = font_bytes + data_off;
    font->width      = width;
    font->height     = height;
    font->mask_plane = mask_plane;
    font->num_planes = num_planes;
    font->spacing    = font_bytes[12];
    font->clip       = font_bytes[13];
    for (int i = 0; i < 6; i++) {
        font->plane_op[i] = font_bytes[14 + i];
    }
    /* Copy proportional character widths (+20..+159, or +20..+149 when data_off == 150) */
    uint32_t max_widths = 140;
    if (data_off > 20 && (data_off - 20) < max_widths) {
        max_widths = data_off - 20;
    }
    for (uint32_t i = 0; i < max_widths; i++) {
        font->widths[i] = font_bytes[20 + i];
    }
}

void hg_font_set_color5(HG_Font *font, uint8_t pen_color5) {
    for (int p = 0; p < 5; p++) {
        font->plane_op[p] = ((pen_color5 >> p) & 1U) ? HG_BOB_SET : HG_BOB_CLEAR;
    }
}

void hg_font_set_color6(HG_Font *font, uint8_t pen_color6) {
    for (int p = 0; p < 6; p++) {
        font->plane_op[p] = ((pen_color6 >> p) & 1U) ? HG_BOB_SET : HG_BOB_CLEAR;
    }
}

/* Helper to measure pixel width of the rest of the current line for CENTRE (252) and CENTREON (247) */
static int16_t measure_line_width(const HG_Font *font,
                                  const uint8_t *a1,
                                  const uint8_t *phrasebook,
                                  const uint8_t * const stack_in[8],
                                  int sp_in) {
    const uint8_t *copy_stack[8];
    for (int i = 0; i < sp_in; i++) copy_stack[i] = stack_in[i];
    int sp = sp_in;

    int16_t width_sum = 0;
    while (a1) {
        uint8_t c = *a1++;
        if (c == HG_TEXT_ENDTEXT || c == HG_TEXT_NEWLINE) {
            break;
        } else if (c == HG_TEXT_PHRASEBOOK) {
            uint8_t hi = *a1++;
            uint8_t lo = *a1++;
            uint16_t phrase_id = (uint16_t)((hi << 8) | lo);
            uint16_t max_phrases = phrasebook ? (hg_be16(phrasebook) / 2U) : 0U;
            if (phrasebook && phrase_id >= 1 && phrase_id <= max_phrases && sp < 8) {
                copy_stack[sp++] = a1;
                int16_t rel_off = (int16_t)hg_be16(phrasebook + (phrase_id - 1) * 2);
                a1 = phrasebook + rel_off;
            }
        } else if (c == HG_TEXT_ENDPHRASE) {
            if (sp > 0) {
                a1 = copy_stack[--sp];
            } else {
                break;
            }
        } else if (c <= 240 && c >= 32) {
            uint16_t idx = (uint16_t)(c - 32);
            if (idx < 140) {
                /* Wait: on 68000, `move.b text_widths(a3,d0.w),d0` followed by `add.w d0,d1`:
                 * `d0` had high byte = 0 (from `and.w #$ff,d0` / `subi.w #32,d0`) and low byte = `0` for `~`!
                 * Wait why did `M73 AUTO-GUN~~~~` print at X=162? Let's check what bytes are inside `item_rec`!
                 */
                width_sum = (int16_t)(width_sum + font->widths[idx]);
            }
        }
    }
    return width_sum;
}

int hg_blit_text(const HG_BobCanvas *canvas,
                 HG_Font *font,
                 const uint8_t *text_stream,
                 const uint8_t *phrasebook,
                 int16_t x,
                 int16_t y,
                 uint16_t d6_mask,
                 int16_t scale,
                 int16_t yoffset) {
    if (!canvas || !font || !font->glyph_data || !text_stream) return 0;
    if (scale <= 0) scale = 1;

    const uint8_t *phrase_stack[8];
    int sp = 0;

    HG_Bob bob;
    memset(&bob, 0, sizeof(bob));
    bob.image_data = font->glyph_data;
    bob.width      = font->width;
    bob.height     = font->height;
    bob.mask_plane = font->mask_plane;
    bob.control    = 0;
    bob.clip       = font->clip;
    for (int p = 0; p < 6; p++) bob.plane_op[p] = font->plane_op[p];

    uint16_t fixed_step = (font->spacing == 0) ? font->width : 0;
    uint32_t glyph_stride = (uint32_t)(font->width >> 3) * (uint32_t)font->height * (uint32_t)font->num_planes;

    const uint8_t *a1 = text_stream;
    int16_t d5 = x;
    int16_t d7 = y;

    while (a1) {
        uint8_t d0 = *a1++;
        if (d0 == HG_TEXT_ENDTEXT) {
            break;
        } else if (d0 == HG_TEXT_RELPOS) {
            uint8_t xh = *a1++;
            uint8_t xl = *a1++;
            uint8_t yh = *a1++;
            uint8_t yl = *a1++;
            int16_t dx = (int16_t)((xh << 8) | xl);
            int16_t dy = (int16_t)((yh << 8) | yl);
            d5 = (int16_t)(d5 + dx);
            d7 = (int16_t)(d7 + dy * scale);
        } else if (d0 == HG_TEXT_ABSPOS) {
            uint8_t xh = *a1++;
            uint8_t xl = *a1++;
            uint8_t yh = *a1++;
            uint8_t yl = *a1++;
            d5 = (int16_t)((xh << 8) | xl);
            d7 = (int16_t)(((int16_t)((yh << 8) | yl)) * scale + yoffset);
        } else if (d0 == HG_TEXT_NEWLINE) {
            d7 = (int16_t)(d7 + (int16_t)font->height * scale);
            d5 = 0;
        } else if (d0 == HG_TEXT_ALIGN) {
            d5 = (int16_t)(d5 & ~0x0F);
        } else if (d0 == HG_TEXT_CENTRE) {
            uint16_t w = measure_line_width(font, a1, phrasebook, phrase_stack, sp);
            d5 = (int16_t)(canvas->window_start_x + ((canvas->window_end_x - canvas->window_start_x) >> 1) - (w >> 1));
        } else if (d0 == HG_TEXT_CENTREON) {
            uint8_t cx = *a1++;
            uint16_t w = measure_line_width(font, a1, phrasebook, phrase_stack, sp);
            d5 = (int16_t)(d5 + (int16_t)cx - (int16_t)(w >> 1));
        } else if (d0 == HG_TEXT_SUPERSCRIPT) {
            d7 = (int16_t)(d7 - (int16_t)(font->height >> 2) * scale);
        } else if (d0 == HG_TEXT_SUBSCRIPT) {
            d7 = (int16_t)(d7 + (int16_t)(font->height >> 2) * scale);
        } else if (d0 == HG_TEXT_SETPEN) {
            uint8_t pen = *a1++;
            hg_font_set_color6(font, pen);
            for (int p = 0; p < 6; p++) bob.plane_op[p] = font->plane_op[p];
        } else if (d0 == HG_TEXT_PHRASEBOOK) {
            uint8_t hi = *a1++;
            uint8_t lo = *a1++;
            uint16_t phrase_id = (uint16_t)((hi << 8) | lo);
            uint16_t max_phrases = phrasebook ? (hg_be16(phrasebook) / 2U) : 0U;
            if (phrasebook && phrase_id >= 1 && phrase_id <= max_phrases && sp < 8) {
                phrase_stack[sp++] = a1;
                int16_t rel_off = (int16_t)hg_be16(phrasebook + (phrase_id - 1) * 2);
                a1 = phrasebook + rel_off;
            }
        } else if (d0 == HG_TEXT_ENDPHRASE) {
            if (sp > 0) {
                a1 = phrase_stack[--sp];
            } else {
                break;
            }
        } else if (d0 >= 32 && d0 <= 240) {
            uint16_t c = d0;
            if (c >= 129 && c <= 225) {
                c = s_foreign_table[c - 129];
                if (bob.width == 32) {
                    c = (uint16_t)(c - 4);
                }
            }
            uint16_t glyph_idx = (uint16_t)(c - 32);
            bob.image_data = font->glyph_data + (uint32_t)glyph_idx * glyph_stride;
            hg_draw_bob(canvas, &bob, d5, d7, d6_mask);

            if (fixed_step == 0 && glyph_idx < 140) {
                d5 = (int16_t)(d5 + (int8_t)font->widths[glyph_idx]);
            }
            d5 = (int16_t)(d5 + fixed_step);
        }
    }
    return 0;
}

void hg_itoa_wu(uint16_t val, char out5[5]) {
    hg_itoa_wuz(val, out5);
    for (int i = 0; i < 4; i++) {
        if (out5[i] == '0') out5[i] = ' ';
        else break;
    }
}

void hg_itoa_wuz(uint16_t val, char out5[5]) {
    static const uint16_t divs[5] = {10000, 1000, 100, 10, 1};
    for (int i = 0; i < 5; i++) {
        out5[i] = (char)('0' + (val / divs[i]));
        val = (uint16_t)(val % divs[i]);
    }
}

void hg_itoa_3u(uint16_t val, char out3[3]) {
    val %= 1000;
    out3[0] = (char)('0' + (val / 100));
    val %= 100;
    out3[1] = (char)('0' + (val / 10));
    out3[2] = (char)('0' + (val % 10));
}

void hg_itoa_bu(uint16_t val, char out2[2]) {
    val %= 100;
    out2[0] = (char)('0' + (val / 10));
    out2[1] = (char)('0' + (val % 10));
}

void hg_scrolly_init(HG_ScrollyState *s, const char *p1, const char *p2, const char *p3, const char *p4) {
    int prev_lang = s ? s->lang : 0;
    memset(s, 0, sizeof(*s));
    s->lang = prev_lang;
    s->colr = 1;
    s->random_num = 0x5A3C;
    s->players_alive = 4;
    s->player_names[0] = p1 ? p1 : "Cheule";
    s->player_names[1] = p2 ? p2 : "CIM";
    s->player_names[2] = p3 ? p3 : "Rorian";
    s->player_names[3] = p4 ? p4 : "Jenillee";
    for (int i = 0; i < 4; i++) s->active_names[i] = s->player_names[i];
}

void hg_scrolly_sync_active_players(HG_ScrollyState *s, const char * const active_names[4], int num_active) {
    if (!s) return;
    if (num_active < 0) num_active = 0;
    if (num_active > 4) num_active = 4;
    s->players_alive = (uint16_t)num_active;
    for (int i = 0; i < 4; i++) {
        if (i < num_active && active_names && active_names[i]) {
            s->active_names[i] = active_names[i];
        } else {
            s->active_names[i] = (num_active > 0 && active_names && active_names[0]) ? active_names[0] : s->player_names[0];
        }
    }
}

bool hg_scrolly_push_msg(HG_ScrollyState *s, const uint8_t *msg) {
    if (!s || !msg) return false;
    if (s->queue_count >= HG_SCROLLY_QUEUE_MAX) return false;

    int tail = (s->queue_head + s->queue_count) % HG_SCROLLY_QUEUE_MAX;
    const uint8_t *tr_msg = hg_scrolly_translate_msg(s->lang, msg, s->tr_bufs[tail], sizeof(s->tr_bufs[tail]));

    /* Avoid duplicate queuing if same message text is already in queue */
    for (int i = 0; i < s->queue_count; i++) {
        int idx = (s->queue_head + i) % HG_SCROLLY_QUEUE_MAX;
        if (s->msg_queue[idx] == tr_msg ||
            (s->msg_queue[idx] && strcmp((const char *)s->msg_queue[idx], (const char *)tr_msg) == 0)) {
            return false;
        }
    }

    s->msg_queue[tail] = tr_msg;
    s->queue_count++;

    if (!s->curr_ptr) {
        s->curr_ptr = s->msg_queue[s->queue_head];
        s->ch_width = 0;
        s->scrolly_on = 0;
    }
    return true;
}

void hg_scrolly_tick(HG_ScrollyState *s, const HG_Font *game_font) {
    if (!s || !game_font || !game_font->glyph_data) return;

    /* 1. Shift Rows 1..6 (48 bytes = 384 bits each) of Plane 1 and Plane 0 left by 1 bit */
    if (s->scrolly_on != 12) {
        uint8_t empty_rows = 0;
        for (int plane = 0; plane < 2; plane++) {
            uint8_t *plane_base = s->buffer + plane * 432;
            for (int row = 1; row <= 6; row++) {
                uint8_t *r = plane_base + row * 48;
                uint8_t row_or = 0;
                for (int b = 0; b < 47; b++) {
                    r[b] = (uint8_t)((r[b] << 1) | (r[b + 1] >> 7));
                    row_or |= r[b];
                }
                r[47] = (uint8_t)(r[47] << 1);
                row_or |= r[47];
                if (row_or == 0) empty_rows++;
            }
        }
        s->scrolly_on = empty_rows;
    }

    /* 2. Check message queue & character shift counter */
    if (!s->curr_ptr) return;
    s->scrolly_on = 0;

    if (s->ch_width > 0) {
        s->ch_width--;
        return;
    }

    /* 3. Fetch next byte from active message or substituted mercenary name */
    uint8_t d0 = *s->curr_ptr++;
    if (d0 == 0) {
        if (s->ret_name_ptr) {
            s->curr_ptr = s->ret_name_ptr;
            s->ret_name_ptr = NULL;
            s->colr = 1; /* Reset color back to 1 after mercenary name */
            d0 = *s->curr_ptr++;
        }
        if (d0 == 0) {
            /* Advance to next message in queue */
            if (s->queue_count > 0) {
                s->queue_head = (s->queue_head + 1) % HG_SCROLLY_QUEUE_MAX;
                s->queue_count--;
            }
            if (s->queue_count > 0) {
                s->curr_ptr = s->msg_queue[s->queue_head];
            } else {
                s->curr_ptr = NULL;
            }
            return;
        }
    }

    /* 4. Handle \x1b (27) player name escape codes and 1..3 color codes (ColdStartup.s:3388-3439) */
    while (d0 == 27) {
        uint8_t cmd = *s->curr_ptr++;
        const char *chosen_name = s->player_names[0];
        if (cmd == 'p') {
            /* Direct player slot \x1bp1..4 -> scrolld_pl1..4 */
            uint8_t p = *s->curr_ptr++;
            int p_idx = (p >= '1' && p <= '4') ? (p - '1') : 0;
            chosen_name = s->player_names[p_idx];
        } else if (cmd == '5') {
            /* Random talk-capable player \x1b5 -> scroll_pl1..4 (0..players_alive-1) */
            s->random_num = (uint16_t)(s->random_num * 47 + 13);
            int alive = (s->players_alive > 0) ? (int)s->players_alive : 1;
            int p_idx = (((s->random_num & 0xFF) * alive) >> 8);
            if (p_idx < 0 || p_idx >= alive) p_idx = 0;
            chosen_name = s->active_names[p_idx] ? s->active_names[p_idx] : s->player_names[0];
        } else if (cmd >= '1' && cmd <= '4') {
            /* Active speaker index \x1b1..4 -> scroll_pl1..4 */
            int p_idx = cmd - '1';
            chosen_name = s->active_names[p_idx] ? s->active_names[p_idx] : s->player_names[p_idx];
        }
        s->ret_name_ptr = s->curr_ptr;
        s->colr = 2; /* Mercenary names always print in Color 2 (Bright Yellow $FF0) */
        s->curr_ptr = (const uint8_t *)chosen_name;
        d0 = *s->curr_ptr++;
    }

    if (d0 >= 1 && d0 <= 3) {
        s->colr = d0;
        return;
    }

    if (d0 < 32) return;

    /* 5. Foreign character remapping & glyph blit into rightmost word (bytes 46..47) of Rows 1..6 */
    uint16_t c = d0;
    if (c >= 129 && c <= 225) {
        c = s_foreign_table[c - 129];
    }
    uint16_t glyph_idx = (uint16_t)(c - 32);
    if (glyph_idx >= 140) return;

    s->ch_width = game_font->widths[glyph_idx];
    const uint8_t *glyph_ptr = game_font->glyph_data + (uint32_t)glyph_idx * 12;

    if (s->colr & 1U) {
        uint8_t *p0 = s->buffer;
        for (int row = 0; row < 6; row++) {
            p0[(row + 1) * 48 + 46] = glyph_ptr[row * 2 + 0];
            p0[(row + 1) * 48 + 47] = glyph_ptr[row * 2 + 1];
        }
    }
    if (s->colr & 2U) {
        uint8_t *p1 = s->buffer + 432;
        for (int row = 0; row < 6; row++) {
            p1[(row + 1) * 48 + 46] = glyph_ptr[row * 2 + 0];
            p1[(row + 1) * 48 + 47] = glyph_ptr[row * 2 + 1];
        }
    }

    if (s->ch_width > 0) {
        s->ch_width--;
    }
}
