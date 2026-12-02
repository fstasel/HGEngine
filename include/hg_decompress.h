#ifndef HG_DECOMPRESS_H
#define HG_DECOMPRESS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Check if buffer begins with "RNC\x01" */
bool hg_is_rnc1(const uint8_t *data, size_t size);

/* Read uncompressed size from 18-byte RNC1 header */
uint32_t hg_rnc1_unpacked_size(const uint8_t *data, size_t size);

/*
 * Unpack Rob Northen Computing (RNC) ProPack Method 1 stream (ported from Sources/RNC_1.S).
 * Supports both separate src/dst and in-place unpacking when dst buffer is large enough.
 * Returns unpacked byte length (> 0) on success, or <= 0 on error.
 */
int32_t hg_rnc1_unpack(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_capacity);

/*
 * Unpack DMA Design's custom backward-bitstream LZSS format (ported from cr_decrunch in Sources/Miscroutines.s:4205).
 * Header layout:
 *   +0: uint8_t  init_bits_minus_1
 *   +1: uint8_t  checksum
 *   +2: uint32_t unpacked_size (big-endian)
 *   +6: uint32_t packed_size   (big-endian)
 * Returns unpacked_size (> 0) on success (with valid XOR checksum == 0), or -1 on error.
 */
int32_t hg_cr_decrunch(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_capacity);

#endif /* HG_DECOMPRESS_H */
