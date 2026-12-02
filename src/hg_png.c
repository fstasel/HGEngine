#include "hg_png.h"
#include "hg_endian.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t png_crc32(const uint8_t *buf, size_t len) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 1) crc = (crc >> 1) ^ 0xEDB88320U;
            else         crc >>= 1;
        }
    }
    return ~crc;
}

static uint32_t png_adler32(const uint8_t *buf, size_t len) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; i++) {
        a = (a + buf[i]) % 65521U;
        b = (b + a) % 65521U;
    }
    return (b << 16) | a;
}

static void write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t len_be[4];
    hg_wbe32(len_be, len);
    fwrite(len_be, 1, 4, f);

    uint8_t *crc_buf = (uint8_t *)malloc(4 + len);
    memcpy(crc_buf, type, 4);
    if (len > 0 && data) memcpy(crc_buf + 4, data, len);
    fwrite(crc_buf, 1, 4 + len, f);

    uint32_t crc = png_crc32(crc_buf, 4 + len);
    free(crc_buf);

    uint8_t crc_be[4];
    hg_wbe32(crc_be, crc);
    fwrite(crc_be, 1, 4, f);
}

bool hg_write_png_argb(const char *filepath, const uint32_t *argb, int width, int height) {
    if (!filepath || !argb || width <= 0 || height <= 0) return false;
    FILE *f = fopen(filepath, "wb");
    if (!f) return false;

    const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);

    uint8_t ihdr[13];
    hg_wbe32(ihdr + 0, (uint32_t)width);
    hg_wbe32(ihdr + 4, (uint32_t)height);
    ihdr[8]  = 8; /* bit depth */
    ihdr[9]  = 6; /* RGBA */
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    write_chunk(f, "IHDR", ihdr, 13);

    size_t row_bytes = (size_t)width * 4 + 1;
    size_t raw_size  = row_bytes * (size_t)height;
    uint8_t *raw = (uint8_t *)malloc(raw_size);
    if (!raw) { fclose(f); return false; }

    for (int y = 0; y < height; y++) {
        uint8_t *row = raw + (size_t)y * row_bytes;
        row[0] = 0; /* Filter: None */
        for (int x = 0; x < width; x++) {
            uint32_t c = argb[y * width + x];
            row[1 + x * 4 + 0] = (uint8_t)((c >> 16) & 0xFF);
            row[1 + x * 4 + 1] = (uint8_t)((c >> 8)  & 0xFF);
            row[1 + x * 4 + 2] = (uint8_t)(c & 0xFF);
            row[1 + x * 4 + 3] = (uint8_t)((c >> 24) & 0xFF);
        }
    }

    /* Pack raw scanlines into stored deflate blocks (max 65535 bytes each) */
    size_t num_blocks = (raw_size + 65534) / 65535;
    size_t z_size = 2 + raw_size + num_blocks * 5 + 4;
    uint8_t *zbuf = (uint8_t *)malloc(z_size);
    size_t zp = 0;
    zbuf[zp++] = 0x78; /* zlib CMF */
    zbuf[zp++] = 0x01; /* zlib FLG */

    size_t rem = raw_size;
    size_t rp  = 0;
    while (rem > 0) {
        uint16_t blk = (rem > 65535) ? 65535 : (uint16_t)rem;
        uint8_t final_bit = (rem == blk) ? 1 : 0;
        zbuf[zp++] = final_bit;
        zbuf[zp++] = (uint8_t)(blk & 0xFF);
        zbuf[zp++] = (uint8_t)(blk >> 8);
        uint16_t nlen = (uint16_t)~blk;
        zbuf[zp++] = (uint8_t)(nlen & 0xFF);
        zbuf[zp++] = (uint8_t)(nlen >> 8);
        memcpy(zbuf + zp, raw + rp, blk);
        zp  += blk;
        rp  += blk;
        rem -= blk;
    }

    uint32_t adler = png_adler32(raw, raw_size);
    hg_wbe32(zbuf + zp, adler);
    zp += 4;

    write_chunk(f, "IDAT", zbuf, (uint32_t)zp);
    write_chunk(f, "IEND", NULL, 0);

    free(zbuf);
    free(raw);
    fclose(f);
    return true;
}
