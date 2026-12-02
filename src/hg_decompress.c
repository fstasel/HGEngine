#include "hg_decompress.h"
#include "hg_endian.h"
#include <stdlib.h>
#include <string.h>

bool hg_is_rnc1(const uint8_t *data, size_t size) {
    if (!data || size < 18) return false;
    return data[0] == 'R' && data[1] == 'N' && data[2] == 'C' && data[3] == 1;
}

uint32_t hg_rnc1_unpacked_size(const uint8_t *data, size_t size) {
    if (!hg_is_rnc1(data, size)) return 0;
    return hg_be32(data + 4);
}

/* RNC Method 1 Huffman table structure matching RNC_1.S (16 entries * 8 bytes) */
typedef struct {
    uint16_t mask[16];       /* +0..+63 (interleaved with code in 68k asm) */
    uint16_t code[16];
    uint8_t  bit_depth[16];  /* +64 + i*4 + 0 */
    uint8_t  value[16];      /* +64 + i*4 + 1 */
    uint16_t extra_mask[16]; /* +64 + i*4 + 2 */
    int      count;
} RNC1_HufTable;

typedef struct {
    const uint8_t *input;
    const uint8_t *input_end;
    uint32_t       bit_buffer;
    int            bit_count;
} RNC1_BitStream;

static inline uint8_t rnc_read_byte_safe(const RNC1_BitStream *bs, const uint8_t *p) {
    if (p < bs->input_end) return *p;
    return 0;
}

/* Matches RNC_1.S input_bits / input_bits3 */
static uint16_t rnc1_input_bits(RNC1_BitStream *bs, uint16_t mask, int count) {
    uint16_t result = (uint16_t)(bs->bit_buffer & mask);
    bs->bit_count -= count;
    if (bs->bit_count < 0) {
        /* input_bits3 in RNC_1.S */
        int rem_count = bs->bit_count + count;
        bs->bit_buffer >>= rem_count;
        uint16_t lo_word = (uint16_t)(bs->bit_buffer & 0xFFFF);

        bs->input += 2;
        uint16_t next_word = (uint16_t)(((uint16_t)rnc_read_byte_safe(bs, bs->input + 1) << 8) |
                                        (uint16_t)rnc_read_byte_safe(bs, bs->input));
        bs->bit_buffer = ((uint32_t)next_word << 16) | lo_word;

        int shift_after = count - rem_count;
        bs->bit_count = 16 - shift_after;
        bs->bit_buffer >>= shift_after;
    } else {
        bs->bit_buffer >>= count;
    }
    return result;
}

/* Matches RNC_1.S make_huftable */
static void rnc1_make_huftable(RNC1_BitStream *bs, RNC1_HufTable *tbl) {
    memset(tbl, 0, sizeof(*tbl));
    int num_codes = (int)rnc1_input_bits(bs, 0x1F, 5);
    if (num_codes == 0) {
        tbl->count = 0;
        return;
    }
    if (num_codes > 16) num_codes = 16;

    uint8_t lengths[16];
    for (int i = 0; i < num_codes; i++) {
        lengths[i] = (uint8_t)rnc1_input_bits(bs, 0x0F, 4);
    }

    uint32_t d0 = 0x80000000U;
    uint32_t d2 = 0;
    int idx = 0;

    for (uint8_t bit_len = 1; bit_len < 17; bit_len++) {
        for (int i = 0; i < num_codes; i++) {
            if (lengths[i] == bit_len) {
                tbl->mask[idx] = (uint16_t)((1U << bit_len) - 1U);

                /* Reverse top bit_len bits of 32-bit canonical prefix d2 into code */
                uint16_t d5 = (uint16_t)(d2 >> 16);
                uint16_t d6 = 0;
                for (int b = 0; b < bit_len; b++) {
                    uint16_t msb = (d5 & 0x8000U) ? 1U : 0U;
                    d5 <<= 1;
                    d6 = (uint16_t)((d6 >> 1) | (msb << 15));
                }
                d6 >>= (16 - bit_len);
                tbl->code[idx] = d6;

                tbl->bit_depth[idx] = bit_len;
                tbl->value[idx] = (uint8_t)i;
                if (i >= 2) {
                    tbl->extra_mask[idx] = (uint16_t)((1U << (i - 1)) - 1U);
                } else {
                    tbl->extra_mask[idx] = 0;
                }
                idx++;
                d2 += d0;
            }
        }
        d0 >>= 1;
    }
    tbl->count = idx;
}

/* Matches RNC_1.S input_value */
static uint32_t rnc1_input_value(RNC1_BitStream *bs, const RNC1_HufTable *tbl) {
    int idx = 0;
    while (idx < tbl->count) {
        if (((uint16_t)bs->bit_buffer & tbl->mask[idx]) == tbl->code[idx]) {
            break;
        }
        idx++;
    }
    if (idx >= tbl->count) return 0;

    uint8_t depth = tbl->bit_depth[idx];
    rnc1_input_bits(bs, 0, depth);

    uint8_t val = tbl->value[idx];
    if (val < 2) {
        return val;
    }
    uint8_t extra_bits = (uint8_t)(val - 1);
    uint16_t extra = rnc1_input_bits(bs, tbl->extra_mask[idx], extra_bits);
    return (uint32_t)extra | (1U << extra_bits);
}

static uint16_t rnc_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 1) crc = (uint16_t)((crc >> 1) ^ 0xA001U);
            else         crc >>= 1;
        }
    }
    return crc;
}

int32_t hg_rnc1_unpack(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_capacity) {
    if (!hg_is_rnc1(src, src_size)) return 0;

    uint32_t unpacked_size = hg_be32(src + 4);
    uint32_t packed_size   = hg_be32(src + 8);
    uint16_t expected_crc  = hg_be16(src + 12);
    if (unpacked_size > dst_capacity) return -1;
    if (18 + packed_size > src_size) return -1;

    /* Copy packed payload to temp buffer if unpacking in-place */
    uint8_t *temp_src = NULL;
    const uint8_t *in_base = src;
    if (dst >= src && dst < src + src_size) {
        /* Safe overlap handling */
        temp_src = (uint8_t *)malloc(src_size + 16);
        if (!temp_src) return -1;
        memset(temp_src, 0, src_size + 16);
        memcpy(temp_src, src, src_size);
        in_base = temp_src;
    }

    RNC1_BitStream bs;
    bs.input     = in_base + 18;
    bs.input_end = in_base + 18 + packed_size;
    bs.bit_count = 0;
    bs.bit_buffer = ((uint32_t)rnc_read_byte_safe(&bs, bs.input + 1) << 8) |
                    (uint32_t)rnc_read_byte_safe(&bs, bs.input);

    /* Discard first 2 lock/flag bits */
    rnc1_input_bits(&bs, 2, 2);

    uint8_t *output = dst;
    uint8_t *output_hi = dst + unpacked_size;

    RNC1_HufTable raw_table, pos_table, len_table;

    while (output < output_hi) {
        rnc1_make_huftable(&bs, &raw_table);
        rnc1_make_huftable(&bs, &pos_table);
        rnc1_make_huftable(&bs, &len_table);

        uint16_t subchunks = rnc1_input_bits(&bs, 0xFFFF, 16);
        int32_t counts = (int32_t)subchunks - 1;
        bool first_iter = true;

        while (true) {
            if (!first_iter) {
                uint32_t offset = rnc1_input_value(&bs, &pos_table);
                const uint8_t *match_src = output - offset - 1;
                uint32_t match_len = rnc1_input_value(&bs, &len_table) + 2;
                for (uint32_t i = 0; i < match_len; i++) {
                    if (output < output_hi && match_src >= dst) {
                        *output++ = *match_src++;
                    }
                }
            }
            first_iter = false;

            uint32_t raw_len = rnc1_input_value(&bs, &raw_table);
            if (raw_len > 0) {
                for (uint32_t i = 0; i < raw_len; i++) {
                    if (output < output_hi) {
                        *output++ = rnc_read_byte_safe(&bs, bs.input++);
                    }
                }
                /* Re-prime bit_buffer after raw byte advance (RNC_1.S lines 210-218) */
                uint32_t next_w = ((uint32_t)rnc_read_byte_safe(&bs, bs.input + 1) << 8) |
                                  (uint32_t)rnc_read_byte_safe(&bs, bs.input);
                uint32_t mask = (1U << bs.bit_count) - 1U;
                bs.bit_buffer = (bs.bit_buffer & mask) | (next_w << bs.bit_count);
            }

            if (--counts < 0) break;
        }
    }

    if (temp_src) free(temp_src);
    uint16_t actual_crc = rnc_crc16(dst, unpacked_size);
    if (actual_crc != expected_crc) {
        return -2;
    }
    return (int32_t)unpacked_size;
}

/*
 * Port of cr_decrunch / decrunchc in Sources/Miscroutines.s (lines 4205-4338)
 */
typedef struct {
    const uint8_t *a0;
    uint8_t        d2_curr_byte;
    uint8_t        d3_checksum;
    int            d4_curr_bits;
} CR_BitState;

static uint16_t cr_read_bits(CR_BitState *st, int num_bits) {
    uint16_t d0 = 0;
    for (int i = 0; i < num_bits; i++) {
        st->d4_curr_bits--;
        if (st->d4_curr_bits == 0) {
            st->d2_curr_byte = *(--st->a0);
            st->d3_checksum ^= st->d2_curr_byte;
            st->d4_curr_bits = 8;
        }
        uint16_t carry = st->d2_curr_byte & 1U;
        st->d2_curr_byte >>= 1;
        d0 = (uint16_t)((d0 << 1) | carry);
    }
    return d0;
}

static void cr_do_duplicate(CR_BitState *st, uint8_t **a1_ptr, uint8_t *dst_base, uint8_t *dst_end, int num_offset_bits, int count_minus_1) {
    uint16_t offset = cr_read_bits(st, num_offset_bits);
    for (int i = 0; i <= count_minus_1; i++) {
        (*a1_ptr)--;
        uint8_t *a2 = *a1_ptr + offset + 1;
        if (*a1_ptr >= dst_base && *a1_ptr < dst_end && a2 >= dst_base && a2 < dst_end) {
            **a1_ptr = *a2;
        }
    }
}

int32_t hg_cr_decrunch(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_capacity) {
    if (!src || !dst || src_size < 10) return -1;

    uint8_t  init_bits = src[0];
    uint8_t  checksum  = src[1];
    uint32_t unpacked_len = hg_be32(src + 2);
    uint32_t packed_len   = hg_be32(src + 6);

    if (unpacked_len == 0 || unpacked_len > dst_capacity) return -1;
    if (packed_len > src_size) return -1;

    /* Copy to temporary buffer if src and dst overlap */
    uint8_t *temp_src = NULL;
    const uint8_t *in_base = src;
    if (dst >= src && dst < src + src_size) {
        temp_src = (uint8_t *)malloc(src_size);
        if (!temp_src) return -1;
        memcpy(temp_src, src, src_size);
        in_base = temp_src;
    }

    CR_BitState st;
    st.d4_curr_bits = (int)init_bits + 1;
    st.d3_checksum  = checksum;
    st.a0           = in_base + packed_len;
    st.d2_curr_byte = *(--st.a0);
    st.d3_checksum ^= st.d2_curr_byte;

    uint8_t *a3_base = dst;
    uint8_t *a1      = dst + unpacked_len;
    uint8_t *dst_end = dst + unpacked_len;

    while (a1 > a3_base) {
        uint16_t b1 = cr_read_bits(&st, 1);
        if (b1 == 1) {
            uint16_t code2 = cr_read_bits(&st, 2);
            if (code2 < 2) {
                int d5 = (int)code2 + 2;
                int d1 = (int)code2 + 9;
                cr_do_duplicate(&st, &a1, a3_base, dst_end, d1, d5);
            } else if (code2 == 3) {
                int d5 = (int)cr_read_bits(&st, 8) + 8;
                for (int i = 0; i <= d5; i++) {
                    uint8_t byte_val = (uint8_t)cr_read_bits(&st, 8);
                    --a1;
                    if (a1 >= a3_base) *a1 = byte_val;
                }
            } else { /* code2 == 2 */
                int d5 = (int)cr_read_bits(&st, 8);
                cr_do_duplicate(&st, &a1, a3_base, dst_end, 12, d5);
            }
        } else {
            uint16_t b2 = cr_read_bits(&st, 1);
            if (b2 == 1) {
                cr_do_duplicate(&st, &a1, a3_base, dst_end, 8, 1);
            } else {
                int d5 = (int)cr_read_bits(&st, 3);
                for (int i = 0; i <= d5; i++) {
                    uint8_t byte_val = (uint8_t)cr_read_bits(&st, 8);
                    --a1;
                    if (a1 >= a3_base) *a1 = byte_val;
                }
            }
        }
    }

    if (temp_src) free(temp_src);
    if (st.d3_checksum != 0) return -2;
    return (int32_t)unpacked_len;
}
