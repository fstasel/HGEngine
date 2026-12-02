#include "hg_intro.h"
#include "hg_assets.h"
#include "hg_endian.h"
#include <stdlib.h>
#include <string.h>

static const char *k_intro_slides[HG_INTRO_NUM_SLIDES] = {
    "Intro/1.ilbm",
    "Intro/3.ilbm",
    "Intro/4.ilbm",
    "Intro/5.ilbm",
    "Intro/6.ilbm",
    "Intro/7.ilbm",
    "Intro/7_2.ilbm",
    "Intro/8.ilbm",
    "Intro/9.ilbm",
    "Intro/11.ilbm",
    "Intro/12.ilbm",
    "Intro/12_2.ilbm",
    "Intro/10.ilbm",
    "Intro/10_2.ilbm",
    "Intro/10_3.ilbm",
    "Intro/Title.ilbm"
};

bool hg_ilbm_decode_to_640x400(const uint8_t *data, size_t size, uint32_t *out_argb_640x400) {
    if (!data || size < 48 || !out_argb_640x400) return false;
    if (memcmp(data, "FORM", 4) != 0 || memcmp(data + 8, "ILBM", 4) != 0) return false;

    uint16_t w = 0, h = 0;
    uint8_t nplanes = 0, masking = 0, compression = 0;
    uint32_t camg = 0;
    const uint8_t *cmap = NULL;
    uint32_t cmap_sz = 0;
    const uint8_t *body = NULL;
    uint32_t body_sz = 0;

    size_t pos = 12;
    while (pos + 8 <= size) {
        const uint8_t *cid = data + pos;
        uint32_t csz = hg_be32(data + pos + 4);
        pos += 8;
        if (pos + csz > size) csz = (uint32_t)(size - pos);

        if (memcmp(cid, "BMHD", 4) == 0 && csz >= 12) {
            w           = hg_be16(data + pos + 0);
            h           = hg_be16(data + pos + 2);
            nplanes     = data[pos + 8];
            masking     = data[pos + 9];
            compression = data[pos + 10];
        } else if (memcmp(cid, "CAMG", 4) == 0 && csz >= 4) {
            camg = hg_be32(data + pos);
        } else if (memcmp(cid, "CMAP", 4) == 0) {
            cmap    = data + pos;
            cmap_sz = csz;
        } else if (memcmp(cid, "BODY", 4) == 0) {
            body    = data + pos;
            body_sz = csz;
        }

        pos += csz + (csz & 1U);
    }

    if (!body || w == 0 || h == 0 || nplanes == 0 || nplanes > 8) return false;

    uint32_t pal[256];
    memset(pal, 0, sizeof(pal));
    uint32_t num_cols = cmap_sz / 3U;
    if (num_cols > 256U) num_cols = 256U;
    for (uint32_t i = 0; i < num_cols; i++) {
        uint8_t r = cmap[i * 3 + 0];
        uint8_t g = cmap[i * 3 + 1];
        uint8_t b = cmap[i * 3 + 2];
        pal[i] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }

    bool is_ham = ((camg & 0x0800U) != 0);
    bool is_ehb = (!is_ham && (camg & 0x0080U) != 0 && nplanes == 6);
    if (is_ehb) {
        for (int i = 0; i < 32; i++) {
            uint32_t c = pal[i];
            uint32_t r = ((c >> 16) & 0xFFU) >> 1;
            uint32_t g = ((c >> 8)  & 0xFFU) >> 1;
            uint32_t b = (c & 0xFFU) >> 1;
            pal[32 + i] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }

    uint32_t row_bytes = ((uint32_t)w + 15U) / 16U * 2U;
    uint32_t total_planes = (uint32_t)nplanes + ((masking == 1) ? 1U : 0U);
    uint8_t *plane_row = (uint8_t *)calloc(total_planes, row_bytes);
    uint32_t *line_argb = (uint32_t *)malloc((size_t)w * sizeof(uint32_t));
    if (!plane_row || !line_argb) {
        free(plane_row);
        free(line_argb);
        return false;
    }

    memset(out_argb_640x400, 0, (size_t)HG_INTRO_FB_W * (size_t)HG_INTRO_FB_H * sizeof(uint32_t));
    for (int i = 0; i < HG_INTRO_FB_W * HG_INTRO_FB_H; i++) out_argb_640x400[i] = 0xFF000000U;

    size_t bp = 0;
    for (uint16_t y = 0; y < h; y++) {
        for (uint32_t pl = 0; pl < total_planes; pl++) {
            uint8_t *dst = plane_row + pl * row_bytes;
            if (compression == 0) {
                if (bp + row_bytes <= body_sz) {
                    memcpy(dst, body + bp, row_bytes);
                    bp += row_bytes;
                } else {
                    memset(dst, 0, row_bytes);
                    bp = body_sz;
                }
            } else if (compression == 1) {
                /* PackBits / ByteRun1 decompression */
                uint32_t x = 0;
                while (x < row_bytes && bp < body_sz) {
                    int8_t n = (int8_t)body[bp++];
                    if (n >= 0) {
                        uint32_t cnt = (uint32_t)n + 1U;
                        for (uint32_t k = 0; k < cnt && bp < body_sz; k++) {
                            uint8_t v = body[bp++];
                            if (x < row_bytes) dst[x++] = v;
                        }
                    } else if (n != -128) {
                        uint32_t cnt = (uint32_t)(1 - (int)n);
                        uint8_t v = (bp < body_sz) ? body[bp++] : 0;
                        for (uint32_t k = 0; k < cnt; k++) {
                            if (x < row_bytes) dst[x++] = v;
                        }
                    }
                }
            }
        }

        if (y >= HG_INTRO_FB_H) continue;

        /* Convert interleaved bitplanes for this scanline into ARGB8888 */
        uint8_t hr = (uint8_t)((pal[0] >> 16) & 0xFFU);
        uint8_t hg = (uint8_t)((pal[0] >> 8)  & 0xFFU);
        uint8_t hb = (uint8_t)(pal[0] & 0xFFU);

        for (uint16_t x = 0; x < w; x++) {
            uint32_t bx = x >> 3;
            uint8_t  bit = (uint8_t)(0x80U >> (x & 7));
            uint8_t  px = 0;
            for (uint8_t pl = 0; pl < nplanes; pl++) {
                if (plane_row[pl * row_bytes + bx] & bit) {
                    px |= (uint8_t)(1U << pl);
                }
            }

            if (is_ham && nplanes == 8) {
                uint8_t mode = (px >> 6) & 3U;
                uint8_t val  = px & 0x3FU;
                uint8_t v8   = (uint8_t)((val << 2) | (val >> 4));
                if (mode == 0) {
                    uint32_t c = pal[val];
                    hr = (uint8_t)((c >> 16) & 0xFFU);
                    hg = (uint8_t)((c >> 8)  & 0xFFU);
                    hb = (uint8_t)(c & 0xFFU);
                } else if (mode == 1) {
                    hb = v8;
                } else if (mode == 2) {
                    hr = v8;
                } else {
                    hg = v8;
                }
                line_argb[x] = 0xFF000000U | ((uint32_t)hr << 16) | ((uint32_t)hg << 8) | (uint32_t)hb;
            } else if (is_ham && nplanes == 6) {
                uint8_t mode = (px >> 4) & 3U;
                uint8_t val  = px & 0x0FU;
                uint8_t v8   = (uint8_t)((val << 4) | val);
                if (mode == 0) {
                    uint32_t c = pal[val];
                    hr = (uint8_t)((c >> 16) & 0xFFU);
                    hg = (uint8_t)((c >> 8)  & 0xFFU);
                    hb = (uint8_t)(c & 0xFFU);
                } else if (mode == 1) {
                    hb = v8;
                } else if (mode == 2) {
                    hr = v8;
                } else {
                    hg = v8;
                }
                line_argb[x] = 0xFF000000U | ((uint32_t)hr << 16) | ((uint32_t)hg << 8) | (uint32_t)hb;
            } else {
                line_argb[x] = pal[px];
            }
        }

        uint32_t *out_row = out_argb_640x400 + (size_t)y * HG_INTRO_FB_W;
        if (w == HG_INTRO_FB_W) {
            memcpy(out_row, line_argb, (size_t)HG_INTRO_FB_W * sizeof(uint32_t));
        } else if (w == HG_INTRO_FB_W * 2) {
            /* 1280x400 SHRES HAM8 (Intro/Title.ilbm) -> crisp 2:1 box-filtered 640x400! */
            for (int dx = 0; dx < HG_INTRO_FB_W; dx++) {
                uint32_t c0 = line_argb[dx * 2 + 0];
                uint32_t c1 = line_argb[dx * 2 + 1];
                uint32_t r = (((c0 >> 16) & 0xFFU) + ((c1 >> 16) & 0xFFU)) >> 1;
                uint32_t g = (((c0 >> 8)  & 0xFFU) + ((c1 >> 8)  & 0xFFU)) >> 1;
                uint32_t b = ((c0 & 0xFFU) + (c1 & 0xFFU)) >> 1;
                out_row[dx] = 0xFF000000U | (r << 16) | (g << 8) | b;
            }
        } else {
            /* Generic horizontal scaling to 640 */
            for (int dx = 0; dx < HG_INTRO_FB_W; dx++) {
                uint32_t sx = (uint32_t)dx * (uint32_t)w / (uint32_t)HG_INTRO_FB_W;
                if (sx >= w) sx = w - 1;
                out_row[dx] = line_argb[sx];
            }
        }
    }

    free(plane_row);
    free(line_argb);
    return true;
}

static bool intro_load_slide(HG_IntroState *st, const HG_Config *cfg, int idx) {
    if (!st || !cfg || idx < 0 || idx >= HG_INTRO_NUM_SLIDES) return false;
    if (st->cur_loaded_idx == idx && st->cur_argb) return true;
    if (!st->cur_argb) {
        st->cur_argb = (uint32_t *)malloc((size_t)HG_INTRO_FB_W * (size_t)HG_INTRO_FB_H * sizeof(uint32_t));
        if (!st->cur_argb) return false;
    }

    uint8_t *raw = NULL;
    size_t raw_sz = 0;
    if (!hg_asset_load(cfg, k_intro_slides[idx], true, &raw, &raw_sz)) {
        return false;
    }
    bool ok = hg_ilbm_decode_to_640x400(raw, raw_sz, st->cur_argb);
    free(raw);
    if (ok) st->cur_loaded_idx = idx;
    return ok;
}

static bool intro_load_ocs_dat(HG_IntroState *st, const HG_Config *cfg) {
    uint8_t *raw = NULL;
    size_t raw_sz = 0;
    if (!hg_asset_load(cfg, "Front/Intro.dat", true, &raw, &raw_sz)) return false;
    if (raw_sz < 232018U) {
        free(raw);
        return false;
    }

    /* Copy intro_music (+592, 157474 B OctaMED MMD0) */
    free(st->intro_mod);
    st->intro_mod = (uint8_t *)malloc(157474U);
    if (st->intro_mod) {
        memcpy(st->intro_mod, raw + 592U, 157474U);
        st->intro_mod_sz = 157474U;
    }

    /* Decode intro_screen1 (+158066, 352x280x6 HAM6, 44B/row, palette at +231986) -> 640x400 ARGB */
    uint16_t pal16[16];
    for (int i = 0; i < 16; i++) pal16[i] = hg_be16(raw + 231986U + (size_t)i * 2U);

    uint32_t *tmp352 = (uint32_t *)malloc(352U * 280U * sizeof(uint32_t));
    if (!tmp352) {
        free(raw);
        return false;
    }
    const uint8_t *planes = raw + 158066U;
    const uint32_t p_sz = 44U * 280U;
    for (int y = 0; y < 280; y++) {
        uint8_t r4 = (uint8_t)((pal16[0] >> 8) & 0xF);
        uint8_t g4 = (uint8_t)((pal16[0] >> 4) & 0xF);
        uint8_t b4 = (uint8_t)( pal16[0]       & 0xF);
        for (int x = 0; x < 352; x++) {
            uint32_t boff = (uint32_t)y * 44U + (uint32_t)(x >> 3);
            int bit = 7 - (x & 7);
            uint8_t code = 0;
            for (int p = 0; p < 6; p++) {
                code |= (uint8_t)(((planes[(uint32_t)p * p_sz + boff] >> bit) & 1U) << p);
            }
            uint8_t ctl = (code >> 4) & 3U;
            uint8_t val = code & 0xFU;
            if (ctl == 0) {
                r4 = (uint8_t)((pal16[val] >> 8) & 0xF);
                g4 = (uint8_t)((pal16[val] >> 4) & 0xF);
                b4 = (uint8_t)( pal16[val]       & 0xF);
            } else if (ctl == 1) {
                b4 = val;
            } else if (ctl == 2) {
                r4 = val;
            } else {
                g4 = val;
            }
            tmp352[y * 352 + x] = 0xFF000000U |
                                  (((uint32_t)r4 * 17U) << 16) |
                                  (((uint32_t)g4 * 17U) << 8)  |
                                   ((uint32_t)b4 * 17U);
        }
    }
    for (int y = 0; y < HG_INTRO_FB_H; y++) {
        int sy = (y * 280) / HG_INTRO_FB_H;
        const uint32_t *srow = tmp352 + sy * 352;
        uint32_t *drow = st->cur_argb + y * HG_INTRO_FB_W;
        for (int x = 0; x < HG_INTRO_FB_W; x++) {
            int sx = (x * 352) / HG_INTRO_FB_W;
            drow[x] = srow[sx];
        }
    }
    free(tmp352);
    free(raw);
    st->is_ocs_intro   = true;
    st->cur_loaded_idx = 0;
    return true;
}

bool hg_intro_init(HG_IntroState *st, const HG_Config *cfg) {
    if (!st || !cfg) return false;
    memset(st, 0, sizeof(*st));
    st->cur_loaded_idx = -1;

    /* Load Intro/Intro.mod (OctaMED MMD0 music module) */
    hg_asset_load(cfg, "Intro/Intro.mod", true, &st->intro_mod, &st->intro_mod_sz);

    st->cur_argb = (uint32_t *)malloc((size_t)HG_INTRO_FB_W * (size_t)HG_INTRO_FB_H * sizeof(uint32_t));
    if (!st->cur_argb) return false;

    st->loaded = intro_load_slide(st, cfg, 0);
    if (!st->loaded) {
        st->loaded = intro_load_ocs_dat(st, cfg);
    }
    st->slide_idx = 0;
    st->fade_state = 1; /* Fade in from black */
    st->fade_pos = 0;
    st->slide_ticks = 0;
    st->finished = !st->loaded;
    return st->loaded;
}

void hg_intro_free(HG_IntroState *st) {
    if (!st) return;
    free(st->cur_argb);
    free(st->intro_mod);
    memset(st, 0, sizeof(*st));
    st->cur_loaded_idx = -1;
}

void hg_intro_reset(HG_IntroState *st, const HG_Config *cfg) {
    if (!st || !cfg) return;
    st->slide_idx   = 0;
    st->fade_state  = 1;
    st->fade_pos    = 0;
    st->slide_ticks = 0;
    st->finished    = !st->loaded;
    if (!st->is_ocs_intro) {
        intro_load_slide(st, cfg, 0);
    }
}

void hg_intro_next(HG_IntroState *st, const HG_Config *cfg) {
    if (!st || !cfg || st->finished) return;
    if (st->fade_state == 1) {
        /* Finish fade-in immediately if clicked mid-fade */
        st->fade_state = 0;
        st->fade_pos   = 32;
        return;
    }
    if (st->fade_state == 2) return; /* Already fading out to next slide */

    if (st->is_ocs_intro) {
        st->fade_state = 2;
        st->fade_pos   = 32;
        return;
    }

    if (st->slide_idx >= HG_INTRO_NUM_SLIDES - 1) {
        /* Finished Title.ilbm -> transition to Front-End Main Menu */
        st->finished = true;
        return;
    }

    /* Authentic Intro.c:68 & 90 fade-to-black transitions after slide 0 (1.ilbm) and slide 14 (10_3.ilbm -> Title.ilbm) */
    if (st->slide_idx == 0 || st->slide_idx == HG_INTRO_NUM_SLIDES - 2) {
        st->fade_state = 2;
        st->fade_pos   = 32;
    } else {
        st->slide_idx++;
        st->slide_ticks = 0;
        st->fade_state  = 0;
        st->fade_pos    = 32;
        intro_load_slide(st, cfg, st->slide_idx);
    }
}

void hg_intro_prev(HG_IntroState *st, const HG_Config *cfg) {
    if (!st || !cfg || st->is_ocs_intro) return;
    if (st->slide_idx > 0) {
        st->slide_idx--;
        st->slide_ticks = 0;
        st->fade_state  = 0;
        st->fade_pos    = 32;
        st->finished    = false;
        intro_load_slide(st, cfg, st->slide_idx);
    }
}

void hg_intro_tick_50hz(HG_IntroState *st, const HG_Config *cfg) {
    if (!st || !cfg || !st->loaded || st->finished) return;

    if (st->fade_state == 1) {
        /* Fade in over 32 ticks (~0.64s) */
        st->fade_pos++;
        if (st->fade_pos >= 32) {
            st->fade_pos   = 32;
            st->fade_state = 0;
        }
    } else if (st->fade_state == 2) {
        /* Fade out over 32 ticks (~0.64s), then advance to next slide */
        st->fade_pos--;
        if (st->fade_pos <= 0) {
            st->fade_pos = 0;
            if (st->is_ocs_intro) {
                st->finished = true;
                return;
            }
            st->slide_idx++;
            st->slide_ticks = 0;
            if (st->slide_idx >= HG_INTRO_NUM_SLIDES) {
                st->finished = true;
            } else {
                intro_load_slide(st, cfg, st->slide_idx);
                st->fade_state = 1; /* Smooth fade-in on 3.ilbm and Title.ilbm */
            }
        }
    } else {
        st->slide_ticks++;
        /* Auto-advance slideshow gently if idle (12s for OCS single screen, 5s/8s for CD32) */
        int auto_limit = st->is_ocs_intro ? 600 : ((st->slide_idx == HG_INTRO_NUM_SLIDES - 1) ? 400 : 250);
        if (st->slide_ticks >= auto_limit) {
            hg_intro_next(st, cfg);
        }
    }
}

void hg_intro_render(const HG_IntroState *st, uint32_t *out_argb_640x400) {
    if (!out_argb_640x400) return;
    const size_t n = (size_t)HG_INTRO_FB_W * (size_t)HG_INTRO_FB_H;
    if (!st || !st->cur_argb) {
        for (size_t i = 0; i < n; i++) out_argb_640x400[i] = 0xFF000000U;
        return;
    }

    int fade = st->fade_pos;
    if (fade >= 32) {
        memcpy(out_argb_640x400, st->cur_argb, n * sizeof(uint32_t));
    } else if (fade <= 0) {
        for (size_t i = 0; i < n; i++) out_argb_640x400[i] = 0xFF000000U;
    } else {
        uint32_t f = (uint32_t)fade;
        for (size_t i = 0; i < n; i++) {
            uint32_t c = st->cur_argb[i];
            uint32_t r = (((c >> 16) & 0xFFU) * f) >> 5;
            uint32_t g = (((c >> 8)  & 0xFFU) * f) >> 5;
            uint32_t b = ((c & 0xFFU) * f) >> 5;
            out_argb_640x400[i] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
}
