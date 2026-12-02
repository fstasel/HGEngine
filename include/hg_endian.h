#ifndef HG_ENDIAN_H
#define HG_ENDIAN_H

#include <stdint.h>

static inline uint16_t hg_be16(const void *p) {
    const uint8_t *b = (const uint8_t *)p;
    return (uint16_t)((uint16_t)b[0] << 8 | (uint16_t)b[1]);
}

static inline int16_t hg_sbe16(const void *p) {
    return (int16_t)hg_be16(p);
}

static inline uint32_t hg_be32(const void *p) {
    const uint8_t *b = (const uint8_t *)p;
    return ((uint32_t)b[0] << 24) |
           ((uint32_t)b[1] << 16) |
           ((uint32_t)b[2] << 8)  |
           ((uint32_t)b[3]);
}

static inline int32_t hg_sbe32(const void *p) {
    return (int32_t)hg_be32(p);
}

static inline void hg_wbe16(void *p, uint16_t v) {
    uint8_t *b = (uint8_t *)p;
    b[0] = (uint8_t)(v >> 8);
    b[1] = (uint8_t)(v & 0xFF);
}

static inline void hg_wbe32(void *p, uint32_t v) {
    uint8_t *b = (uint8_t *)p;
    b[0] = (uint8_t)((v >> 24) & 0xFF);
    b[1] = (uint8_t)((v >> 16) & 0xFF);
    b[2] = (uint8_t)((v >> 8)  & 0xFF);
    b[3] = (uint8_t)(v & 0xFF);
}

/* Convert Amiga 12-bit 0x0RGB color word to 32-bit ARGB8888 */
static inline uint32_t hg_amiga12_to_argb(uint16_t c12) {
    uint32_t r = (c12 >> 8) & 0xF;
    uint32_t g = (c12 >> 4) & 0xF;
    uint32_t b = c12 & 0xF;
    r = (r << 4) | r;
    g = (g << 4) | g;
    b = (b << 4) | b;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

/* Combine Amiga AGA hi 12-bit and lo 12-bit color words to 32-bit ARGB8888 */
static inline uint32_t hg_aga24_to_argb(uint16_t hi12, uint16_t lo12) {
    uint32_t r = (((hi12 >> 8) & 0xF) << 4) | ((lo12 >> 8) & 0xF);
    uint32_t g = (((hi12 >> 4) & 0xF) << 4) | ((lo12 >> 4) & 0xF);
    uint32_t b = ((hi12 & 0xF) << 4)        | (lo12 & 0xF);
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

#endif /* HG_ENDIAN_H */
