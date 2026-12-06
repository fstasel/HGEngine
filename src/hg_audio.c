#include "hg_audio.h"
#include "hg_tables.h"
#include "hg_endian.h"
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HG_AUDIO_RATE     44100
#define HG_PAULA_PAL_HZ   3546895.0
#define HG_CIA_PAL_HZ     709379.0
#define HG_MAX_SFX_VOICES 32

typedef struct {
    const int8_t *pcm;
    uint32_t      oneshot_len;
    uint32_t      repeat_len;
} HG_Sample8SVX;

typedef struct {
    bool          active;
    const int8_t *pcm;
    uint32_t      oneshot_len;
    uint32_t      repeat_len;
    double        pos;
    double        step;
    int           vol;        /* 0..63 */
    float         pan_l;
    float         pan_r;
    int           logical_ch; /* 0..3 originating Amiga channel */
    int           bank;
    int           sample_id;
    int           fire_owner; /* 0..3 player index for weapon fire SFX (-1 = not a player fire sound) */
    uint64_t      seq;        /* allocation order for fallback voice stealing */
} HG_Voice;

/* OctaMED MMD0 Runtime State */
typedef struct {
    bool          active;
    const int8_t *pcm;
    uint32_t      len;
    uint32_t      rep_start;
    uint32_t      rep_len;
    double        pos;
    double        step;

    int           instr;        /* 0..62 */
    int           note;         /* 0..62 */
    int           period;
    int           target_period;
    int           porta_speed;
    int           vol;          /* 0..64 */
    int           cmd;
    int           qual;
    int           vib_pos;
    int           vib_speed;
    int           vib_depth;
    int           hold_cnt;
    int           decay_spd;
    int           arp_step;
} HG_MedTrack;

typedef struct {
    bool           playing;
    const uint8_t *data;
    size_t         size;

    uint32_t       song_off;
    uint32_t       blockarr_off;
    uint32_t       smplarr_off;
    uint16_t       num_blocks;
    uint16_t       song_len;
    uint8_t        num_samples;
    uint8_t        flags;
    int8_t         play_transp;
    int            master_vol;   /* 1..64 */
    uint8_t        trk_vol[16];

    int            tempo;        /* deftempo */
    int            tempo2;       /* ticks per row */
    int            cur_seq;      /* 0..song_len-1 */
    int            cur_line;     /* 0..block_lines */
    int            cur_tick;     /* 0..tempo2-1 */
    double         tick_samples; /* samples per MED tick */
    double         tick_accum;
    bool           pat_break;
    bool           pos_jump;
    int            next_seq;

    HG_MedTrack    trk[4];
} HG_MedPlayer;

/* Exact OctaMED _periods table (MEDmodplayer.s:1697-1702) */
static const uint16_t k_med_periods[72] = {
    856,808,762,720,678,640,604,570,538,508,480,453,
    428,404,381,360,339,320,302,285,269,254,240,226,
    214,202,190,180,170,160,151,143,135,127,120,113,
    214,202,190,180,170,160,151,143,135,127,120,113,
    214,202,190,180,170,160,151,143,135,127,120,113,
    214,202,190,180,170,160,151,143,135,127,120,113
};

static const int8_t k_sine_tab[32] = {
    0, 24, 49, 74, 97,120,141,161,180,197,212,224,235,244,250,253,
    255,253,250,244,235,224,212,197,180,161,141,120, 97, 74, 49, 24
};

static const uint16_t k_sttempo[10] = {
    0x0F00, 0x0A00, 0x0780, 0x05A0, 0x0480, 0x03C0, 0x0320, 0x02D0, 0x0280, 0x0240
};

typedef struct {
    bool              initialized;
    SDL_AudioDeviceID dev;
    int               sfx_vol;     /* 0..100 */
    int               music_vol;   /* 0..100 */
    uint32_t          rng;

    const uint8_t    *banks[3];
    size_t            bank_sz[3];

    HG_Voice          sfx_voices[HG_MAX_SFX_VOICES];
    uint64_t          next_voice_seq;
    HG_Voice          amb_voice;
    const uint8_t    *amb_src_ptr;
    HG_MedPlayer      med;
} HG_AudioState;

static HG_AudioState g_aud;

/* Parse an IFF 8SVX chunk (FORM...8SVX VHDR + BODY) safely */
static bool hg_parse_8svx(const uint8_t *buf, size_t max_sz, HG_Sample8SVX *out) {
    if (!buf || max_sz < 48 || !out) return false;
    memset(out, 0, sizeof(*out));

    size_t limit = (max_sz < 4096) ? max_sz : 4096;
    const uint8_t *vhdr = NULL;
    const uint8_t *body = NULL;

    for (size_t i = 0; i + 8 <= limit; i++) {
        if (!vhdr && memcmp(buf + i, "VHDR", 4) == 0 && i + 20 <= max_sz) {
            vhdr = buf + i + 8;
        } else if (memcmp(buf + i, "BODY", 4) == 0 && i + 8 <= max_sz) {
            body = buf + i + 4;
            break;
        }
    }
    if (!body) return false;

    uint32_t body_len = hg_be32(body);
    const uint8_t *pcm = body + 4;
    size_t avail = (size_t)((buf + max_sz) - pcm);
    if (body_len > avail) body_len = (uint32_t)avail;
    if (body_len < 2) return false;

    uint32_t oneshot = body_len;
    uint32_t repeat  = 0;
    if (vhdr) {
        oneshot = hg_be32(vhdr + 0) & ~1U;
        repeat  = hg_be32(vhdr + 4) & ~1U;
        if (oneshot + repeat > body_len) {
            if (oneshot > body_len) { oneshot = body_len; repeat = 0; }
            else { repeat = body_len - oneshot; }
        }
    }
    out->pcm         = (const int8_t *)pcm;
    out->oneshot_len = oneshot;
    out->repeat_len  = repeat;
    return true;
}

static void med_update_tick_samples(HG_MedPlayer *m) {
    int t = m->tempo;
    if (t < 1) t = 33;
    if (t <= 10) {
        double cia_ticks = (double)k_sttempo[t - 1];
        m->tick_samples = (double)HG_AUDIO_RATE * cia_ticks / HG_CIA_PAL_HZ;
    } else {
        double cia_ticks = 470000.0 / (double)t;
        m->tick_samples = (double)HG_AUDIO_RATE * cia_ticks / HG_CIA_PAL_HZ;
    }
    if (m->tick_samples < 64.0) m->tick_samples = 64.0;
}

static void med_trigger_note(HG_MedPlayer *m, int ch, int note, int instr, bool retrigger) {
    HG_MedTrack *tr = &m->trk[ch];
    if (instr > 0 && instr <= 63) {
        tr->instr = instr - 1;
        const uint8_t *smp_rec = m->data + m->song_off + (size_t)tr->instr * 8;
        tr->vol = smp_rec[6];
        if (tr->vol > 64) tr->vol = 64;
    }

    if (note > 0 && tr->instr >= 0 && tr->instr < m->num_samples) {
        const uint8_t *smp_rec = m->data + m->song_off + (size_t)tr->instr * 8;
        int8_t strans = (int8_t)smp_rec[7];
        int n = (note - 1) + (int)m->play_transp + (int)strans;
        if (n < 0) n = 0;
        if (n > 62) n = 62;
        int per = k_med_periods[n];

        tr->note = n;
        if (tr->cmd == 3 || tr->cmd == 5) {
            tr->target_period = per;
            return;
        }
        tr->period = per;
        tr->step   = (HG_PAULA_PAL_HZ / (double)per) / (double)HG_AUDIO_RATE;

        if (retrigger) {
            uint32_t ptr_off = m->smplarr_off + (uint32_t)tr->instr * 4;
            if (ptr_off + 4 <= m->size) {
                uint32_t ihdr_off = hg_be32(m->data + ptr_off);
                if (ihdr_off > 0 && ihdr_off + 6 < m->size) {
                    uint32_t slen = hg_be32(m->data + ihdr_off + 0);
                    int16_t  styp = hg_sbe16(m->data + ihdr_off + 4);
                    if (styp == 0 && slen > 0) {
                        if (ihdr_off + 6 + slen > m->size) slen = (uint32_t)(m->size - (ihdr_off + 6));
                        uint32_t rep    = (uint32_t)hg_be16(smp_rec + 0) * 2U;
                        uint32_t replen = (uint32_t)hg_be16(smp_rec + 2) * 2U;
                        if (replen <= 2 || rep >= slen) { rep = 0; replen = 0; }
                        else if (rep + replen > slen) { replen = slen - rep; }

                        tr->pcm       = (const int8_t *)(m->data + ihdr_off + 6);
                        tr->len       = slen;
                        tr->rep_start = rep;
                        tr->rep_len   = replen;
                        tr->pos       = 0.0;
                        tr->active    = true;
                        tr->vib_pos   = 0;
                        tr->hold_cnt  = 0;
                        tr->decay_spd = 0;
                    }
                }
            }
        }
    }
}

static void med_step_row(HG_MedPlayer *m) {
    if (!m->playing || m->song_len == 0 || m->num_blocks == 0) return;
    if (m->cur_seq >= m->song_len) m->cur_seq = 0;

    uint8_t blk_idx = m->data[m->song_off + 508 + m->cur_seq];
    if (blk_idx >= m->num_blocks) blk_idx = 0;

    uint32_t bptr_off = m->blockarr_off + (uint32_t)blk_idx * 4;
    if (bptr_off + 4 > m->size) { m->playing = false; return; }
    uint32_t blk_off = hg_be32(m->data + bptr_off);
    if (blk_off == 0 || blk_off + 2 > m->size) { m->playing = false; return; }

    int num_trks  = m->data[blk_off + 0];
    int num_lines = (int)m->data[blk_off + 1] + 1;
    if (num_trks < 1) num_trks = 4;
    if (m->cur_line >= num_lines) m->cur_line = 0;

    const uint8_t *row_ptr = m->data + blk_off + 2 + (size_t)m->cur_line * (size_t)num_trks * 3;
    int max_ch = (num_trks < 4) ? num_trks : 4;

    m->pat_break = false;
    m->pos_jump  = false;

    for (int ch = 0; ch < max_ch; ch++) {
        if (row_ptr + (size_t)ch * 3 + 3 > m->data + m->size) break;
        uint8_t b0 = row_ptr[ch * 3 + 0];
        uint8_t b1 = row_ptr[ch * 3 + 1];
        uint8_t b2 = row_ptr[ch * 3 + 2];

        int note  = b0 & 0x3F;
        int instr = ((b1 >> 4) & 0x0F) | (((b0 >> 7) & 1) << 4) | (((b0 >> 6) & 1) << 5);
        int cmd   = b1 & 0x0F;
        int qual  = b2;

        HG_MedTrack *tr = &m->trk[ch];
        tr->cmd  = cmd;
        tr->qual = qual;
        tr->arp_step = 0;

        bool retrigger = !(cmd == 0xF && qual == 0xFD);
        if (cmd == 0x3 && qual > 0) tr->porta_speed = qual;
        if (cmd == 0x4) {
            if (qual >> 4)  tr->vib_speed = qual >> 4;
            if (qual & 0xF) tr->vib_depth = qual & 0xF;
        }

        if (note > 0 || instr > 0) {
            med_trigger_note(m, ch, note, instr, retrigger);
        }

        /* Tick-0 commands */
        switch (cmd) {
            case 0x8: /* Hold / Decay */
                tr->hold_cnt  = qual & 0x0F;
                tr->decay_spd = (qual >> 4) & 0x0F;
                break;
            case 0x9: /* Set secondary tempo (ticks/row) */
                if (qual > 0 && qual <= 32) m->tempo2 = qual;
                break;
            case 0xB: /* Position jump */
                m->pos_jump = true;
                m->next_seq = qual;
                break;
            case 0xC: /* Set volume (hex if flags & 0x10 else BCD) */
                if (m->flags & 0x10) {
                    tr->vol = qual;
                } else {
                    tr->vol = ((qual >> 4) * 10) + (qual & 0x0F);
                }
                if (tr->vol > 64) tr->vol = 64;
                break;
            case 0xF:
                if (qual == 0x00) {
                    m->pat_break = true;
                } else if (qual >= 0x01 && qual <= 0xF0) {
                    m->tempo = qual;
                    med_update_tick_samples(m);
                } else if (qual == 0xFE) {
                    m->playing = false;
                } else if (qual == 0xFF) {
                    tr->active = false;
                    tr->vol = 0;
                }
                break;
        }
    }
}

static void med_apply_effects(HG_MedPlayer *m) {
    /* Exact MEDmodplayer.s:818-945 per-tick effect execution (runs on tick 0 too when FLAG_STSLIDE 0x20 is clear!) */
    for (int ch = 0; ch < 4; ch++) {
        HG_MedTrack *tr = &m->trk[ch];
        if (!tr->active) continue;
        int per = tr->period;
        switch (tr->cmd) {
            case 0x0: /* Arpeggio */
                if (tr->qual != 0) {
                    int rem = m->cur_tick % 3;
                    int semi = (rem == 1) ? (tr->qual >> 4) : ((rem == 0) ? (tr->qual & 0xF) : 0);
                    int n = tr->note + semi;
                    if (n < 0) n = 0;
                    if (n > 62) n = 62;
                    per = k_med_periods[n];
                }
                break;
            case 0x1: /* Slide up */
                tr->period -= tr->qual;
                if (tr->period < 113) tr->period = 113;
                per = tr->period;
                break;
            case 0x2: /* Slide down */
                tr->period += tr->qual;
                if (tr->period > 856) tr->period = 856;
                per = tr->period;
                break;
            case 0x3: /* Tone portamento */
            case 0x5:
                if (tr->target_period > 0) {
                    if (tr->period < tr->target_period) {
                        tr->period += tr->porta_speed;
                        if (tr->period > tr->target_period) tr->period = tr->target_period;
                    } else if (tr->period > tr->target_period) {
                        tr->period -= tr->porta_speed;
                        if (tr->period < tr->target_period) tr->period = tr->target_period;
                    }
                    per = tr->period;
                }
                if (tr->cmd == 0x5) {
                    int up = (tr->qual >> 4) & 0xF, dn = tr->qual & 0xF;
                    tr->vol += up - dn;
                    if (tr->vol < 0) tr->vol = 0;
                    if (tr->vol > 64) tr->vol = 64;
                }
                break;
            case 0x4: { /* Vibrato */
                int idx = tr->vib_pos & 31;
                int delta = (k_sine_tab[idx] * tr->vib_depth) >> 7;
                if (tr->vib_pos & 32) delta = -delta;
                per = tr->period + delta;
                if (per < 113) per = 113;
                tr->vib_pos = (tr->vib_pos + tr->vib_speed) & 63;
                break;
            }
            case 0xA:
            case 0xD: { /* Volume slide */
                int up = (tr->qual >> 4) & 0xF, dn = tr->qual & 0xF;
                tr->vol += up - dn;
                if (tr->vol < 0) tr->vol = 0;
                if (tr->vol > 64) tr->vol = 64;
                break;
            }
            case 0xF:
                if (tr->qual == 0xF1 && m->cur_tick == 3) {
                    tr->pos = 0.0;
                } else if (tr->qual == 0xF2 && m->cur_tick == 3) {
                    tr->pos = 0.0;
                } else if (tr->qual == 0xF3 && m->cur_tick > 0 && (m->cur_tick % 2) == 0) {
                    tr->pos = 0.0;
                }
                break;
        }
        if (tr->decay_spd > 0) {
            if (tr->hold_cnt > 0) tr->hold_cnt--;
            else {
                tr->vol -= tr->decay_spd;
                if (tr->vol <= 0) { tr->vol = 0; tr->active = false; }
            }
        }
        if (per > 0) {
            tr->step = (HG_PAULA_PAL_HZ / (double)per) / (double)HG_AUDIO_RATE;
        }
    }
}

static void med_step_tick(HG_MedPlayer *m) {
    if (!m->playing) return;

    if (m->cur_tick == 0) {
        med_step_row(m);
        /* Exact MEDmodplayer.s:815-818: if FLAG_STSLIDE (bit 5 = 0x20) is CLEAR, run effects on tick 0 as well! */
        if (m->playing && (m->flags & 0x20) == 0) {
            med_apply_effects(m);
        }
    } else {
        med_apply_effects(m);
    }

    m->cur_tick++;
    if (m->cur_tick >= m->tempo2) {
        m->cur_tick = 0;
        if (m->pos_jump) {
            m->cur_seq  = (m->next_seq < m->song_len) ? m->next_seq : 0;
            m->cur_line = 0;
        } else {
            uint8_t blk_idx = m->data[m->song_off + 508 + m->cur_seq];
            if (blk_idx >= m->num_blocks) blk_idx = 0;
            uint32_t blk_off = hg_be32(m->data + m->blockarr_off + (uint32_t)blk_idx * 4);
            int num_lines = (blk_off + 2 <= m->size) ? ((int)m->data[blk_off + 1] + 1) : 64;
            m->cur_line++;
            if (m->pat_break || m->cur_line >= num_lines) {
                m->cur_line = 0;
                m->cur_seq++;
                if (m->cur_seq >= m->song_len) m->cur_seq = 0;
            }
        }
    }
}

static float sample_voice(HG_Voice *v) {
    if (!v->active || !v->pcm) return 0.0f;
    uint32_t idx = (uint32_t)v->pos;
    uint32_t total = v->oneshot_len + v->repeat_len;
    if (idx >= total) {
        if (v->repeat_len > 2) {
            double rem = v->pos - (double)v->oneshot_len;
            v->pos = (double)v->oneshot_len + fmod(rem, (double)v->repeat_len);
            idx = (uint32_t)v->pos;
            if (idx >= total) idx = v->oneshot_len;
        } else {
            v->active = false;
            return 0.0f;
        }
    }
    float s = (float)v->pcm[idx] * ((float)v->vol / 63.0f);
    v->pos += v->step;
    return s;
}

static void hg_audio_callback(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int16_t *out = (int16_t *)stream;
    int frames = len / (int)(2 * sizeof(int16_t));

    float sfx_gain = ((float)g_aud.sfx_vol / 100.0f) * 95.0f;
    float mus_gain = ((float)g_aud.music_vol / 100.0f) * 68.0f;

    /* Paula stereo panning for 4 music tracks (0,3 left-biased; 1,2 right-biased) */
    static const float k_pan_l[4] = {0.82f, 0.28f, 0.28f, 0.82f};
    static const float k_pan_r[4] = {0.28f, 0.82f, 0.82f, 0.28f};

    for (int f = 0; f < frames; f++) {
        float mix_l = 0.0f;
        float mix_r = 0.0f;

        /* 1. Polyphonic SFX voices (up to HG_MAX_SFX_VOICES concurrent samples without interrupting!) */
        for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
            if (g_aud.sfx_voices[i].active) {
                float s = sample_voice(&g_aud.sfx_voices[i]) * sfx_gain;
                mix_l += s * g_aud.sfx_voices[i].pan_l;
                mix_r += s * g_aud.sfx_voices[i].pan_r;
            }
        }

        /* 2. Ambient loop voice */
        if (g_aud.amb_voice.active) {
            float s = sample_voice(&g_aud.amb_voice) * sfx_gain * 0.72f;
            mix_l += s * 0.75f;
            mix_r += s * 0.75f;
        }

        /* 3. OctaMED MMD0 4-channel music */
        if (g_aud.med.playing) {
            if (g_aud.med.tick_accum <= 0.0) {
                med_step_tick(&g_aud.med);
                g_aud.med.tick_accum += g_aud.med.tick_samples;
            }
            g_aud.med.tick_accum -= 1.0;

            float mvol_scale = (float)g_aud.med.master_vol / 64.0f;
            for (int ch = 0; ch < 4; ch++) {
                HG_MedTrack *tr = &g_aud.med.trk[ch];
                if (!tr->active || !tr->pcm || tr->len == 0) continue;
                uint32_t idx = (uint32_t)tr->pos;
                if (tr->rep_len > 2 && idx >= tr->rep_start + tr->rep_len) {
                    double rem = tr->pos - (double)tr->rep_start;
                    tr->pos = (double)tr->rep_start + fmod(rem, (double)tr->rep_len);
                    idx = (uint32_t)tr->pos;
                } else if (idx >= tr->len) {
                    if (tr->rep_len > 2) {
                        tr->pos = (double)tr->rep_start;
                        idx = tr->rep_start;
                    } else {
                        tr->active = false;
                        continue;
                    }
                }
                if (idx < tr->len) {
                    float tvol = ((float)tr->vol / 64.0f) * ((float)g_aud.med.trk_vol[ch] / 64.0f) * mvol_scale;
                    float s = (float)tr->pcm[idx] * tvol * mus_gain;
                    mix_l += s * k_pan_l[ch];
                    mix_r += s * k_pan_r[ch];
                }
                tr->pos += tr->step;
            }
        }

        /* Soft clamp to signed 16-bit */
        if (mix_l >  32767.0f) mix_l =  32767.0f;
        if (mix_l < -32768.0f) mix_l = -32768.0f;
        if (mix_r >  32767.0f) mix_r =  32767.0f;
        if (mix_r < -32768.0f) mix_r = -32768.0f;
        out[f * 2 + 0] = (int16_t)mix_l;
        out[f * 2 + 1] = (int16_t)mix_r;
    }
}

bool hg_audio_init(bool headless) {
    hg_tables_init();
    memset(&g_aud, 0, sizeof(g_aud));
    g_aud.sfx_vol   = 85;
    g_aud.music_vol = 75;
    g_aud.rng       = 0x13579BDFU;

    if (headless) return true;

    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            fprintf(stderr, "[Audio] SDL_INIT_AUDIO unavailable (%s) — continuing silently.\n", SDL_GetError());
            return true;
        }
    }

    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq     = HG_AUDIO_RATE;
    want.format   = AUDIO_S16SYS;
    want.channels = 2;
    want.samples  = 1024;
    want.callback = hg_audio_callback;

    g_aud.dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_aud.dev == 0) {
        fprintf(stderr, "[Audio] SDL_OpenAudioDevice failed (%s) — continuing silently.\n", SDL_GetError());
        return true;
    }
    g_aud.initialized = true;
    SDL_PauseAudioDevice(g_aud.dev, 0);
    return true;
}

void hg_audio_shutdown(void) {
    if (g_aud.initialized && g_aud.dev != 0) {
        SDL_CloseAudioDevice(g_aud.dev);
    }
    memset(&g_aud, 0, sizeof(g_aud));
}

void hg_audio_set_banks(const uint8_t *chip_dat, size_t chip_sz,
                        const uint8_t *fast_dat, size_t fast_sz,
                        const uint8_t *extra_dat, size_t extra_sz) {
    if (g_aud.initialized) SDL_LockAudioDevice(g_aud.dev);
    g_aud.banks[HG_SFX_BANK_CHIP]  = chip_dat;  g_aud.bank_sz[HG_SFX_BANK_CHIP]  = chip_sz;
    g_aud.banks[HG_SFX_BANK_FAST]  = fast_dat;  g_aud.bank_sz[HG_SFX_BANK_FAST]  = fast_sz;
    g_aud.banks[HG_SFX_BANK_EXTRA] = extra_dat; g_aud.bank_sz[HG_SFX_BANK_EXTRA] = extra_sz;
    if (g_aud.initialized) SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_set_sfx_volume(int vol_0_100) {
    if (vol_0_100 < 0) vol_0_100 = 0;
    if (vol_0_100 > 100) vol_0_100 = 100;
    g_aud.sfx_vol = vol_0_100;
}

void hg_audio_set_music_volume(int vol_0_100) {
    if (vol_0_100 < 0) vol_0_100 = 0;
    if (vol_0_100 > 100) vol_0_100 = 100;
    g_aud.music_vol = vol_0_100;
}

int hg_audio_get_sfx_volume(void)   { return g_aud.sfx_vol; }
int hg_audio_get_music_volume(void) { return g_aud.music_vol; }

bool hg_audio_has_sfx(int bank, int sample_1based) {
    if (bank < 0 || bank >= 3 || sample_1based < 1) return false;
    const uint8_t *b = g_aud.banks[bank];
    size_t bsz = g_aud.bank_sz[bank];
    if (!b || bsz < 16) return false;
    uint32_t tab_off = (uint32_t)(sample_1based - 1) * 4U;
    uint32_t first_off = hg_be32(b);
    if (tab_off + 4 > bsz || tab_off >= first_off) return false;
    uint32_t smp_off = hg_be32(b + tab_off);
    if (smp_off >= bsz) return false;
    HG_Sample8SVX smp;
    return hg_parse_8svx(b + smp_off, bsz - smp_off, &smp);
}

void hg_audio_play_sfx(int bank, int sample_1based, int channel, int vol_0_63, int period, int rand_jitter) {
    if (!g_aud.initialized || bank < 0 || bank >= 3 || sample_1based < 1 || vol_0_63 <= 0) return;
    const uint8_t *b = g_aud.banks[bank];
    size_t bsz = g_aud.bank_sz[bank];
    if (!b || bsz < 16) return;

    uint32_t tab_off = (uint32_t)(sample_1based - 1) * 4U;
    uint32_t first_off = hg_be32(b);
    if (tab_off + 4 > bsz || tab_off >= first_off) return;

    uint32_t smp_off = hg_be32(b + tab_off);
    if (smp_off >= bsz) return;

    HG_Sample8SVX smp;
    if (!hg_parse_8svx(b + smp_off, bsz - smp_off, &smp)) return;

    if (period < 91) period = 200;
    if (rand_jitter == 1) {
        g_aud.rng = g_aud.rng * 1664525U + 1013904223U;
        int delta = (int)((g_aud.rng >> 16) & 0x7FU) - 64;
        period += delta;
        if (period < 91) period = 91;
    } else if (rand_jitter == 2) {
        g_aud.rng = g_aud.rng * 1664525U + 1013904223U;
        int delta = (int)(((g_aud.rng >> 16) & 0xFFU) << 1) - 256;
        period += delta;
        if (period < 91) period = 91;
    }

    int ch = channel & 3;
    static const float k_sfx_l[4] = {0.82f, 0.35f, 0.35f, 0.82f};
    static const float k_sfx_r[4] = {0.35f, 0.82f, 0.82f, 0.35f};

    SDL_LockAudioDevice(g_aud.dev);
    /* Any looping sample (repeat_len > 2, e.g. door motor Chip Sample 5 or lift motor Extra Sample 9)
     * currently active on the same logical channel ch MUST be stopped/replaced when a new sound
     * (such as door-stop clunk Chip Sample 4) is triggered on that channel!
     * Also: whenever door clunk (Chip Sample 4) or door/switch click (Chip Sample 7) plays on ANY channel,
     * stop any active looping door motor (Chip Sample 5) across all channels so a door sound never gets stuck!
     * One-shot samples (repeat_len <= 2) are never interrupted and allocate an idle polyphonic voice. */
    bool stop_door_loop = (bank == HG_SFX_BANK_CHIP && (sample_1based == 4 || sample_1based == 7));
    HG_Voice *v = NULL;
    for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
        if (g_aud.sfx_voices[i].active) {
            if ((g_aud.sfx_voices[i].logical_ch == ch && g_aud.sfx_voices[i].repeat_len > 2) ||
                (stop_door_loop && g_aud.sfx_voices[i].bank == HG_SFX_BANK_CHIP && g_aud.sfx_voices[i].sample_id == 5)) {
                g_aud.sfx_voices[i].active = false;
                if (!v) v = &g_aud.sfx_voices[i];
            }
        }
    }
    if (!v) {
        for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
            if (!g_aud.sfx_voices[i].active) {
                v = &g_aud.sfx_voices[i];
                break;
            }
        }
    }
    if (!v) {
        int oldest_idx = 0;
        uint64_t oldest_seq = g_aud.sfx_voices[0].seq;
        for (int i = 1; i < HG_MAX_SFX_VOICES; i++) {
            if (g_aud.sfx_voices[i].seq < oldest_seq) {
                oldest_seq = g_aud.sfx_voices[i].seq;
                oldest_idx = i;
            }
        }
        v = &g_aud.sfx_voices[oldest_idx];
    }
    v->pcm         = smp.pcm;
    v->oneshot_len = smp.oneshot_len;
    v->repeat_len  = smp.repeat_len;
    v->pos         = 0.0;
    v->step        = (HG_PAULA_PAL_HZ / (double)period) / (double)HG_AUDIO_RATE;
    v->vol         = (vol_0_63 > 63) ? 63 : vol_0_63;
    v->pan_l       = k_sfx_l[ch];
    v->pan_r       = k_sfx_r[ch];
    v->logical_ch  = ch;
    v->bank        = bank;
    v->sample_id   = sample_1based;
    v->fire_owner  = -1;
    v->seq         = ++g_aud.next_voice_seq;
    v->active      = true;
    SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_play_player_fire_sfx(int player_idx, int bank, int sample_1based, int channel, int vol_0_63, int period) {
    if (!g_aud.initialized || player_idx < 0 || player_idx >= 4) return;
    SDL_LockAudioDevice(g_aud.dev);
    /* Stop any still-playing weapon fire voice previously triggered by this same player
     * so rapid shots or turning + firing never superimpose two weapon fire sounds from the same mercenary! */
    for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
        if (g_aud.sfx_voices[i].active && g_aud.sfx_voices[i].fire_owner == player_idx) {
            g_aud.sfx_voices[i].active = false;
            g_aud.sfx_voices[i].fire_owner = -1;
        }
    }
    SDL_UnlockAudioDevice(g_aud.dev);

    hg_audio_play_sfx(bank, sample_1based, channel, vol_0_63, period, 0);

    SDL_LockAudioDevice(g_aud.dev);
    uint64_t newest_seq = 0;
    int newest_idx = -1;
    for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
        if (g_aud.sfx_voices[i].active && g_aud.sfx_voices[i].bank == bank &&
            g_aud.sfx_voices[i].sample_id == sample_1based && g_aud.sfx_voices[i].seq >= newest_seq) {
            newest_seq = g_aud.sfx_voices[i].seq;
            newest_idx = i;
        }
    }
    if (newest_idx >= 0) {
        g_aud.sfx_voices[newest_idx].fire_owner = player_idx;
    }
    SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_stop_sfx_channel(int channel) {
    if (!g_aud.initialized) return;
    int ch = channel & 3;
    SDL_LockAudioDevice(g_aud.dev);
    /* Only stop looping voices or lift motor (ExtraSfx sample 9) on this logical channel so one-shot SFX aren't cut off */
    for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
        HG_Voice *v = &g_aud.sfx_voices[i];
        if (v->active && v->logical_ch == ch && (v->repeat_len > 2 || (v->bank == HG_SFX_BANK_EXTRA && v->sample_id == 9))) {
            v->active = false;
        }
    }
    SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_stop_door_sfx(void) {
    if (!g_aud.initialized) return;
    SDL_LockAudioDevice(g_aud.dev);
    for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
        HG_Voice *v = &g_aud.sfx_voices[i];
        if (v->active && v->bank == HG_SFX_BANK_CHIP && v->sample_id == 5) {
            v->active = false;
        }
    }
    SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_stop_all_sfx(void) {
    if (!g_aud.initialized) return;
    SDL_LockAudioDevice(g_aud.dev);
    for (int i = 0; i < HG_MAX_SFX_VOICES; i++) {
        g_aud.sfx_voices[i].active = false;
    }
    SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_set_ambient(const uint8_t *iff_8svx, size_t sz, int vol_0_63, int period) {
    if (!g_aud.initialized || !iff_8svx || sz < 48) return;
    if (period < 91) period = 360;

    SDL_LockAudioDevice(g_aud.dev);
    if (g_aud.amb_src_ptr == iff_8svx && g_aud.amb_voice.active) {
        g_aud.amb_voice.vol  = (vol_0_63 > 63) ? 63 : vol_0_63;
        g_aud.amb_voice.step = (HG_PAULA_PAL_HZ / (double)period) / (double)HG_AUDIO_RATE;
        SDL_UnlockAudioDevice(g_aud.dev);
        return;
    }

    HG_Sample8SVX smp;
    if (hg_parse_8svx(iff_8svx, sz, &smp)) {
        g_aud.amb_src_ptr           = iff_8svx;
        g_aud.amb_voice.pcm         = smp.pcm;
        g_aud.amb_voice.oneshot_len = smp.oneshot_len;
        /* Ambient files loop seamlessly even if repeat_len == 0 in VHDR */
        if (smp.repeat_len <= 2) {
            g_aud.amb_voice.oneshot_len = 0;
            g_aud.amb_voice.repeat_len  = smp.oneshot_len;
        } else {
            g_aud.amb_voice.repeat_len  = smp.repeat_len;
        }
        g_aud.amb_voice.pos         = 0.0;
        g_aud.amb_voice.step        = (HG_PAULA_PAL_HZ / (double)period) / (double)HG_AUDIO_RATE;
        g_aud.amb_voice.vol         = (vol_0_63 > 63) ? 63 : vol_0_63;
        g_aud.amb_voice.active      = true;
    }
    SDL_UnlockAudioDevice(g_aud.dev);
}

void hg_audio_stop_ambient(void) {
    if (!g_aud.initialized) return;
    SDL_LockAudioDevice(g_aud.dev);
    g_aud.amb_voice.active = false;
    g_aud.amb_src_ptr      = NULL;
    SDL_UnlockAudioDevice(g_aud.dev);
}

bool hg_audio_play_music_mmd0(const uint8_t *mmd0_data, size_t mmd0_sz) {
    if (!mmd0_data || mmd0_sz < 64 || memcmp(mmd0_data, "MMD0", 4) != 0) return false;

    uint32_t song_off     = hg_be32(mmd0_data + 8);
    uint32_t blockarr_off = hg_be32(mmd0_data + 16);
    uint32_t smplarr_off  = hg_be32(mmd0_data + 24);
    if (song_off + 788 > mmd0_sz || blockarr_off >= mmd0_sz || smplarr_off >= mmd0_sz) return false;

    if (g_aud.initialized) SDL_LockAudioDevice(g_aud.dev);
    if (g_aud.med.playing && g_aud.med.data == mmd0_data) {
        if (g_aud.initialized) SDL_UnlockAudioDevice(g_aud.dev);
        return true;
    }

    memset(&g_aud.med, 0, sizeof(g_aud.med));
    g_aud.med.data         = mmd0_data;
    g_aud.med.size         = mmd0_sz;
    g_aud.med.song_off     = song_off;
    g_aud.med.blockarr_off = blockarr_off;
    g_aud.med.smplarr_off  = smplarr_off;

    const uint8_t *song    = mmd0_data + song_off;
    g_aud.med.num_blocks   = hg_be16(song + 504);
    g_aud.med.song_len     = hg_be16(song + 506);
    if (g_aud.med.song_len > 256) g_aud.med.song_len = 256;
    g_aud.med.tempo        = hg_be16(song + 764);
    if (g_aud.med.tempo < 1) g_aud.med.tempo = 33;
    g_aud.med.play_transp  = (int8_t)song[766];
    g_aud.med.flags        = song[767];
    g_aud.med.tempo2       = song[769];
    if (g_aud.med.tempo2 < 1) g_aud.med.tempo2 = 6;
    for (int i = 0; i < 16; i++) {
        uint8_t tv = song[770 + i];
        g_aud.med.trk_vol[i] = (tv > 0 && tv <= 64) ? tv : 64;
    }
    int mv = (int)(uint8_t)song[786];
    g_aud.med.master_vol   = (mv > 0 && mv <= 64) ? mv : 64;
    g_aud.med.num_samples  = song[787];
    if (g_aud.med.num_samples > 63) g_aud.med.num_samples = 63;

    med_update_tick_samples(&g_aud.med);
    g_aud.med.tick_accum = 0.0;
    g_aud.med.playing    = true;
    if (g_aud.initialized) SDL_UnlockAudioDevice(g_aud.dev);
    return true;
}

void hg_audio_stop_music(void) {
    if (g_aud.initialized) SDL_LockAudioDevice(g_aud.dev);
    g_aud.med.playing = false;
    g_aud.med.data    = NULL;
    g_aud.med.size    = 0;
    for (int i = 0; i < 4; i++) {
        g_aud.med.trk[i].active = false;
        g_aud.med.trk[i].pcm    = NULL;
    }
    if (g_aud.initialized) SDL_UnlockAudioDevice(g_aud.dev);
}

int hg_audio_calc_3d_vol(int dx, int dy, int dz) {
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (dz < 0) dz = -dz;
    if (dx > 11 || dy > 11 || dz > 11) return 0;
    hg_tables_init();
    return (int)g_audio_dist[dz * 144 + dy * 12 + dx];
}
