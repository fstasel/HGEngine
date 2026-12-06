#include "hg_frontend.h"
#include "hg_assets.h"
#include "hg_audio.h"
#include "hg_decompress.h"
#include "hg_endian.h"
#include "hg_scrolly_tr.h"
#include "hg_turkish_pack.h"
#include "hg_tables.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void stamp_worldmap_locations_cd32(uint8_t *map_pic, size_t map_pic_sz,
                                          const uint8_t *locations_dat, size_t locations_sz,
                                          const uint8_t completed_locns[32]) {
    const uint32_t plane_sz = 120 * 384;
    if (map_pic_sz < plane_sz * 8 || !locations_dat) return;

    for (int i = 0; i < 21; i++) {
        if ((size_t)(i + 1) * 542 > locations_sz) break;
        const uint8_t *locn = locations_dat + i * 542;
        uint8_t type_flag = locn[9];
        if (type_flag == 1 || type_flag == 2) continue;

        int16_t d1 = (int16_t)hg_be16(locn + 0) - 2;
        int16_t d2 = (int16_t)hg_be16(locn + 2) - 2;

        if (d1 == 198) d1 += 1;
        if (d1 == 189) d2 -= 1;
        if (d1 == 418) d1 += 2;
        d1 <<= 1;

        bool completed = (completed_locns && completed_locns[i] != 0);
        uint8_t ham_code = completed ? 0xFF : 0xBF;

        for (int dx = 0; dx < 10; dx++) {
            int px = d1 + dx;
            if (px < 0 || px >= 960) continue;
            uint32_t byte_x = (uint32_t)(px >> 3);
            uint8_t  bit_mask = (uint8_t)(0x80U >> (px & 7));

            for (int dy = 0; dy < 5; dy++) {
                int py = d2 + dy;
                if (py < 0 || py >= 384) continue;
                uint32_t row_off = (uint32_t)py * 120 + byte_x;
                for (int p = 0; p < 8; p++) {
                    uint8_t *dst = map_pic + (uint32_t)p * plane_sz + row_off;
                    if ((ham_code >> p) & 1U) *dst |= bit_mask;
                    else                      *dst &= (uint8_t)~bit_mask;
                }
            }
        }
    }
}

static void stamp_worldmap_locations_ocs(uint8_t *map_buf, size_t map_sz,
                                         const uint8_t *locations_dat, size_t locations_sz,
                                         const uint8_t completed_locns[32]) {
    const uint32_t plane_sz = 60 * 384;
    if (map_sz < plane_sz * 6 || !locations_dat) return;

    for (int i = 0; i < 21; i++) {
        if ((size_t)(i + 1) * 542 > locations_sz) break;
        const uint8_t *locn = locations_dat + i * 542;
        uint8_t type_flag = locn[9];
        if (type_flag == 1 || type_flag == 2) continue;

        int16_t d1 = (int16_t)hg_be16(locn + 0) - 2;
        int16_t d2 = (int16_t)hg_be16(locn + 2) - 2;
        bool completed = (completed_locns && completed_locns[i] != 0);
        uint8_t ham_code = completed ? 0x3F : 0x2F;

        for (int dx = 0; dx < 5; dx++) {
            int px = d1 + dx;
            if (px < 0 || px >= 480) continue;
            uint32_t byte_x = (uint32_t)(px >> 3);
            uint8_t  bit_mask = (uint8_t)(0x80U >> (px & 7));

            for (int dy = 0; dy < 5; dy++) {
                int py = d2 + dy;
                if (py < 0 || py >= 384) continue;
                uint32_t row_off = (uint32_t)py * 60U + byte_x;
                for (int p = 0; p < 6; p++) {
                    uint8_t *dst = map_buf + (uint32_t)p * plane_sz + row_off;
                    if ((ham_code >> p) & 1U) *dst |= bit_mask;
                    else                      *dst &= (uint8_t)~bit_mask;
                }
            }
        }
    }
}

void refresh_worldmap_markers(HG_DemoAssets *a, const uint8_t completed_locns[32]) {
    if (!a || !a->world_map_argb) return;
    if (!a->world_map_pic && a->world_dat && a->world_dat_sz >= 146920U + 138240U + 32U) {
        uint8_t *ocs_map = (uint8_t *)malloc(138240U);
        if (!ocs_map) return;
        memcpy(ocs_map, a->world_dat + 146920U, 138240U);
        stamp_worldmap_locations_ocs(ocs_map, 138240U, a->locations_dat, a->locations_sz, completed_locns);

        uint16_t pal16[16];
        for (int i = 0; i < 16; i++) pal16[i] = hg_be16(a->world_dat + 285160U + (size_t)i * 2U);
        const uint32_t plane_sz = 60U * 384U;
        for (int y = 0; y < 384; y++) {
            uint8_t r4 = (uint8_t)((pal16[0] >> 8) & 0xF);
            uint8_t g4 = (uint8_t)((pal16[0] >> 4) & 0xF);
            uint8_t b4 = (uint8_t)( pal16[0]       & 0xF);
            uint32_t *drow = a->world_map_argb + y * 960;
            for (int x = 0; x < 480; x++) {
                uint32_t boff = (uint32_t)y * 60U + (uint32_t)(x >> 3);
                int bit = 7 - (x & 7);
                uint8_t code = 0;
                for (int p = 0; p < 6; p++) {
                    code |= (uint8_t)(((ocs_map[(uint32_t)p * plane_sz + boff] >> bit) & 1U) << p);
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
                uint32_t c = hg_amiga12_to_argb((uint16_t)((r4 << 8) | (g4 << 4) | b4));
                drow[x * 2 + 0] = c;
                drow[x * 2 + 1] = c;
            }
        }
        free(ocs_map);
        return;
    }
    if (!a->world_map_pic) return;
    stamp_worldmap_locations_cd32(a->world_map_pic, a->world_map_sz, a->locations_dat, a->locations_sz, completed_locns);
    static const uint16_t wm_b0_hi[32] = {
        0x000,0xDEE,0x212,0x312,0x323,0x343,0x334,0x443,0x535,0x453,0x246,0x643,0x564,0x573,0x663,0x645,
        0x547,0x574,0x267,0x765,0x684,0x558,0x657,0x675,0x873,0x694,0x777,0x885,0x668,0x867,0x795,0x9A3
    };
    static const uint16_t wm_b0_lo[32] = {
        0x000,0xFB3,0x8CC,0x8CC,0xC0C,0x410,0xC0D,0x518,0x181,0x9D4,0x8D5,0x51C,0x11D,0x154,0xD10,0xD9D,
        0x195,0x995,0xCD9,0x11D,0x521,0x9D2,0xD95,0xDD9,0xE90,0xDA5,0x191,0x629,0xD9E,0xAD1,0xDED,0x660
    };
    static const uint16_t wm_b32_hi[32] = {
        0x797,0x779,0x996,0x879,0xB94,0x979,0x998,0x8A8,0xBA6,0xB78,0xA98,0x89B,0xBB4,0x9B8,0x99B,0xB99,
        0xA9A,0xCB6,0xABA,0xA9B,0xBC8,0xBBA,0xCAA,0xABC,0xDC7,0xCBB,0xBCC,0xCBC,0xCDC,0xDCD,0xDDB,0xCED
    };
    static const uint16_t wm_b32_lo[32] = {
        0xD6D,0x9DA,0x2E1,0xA9A,0x2A9,0xED2,0x26A,0xEA2,0x221,0x6D6,0xAEA,0x666,0x2AD,0x2E6,0x2A6,0xA62,
        0xA66,0x7A9,0x266,0xAEA,0x6B2,0x22E,0x7AE,0xE27,0xBBD,0xFA6,0x2B3,0x3AF,0x7B3,0x737,0xF7A,0xB37
    };
    uint32_t wm_pal64[64];
    for (int i = 0; i < 32; i++) {
        wm_pal64[i]      = hg_aga24_to_argb(wm_b0_hi[i],  wm_b0_lo[i]);
        wm_pal64[32 + i] = hg_aga24_to_argb(wm_b32_hi[i], wm_b32_lo[i]);
    }
    hg_ham8_to_argb(a->world_map_pic, 0, 960, 384, 120, wm_pal64, a->world_map_argb, 960);
}

void apply_language_assets(const HG_Config *cfg, HG_DemoAssets *a, HG_MapWorld *w) {
    if (!cfg || !a) return;
    static const char * const k_lang_ext[HG_LANG_COUNT] = { "eng", "fre", "ger", "ita", "spa", "tur" };
    int lang = (cfg->language >= 0 && cfg->language < HG_LANG_COUNT) ? (int)cfg->language : 0;
    const char *ext = k_lang_ext[lang];

    /* 1. Phrasebook.<ext> */
    char path[64];
    snprintf(path, sizeof(path), "Languages/Phrasebook.%s", ext);
    uint8_t *new_pb = NULL; size_t new_pb_sz = 0;
    if (hg_asset_load(cfg, path, true, &new_pb, &new_pb_sz) && new_pb) {
        free(a->phrasebook);
        a->phrasebook    = new_pb;
        a->phrasebook_sz = new_pb_sz;
    }

    /* 2. Game/Items.<ext> (+103308, 32604 B) and Game/Messages.<ext> (+135912, up to 6048 B) */
    if (a->game_fast && a->game_fast_sz >= 141960) {
        if (lang == 0) {
            uint8_t *gf_eng = NULL; size_t gf_eng_sz = 0;
            if (hg_asset_load(cfg, "Game/GameFast.dat", true, &gf_eng, &gf_eng_sz) && gf_eng && gf_eng_sz >= 141960) {
                memcpy(a->game_fast + 103308, gf_eng + 103308, 32604 + 6048);
            }
            free(gf_eng);
        } else {
            snprintf(path, sizeof(path), "Game/Items.%s", ext);
            uint8_t *it_buf = NULL; size_t it_sz = 0;
            if (hg_asset_load(cfg, path, true, &it_buf, &it_sz) && it_buf) {
                size_t cp = (it_sz < 32604) ? it_sz : 32604;
                memcpy(a->game_fast + 103308, it_buf, cp);
            } else if (lang == 5) {
                uint8_t *gf_eng = NULL; size_t gf_eng_sz = 0;
                uint8_t *tur_it = (uint8_t *)malloc(32604);
                if (tur_it && hg_asset_load(cfg, "Game/GameFast.dat", true, &gf_eng, &gf_eng_sz) && gf_eng && gf_eng_sz >= 141960) {
                    if (hg_turkish_build_items(gf_eng + 103308, tur_it)) {
                        memcpy(a->game_fast + 103308, tur_it, 32604);
                    }
                }
                free(tur_it);
                free(gf_eng);
            }
            free(it_buf);

            snprintf(path, sizeof(path), "Game/Messages.%s", ext);
            uint8_t *ms_buf = NULL; size_t ms_sz = 0;
            if (hg_asset_load(cfg, path, true, &ms_buf, &ms_sz) && ms_buf) {
                memset(a->game_fast + 135912, 0, 6048);
                size_t cp = (ms_sz < 6048) ? ms_sz : 6048;
                memcpy(a->game_fast + 135912, ms_buf, cp);
            }
            free(ms_buf);
        }
    }

    /* 3. Front/Outro.<ext> (+197682) & outro_font vs outro_foreignfont */
    if (a->outro_dat && a->outro_dat_sz >= 197682 + 4428) {
        if (lang == 0) {
            uint8_t *od_eng = NULL; size_t od_eng_sz = 0;
            if (hg_asset_load(cfg, "Front/Outro.dat", true, &od_eng, &od_eng_sz) && od_eng && od_eng_sz >= 197682 + 4428) {
                memcpy(a->outro_dat + 197682, od_eng + 197682, od_eng_sz - 197682);
            }
            free(od_eng);
        } else {
            snprintf(path, sizeof(path), "Front/Outro.%s", ext);
            uint8_t *ot_buf = NULL; size_t ot_sz = 0;
            if (hg_asset_load(cfg, path, true, &ot_buf, &ot_sz) && ot_buf) {
                size_t max_ot = a->outro_dat_sz - 197682;
                size_t cp = (ot_sz < max_ot) ? ot_sz : max_ot;
                memcpy(a->outro_dat + 197682, ot_buf, cp);
            }
            free(ot_buf);
        }
        /* Languages 1..4 (FRE/GER/ITA/SPA) use custom accent codes 123..140 in outro_foreignfont (+195574);
         * English (0) and Turkish (5, ASCII-transliterated) use standard ASCII outro_font (+193898)! */
        uint32_t of_off = (lang >= 1 && lang <= 4) ? 195574U : 193898U;
        if (a->outro_dat_sz >= of_off + 1676U) {
            hg_font_from_amiga(&a->outro_font, a->outro_dat + of_off);
        }
    }

    /* 4. Game font (Foreign.font for lang 1..4, Misc.gfx[34] for lang 0, 5) & Front small font (SmallMesg.dat vs Mesg.dat) */
    if (lang >= 1 && lang <= 4) {
        if (!a->game_foreign_font_dat) {
            hg_asset_load(cfg, "Game/Foreign.font", true, &a->game_foreign_font_dat, &a->game_foreign_font_sz);
        }
        if (a->game_foreign_font_dat && a->game_foreign_font_sz >= 300) {
            hg_font_from_amiga(&a->game_font, a->game_foreign_font_dat);
        }
        if (!a->front_small_mesg_dat) {
            hg_asset_load(cfg, "Front/SmallMesg.dat", true, &a->front_small_mesg_dat, &a->front_small_mesg_sz);
        }
        if (a->front_small_mesg_dat && a->front_small_mesg_sz >= 50000) {
            hg_font_from_amiga(&a->front_font_s, a->front_small_mesg_dat);
            a->front_font_s.plane_op[4] = HG_BOB_CLEAR;
        }
    } else {
        uint32_t game_font_off = hg_be32(a->misc_gfx + (a->is_ocs ? 31U : 34U) * 4U);
        if (game_font_off + 300 <= a->misc_gfx_sz) {
            hg_font_from_amiga(&a->game_font, a->misc_gfx + game_font_off);
        }
        if (a->front_mesg_dat && a->front_mesg_sz >= 98368) {
            hg_font_from_amiga(&a->front_font_s, a->front_mesg_dat);
            a->front_font_s.plane_op[4] = HG_BOB_CLEAR;
        }
    }

    /* 5. World/Locations.dat / WorldForeign.dat / Locations.tur */
    if (a->locations_dat && a->locations_sz >= 47 * 542) {
        if (lang == 0) {
            uint8_t *loc_eng = NULL; size_t loc_eng_sz = 0;
            if (hg_asset_load(cfg, "World/Locations.dat", true, &loc_eng, &loc_eng_sz) && loc_eng && loc_eng_sz >= 47 * 542) {
                for (int i = 0; i < 47; i++) {
                    memcpy(a->locations_dat + i * 542 + 61,  loc_eng + i * 542 + 61,  132);
                    memcpy(a->locations_dat + i * 542 + 260, loc_eng + i * 542 + 260, 265);
                }
            }
            free(loc_eng);
        } else if (lang >= 1 && lang <= 4) {
            uint8_t *wf = NULL; size_t wf_sz = 0;
            if (hg_asset_load(cfg, "World/WorldForeign.dat", true, &wf, &wf_sz) && wf) {
                size_t bank_off = (size_t)(lang - 1) * (47U * 397U);
                if (bank_off + 47U * 397U <= wf_sz) {
                    const uint8_t *src = wf + bank_off;
                    for (int i = 0; i < 47; i++) {
                        memcpy(a->locations_dat + i * 542 + 61,  src + 0,   132);
                        memcpy(a->locations_dat + i * 542 + 260, src + 132, 265);
                        src += 397;
                    }
                }
            }
            free(wf);
        } else if (lang == 5) {
            static const int k_loc_threats[21] = {
                1, 2, 4, 6, 8, 6, 1, 8, 8, 6, 9, 7, 0, 9, 10, -1, 9, 3, 3, 9, 15
            };
            uint8_t *lt = NULL; size_t lt_sz = 0;
            if (hg_asset_load(cfg, "World/Locations.tur", true, &lt, &lt_sz) && lt && lt_sz >= 47U * 397U) {
                const uint8_t *src = lt;
                for (int i = 0; i < 47; i++) {
                    memcpy(a->locations_dat + i * 542 + 61,  src + 0,   132);
                    memcpy(a->locations_dat + i * 542 + 260, src + 132, 265);
                    if (i < 21) {
                        uint8_t *row2 = a->locations_dat + i * 542 + 61 + 66;
                        if (row2[6] == '~' || row2[6] == 0) {
                            row2[0] = HG_TEXT_ABSPOS;
                            row2[1] = 0; row2[2] = 60;
                            row2[3] = 0; row2[4] = 25;
                            row2[5] = HG_TEXT_CENTRE;
                            char txt[64] = "";
                            if (k_loc_threats[i] > 0) snprintf(txt, sizeof(txt), "TAHMINI TEHLIKE : %d", k_loc_threats[i]);
                            else if (k_loc_threats[i] == 0) snprintf(txt, sizeof(txt), "TEHLIKE YOK");
                            memset(row2 + 6, '~', 59);
                            size_t tlen = strlen(txt);
                            if (tlen > 0 && tlen <= 59) memcpy(row2 + 6, txt, tlen);
                            row2[65] = HG_TEXT_ENDTEXT;
                        }
                    }
                    src += 397;
                }
            }
            free(lt);
        }
    }

    /* 6. ChSelect/Characters.dat (5 banks of 12*272 = 3264 B for lang 0..4) or ChSelect/Characters.tur (lang 5) */
    a->active_lang = lang;
    a->active_characters_dat = a->characters_dat;
    if (lang >= 1 && lang <= 4 && a->characters_dat && a->characters_sz >= (size_t)(lang + 1) * 3264U) {
        a->active_characters_dat = a->characters_dat + (size_t)lang * 3264U;
    } else if (lang == 5) {
        if (!a->characters_tur_dat) {
            hg_asset_load(cfg, "ChSelect/Characters.tur", true, &a->characters_tur_dat, &a->characters_tur_sz);
        }
        if ((!a->characters_tur_dat || a->characters_tur_sz < 3264U) && a->characters_dat && a->characters_sz >= 3264U) {
            free(a->characters_tur_dat);
            a->characters_tur_dat = (uint8_t *)malloc(3264U);
            if (a->characters_tur_dat && hg_turkish_build_characters(a->characters_dat, a->characters_sz, a->characters_tur_dat)) {
                a->characters_tur_sz = 3264U;
            }
        }
        if (a->characters_tur_dat && a->characters_tur_sz >= 3264U) {
            a->active_characters_dat = a->characters_tur_dat;
        }
    }

    if (w && a->game_fast) {
        hg_map_bind_game_fast(w, a->game_fast, a->game_fast_sz);
    }
}

bool load_demo_assets(const HG_Config *cfg, HG_DemoAssets *a) {
    memset(a, 0, sizeof(*a));
    /* Load occlusion & sky tables from cached hg_tables.bin or user's Amiga executable */
    {
        char tpath[768];
        const char *aroot = (cfg->profile == HG_PROFILE_OCS_ECS && cfg->whdload_root[0]) ? cfg->whdload_root : cfg->assets_root;
        snprintf(tpath, sizeof(tpath), "%s/hg_tables.bin", aroot);
        if (!hg_tables_load_file(tpath)) {
            uint8_t *exe_buf = NULL;
            size_t exe_sz = 0;
            if (hg_asset_load(cfg, "Hired Guns", false, &exe_buf, &exe_sz) ||
                hg_asset_load(cfg, "HiredGuns", false, &exe_buf, &exe_sz)) {
                hg_tables_extract_from_exe(exe_buf, exe_sz, NULL, NULL);
                free(exe_buf);
            }
        }
    }

    if (!hg_asset_load(cfg, "Languages/Phrasebook.eng", true, &a->phrasebook,    &a->phrasebook_sz))  goto fail;
    if (!hg_asset_load(cfg, "Game/GameFast.dat",        true, &a->game_fast,     &a->game_fast_sz))   goto fail;
    if (!hg_asset_load(cfg, "Game/GameChip.dat",        true, &a->game_chip,     &a->game_chip_sz))   goto fail;
    hg_asset_load(cfg, "Game/ExtraSfx.dat",             true, &a->extra_sfx,     &a->extra_sfx_sz);
    if (!hg_asset_load(cfg, "Game/Misc.gfx",            true, &a->misc_gfx,      &a->misc_gfx_sz))    goto fail;
    if (!hg_asset_load(cfg, "Game/Items.gfx",           true, &a->items_gfx,     &a->items_gfx_sz))   goto fail;

    const char *all_mercs[12] = {
        "CharactersGfx/Clavius.gfx",
        "CharactersGfx/Cheule.gfx",
        "CharactersGfx/CIM.gfx",
        "CharactersGfx/Desverger.gfx",
        "CharactersGfx/Adele.gfx",
        "CharactersGfx/Miyriel.gfx",
        "CharactersGfx/Rorian.gfx",
        "CharactersGfx/Jenillee.gfx",
        "CharactersGfx/Kiurcher.gfx",
        "CharactersGfx/Bonden.gfx",
        "CharactersGfx/Katrina.gfx",
        "CharactersGfx/CIM-Lite.gfx"
    };
    for (int i = 0; i < 12; i++) {
        if (!hg_asset_load_cr(cfg, all_mercs[i], &a->all_char_fig[i], &a->all_char_fig_sz[i])) goto fail;
    }
    if (!hg_asset_load(cfg, "Static/Static.dat",     true, &a->static_dat,     &a->static_dat_sz))   goto fail;
    hg_asset_load(cfg, "Static/World.pic",           true, &a->static_pic,     &a->static_pic_sz);
    for (int p = 1; p <= 14; p++) {
        char ppath[32];
        snprintf(ppath, sizeof(ppath), "Static/Static%02d.pic", p);
        hg_asset_load(cfg, ppath, true, &a->brief_pic[p], &a->brief_pic_sz[p]);
    }
    for (int m = 0; m < 5; m++) {
        char mpath[32];
        snprintf(mpath, sizeof(mpath), "Static/Static%02d.mod", m + 1);
        hg_asset_load(cfg, mpath, true, &a->static_mod[m], &a->static_mod_sz[m]);
    }
    if (!hg_asset_load(cfg, "World/World.dat",       true, &a->world_dat,      &a->world_dat_sz))    goto fail;
    hg_asset_load(cfg, "World/Map.pic",              true, &a->world_map_pic,  &a->world_map_sz);
    if (!hg_asset_load(cfg, "World/Locations.dat",   true, &a->locations_dat,  &a->locations_sz))    goto fail;
    /* Fix CD32 Locations.dat coordinate swap bug between Loc 8 (Entry Zone 9) and Loc 18 (Entry Zone 19) */
    if (a->locations_dat && a->locations_sz >= 19 * 542) {
        hg_wbe16(a->locations_dat +  8 * 542 + 0, 191);
        hg_wbe16(a->locations_dat +  8 * 542 + 2, 221);
        hg_wbe16(a->locations_dat + 18 * 542 + 0, 440);
        hg_wbe16(a->locations_dat + 18 * 542 + 2, 115);
    }
    if (!hg_asset_load(cfg, "ChSelect/ChSelect.dat", true, &a->chselect_dat,   &a->chselect_sz))     goto fail;
    if (!hg_asset_load(cfg, "ChSelect/Characters.dat",true,&a->characters_dat, &a->characters_sz))   goto fail;
    if (!hg_asset_load(cfg, "Front/Front.dat",       true, &a->front_dat,      &a->front_dat_sz))    goto fail;
    hg_asset_load(cfg, "Front/Fill.dat",             true, &a->front_fill_dat, &a->front_fill_sz);
    if (!hg_asset_load(cfg, "Front/Mesg.dat",        true, &a->front_mesg_dat, &a->front_mesg_sz))   goto fail;
    hg_asset_load(cfg, "Front/Death.dat",            true, &a->death_dat,      &a->death_dat_sz);
    hg_asset_load(cfg, "Front/Outro.dat",            true, &a->outro_dat,      &a->outro_dat_sz);
    hg_intro_init(&a->intro, cfg);

    if (a->misc_gfx_sz > 0) {
        a->is_ocs = (a->misc_gfx_sz < 150000U);
    } else {
        a->is_ocs = (cfg->profile == HG_PROFILE_OCS_ECS) ||
                    (!a->front_fill_dat && a->front_dat_sz >= 210000U);
    }
    if (!a->is_ocs && (!a->world_map_pic || !a->front_fill_dat)) {
        goto fail;
    }

    /* Parse all proportional fonts */
    if (a->outro_dat && a->outro_dat_sz >= 195574 + 1676) {
        hg_font_from_amiga(&a->outro_font, a->outro_dat + 195574);
    }
    uint32_t game_font_off = hg_be32(a->misc_gfx + (a->is_ocs ? 31U : 34U) * 4U);
    if (game_font_off + 300 <= a->misc_gfx_sz) {
        hg_font_from_amiga(&a->game_font, a->misc_gfx + game_font_off);
    }
    if (a->is_ocs && a->static_dat_sz >= 840U + 6248U) {
        hg_font_from_amiga(&a->static_font, a->static_dat + 840U);
    } else if (!a->is_ocs && a->static_dat_sz >= 3608U + 16408U) {
        hg_font_from_amiga(&a->static_font, a->static_dat + 3608U);
    }
    if (a->is_ocs && a->world_dat_sz >= 137244U + 6248U) {
        hg_font_from_amiga(&a->worldmap_font, a->world_dat + 137244U);
    } else if (!a->is_ocs && a->world_dat_sz >= 137776U + 6248U) {
        hg_font_from_amiga(&a->worldmap_font, a->world_dat + 137776U);
    }
    if (a->front_mesg_sz >= 98368) {
        hg_font_from_amiga(&a->front_font_s, a->front_mesg_dat);
        a->front_font_s.plane_op[4] = HG_BOB_CLEAR;
    }
    uint32_t lace_off = a->is_ocs ? 2240U : 3440U;
    if (a->front_dat_sz >= lace_off + 67884U) {
        hg_font_from_amiga(&a->lace_fontb, a->front_dat + lace_off);
        a->lace_fontb.plane_op[4] = HG_BOB_CLEAR;
    }

    uint8_t init_comp[32];
    memset(init_comp, 0, sizeof(init_comp));
    init_comp[12] = 0xFFU; /* Drop Zone (locn 12) starts completed */
    a->world_map_argb = (uint32_t *)malloc(960 * 384 * sizeof(uint32_t));
    refresh_worldmap_markers(a, init_comp);
    apply_language_assets(cfg, a, NULL);
    return true;

fail:
    free_demo_assets(a);
    memset(a, 0, sizeof(*a));
    return false;
}

void free_demo_assets(HG_DemoAssets *a) {
    free(a->game_foreign_font_dat);
    free(a->front_small_mesg_dat);
    free(a->characters_tur_dat);
    free(a->phrasebook);
    free(a->game_fast);
    free(a->game_chip);
    free(a->extra_sfx);
    free(a->misc_gfx);
    free(a->items_gfx);
    for (int i = 0; i < 12; i++) free(a->all_char_fig[i]);
    free(a->static_dat);
    free(a->static_pic);
    for (int p = 1; p <= 14; p++) free(a->brief_pic[p]);
    for (int m = 0; m < 5; m++) free(a->static_mod[m]);
    free(a->world_dat);
    free(a->world_map_pic);
    free(a->world_map_argb);
    free(a->locations_dat);
    free(a->chselect_dat);
    free(a->characters_dat);
    free(a->front_dat);
    free(a->front_fill_dat);
    free(a->front_mesg_dat);
    free(a->death_dat);
    free(a->outro_dat);
    hg_intro_free(&a->intro);
}

/* Render Scene 1: Static Mission Briefing Screen (640x442)
 * Uses per-mission Static/StaticXX.pic from locn_picture_num (locations_dat[locn_idx * 542 + 527]):
 *   - 217,856-byte files (Static09, Static14): 640x340x8 HAM8 + 64x32-bit palette at +217600
 *   - 48,032-byte files (Static01..08, 10..13): 320x200x6 HAM6 + 16x16-bit palette at +48000 (scaled 2x)
 */
void render_scene_static_briefing(HG_DemoAssets *a, int locn_idx, uint32_t *out_argb_640x442) {
    memset(out_argb_640x442, 0, 640 * 442 * sizeof(uint32_t));

    uint8_t pic_id = 0;
    if (a->locations_dat && locn_idx >= 0 && (size_t)(locn_idx + 1) * 542 <= a->locations_sz) {
        pic_id = a->locations_dat[locn_idx * 542 + 527];
    }
    const uint8_t *pic_buf = NULL;
    size_t pic_sz = 0;
    if (pic_id >= 1 && pic_id <= 14 && a->brief_pic[pic_id]) {
        pic_buf = a->brief_pic[pic_id];
        pic_sz  = a->brief_pic_sz[pic_id];
    }

    bool has_pic = (pic_buf != NULL && (pic_sz >= 217856 || pic_sz >= 48032));
    if (pic_buf && pic_sz >= 217856) {
        uint32_t pal64[64];
        const uint8_t *pal_raw = pic_buf + 217600;
        for (int i = 0; i < 64; i++) {
            uint32_t rgb = hg_be32(pal_raw + i * 4);
            pal64[i] = 0xFF000000U | (rgb & 0xFFFFFFU);
        }
        hg_ham8_to_argb(pic_buf, 0, 640, 340, 80, pal64, out_argb_640x442, 640);
    } else if (pic_buf && pic_sz >= 48032) {
        uint16_t pal16[16];
        for (int i = 0; i < 16; i++) pal16[i] = hg_be16(pic_buf + 48000 + i * 2);
        const uint32_t p_sz = 40 * 200;
        for (int y = 0; y < 170; y++) {
            uint8_t r4 = (uint8_t)((pal16[0] >> 8) & 0xF);
            uint8_t g4 = (uint8_t)((pal16[0] >> 4) & 0xF);
            uint8_t b4 = (uint8_t)( pal16[0]       & 0xF);
            uint32_t *drow0 = out_argb_640x442 + (y * 2 + 0) * 640;
            uint32_t *drow1 = out_argb_640x442 + (y * 2 + 1) * 640;
            for (int x = 0; x < 320; x++) {
                uint32_t boff = (uint32_t)y * 40U + (uint32_t)(x >> 3);
                int bit = 7 - (x & 7);
                uint8_t code = 0;
                for (int p = 0; p < 6; p++) {
                    code |= (uint8_t)(((pic_buf[p * p_sz + boff] >> bit) & 1U) << p);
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
                uint32_t c = hg_amiga12_to_argb((uint16_t)((r4 << 8) | (g4 << 4) | b4));
                drow0[x * 2 + 0] = c; drow0[x * 2 + 1] = c;
                drow1[x * 2 + 0] = c; drow1[x * 2 + 1] = c;
            }
        }
    }

    /* If no picture is available for this map, center the 102-line briefing panel in the Y-axis (y=170..271)! */
    int panel_y = has_pic ? 340 : 170;
    uint32_t sep_col = hg_amiga12_to_argb(0xDFE);
    for (int x = 0; x < 640; x++) {
        out_argb_640x442[(panel_y - 2) * 640 + x] = sep_col;
        out_argb_640x442[(panel_y - 1) * 640 + x] = sep_col;
        if (!has_pic) {
            out_argb_640x442[(panel_y + 102) * 640 + x] = sep_col;
            out_argb_640x442[(panel_y + 103) * 640 + x] = sep_col;
        }
    }

    if (!a->is_ocs && a->static_dat_sz >= 20016 + 40800) {
        uint8_t *panel_planes = (uint8_t *)malloc(40800);
        memcpy(panel_planes, a->static_dat + 20016, 40800);

        if (a->locations_dat && (size_t)(locn_idx + 1) * 542 <= a->locations_sz) {
            const uint8_t *locn_info = a->locations_dat + locn_idx * 542 + 260;
            HG_BobCanvas canvas;
            hg_bob_set_canvas(&canvas, panel_planes, 80, 102, 5, 0, 0, 640, 102);
            HG_Font sf = a->static_font;
            hg_blit_text(&canvas, &sf, locn_info, a->phrasebook, 0, 0, 0x8F, 2, 10);
        }

        static const uint16_t p_hi[32] = {
            0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
            0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121,
            0x000,0xFFF,0xCDF,0x9AC,0x68A,0x458,0x236,0x135,
            0x134,0x023,0x012,0x023,0x012,0x011,0x011,0x000
        };
        static const uint16_t p_lo[32] = {
            0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
            0x000,0xDFA,0xB94,0xC51,0xE0F,0x1DE,0x48D,0xA4E,
            0x000,0xFFF,0x000,0x3CE,0xFFE,0x2E7,0x000,0x710,
            0x000,0x000,0x088,0x788,0x000,0x018,0x000,0x088
        };
        uint32_t panel_pal[32];
        for (int i = 0; i < 32; i++) panel_pal[i] = hg_aga24_to_argb(p_hi[i], p_lo[i]);
        hg_planar_to_argb(panel_planes, 640, 102, 5, panel_pal, out_argb_640x442 + panel_y * 640, 640);
        free(panel_planes);
    } else if (a->static_dat && a->static_dat_sz >= 7088 + 16320) {
        uint8_t *panel_planes = (uint8_t *)malloc(16320);
        if (panel_planes) {
            memcpy(panel_planes, a->static_dat + 7088, 16320);
            if (a->locations_dat && (size_t)(locn_idx + 1) * 542 <= a->locations_sz) {
                const uint8_t *locn_info = a->locations_dat + locn_idx * 542 + 260;
                HG_BobCanvas canvas;
                hg_bob_set_canvas(&canvas, panel_planes, 80, 51, 4, 0, 0, 640, 51);
                HG_Font sf = a->static_font;
                hg_blit_text(&canvas, &sf, locn_info, a->phrasebook, 0, 0, 0x8F, 1, 2);
            }
            static const uint16_t wp_pal16[16] = {
                0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
                0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121
            };
            uint32_t p_argb[16];
            for (int i = 0; i < 16; i++) p_argb[i] = hg_amiga12_to_argb(wp_pal16[i]);
            uint32_t *tmp51 = (uint32_t *)malloc(640U * 51U * sizeof(uint32_t));
            if (tmp51) {
                hg_planar_to_argb(panel_planes, 640, 51, 4, p_argb, tmp51, 640);
                for (int y = 0; y < 51; y++) {
                    memcpy(out_argb_640x442 + (panel_y + y * 2 + 0) * 640, tmp51 + y * 640, 640 * sizeof(uint32_t));
                    memcpy(out_argb_640x442 + (panel_y + y * 2 + 1) * 640, tmp51 + y * 640, 640 * sizeof(uint32_t));
                }
                free(tmp51);
            }
            free(panel_planes);
        }
    }
}

/* Find location index (0..20) under World Map cursor (wm_cur_x, wm_cur_y), or -1 (WorldMap.s:760-819)
 * Note: in Campaign mode, type_flag == 2 (Drop Zone = index 12) IS hoverable and shows its legend! */
int worldmap_hit_location(const HG_DemoAssets *a, int cur_x, int cur_y) {
    if (!a->locations_dat) return -1;
    for (int i = 0; i < 21 && (size_t)(i + 1) * 542 <= a->locations_sz; i++) {
        const uint8_t *locn = a->locations_dat + i * 542;
        if (locn[9] == 1) continue;
        int lx = (int)hg_be16(locn + 0);
        int ly = (int)hg_be16(locn + 2);
        int hw = (int)hg_be16(locn + 4);
        int hh = (int)hg_be16(locn + 6);
        if (hw < 6) hw = 6;
        if (hh < 6) hh = 6;
        if (cur_x >= lx - hw && cur_x <= lx + hw && cur_y >= ly - hh && cur_y <= ly + hh) {
            return i;
        }
    }
    return -1;
}

int worldmap_hit_location_touch(const HG_DemoAssets *a, int cur_x, int cur_y, int *out_snap_x, int *out_snap_y) {
    if (!a || !a->locations_dat) return -1;
    int best_i = -1;
    int best_d2 = 0x7FFFFFFF;
    for (int i = 0; i <= 20; i++) {
        if ((size_t)(i + 1) * 542 > a->locations_sz) break;
        const uint8_t *loc = a->locations_dat + i * 542;
        if (loc[9] == 1) continue;
        int lx = (int)hg_be16(loc + 0);
        int ly = (int)hg_be16(loc + 2);
        int hw = (int)hg_be16(loc + 4);
        int hh = (int)hg_be16(loc + 6);
        if (hw < 14) hw = 14;
        if (hh < 14) hh = 14;
        if (cur_x >= lx - hw && cur_x <= lx + hw && cur_y >= ly - hh && cur_y <= ly + hh) {
            int dx = cur_x - lx;
            int dy = cur_y - ly;
            int d2 = dx * dx + dy * dy;
            if (d2 < best_d2) {
                best_d2 = d2;
                best_i  = i;
                if (out_snap_x) *out_snap_x = lx & ~1;
                if (out_snap_y) *out_snap_y = ly & ~1;
            }
        }
    }
    return best_i;
}

/* Exact validate_choice (WorldMap.s:315-353):
 * Rejects Drop Zone (type_flag == 2) as a playable mission; otherwise checks if target_loc == current_loc
 * or is in locn_destinations (+534..+541, 1-based uint16 words) of current_loc! */
bool worldmap_is_valid_choice(const HG_DemoAssets *a, int current_loc, int target_loc) {
    if (!a || !a->locations_dat || target_loc < 0 || target_loc > 20) return false;
    if ((size_t)(target_loc + 1) * 542 > a->locations_sz) return false;
    const uint8_t *tloc = a->locations_dat + target_loc * 542;
    if (tloc[9] == 1) return false;
    if (target_loc == current_loc) return (tloc[9] != 2);
    if (current_loc < 0 || current_loc > 20 || (size_t)(current_loc + 1) * 542 > a->locations_sz) return false;
    const uint8_t *cloc = a->locations_dat + current_loc * 542;
    for (int k = 0; k < 4; k++) {
        uint16_t dest1 = hg_be16(cloc + 534 + k * 2);
        if (dest1 == 0) break;
        if ((int)dest1 - 1 == target_loc) return true;
    }
    /* Also allow reverse traversal along any drawn undirected graph edge (tloc -> current_loc) */
    for (int k = 0; k < 4; k++) {
        uint16_t dest1 = hg_be16(tloc + 534 + k * 2);
        if (dest1 == 0) break;
        if ((int)dest1 - 1 == current_loc) return true;
    }
    return false;
}

/* Blit an authentic Amiga CD32 16x16 hardware mouse pointer sprite (0..18) from GameChip.dat + 28640!
 * Format: 144 bytes/sprite (8B header + 16 rows * (uint32 p0, uint32 p1) + 8B trailer),
 * centered at (cx, cy) with original Sprite 0 colors color17/18/19 ($8BA, $487, $255).
 */
void blit_game_mouse_sprite(uint32_t *fb, int fb_w, int fb_h,
                                   const uint8_t *game_chip, size_t game_chip_sz,
                                   int spr_idx, int cx, int cy, int scale) {
    if (!fb || !game_chip || spr_idx < 0 || spr_idx >= 19) return;
    static const uint32_t k_spr_pal[4] = {
        0x00000000U,
        0xFF88BBAAU, /* color17 = $8BA bright cyan-white */
        0xFF448877U, /* color18 = $487 medium teal */
        0xFF225555U  /* color19 = $255 dark outline */
    };

    int x0 = cx - 8 * scale;
    int y0 = cy - 8 * scale;
    bool is_ocs_spr = (game_chip_sz < 45000U);
    if (is_ocs_spr) {
        size_t off = 28640U + (size_t)spr_idx * 72U;
        if (off + 72U > game_chip_sz) return;
        const uint8_t *spr = game_chip + off;
        for (int r = 0; r < 16; r++) {
            uint16_t p0 = hg_be16(spr + 4 + r * 4 + 0);
            uint16_t p1 = hg_be16(spr + 4 + r * 4 + 2);
            if ((p0 | p1) == 0) continue;
            for (int c = 0; c < 16; c++) {
                int bit = 15 - c;
                uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
                if (col == 0) continue;
                uint32_t argb = k_spr_pal[col];
                for (int sy = 0; sy < scale; sy++) {
                    int py = y0 + r * scale + sy;
                    if (py < 0 || py >= fb_h) continue;
                    uint32_t *row = fb + py * fb_w;
                    for (int sx = 0; sx < scale; sx++) {
                        int px = x0 + c * scale + sx;
                        if (px >= 0 && px < fb_w) row[px] = argb;
                    }
                }
            }
        }
        return;
    }

    size_t off = 28640U + (size_t)spr_idx * 144U;
    if (off + 144U > game_chip_sz) return;
    const uint8_t *spr = game_chip + off;
    for (int r = 0; r < 16; r++) {
        uint32_t p0 = hg_be32(spr + 8 + r * 8 + 0);
        uint32_t p1 = hg_be32(spr + 8 + r * 8 + 4);
        if ((p0 | p1) == 0) continue;
        for (int c = 0; c < 16; c++) {
            int bit = 31 - c;
            uint8_t col = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
            if (col == 0) continue;
            uint32_t argb = k_spr_pal[col];
            for (int sy = 0; sy < scale; sy++) {
                int py = y0 + r * scale + sy;
                if (py < 0 || py >= fb_h) continue;
                uint32_t *row = fb + py * fb_w;
                for (int sx = 0; sx < scale; sx++) {
                    int px = x0 + c * scale + sx;
                    if (px >= 0 && px < fb_w) row[px] = argb;
                }
            }
        }
    }
}

/* Draw an Amiga 16-pixel-wide 4-color hardware sprite onto the 640x160 World Map area (2 HIRES px per lores sprite px) */
static void blit_worldmap_sprite(uint32_t *nonlace_212, const uint8_t *spr_data, int spr_rows,
                                 int dst_x_hires, int dst_y, const uint32_t spr_pal[4]) {
    for (int r = 0; r < spr_rows; r++) {
        int y = dst_y + r;
        if (y < 0 || y >= 160) continue;
        uint16_t p0 = hg_be16(spr_data + 4 + r * 4 + 0);
        uint16_t p1 = hg_be16(spr_data + 4 + r * 4 + 2);
        if ((p0 | p1) == 0) continue;
        uint32_t *row = nonlace_212 + y * 640;
        for (int col = 0; col < 16; col++) {
            int bit = 15 - col;
            uint8_t c = (uint8_t)(((p0 >> bit) & 1U) | (((p1 >> bit) & 1U) << 1));
            if (c == 0) continue;
            int x0 = dst_x_hires + col * 2;
            if (x0 >= 48 && x0 < 48 + 544)     row[x0]     = spr_pal[c];
            if (x0 + 1 >= 48 && x0 + 1 < 48 + 544) row[x0 + 1] = spr_pal[c];
        }
    }
}

/* Render Scene 2: Continent of Graveyard World Map (640x424, line-doubled 1:2 HIRES) with authentic red crosshair, target box & beacon */
void render_scene_worldmap(HG_DemoAssets *a, int wm_cam_x, int wm_cam_y,
                                  int wm_cur_x, int wm_cur_y, int hovered_locn,
                                  int active_locn, const uint8_t completed_locns[32],
                                  int wm_prompt_locn, int tick,
                                  uint32_t *out_argb_640x424) {
    uint32_t *nonlace_212 = (uint32_t *)calloc(640 * 212, sizeof(uint32_t));

    if (wm_cam_x < 16)  wm_cam_x = 16;
    if (wm_cam_x > 208) wm_cam_x = 208;
    if (wm_cam_y < 0)   wm_cam_y = 0;
    if (wm_cam_y > 224) wm_cam_y = 224;

    int map_x_hires = wm_cam_x * 2;
    if (a->world_map_argb) {
        for (int y = 0; y < 160; y++) {
            for (int x = 0; x < 640; x++) nonlace_212[y * 640 + x] = 0xFF000000U;
            memcpy(nonlace_212 + y * 640 + 48,
                   a->world_map_argb + (wm_cam_y + y) * 960 + map_x_hires,
                   544 * sizeof(uint32_t));
        }
    }

    /* Authentic WorldMap.s / Data/World.dat/Copper.s red sprite palette ($E22, $F66, $000) */
    const uint32_t red_line_col = hg_amiga12_to_argb(0xE22);
    const uint32_t spr_pal[4] = {
        0x00000000U,
        hg_amiga12_to_argb(0xE22),
        hg_amiga12_to_argb(0xF66),
        0xFF000000U
    };

    const uint8_t *wm_sprites = NULL;
    if (a->world_dat) {
        if (a->is_ocs && a->world_dat_sz >= 143492U + 3428U) {
            wm_sprites = a->world_dat + 143492U;
        } else if (!a->is_ocs && a->world_dat_sz >= 16320U + 3428U) {
            wm_sprites = a->world_dat + a->world_dat_sz - 16320U - 3428U;
        }
    }

    /* 1. Animated active-location beacon sprite (spr2..spr11 at worldmap_sprites + 1340, 10 frames x 72B) */
    if (wm_sprites && a->locations_dat && active_locn >= 0 && active_locn <= 20) {
        const uint8_t *aloc = a->locations_dat + active_locn * 542;
        int ax = 48 + ((int)hg_be16(aloc + 0) * 2 - map_x_hires) - 12;
        int ay = (int)hg_be16(aloc + 2) - wm_cam_y - 7;
        int frame = (tick / 3) % 10;
        blit_worldmap_sprite(nonlace_212, wm_sprites + 1340 + frame * 72, 16, ax, ay, spr_pal);
    }

    /* 2. Authentic red horizontal Copper crosshair line ($E22) + Hardware Sprite 2 (spr1.bin: vertical crosshair & center box!) */
    int cross_x = 48 + (wm_cur_x * 2 - map_x_hires);
    int cross_y = wm_cur_y - wm_cam_y;
    if (cross_y >= 0 && cross_y < 160) {
        for (int x = 48; x < 48 + 544; x++) nonlace_212[cross_y * 640 + x] = red_line_col;
    }
    if (wm_sprites) {
        /* spr1.bin: 16x333, center pixel is column 7, row 166 -> align col 7 to cross_x and row 166 to cross_y */
        blit_worldmap_sprite(nonlace_212, wm_sprites, 333, cross_x - 14, cross_y - 166, spr_pal);
    } else if (cross_x >= 48 && cross_x < 48 + 544) {
        for (int y = 0; y < 160; y++) nonlace_212[y * 640 + cross_x] = red_line_col;
    }

    /* Panel separator line (Copper $DFE) */
    uint32_t sep_col = hg_amiga12_to_argb(0xDFE);
    for (int x = 0; x < 640; x++) nonlace_212[160 * 640 + x] = sep_col;

    if (a->world_dat_sz >= 16320) {
        uint8_t *panel_planes = (uint8_t *)malloc(16320);
        memcpy(panel_planes, a->world_dat + (a->world_dat_sz - 16320), 16320);

        if (wm_prompt_locn >= 0) {
            /* Already-completed location prompt (WorldMap.s:392-403):
             * PHRASE 82 ("*** SYSTEM MESSAGE ***"), PHRASE 83 ("You have been here already..."),
             * FIRE -> PHRASE 84 ("Yes, explore the location."), ANY DIR -> PHRASE 85 ("No, just move there.") */
            static const char * const k_fire_lbl[6] = { "FIRE", "FEU", "FEUER", "FUOCO", "FUEGO", "ATES" };
            static const char * const k_dir_lbl[6]  = { "ANY DIR", "DIRECTION", "RICHTUNG", "DIREZIONE", "DIRECCION", "HER YON" };
            int L = (a->active_lang >= 0 && a->active_lang < 6) ? a->active_lang : 0;
            uint8_t redo_msg[96];
            int rp = 0;
            redo_msg[rp++] = HG_TEXT_ABSPOS; redo_msg[rp++] = 0; redo_msg[rp++] = 10; redo_msg[rp++] = 0; redo_msg[rp++] = 5;
            redo_msg[rp++] = HG_TEXT_PHRASEBOOK; redo_msg[rp++] = 0; redo_msg[rp++] = 82;
            redo_msg[rp++] = HG_TEXT_ABSPOS; redo_msg[rp++] = 0; redo_msg[rp++] = 60; redo_msg[rp++] = 0; redo_msg[rp++] = 15;
            redo_msg[rp++] = HG_TEXT_PHRASEBOOK; redo_msg[rp++] = 0; redo_msg[rp++] = 83;
            redo_msg[rp++] = HG_TEXT_ABSPOS; redo_msg[rp++] = 0; redo_msg[rp++] = 132; redo_msg[rp++] = 0; redo_msg[rp++] = 25;
            for (const char *s = k_fire_lbl[L]; *s; s++) redo_msg[rp++] = (uint8_t)*s;
            redo_msg[rp++] = HG_TEXT_ABSPOS; redo_msg[rp++] = 0; redo_msg[rp++] = 240; redo_msg[rp++] = 0; redo_msg[rp++] = 25;
            redo_msg[rp++] = HG_TEXT_PHRASEBOOK; redo_msg[rp++] = 0; redo_msg[rp++] = 84;
            redo_msg[rp++] = HG_TEXT_ABSPOS; redo_msg[rp++] = 0; redo_msg[rp++] = 132; redo_msg[rp++] = 0; redo_msg[rp++] = 35;
            for (const char *s = k_dir_lbl[L]; *s; s++) redo_msg[rp++] = (uint8_t)*s;
            redo_msg[rp++] = HG_TEXT_ABSPOS; redo_msg[rp++] = 0; redo_msg[rp++] = 240; redo_msg[rp++] = 0; redo_msg[rp++] = 35;
            redo_msg[rp++] = HG_TEXT_PHRASEBOOK; redo_msg[rp++] = 0; redo_msg[rp++] = 85;
            redo_msg[rp++] = HG_TEXT_ENDTEXT;
            HG_BobCanvas canvas;
            hg_bob_set_canvas(&canvas, panel_planes, 80, 51, 4, 0, 0, 640, 51);
            HG_Font wf = a->worldmap_font;
            hg_blit_text(&canvas, &wf, redo_msg, a->phrasebook, 0, -2, 0x8F, 1, 0);
        } else if (hovered_locn >= 0 && hovered_locn <= 20 && a->locations_dat) {
            const uint8_t *locn = a->locations_dat + hovered_locn * 542;
            HG_BobCanvas canvas;
            hg_bob_set_canvas(&canvas, panel_planes, 80, 51, 4, 0, 0, 640, 51);
            HG_Font wf = a->worldmap_font;
            hg_blit_text(&canvas, &wf, locn + 10, a->phrasebook, 0, -2, 0x8F, 1, 0);

            bool completed = (completed_locns && hovered_locn < 32 && completed_locns[hovered_locn] != 0) ||
                             (hovered_locn == 12);
            const uint8_t status_stream[] = {
                HG_TEXT_ABSPOS, 0, 10, 0, 35,
                HG_TEXT_PHRASEBOOK, 0, (uint8_t)(completed ? 88 : 89),
                HG_TEXT_ENDTEXT
            };
            hg_blit_text(&canvas, &wf, status_stream, a->phrasebook, 0, -2, 0x8F, 1, 0);
        }

        static const uint16_t wp_pal16[16] = {
            0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
            0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121
        };
        uint32_t p_argb[16];
        for (int i = 0; i < 16; i++) p_argb[i] = hg_amiga12_to_argb(wp_pal16[i]);
        hg_planar_to_argb(panel_planes, 640, 51, 4, p_argb, nonlace_212 + 161 * 640, 640);
        free(panel_planes);
    }

    for (int y = 0; y < 212; y++) {
        memcpy(out_argb_640x424 + (y * 2 + 0) * 640, nonlace_212 + y * 640, 640 * sizeof(uint32_t));
        memcpy(out_argb_640x424 + (y * 2 + 1) * 640, nonlace_212 + y * 640, 640 * sizeof(uint32_t));
    }
    free(nonlace_212);
}

/* Render Scene 3: Character Selection Gallery (640x436) with smooth horizontal sliding & authentic side-portrait shading!
 * Supports both local 1P..4P sequential selection and Online Multiplayer per-slot selection (net != NULL && net->active)!
 */
void render_scene_chselect(HG_DemoAssets *a, int chselect_x, const int squad_ids[4], int squad_count,
                                  int num_players, const HG_NetState *net, uint32_t *out_argb_640x436) {
    memset(out_argb_640x436, 0, 640 * 436 * sizeof(uint32_t));
    bool ocs_ch = a->is_ocs || (a->chselect_sz > 0 && a->chselect_sz < 300000U);
    if (ocs_ch) {
        if (a->chselect_sz < 58864U + 146448U + 24960U) return;
    } else {
        if (a->chselect_sz < 1000U + 57872U + 296512U + 24960U) return;
    }

    if (chselect_x < 142)  chselect_x = 142;
    if (chselect_x > 1902) chselect_x = 1902;

    int char_idx = (chselect_x - (142 - 80)) / 160;
    if (char_idx < 0) char_idx = 0;
    if (char_idx > 11) char_idx = 11;

    const uint8_t *ch_faces      = ocs_ch ? (a->chselect_dat + 58864U)  : (a->chselect_dat + 1000U + 57872U);
    const uint8_t *ch_smallfaces = ocs_ch ? (a->chselect_dat + 205312U) : (ch_faces + 296512U);
    const uint8_t *ch_fill       = ocs_ch ? ((a->front_dat && a->front_dat_sz >= 212280U) ? (a->front_dat + 198820U) : NULL)
                                          : (ch_smallfaces + 24960U);

    static const uint16_t ch_pal32[32] = {
        0x000,0x101,0x212,0x323,0x434,0x545,0x656,0x767,
        0x877,0x988,0xA99,0xBAA,0xCBB,0xDCC,0xEDD,0xFEE,
        0x000,0x000,0x101,0x111,0x212,0x222,0x323,0x333,
        0x433,0x444,0x544,0x555,0x655,0x666,0x766,0x777
    };
    static const uint16_t ch2_pal16[16] = {
        0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
        0x000,0xCDF,0x79B,0x236,0x134,0x023,0x012,0x011
    };
    uint32_t pal1[32], pal2[16];
    for (int i = 0; i < 32; i++) pal1[i] = hg_amiga12_to_argb(ch_pal32[i]);
    for (int i = 0; i < 16; i++) pal2[i] = hg_amiga12_to_argb(ch2_pal16[i]);

    const uint32_t row_bytes     = ocs_ch ? 162U : 328U;
    const uint32_t face_plane_sz = row_bytes * 226U;
    for (int y = 0; y < 226; y++) {
        uint32_t *dst_row = out_argb_640x436 + y * 640;
        uint32_t row_base = (uint32_t)y * row_bytes;
        for (int x = 0; x < 640; x++) {
            int sx = ocs_ch ? ((chselect_x + x) >> 1) : (chselect_x + x);
            int max_sx = ocs_ch ? 1295 : 2623;
            if (sx < 0) sx = 0;
            if (sx > max_sx) sx = max_sx;
            uint32_t off = row_base + (uint32_t)(sx >> 3);
            int bit = 7 - (sx & 7);
            uint8_t idx = (uint8_t)((((ch_faces[0 * face_plane_sz + off] >> bit) & 1U) << 0) |
                                    (((ch_faces[1 * face_plane_sz + off] >> bit) & 1U) << 1) |
                                    (((ch_faces[2 * face_plane_sz + off] >> bit) & 1U) << 2) |
                                    (((ch_faces[3 * face_plane_sz + off] >> bit) & 1U) << 3));
            if (x < 98 || x >= 258) idx |= 16U;
            *dst_row++ = pal1[idx];
        }
    }

    uint8_t *bot_planes = (uint8_t *)calloc(4 * 80 * 210, 1);
    if (!bot_planes) return;
    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, bot_planes, 80, 210, 4, 0, 0, 640, 210);

    if (ch_fill) {
        HG_Bob rock_bob;
        hg_bob_from_amiga(&rock_bob, ch_fill, ch_fill);
        for (int ry = 0; ry < 5; ry++) {
            hg_draw_bob(&canvas, &rock_bob, 0, (int16_t)(ry * 42), 0x0F);
        }
    }

    const uint8_t *chars_base = a->active_characters_dat ? a->active_characters_dat : a->characters_dat;
    bool online_mp = (net && net->active);
    int req_squad = online_mp ? ((net->num_players <= 2) ? 4 : net->num_players) : ((num_players == 3) ? 3 : 4);
    bool all_locked = false;
    if (online_mp) {
        int locked_cnt = 0;
        for (int s = 0; s < req_squad; s++) {
            if (net->slots[s].char_locked) locked_cnt++;
        }
        all_locked = (locked_cnt >= req_squad);
    } else {
        all_locked = (squad_count >= req_squad);
    }

    if (all_locked) {
        static const uint8_t k_team_done_stream[] = {
            HG_TEXT_PHRASEBOOK, 0, 79,
            HG_TEXT_ENDTEXT
        };
        static const char * const k_cont_str[6] = {
            "Enter: Continue", "Entree: Continuer", "Eingabe: Weiter",
            "Invio: Continua", "Intro: Continuar", "Enter: Devam Et"
        };
        static const char * const k_wait_str[6] = {
            "Waiting for Host...", "Attente de l'hote...", "Warte auf Host...",
            "In attesa dell'Host...", "Esperando al Host...", "Kurucu Bekleniyor..."
        };
        static const char * const k_unlk_str[6] = {
            "Backspace: Unlock char", "Retour: Effacer choix", "Rucktaste: Auswahl loschen",
            "Backspace: Cancella scelta", "Retroceso: Borrar eleccion", "Backspace: Secimi Iptal Et"
        };
        int L = 0;
        if (a->phrasebook && a->phrasebook_sz > 20) {
            /* Detect active language from loaded phrasebook or default to 0 */
            uint16_t off2 = hg_be16(a->phrasebook + 2);
            if (off2 + 4 <= a->phrasebook_sz) {
                if (memcmp(a->phrasebook + off2, "Yeni", 4) == 0) L = 5;
                else if (memcmp(a->phrasebook + off2, " Com", 4) == 0) L = (a->phrasebook[off2 + 4] == 'm') ? 1 : 4;
                else if (memcmp(a->phrasebook + off2, " Neu", 4) == 0) L = 2;
                else if (memcmp(a->phrasebook + off2, " Avv", 4) == 0) L = 3;
            }
        }
        HG_Font sf = a->static_font;
        hg_blit_text(&canvas, &sf, k_team_done_stream, a->phrasebook, 42, 40,  0x0F, 1, 0);
        if (!online_mp || net->is_host) {
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_cont_str[L], a->phrasebook, 42, 90,  0x0F, 1, 0);
        } else {
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_wait_str[L], a->phrasebook, 42, 90,  0x0F, 1, 0);
        }
        hg_blit_text(&canvas, &sf, (const uint8_t *)k_unlk_str[L], a->phrasebook, 42, 130, 0x0F, 1, 0);
    } else if (chars_base && (size_t)(char_idx + 1) * 272 <= a->characters_sz) {
        const uint8_t *pdat = chars_base + char_idx * 272;
        HG_Font ffs = a->front_font_s;
        hg_blit_text(&canvas, &ffs, pdat + 0,  a->phrasebook, 42, 15,  0x0F, 1, 0);
        hg_blit_text(&canvas, &ffs, pdat + 33, a->phrasebook, 42, 55,  0x0F, 1, 0);
        hg_blit_text(&canvas, &ffs, pdat + 66, a->phrasebook, 42, 110, 0x0F, 1, 0);
        hg_blit_text(&canvas, &ffs, pdat + 99, a->phrasebook, 42, 150, 0x0F, 1, 0);
    }

    const int16_t sx4[4] = {458, 458 + 80, 458, 458 + 80};
    const int16_t sy4[4] = {16,  16,       16 + 96, 16 + 96};
    const int16_t sx3[3] = {458, 458 + 80, 458 + 40};
    const int16_t sy3[3] = {16,  16,       16 + 96};
    for (int i = 0; i < req_squad; i++) {
        int face_slot = 0;
        if (online_mp) {
            /* Only show a small portrait in the slot box AFTER the player has actually locked a selection! */
            int cid = net->slots[i].char_id;
            if (net->slots[i].char_locked && cid >= 0 && cid <= 11) {
                face_slot = cid + 1;
            }
        } else if (i < squad_count && squad_ids[i] >= 0 && squad_ids[i] <= 11) {
            face_slot = squad_ids[i] + 1;
        }
        HG_Bob sface;
        memset(&sface, 0, sizeof(sface));
        sface.image_data  = ch_smallfaces + face_slot * (8 * 80 * 3);
        sface.width       = 64;
        sface.height      = 80;
        sface.mask_plane  = 6;
        sface.control     = 0;
        sface.clip        = 1;
        sface.plane_op[0] = HG_BOB_COPY;
        sface.plane_op[1] = HG_BOB_COPY;
        sface.plane_op[2] = HG_BOB_COPY;
        sface.plane_op[3] = HG_BOB_CLEAR;
        int16_t tx = (req_squad == 3) ? sx3[i] : sx4[i];
        int16_t ty = (req_squad == 3) ? sy3[i] : sy4[i];
        hg_draw_bob(&canvas, &sface, tx, ty, 0x0F);

        if (online_mp) {
            HG_Font wf = a->worldmap_font;
            char lbl[24];
            int owner_p = (net->num_players == 1) ? 0 : ((net->num_players == 2) ? (i / 2) : i);
            snprintf(lbl, sizeof(lbl), "P%d:%s", owner_p + 1, net->slots[i].char_locked ? "OK" : "..");
            hg_blit_text(&canvas, &wf, (const uint8_t *)lbl, a->phrasebook, tx + 6, ty + 82, 0x0F, 1, 0);
        }
    }

    hg_planar_to_argb(bot_planes, 640, 210, 4, pal2, out_argb_640x436 + 226 * 640, 640);
    free(bot_planes);
}

/* Render Scene 4: Authentic CD32 Front-End Main Menu & Mode Sub-Menus (640x420x5 interlaced AGA)
 *   front_submenu == 0: Main Menu (New Game, Continue a saved game, Options, Exit)
 *   front_submenu == 1: Training Map Select (Exploration 43, Obstacles 44, Fire Fight 45, Throwing Range 46, Sentry Duty 47)
 *   front_submenu == 2: 1P Action Map Select (Animal Enclosure 23, Reactor 25, Penitentiary 26, Staying Alive 27, Next List)
 *   front_submenu == 3: 2P Action Map Select (Garden of Jarrys 28, Lemming Wars #1 29, Power Generator 30, The Asylum 31, Next List)
 *   front_submenu == 4: 3P Action Map Select (Big Cheese 33, Escape To Death 34, Bat Mobile 35, Buckminster Park 37, Next List)
 *   front_submenu == 5: 4P Action Map Select (Leisure Centre 38, Skeletal Hall 39, Urban Development 40, Shopping Mall 41, Lemming Wars #2 42, Next List)
 *   front_submenu == 6: Game Type Menu (Training, Full campaign game, Short action game, Back)
 *   front_submenu == 7: Player Count Menu (Single Player .. Four Players, Back)
 * Also renders the authentic scan_rock 16-bar horizontal Copper gradient wipe transition (Front.s:661-823)!
 */
int frontend_submenu_count(int front_submenu) {
    if (front_submenu == 0) return 5; /* New Game, Continue, Online Multiplayer, Options, Exit */
    if (front_submenu == 6) return 4;
    if (front_submenu == 7) return 5; /* Single, Two, Three, Four Players, Back */
    return (front_submenu == 5) ? 6 : 5;
}

static void draw_menu_rock_backdrop(const HG_DemoAssets *a, uint8_t *planes_5x80x420) {
    if (!a || !planes_5x80x420) return;
    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, planes_5x80x420, 80, 420, 5, 0, 0, 640, 420);
    if (a->front_fill_dat && a->front_fill_sz >= 160018U) {
        HG_Bob fill_bob;
        hg_bob_from_amiga(&fill_bob, a->front_fill_dat, a->front_fill_dat);
        hg_draw_bob(&canvas, &fill_bob, 0, 0, 0x1F);
    } else if (a->front_dat && a->front_dat_sz >= 212280U) {
        const uint8_t *lace_fill = a->front_dat + 198820U;
        HG_Bob fill_bob;
        hg_bob_from_amiga(&fill_bob, lace_fill, lace_fill);
        for (int ry = 0; ry < 10; ry++) {
            hg_draw_bob(&canvas, &fill_bob, 0, (int16_t)(ry * 42), 0x0F);
        }
    }
}

/* Overlay the authentic scan_rock 16-bar Copper gradient band and wipe text above menu_wipe_y (Front.s:661-823, FrontCD32.s:176-462) */
static void apply_menu_copper_wipe(const HG_DemoAssets *a, int menu_wipe_y, uint32_t *out_argb_640x420) {
    bool has_cd32_fill = (a && a->front_fill_dat && a->front_fill_sz >= 160018U);
    bool has_ocs_fill  = (a && !has_cd32_fill && a->front_dat && a->front_dat_sz >= 212280U);
    if (menu_wipe_y <= 0 || (!has_cd32_fill && !has_ocs_fill)) return;

    uint8_t *rock_planes = (uint8_t *)calloc(5 * 80 * 420, 1);
    if (!rock_planes) return;
    draw_menu_rock_backdrop(a, rock_planes);

    static const uint16_t f_hi[32] = {
        0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
        0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121,
        0x000,0xFFF,0xCDF,0x9AC,0x68A,0x458,0x236,0x135,
        0x134,0x023,0x012,0x023,0x012,0x011,0x011,0x000
    };
    static const uint16_t f_lo[32] = {
        0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
        0x000,0xDFA,0xB94,0xC51,0xE0F,0x1DE,0x48D,0xA4E,
        0x000,0xFFF,0x000,0x3CE,0xFFE,0x2E7,0x000,0x710,
        0x000,0x000,0x088,0x788,0x000,0x018,0x000,0x088
    };
    uint32_t f_pal[32];
    for (int i = 0; i < 32; i++) f_pal[i] = hg_aga24_to_argb(f_hi[i], f_lo[i]);
    uint32_t *rock_argb = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
    if (!rock_argb) { free(rock_planes); return; }
    hg_planar_to_argb(rock_planes, 640, 420, 5, f_pal, rock_argb, 640);
    free(rock_planes);

    /* 1. Copy clean rock texture over swept region [105 .. min(410, menu_wipe_y + 62)] (copy_rock in Front.s:790) */
    int wipe_end = menu_wipe_y + 62;
    if (wipe_end > 410) wipe_end = 410;
    for (int y = 105; y < wipe_end && y < 420; y++) {
        memcpy(out_argb_640x420 + y * 640, rock_argb + y * 640, 640 * sizeof(uint32_t));
    }
    free(rock_argb);

    /* 2. Apply exact 16-step SCAN Copper gradient bar across [menu_wipe_y .. menu_wipe_y + 62] (FrontCD32.s:176-460) */
    static const int k_bar_dy[16] = { 0, 8, 16, 22, 28, 34, 38, 42, 46, 50, 52, 54, 56, 58, 60, 62 };
    static const int k_dr[15]     = { 0,  1,  1,  1,  2,  2,  2,  3,  3,  3,  4,  4,  4, 13,  0 };
    static const int k_dg[15]     = { 2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,  0 };
    static const int k_db[15]     = { 1,  1,  2,  2,  3,  3,  4,  4,  5,  5,  6,  6,  7, 14,  0 };
    for (int s = 0; s < 15; s++) {
        int y0 = menu_wipe_y + k_bar_dy[s];
        int y1 = menu_wipe_y + k_bar_dy[s + 1];
        if (y0 > 408) y0 = 408;
        if (y1 > 408) y1 = 408;
        int add_r = k_dr[s] * 17, add_g = k_dg[s] * 17, add_b = k_db[s] * 17;
        for (int y = y0; y < y1; y++) {
            if (y < 46 || y >= 420) continue;
            uint32_t *row = out_argb_640x420 + y * 640;
            for (int x = 0; x < 640; x++) {
                uint32_t px = row[x];
                int r = (int)((px >> 16) & 0xFF) + add_r; if (r > 255) r = 255;
                int g = (int)((px >>  8) & 0xFF) + add_g; if (g > 255) g = 255;
                int b = (int)( px        & 0xFF) + add_b; if (b > 255) b = 255;
                row[x] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
    }
}

void render_scene_frontend_menu_wipe(HG_DemoAssets *a, int front_submenu, int menu_choice,
                                            int menu_wipe_y, uint32_t *out_argb_640x420) {
    memset(out_argb_640x420, 0, 640 * 420 * sizeof(uint32_t));
    bool has_cd32_fill = (a && a->front_fill_dat && a->front_fill_sz >= 160018U);
    bool has_ocs_fill  = (a && !has_cd32_fill && a->front_dat && a->front_dat_sz >= 212280U);
    if (!has_cd32_fill && !has_ocs_fill) return;

    uint8_t *planes = (uint8_t *)calloc(5 * 80 * 420, 1);
    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, planes, 80, 420, 5, 0, 0, 640, 420);
    draw_menu_rock_backdrop(a, planes);

    const int16_t cd32_yoff = -25;
    static const uint8_t k_title_phrases[8] = {6, 57, 35, 41, 46, 51, 6, 6};
    int sm = (front_submenu >= 0 && front_submenu <= 7) ? front_submenu : 0;
    const uint8_t title_stream[] = {
        HG_TEXT_ABSPOS, 0, 45, 0, (uint8_t)((sm == 0 || sm == 6 || sm == 7) ? 34 : 49),
        HG_TEXT_CENTRE,
        HG_TEXT_PHRASEBOOK, 0, k_title_phrases[sm],
        HG_TEXT_NEWLINE,
        HG_TEXT_ENDTEXT
    };
    HG_Font fb = a->lace_fontb;
    hg_blit_text(&canvas, &fb, title_stream, a->phrasebook, 0, 0, 0x1F, 1, cd32_yoff);

    /* Detect active language index (0=ENG, 1=FRE, 2=GER, 3=ITA, 4=SPA, 5=TUR) from Phrasebook phrase 2 */
    int L = 0;
    if (a->phrasebook && a->phrasebook_sz > 20) {
        uint16_t off2 = hg_be16(a->phrasebook + 2);
        if (off2 + 4 <= a->phrasebook_sz) {
            if (memcmp(a->phrasebook + off2, "Yeni", 4) == 0) L = 5;
            else if (memcmp(a->phrasebook + off2, " Com", 4) == 0) L = (a->phrasebook[off2 + 3] == 'm') ? 1 : 4;
            else if (memcmp(a->phrasebook + off2, " Neu", 4) == 0) L = 2;
            else if (memcmp(a->phrasebook + off2, " Avv", 4) == 0) L = 3;
        }
    }

    static const char * const k_str_online_mp[6] = {
        "Online Multiplayer", "Multijoueur en ligne", "Online-Mehrspieler",
        "Multigiocatore Online", "Multijugador en linea", "Cevrimici cok oyunculu"
    };
    static const char * const k_str_options[6] = {
        "Options", "Options", "Optionen", "Opzioni", "Opciones", "Ayarlar"
    };
    static const char * const k_str_exit[6] = {
        "Exit", "Quitter", "Beenden", "Esci", "Salir", "Cikis"
    };
    static const char * const k_str_back[6] = {
        "Back", "Retour", "Zuruck", "Indietro", "Volver", "Geri"
    };

    static const uint8_t k_main_base[] = {
        HG_TEXT_ABSPOS, 0, 75, 0, 150, HG_TEXT_PHRASEBOOK, 0, 2,
        HG_TEXT_ABSPOS, 0, 75, 0, 194, HG_TEXT_PHRASEBOOK, 0, 3,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_gametype_base[] = {
        HG_TEXT_ABSPOS, 0, 75, 0, 150, HG_TEXT_PHRASEBOOK, 0, 27,
        HG_TEXT_ABSPOS, 0, 75, 0, 204, HG_TEXT_PHRASEBOOK, 0, 28,
        HG_TEXT_ABSPOS, 0, 75, 1,   2, HG_TEXT_PHRASEBOOK, 0, 29,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_players_base[] = {
        HG_TEXT_ABSPOS, 0, 130, 0, 150, HG_TEXT_PHRASEBOOK, 0, 31,
        HG_TEXT_ABSPOS, 0, 130, 0, 194, HG_TEXT_PHRASEBOOK, 0, 32,
        HG_TEXT_ABSPOS, 0, 130, 0, 238, HG_TEXT_PHRASEBOOK, 0, 33,
        HG_TEXT_ABSPOS, 0, 130, 1,  26, HG_TEXT_PHRASEBOOK, 0, 34,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_train_text[] = {
        HG_TEXT_ABSPOS, 0, 170, 0, 150, HG_TEXT_PHRASEBOOK, 0, 58,
        HG_TEXT_ABSPOS, 0, 170, 0, 194, HG_TEXT_PHRASEBOOK, 0, 59,
        HG_TEXT_ABSPOS, 0, 170, 0, 238, HG_TEXT_PHRASEBOOK, 0, 60,
        HG_TEXT_ABSPOS, 0, 170, 1, 26,  HG_TEXT_PHRASEBOOK, 0, 61,
        HG_TEXT_ABSPOS, 0, 170, 1, 70,  HG_TEXT_PHRASEBOOK, 0, 62,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_act1_text[] = {
        HG_TEXT_ABSPOS, 0, 130, 0, 130, HG_TEXT_PHRASEBOOK, 0, 36,
        HG_TEXT_ABSPOS, 0, 130, 0, 174, HG_TEXT_PHRASEBOOK, 0, 37,
        HG_TEXT_ABSPOS, 0, 130, 0, 218, HG_TEXT_PHRASEBOOK, 0, 38,
        HG_TEXT_ABSPOS, 0, 130, 1, 6,   HG_TEXT_PHRASEBOOK, 0, 39,
        HG_TEXT_ABSPOS, 0, 130, 1, 102, HG_TEXT_PHRASEBOOK, 0, 40,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_act2_text[] = {
        HG_TEXT_ABSPOS, 0, 130, 0, 130, HG_TEXT_PHRASEBOOK, 0, 42,
        HG_TEXT_ABSPOS, 0, 130, 0, 174, HG_TEXT_PHRASEBOOK, 0, 43,
        HG_TEXT_ABSPOS, 0, 130, 0, 218, HG_TEXT_PHRASEBOOK, 0, 44,
        HG_TEXT_ABSPOS, 0, 130, 1, 6,   HG_TEXT_PHRASEBOOK, 0, 45,
        HG_TEXT_ABSPOS, 0, 130, 1, 102, HG_TEXT_PHRASEBOOK, 0, 40,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_act3_text[] = {
        HG_TEXT_ABSPOS, 0, 130, 0, 130, HG_TEXT_PHRASEBOOK, 0, 47,
        HG_TEXT_ABSPOS, 0, 130, 0, 174, HG_TEXT_PHRASEBOOK, 0, 48,
        HG_TEXT_ABSPOS, 0, 130, 0, 218, HG_TEXT_PHRASEBOOK, 0, 49,
        HG_TEXT_ABSPOS, 0, 130, 1, 6,   HG_TEXT_PHRASEBOOK, 0, 50,
        HG_TEXT_ABSPOS, 0, 130, 1, 102, HG_TEXT_PHRASEBOOK, 0, 40,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t k_act4_text[] = {
        HG_TEXT_ABSPOS, 0, 130, 0, 130, HG_TEXT_PHRASEBOOK, 0, 52,
        HG_TEXT_ABSPOS, 0, 130, 0, 174, HG_TEXT_PHRASEBOOK, 0, 53,
        HG_TEXT_ABSPOS, 0, 130, 0, 218, HG_TEXT_PHRASEBOOK, 0, 54,
        HG_TEXT_ABSPOS, 0, 130, 1, 6,   HG_TEXT_PHRASEBOOK, 0, 55,
        HG_TEXT_ABSPOS, 0, 130, 1, 50,  HG_TEXT_PHRASEBOOK, 0, 56,
        HG_TEXT_ABSPOS, 0, 130, 1, 102, HG_TEXT_PHRASEBOOK, 0, 40,
        HG_TEXT_ENDTEXT
    };
    static const uint8_t * const k_menu_streams[8] = {
        k_main_base, k_train_text, k_act1_text, k_act2_text, k_act3_text, k_act4_text, k_gametype_base, k_players_base
    };

    HG_Font fs = a->front_font_s;
    hg_blit_text(&canvas, &fs, k_menu_streams[sm], a->phrasebook, 0, 0, 0x1F, 1, cd32_yoff);
    if (sm == 0) {
        hg_blit_text(&canvas, &fs, (const uint8_t *)k_str_online_mp[L], a->phrasebook, 75, 238 + cd32_yoff, 0x1F, 1, 0);
        hg_blit_text(&canvas, &fs, (const uint8_t *)k_str_options[L],   a->phrasebook, 75, 282 + cd32_yoff, 0x1F, 1, 0);
        hg_blit_text(&canvas, &fs, (const uint8_t *)k_str_exit[L],      a->phrasebook, 75, 326 + cd32_yoff, 0x1F, 1, 0);
    } else if (sm == 6) {
        hg_blit_text(&canvas, &fs, (const uint8_t *)k_str_back[L],      a->phrasebook, 75, 312 + cd32_yoff, 0x1F, 1, 0);
    } else if (sm == 7) {
        uint8_t back_centered[48];
        back_centered[0] = HG_TEXT_ABSPOS; back_centered[1] = 0; back_centered[2] = 130; back_centered[3] = 1; back_centered[4] = 70;
        back_centered[5] = HG_TEXT_CENTRE;
        snprintf((char *)(back_centered + 6), sizeof(back_centered) - 6, "%s", k_str_back[L]);
        hg_blit_text(&canvas, &fs, back_centered, a->phrasebook, 0, 0, 0x1F, 1, cd32_yoff);
    }

    static const uint16_t f_hi[32] = {
        0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
        0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121,
        0x000,0xFFF,0xCDF,0x9AC,0x68A,0x458,0x236,0x135,
        0x134,0x023,0x012,0x023,0x012,0x011,0x011,0x000
    };
    static const uint16_t f_lo[32] = {
        0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
        0x000,0xDFA,0xB94,0xC51,0xE0F,0x1DE,0x48D,0xA4E,
        0x000,0xFFF,0x000,0x3CE,0xFFE,0x2E7,0x000,0x710,
        0x000,0x000,0x088,0x788,0x000,0x018,0x000,0x088
    };
    uint32_t f_pal[32];
    for (int i = 0; i < 32; i++) f_pal[i] = hg_aga24_to_argb(f_hi[i], f_lo[i]);
    hg_planar_to_argb(planes, 640, 420, 5, f_pal, out_argb_640x420, 640);
    free(planes);

    /* Main Screen bottom-right 2-row port & credits footer using crisp small worldmap_font (2x line-doubled for 640x420 lace) */
    if (sm == 0 && a->worldmap_font.glyph_data) {
#if defined(HG_PLATFORM_NAME)
        static const char *k_port_row1 = HG_PLATFORM_NAME " port by Demoteam 2026";
#elif defined(_WIN32) || defined(HG_PLATFORM_WINDOWS)
        static const char *k_port_row1 = "Windows port by Demoteam 2026";
#elif defined(__APPLE__) || defined(HG_PLATFORM_MACOS)
        static const char *k_port_row1 = "macOS port by Demoteam 2026";
#elif defined(HG_PLATFORM_ANDROID)
        static const char *k_port_row1 = "Android port by Demoteam 2026";
#else
        static const char *k_port_row1 = "Linux port by Demoteam 2026";
#endif
        static const char *k_port_row2 = "Credits: FST, ShotGun, HiredGun";
        static uint8_t cr_planes[4 * 80 * 20];
        memset(cr_planes, 0, sizeof(cr_planes));
        HG_BobCanvas crc;
        hg_bob_set_canvas(&crc, cr_planes, 80, 20, 4, 0, 0, 640, 20);
        HG_Font wf = a->worldmap_font;
        hg_blit_text(&crc, &wf, (const uint8_t *)k_port_row1, a->phrasebook, 326,  1, 0x8F, 1, 0);
        hg_blit_text(&crc, &wf, (const uint8_t *)k_port_row2, a->phrasebook, 326, 10, 0x8F, 1, 0);
        static const uint16_t cr_pal16[16] = {
            0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
            0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121
        };
        uint32_t cr_argb[16];
        for (int i = 0; i < 16; i++) cr_argb[i] = hg_amiga12_to_argb(cr_pal16[i]);
        for (int cy = 0; cy < 20; cy++) {
            int dy0 = 378 + cy * 2;
            if (dy0 + 1 >= 420) break;
            for (int cx = 320; cx < 640; cx++) {
                uint32_t boff = (uint32_t)cy * 80U + (uint32_t)(cx >> 3);
                int bit = 7 - (cx & 7);
                uint8_t idx = (uint8_t)((((cr_planes[0 * 1600 + boff] >> bit) & 1U) << 0) |
                                        (((cr_planes[1 * 1600 + boff] >> bit) & 1U) << 1) |
                                        (((cr_planes[2 * 1600 + boff] >> bit) & 1U) << 2) |
                                        (((cr_planes[3 * 1600 + boff] >> bit) & 1U) << 3));
                if (idx != 0) {
                    if (cx + 1 < 640 && dy0 + 2 < 420) {
                        out_argb_640x420[(dy0 + 1) * 640 + (cx + 1)] = 0xFF000000U;
                        out_argb_640x420[(dy0 + 2) * 640 + (cx + 1)] = 0xFF000000U;
                    }
                    out_argb_640x420[(dy0 + 0) * 640 + cx] = cr_argb[idx];
                    out_argb_640x420[(dy0 + 1) * 640 + cx] = cr_argb[idx];
                }
            }
        }
    }

    static const int k_y_main[6]  = {150 - 25, 204 - 25, 258 - 25, 312 - 25, 312 - 25, 312 - 25};
    static const int k_y_train[6] = {150 - 25, 194 - 25, 238 - 25, 282 - 25, 326 - 25, 326 - 25};
    static const int k_y_act13[6] = {130 - 25, 174 - 25, 218 - 25, 262 - 25, 358 - 25, 358 - 25};
    static const int k_y_act4[6]  = {130 - 25, 174 - 25, 218 - 25, 262 - 25, 306 - 25, 358 - 25};
    const int *item_y = (sm == 6) ? k_y_main : ((sm == 0 || sm == 1 || sm == 7) ? k_y_train : ((sm == 5) ? k_y_act4 : k_y_act13));
    int max_c = frontend_submenu_count(sm) - 1;
    if (menu_choice < 0) menu_choice = 0;
    if (menu_choice > max_c) menu_choice = max_c;
    int hy0 = item_y[menu_choice] - 2;
    int hy1 = hy0 + 44;
    for (int y = hy0; y < hy1; y++) {
        if (y < 0 || y >= 420) continue;
        if (menu_wipe_y > 0 && y < menu_wipe_y) continue;
        bool is_border_y = (y == hy0 || y == hy0 + 1 || y == hy1 - 2 || y == hy1 - 1);
        for (int x = 50; x < 590; x++) {
            bool is_border_x = (x == 50 || x == 51 || x == 588 || x == 589);
            if (is_border_y || is_border_x) {
                out_argb_640x420[y * 640 + x] = 0xFFBBBBBBU;
            } else {
                uint32_t px = out_argb_640x420[y * 640 + x];
                uint32_t r = ((px >> 16) & 0xFF) + 40; if (r > 255) r = 255;
                uint32_t g = ((px >>  8) & 0xFF) + 45; if (g > 255) g = 255;
                uint32_t b = ( px        & 0xFF) + 55; if (b > 255) b = 255;
                out_argb_640x420[y * 640 + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
            }
        }
    }

    if (menu_wipe_y > 0) {
        apply_menu_copper_wipe(a, menu_wipe_y, out_argb_640x420);
    }
}

void render_scene_frontend_menu_ex(HG_DemoAssets *a, int front_submenu, int menu_choice, uint32_t *out_argb_640x420) {
    render_scene_frontend_menu_wipe(a, front_submenu, menu_choice, 0, out_argb_640x420);
}

void render_scene_frontend_menu(HG_DemoAssets *a, int menu_choice, uint32_t *out_argb_640x420) {
    render_scene_frontend_menu_ex(a, 0, menu_choice, out_argb_640x420);
}

/* Helper: scale a 320x212 ARGB buffer 2x into a 640x424 ARGB buffer */
static void scale_320x212_to_640x424(const uint32_t *src_320x212, uint32_t *dst_640x424) {
    for (int y = 0; y < 212; y++) {
        const uint32_t *srow = src_320x212 + y * 320;
        uint32_t *drow0 = dst_640x424 + (y * 2 + 0) * 640;
        uint32_t *drow1 = dst_640x424 + (y * 2 + 1) * 640;
        for (int x = 0; x < 320; x++) {
            uint32_t c = srow[x];
            drow0[x * 2 + 0] = c;
            drow0[x * 2 + 1] = c;
            drow1[x * 2 + 0] = c;
            drow1[x * 2 + 1] = c;
        }
    }
}

/* Render Scene 5: Death Sequence (DeathSequence.s: Front/Death.dat +128882 320x212x5 + palette at +171282) */
void render_scene_death_sequence(const HG_DemoAssets *a, uint32_t *out_argb_640x424) {
    memset(out_argb_640x424, 0, 640 * 424 * sizeof(uint32_t));
    if (!a->death_dat || a->death_dat_sz < 171346) return;
    uint32_t pal32[32];
    for (int i = 0; i < 32; i++) {
        pal32[i] = hg_amiga12_to_argb(hg_be16(a->death_dat + 171282 + i * 2));
    }
    uint32_t *tmp = (uint32_t *)malloc(320 * 212 * sizeof(uint32_t));
    if (!tmp) return;
    hg_planar_to_argb(a->death_dat + 128882, 320, 212, 5, pal32, tmp, 320);
    scale_320x212_to_640x424(tmp, out_argb_640x424);
    free(tmp);
}

/* Render Scene 6: End / Victory Sequence (EndSequence.s: Front/Outro.dat HAM6 Mushroom Cloud + 12 Mercenary Epilogues) */
void render_scene_end_sequence(const HG_DemoAssets *a, int outro_char, uint32_t *out_argb_640x424) {
    memset(out_argb_640x424, 0, 640 * 424 * sizeof(uint32_t));
    if (!a->outro_dat || a->outro_dat_sz < 202110) return;

    uint32_t *tmp = (uint32_t *)malloc(320 * 212 * sizeof(uint32_t));
    if (!tmp) return;
    if ((outro_char & 1) == 0) {
        /* Even slides (0, 2, ..., 22): 320x212x6 HAM6 Mushroom Cloud (outro_screen at +100522, 16-color base palette at +151402) */
        uint16_t pal16[16];
        for (int i = 0; i < 16; i++) pal16[i] = hg_be16(a->outro_dat + 151402 + i * 2);
        const uint8_t *planes = a->outro_dat + 100522;
        const uint32_t p_sz = 40 * 212;
        for (int y = 0; y < 212; y++) {
            uint8_t r4 = (uint8_t)((pal16[0] >> 8) & 0xF);
            uint8_t g4 = (uint8_t)((pal16[0] >> 4) & 0xF);
            uint8_t b4 = (uint8_t)( pal16[0]       & 0xF);
            for (int x = 0; x < 320; x++) {
                uint32_t boff = (uint32_t)y * 40U + (uint32_t)(x >> 3);
                int bit = 7 - (x & 7);
                uint8_t code = 0;
                for (int p = 0; p < 6; p++) {
                    code |= (uint8_t)(((planes[p * p_sz + boff] >> bit) & 1U) << p);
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
                tmp[y * 320 + x] = hg_amiga12_to_argb((uint16_t)((r4 << 8) | (g4 << 4) | b4));
            }
        }
    } else {
        /* Odd slides (1, 3, ..., 23): Mercenary Epilogue Story (char_idx = (outro_char >> 1) % 12) */
        static uint8_t planes[5 * 40 * 212];
        memcpy(planes, a->outro_dat + 151434, sizeof(planes));
        /* Tile 320x2x5 outro_fill strip (+197282) 100 times vertically over y = 0..199 (EndSequence.s:196-215) */
        const uint8_t *fill_src = a->outro_dat + 197282;
        for (int p = 0; p < 5; p++) {
            uint8_t *pdst = planes + p * (40 * 212);
            const uint8_t *psrc = fill_src + p * 80;
            for (int tile = 0; tile < 100; tile++) {
                memcpy(pdst + tile * 80, psrc, 80);
            }
        }
        int char_idx = ((outro_char >> 1) % 12);
        const uint8_t *outro_text = a->outro_dat + 197682;
        uint32_t story_off = hg_be32(outro_text + char_idx * 4);
        if (197682U + story_off < a->outro_dat_sz) {
            HG_BobCanvas canvas;
            hg_bob_set_canvas(&canvas, planes, 40, 212, 5, 0, 0, 320, 212);
            HG_Font of = a->outro_font;
            /* Shift epilogue story text down by +36 lores lines (+72 hires lines) so it sits cleanly below the portrait & body showcase! */
            hg_blit_text(&canvas, &of, outro_text + story_off, a->phrasebook, 0, 0, 0x1F, 1, 36);
        }
        uint32_t pal32[32];
        for (int i = 0; i < 32; i++) {
            pal32[i] = hg_amiga12_to_argb(hg_be16(a->outro_dat + 193834 + i * 2));
        }
        hg_planar_to_argb(planes, 320, 212, 5, pal32, tmp, 320);
    }
    scale_320x212_to_640x424(tmp, out_argb_640x424);
    free(tmp);

    /* On Mercenary Epilogue Story slides (odd outro_char), render BOTH the character's Portrait
     * (from ch_smallfaces) and their In-Game Front-Facing Standing Body (all_char_fig[char_idx] block 16)
     * in the top showcase above their story text! */
    if ((outro_char & 1) != 0) {
        int char_idx = ((outro_char >> 1) % 12);
        /* 1. Framed Portrait (64x80) at (228, 22) from ChSelect.dat ch_smallfaces[char_idx + 1] */
        bool ocs_ch = a->is_ocs || (a->chselect_sz > 0 && a->chselect_sz < 300000U);
        const uint8_t *ch_smallfaces = NULL;
        if (a->chselect_dat) {
            if (ocs_ch && a->chselect_sz >= 205312U + 24960U) {
                ch_smallfaces = a->chselect_dat + 205312U;
            } else if (!ocs_ch && a->chselect_sz >= 1000U + 57872U + 296512U + 24960U) {
                ch_smallfaces = a->chselect_dat + 1000U + 57872U + 296512U;
            }
        }
        if (ch_smallfaces) {
            static const uint16_t k_ch2_pal16[16] = {
                0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
                0x000,0xCDF,0x79B,0x236,0x134,0x023,0x012,0x011
            };
            uint32_t pal2[16];
            for (int i = 0; i < 16; i++) {
                pal2[i] = hg_amiga12_to_argb(k_ch2_pal16[i]);
            }
            uint8_t sf_planes[4 * 8 * 80];
            memset(sf_planes, 0, sizeof(sf_planes));
            HG_BobCanvas sf_canv;
            hg_bob_set_canvas(&sf_canv, sf_planes, 8, 80, 4, 0, 0, 64, 80);
            HG_Bob sface;
            memset(&sface, 0, sizeof(sface));
            sface.image_data  = ch_smallfaces + (size_t)(char_idx + 1) * (8 * 80 * 3);
            sface.width       = 64;
            sface.height      = 80;
            sface.mask_plane  = 6;
            sface.control     = 0;
            sface.clip        = 1;
            sface.plane_op[0] = HG_BOB_COPY;
            sface.plane_op[1] = HG_BOB_COPY;
            sface.plane_op[2] = HG_BOB_COPY;
            sface.plane_op[3] = HG_BOB_CLEAR;
            hg_draw_bob(&sf_canv, &sface, 0, 0, 0x0F);

            int px0 = 228, py0 = 22;
            for (int sy = 0; sy < 80; sy++) {
                int dy = py0 + sy;
                if (dy < 0 || dy >= 424) continue;
                for (int sx = 0; sx < 64; sx++) {
                    int dx = px0 + sx;
                    if (dx < 0 || dx >= 640) continue;
                    uint32_t boff = (uint32_t)sy * 8U + (uint32_t)(sx >> 3);
                    int bit = 7 - (sx & 7);
                    uint8_t idx = (uint8_t)((((sf_planes[0 * 640 + boff] >> bit) & 1U) << 0) |
                                            (((sf_planes[1 * 640 + boff] >> bit) & 1U) << 1) |
                                            (((sf_planes[2 * 640 + boff] >> bit) & 1U) << 2));
                    out_argb_640x424[dy * 640 + dx] = pal2[idx];
                }
            }
        }
        /* 2. In-Game Front-Facing Standing Body (all_char_fig[char_idx], dir 0, block 16: 32x56 scaled 2x to 64x112) at (340, 8) */
        if (a->all_char_fig[char_idx] && a->all_char_fig_sz[char_idx] >= 14224) {
            const uint8_t *fig_base = a->all_char_fig[char_idx];
            const uint8_t *blk16 = fig_base + 18 + 16 * 14;
            int16_t bxpos = hg_sbe16(blk16 + 4);
            int16_t bypos = hg_sbe16(blk16 + 6);
            uint8_t fig_planes[5 * 8 * 64];
            memset(fig_planes, 0, sizeof(fig_planes));
            HG_BobCanvas fcanv;
            hg_bob_set_canvas(&fcanv, fig_planes, 8, 64, 5, 0, 0, 64, 64);
            hg_blit_block(&fcanv, fig_base, 16, (int16_t)(-bxpos), (int16_t)(-bypos), 0x001F);

            static const uint16_t k_gpal32[32] = {
                0x000, 0xEDC, 0xA98, 0x654, 0x432, 0x000, 0xFFF, 0x251,
                0x4F4, 0xF44, 0x130, 0x620, 0x841, 0x962, 0x400, 0x300,
                0x122, 0x8BA, 0x487, 0x255, 0x033, 0x122, 0xFF0, 0x052,
                0x072, 0xB23, 0x100, 0x900, 0x700, 0xFFF, 0x300, 0x500
            };
            uint32_t gpal[32];
            for (int i = 0; i < 32; i++) gpal[i] = hg_amiga12_to_argb(k_gpal32[i]);

            /* Draw a subtle framed pedestal box behind the 64x112 full-body figure at (334, 4, 76x118) */
            int bx0 = 334, by0 = 4, bw = 76, bh = 118;
            for (int y = by0; y < by0 + bh; y++) {
                if (y < 0 || y >= 424) continue;
                bool bdr_y = (y == by0 || y == by0 + 1 || y == by0 + bh - 2 || y == by0 + bh - 1);
                for (int x = bx0; x < bx0 + bw; x++) {
                    if (x < 0 || x >= 640) continue;
                    bool bdr_x = (x == bx0 || x == bx0 + 1 || x == bx0 + bw - 2 || x == bx0 + bw - 1);
                    if (bdr_y || bdr_x) {
                        out_argb_640x424[y * 640 + x] = (y < by0 + 2 || x < bx0 + 2) ? 0xFF9999AAU : 0xFF333344U;
                    } else {
                        out_argb_640x424[y * 640 + x] = 0xFF141820U;
                    }
                }
            }

            int fx0 = 340, fy0 = 7;
            for (int sy = 0; sy < 56; sy++) {
                for (int sx = 0; sx < 32; sx++) {
                    uint32_t boff = (uint32_t)sy * 8U + (uint32_t)(sx >> 3);
                    int bit = 7 - (sx & 7);
                    uint8_t idx = 0;
                    for (int p = 0; p < 5; p++) {
                        idx |= (uint8_t)(((fig_planes[p * 512 + boff] >> bit) & 1U) << p);
                    }
                    if (idx == 0) continue;
                    uint32_t col = gpal[idx];
                    for (int dy = 0; dy < 2; dy++) {
                        int yy = fy0 + sy * 2 + dy;
                        if (yy < 0 || yy >= 424) continue;
                        for (int dx = 0; dx < 2; dx++) {
                            int xx = fx0 + sx * 2 + dx;
                            if (xx >= 0 && xx < 640) out_argb_640x424[yy * 640 + xx] = col;
                        }
                    }
                }
            }
        }
    }
}

void gather_squad_figs(const HG_DemoAssets *a, const int squad_ids[4],
                              uint8_t *out_figs[4], size_t out_sz[4]) {
    for (int i = 0; i < 4; i++) {
        int cid = squad_ids[i];
        if (cid < 0 || cid >= 12) cid = i;
        out_figs[i] = a->all_char_fig[cid];
        out_sz[i]   = a->all_char_fig_sz[cid];
    }
}

void sync_scene_audio(int scene, int locn_idx, const HG_DemoAssets *a, HG_MapWorld *w) {
    if (scene == 0) {
        hg_audio_stop_music();
        hg_combat_update_ambient(w);
    } else {
        hg_audio_stop_all_sfx();
        hg_audio_stop_ambient();
        if (w) {
            w->on_a_lift   = false;
            w->was_on_lift = false;
        }
        if (scene == 1) {
            uint8_t mod_id = 0;
            if (a->locations_dat && locn_idx >= 0 && (size_t)(locn_idx + 1) * 542 <= a->locations_sz) {
                mod_id = a->locations_dat[locn_idx * 542 + 528];
            }
            if (mod_id >= 1 && mod_id <= 5 && a->static_mod[mod_id - 1]) {
                hg_audio_play_music_mmd0(a->static_mod[mod_id - 1], a->static_mod_sz[mod_id - 1]);
            } else {
                hg_audio_stop_music();
            }
        } else if (scene == 2) {
            if (a->world_dat) hg_audio_play_music_mmd0(a->world_dat, a->world_dat_sz);
        } else if (scene == 3) {
            size_t ch_mus_off = a->is_ocs ? 992U : 1000U;
            if (a->chselect_dat && a->chselect_sz > ch_mus_off) {
                hg_audio_play_music_mmd0(a->chselect_dat + ch_mus_off, a->chselect_sz - ch_mus_off);
            }
        } else if (scene == 4 || scene == 8) {
            size_t fr_mus_off = a->is_ocs ? 70124U : 71324U;
            if (a->front_dat && a->front_dat_sz > fr_mus_off) {
                hg_audio_play_music_mmd0(a->front_dat + fr_mus_off, a->front_dat_sz - fr_mus_off);
            }
        } else if (scene == 5) {
            if (a->death_dat && a->death_dat_sz >= 276 + 128606) {
                hg_audio_play_music_mmd0(a->death_dat + 276, 128606);
            }
        } else if (scene == 6) {
            if (a->outro_dat && a->outro_dat_sz >= 284 + 100238) {
                hg_audio_play_music_mmd0(a->outro_dat + 284, 100238);
            }
        } else if (scene == 7) {
            if (a->intro.intro_mod && a->intro.intro_mod_sz > 64) {
                hg_audio_play_music_mmd0(a->intro.intro_mod, a->intro.intro_mod_sz);
            }
        }
    }
}

void play_menu_nav_sfx(void) {
    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 48, 220, 0);
}

/* Push map's built-in welcome / intro scrolly message at map_base + 8 (Equates.i:447) */
void push_map_welcome_msg(const HG_MapWorld *w, HG_ScrollyState *scrolly) {
    if (!w || !w->map_base || !scrolly) return;
    const char *raw = (const char *)(w->map_base + 9);
    if (raw[0] == '\0' || strcmp(raw, "ntro message here.") == 0) return;

    static const struct { uint32_t tail_hash; char ch; } k_prefix_restore[] = {
        { 0xB11B2A82U, 'V' }, { 0xBB7AF451U, 'D' }, { 0x4E8A5572U, 'N' },
        { 0x7CC898BDU, 'Y' }, { 0x32CB88ACU, 'W' }, { 0x0DB992CCU, 'T' },
        { 0x5705BA62U, 'L' }, { 0xDD4CAE61U, 'Y' }, { 0x0BBECB08U, 'T' },
        { 0xCA189409U, 'C' }, { 0xF151EAD7U, 'R' }, { 0xC72DE3F8U, '3' },
        { 0xCAB35087U, 'W' }, { 0xA9334819U, 'L' }, { 0x0EB5FAE2U, 'S' },
        { 0x58EDB568U, 'D' }, { 0xB1B1303BU, 'W' }, { 0x9571AAABU, 'T' },
        { 0xCF767846U, 'W' }, { 0x671ED20BU, 'W' }, { 0x97CD2680U, 'W' },
        { 0xAECC831DU, 'W' }, { 0x44DA0372U, 'W' }
    };
    uint32_t h = hg_tr_fnv1a_norm(raw);
    char first_ch = '\0';
    for (size_t i = 0; i < sizeof(k_prefix_restore) / sizeof(k_prefix_restore[0]); i++) {
        if (k_prefix_restore[i].tail_hash == h) {
            first_ch = k_prefix_restore[i].ch;
            break;
        }
    }
    static uint8_t welcome_buf[144];
    if (first_ch != '\0') {
        snprintf((char *)welcome_buf, sizeof(welcome_buf), "\x01%c%.120s   ", first_ch, raw);
    } else {
        snprintf((char *)welcome_buf, sizeof(welcome_buf), "\x01%.120s   ", raw);
    }
    hg_scrolly_push_msg(scrolly, welcome_buf);
}

/* Resolve the last completed World Map location when returning to the World Map from an in-progress mission
 * (WorldMap.s:128-142 RESTART_ABORT -> worldmap_last_locn), so the player is always placed at the last
 * completed level and can never cheat to advance to an uncompleted map without finishing the current one! */
int resolve_last_completed_locn(const HG_DemoAssets *a, const HG_MapWorld *w, int cur_locn, int last_locn) {
    if (!w) return 12;
    if (last_locn >= 0 && last_locn <= 20 && (w->completed_locns[last_locn] != 0 || last_locn == 12)) {
        return last_locn;
    }
    if (cur_locn >= 0 && cur_locn <= 20 && (w->completed_locns[cur_locn] != 0 || cur_locn == 12)) {
        return cur_locn;
    }
    if (a && a->locations_dat && cur_locn >= 0 && cur_locn <= 20) {
        const uint8_t *cur_l = a->locations_dat + cur_locn * 542;
        for (int d = 0; d < 4; d++) {
            uint16_t dest1 = hg_be16(cur_l + 534 + d * 2);
            if (dest1 >= 1 && dest1 <= 21) {
                int nb = (int)dest1 - 1;
                if (w->completed_locns[nb] != 0 || nb == 12) return nb;
            }
        }
    }
    for (int i = 0; i <= 20; i++) {
        if (w->completed_locns[i] != 0) return i;
    }
    return 12;
}

void sync_worldmap_pos_to_locn(const HG_DemoAssets *a, int locn,
                                      int *wm_locn, int *wm_last_locn, int *wm_prompt_locn,
                                      int *wm_cur_x, int *wm_cur_y, int *wm_cam_x, int *wm_cam_y) {
    if (locn < 0 || locn > 20) locn = 12;
    *wm_locn        = locn;
    *wm_last_locn   = locn;
    *wm_prompt_locn = -1;
    if (a && a->locations_dat) {
        *wm_cur_x = (int)hg_be16(a->locations_dat + locn * 542 + 0) & ~1;
        *wm_cur_y = (int)hg_be16(a->locations_dat + locn * 542 + 2) & ~1;
    } else {
        *wm_cur_x = 30;
        *wm_cur_y = 66;
    }
    *wm_cam_x = *wm_cur_x - 136;
    *wm_cam_y = *wm_cur_y - 80;
    if (*wm_cam_x < 16) *wm_cam_x = 16; else if (*wm_cam_x > 208) *wm_cam_x = 208;
    if (*wm_cam_y < 0)  *wm_cam_y = 0;  else if (*wm_cam_y > 224) *wm_cam_y = 224;
}

void sync_worldmap_after_load(const HG_DemoAssets *a, const HG_MapWorld *w, int loaded_locn,
                                     int *wm_locn, int *wm_last_locn, int *wm_prompt_locn,
                                     int *wm_cur_x, int *wm_cur_y, int *wm_cam_x, int *wm_cam_y) {
    int safe_locn = resolve_last_completed_locn(a, w, loaded_locn, *wm_last_locn);
    sync_worldmap_pos_to_locn(a, safe_locn, wm_locn, wm_last_locn, wm_prompt_locn,
                              wm_cur_x, wm_cur_y, wm_cam_x, wm_cam_y);
}

void reset_new_campaign_worldmap(HG_DemoAssets *a, HG_MapWorld *w, int *locn_idx,
                                        int *wm_locn, int *wm_last_locn, int *wm_prompt_locn,
                                        int *wm_cur_x, int *wm_cur_y, int *wm_cam_x, int *wm_cam_y) {
    if (w) {
        w->is_campaign_game = false;
        w->is_action_game   = false;
        w->is_training_game = false;
        w->all_dead         = false;
        w->mission_complete = false;
        for (int p = 0; p < 4; p++) {
            w->players[p].dead        = false;
            w->players[p].fitness     = 65535;
            w->players[p].window_type = 0;
            w->players[p].in_team     = 0;
        }
        memset(w->completed_locns, 0, sizeof(w->completed_locns));
        w->completed_locns[12] = 0xFFU;
        if (a) refresh_worldmap_markers(a, w->completed_locns);
    }
    *locn_idx = 12;
    sync_worldmap_pos_to_locn(a, 12, wm_locn, wm_last_locn, wm_prompt_locn,
                              wm_cur_x, wm_cur_y, wm_cam_x, wm_cam_y);
}

