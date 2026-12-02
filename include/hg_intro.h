#ifndef HG_INTRO_H
#define HG_INTRO_H

#include "hg_config.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/*
 * Exact CD32 Intro Slideshow & IFF ILBM (256-color AGA + HAM8) Decoder
 * Port of Sources/CD32intro/Intro.c (16 slides + Intro/Intro.mod).
 *
 * Slide order (Intro.c:56-97):
 *   0:  Intro/1.ilbm     (fade in from black)
 *   1:  Intro/3.ilbm     (fade out from 1 -> snap to 3)
 *   2:  Intro/4.ilbm
 *   3:  Intro/5.ilbm
 *   4:  Intro/6.ilbm
 *   5:  Intro/7.ilbm
 *   6:  Intro/7_2.ilbm
 *   7:  Intro/8.ilbm
 *   8:  Intro/9.ilbm
 *   9:  Intro/11.ilbm
 *   10: Intro/12.ilbm
 *   11: Intro/12_2.ilbm
 *   12: Intro/10.ilbm
 *   13: Intro/10_2.ilbm
 *   14: Intro/10_3.ilbm
 *   15: Intro/Title.ilbm (fade out from 10_3 -> 1280x400 HAM8 Title screen)
 */

#define HG_INTRO_NUM_SLIDES 16
#define HG_INTRO_FB_W       640
#define HG_INTRO_FB_H       400

typedef struct {
    bool      loaded;
    bool      is_ocs_intro;
    int       slide_idx;      /* 0..15 */
    int       fade_state;     /* 0 = steady, 1 = fading in, 2 = fading out to next slide */
    int       fade_pos;       /* 0..32 (0 = black, 32 = full brightness) */
    int       slide_ticks;    /* 50Hz ticks spent on current slide (optional auto-advance) */
    bool      finished;

    uint32_t *cur_argb;       /* 640x400 decoded ARGB8888 for current slide */
    int       cur_loaded_idx; /* which slide is currently decoded in cur_argb */

    uint8_t  *intro_mod;      /* Intro/Intro.mod (OctaMED MMD0) */
    size_t    intro_mod_sz;
} HG_IntroState;

/* Decode an IFF ILBM file (uncompressed or ByteRun1, 1..8 planes, indexed 256-col or HAM8/HAM6)
 * into a 640x400 ARGB8888 framebuffer (horizontally downsampling 1280x400 SHRES HAM8 to 640x400). */
bool hg_ilbm_decode_to_640x400(const uint8_t *data, size_t size, uint32_t *out_argb_640x400);

/* Initialize CD32 intro state & load Intro/Intro.mod + first slide. */
bool hg_intro_init(HG_IntroState *st, const HG_Config *cfg);
void hg_intro_free(HG_IntroState *st);

/* Reset intro to slide 0 with fade-in. */
void hg_intro_reset(HG_IntroState *st, const HG_Config *cfg);

/* Advance to next slide (on click / Space / Enter / Right); sets st->finished = true after Title.ilbm. */
void hg_intro_next(HG_IntroState *st, const HG_Config *cfg);

/* Go back to previous slide (Left arrow, convenience). */
void hg_intro_prev(HG_IntroState *st, const HG_Config *cfg);

/* 50Hz PAL tick for fade-in / fade-out transitions and gentle auto-advance. */
void hg_intro_tick_50hz(HG_IntroState *st, const HG_Config *cfg);

/* Render current slide (with fade multiplier applied) into out_argb_640x400. */
void hg_intro_render(const HG_IntroState *st, uint32_t *out_argb_640x400);

#endif /* HG_INTRO_H */
