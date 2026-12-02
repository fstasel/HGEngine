#include "hg_tables.h"
#include "hg_video.h"
#include "hg_endian.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define HG_TABLES_MAGIC 0x48475442U /* "HGTB" */

uint8_t  g_audio_dist[1728];
int8_t   g_block_removal[67][8][4];
uint32_t g_sky_grad[5][44];
uint32_t g_planet_grad[5][44];
uint32_t g_mist_grad[5][44];

static uint32_t make_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static uint32_t lerp_rgb(uint32_t c0, uint32_t c1, int i, int n) {
    if (n <= 1) return c0;
    uint32_t r0 = (c0 >> 16) & 0xFFU, g0 = (c0 >> 8) & 0xFFU, b0 = c0 & 0xFFU;
    uint32_t r1 = (c1 >> 16) & 0xFFU, g1 = (c1 >> 8) & 0xFFU, b1 = c1 & 0xFFU;
    uint32_t r = r0 + ((r1 - r0) * (uint32_t)i) / (uint32_t)(n - 1);
    uint32_t g = g0 + ((g1 - g0) * (uint32_t)i) / (uint32_t)(n - 1);
    uint32_t b = b0 + ((b1 - b0) * (uint32_t)i) / (uint32_t)(n - 1);
    return make_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

static void init_procedural_skies(void) {
    /* Procedural horizon mist & fallback sky/planet gradients (overridden by extracted AGA tables when present) */
    for (int i = 0; i < 44; i++) {
        g_mist_grad[0][i] = 0xFF000000U;
        g_mist_grad[1][i] = make_rgb((uint8_t)i, (uint8_t)(10 + i), (uint8_t)(20 + i * 2));
        g_mist_grad[2][i] = make_rgb((uint8_t)(68 + i * 3), (uint8_t)(60 + i * 4), (uint8_t)(90 + i * 3));
        g_mist_grad[3][i] = make_rgb((uint8_t)(40 + i), (uint8_t)(22 + i), (uint8_t)(10 + i));
        g_mist_grad[4][i] = make_rgb((uint8_t)(18 + i), (uint8_t)(12 + i), (uint8_t)(36 + i * 2));
    }

    static const uint32_t sky_top[5] = { 0xFF000000U, 0xFF001050U, 0xFF002070U, 0xFF280800U, 0xFF140828U };
    static const uint32_t sky_bot[5] = { 0xFF000000U, 0xFF284890U, 0xFF9098C8U, 0xFF702410U, 0xFF403070U };
    static const uint32_t pln_top[5] = { 0xFF102020U, 0xFF581848U, 0xFF184830U, 0xFF701820U, 0xFF482040U };
    static const uint32_t pln_bot[5] = { 0xFF102020U, 0xFF385090U, 0xFF9090B8U, 0xFF503030U, 0xFF604880U };

    for (int s = 0; s < 5; s++) {
        for (int i = 0; i < 44; i++) {
            g_sky_grad[s][i] = (i == 43 && s > 0) ? 0xFF102020U : lerp_rgb(sky_top[s], sky_bot[s], i, 43);
            g_planet_grad[s][i] = (i == 43) ? 0xFF102020U : lerp_rgb(pln_top[s], pln_bot[s], i, 43);
        }
    }
}

static void init_procedural_audio_dist(void) {
    /* Exact Euclidean 12x12x12 distance falloff */
    for (int dz = 0; dz < 12; dz++) {
        for (int dy = 0; dy < 12; dy++) {
            for (int dx = 0; dx < 12; dx++) {
                double d = sqrt((double)(dx * dx + dy * dy + dz * dz));
                int v = (int)floor(63.0 - (63.0 * d) / 12.0 + 0.5);
                if (v < 0) v = 0;
                if (v > 63) v = 63;
                g_audio_dist[dz * 144 + dy * 12 + dx] = (uint8_t)v;
            }
        }
    }
}

static bool s_tables_inited = false;

void hg_tables_reset(void) {
    s_tables_inited = true;

    init_procedural_audio_dist();
    init_procedural_skies();

    /* Default safe fallback (no culling) until extracted from user's Hired Guns executable */
    memset(g_block_removal, -1, sizeof(g_block_removal));
}

void hg_tables_init(void) {
    if (s_tables_inited) return;
    hg_tables_reset();
}

bool hg_tables_extract_from_exe(const uint8_t *exe_buf, size_t exe_sz,
                                bool *out_found_occ, bool *out_found_sky) {
    hg_tables_init();
    if (out_found_occ) *out_found_occ = false;
    if (out_found_sky) *out_found_sky = false;
    if (!exe_buf || exe_sz < 4096) return false;

    bool found_occ = false;
    bool found_sky = false;

    /* 1. Locate 67x8x4 BE16 occlusion table (block_removal):
     *    First 2 clauses of cell 0: {55, 57, -1, -1} (00DC 00E4 FFFF FFFF), {17, 19, 29, 31} (0044 004C 0074 007C) */
    static const uint8_t k_occ_sig[16] = {
        0x00, 0xDC, 0x00, 0xE4, 0xFF, 0xFF, 0xFF, 0xFF,
        0x00, 0x44, 0x00, 0x4C, 0x00, 0x74, 0x00, 0x7C
    };
    const size_t occ_bytes = 67U * 8U * 4U * 2U;
    for (size_t off = 0; off + occ_bytes <= exe_sz; off += 2) {
        if (memcmp(exe_buf + off, k_occ_sig, sizeof(k_occ_sig)) == 0) {
            for (int cell = 0; cell < 67; cell++) {
                for (int c = 0; c < 8; c++) {
                    for (int k = 0; k < 4; k++) {
                        int16_t v = (int16_t)hg_be16(exe_buf + off + ((cell * 8 + c) * 4 + k) * 2);
                        g_block_removal[cell][c][k] = (v < 0) ? (int8_t)-1 : (int8_t)(v >> 2);
                    }
                }
            }
            found_occ = true;
            break;
        }
    }

    /* 2. Locate CD32 AGA 24-bit sky + planet tables:
     *    176 zero bytes (sky 0) followed by sky 1 HI/LO Copper pairs + planet table 1760 bytes later */
    static const uint8_t k_sky1_sig[16] = {
        0x00, 0x01, 0x00, 0x64, 0x00, 0x01, 0x00, 0x89,
        0x00, 0x01, 0x00, 0xAF, 0x00, 0x02, 0x00, 0xC4
    };
    for (size_t off = 176; off + 3520 - 176 <= exe_sz; off += 2) {
        if (memcmp(exe_buf + off, k_sky1_sig, sizeof(k_sky1_sig)) == 0) {
            size_t base = off - 176;
            bool all_zero = true;
            for (size_t z = 0; z < 176; z++) {
                if (exe_buf[base + z] != 0) { all_zero = false; break; }
            }
            if (all_zero && base + 3520 <= exe_sz) {
                for (int s = 0; s < 5; s++) {
                    for (int i = 0; i < 44; i++) {
                        size_t so = base + (size_t)(s * 44 + i) * 4;
                        size_t po = base + 1760 + (size_t)(s * 44 + i) * 4;
                        g_sky_grad[s][i] = hg_aga24_to_argb(hg_be16(exe_buf + so), hg_be16(exe_buf + so + 2));
                        g_planet_grad[s][i] = hg_aga24_to_argb(hg_be16(exe_buf + po), hg_be16(exe_buf + po + 2));
                    }
                }
                found_sky = true;
                break;
            }
        }
    }

    if (out_found_occ) *out_found_occ = found_occ;
    if (out_found_sky) *out_found_sky = found_sky;
    return found_occ || found_sky;
}

typedef struct {
    uint32_t magic;
    uint32_t flags; /* bit 0 = has_occ, bit 1 = has_sky */
    int8_t   block_removal[67][8][4];
    uint32_t sky_grad[5][44];
    uint32_t planet_grad[5][44];
} HG_TablesBlob;

bool hg_tables_save_file(const char *path) {
    if (!path) return false;
    HG_TablesBlob blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = HG_TABLES_MAGIC;
    blob.flags = 3U;
    memcpy(blob.block_removal, g_block_removal, sizeof(g_block_removal));
    memcpy(blob.sky_grad, g_sky_grad, sizeof(g_sky_grad));
    memcpy(blob.planet_grad, g_planet_grad, sizeof(g_planet_grad));
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = (fwrite(&blob, 1, sizeof(blob), f) == sizeof(blob));
    fclose(f);
    return ok;
}

bool hg_tables_load_file(const char *path) {
    hg_tables_init();
    if (!path) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    HG_TablesBlob blob;
    bool ok = (fread(&blob, 1, sizeof(blob), f) == sizeof(blob) && blob.magic == HG_TABLES_MAGIC);
    fclose(f);
    if (!ok) return false;
    memcpy(g_block_removal, blob.block_removal, sizeof(g_block_removal));
    memcpy(g_sky_grad, blob.sky_grad, sizeof(g_sky_grad));
    memcpy(g_planet_grad, blob.planet_grad, sizeof(g_planet_grad));
    return true;
}
