#include "hg_config.h"
#include "hg_endian.h"
#include "hg_decompress.h"
#include "hg_assets.h"
#include "hg_video.h"
#include "hg_text.h"
#include "hg_map3d.h"
#include "hg_audio.h"
#include "hg_settings.h"
#include "hg_intro.h"
#include "hg_net.h"
#include "hg_png.h"
#include "hg_frontend.h"
#include "hg_viewport.h"
#include "hg_save.h"
#include "hg_icon_data.h"
#include "hg_tables.h"
#include "hg_importer.h"
#include "hg_setup_ui.h"

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void resolve_fill_backdrop(const HG_DemoAssets *a, const uint8_t **out_dat, size_t *out_sz) {
    if (a->front_fill_dat && a->front_fill_sz > 0) {
        *out_dat = a->front_fill_dat;
        *out_sz  = a->front_fill_sz;
    } else if (a->front_dat && a->front_dat_sz >= 212280U) {
        *out_dat = a->front_dat + 198820U;
        *out_sz  = 13460U;
    } else {
        *out_dat = NULL;
        *out_sz  = 0;
    }
}

static void cli_import_progress_cb(int pct, const char *stage, void *user) {
    (void)user;
    if (!stage || !stage[0]) return;
    printf("  [%3d%%] %s\n", pct, stage);
    fflush(stdout);
}

typedef struct {
    SDL_Renderer *ren;
    SDL_Texture  *tex640;
    uint32_t     *fb640;
    bool          quit_requested;
    char          pending_drop[512];
} HG_SetupPumpState;

static void render_setup_frame_present(SDL_Renderer *ren, SDL_Texture *tex640, uint32_t *fb640,
                                       const HG_SetupUI *sui, const HG_Config *cfg) {
    if (!ren || !tex640 || !fb640 || !sui || !cfg) return;
    hg_setup_ui_render(sui, cfg, fb640);
    SDL_UpdateTexture(tex640, NULL, fb640, 640 * sizeof(uint32_t));
    apply_aspect_ratio(ren, cfg->aspect_full);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    render_tex_present(ren, cfg->aspect_full, tex640, 512);
    SDL_RenderPresent(ren);
}

static void setup_modal_pump_cb(const HG_SetupUI *ui, const HG_Config *cfg, void *user) {
    HG_SetupPumpState *ps = (HG_SetupPumpState *)user;
    if (!ps) return;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            ps->quit_requested = true;
        } else if (ev.type == SDL_DROPFILE && ev.drop.file) {
            if (!ui->is_busy && ps->pending_drop[0] == '\0') {
                snprintf(ps->pending_drop, sizeof(ps->pending_drop), "%s", ev.drop.file);
            }
            SDL_free(ev.drop.file);
        }
    }
    render_setup_frame_present(ps->ren, ps->tex640, ps->fb640, ui, cfg);
}

/* Modal setup & media import wizard: returns 0 on SDL_QUIT, 1 on Launch, 2 on Cancel */
static int run_setup_wizard_modal(SDL_Renderer *ren, SDL_Texture *tex640, uint32_t *fb640,
                                  HG_Config *cfg, bool can_cancel, const char *auto_drop_path,
                                  bool *out_dirty_reload) {
    static HG_SetupUI sui;
    HG_SetupPumpState pstate;
    memset(&pstate, 0, sizeof(pstate));
    pstate.ren    = ren;
    pstate.tex640 = tex640;
    pstate.fb640  = fb640;
    hg_setup_ui_init(&sui, cfg, can_cancel);
    sui.pump_cb   = setup_modal_pump_cb;
    sui.pump_user = &pstate;
    if (auto_drop_path && auto_drop_path[0]) {
        hg_setup_ui_import_path(&sui, cfg, auto_drop_path);
    }

    SDL_ShowCursor(SDL_ENABLE);
    int ret = 0;
    int mx = 320, my = 256;
    bool modal_run = !pstate.quit_requested;
#if defined(HG_PLATFORM_ANDROID)
    int wait_surface_frames = 0;
#endif

    while (modal_run) {
#if defined(HG_PLATFORM_ANDROID)
        {
            int apct = 0;
            char amsg[192];
            while (hg_android_poll_import_progress(&apct, amsg, sizeof(amsg))) {
                sui.is_staging = (apct > 0 && apct < 100);
                hg_setup_ui_push_log(&sui, cfg, apct, amsg);
            }
            if (!sui.is_busy) {
                if (hg_android_has_surface() || wait_surface_frames >= 25) {
                    char staged_dir[512];
                    if (hg_android_poll_import_staged(staged_dir, sizeof(staged_dir))) {
                        wait_surface_frames = 0;
                        render_setup_frame_present(ren, tex640, fb640, &sui, cfg);
                        hg_setup_ui_import_path(&sui, cfg, staged_dir);
                    }
                } else {
                    wait_surface_frames++;
                }
            }
        }
#endif
        if (!sui.is_busy && pstate.pending_drop[0] != '\0') {
            char tmp_drop[512];
            snprintf(tmp_drop, sizeof(tmp_drop), "%s", pstate.pending_drop);
            pstate.pending_drop[0] = '\0';
            hg_setup_ui_import_path(&sui, cfg, tmp_drop);
        }
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                ret = 0;
                modal_run = false;
                break;
            }
            if (ev.type == SDL_MOUSEMOTION) {
                map_mouse_to_640x512(ren, cfg->aspect_full, ev.motion.x, ev.motion.y, &mx, &my);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP) {
                map_mouse_to_640x512(ren, cfg->aspect_full, ev.button.x, ev.button.y, &mx, &my);
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                SDL_Event kev;
                memset(&kev, 0, sizeof(kev));
                kev.type = SDL_KEYDOWN;
                if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) kev.key.keysym.sym = SDLK_UP;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) kev.key.keysym.sym = SDLK_DOWN;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A) kev.key.keysym.sym = SDLK_RETURN;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B) kev.key.keysym.sym = SDLK_BACKSPACE;
                else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_START) kev.key.keysym.sym = SDLK_ESCAPE;
                if (kev.key.keysym.sym != 0) {
                    int sact = hg_setup_ui_handle_event(&sui, cfg, &kev, mx, my);
                    if (sact == HG_SETUP_ACT_LAUNCH) { ret = 1; modal_run = false; break; }
                    if (sact == HG_SETUP_ACT_CANCEL) { ret = 2; modal_run = false; break; }
                }
                continue;
            }
            int sact = hg_setup_ui_handle_event(&sui, cfg, &ev, mx, my);
            if (sact == HG_SETUP_ACT_LAUNCH) { ret = 1; modal_run = false; break; }
            if (sact == HG_SETUP_ACT_CANCEL) { ret = 2; modal_run = false; break; }
            if (pstate.quit_requested) { ret = 0; modal_run = false; break; }
        }
        if (!modal_run) break;

        render_setup_frame_present(ren, tex640, fb640, &sui, cfg);
        SDL_Delay(16);
    }

    if (ret == 1) {
        sui.last_pump_ms = 0;
        hg_setup_ui_push_log(&sui, cfg, 99, "Loading Hired Guns 3D world, audio banks & asset hash...");
    }
    sui.pump_cb   = NULL;
    sui.pump_user = NULL;
    SDL_ShowCursor(SDL_DISABLE);
    if (out_dirty_reload) *out_dirty_reload = sui.dirty_reload;
    return ret;
}

/* Valid campaign/training/action map IDs present on CD32 */
static const int k_valid_maps[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 15, 17, 18, 19, 20, 21,
    23, 25, 26, 27, 28, 29, 30, 31, 33, 34, 35, 37, 38, 39, 40, 41, 42,
    43, 44, 45, 46, 47
};
static const int k_num_valid_maps = (int)(sizeof(k_valid_maps) / sizeof(k_valid_maps[0]));

int main(int argc, char **argv) {
    static HG_Config cfg;
    hg_tables_init();
    hg_config_init_defaults(&cfg);

    bool run_selftest = false;
    int  initial_scene = 7; /* Launch into authentic CD32/OCS Intro -> Front-End Main Menu */
    int  map_list_idx  = 0; /* Map 01 by default */
    char import_src_path[512] = "";
    char dump_setup_dir[512]  = "";

    bool explicit_profile = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            run_selftest = true;
        } else if (strcmp(argv[i], "--headless") == 0) {
            cfg.headless = true;
        } else if (strcmp(argv[i], "--dump-png") == 0 && i + 1 < argc) {
            snprintf(cfg.dump_png_path, sizeof(cfg.dump_png_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--dump-setup-png") == 0 && i + 1 < argc) {
            snprintf(dump_setup_dir, sizeof(dump_setup_dir), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--import") == 0 && i + 1 < argc) {
            snprintf(import_src_path, sizeof(import_src_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc) {
            initial_scene = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            int m = atoi(argv[++i]);
            for (int k = 0; k < k_num_valid_maps; k++) {
                if (k_valid_maps[k] == m) { map_list_idx = k; break; }
            }
        } else if (strcmp(argv[i], "--assets") == 0 && i + 1 < argc) {
            snprintf(cfg.assets_root, sizeof(cfg.assets_root), "%s", argv[++i]);
            snprintf(cfg.whdload_root, sizeof(cfg.whdload_root), "%s", cfg.assets_root);
        } else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
            const char *p = argv[++i];
            explicit_profile = true;
            if (strcmp(p, "ocs") == 0) cfg.profile = HG_PROFILE_OCS_ECS;
            else if (strcmp(p, "enhanced") == 0) cfg.profile = HG_PROFILE_ENHANCED;
            else cfg.profile = HG_PROFILE_AGA_CD32;
        }
    }
    if (!explicit_profile && import_src_path[0] == '\0') {
        HG_Profile detected_disk_prof = cfg.profile;
        if (hg_importer_has_valid_assets(cfg.assets_root, &detected_disk_prof)) {
            cfg.profile = detected_disk_prof;
            snprintf(cfg.whdload_root, sizeof(cfg.whdload_root), "%s", cfg.assets_root);
        }
    }

    if (dump_setup_dir[0] != '\0') {
        if (!hg_setup_render_clean_store_assets(dump_setup_dir)) {
            fprintf(stderr, "Failed to render clean store visuals into %s\n", dump_setup_dir);
            return 1;
        }
        printf("[PASS] Rendered clean-room store visuals in %s\n", dump_setup_dir);
        if (import_src_path[0] == '\0' && !run_selftest && cfg.dump_png_path[0] == '\0') {
            return 0;
        }
    }

    if (import_src_path[0] != '\0') {
        const char *plist[1] = { import_src_path };
        HG_ImportResult rep;
        memset(&rep, 0, sizeof(rep));
        if (!hg_importer_import_paths(plist, 1, cfg.assets_root, cli_import_progress_cb, NULL, &rep) || !rep.success) {
            fprintf(stderr, "Failed to import media from %s: %s\n", import_src_path, rep.status_msg);
            return 1;
        }
        cfg.profile = (HG_Profile)rep.detected_profile;
        snprintf(cfg.whdload_root, sizeof(cfg.whdload_root), "%s", cfg.assets_root);
        printf("[PASS] Imported %d files (%d maps) -> %s [%s]\n",
               rep.files_imported, rep.maps_count,
               cfg.assets_root, (cfg.profile == HG_PROFILE_OCS_ECS) ? "OCS/ECS" : "AGA/CD32");
    }

    static HG_DemoAssets assets;
    memset(&assets, 0, sizeof(assets));
    static HG_MapWorld world;
    memset(&world, 0, sizeof(world));
    static HG_ScrollyState scrolly;
    memset(&scrolly, 0, sizeof(scrolly));
    int squad_ids[4] = {1, 2, 6, 7};
    int squad_count  = 4;
    uint8_t *sq_figs[4] = {NULL, NULL, NULL, NULL};
    size_t   sq_sz[4]   = {0, 0, 0, 0};
    bool     assets_loaded = false;

    if (run_selftest || cfg.headless || cfg.dump_png_path[0] != '\0') {
        if (run_selftest) {
            int errs = hg_assets_run_selftest(&cfg);
            if (errs != 0) return 1;
        }
        if (!load_demo_assets(&cfg, &assets)) {
            fprintf(stderr, "Failed to load demo assets from %s\n", cfg.assets_root);
            return 1;
        }
        gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
        if (!hg_map_load(&cfg, &world, k_valid_maps[map_list_idx],
                         assets.misc_gfx, assets.misc_gfx_sz,
                         sq_figs, sq_sz,
                         assets.characters_dat, assets.characters_sz,
                         squad_ids)) {
            fprintf(stderr, "Failed to load 3D Map %02d\n", k_valid_maps[map_list_idx]);
            free_demo_assets(&assets);
            return 1;
        }
        hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
        hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
        assets_loaded = true;

        hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                        world.players[2].name, world.players[3].name);
        hg_combat_push_party_mesg(&world, 4, &scrolly);
        for (int t = 0; t < 160; t++) {
            hg_scrolly_tick(&scrolly, &assets.game_font);
        }
    }

    /* If --dump-png was specified, render verification PNGs including REAL 3D Map 01 & Map 02! */
    if (cfg.dump_png_path[0] != '\0') {
        uint32_t *buf_game  = (uint32_t *)malloc(320 * 256 * sizeof(uint32_t));
        uint32_t *buf_game2 = (uint32_t *)malloc(320 * 256 * sizeof(uint32_t));
        uint32_t *buf_stat  = (uint32_t *)malloc(640 * 442 * sizeof(uint32_t));
        uint32_t *buf_wmap  = (uint32_t *)malloc(640 * 424 * sizeof(uint32_t));
        uint32_t *buf_chsl  = (uint32_t *)malloc(640 * 436 * sizeof(uint32_t));
        uint32_t *buf_menu  = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));

        /* Render Map 01 with all 4 players in live 3D view first, then switch P3 to DTS Auto-Map and P4 to Stats! */
        hg_map_render_frame(&world, assets.game_fast, assets.game_fast_sz,
                            assets.items_gfx, assets.items_gfx_sz,
                            &assets.game_font, assets.phrasebook, &scrolly, 0, buf_game);

        /* Step Player 0 forward & turn, switch P1 to Exit, P2 to Store, P3 to DTS, P4 to Stats (Pilot class 13) */
        world.is_action_game = true;
        world.action_time_ticks = 45 * 600;
        world.at_trip1 = 4;
        world.at_trip2 = 5;
        world.at_trip1_rot = 0;
        world.at_trip2_rot = 0;
        world.map_base[143] = 45;
        world.players[0].window_type = 7;
        hg_map_player_action(&world, 1, HG_ACT_STORE_WIN, &scrolly);
        hg_map_player_action(&world, 2, HG_ACT_VDU_WIN, &scrolly);
        hg_map_player_action(&world, 3, HG_ACT_STATS_WIN, &scrolly);
        world.players[3].char_class = 13; /* Verify Pilot class (PHRASE 261) renders cleanly without CTRL-Q bug */
        hg_map_render_frame(&world, assets.game_fast, assets.game_fast_sz,
                            assets.items_gfx, assets.items_gfx_sz,
                            &assets.game_font, assets.phrasebook, &scrolly, 12, buf_game2);

        /* Reset all 4 players back to 3D View if launching interactive window */
        world.is_action_game = false;
        for (int p = 0; p < 4; p++) world.players[p].window_type = 0;

        render_scene_static_briefing(&assets, 1, buf_stat);
        {
            const uint8_t *l12 = assets.locations_dat + 12 * 542;
            int cx = (int)hg_be16(l12 + 0) & ~1, cy = (int)hg_be16(l12 + 2) & ~1;
            int camx = cx - 136, camy = cy - 80;
            if (camx < 16) camx = 16; else if (camx > 208) camx = 208;
            if (camy < 0)  camy = 0;  else if (camy > 224) camy = 224;
            uint8_t dump_comp[32];
            memset(dump_comp, 0, sizeof(dump_comp));
            dump_comp[12] = 0xFFU;
            refresh_worldmap_markers(&assets, dump_comp);
            render_scene_worldmap(&assets, camx, camy, cx, cy, 12, 12, dump_comp, -1, 0, buf_wmap);
        }
        render_scene_chselect(&assets, 142, squad_ids, 3, 3, NULL, buf_chsl);
        render_scene_frontend_menu(&assets, 0, buf_menu);

        uint32_t *buf_set = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
        uint32_t *buf_dth = (uint32_t *)malloc(640 * 424 * sizeof(uint32_t));
        uint32_t *buf_end0= (uint32_t *)malloc(640 * 424 * sizeof(uint32_t));
        uint32_t *buf_end1= (uint32_t *)malloc(640 * 424 * sizeof(uint32_t));
        uint32_t *buf_trn = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
        uint32_t *buf_lrg = (uint32_t *)malloc(640 * 512 * sizeof(uint32_t));
        uint32_t *buf_net = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
        hg_audio_init(true);
        HG_SettingsUI dump_set;
        hg_settings_init(&dump_set, &cfg);
        dump_set.net_active  = true;
        dump_set.net_is_host = false;
        hg_settings_open(&dump_set, 0, HG_OPT_MAIN, false, true, 0);
        dump_set.selected_row = 8;
        const uint8_t *dump_fill_dat = NULL;
        size_t dump_fill_sz = 0;
        resolve_fill_backdrop(&assets, &dump_fill_dat, &dump_fill_sz);
        hg_settings_render(&dump_set, &cfg, dump_fill_dat, dump_fill_sz,
                           &assets.lace_fontb, &assets.static_font, assets.phrasebook, buf_set);
        render_scene_death_sequence(&assets, buf_dth);
        render_scene_end_sequence(&assets, 0, buf_end0);
        render_scene_end_sequence(&assets, 3, buf_end1);
        render_scene_frontend_menu_ex(&assets, 1, 4, buf_trn);
        /* Render Large Viewport PNG with Player 0 in live 3D view and single crisp Short Action countdown timer (no lores duplicate!) */
        for (int y = 0; y < 103; y++) {
            memcpy(buf_game2 + y * 320, buf_game + y * 320, 160 * sizeof(uint32_t));
        }
        world.is_action_game = true;
        render_game_large_viewport(NULL, false, &world, NULL, NULL, buf_game2, buf_lrg);
        /* Now draw the lores Short Action countdown timer onto buf_game2 for normal 4-view PNG 0b */
        hg_map_render_action_timer_lores(&world, buf_game2);
        world.is_action_game = false;
        {
            HG_NetState dump_net;
            hg_net_init(&dump_net);
            dump_net.game_mode = 1; /* Show Short Action Map selector to verify localized map name */
            HG_Language prev_l = cfg.language;
            cfg.language = HG_LANG_TURKISH;
            const uint8_t *dump_net_fill = NULL;
            size_t dump_net_fill_sz = 0;
            resolve_fill_backdrop(&assets, &dump_net_fill, &dump_net_fill_sz);
            hg_net_gui_render(&dump_net, &cfg, dump_net_fill, dump_net_fill_sz,
                              &assets.lace_fontb, &assets.worldmap_font, assets.phrasebook, buf_net);
            cfg.language = prev_l;
            hg_net_shutdown(&dump_net);
        }

        /* Also dump Turkish (Turkce) language verification PNGs for Options, Main Menu, Scrolly & Briefing! */
        uint32_t *buf_tur_chsl = (uint32_t *)malloc(640 * 436 * sizeof(uint32_t));
        uint32_t *buf_tur_stat = (uint32_t *)malloc(640 * 442 * sizeof(uint32_t));
        uint32_t *buf_tur_menu = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
        uint32_t *buf_tur_game = (uint32_t *)malloc(320 * 256 * sizeof(uint32_t));
        HG_Language prev_lang = cfg.language;
        cfg.language = HG_LANG_TURKISH;
        apply_language_assets(&cfg, &assets, &world);
        render_scene_chselect(&assets, 142 + 160, squad_ids, 2, 1, NULL, buf_tur_chsl);
        render_scene_static_briefing(&assets, 8, buf_tur_stat); /* Loc 8 = Static09.pic (OCS/ECS HAM6!) */
        render_scene_frontend_menu_ex(&assets, 0, 2, buf_tur_menu); /* Main Menu in Turkish ("Cevrimici cok oyunculu") */
        {
            HG_ScrollyState tur_scr;
            memset(&tur_scr, 0, sizeof(tur_scr));
            tur_scr.lang = (int)HG_LANG_TURKISH;
            hg_scrolly_init(&tur_scr, world.players[0].name, world.players[1].name,
                            world.players[2].name, world.players[3].name);
            push_map_welcome_msg(&world, &tur_scr);
            for (int t = 0; t < 240; t++) hg_scrolly_tick(&tur_scr, &assets.game_font);
            /* Set an outlined monster right in front of P0 so we can visually verify monster shield outline! */
            uint32_t orig_c1 = hg_map_get_cell1(&world, world.players[0].cell_idx - 1038);
            hg_map_set_cell1(&world, world.players[0].cell_idx - 1038, (1U << 10) | (8U << 11) | (1U << 24));
            world.players[0].window_type = 0;
            hg_map_render_frame(&world, assets.game_fast, assets.game_fast_sz,
                                assets.items_gfx, assets.items_gfx_sz,
                                &assets.game_font, assets.phrasebook, &tur_scr, 16, buf_tur_game);
            hg_map_set_cell1(&world, world.players[0].cell_idx - 1038, orig_c1);
        }
        cfg.language = prev_lang;
        apply_language_assets(&cfg, &assets, &world);

        char p0[560], p0b[560], p1[560], p2[560], p3[560], p4[560], p5[560], p6[560], p7[560], p8[560], p9[560], p10[560], p11[560], p12[560], p13[560], p14[560], p15[560], p16[560];
        snprintf(p0,  sizeof(p0),  "%s_0_map01_4views3d.png",  cfg.dump_png_path);
        snprintf(p0b, sizeof(p0b), "%s_0b_map01_hud_live.png", cfg.dump_png_path);
        snprintf(p1,  sizeof(p1),  "%s_1_static_briefing.png", cfg.dump_png_path);
        snprintf(p2,  sizeof(p2),  "%s_2_worldmap_aga.png",    cfg.dump_png_path);
        snprintf(p3,  sizeof(p3),  "%s_3_chselect_aga.png",    cfg.dump_png_path);
        snprintf(p4,  sizeof(p4),  "%s_4_frontend_menu.png",   cfg.dump_png_path);
        snprintf(p5,  sizeof(p5),  "%s_5_settings_ui.png",     cfg.dump_png_path);
        snprintf(p6,  sizeof(p6),  "%s_6_death_seq.png",       cfg.dump_png_path);
        snprintf(p7,  sizeof(p7),  "%s_7_end_mushroom.png",    cfg.dump_png_path);
        snprintf(p8,  sizeof(p8),  "%s_8_end_epilogue.png",    cfg.dump_png_path);
        snprintf(p9,  sizeof(p9),  "%s_9_front_training.png",  cfg.dump_png_path);
        snprintf(p10, sizeof(p10), "%s_10_large_viewport.png", cfg.dump_png_path);
        snprintf(p11, sizeof(p11), "%s_11_online_mp_gui.png",  cfg.dump_png_path);
        snprintf(p12, sizeof(p12), "%s_12_turkish_chselect.png",cfg.dump_png_path);
        snprintf(p13, sizeof(p13), "%s_13_turkish_briefing.png",cfg.dump_png_path);
        snprintf(p14, sizeof(p14), "%s_14_turkish_gametype.png",cfg.dump_png_path);
        snprintf(p15, sizeof(p15), "%s_15_turkish_scrolly_monster.png",cfg.dump_png_path);
        snprintf(p16, sizeof(p16), "%s_16_intro_screen.png",   cfg.dump_png_path);

        uint32_t *buf_intr = (uint32_t *)malloc(640 * 400 * sizeof(uint32_t));
        if (buf_intr) {
            int saved_fp = assets.intro.fade_pos, saved_fs = assets.intro.fade_state;
            assets.intro.fade_pos = 32; assets.intro.fade_state = 0;
            hg_intro_render(&assets.intro, buf_intr);
            assets.intro.fade_pos = saved_fp; assets.intro.fade_state = saved_fs;
            hg_write_png_argb(p16, buf_intr, 640, 400);
            free(buf_intr);
        }

        hg_write_png_argb(p0,  buf_game,  320, 256);
        hg_write_png_argb(p0b, buf_game2, 320, 256);
        hg_write_png_argb(p1,  buf_stat,  640, 442);
        hg_write_png_argb(p2,  buf_wmap,  640, 424);
        hg_write_png_argb(p3,  buf_chsl,  640, 436);
        hg_write_png_argb(p4,  buf_menu,  640, 420);
        hg_write_png_argb(p5,  buf_set,   640, 420);
        hg_write_png_argb(p6,  buf_dth,   640, 424);
        hg_write_png_argb(p7,  buf_end0,  640, 424);
        hg_write_png_argb(p8,  buf_end1,  640, 424);
        hg_write_png_argb(p9,  buf_trn,   640, 420);
        hg_write_png_argb(p10, buf_lrg,   640, 512);
        hg_write_png_argb(p11, buf_net,   640, 420);
        hg_write_png_argb(p12, buf_tur_chsl, 640, 436);
        hg_write_png_argb(p13, buf_tur_stat, 640, 442);
        hg_write_png_argb(p14, buf_tur_menu, 640, 420);
        hg_write_png_argb(p15, buf_tur_game, 320, 256);

        printf("[PASS] Dumped 17 verification PNGs:\n  - %s\n  - %s\n  - %s\n  - %s\n",
               p10, p11, p14, p15);

        free(buf_tur_game);
        free(buf_tur_menu);

        free(buf_tur_stat);
        free(buf_tur_chsl);
        free(buf_net);
        free(buf_lrg);
        free(buf_trn);
        free(buf_end1);
        free(buf_end0);
        free(buf_dth);
        free(buf_set);
        free(buf_game);
        free(buf_game2);
        free(buf_stat);
        free(buf_wmap);
        free(buf_chsl);
        free(buf_menu);

        if (cfg.headless) {
            hg_map_free(&world);
            free_demo_assets(&assets);
            return 0;
        }
    }

    if (cfg.headless) {
        hg_map_free(&world);
        free_demo_assets(&assets);
        return 0;
    }

    /* Interactive SDL2 X11 Window Mode */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        hg_map_free(&world);
        free_demo_assets(&assets);
        return 1;
    }

    SDL_Window *win = SDL_CreateWindow(
        "HG Engine",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        640 * cfg.window_scale, 512 * cfg.window_scale,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );
    if (!win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        hg_map_free(&world);
        free_demo_assets(&assets);
        return 1;
    }

#if !defined(HG_PLATFORM_ANDROID)
    {
        SDL_Surface *icon_surf = SDL_CreateRGBSurfaceFrom(
            (void *)k_hg_icon_argb, HG_ICON_WIDTH, HG_ICON_HEIGHT, 32, HG_ICON_WIDTH * 4,
            0x00FF0000U, 0x0000FF00U, 0x000000FFU, 0xFF000000U);
        if (icon_surf) {
            SDL_SetWindowIcon(win, icon_surf);
            SDL_FreeSurface(icon_surf);
        }
    }
#endif

    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) {
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    }
    bool has_hw_vsync = false;
    {
        SDL_RendererInfo rinfo;
        if (SDL_GetRendererInfo(ren, &rinfo) == 0 && (rinfo.flags & SDL_RENDERER_PRESENTVSYNC) != 0) {
            has_hw_vsync = true;
        }
    }
    apply_aspect_ratio(ren, cfg.aspect_full);
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    SDL_ShowCursor(SDL_DISABLE); /* Use authentic Amiga Hired Guns hardware mouse sprites! */

    SDL_GameController *pads[4] = {NULL, NULL, NULL, NULL};
    int num_gamepads = 0;
    for (int i = 0; i < SDL_NumJoysticks() && num_gamepads < 4; i++) {
        if (SDL_IsGameController(i)) {
            pads[num_gamepads] = SDL_GameControllerOpen(i);
            if (pads[num_gamepads]) num_gamepads++;
        }
    }

    SDL_Texture *tex_game = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 256);
    SDL_Texture *tex_game_large = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 512);
    SDL_Texture *tex_stat = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 442);
    SDL_Texture *tex_wmap = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 424);
    SDL_Texture *tex_chsl = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 436);
    SDL_Texture *tex_menu = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 420);
    SDL_Texture *tex_intr = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 400);

    uint32_t *fb_game = (uint32_t *)malloc(320 * 256 * sizeof(uint32_t));
    uint32_t *fb_game_large = (uint32_t *)malloc(640 * 512 * sizeof(uint32_t));
    uint32_t *fb_stat = (uint32_t *)malloc(640 * 442 * sizeof(uint32_t));
    uint32_t *fb_wmap = (uint32_t *)malloc(640 * 424 * sizeof(uint32_t));
    uint32_t *fb_chsl = (uint32_t *)malloc(640 * 436 * sizeof(uint32_t));
    uint32_t *fb_menu = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
    uint32_t *fb_intr = (uint32_t *)malloc(640 * 400 * sizeof(uint32_t));

    /* Initialize Paula 4-Channel SFX + OctaMED MMD0 Music Engine */
    hg_audio_init(cfg.headless);

    static HG_SettingsUI settings;
    hg_settings_init(&settings, &cfg);
#if !defined(HG_PLATFORM_ANDROID)
    if (cfg.fullscreen) {
        SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
#endif

    static HG_NetState net;
    hg_net_init(&net);
    bool early_quit = false;

    if (!assets_loaded) {
        while (!load_demo_assets(&cfg, &assets)) {
            bool dummy_dirty = false;
            int mres = run_setup_wizard_modal(ren, tex_game_large, fb_game_large, &cfg, false, NULL, &dummy_dirty);
            if (mres == 0) {
                early_quit = true;
                break;
            }
        }
        if (!early_quit) {
            gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
            if (!hg_map_load(&cfg, &world, k_valid_maps[map_list_idx],
                             assets.misc_gfx, assets.misc_gfx_sz,
                             sq_figs, sq_sz,
                             assets.characters_dat, assets.characters_sz,
                             squad_ids)) {
                early_quit = true;
            } else {
                hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                assets_loaded = true;
            }
        }
    }

    if (early_quit) {
        goto cleanup_sdl;
    }

    hg_audio_set_banks(assets.game_chip, assets.game_chip_sz,
                       assets.game_fast, assets.game_fast_sz,
                       assets.extra_sfx, assets.extra_sfx_sz);
    hg_net_set_asset_hash(&net, hg_assets_compute_hash(&cfg));
    scrolly.lang = (int)cfg.language;
    apply_language_assets(&cfg, &assets, &world);
    hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                    world.players[2].name, world.players[3].name);
    if (initial_scene == 7 && !assets.intro.loaded) {
        initial_scene = 4;
    }
    apply_aspect_ratio(ren, cfg.aspect_full);
    SDL_StartTextInput();

    HG_LargeViewAnim lv_anim;
    memset(&lv_anim, 0, sizeof(lv_anim));
    static const int k_mp_act_maps[17] = { 23, 25, 26, 27, 28, 29, 30, 31, 33, 34, 35, 37, 38, 39, 40, 41, 42 };

    int scene           = initial_scene;
    int prev_scene      = -1;
    int prev_locn       = -1;
    int tick            = 0;
    /* Campaign starts at Drop Zone (Location 12, WorldMap.s:118-133) with completed_locns[12] = 0xFF */
    int wm_locn         = 12;
    int wm_last_locn    = 12;
    int wm_prompt_locn  = -1;
    int locn_idx        = 12;
    world.completed_locns[12] = 0xFFU;
    refresh_worldmap_markers(&assets, world.completed_locns);
    int wm_cur_x        = (assets.locations_dat ? (int)hg_be16(assets.locations_dat + 12 * 542 + 0) : 30) & ~1;
    int wm_cur_y        = (assets.locations_dat ? (int)hg_be16(assets.locations_dat + 12 * 542 + 2) : 66) & ~1;
    int wm_cam_x        = wm_cur_x - 136;
    int wm_cam_y        = wm_cur_y - 80;
    if (wm_cam_x < 16) wm_cam_x = 16; else if (wm_cam_x > 208) wm_cam_x = 208;
    if (wm_cam_y < 0)  wm_cam_y = 0;  else if (wm_cam_y > 224) wm_cam_y = 224;
    int chselect_x      = 142; /* Smooth pixel scroll X in [142..1902], 160 px per mercenary */
    int chselect_direct = 0;   /* Remaining horizontal slide delta (steps +-4 px per 50Hz tick!) */
    int front_submenu   = 0;   /* 0=Main, 1=Training Maps, 2..5=Action Maps, 6=Game Type, 7=Player Count */
    int menu_choice     = 0;
    int menu_wipe_y     = 0;   /* >0: active scan_rock Copper gradient wipe Y position (46..408) */
    int menu_wipe_sm    = -1;  /* Pending front_submenu to reveal under Copper wipe */
    int menu_wipe_ch    = 0;   /* Pending menu_choice to reveal under Copper wipe */
    int fade_alpha      = 0;   /* 0..255 screen fade overlay alpha */
    int fade_dir        = 0;   /* 0=none, 1=fading out to fade_target_scene, -1=fading in */
    int fade_target     = -1;  /* Pending scene to activate at peak of fade-out */
    SDL_Texture *last_drawn_tex = tex_menu;
    int          last_drawn_h   = 420;
    int num_players     = 1;   /* 1..4 human players */
    int pending_gtype   = 1;   /* 0=Training, 1=Campaign, 2=Short Action */
    int pending_act_map = 0;   /* >0: direct Action Map number (23..42) to launch after Character Select */
    int outro_char      = 0;   /* 0..23 slide index in EndSequence (even=HAM6 Mushroom, odd=Epilogue story) */
    int outro_timer     = 0;   /* 50Hz countdown for EndSequence auto-advance (250 even / 1000 odd) */
    int mouse_x         = 320; /* Live logical 640x512 cursor position */
    int mouse_y         = 256;
    bool running        = true;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    push_map_welcome_msg(&world, &scrolly);
    sync_scene_audio(scene, locn_idx, &assets, &world);
    prev_scene = scene;
    prev_locn  = locn_idx;

    #define START_MENU_WIPE(new_sm, new_ch) do { \
        menu_wipe_y  = 46; \
        menu_wipe_sm = (new_sm); \
        menu_wipe_ch = (new_ch); \
    } while (0)

    #define START_SCENE_FADE(new_sc) do { \
        if (fade_dir == 0 && scene != (new_sc)) { \
            fade_dir    = 1; \
            fade_target = (new_sc); \
        } else { \
            if ((new_sc) == 3) { chselect_x = 142; chselect_direct = 0; squad_count = 0; } \
            scene = (new_sc); \
        } \
    } while (0)

    #define DISPATCH_PLAYER_ACTION(p_idx, act_code) do { \
        hg_map_player_action(&world, (p_idx), (act_code), &scrolly); \
        if (net.active) hg_net_send_game_action(&net, (p_idx), (act_code)); \
    } while (0)

    #define OPEN_SETTINGS_MENU(sc, pg, ld_only) do { \
        if ((sc) == 0 && !net.active) { \
            hg_audio_stop_all_sfx(); \
            world.on_a_lift   = false; \
            world.was_on_lift = false; \
        } \
        settings.net_active  = net.active; \
        settings.net_is_host = net.is_host; \
        settings.is_training = ((sc) == 0 && world.is_training_game); \
        int _open_pg = (((net.active && !net.is_host) || settings.is_training) && (pg) == HG_OPT_SAVELOAD) ? HG_OPT_MAIN : (pg); \
        hg_settings_open(&settings, (sc), _open_pg, (ld_only), world.is_campaign_game, num_gamepads); \
    } while (0)

    #define STOP_INGAME_SOUNDS() do { \
        hg_audio_stop_all_sfx(); \
        hg_audio_stop_ambient(); \
        world.on_a_lift   = false; \
        world.was_on_lift = false; \
    } while (0)

    #define RESET_WORLD_FOR_NEW_GAME() do { \
        world.is_campaign_game = false; \
        world.is_action_game   = false; \
        world.is_training_game = false; \
        world.all_dead         = false; \
        world.mission_complete = false; \
        world.leader1          = 0; \
        for (int _rp = 0; _rp < 4; _rp++) { \
            world.players[_rp].dead        = false; \
            world.players[_rp].fitness     = 65535; \
            world.players[_rp].window_type = 0; \
            world.players[_rp].in_team     = 0; \
        } \
        hg_net_reset_prediction(&net); \
    } while (0)

    #define APPLY_CAMPAIGN_CARRYOVER(saved_pl_arr, npl) do { \
        /* Exact WorldMap.s:112, 1327-1376 (remove_keys) & Main.s:5122-5144: carry over surviving stats & inventory, strip keys 71..76! */ \
        world.leader1 = 0; \
        int _max_cp = ((npl) == 3) ? 3 : 4; \
        for (int _cp = 0; _cp < 4; _cp++) { \
            world.players[_cp].in_team = 0; \
        } \
        for (int _cp = 0; _cp < _max_cp; _cp++) { \
            HG_PlayerState *_dst_p = &world.players[_cp]; \
            const HG_PlayerState *_src_p = &(saved_pl_arr)[_cp]; \
            _dst_p->physique   = (_src_p->physique > _src_p->spell_weights) ? (uint16_t)(_src_p->physique - _src_p->spell_weights) : _src_p->physique; \
            _dst_p->agility    = _src_p->agility; \
            _dst_p->experience = _src_p->experience; \
            if (_src_p->dead) { \
                hg_map_place_player_head_in_map(&world, _cp, false); \
                _dst_p->dead = true; _dst_p->fitness = 0; _dst_p->window_type = 5; _dst_p->in_team = 0; \
            } else { \
                _dst_p->fitness = 65535; \
            } \
            if (_src_p->using_item >= 71 && _src_p->using_item <= 76) { \
                _dst_p->using_item = 0; _dst_p->using_damage = 0; _dst_p->using_ammo = 0; _dst_p->using_outlined = 0; \
            } else { \
                _dst_p->using_item = _src_p->using_item; _dst_p->using_damage = _src_p->using_damage; \
                _dst_p->using_ammo = _src_p->using_ammo; _dst_p->using_outlined = 0; \
            } \
            memset(_dst_p->store_items, 0, 30); memset(_dst_p->store_damage, 0, 30); \
            memset(_dst_p->store_ammo, 0, 30);  memset(_dst_p->store_outlined, 0, 30); \
            int _dslot = 0; \
            for (int _s = 0; _s < 30; _s++) { \
                uint8_t _sid = _src_p->store_items[_s]; \
                if (_sid != 0 && !(_sid >= 71 && _sid <= 76)) { \
                    _dst_p->store_items[_dslot]  = _sid; \
                    _dst_p->store_damage[_dslot] = _src_p->store_damage[_s]; \
                    _dst_p->store_ammo[_dslot]   = _src_p->store_ammo[_s]; \
                    _dslot++; \
                } \
            } \
            _dst_p->inven_posn = 0; \
            hg_map_recalc_player_weight(&world, _dst_p); \
        } \
    } while (0)

    #define LAUNCH_BRIEFING_TO_GAME() do { \
        if (!net.active || net.is_host) { \
            STOP_INGAME_SOUNDS(); \
            uint32_t seed = 0x54312142U ^ (uint32_t)SDL_GetTicks(); \
            if (seed == 0) seed = 0x54312142U; \
            if (net.active && net.is_host) { \
                num_players = net.num_players; \
                hg_net_reset_prediction(&net); \
                hg_net_send_wmap_launch(&net, locn_idx, true, seed); \
            } \
            uint8_t mnum = assets.locations_dat[locn_idx * 542 + 526]; \
            if (mnum == 0) mnum = 1; \
            uint8_t saved_comp[32]; memcpy(saved_comp, world.completed_locns, 32); \
            bool carry_cmp = world.is_campaign_game; \
            HG_PlayerState saved_pl[4]; \
            if (carry_cmp) memcpy(saved_pl, world.players, sizeof(saved_pl)); \
            gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz); \
            if (hg_map_load_ex(&cfg, &world, mnum, \
                               assets.misc_gfx, assets.misc_gfx_sz, \
                               sq_figs, sq_sz, \
                               assets.characters_dat, assets.characters_sz, \
                               squad_ids, seed)) { \
                hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz); \
                hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz); \
                hg_map_set_num_players(&world, num_players); \
                if (carry_cmp) { \
                    APPLY_CAMPAIGN_CARRYOVER(saved_pl, num_players); \
                } \
                memcpy(world.completed_locns, saved_comp, 32); \
                world.is_training_game = false; \
                world.is_action_game   = false; \
                world.is_campaign_game = true; \
                for (int k = 0; k < k_num_valid_maps; k++) { \
                    if (k_valid_maps[k] == mnum) { map_list_idx = k; break; } \
                } \
                scrolly.lang = (int)cfg.language; \
                hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name, \
                                world.players[2].name, world.players[3].name); \
                push_map_welcome_msg(&world, &scrolly); \
                if (net.active && net.is_host) { \
                    broadcast_live_world_sync(&net, &world); \
                } \
            } \
            START_SCENE_FADE(0); \
        } \
    } while (0)

    #define EXEC_HOST_DISCONNECT_AUTOSAVE() do { \
        if (net.is_host && scene == 0 && !world.is_training_game) { \
            net.mp_save_slot = 0; \
            save_game_slot_ex(0, true, &world, locn_idx, squad_ids, &scrolly, &settings, &net); \
        } \
    } while (0)

    #define EXEC_QUICK_SAVE() do { \
        if (scene == 0 && !world.is_training_game && (!net.active || net.is_host)) { \
            scrolly.lang = (int)cfg.language; \
            if (net.active) net.mp_save_slot = 0; \
            if (save_game_slot_ex(0, net.active, &world, locn_idx, squad_ids, NULL, &settings, &net)) { \
                static const uint8_t qs_msg[] = "\x01GAME SAVED   "; \
                hg_scrolly_push_msg(&scrolly, qs_msg); \
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 52, 200, 0); \
            } \
        } \
    } while (0)

    #define EXEC_QUICK_LOAD() do { \
        if (scene == 0 && !world.is_training_game && (!net.active || net.is_host)) { \
            scrolly.lang = (int)cfg.language; \
            STOP_INGAME_SOUNDS(); \
            if (load_game_slot_ex(0, net.active, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, NULL, &settings, &net)) { \
                hg_net_reset_prediction(&net); \
                num_players = world.num_players; \
                refresh_worldmap_markers(&assets, world.completed_locns); \
                sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn, \
                                         &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y); \
                for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k; \
                sync_scene_audio(0, locn_idx, &assets, &world); \
                scrolly.lang = (int)cfg.language; \
                static const uint8_t ql_msg[] = "\x01GAME LOADED   "; \
                hg_scrolly_push_msg(&scrolly, ql_msg); \
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 52, 200, 0); \
            } else { \
                sync_scene_audio(0, locn_idx, &assets, &world); \
                static const uint8_t qe_msg[] = "\x01SAVE SLOT 1 IS EMPTY   "; \
                hg_scrolly_push_msg(&scrolly, qe_msg); \
                hg_audio_play_sfx(HG_SFX_BANK_FAST, 3, 1, 52, 360, 0); \
            } \
        } \
    } while (0)

    uint64_t last_ms = SDL_GetTicks64();
    double   accum_ms = 0.0;
    bool     host_sync_urgent = false;

    while (running) {
        /* Poll Online Multiplayer sockets, LAN discovery beacons & state updates */
        int nact = hg_net_poll(&net, scene, settings.open);
        if (nact == HG_NET_ACT_START_CHSEL) {
            STOP_INGAME_SOUNDS();
            RESET_WORLD_FOR_NEW_GAME();
            num_players = net.num_players;
            pending_gtype = (net.game_mode == 1) ? 2 : 1;
            pending_act_map = (net.game_mode == 1) ? k_mp_act_maps[net.action_map_idx % 17] : 0;
            if (pending_act_map == 0) {
                reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                            &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
            }
            chselect_x = 142; chselect_direct = 0; squad_count = 0;
            START_SCENE_FADE(3);
        } else if (nact == HG_NET_ACT_START_LOAD && net.has_incoming_save && net.incoming_save_buf) {
            net.has_incoming_save = false;
            if (net.incoming_save_sz >= sizeof(HG_SaveState)) {
                const HG_SaveState *sv = (const HG_SaveState *)net.incoming_save_buf;
                bool was_ingame = (scene == 0);
                STOP_INGAME_SOUNDS();
                if (apply_loaded_save_state(sv, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, was_ingame ? NULL : &scrolly)) {
                    hg_net_reset_prediction(&net);
                    num_players = world.num_players;
                    refresh_worldmap_markers(&assets, world.completed_locns);
                    sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                             &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                    for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k;
                    if (was_ingame) {
                        sync_scene_audio(0, locn_idx, &assets, &world);
                        scrolly.lang = (int)cfg.language;
                        static const uint8_t ql_cmsg[] = "\x01GAME LOADED   ";
                        hg_scrolly_push_msg(&scrolly, ql_cmsg);
                    } else {
                        START_SCENE_FADE(0);
                    }
                }
            }
        } else if (nact == HG_NET_ACT_GOTO_LOBBY) {
            STOP_INGAME_SOUNDS();
            settings.open = false;
            RESET_WORLD_FOR_NEW_GAME();
            START_SCENE_FADE(8);
        }
        if (net.pending_disconnect_autosave) {
            net.pending_disconnect_autosave = false;
            EXEC_HOST_DISCONNECT_AUTOSAVE();
            net.session_num_players = net.num_players;
            RESET_WORLD_FOR_NEW_GAME();
        }
        if (net.active && !net.is_host) {
            if (net.has_restart_level) {
                net.has_restart_level = false;
                settings.open = false;
                STOP_INGAME_SOUNDS();
                bool was_act = world.is_action_game, was_trn = world.is_training_game, was_cmp = world.is_campaign_game;
                int rmap = (net.restart_map_num > 0) ? net.restart_map_num : world.map_num;
                uint32_t rseed = net.launch_rng_seed ? net.launch_rng_seed : 0x54312142U;
                uint8_t saved_comp[32]; memcpy(saved_comp, world.completed_locns, 32);
                gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                if (hg_map_load_ex(&cfg, &world, rmap, assets.misc_gfx, assets.misc_gfx_sz,
                                   sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, rseed)) {
                    hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                    hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                    hg_map_set_num_players(&world, net.num_players);
                    memcpy(world.completed_locns, saved_comp, 32);
                    world.is_action_game   = was_act;
                    world.is_training_game = was_trn;
                    world.is_campaign_game = was_cmp;
                    hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                    world.players[2].name, world.players[3].name);
                    push_map_welcome_msg(&world, &scrolly);
                    sync_scene_audio(0, locn_idx, &assets, &world);
                }
                scene = 0;
            }
            if (net.has_goto_wmap) {
                net.has_goto_wmap = false;
                settings.open = false;
                STOP_INGAME_SOUNDS();
                memcpy(world.completed_locns, net.goto_wm_completed, 32);
                refresh_worldmap_markers(&assets, world.completed_locns);
                wm_cam_x       = net.sync_wm_cam_x;
                wm_cam_y       = net.sync_wm_cam_y;
                wm_cur_x       = net.sync_wm_cur_x;
                wm_cur_y       = net.sync_wm_cur_y;
                wm_locn        = net.sync_wm_locn;
                wm_last_locn   = net.goto_wm_last_locn;
                locn_idx       = wm_locn;
                wm_prompt_locn = -1;
                START_SCENE_FADE(2);
            }
            if (net.has_chsl_launch) {
                net.has_chsl_launch = false;
                RESET_WORLD_FOR_NEW_GAME();
                num_players = net.num_players;
                int req_sq = (num_players <= 2) ? 4 : num_players;
                for (int i = 0; i < 4; i++) squad_ids[i] = net.slots[i].char_id;
                squad_count = req_sq;
                if (net.launch_act_map > 0) {
                    int amap = net.launch_act_map;
                    uint32_t aseed = net.launch_rng_seed ? net.launch_rng_seed : 0x54312142U;
                    locn_idx = amap - 1;
                    gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                    if (hg_map_load_ex(&cfg, &world, amap, assets.misc_gfx, assets.misc_gfx_sz,
                                       sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, aseed)) {
                        hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                        hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                        hg_map_set_num_players(&world, num_players);
                        world.is_training_game = false;
                        world.is_action_game   = true;
                        world.is_campaign_game = false;
                        for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == amap) { map_list_idx = k; break; }
                        scrolly.lang = (int)cfg.language;
                        hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                        world.players[2].name, world.players[3].name);
                        push_map_welcome_msg(&world, &scrolly);
                    }
                    START_SCENE_FADE(0);
                } else {
                    reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                    START_SCENE_FADE(2);
                }
            }
            if (net.has_wmap_sync && scene == 2) {
                net.has_wmap_sync = false;
                wm_cam_x = net.sync_wm_cam_x;
                wm_cam_y = net.sync_wm_cam_y;
                wm_cur_x = net.sync_wm_cur_x;
                wm_cur_y = net.sync_wm_cur_y;
                wm_locn  = net.sync_wm_locn;
                wm_prompt_locn = net.sync_wm_prompt;
            }
            if (net.has_wmap_launch) {
                net.has_wmap_launch = false;
                wm_last_locn = wm_locn;
                wm_locn      = net.launch_locn_idx;
                locn_idx     = net.launch_locn_idx;
                wm_prompt_locn = -1;
                START_SCENE_FADE(1);
            }
            if (net.has_brief_launch) {
                net.has_brief_launch = false;
                num_players = net.num_players;
                locn_idx = net.launch_locn_idx;
                uint8_t mnum = assets.locations_dat[locn_idx * 542 + 526];
                if (mnum == 0) mnum = 1;
                uint32_t bseed = net.launch_rng_seed ? net.launch_rng_seed : 0x54312142U;
                uint8_t saved_comp[32]; memcpy(saved_comp, world.completed_locns, 32);
                bool carry_cmp = world.is_campaign_game;
                HG_PlayerState saved_pl[4];
                if (carry_cmp) memcpy(saved_pl, world.players, sizeof(saved_pl));
                gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                if (hg_map_load_ex(&cfg, &world, mnum, assets.misc_gfx, assets.misc_gfx_sz,
                                   sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, bseed)) {
                    hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                    hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                    hg_map_set_num_players(&world, num_players);
                    if (carry_cmp) {
                        APPLY_CAMPAIGN_CARRYOVER(saved_pl, num_players);
                    }
                    memcpy(world.completed_locns, saved_comp, 32);
                    world.is_training_game = false;
                    world.is_action_game   = false;
                    world.is_campaign_game = true;
                    for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == mnum) { map_list_idx = k; break; }
                    scrolly.lang = (int)cfg.language;
                    hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                    world.players[2].name, world.players[3].name);
                    push_map_welcome_msg(&world, &scrolly);
                }
                START_SCENE_FADE(0);
            }
            if (net.has_world_sync && (scene == 0 || fade_target == 0) && net.world_sync_buf && net.world_sync_sz >= sizeof(HG_WorldSyncPacket)) {
                net.has_world_sync = false;
                const HG_WorldSyncPacket *ws = (const HG_WorldSyncPacket *)net.world_sync_buf;
                apply_incoming_world_sync(&world, &assets, &net, ws);
            }
        }
        while (net.act_q_head != net.act_q_tail) {
            uint8_t  rp    = net.act_queue[net.act_q_head].player_idx;
            uint8_t  ra    = net.act_queue[net.act_q_head].action;
            uint8_t  fslot = net.act_queue[net.act_q_head].from_slot & 3;
            uint32_t fseq  = net.act_queue[net.act_q_head].seq;
            int16_t  a0    = net.act_queue[net.act_q_head].arg0;
            int16_t  a1    = net.act_queue[net.act_q_head].arg1;
            net.act_q_head = (net.act_q_head + 1) & 127;
            if (rp == 254U || rp == 255U) {
                uint8_t saved_mask = world.mouse_char_mask;
                world.mouse_char_mask = 0x0FU;
                hg_map_handle_click(&world, (int)a0, (int)a1, (rp == 255U), &scrolly);
                world.mouse_char_mask = saved_mask;
                if (net.is_host && fseq != 0) net.host_ack_seq[fslot] = fseq;
                host_sync_urgent = true;
            } else if (rp < 4) {
                hg_map_player_action(&world, rp, ra, &scrolly);
                if (net.is_host && fseq != 0) net.host_ack_seq[fslot] = fseq;
                host_sync_urgent = true;
            }
        }

#if defined(HG_PLATFORM_ANDROID)
        bool touch_ui = true;
#else
        bool touch_ui = hg_settings_has_touch_player(&settings, net.active ? 1 : num_players);
#endif
        bool allow_ingame_saveload = (!net.active || net.is_host) && !world.is_training_game;
        hg_viewport_set_touch_bar(touch_ui && scene == 0 && !settings.open, allow_ingame_saveload, (int)cfg.language);
        bool eff_aspect_full = cfg.aspect_full || (scene == 0 && !settings.open && is_large_viewport_active(&cfg, &world, &net));
        apply_aspect_ratio(ren, eff_aspect_full);

        static bool     s_touch_hold_active     = false;
        static bool     s_touch_hold_fired      = false;
        static uint64_t s_touch_hold_ms         = 0;
        static int      s_touch_hold_kind       = 0;
        static int      s_touch_hold_p          = -1;
        static int      s_touch_hold_sx         = 0;
        static int      s_touch_hold_sy         = 0;
        static int      s_touch_hold_y512       = 0;
        static int      s_touch_inven_anchor_y  = 0;
        static bool     s_touch_inven_dragged   = false;
        static bool     s_touch_gren_slid       = false;
        static int      s_touch_gren_dist       = 3;
        static int      s_top_hold_btn          = HG_TOUCH_TOP_NONE;
        static uint64_t s_top_hold_ms           = 0;
        static int      s_tap_menu_ticks      = 0;
        static bool     s_pad_lt_down[4]    = {false, false, false, false};
        static bool     s_pad_rt_down[4]    = {false, false, false, false};
        static int8_t   s_pad_stick_x[4]    = {0, 0, 0, 0};
        static int8_t   s_pad_stick_y[4]    = {0, 0, 0, 0};
        static int8_t   s_pad_rstick_x[4]   = {0, 0, 0, 0};
        static int8_t   s_pad_rstick_y[4]   = {0, 0, 0, 0};
        static int      s_pad_lx[4]         = {0, 0, 0, 0};
        static int      s_pad_ly[4]         = {0, 0, 0, 0};
        static int      s_pad_rx[4]         = {0, 0, 0, 0};
        static int      s_pad_ry[4]         = {0, 0, 0, 0};
        static int      s_pad_lt[4]         = {0, 0, 0, 0};
        static int      s_pad_rt[4]         = {0, 0, 0, 0};
        static bool     s_gren_aiming[4]    = {false, false, false, false};
        static int      s_gren_aim_char[4]  = {-1, -1, -1, -1};
        static int      s_gren_hud_dist[4]  = {3, 3, 3, 3};
        static bool        s_kb_gren_hold[4]      = {false, false, false, false};
        static SDL_Keycode s_kb_gren_sym[4]       = {0, 0, 0, 0};
        static int         s_kb_gren_char[4]      = {0, 0, 0, 0};
        static int         s_kb_gren_ticks[4]     = {0, 0, 0, 0};
        static bool        s_pad_btn_gren_hold[4] = {false, false, false, false};
        static int         s_pad_btn_gren_btn[4]  = {-1, -1, -1, -1};
        static int         s_pad_btn_gren_char[4] = {0, 0, 0, 0};
        static int         s_pad_btn_gren_tks[4]  = {0, 0, 0, 0};
        static bool     s_rumble_init       = false;
        static int      s_rumble_map_num    = -1;
        static uint16_t s_prev_fit[4]       = {0, 0, 0, 0};
        static bool     s_prev_dead[4]      = {false, false, false, false};
        static uint8_t  s_prev_shake        = 0;
        static uint8_t  s_prev_fire_anim[4] = {0, 0, 0, 0};
        static int8_t   s_prev_fire_dur[4]  = {0, 0, 0, 0};
        static uint64_t s_pad_strong_end[4] = {0, 0, 0, 0};
        static uint64_t s_pad_dmg_cd_end[4] = {0, 0, 0, 0};
        static uint64_t s_pad_fire_next[4]  = {0, 0, 0, 0};
        static bool     s_pad_rumbling[4]   = {false, false, false, false};
#if defined(HG_PLATFORM_ANDROID)
        static bool     s_pointer_is_mouse  = false;
#else
        static bool     s_pointer_is_mouse  = true;
#endif

        if (s_top_hold_btn != HG_TOUCH_TOP_NONE) {
            if (scene != 0 || settings.open || !allow_ingame_saveload) {
                s_top_hold_btn = HG_TOUCH_TOP_NONE;
                hg_viewport_set_touch_bar_hold(HG_TOUCH_TOP_NONE, 0);
            } else {
                uint64_t held_ms = SDL_GetTicks64() - s_top_hold_ms;
                if (held_ms >= 1000ULL) {
                    int done_btn = s_top_hold_btn;
                    s_top_hold_btn = HG_TOUCH_TOP_NONE;
                    hg_viewport_set_touch_bar_hold(HG_TOUCH_TOP_NONE, 0);
                    if (done_btn == HG_TOUCH_TOP_QUICKSAVE)      EXEC_QUICK_SAVE();
                    else if (done_btn == HG_TOUCH_TOP_QUICKLOAD) EXEC_QUICK_LOAD();
                } else {
                    int permille = (int)held_ms;
                    if (permille < 1) permille = 1;
                    hg_viewport_set_touch_bar_hold(s_top_hold_btn, permille);
                }
            }
        } else {
            hg_viewport_set_touch_bar_hold(HG_TOUCH_TOP_NONE, 0);
        }

        if (s_touch_hold_active && s_touch_hold_kind == 20) {
            /* Touch grenade hold-and-slide aiming: holding >= 220ms activates range selection from current finger Y */
            if (s_touch_hold_p < 0 || s_touch_hold_p >= 4 || world.players[s_touch_hold_p].dead ||
                world.players[s_touch_hold_p].window_type != 0 ||
                hg_map_player_facing_button_or_block(&world, s_touch_hold_p, NULL, NULL)) {
                s_touch_hold_active = false;
                s_touch_gren_slid   = false;
            } else {
                if (!s_touch_gren_slid && (SDL_GetTicks64() - s_touch_hold_ms) >= 220ULL) {
                    s_touch_gren_slid = true;
                    int vy_vp = (s_touch_hold_p >= 2) ? 113 : 0;
                    int ly    = s_touch_hold_sy - vy_vp;
                    s_touch_gren_dist = (ly <= 46) ? 3 : ((ly <= 58) ? 2 : ((ly <= 70) ? 1 : 0));
                    world.players[s_touch_hold_p].throw_grenade = (int16_t)s_touch_gren_dist;
                }
                s_gren_hud_dist[s_touch_hold_p] = s_touch_gren_slid ? s_touch_gren_dist : 3;
            }
        } else if (s_touch_hold_active && !s_touch_hold_fired && !s_touch_inven_dragged &&
                   s_touch_hold_kind != HG_TOUCH_ZONE_INVEN && (SDL_GetTicks64() - s_touch_hold_ms) >= 350ULL) {
            s_touch_hold_fired = true;
            if (scene == 0 && !settings.open) {
                if (s_touch_hold_kind == HG_TOUCH_ZONE_LOOT && s_touch_hold_p >= 0 && s_touch_hold_p < 4) {
                    DISPATCH_PLAYER_ACTION(s_touch_hold_p, HG_ACT_PICKUP_INVEN);
                } else if (s_touch_hold_kind == HG_TOUCH_ZONE_CENTER || s_touch_hold_kind == HG_TOUCH_ZONE_ALT_RMB) {
                    int h_act = HG_ACT_NONE;
                    int h_p   = hg_map_handle_click_ex(&world, s_touch_hold_sx, s_touch_hold_sy, true, &scrolly, &h_act);
                    if (h_p >= 0 && h_act != HG_ACT_NONE && net.active) {
                        hg_net_send_game_action(&net, h_p, h_act);
                    }
                }
            }
        }

        bool want_import_wizard = false;
        char want_import_drop[512] = "";
#if defined(HG_PLATFORM_ANDROID)
        if (!net.active && hg_android_poll_import_staged(want_import_drop, sizeof(want_import_drop))) {
            want_import_wizard = true;
        }
#endif
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                if (net.active) {
                    EXEC_HOST_DISCONNECT_AUTOSAVE();
                }
                running = false;
            } else if (ev.type == SDL_DROPFILE && ev.drop.file) {
                if (!net.active) {
                    snprintf(want_import_drop, sizeof(want_import_drop), "%s", ev.drop.file);
                    SDL_free(ev.drop.file);
                    want_import_wizard = true;
                    break;
                }
                SDL_free(ev.drop.file);
            } else if (ev.type == SDL_TEXTINPUT) {
                if (!settings.open && scene == 8 && net.edit_field != 0) {
                    hg_net_gui_handle_key(&net, 0, ev.text.text);
                }
            } else if (ev.type == SDL_KEYUP) {
                SDL_Keycode usym = ev.key.keysym.sym;
                for (int khp = 0; khp < 4; khp++) {
                    if (s_kb_gren_hold[khp] && usym == s_kb_gren_sym[khp]) {
                        int kc = s_kb_gren_char[khp];
                        int kt = s_kb_gren_ticks[khp];
                        s_kb_gren_hold[khp] = false;
                        if (scene == 0 && !settings.open && kc >= 0 && kc < 4 &&
                            !world.players[kc].dead && world.players[kc].window_type == 0) {
                            /* Released < 1s (50 ticks) -> Max range (Range 4, dist=3);
                             * Held >= 1s -> ping-pong step (Range 1,2,3,4,3,2,1,2,3,4..., 1s per step)! */
                            static const int k_gbounce[6] = {0, 1, 2, 3, 2, 1};
                            int kdist = (kt < 50) ? 3 : k_gbounce[((kt - 50) / 50) % 6];
                            DISPATCH_PLAYER_ACTION(kc, HG_ACT_THROW_G1 - kdist);
                        }
                    }
                }
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode sym = ev.key.keysym.sym;
                /* Alt+Enter: Toggle Fullscreen (Linux / Windows / macOS) and persist to config */
                if ((sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && (ev.key.keysym.mod & KMOD_ALT)) {
                    if (!ev.key.repeat) {
#if !defined(HG_PLATFORM_ANDROID)
                        cfg.fullscreen = !cfg.fullscreen;
                        SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                        SDL_RenderSetLogicalSize(ren, eff_aspect_full ? 0 : 640, eff_aspect_full ? 0 : 512);
                        hg_settings_save_config(&settings, &cfg);
#endif
                    }
                    continue;
                }
                if (settings.open) {
                    if (sym == SDLK_ESCAPE && ev.key.repeat) continue;
                    int sact = hg_settings_handle_key(&settings, &cfg, sym);
                    if (sact == HG_SET_ACT_MAINMENU) {
                        STOP_INGAME_SOUNDS();
                        RESET_WORLD_FOR_NEW_GAME();
                        pending_act_map = 0;
                        if (net.active) { START_SCENE_FADE(8); }
                        else { front_submenu = 0; menu_choice = 0; chselect_x = 142; chselect_direct = 0; squad_count = 0; START_SCENE_FADE(4); }
                    } else if (sact == HG_SET_ACT_DISCONNECT) {
                        STOP_INGAME_SOUNDS();
                        if (net.active) {
                            if (net.is_host) {
                                EXEC_HOST_DISCONNECT_AUTOSAVE();
                                hg_net_send_return_lobby(&net, "Host disconnected - Game Auto-saved by Host.");
                                hg_net_disconnect(&net);
                                hg_net_set_status(&net, "Disconnected - Game Auto-saved!");
                            } else {
                                hg_net_disconnect(&net);
                                hg_net_set_status(&net, "Disconnected from server - Returned to Lobby.");
                            }
                        }
                        RESET_WORLD_FOR_NEW_GAME();
                        pending_act_map = 0;
                        START_SCENE_FADE(8);
                    } else if (sact == HG_SET_ACT_WORLDMAP) {
                        STOP_INGAME_SOUNDS();
                        int ret_locn = resolve_last_completed_locn(&assets, &world, locn_idx, wm_last_locn);
                        wm_locn = ret_locn; wm_last_locn = ret_locn; locn_idx = ret_locn; wm_prompt_locn = -1;
                        sync_worldmap_pos_to_locn(&assets, wm_locn, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                  &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                        if (net.active && net.is_host) {
                            hg_net_send_goto_wmap(&net, wm_locn, wm_last_locn, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, world.completed_locns);
                        }
                        START_SCENE_FADE(2);
                    }
                    else if (sact == HG_SET_ACT_QUIT) { if (net.active) EXEC_HOST_DISCONNECT_AUTOSAVE(); STOP_INGAME_SOUNDS(); running = false; }
                    else if (sact == HG_SET_ACT_LANG) { scrolly.lang = (int)cfg.language; apply_language_assets(&cfg, &assets, &world); }
                    else if (sact == HG_SET_ACT_SAVE) {
                        if (net.active && !net.is_host) {
                            hg_settings_set_status(&settings, "Only the Host can save in Online Multiplayer!");
                        } else {
                            save_game_slot_ex(settings.save_slot, net.active, &world, locn_idx, squad_ids, &scrolly, &settings, &net);
                        }
                    }
                    else if (sact == HG_SET_ACT_DELETE) {
                        if (!net.active || net.is_host) {
                            delete_game_slot(settings.save_slot, net.active, &settings, &net);
                        }
                    }
                    else if (sact == HG_SET_ACT_FULLSCREEN) {
#if !defined(HG_PLATFORM_ANDROID)
                        SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                        SDL_RenderSetLogicalSize(ren, eff_aspect_full ? 0 : 640, eff_aspect_full ? 0 : 512);
#endif
                    }
                    else if (sact == HG_SET_ACT_IMPORT) { want_import_wizard = true; break; }
                    else if (sact == HG_SET_ACT_ASPECT) apply_aspect_ratio(ren, cfg.aspect_full);
                    else if (sact == HG_SET_ACT_RESTART) {
                        STOP_INGAME_SOUNDS();
                        bool was_act = world.is_action_game, was_trn = world.is_training_game, was_cmp = world.is_campaign_game;
                        int rmap = world.map_num;
                        uint32_t rseed = 0x54312142U ^ (uint32_t)SDL_GetTicks();
                        if (rseed == 0) rseed = 0x54312142U;
                        uint8_t saved_comp[32]; memcpy(saved_comp, world.completed_locns, 32);
                        gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                        if (hg_map_load_ex(&cfg, &world, rmap, assets.misc_gfx, assets.misc_gfx_sz,
                                           sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, rseed)) {
                            hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                            hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                            hg_map_set_num_players(&world, num_players);
                            memcpy(world.completed_locns, saved_comp, 32);
                            world.is_action_game   = was_act;
                            world.is_training_game = was_trn;
                            world.is_campaign_game = was_cmp;
                            hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                            world.players[2].name, world.players[3].name);
                            push_map_welcome_msg(&world, &scrolly);
                            sync_scene_audio(0, locn_idx, &assets, &world);
                            if (net.active && net.is_host) {
                                hg_net_reset_prediction(&net);
                                hg_net_send_restart_level(&net, rmap, rseed);
                                broadcast_live_world_sync(&net, &world);
                            }
                        }
                        scene = 0;
                    } else if (sact == HG_SET_ACT_LOAD) {
                        if (!net.active || net.is_host) {
                            STOP_INGAME_SOUNDS();
                            if (load_game_slot_ex(settings.save_slot, net.active, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, &scrolly, &settings, &net)) {
                                hg_net_reset_prediction(&net);
                                num_players = world.num_players;
                                refresh_worldmap_markers(&assets, world.completed_locns);
                                sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                         &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k;
                                START_SCENE_FADE(0);
                            }
                        }
                    }
                    continue;
                }
                if (scene == 8) {
                    if (net.edit_field != 0 && sym >= 32 && sym < 127) {
                        continue;
                    }
                    int gact = hg_net_gui_handle_key(&net, sym, NULL);
                    if (gact == HG_NET_ACT_BACK_MENU) {
                        front_submenu = 0; menu_choice = 2; START_SCENE_FADE(4);
                    } else if (gact == HG_NET_ACT_START_CHSEL) {
                        RESET_WORLD_FOR_NEW_GAME();
                        num_players = net.num_players;
                        pending_gtype = (net.game_mode == 1) ? 2 : 1;
                        pending_act_map = (net.game_mode == 1) ? k_mp_act_maps[net.action_map_idx % 17] : 0;
                        if (pending_act_map == 0) {
                            reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                        &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                        }
                        chselect_x = 142; chselect_direct = 0; squad_count = 0;
                        START_SCENE_FADE(3);
                    } else if (gact == HG_NET_ACT_START_LOAD) {
                        if (load_game_slot_ex(net.mp_save_slot, true, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, &scrolly, &settings, &net)) {
                            hg_net_reset_prediction(&net);
                            num_players = world.num_players;
                            refresh_worldmap_markers(&assets, world.completed_locns);
                            sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                     &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                            for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k;
                            START_SCENE_FADE(0);
                        }
                    }
                    continue;
                }
                if (scene == 0 && !world.is_training_game && (!net.active || net.is_host)) {
                    if (sym == settings.quick_save_key) {
                        if (!ev.key.repeat) EXEC_QUICK_SAVE();
                        continue;
                    }
                    if (sym == settings.quick_load_key) {
                        if (!ev.key.repeat) EXEC_QUICK_LOAD();
                        continue;
                    }
                }
                if (sym == SDLK_ESCAPE) {
                    if (ev.key.repeat) continue;
                    if (scene == 0) OPEN_SETTINGS_MENU(scene, HG_OPT_MAIN, false);
                    else if (scene == 7) { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                    else if (scene == 1) { LAUNCH_BRIEFING_TO_GAME(); }
                    else if (scene == 2) {
                        if (wm_prompt_locn >= 0 && (!net.active || net.is_host)) {
                            wm_prompt_locn = -1;
                            if (net.active && net.is_host) {
                                hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                            }
                        } else if (net.active) {
                            hg_net_send_return_lobby(&net, "Returned to Lobby.");
                            RESET_WORLD_FOR_NEW_GAME();
                            START_SCENE_FADE(8);
                        } else {
                            RESET_WORLD_FOR_NEW_GAME();
                            front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                        }
                    }
                    else if (scene == 3) {
                        if (net.active) { hg_net_send_return_lobby(&net, "Returned to Lobby."); RESET_WORLD_FOR_NEW_GAME(); START_SCENE_FADE(8); }
                        else { int was_act = pending_act_map; pending_act_map = 0; front_submenu = (was_act > 0) ? 2 : 7; menu_choice = 0; START_SCENE_FADE(4); }
                    }
                    else if (scene == 4 && front_submenu == 1) { START_MENU_WIPE(6, 0); play_menu_nav_sfx(); }
                    else if (scene == 4 && front_submenu >= 2 && front_submenu <= 5) { pending_act_map = 0; START_MENU_WIPE(7, 0); play_menu_nav_sfx(); }
                    else if (scene == 4 && front_submenu == 7) { START_MENU_WIPE(6, pending_gtype); play_menu_nav_sfx(); }
                    else if (scene == 4 && front_submenu == 6) { START_MENU_WIPE(0, 0); play_menu_nav_sfx(); }
                    else if (scene == 5 || scene == 6) {
                        RESET_WORLD_FOR_NEW_GAME();
                        if (net.active) { START_SCENE_FADE(8); }
                        else { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                    }
                } else if (scene == 7) {
                    /* All keys skip intro directly to Main Menu (default highlighted: New Game = 0) */
                    front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                } else if (scene == 5) {
                    RESET_WORLD_FOR_NEW_GAME();
                    if (net.active) { START_SCENE_FADE(8); }
                    else { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                } else if (scene == 6) {
                    if (sym == SDLK_SPACE || sym == SDLK_RIGHT || sym == SDLK_DOWN) {
                        outro_char = (outro_char + 1) % 24;
                        outro_timer = 0;
                    } else if (sym == SDLK_LEFT || sym == SDLK_UP) {
                        outro_char = (outro_char + 23) % 24;
                        outro_timer = 0;
                    } else if (sym == SDLK_RETURN) {
                        RESET_WORLD_FOR_NEW_GAME();
                        if (net.active) { START_SCENE_FADE(8); }
                        else { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                    }
                } else if (scene == 0) {
                    /* Ignore OS key-repeat events in game so holding a key never triggers repeated actions! */
                    if (ev.key.repeat) continue;
                    /* Live 3D Dungeon Controls driven by Per-Player Key Bindings & 1P..4P Multiplayer Rules!
                     * Direct character selection shortcuts (1..4) are active ONLY in Single Player mode (or 1P/2P Online MP)! */
                    bool handled_p1_char = false;
                    if ((net.active ? (net.num_players == 1) : (world.num_players == 1)) &&
                        (settings.player_ctrl[0] == HG_CTRL_MOUSE_KB || settings.player_ctrl[0] == HG_CTRL_KEYBOARD)) {
                        for (int k = 0; k < 4; k++) {
                            if (sym == settings.p1_char_keys[k]) {
                                world.active_player = k;
                                handled_p1_char = true;
                                break;
                            }
                        }
                    }
                    if (!handled_p1_char) {
                        int hp = 0, act = -1;
                        int match_np = net.active ? 1 : world.num_players;
                        if (hg_settings_match_player_key(&settings, sym, match_np, &hp, &act)) {
                            int target_c = 0;
                            if (net.active) {
                                if (net.num_players == 1)      target_c = world.active_player;
                                else if (net.num_players == 2) target_c = (net.local_slot == 0) ? world.active_player : world.active_player2;
                                else                           target_c = net.local_slot;
                            } else if (world.num_players == 1) {
                                target_c = world.active_player;
                            } else if (world.num_players == 2) {
                                target_c = (hp == 0) ? world.active_player : world.active_player2;
                            } else {
                                target_c = hp;
                            }

                            const Uint8 *kstate = SDL_GetKeyboardState(NULL);
                            SDL_Scancode fire_sc = SDL_GetScancodeFromKey(settings.key_binds[hp][HG_BIND_ACTIVATE]);
                            SDL_Scancode fwd_sc  = SDL_GetScancodeFromKey(settings.key_binds[hp][HG_BIND_FORWARD]);
                            SDL_Scancode back_sc = SDL_GetScancodeFromKey(settings.key_binds[hp][HG_BIND_BACKWARD]);
                            bool fire_held = kstate && (fire_sc != SDL_SCANCODE_UNKNOWN) && kstate[fire_sc];
                            bool fwd_held  = kstate && (fwd_sc  != SDL_SCANCODE_UNKNOWN) && kstate[fwd_sc];
                            bool back_held = kstate && (back_sc != SDL_SCANCODE_UNKNOWN) && kstate[back_sc];

                            switch (act) {
                                case HG_BIND_FORWARD: {
                                    /* Controls&Movement.s:715-734: Fire + Up pushes a pushable block! */
                                    if (world.players[target_c].window_type == 0 && fire_held) {
                                        s_kb_gren_hold[hp] = false;
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PUSH_BLOCK);
                                    } else {
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_FORWARD);
                                    }
                                    break;
                                }
                                case HG_BIND_BACKWARD: {
                                    /* Controls&Movement.s:736-741: Fire + Down pulls a pushable block! */
                                    if (world.players[target_c].window_type == 0 && fire_held) {
                                        s_kb_gren_hold[hp] = false;
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PULL_BLOCK);
                                    } else {
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_BACKWARD);
                                    }
                                    break;
                                }
                                case HG_BIND_TURN_LEFT:    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_TURN_LEFT);    break;
                                case HG_BIND_TURN_RIGHT:   DISPATCH_PLAYER_ACTION(target_c, HG_ACT_TURN_RIGHT);   break;
                                case HG_BIND_STRAFE_LEFT:  DISPATCH_PLAYER_ACTION(target_c, HG_ACT_STEP_LEFT);    break;
                                case HG_BIND_STRAFE_RIGHT: DISPATCH_PLAYER_ACTION(target_c, HG_ACT_STEP_RIGHT);   break;
                                case HG_BIND_ACTIVATE: {
                                    /* If Up or Down is already held when Fire is pressed, push or pull block! */
                                    if (world.players[target_c].window_type == 0 && fwd_held) {
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PUSH_BLOCK);
                                        break;
                                    }
                                    if (world.players[target_c].window_type == 0 && back_held) {
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PULL_BLOCK);
                                        break;
                                    }
                                    if (!world.players[target_c].dead && world.players[target_c].window_type == 0 &&
                                        world.players[target_c].using_item > 0 && world.items_table &&
                                        (size_t)world.players[target_c].using_item * 286 <= world.items_table_sz &&
                                        world.items_table[(size_t)(world.players[target_c].using_item - 1) * 286 + 254] == 21 &&
                                        !hg_map_player_facing_button_or_block(&world, target_c, NULL, NULL)) {
                                        s_kb_gren_hold[hp]  = true;
                                        s_kb_gren_sym[hp]   = sym;
                                        s_kb_gren_char[hp]  = target_c;
                                        s_kb_gren_ticks[hp] = 0;
                                        s_gren_hud_dist[target_c] = 3;
                                        break;
                                    }
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_ACTIVATE);
                                    break;
                                }
                                case HG_BIND_RELOAD:       DISPATCH_PLAYER_ACTION(target_c, HG_ACT_RELOAD);       break;
                                case HG_BIND_CYCLE_HUD: {
                                    int wt = world.players[target_c].window_type;
                                    int next_act;
                                    if (wt != 0 && (wt == 6 || world.players[target_c].tab_interacted)) {
                                        next_act = HG_ACT_VIEW_WIN;
                                    } else {
                                        next_act = (wt == 0) ? HG_ACT_STORE_WIN : ((wt == 1) ? HG_ACT_VDU_WIN : ((wt == 2) ? HG_ACT_STATS_WIN : HG_ACT_VIEW_WIN));
                                    }
                                    DISPATCH_PLAYER_ACTION(target_c, next_act);
                                    break;
                                }
                                case HG_BIND_PICKUP:
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PICKUP_INVEN);
                                    break;
                                case HG_BIND_DROP:
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_DROP_INVEN);
                                    break;
                                case HG_BIND_NEXT_MERC:
                                    /* Active in 1P (cycles 0..3) and 2P (P1 toggles 0/1, P2 toggles 2/3) */
                                    if (net.active) {
                                        if (net.num_players == 1) {
                                            world.active_player = (world.active_player + 1) & 3;
                                        } else if (net.num_players == 2) {
                                            if (net.local_slot == 0) world.active_player  = (world.active_player == 0)  ? 1 : 0;
                                            else                     world.active_player2 = (world.active_player2 == 2) ? 3 : 2;
                                        }
                                    } else {
                                        if (world.num_players == 1) {
                                            world.active_player = (world.active_player + 1) & 3;
                                        } else if (world.num_players == 2) {
                                            if (hp == 0) world.active_player  = (world.active_player == 0)  ? 1 : 0;
                                            else         world.active_player2 = (world.active_player2 == 2) ? 3 : 2;
                                        }
                                    }
                                    break;
                                case HG_BIND_FOLLOW_MODE:
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_SET_TEAM);
                                    break;
                                default: break;
                            }
                        }
                    }
                } else {
                    /* Menu / World Map / Character Select navigation (ignore OS key repeats to prevent overscroll!) */
                    if (ev.key.repeat) continue;
                    bool is_wm_dir_key = (sym == SDLK_UP || sym == SDLK_DOWN || sym == SDLK_LEFT || sym == SDLK_RIGHT ||
                                          sym == SDLK_w  || sym == SDLK_a    || sym == SDLK_s    || sym == SDLK_d    ||
                                          sym == settings.key_binds[0][HG_BIND_FORWARD]     ||
                                          sym == settings.key_binds[0][HG_BIND_BACKWARD]    ||
                                          sym == settings.key_binds[0][HG_BIND_TURN_LEFT]   ||
                                          sym == settings.key_binds[0][HG_BIND_TURN_RIGHT]  ||
                                          sym == settings.key_binds[0][HG_BIND_STRAFE_LEFT] ||
                                          sym == settings.key_binds[0][HG_BIND_STRAFE_RIGHT]);
                    if (scene == 2 && (!net.active || net.is_host) && wm_prompt_locn >= 0 && is_wm_dir_key) {
                        /* World Map already-completed prompt: ANY DIRECTION = "No, just move there." */
                        wm_locn        = wm_prompt_locn;
                        wm_last_locn   = wm_locn;
                        locn_idx       = wm_locn;
                        wm_prompt_locn = -1;
                        if (net.active && net.is_host) {
                            hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                        }
                        continue;
                    }
                    if (sym == SDLK_LEFT || sym == SDLK_UP) {
                        if (scene == 3) {
                            /* Trigger single clean 160px left slide ONLY when idle (local view only; never overwrite locked/pending MP slots!) */
                            if (chselect_direct == 0 && chselect_x > 142) {
                                chselect_direct = -160;
                            }
                        } else if (scene == 4 && menu_wipe_y == 0) {
                            int max_c = frontend_submenu_count(front_submenu) - 1;
                            menu_choice = (menu_choice > 0) ? (menu_choice - 1) : max_c;
                            play_menu_nav_sfx();
                        }
                    } else if (sym == SDLK_RIGHT || sym == SDLK_DOWN) {
                        if (scene == 3) {
                            /* Trigger single clean 160px right slide ONLY when idle (local view only; never overwrite locked/pending MP slots!) */
                            if (chselect_direct == 0 && chselect_x < 1902) {
                                chselect_direct = 160;
                            }
                        } else if (scene == 4 && menu_wipe_y == 0) {
                            int max_c = frontend_submenu_count(front_submenu) - 1;
                            menu_choice = (menu_choice < max_c) ? (menu_choice + 1) : 0;
                            play_menu_nav_sfx();
                        }
                    } else if (scene == 2 && (!net.active || net.is_host) && sym == SDLK_TAB) {
                        /* Quick-snap Tab to next adjacent connected mission on World Map */
                        if (assets.locations_dat && wm_locn >= 0 && wm_locn <= 20) {
                            const uint8_t *cur_l = assets.locations_dat + wm_locn * 542;
                            for (int d = 0; d < 4; d++) {
                                uint16_t dest1 = hg_be16(cur_l + 534 + d * 2);
                                if (dest1 >= 1 && dest1 <= 21) {
                                    int nxt = (int)dest1 - 1;
                                    wm_cur_x = (int)hg_be16(assets.locations_dat + nxt * 542 + 0) & ~1;
                                    wm_cur_y = (int)hg_be16(assets.locations_dat + nxt * 542 + 2) & ~1;
                                    break;
                                }
                            }
                        }
                    } else if (sym == SDLK_BACKSPACE || sym == SDLK_DELETE) {
                        if (scene == 3) {
                            if (net.active) {
                                /* Unlock the last locked slot owned by local_slot, or return to Lobby if none locked */
                                int req_squad = (net.num_players <= 2) ? 4 : net.num_players;
                                int unlock_s = -1;
                                for (int s = req_squad - 1; s >= 0; s--) {
                                    int owner_p = (net.num_players == 1) ? 0 : ((net.num_players == 2) ? (s / 2) : s);
                                    if (owner_p == net.local_slot && net.slots[s].char_locked) { unlock_s = s; break; }
                                }
                                if (unlock_s >= 0) {
                                    hg_net_send_chsl_update(&net, unlock_s, net.slots[unlock_s].char_id, false);
                                } else {
                                    hg_net_send_return_lobby(&net, "Returned to Lobby.");
                                    START_SCENE_FADE(8);
                                }
                            } else if (squad_count > 0) {
                                squad_count--;
                            } else {
                                front_submenu = (pending_act_map > 0) ? 2 : 7; menu_choice = 0;
                                START_SCENE_FADE(4);
                            }
                        } else if (scene == 1) {
                            LAUNCH_BRIEFING_TO_GAME();
                        } else if (scene == 2) {
                            if (wm_prompt_locn >= 0 && (!net.active || net.is_host)) {
                                wm_prompt_locn = -1;
                                if (net.active && net.is_host) {
                                    hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                }
                            } else if (net.active) {
                                hg_net_send_return_lobby(&net, "Returned to Lobby.");
                                START_SCENE_FADE(8);
                            } else {
                                front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                            }
                        } else if (scene == 4 && front_submenu == 1) {
                            START_MENU_WIPE(6, 0); play_menu_nav_sfx();
                        } else if (scene == 4 && front_submenu >= 2 && front_submenu <= 5) {
                            START_MENU_WIPE(7, 0); play_menu_nav_sfx();
                        } else if (scene == 4 && front_submenu == 7) {
                            START_MENU_WIPE(6, pending_gtype); play_menu_nav_sfx();
                        } else if (scene == 4 && front_submenu == 6) {
                            START_MENU_WIPE(0, 0); play_menu_nav_sfx();
                        }
                    } else if (sym == SDLK_RETURN || sym == SDLK_SPACE) {
                        if (scene == 4 && menu_wipe_y == 0) {
                            play_menu_nav_sfx();
                            static const int k_act_maps[4][5] = {
                                {23, 25, 26, 27, 0},
                                {28, 29, 30, 31, 0},
                                {33, 34, 35, 37, 0},
                                {38, 39, 40, 41, 42}
                            };
                            if (front_submenu == 0) {
                                /* Main Menu: 0=New Game, 1=Continue (Load Only), 2=Online Multiplayer, 3=Options, 4=Exit */
                                if (menu_choice == 0)      { hg_net_disconnect(&net); RESET_WORLD_FOR_NEW_GAME(); pending_act_map = 0; START_MENU_WIPE(6, 0); }
                                else if (menu_choice == 1) { hg_net_disconnect(&net); settings.net_active = false; settings.net_is_host = false; settings.is_training = false; hg_settings_open(&settings, 4, HG_OPT_SAVELOAD, true, false, num_gamepads); }
                                else if (menu_choice == 2) {
                                    render_scene_frontend_menu_wipe(&assets, front_submenu, menu_choice, 0, fb_menu);
                                    SDL_UpdateTexture(tex_menu, NULL, fb_menu, 640 * sizeof(uint32_t));
                                    last_drawn_tex = tex_menu; last_drawn_h = 420;
                                    hg_net_refresh_mp_slots(&net); START_SCENE_FADE(8);
                                }
                                else if (menu_choice == 3) { settings.net_active = false; settings.net_is_host = false; settings.is_training = false; hg_settings_open(&settings, 4, HG_OPT_MAIN, false, false, num_gamepads); }
                                else if (menu_choice == 4) { running = false; }
                            } else if (front_submenu == 6) {
                                /* Game Type Menu: 0=Training, 1=Campaign, 2=Short Action, 3=Back */
                                if (menu_choice == 0) {
                                    /* Exact Front.s:1119-1136: Training skips BOTH Player Count (1P) and Char Selection! */
                                    pending_gtype = 0;
                                    num_players   = 1;
                                    START_MENU_WIPE(1, 0);
                                } else if (menu_choice <= 2) {
                                    pending_gtype = menu_choice;
                                    START_MENU_WIPE(7, 0); /* Proceed to Player Count Selection (1P..4P) */
                                } else {
                                    START_MENU_WIPE(0, 0);
                                }
                            } else if (front_submenu == 7) {
                                /* Player Count Menu: 0=Single, 1=Two, 2=Three, 3=Four Players, 4=Back */
                                if (menu_choice == 4) {
                                    START_MENU_WIPE(6, pending_gtype);
                                } else {
                                    num_players = menu_choice + 1;
                                    if (pending_gtype == 0) {
                                        START_MENU_WIPE(1, 0);
                                    } else if (pending_gtype == 1) {
                                        pending_act_map = 0;
                                        front_submenu   = 0;
                                        /* Reset Campaign progress to Drop Zone (12) on New Campaign Game */
                                        reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                                    &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                        START_SCENE_FADE(3);
                                    } else {
                                        START_MENU_WIPE(2, 0);
                                    }
                                }
                            } else if (front_submenu == 1) {
                                /* Training Map 43..47: auto-assign training squad (Cheule, CIM, Rorian, Jenillee) & launch directly! */
                                int tmap = 43 + (menu_choice % 5);
                                squad_ids[0] = 1; squad_ids[1] = 2; squad_ids[2] = 6; squad_ids[3] = 7;
                                squad_count = 4;
                                locn_idx = tmap - 1;
                                gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                                if (hg_map_load(&cfg, &world, tmap, assets.misc_gfx, assets.misc_gfx_sz,
                                                sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids)) {
                                    hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                                    hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                                    hg_map_set_num_players(&world, 1);
                                    /* Front.s:1119 sets action_flag = 1 for Training so the 99-unit timer runs! */
                                    world.is_training_game = true;
                                    world.is_action_game   = true;
                                    world.is_campaign_game = false;
                                    for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == tmap) { map_list_idx = k; break; }
                                    hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                                    world.players[2].name, world.players[3].name);
                                    push_map_welcome_msg(&world, &scrolly);
                                }
                                front_submenu = 0;
                                START_SCENE_FADE(0);
                            } else if (front_submenu >= 2 && front_submenu <= 5) {
                                int page = front_submenu - 2;
                                int next_btn = (page == 3) ? 5 : 4;
                                if (menu_choice == next_btn) {
                                    int next_sm = (front_submenu < 5) ? (front_submenu + 1) : 2;
                                    START_MENU_WIPE(next_sm, 0);
                                } else {
                                    pending_act_map = k_act_maps[page][menu_choice];
                                    front_submenu = 0;
                                    START_SCENE_FADE(3);
                                }
                            }
                        } else if (scene == 3) {
                            /* Pick mercenary into slots (Online MP: 2P selects 2 chars each, >2P selects 1 char each; Local: sequential) */
                            if (net.active) {
                                int req_squad = (net.num_players <= 2) ? 4 : net.num_players;
                                int locked_cnt = 0;
                                for (int s = 0; s < req_squad; s++) if (net.slots[s].char_locked) locked_cnt++;
                                if (locked_cnt >= req_squad) {
                                    if (net.is_host) {
                                        for (int s = 0; s < 4; s++) {
                                            squad_ids[s] = (s < req_squad) ? net.slots[s].char_id : ((net.slots[0].char_id + s + 1) % 12);
                                        }
                                        squad_count = req_squad;
                                        uint32_t seed = 0x54312142U ^ (uint32_t)SDL_GetTicks();
                                        if (seed == 0) seed = 0x54312142U;
                                        hg_net_reset_prediction(&net);
                                        RESET_WORLD_FOR_NEW_GAME();
                                        hg_net_send_chsl_launch(&net, pending_act_map, squad_ids, net.num_players, seed);
                                        if (pending_act_map > 0) {
                                            int amap = pending_act_map;
                                            pending_act_map = 0;
                                            locn_idx = amap - 1;
                                            gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                                            if (hg_map_load_ex(&cfg, &world, amap, assets.misc_gfx, assets.misc_gfx_sz,
                                                               sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, seed)) {
                                                hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                                                hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                                                hg_map_set_num_players(&world, net.num_players);
                                                world.is_training_game = false;
                                                world.is_action_game   = true;
                                                world.is_campaign_game = false;
                                                for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == amap) { map_list_idx = k; break; }
                                                scrolly.lang = (int)cfg.language;
                                                hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                                                world.players[2].name, world.players[3].name);
                                                push_map_welcome_msg(&world, &scrolly);
                                                broadcast_live_world_sync(&net, &world);
                                            }
                                            START_SCENE_FADE(0);
                                        } else {
                                            reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                                        &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                            START_SCENE_FADE(2);
                                        }
                                    }
                                } else {
                                    /* Find first unlocked mercenary slot owned by local_slot */
                                    int my_slot = -1;
                                    for (int s = 0; s < req_squad; s++) {
                                        int owner_p = (net.num_players == 1) ? 0 : ((net.num_players == 2) ? (s / 2) : s);
                                        if (owner_p == net.local_slot && !net.slots[s].char_locked) { my_slot = s; break; }
                                    }
                                    if (my_slot >= 0) {
                                        int cur_cid = (chselect_x - (142 - 80)) / 160;
                                        if (cur_cid < 0) cur_cid = 0;
                                        if (cur_cid > 11) cur_cid = 11;
                                        bool dup = false;
                                        for (int s = 0; s < req_squad; s++) {
                                            if (s != my_slot && net.slots[s].char_locked && net.slots[s].char_id == cur_cid) dup = true;
                                        }
                                        if (!dup) {
                                            hg_net_send_chsl_update(&net, my_slot, cur_cid, true);
                                        }
                                    }
                                }
                            } else {
                                int req_squad = (num_players == 3) ? 3 : 4;
                                if (squad_count >= req_squad) {
                                    if (pending_act_map > 0) {
                                        int amap = pending_act_map;
                                        pending_act_map = 0;
                                        locn_idx = amap - 1;
                                        gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                                        if (hg_map_load(&cfg, &world, amap, assets.misc_gfx, assets.misc_gfx_sz,
                                                        sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids)) {
                                            hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                                            hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                                            hg_map_set_num_players(&world, num_players);
                                            world.is_training_game = false;
                                            world.is_action_game   = true;
                                            world.is_campaign_game = false;
                                            for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == amap) { map_list_idx = k; break; }
                                            hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                                            world.players[2].name, world.players[3].name);
                                            push_map_welcome_msg(&world, &scrolly);
                                        }
                                        START_SCENE_FADE(0);
                                    } else {
                                        reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                                    &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                        START_SCENE_FADE(2);
                                    }
                                } else {
                                    int cur_cid = (chselect_x - (142 - 80)) / 160;
                                    if (cur_cid < 0) cur_cid = 0;
                                    if (cur_cid > 11) cur_cid = 11;
                                    bool dup = false;
                                    for (int k = 0; k < squad_count; k++) {
                                        if (squad_ids[k] == cur_cid) dup = true;
                                    }
                                    if (!dup) {
                                        squad_ids[squad_count++] = cur_cid;
                                    }
                                }
                            }
                        } else if (scene == 2 && (!net.active || net.is_host)) {
                            if (wm_prompt_locn >= 0) {
                                /* FIRE in already-completed prompt = "Yes, explore the location." */
                                wm_last_locn   = wm_locn;
                                wm_locn        = wm_prompt_locn;
                                locn_idx       = wm_prompt_locn;
                                wm_prompt_locn = -1;
                                if (net.active && net.is_host) hg_net_send_wmap_launch(&net, locn_idx, false, 0);
                                START_SCENE_FADE(1);
                            } else {
                                int hit = worldmap_hit_location(&assets, wm_cur_x, wm_cur_y);
                                if (hit >= 0 && worldmap_is_valid_choice(&assets, wm_locn, hit)) {
                                    bool done = (hit < 32 && world.completed_locns[hit] != 0) || (hit == 12);
                                    if (done) {
                                        if (hit == 12) {
                                            /* Drop Zone has no playable map -> just move there */
                                            wm_locn = 12; wm_last_locn = 12; locn_idx = 12;
                                        } else {
                                            wm_prompt_locn = hit;
                                        }
                                        if (net.active && net.is_host) {
                                            hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                        }
                                    } else {
                                        wm_last_locn = wm_locn;
                                        wm_locn      = hit;
                                        locn_idx     = hit;
                                        if (net.active && net.is_host) hg_net_send_wmap_launch(&net, locn_idx, false, 0);
                                        START_SCENE_FADE(1); /* World Map -> Static Mission Briefing */
                                    }
                                }
                            }
                        } else if (scene == 1) {
                            LAUNCH_BRIEFING_TO_GAME();
                        }
                    }
                }
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED || ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (int g = 0; g < 4; g++) {
                    if (pads[g]) { SDL_GameControllerClose(pads[g]); pads[g] = NULL; }
                }
                num_gamepads = 0;
                for (int i = 0; i < SDL_NumJoysticks() && num_gamepads < 4; i++) {
                    if (SDL_IsGameController(i)) {
                        pads[num_gamepads] = SDL_GameControllerOpen(i);
                        if (pads[num_gamepads]) num_gamepads++;
                    }
                }
                settings.num_gamepads = num_gamepads;
            } else if (ev.type == SDL_CONTROLLERAXISMOTION) {
                int pad_slot = -1;
                for (int g = 0; g < num_gamepads; g++) {
                    if (pads[g] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[g])) == ev.caxis.which) {
                        pad_slot = g; break;
                    }
                }
                if (pad_slot < 0 || pad_slot >= 4) continue;
                SDL_JoystickID jid = ev.caxis.which;
                int v = (int)ev.caxis.value;
                if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX)        s_pad_lx[pad_slot] = v;
                else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)   s_pad_ly[pad_slot] = v;
                else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX)  s_pad_rx[pad_slot] = v;
                else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY)  s_pad_ry[pad_slot] = v;
                else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT)  s_pad_lt[pad_slot] = (v > 0) ? v : 0;
                else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) s_pad_rt[pad_slot] = (v > 0) ? v : 0;

                if (settings.open && settings.listening_for_pad) {
                    int rebind_btn = -1;
                    if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX && (v > 20000 || v < -20000))
                        rebind_btn = (v > 0) ? HG_PAD_AXIS_LR : HG_PAD_AXIS_LL;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY && (v > 20000 || v < -20000))
                        rebind_btn = (v > 0) ? HG_PAD_AXIS_LD : HG_PAD_AXIS_LU;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX && (v > 20000 || v < -20000))
                        rebind_btn = (v > 0) ? HG_PAD_AXIS_RR : HG_PAD_AXIS_RL;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY && (v > 20000 || v < -20000))
                        rebind_btn = (v > 0) ? HG_PAD_AXIS_RD : HG_PAD_AXIS_RU;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT && v > 18000)
                        rebind_btn = HG_PAD_BTN_LT;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT && v > 18000)
                        rebind_btn = HG_PAD_BTN_RT;
                    if (rebind_btn >= 0) {
                        hg_settings_handle_pad_button(&settings, &cfg, rebind_btn);
                    }
                    continue;
                }

                int match_np_ax = net.active ? 1 : world.num_players;
                int ax_hp = hg_settings_match_pad_human(&settings, pad_slot, match_np_ax);
                if (scene == 0 && !settings.open && ax_hp < 0) {
                    /* Strict controller selection: unselected gamepads never control any player in-game! */
                    continue;
                }
                int ax_tc = 0;
                if (net.active) {
                    if (net.num_players == 1)      ax_tc = world.active_player;
                    else if (net.num_players == 2) ax_tc = (net.local_slot == 0) ? world.active_player : world.active_player2;
                    else                           ax_tc = net.local_slot;
                } else if (world.num_players == 1) ax_tc = world.active_player;
                else if (world.num_players == 2)   ax_tc = (ax_hp <= 0) ? world.active_player : world.active_player2;
                else if (ax_hp >= 0)               ax_tc = ax_hp;

                bool tc_grenade_3d = false;
                if (scene == 0 && !settings.open && ax_tc >= 0 && ax_tc < 4 &&
                    !world.players[ax_tc].dead && world.players[ax_tc].window_type == 0 &&
                    world.players[ax_tc].using_item > 0 && world.items_table &&
                    (size_t)world.players[ax_tc].using_item * 286 <= world.items_table_sz &&
                    !hg_map_player_facing_button_or_block(&world, ax_tc, NULL, NULL)) {
                    uint8_t ucat = world.items_table[(size_t)(world.players[ax_tc].using_item - 1) * 286 + 254];
                    tc_grenade_3d = (ucat == 21);
                }

                if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                    int8_t dir = (v > 16000) ? 1 : ((v < -16000) ? -1 : ((v > -10000 && v < 10000) ? 0 : s_pad_stick_x[pad_slot]));
                    if (dir != s_pad_stick_x[pad_slot]) {
                        s_pad_stick_x[pad_slot] = dir;
                        if (dir != 0) {
                            int cand = (dir > 0) ? HG_PAD_AXIS_LR : HG_PAD_AXIS_LL;
                            int mhp = 0, mact = -1;
                            if (settings.open && settings.listening_for_pad) {
                                hg_settings_handle_pad_button(&settings, &cfg, cand);
                            } else if (scene == 0 && !settings.open) {
                                /* Strict binding: Left Analog X only acts in-game if explicitly bound in pad_binds or pad_binds_alt! */
                                if (hg_settings_match_gamepad_button(&settings, pad_slot, cand, match_np_ax, &mhp, &mact) &&
                                    !(mact == HG_BIND_ACTIVATE && tc_grenade_3d)) {
                                    SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                    pev.type = SDL_CONTROLLERBUTTONDOWN;
                                    pev.cbutton.which = jid;
                                    pev.cbutton.button = (Uint8)cand;
                                    pev.cbutton.state = SDL_PRESSED;
                                    SDL_PushEvent(&pev);
                                }
                            } else {
                                SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                pev.type = SDL_CONTROLLERBUTTONDOWN;
                                pev.cbutton.which = jid;
                                pev.cbutton.button = (dir > 0) ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT : SDL_CONTROLLER_BUTTON_DPAD_LEFT;
                                pev.cbutton.state = SDL_PRESSED;
                                SDL_PushEvent(&pev);
                            }
                        }
                    }
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                    int8_t dir = (v > 16000) ? 1 : ((v < -16000) ? -1 : ((v > -10000 && v < 10000) ? 0 : s_pad_stick_y[pad_slot]));
                    if (dir != s_pad_stick_y[pad_slot]) {
                        s_pad_stick_y[pad_slot] = dir;
                        if (dir != 0) {
                            int cand = (dir > 0) ? HG_PAD_AXIS_LD : HG_PAD_AXIS_LU;
                            int mhp = 0, mact = -1;
                            if (settings.open && settings.listening_for_pad) {
                                hg_settings_handle_pad_button(&settings, &cfg, cand);
                            } else if (scene == 0 && !settings.open) {
                                /* Strict binding: Left Analog Y only acts in-game if explicitly bound in pad_binds or pad_binds_alt! */
                                if (hg_settings_match_gamepad_button(&settings, pad_slot, cand, match_np_ax, &mhp, &mact) &&
                                    !(mact == HG_BIND_ACTIVATE && tc_grenade_3d)) {
                                    SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                    pev.type = SDL_CONTROLLERBUTTONDOWN;
                                    pev.cbutton.which = jid;
                                    pev.cbutton.button = (Uint8)cand;
                                    pev.cbutton.state = SDL_PRESSED;
                                    SDL_PushEvent(&pev);
                                }
                            } else {
                                SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                pev.type = SDL_CONTROLLERBUTTONDOWN;
                                pev.cbutton.which = jid;
                                pev.cbutton.button = (dir > 0) ? SDL_CONTROLLER_BUTTON_DPAD_DOWN : SDL_CONTROLLER_BUTTON_DPAD_UP;
                                pev.cbutton.state = SDL_PRESSED;
                                SDL_PushEvent(&pev);
                            }
                        }
                    }
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX) {
                    int8_t dir = (v > 16000) ? 1 : ((v < -16000) ? -1 : ((v > -10000 && v < 10000) ? 0 : s_pad_rstick_x[pad_slot]));
                    if (dir != s_pad_rstick_x[pad_slot]) {
                        s_pad_rstick_x[pad_slot] = dir;
                        if (dir != 0) {
                            int cand = (dir > 0) ? HG_PAD_AXIS_RR : HG_PAD_AXIS_RL;
                            int mhp = 0, mact = -1;
                            if (settings.open && settings.listening_for_pad) {
                                hg_settings_handle_pad_button(&settings, &cfg, cand);
                            } else if (scene == 0 && !settings.open) {
                                if (hg_settings_match_gamepad_button(&settings, pad_slot, cand, match_np_ax, &mhp, &mact) &&
                                    !(mact == HG_BIND_ACTIVATE && tc_grenade_3d)) {
                                    SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                    pev.type = SDL_CONTROLLERBUTTONDOWN;
                                    pev.cbutton.which = jid;
                                    pev.cbutton.button = (Uint8)cand;
                                    pev.cbutton.state = SDL_PRESSED;
                                    SDL_PushEvent(&pev);
                                }
                            } else {
                                SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                pev.type = SDL_CONTROLLERBUTTONDOWN;
                                pev.cbutton.which = jid;
                                pev.cbutton.button = (dir > 0) ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT : SDL_CONTROLLER_BUTTON_DPAD_LEFT;
                                pev.cbutton.state = SDL_PRESSED;
                                SDL_PushEvent(&pev);
                            }
                        }
                    }
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY) {
                    int8_t dir = (v > 16000) ? 1 : ((v < -16000) ? -1 : ((v > -10000 && v < 10000) ? 0 : s_pad_rstick_y[pad_slot]));
                    if (dir != s_pad_rstick_y[pad_slot]) {
                        s_pad_rstick_y[pad_slot] = dir;
                        if (dir != 0) {
                            int cand = (dir > 0) ? HG_PAD_AXIS_RD : HG_PAD_AXIS_RU;
                            int mhp = 0, mact = -1;
                            if (settings.open && settings.listening_for_pad) {
                                hg_settings_handle_pad_button(&settings, &cfg, cand);
                            } else if (scene == 0 && !settings.open) {
                                if (hg_settings_match_gamepad_button(&settings, pad_slot, cand, match_np_ax, &mhp, &mact) &&
                                    !(mact == HG_BIND_ACTIVATE && tc_grenade_3d)) {
                                    SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                    pev.type = SDL_CONTROLLERBUTTONDOWN;
                                    pev.cbutton.which = jid;
                                    pev.cbutton.button = (Uint8)cand;
                                    pev.cbutton.state = SDL_PRESSED;
                                    SDL_PushEvent(&pev);
                                }
                            } else {
                                SDL_Event pev; memset(&pev, 0, sizeof(pev));
                                pev.type = SDL_CONTROLLERBUTTONDOWN;
                                pev.cbutton.which = jid;
                                pev.cbutton.button = (dir > 0) ? SDL_CONTROLLER_BUTTON_DPAD_DOWN : SDL_CONTROLLER_BUTTON_DPAD_UP;
                                pev.cbutton.state = SDL_PRESSED;
                                SDL_PushEvent(&pev);
                            }
                        }
                    }
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
                    bool down = s_pad_lt_down[pad_slot] ? (v > 10000) : (v > 16000);
                    if (down != s_pad_lt_down[pad_slot]) {
                        s_pad_lt_down[pad_slot] = down;
                        SDL_Event pev; memset(&pev, 0, sizeof(pev));
                        pev.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
                        pev.cbutton.which = jid;
                        pev.cbutton.button = HG_PAD_BTN_LT;
                        pev.cbutton.state = down ? SDL_PRESSED : SDL_RELEASED;
                        SDL_PushEvent(&pev);
                    }
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                    bool down = s_pad_rt_down[pad_slot] ? (v > 10000) : (v > 16000);
                    if (down != s_pad_rt_down[pad_slot]) {
                        s_pad_rt_down[pad_slot] = down;
                        SDL_Event pev; memset(&pev, 0, sizeof(pev));
                        pev.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
                        pev.cbutton.which = jid;
                        pev.cbutton.button = HG_PAD_BTN_RT;
                        pev.cbutton.state = down ? SDL_PRESSED : SDL_RELEASED;
                        SDL_PushEvent(&pev);
                    }
                }
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                if (settings.open && settings.listening_for_pad) {
                    hg_settings_handle_pad_button(&settings, &cfg, (int)ev.cbutton.button);
                    continue;
                }
                if (settings.open) {
                    int sact = 0;
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP)    sact = hg_settings_handle_key(&settings, &cfg, SDLK_UP);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)  sact = hg_settings_handle_key(&settings, &cfg, SDLK_DOWN);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)  sact = hg_settings_handle_key(&settings, &cfg, SDLK_LEFT);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) sact = hg_settings_handle_key(&settings, &cfg, SDLK_RIGHT);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)  sact = hg_settings_handle_key(&settings, &cfg, SDLK_PAGEUP);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) sact = hg_settings_handle_key(&settings, &cfg, SDLK_PAGEDOWN);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A)          sact = hg_settings_handle_key(&settings, &cfg, SDLK_RETURN);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B || ev.cbutton.button == SDL_CONTROLLER_BUTTON_START)
                        sact = hg_settings_handle_key(&settings, &cfg, SDLK_ESCAPE);
                    if (sact == HG_SET_ACT_MAINMENU) {
                        STOP_INGAME_SOUNDS();
                        RESET_WORLD_FOR_NEW_GAME();
                        pending_act_map = 0;
                        if (net.active) { START_SCENE_FADE(8); }
                        else { front_submenu = 0; menu_choice = 0; chselect_x = 142; chselect_direct = 0; squad_count = 0; START_SCENE_FADE(4); }
                    } else if (sact == HG_SET_ACT_DISCONNECT) {
                        STOP_INGAME_SOUNDS();
                        if (net.active) {
                            if (net.is_host) {
                                EXEC_HOST_DISCONNECT_AUTOSAVE();
                                hg_net_send_return_lobby(&net, "Host disconnected - Game Auto-saved by Host.");
                                hg_net_disconnect(&net);
                                hg_net_set_status(&net, "Disconnected - Game Auto-saved!");
                            } else {
                                hg_net_disconnect(&net);
                                hg_net_set_status(&net, "Disconnected from server - Returned to Lobby.");
                            }
                        }
                        RESET_WORLD_FOR_NEW_GAME();
                        pending_act_map = 0;
                        START_SCENE_FADE(8);
                    } else if (sact == HG_SET_ACT_WORLDMAP) {
                        STOP_INGAME_SOUNDS();
                        int ret_locn = resolve_last_completed_locn(&assets, &world, locn_idx, wm_last_locn);
                        wm_locn = ret_locn; wm_last_locn = ret_locn; locn_idx = ret_locn; wm_prompt_locn = -1;
                        sync_worldmap_pos_to_locn(&assets, wm_locn, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                  &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                        if (net.active && net.is_host) {
                            hg_net_send_goto_wmap(&net, wm_locn, wm_last_locn, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, world.completed_locns);
                        }
                        START_SCENE_FADE(2);
                    }
                    else if (sact == HG_SET_ACT_QUIT) { if (net.active) EXEC_HOST_DISCONNECT_AUTOSAVE(); STOP_INGAME_SOUNDS(); running = false; }
                    else if (sact == HG_SET_ACT_LANG) { scrolly.lang = (int)cfg.language; apply_language_assets(&cfg, &assets, &world); }
                    else if (sact == HG_SET_ACT_SAVE) {
                        if (net.active && !net.is_host) hg_settings_set_status(&settings, "Only the Host can save in Online Multiplayer!");
                        else save_game_slot_ex(settings.save_slot, net.active, &world, locn_idx, squad_ids, &scrolly, &settings, &net);
                    }
                    else if (sact == HG_SET_ACT_DELETE) {
                        if (!net.active || net.is_host) delete_game_slot(settings.save_slot, net.active, &settings, &net);
                    }
                    else if (sact == HG_SET_ACT_FULLSCREEN) {
#if !defined(HG_PLATFORM_ANDROID)
                        SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                        SDL_RenderSetLogicalSize(ren, eff_aspect_full ? 0 : 640, eff_aspect_full ? 0 : 512);
#endif
                    }
                    else if (sact == HG_SET_ACT_IMPORT) { want_import_wizard = true; break; }
                    else if (sact == HG_SET_ACT_ASPECT) apply_aspect_ratio(ren, cfg.aspect_full);
                    else if (sact == HG_SET_ACT_RESTART) {
                        STOP_INGAME_SOUNDS();
                        bool was_act = world.is_action_game, was_trn = world.is_training_game, was_cmp = world.is_campaign_game;
                        int rmap = world.map_num;
                        uint32_t rseed = 0x54312142U ^ (uint32_t)SDL_GetTicks();
                        if (rseed == 0) rseed = 0x54312142U;
                        uint8_t saved_comp[32]; memcpy(saved_comp, world.completed_locns, 32);
                        gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                        if (hg_map_load_ex(&cfg, &world, rmap, assets.misc_gfx, assets.misc_gfx_sz,
                                           sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, rseed)) {
                            hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                            hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                            hg_map_set_num_players(&world, num_players);
                            memcpy(world.completed_locns, saved_comp, 32);
                            world.is_action_game   = was_act;
                            world.is_training_game = was_trn;
                            world.is_campaign_game = was_cmp;
                            hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                            world.players[2].name, world.players[3].name);
                            push_map_welcome_msg(&world, &scrolly);
                            sync_scene_audio(0, locn_idx, &assets, &world);
                            if (net.active && net.is_host) {
                                hg_net_reset_prediction(&net);
                                hg_net_send_restart_level(&net, rmap, rseed);
                                broadcast_live_world_sync(&net, &world);
                            }
                        }
                        scene = 0;
                    } else if (sact == HG_SET_ACT_LOAD) {
                        if (!net.active || net.is_host) {
                            STOP_INGAME_SOUNDS();
                            if (load_game_slot_ex(settings.save_slot, net.active, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, &scrolly, &settings, &net)) {
                                hg_net_reset_prediction(&net);
                                num_players = world.num_players;
                                refresh_worldmap_markers(&assets, world.completed_locns);
                                sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                         &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k;
                                START_SCENE_FADE(0);
                            }
                        }
                    }
                    continue;
                }
                if (scene == 0) {
                    int pad_slot = -1;
                    for (int g = 0; g < num_gamepads; g++) {
                        if (pads[g] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[g])) == ev.cbutton.which) {
                            pad_slot = g; break;
                        }
                    }
                    if (pad_slot < 0 || pad_slot >= 4) continue;
                    int hp = 0, act = -1;
                    int match_np = net.active ? 1 : world.num_players;
                    if (hg_settings_match_pad_human(&settings, pad_slot, match_np) < 0) {
                        /* Strict controller selection: ignore unselected gamepads in-game! */
                        continue;
                    }
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                        OPEN_SETTINGS_MENU(scene, HG_OPT_MAIN, false);
                        continue;
                    }
                    /* If Left/Right Analog Y-axis is bound to Firing, throwing a grenade is automatically bound to L3 / R3 pad press! */
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK || ev.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK) {
                        int ghp_c = hg_settings_match_pad_human(&settings, pad_slot, match_np);
                        if (ghp_c >= 0) {
                            int fbind_c     = hg_settings_get_pad_bind(&settings, ghp_c, HG_BIND_ACTIVATE);
                            int fbind_alt_c = hg_settings_get_pad_bind_alt(&settings, ghp_c, HG_BIND_ACTIVATE);
                            bool l_y_fire = (fbind_c == HG_PAD_AXIS_LU || fbind_c == HG_PAD_AXIS_LD ||
                                             fbind_alt_c == HG_PAD_AXIS_LU || fbind_alt_c == HG_PAD_AXIS_LD);
                            bool r_y_fire = (fbind_c == HG_PAD_AXIS_RU || fbind_c == HG_PAD_AXIS_RD ||
                                             fbind_alt_c == HG_PAD_AXIS_RU || fbind_alt_c == HG_PAD_AXIS_RD);
                            bool match_stick_press = (l_y_fire && ev.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK) ||
                                                     (r_y_fire && ev.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK);
                            if (match_stick_press) {
                                int gtc_c = 0;
                                if (net.active) {
                                    if (net.num_players == 1)      gtc_c = world.active_player;
                                    else if (net.num_players == 2) gtc_c = (net.local_slot == 0) ? world.active_player : world.active_player2;
                                    else                           gtc_c = net.local_slot;
                                } else if (world.num_players == 1) gtc_c = world.active_player;
                                else if (world.num_players == 2)   gtc_c = (ghp_c == 0) ? world.active_player : world.active_player2;
                                else                               gtc_c = ghp_c;

                                bool is_btn_c = false, is_push_c = false;
                                if (gtc_c >= 0 && gtc_c < 4 && !world.players[gtc_c].dead && world.players[gtc_c].window_type == 0 &&
                                    hg_map_player_facing_button_or_block(&world, gtc_c, &is_btn_c, &is_push_c)) {
                                    if (is_btn_c) DISPATCH_PLAYER_ACTION(gtc_c, HG_ACT_ACTIVATE);
                                    s_gren_aiming[pad_slot] = false;
                                    continue;
                                }
                                bool has_gren_c = (gtc_c >= 0 && gtc_c < 4 && !world.players[gtc_c].dead &&
                                                   world.players[gtc_c].window_type == 0 && world.players[gtc_c].using_item > 0 &&
                                                   world.items_table && (size_t)world.players[gtc_c].using_item * 286 <= world.items_table_sz &&
                                                   world.items_table[(size_t)(world.players[gtc_c].using_item - 1) * 286 + 254] == 21);
                                if (has_gren_c) {
                                    int td = (world.players[gtc_c].throw_grenade >= 0 && world.players[gtc_c].throw_grenade <= 3)
                                             ? (int)world.players[gtc_c].throw_grenade : 3;
                                    DISPATCH_PLAYER_ACTION(gtc_c, HG_ACT_THROW_G1 - td);
                                    s_gren_aiming[pad_slot] = false;
                                    if (pads[pad_slot] && hg_settings_get_pad_owner_strict(&settings, pad_slot, match_np) >= 0) {
                                        SDL_GameControllerRumble(pads[pad_slot], 0x2800, 0x4800, 45);
                                        s_pad_rumbling[pad_slot] = true;
                                    }
                                    continue;
                                }
                            }
                        }
                    }
                    if (hg_settings_match_gamepad_button(&settings, pad_slot, (int)ev.cbutton.button, match_np, &hp, &act)) {
                        int target_c = 0;
                        if (net.active) {
                            if (net.num_players == 1)      target_c = world.active_player;
                            else if (net.num_players == 2) target_c = (net.local_slot == 0) ? world.active_player : world.active_player2;
                            else                           target_c = net.local_slot;
                        } else if (world.num_players == 1) {
                            target_c = world.active_player;
                        } else if (world.num_players == 2) {
                            target_c = (hp == 0) ? world.active_player : world.active_player2;
                        } else {
                            target_c = hp;
                        }

                        SDL_GameController *pad_dev = (pad_slot >= 0 && pad_slot < num_gamepads) ? pads[pad_slot] : NULL;
                        int fire_btn = hg_settings_get_pad_bind(&settings, hp, HG_BIND_ACTIVATE);
                        int fire_alt = hg_settings_get_pad_bind_alt(&settings, hp, HG_BIND_ACTIVATE);
                        int fwd_btn  = hg_settings_get_pad_bind(&settings, hp, HG_BIND_FORWARD);
                        int fwd_alt  = hg_settings_get_pad_bind_alt(&settings, hp, HG_BIND_FORWARD);
                        int back_btn = hg_settings_get_pad_bind(&settings, hp, HG_BIND_BACKWARD);
                        int back_alt = hg_settings_get_pad_bind_alt(&settings, hp, HG_BIND_BACKWARD);
                        #define IS_PAD_BIND_DOWN(bcode) ( \
                            ((bcode) == HG_PAD_BTN_LT)  ? s_pad_lt_down[pad_slot] : \
                            ((bcode) == HG_PAD_BTN_RT)  ? s_pad_rt_down[pad_slot] : \
                            ((bcode) == HG_PAD_AXIS_LU) ? (s_pad_ly[pad_slot] < -14000) : \
                            ((bcode) == HG_PAD_AXIS_LD) ? (s_pad_ly[pad_slot] >  14000) : \
                            ((bcode) == HG_PAD_AXIS_LL) ? (s_pad_lx[pad_slot] < -14000) : \
                            ((bcode) == HG_PAD_AXIS_LR) ? (s_pad_lx[pad_slot] >  14000) : \
                            ((bcode) == HG_PAD_AXIS_RU) ? (s_pad_ry[pad_slot] < -14000) : \
                            ((bcode) == HG_PAD_AXIS_RD) ? (s_pad_ry[pad_slot] >  14000) : \
                            ((bcode) == HG_PAD_AXIS_RL) ? (s_pad_rx[pad_slot] < -14000) : \
                            ((bcode) == HG_PAD_AXIS_RR) ? (s_pad_rx[pad_slot] >  14000) : \
                            (pad_dev && (bcode) >= 0 && (bcode) < SDL_CONTROLLER_BUTTON_MAX && \
                             SDL_GameControllerGetButton(pad_dev, (SDL_GameControllerButton)(bcode)) != 0))
                        bool fire_held = IS_PAD_BIND_DOWN(fire_btn) || IS_PAD_BIND_DOWN(fire_alt);
                        bool fwd_held  = IS_PAD_BIND_DOWN(fwd_btn)  || IS_PAD_BIND_DOWN(fwd_alt);
                        bool back_held = IS_PAD_BIND_DOWN(back_btn) || IS_PAD_BIND_DOWN(back_alt);
                        #undef IS_PAD_BIND_DOWN

                        switch (act) {
                            case HG_BIND_FORWARD:
                                if (world.players[target_c].window_type == 0 && fire_held) {
                                    s_pad_btn_gren_hold[pad_slot] = false;
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PUSH_BLOCK);
                                } else {
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_FORWARD);
                                }
                                break;
                            case HG_BIND_BACKWARD:
                                if (world.players[target_c].window_type == 0 && fire_held) {
                                    s_pad_btn_gren_hold[pad_slot] = false;
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PULL_BLOCK);
                                } else {
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_BACKWARD);
                                }
                                break;
                            case HG_BIND_TURN_LEFT:    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_TURN_LEFT);  break;
                            case HG_BIND_TURN_RIGHT:   DISPATCH_PLAYER_ACTION(target_c, HG_ACT_TURN_RIGHT); break;
                            case HG_BIND_STRAFE_LEFT:  DISPATCH_PLAYER_ACTION(target_c, HG_ACT_STEP_LEFT);  break;
                            case HG_BIND_STRAFE_RIGHT: DISPATCH_PLAYER_ACTION(target_c, HG_ACT_STEP_RIGHT); break;
                            case HG_BIND_ACTIVATE:
                                if (world.players[target_c].window_type == 0 && fwd_held) {
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PUSH_BLOCK);
                                } else if (world.players[target_c].window_type == 0 && back_held) {
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PULL_BLOCK);
                                } else if (((int)ev.cbutton.button >= 0 && (int)ev.cbutton.button < SDL_CONTROLLER_BUTTON_MAX) ||
                                           (int)ev.cbutton.button == HG_PAD_BTN_LT || (int)ev.cbutton.button == HG_PAD_BTN_RT) {
                                    if (!world.players[target_c].dead && world.players[target_c].window_type == 0 &&
                                        world.players[target_c].using_item > 0 && world.items_table &&
                                        (size_t)world.players[target_c].using_item * 286 <= world.items_table_sz &&
                                        world.items_table[(size_t)(world.players[target_c].using_item - 1) * 286 + 254] == 21 &&
                                        !hg_map_player_facing_button_or_block(&world, target_c, NULL, NULL)) {
                                        s_pad_btn_gren_hold[pad_slot] = true;
                                        s_pad_btn_gren_btn[pad_slot]  = (int)ev.cbutton.button;
                                        s_pad_btn_gren_char[pad_slot] = target_c;
                                        s_pad_btn_gren_tks[pad_slot]  = 0;
                                        s_gren_hud_dist[target_c]     = 3;
                                    } else {
                                        DISPATCH_PLAYER_ACTION(target_c, HG_ACT_ACTIVATE);
                                    }
                                } else {
                                    DISPATCH_PLAYER_ACTION(target_c, HG_ACT_ACTIVATE);
                                }
                                break;
                            case HG_BIND_RELOAD:       DISPATCH_PLAYER_ACTION(target_c, HG_ACT_RELOAD);        break;
                            case HG_BIND_PICKUP:       DISPATCH_PLAYER_ACTION(target_c, HG_ACT_PICKUP_INVEN);  break;
                            case HG_BIND_DROP:         DISPATCH_PLAYER_ACTION(target_c, HG_ACT_DROP_INVEN);    break;
                            case HG_BIND_FOLLOW_MODE:  DISPATCH_PLAYER_ACTION(target_c, HG_ACT_SET_TEAM);      break;
                            case HG_BIND_CYCLE_HUD: {
                                int wt = world.players[target_c].window_type;
                                int next_act = (wt != 0 && (wt == 6 || world.players[target_c].tab_interacted))
                                               ? HG_ACT_VIEW_WIN
                                               : ((wt == 0) ? HG_ACT_STORE_WIN : ((wt == 1) ? HG_ACT_VDU_WIN : ((wt == 2) ? HG_ACT_STATS_WIN : HG_ACT_VIEW_WIN)));
                                DISPATCH_PLAYER_ACTION(target_c, next_act);
                                break;
                            }
                            case HG_BIND_NEXT_MERC:
                                if (net.active) {
                                    if (net.num_players == 1) world.active_player = (world.active_player + 1) & 3;
                                    else if (net.num_players == 2) {
                                        if (net.local_slot == 0) world.active_player  = (world.active_player == 0)  ? 1 : 0;
                                        else                     world.active_player2 = (world.active_player2 == 2) ? 3 : 2;
                                    }
                                } else {
                                    if (world.num_players == 1) world.active_player = (world.active_player + 1) & 3;
                                    else if (world.num_players == 2) {
                                        if (hp == 0) world.active_player  = (world.active_player == 0)  ? 1 : 0;
                                        else         world.active_player2 = (world.active_player2 == 2) ? 3 : 2;
                                    }
                                }
                                break;
                            default: break;
                        }
                    }
                } else if (scene == 7) {
                    front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                } else {
                    SDL_Event fake_key;
                    memset(&fake_key, 0, sizeof(fake_key));
                    fake_key.type = SDL_KEYDOWN;
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP)    fake_key.key.keysym.sym = SDLK_UP;
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)  fake_key.key.keysym.sym = SDLK_DOWN;
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT)  fake_key.key.keysym.sym = SDLK_LEFT;
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) fake_key.key.keysym.sym = SDLK_RIGHT;
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A)          fake_key.key.keysym.sym = SDLK_RETURN;
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B)          fake_key.key.keysym.sym = SDLK_BACKSPACE;
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_START)      fake_key.key.keysym.sym = SDLK_ESCAPE;
                    if (fake_key.key.keysym.sym != 0) SDL_PushEvent(&fake_key);
                }
            } else if (ev.type == SDL_CONTROLLERBUTTONUP) {
                int pad_slot = -1;
                for (int g = 0; g < num_gamepads; g++) {
                    if (pads[g] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[g])) == ev.cbutton.which) {
                        pad_slot = g; break;
                    }
                }
                if (pad_slot >= 0 && pad_slot < 4 && s_pad_btn_gren_hold[pad_slot] &&
                    (int)ev.cbutton.button == s_pad_btn_gren_btn[pad_slot]) {
                    int pc = s_pad_btn_gren_char[pad_slot];
                    int pt = s_pad_btn_gren_tks[pad_slot];
                    s_pad_btn_gren_hold[pad_slot] = false;
                    if (scene == 0 && !settings.open && pc >= 0 && pc < 4 &&
                        !world.players[pc].dead && world.players[pc].window_type == 0) {
                        /* Exact same behavior as Keyboard: < 1s -> Max Range (Range 4, dist=3);
                         * >= 1s hold -> ping-pong Range 1,2,3,4,3,2,1,2,3,4... (1s per step)! */
                        static const int k_gbounce[6] = {0, 1, 2, 3, 2, 1};
                        int pdist = (pt < 50) ? 3 : k_gbounce[((pt - 50) / 50) % 6];
                        DISPATCH_PLAYER_ACTION(pc, HG_ACT_THROW_G1 - pdist);
                    }
                }
            } else if (ev.type == SDL_MOUSEWHEEL) {
                if (!settings.open && scene == 0 && ev.wheel.y != 0) {
                    /* Inventory mouse wheel scroll ONLY when hovering a viewport in Store (window_type == 1) owned by a Mouse / Mouse+KB player */
                    uint8_t local_net_bits = (net.num_players == 1) ? 0x0FU :
                                             ((net.num_players == 2) ? ((net.local_slot == 0) ? 0x03U : 0x0CU) :
                                                                       (uint8_t)(1U << (net.local_slot & 3)));
                    uint8_t wheel_mask = net.active
                                         ? ((settings.player_ctrl[0] == HG_CTRL_MOUSE || settings.player_ctrl[0] == HG_CTRL_MOUSE_KB) ? local_net_bits : 0U)
                                         : hg_settings_get_mouse_only_char_mask(&settings, world.num_players);
                    int sx320 = 0, sy256 = 0;
                    map_game_mouse_coords(ren, &cfg, &world, &net, mouse_x, mouse_y, &sx320, &sy256);
                    int hp = -1;
                    if (sy256 >= 0 && sy256 < 103) {
                        hp = (sx320 < 160) ? 0 : 1;
                    } else if (sy256 >= 113 && sy256 < 216) {
                        if (world.num_players == 3) {
                            if (sx320 >= 80 && sx320 < 240) hp = 2;
                        } else {
                            hp = (sx320 < 160) ? 2 : 3;
                        }
                    }
                    if (hp >= 0 && hp < 4 && ((wheel_mask >> hp) & 1U) != 0 && world.players[hp].window_type == 1) {
                        DISPATCH_PLAYER_ACTION(hp, (ev.wheel.y > 0) ? HG_ACT_FORWARD : HG_ACT_BACKWARD);
                    }
                }
            } else if (ev.type == SDL_MOUSEMOTION) {
                s_pointer_is_mouse = (ev.motion.which != SDL_TOUCH_MOUSEID);
                map_mouse_to_640x512(ren, eff_aspect_full, ev.motion.x, ev.motion.y, &mouse_x, &mouse_y);
                if (s_top_hold_btn != HG_TOUCH_TOP_NONE) {
                    /* Cancel 1s hold if finger slides outside the held top-bar button (with comfortable vertical margin) */
                    int chk_y = (mouse_y >= 0 && mouse_y < 38) ? 12 : mouse_y;
                    if (hit_test_game_touch_top_bar(mouse_x, chk_y) != s_top_hold_btn) {
                        s_top_hold_btn = HG_TOUCH_TOP_NONE;
                        hg_viewport_set_touch_bar_hold(HG_TOUCH_TOP_NONE, 0);
                    }
                }
                int y420_m = cfg.aspect_full ? ((mouse_y * 420) / 512) : (mouse_y - (512 - 420) / 2);
                int y424_m = cfg.aspect_full ? ((mouse_y * 424) / 512) : (mouse_y - (512 - 424) / 2);
                if (s_touch_hold_active && s_touch_hold_kind == 20 && scene == 0 && !settings.open) {
                    /* Touch grenade slide aiming: dragging finger vertically adjusts throw range 1..4 */
                    int msx320 = 0, msy256 = 0;
                    map_game_mouse_coords(ren, &cfg, &world, &net, mouse_x, mouse_y, &msx320, &msy256);
                    if (msy256 >= 0 && s_touch_hold_p >= 0 && s_touch_hold_p < 4) {
                        int dy = msy256 - s_touch_hold_sy;
                        if (dy < 0) dy = -dy;
                        if (dy >= 4) s_touch_gren_slid = true;
                        if (s_touch_gren_slid) {
                            int vy_vp = (s_touch_hold_p >= 2) ? 113 : 0;
                            int ly    = msy256 - vy_vp;
                            s_touch_gren_dist = (ly <= 46) ? 3 : ((ly <= 58) ? 2 : ((ly <= 70) ? 1 : 0));
                            world.players[s_touch_hold_p].throw_grenade = (int16_t)s_touch_gren_dist;
                            s_gren_hud_dist[s_touch_hold_p] = s_touch_gren_dist;
                        }
                    }
                } else if (s_touch_hold_active && !s_touch_hold_fired && scene == 0 && !settings.open &&
                           (s_touch_hold_kind == HG_TOUCH_ZONE_INVEN || s_touch_hold_kind == HG_TOUCH_ZONE_ALT_RMB) &&
                           s_touch_hold_p >= 0 && s_touch_hold_p < 4 && world.players[s_touch_hold_p].window_type == 1) {
                    /* Touch inventory drag-scrolling:
                     *   Sliding UP   (mouse_y decreases) -> HG_ACT_BACKWARD (inven_posn++, drags items UPWARDS!)
                     *   Sliding DOWN (mouse_y increases) -> HG_ACT_FORWARD  (inven_posn--, drags items DOWNWARDS!) */
                    int step_y512 = is_large_viewport_active(&cfg, &world, &net) ? 38 : 26;
                    if (!s_touch_inven_dragged) {
                        int init_dy = mouse_y - s_touch_hold_y512;
                        if (init_dy <= -14) {
                            s_touch_inven_dragged  = true;
                            s_touch_inven_anchor_y = s_touch_hold_y512 - 14;
                            DISPATCH_PLAYER_ACTION(s_touch_hold_p, HG_ACT_BACKWARD);
                        } else if (init_dy >= 14) {
                            s_touch_inven_dragged  = true;
                            s_touch_inven_anchor_y = s_touch_hold_y512 + 14;
                            DISPATCH_PLAYER_ACTION(s_touch_hold_p, HG_ACT_FORWARD);
                        }
                    }
                    if (s_touch_inven_dragged) {
                        while (mouse_y - s_touch_inven_anchor_y <= -step_y512) {
                            s_touch_inven_anchor_y -= step_y512;
                            DISPATCH_PLAYER_ACTION(s_touch_hold_p, HG_ACT_BACKWARD);
                        }
                        while (mouse_y - s_touch_inven_anchor_y >= step_y512) {
                            s_touch_inven_anchor_y += step_y512;
                            DISPATCH_PLAYER_ACTION(s_touch_hold_p, HG_ACT_FORWARD);
                        }
                    }
                } else if (settings.open) {
                    hg_settings_handle_hover(&settings, mouse_x, y420_m);
                } else if (scene == 8) {
                    hg_net_gui_handle_hover(&net, mouse_x, y420_m);
                } else if (scene == 4 && s_pointer_is_mouse && s_tap_menu_ticks == 0) {
                    static const int k_y_main[6]  = {125, 179, 233, 287, 287, 287};
                    static const int k_y_train[6] = {125, 169, 213, 257, 301, 301};
                    static const int k_y_act13[6] = {105, 149, 193, 237, 333, 333};
                    static const int k_y_act4[6]  = {105, 149, 193, 237, 281, 333};
                    int sm = (front_submenu >= 0 && front_submenu <= 7) ? front_submenu : 0;
                    const int *item_y = (sm == 6) ? k_y_main : ((sm == 0 || sm == 1 || sm == 7) ? k_y_train : ((sm == 5) ? k_y_act4 : k_y_act13));
                    int cnt = frontend_submenu_count(sm);
                    for (int r = 0; r < cnt; r++) {
                        if (mouse_x >= 50 && mouse_x < 590 && y420_m >= item_y[r] - 2 && y420_m < item_y[r] + 42) {
                            if (menu_choice != r) {
                                menu_choice = r;
                                play_menu_nav_sfx();
                            }
                            break;
                        }
                    }
                } else if (scene == 2 && (!net.active || net.is_host) && (s_pointer_is_mouse || wm_prompt_locn < 0)) {
                    int my = y424_m / 2;
                    int mx = mouse_x;
                    if (mx >= 48 && mx < 48 + 544 && my >= 0 && my < 160 && s_pointer_is_mouse) {
                        wm_cur_x = (wm_cam_x + (mx - 48) / 2) & ~1;
                        wm_cur_y = (wm_cam_y + my) & ~1;
                    }
                }
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                if (ev.button.button == SDL_BUTTON_LEFT && s_top_hold_btn != HG_TOUCH_TOP_NONE) {
                    s_top_hold_btn = HG_TOUCH_TOP_NONE;
                    hg_viewport_set_touch_bar_hold(HG_TOUCH_TOP_NONE, 0);
                }
                if (ev.button.button == SDL_BUTTON_LEFT && s_touch_hold_active) {
                    bool was_fired   = s_touch_hold_fired;
                    bool was_dragged = s_touch_inven_dragged;
                    int  hkind       = s_touch_hold_kind;
                    int  hp_idx      = s_touch_hold_p;
                    int  hsx         = s_touch_hold_sx;
                    int  hsy         = s_touch_hold_sy;
                    s_touch_hold_active   = false;
                    s_touch_hold_fired    = false;
                    s_touch_inven_dragged = false;
                    if (hkind == 20) {
                        int final_d = s_touch_gren_slid ? s_touch_gren_dist : 3;
                        s_touch_gren_slid = false;
                        if (scene == 0 && !settings.open && hp_idx >= 0 && hp_idx < 4 &&
                            !world.players[hp_idx].dead && world.players[hp_idx].window_type == 0) {
                            DISPATCH_PLAYER_ACTION(hp_idx, HG_ACT_THROW_G1 - final_d);
                        }
                    } else if (!was_fired && !was_dragged && scene == 0 && !settings.open &&
                               (hkind == HG_TOUCH_ZONE_CENTER || hkind == HG_TOUCH_ZONE_LOOT ||
                                hkind == HG_TOUCH_ZONE_ALT_RMB || hkind == HG_TOUCH_ZONE_INVEN)) {
                        int u_act = HG_ACT_NONE;
                        int u_p   = hg_map_handle_click_ex(&world, hsx, hsy, false, &scrolly, &u_act);
                        if (u_p >= 0 && u_act != HG_ACT_NONE && net.active) {
                            hg_net_send_game_action(&net, u_p, u_act);
                        }
                    }
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                s_pointer_is_mouse = (ev.button.which != SDL_TOUCH_MOUSEID);
                map_mouse_to_640x512(ren, eff_aspect_full, ev.button.x, ev.button.y, &mouse_x, &mouse_y);
                int y420_c = cfg.aspect_full ? ((mouse_y * 420) / 512) : (mouse_y - (512 - 420) / 2);
                int y424_c = cfg.aspect_full ? ((mouse_y * 424) / 512) : (mouse_y - (512 - 424) / 2);
                int y436_c = cfg.aspect_full ? ((mouse_y * 436) / 512) : (mouse_y - (512 - 436) / 2);
                int y442_c = cfg.aspect_full ? ((mouse_y * 442) / 512) : (mouse_y - (512 - 442) / 2);
                int y400_c = cfg.aspect_full ? ((mouse_y * 400) / 512) : (mouse_y - (512 - 400) / 2);
                if (settings.open) {
                    if (ev.button.button == SDL_BUTTON_RIGHT ||
                        (touch_ui && ev.button.button == SDL_BUTTON_LEFT && mouse_x >= 0 && mouse_x < 68 && y420_c >= 0 && y420_c < 38)) {
                        hg_settings_go_back(&settings);
                        continue;
                    }
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        int sact = hg_settings_handle_click(&settings, &cfg, mouse_x, y420_c);
                        if (sact == HG_SET_ACT_MAINMENU || sact == HG_SET_ACT_DISCONNECT || sact == HG_SET_ACT_WORLDMAP || sact == HG_SET_ACT_LOAD) {
                            const uint8_t *ef_dat = NULL; size_t ef_sz = 0;
                            resolve_fill_backdrop(&assets, &ef_dat, &ef_sz);
                            hg_settings_render(&settings, &cfg, ef_dat, ef_sz,
                                               &assets.lace_fontb, &assets.static_font, assets.phrasebook, fb_menu);
                            if (touch_ui) hg_draw_touch_back_badge(fb_menu, 640, 420, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
                            SDL_UpdateTexture(tex_menu, NULL, fb_menu, 640 * sizeof(uint32_t));
                            last_drawn_tex = tex_menu; last_drawn_h = 420;
                        }
                        if (sact == HG_SET_ACT_MAINMENU) {
                            STOP_INGAME_SOUNDS();
                            RESET_WORLD_FOR_NEW_GAME();
                            pending_act_map = 0;
                            if (net.active) { START_SCENE_FADE(8); }
                            else { front_submenu = 0; menu_choice = 0; chselect_x = 142; chselect_direct = 0; squad_count = 0; START_SCENE_FADE(4); }
                        } else if (sact == HG_SET_ACT_DISCONNECT) {
                            STOP_INGAME_SOUNDS();
                            if (net.active) {
                                if (net.is_host) {
                                    EXEC_HOST_DISCONNECT_AUTOSAVE();
                                    hg_net_send_return_lobby(&net, "Host disconnected - Game Auto-saved by Host.");
                                    hg_net_disconnect(&net);
                                    hg_net_set_status(&net, "Disconnected - Game Auto-saved!");
                                } else {
                                    hg_net_disconnect(&net);
                                    hg_net_set_status(&net, "Disconnected from server - Returned to Lobby.");
                                }
                            }
                            RESET_WORLD_FOR_NEW_GAME();
                            pending_act_map = 0;
                            START_SCENE_FADE(8);
                        } else if (sact == HG_SET_ACT_WORLDMAP) {
                            STOP_INGAME_SOUNDS();
                            int ret_locn = resolve_last_completed_locn(&assets, &world, locn_idx, wm_last_locn);
                            wm_locn = ret_locn; wm_last_locn = ret_locn; locn_idx = ret_locn; wm_prompt_locn = -1;
                            sync_worldmap_pos_to_locn(&assets, wm_locn, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                      &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                            if (net.active && net.is_host) {
                                hg_net_send_goto_wmap(&net, wm_locn, wm_last_locn, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, world.completed_locns);
                            }
                            START_SCENE_FADE(2);
                        }
                        else if (sact == HG_SET_ACT_QUIT) { if (net.active) EXEC_HOST_DISCONNECT_AUTOSAVE(); STOP_INGAME_SOUNDS(); running = false; }
                        else if (sact == HG_SET_ACT_LANG) { scrolly.lang = (int)cfg.language; apply_language_assets(&cfg, &assets, &world); }
                        else if (sact == HG_SET_ACT_SAVE) {
                            if (net.active && !net.is_host) hg_settings_set_status(&settings, "Only the Host can save in Online Multiplayer!");
                            else if (!world.is_training_game) save_game_slot_ex(settings.save_slot, net.active, &world, locn_idx, squad_ids, &scrolly, &settings, &net);
                        }
                        else if (sact == HG_SET_ACT_DELETE) {
                            if (!net.active || net.is_host) delete_game_slot(settings.save_slot, net.active, &settings, &net);
                        }
                        else if (sact == HG_SET_ACT_FULLSCREEN) {
#if !defined(HG_PLATFORM_ANDROID)
                            SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                            SDL_RenderSetLogicalSize(ren, eff_aspect_full ? 0 : 640, eff_aspect_full ? 0 : 512);
#endif
                        }
                        else if (sact == HG_SET_ACT_IMPORT) { want_import_wizard = true; break; }
                    else if (sact == HG_SET_ACT_ASPECT) apply_aspect_ratio(ren, cfg.aspect_full);
                        else if (sact == HG_SET_ACT_RESTART) {
                            STOP_INGAME_SOUNDS();
                            bool was_act = world.is_action_game, was_trn = world.is_training_game, was_cmp = world.is_campaign_game;
                            int rmap = world.map_num;
                            uint32_t rseed = 0x54312142U ^ (uint32_t)SDL_GetTicks();
                            if (rseed == 0) rseed = 0x54312142U;
                            uint8_t saved_comp[32]; memcpy(saved_comp, world.completed_locns, 32);
                            gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                            if (hg_map_load_ex(&cfg, &world, rmap, assets.misc_gfx, assets.misc_gfx_sz,
                                               sq_figs, sq_sz, assets.characters_dat, assets.characters_sz, squad_ids, rseed)) {
                                hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                                hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                                hg_map_set_num_players(&world, num_players);
                                memcpy(world.completed_locns, saved_comp, 32);
                                world.is_action_game   = was_act;
                                world.is_training_game = was_trn;
                                world.is_campaign_game = was_cmp;
                                hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                                world.players[2].name, world.players[3].name);
                                push_map_welcome_msg(&world, &scrolly);
                                sync_scene_audio(0, locn_idx, &assets, &world);
                                if (net.active && net.is_host) {
                                    hg_net_reset_prediction(&net);
                                    hg_net_send_restart_level(&net, rmap, rseed);
                                    broadcast_live_world_sync(&net, &world);
                                }
                            }
                            scene = 0;
                        } else if (sact == HG_SET_ACT_LOAD) {
                            if (!net.active || net.is_host) {
                                STOP_INGAME_SOUNDS();
                                if (load_game_slot_ex(settings.save_slot, net.active, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, &scrolly, &settings, &net)) {
                                    hg_net_reset_prediction(&net);
                                    num_players = world.num_players;
                                    refresh_worldmap_markers(&assets, world.completed_locns);
                                    sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                             &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                    for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k;
                                    START_SCENE_FADE(0);
                                }
                            }
                        }
                    }
                    continue;
                }
                if (scene == 8) {
                    if (touch_ui && ev.button.button == SDL_BUTTON_LEFT && mouse_x >= 0 && mouse_x < 68 && y420_c >= 0 && y420_c < 38) {
                        front_submenu = 0; menu_choice = 2; START_SCENE_FADE(4);
                        continue;
                    }
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        hg_net_gui_handle_hover(&net, mouse_x, y420_c);
                        int gact = hg_net_gui_handle_click(&net, mouse_x, y420_c);
                        if (net.edit_field != 0) {
                            SDL_StartTextInput();
                        }
                        if (gact != 0) {
                            const uint8_t *ef_dat = NULL; size_t ef_sz = 0;
                            resolve_fill_backdrop(&assets, &ef_dat, &ef_sz);
                            hg_net_gui_render(&net, &cfg, ef_dat, ef_sz,
                                              &assets.lace_fontb, &assets.worldmap_font, assets.phrasebook, fb_menu);
                            if (touch_ui) hg_draw_touch_back_badge(fb_menu, 640, 420, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
                            SDL_UpdateTexture(tex_menu, NULL, fb_menu, 640 * sizeof(uint32_t));
                            last_drawn_tex = tex_menu; last_drawn_h = 420;
                        }
                        if (gact == HG_NET_ACT_BACK_MENU) {
                            front_submenu = 0; menu_choice = 2; START_SCENE_FADE(4);
                        } else if (gact == HG_NET_ACT_START_CHSEL) {
                            RESET_WORLD_FOR_NEW_GAME();
                            num_players = net.num_players;
                            pending_gtype = (net.game_mode == 1) ? 2 : 1;
                            pending_act_map = (net.game_mode == 1) ? k_mp_act_maps[net.action_map_idx % 17] : 0;
                            if (pending_act_map == 0) {
                                reset_new_campaign_worldmap(&assets, &world, &locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                            &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                            }
                            chselect_x = 142; chselect_direct = 0; squad_count = 0;
                            START_SCENE_FADE(3);
                        } else if (gact == HG_NET_ACT_START_LOAD) {
                            if (load_game_slot_ex(net.mp_save_slot, true, &cfg, &assets, &world, &locn_idx, squad_ids, sq_figs, sq_sz, &scrolly, &settings, &net)) {
                                hg_net_reset_prediction(&net);
                                num_players = world.num_players;
                                refresh_worldmap_markers(&assets, world.completed_locns);
                                sync_worldmap_after_load(&assets, &world, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                         &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                                for (int k = 0; k < k_num_valid_maps; k++) if (k_valid_maps[k] == world.map_num) map_list_idx = k;
                                START_SCENE_FADE(0);
                            }
                        }
                    } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                        front_submenu = 0; menu_choice = 2; START_SCENE_FADE(4);
                    }
                    continue;
                }
                if (scene == 0) {
                    int top_btn = hit_test_game_touch_top_bar(mouse_x, mouse_y);
                    if (top_btn == HG_TOUCH_TOP_OPTIONS) {
                        OPEN_SETTINGS_MENU(0, HG_OPT_MAIN, false);
                        continue;
                    } else if (top_btn == HG_TOUCH_TOP_QUICKSAVE || top_btn == HG_TOUCH_TOP_QUICKLOAD) {
                        if (allow_ingame_saveload && ev.button.button == SDL_BUTTON_LEFT) {
                            s_top_hold_btn = top_btn;
                            s_top_hold_ms  = SDL_GetTicks64();
                            hg_viewport_set_touch_bar_hold(top_btn, 1);
                            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 36, 260, 0);
                        }
                        continue;
                    }
                    uint8_t local_net_bits = (net.num_players == 1) ? 0x0FU :
                                             ((net.num_players == 2) ? ((net.local_slot == 0) ? 0x03U : 0x0CU) :
                                                                       (uint8_t)(1U << (net.local_slot & 3)));
                    uint8_t mouse_only_mask = net.active
                                              ? ((settings.player_ctrl[0] == HG_CTRL_MOUSE || settings.player_ctrl[0] == HG_CTRL_MOUSE_KB) ? local_net_bits : 0U)
                                              : hg_settings_get_mouse_only_char_mask(&settings, world.num_players);
                    uint8_t touch_only_mask = net.active
                                              ? ((settings.player_ctrl[0] == HG_CTRL_TOUCH) ? local_net_bits : 0U)
                                              : hg_settings_get_touch_char_mask(&settings, world.num_players);
                    bool is_touch_ev = (ev.button.which == SDL_TOUCH_MOUSEID);
#if defined(HG_PLATFORM_ANDROID)
                    uint8_t active_ptr_mask   = is_touch_ev ? touch_only_mask : mouse_only_mask;
                    uint8_t active_touch_mask = is_touch_ev ? touch_only_mask : 0U;
#else
                    uint8_t active_ptr_mask   = is_touch_ev ? touch_only_mask : (uint8_t)(mouse_only_mask | touch_only_mask);
                    uint8_t active_touch_mask = touch_only_mask;
#endif
                    if (active_ptr_mask == 0U) {
                        continue;
                    }
                    if (is_large_viewport_active(&cfg, &world, &net)) {
                        int small_p = hit_test_large_viewport_small_slot(ren, true, &world, &net, mouse_x, mouse_y);
                        if (small_p >= 0) {
                            /* Small viewports only switch active character if controlled by the active pointer/touch player! */
                            if (((active_ptr_mask >> small_p) & 1U) != 0) {
                                if (!net.active || net.num_players == 1) {
                                    world.active_player = small_p;
                                } else if (net.num_players == 2) {
                                    if (net.local_slot == 0) world.active_player  = small_p;
                                    else                     world.active_player2 = small_p;
                                }
                            }
                            continue;
                        }
                    }
                    int sx320 = 0, sy256 = 0;
                    map_game_mouse_coords(ren, &cfg, &world, &net, mouse_x, mouse_y, &sx320, &sy256);
                    if (sx320 >= 0 && sy256 >= 0) {
                        uint8_t prev_m_mask = world.mouse_char_mask;
                        world.mouse_char_mask = active_ptr_mask;
                        int tz_p = -1;
                        int tz = (ev.button.button == SDL_BUTTON_LEFT)
                                 ? hg_map_classify_touch_zone(&world, active_touch_mask, sx320, sy256, &tz_p)
                                 : HG_TOUCH_ZONE_NONE;
                        if (tz == HG_TOUCH_ZONE_CENTER || tz == HG_TOUCH_ZONE_LOOT ||
                            tz == HG_TOUCH_ZONE_ALT_RMB || tz == HG_TOUCH_ZONE_INVEN) {
                            if (world.num_players <= 1) world.active_player = tz_p;
                            else if (world.num_players == 2) {
                                if (tz_p < 2) world.active_player = tz_p; else world.active_player2 = tz_p;
                            }
                            bool is_touch_gren = (tz == HG_TOUCH_ZONE_CENTER && tz_p >= 0 && tz_p < 4 &&
                                                  !world.players[tz_p].dead && world.players[tz_p].window_type == 0 &&
                                                  world.players[tz_p].using_item > 0 && world.items_table &&
                                                  (size_t)world.players[tz_p].using_item * 286 <= world.items_table_sz &&
                                                  world.items_table[(size_t)(world.players[tz_p].using_item - 1) * 286 + 254] == 21 &&
                                                  !hg_map_player_facing_button_or_block(&world, tz_p, NULL, NULL));
                            s_touch_hold_active    = true;
                            s_touch_hold_fired     = false;
                            s_touch_inven_dragged  = false;
                            s_touch_hold_ms        = SDL_GetTicks64();
                            s_touch_hold_kind      = is_touch_gren ? 20 : tz;
                            s_touch_hold_p         = tz_p;
                            s_touch_hold_sx        = sx320;
                            s_touch_hold_sy        = sy256;
                            s_touch_hold_y512      = mouse_y;
                            s_touch_inven_anchor_y = mouse_y;
                            if (is_touch_gren) {
                                s_touch_gren_slid     = false;
                                s_touch_gren_dist     = 3;
                                s_gren_hud_dist[tz_p] = 3;
                            }
                        } else {
                            bool rmb = (ev.button.button == SDL_BUTTON_RIGHT);
                            int c_act = HG_ACT_NONE;
                            int c_p   = hg_map_handle_click_ex(&world, sx320, sy256, rmb, &scrolly, &c_act);
                            if (c_p >= 0 && c_act != HG_ACT_NONE && net.active) {
                                hg_net_send_game_action(&net, c_p, c_act);
                            }
                        }
                        world.mouse_char_mask = prev_m_mask;
                    }
                } else {
                    if (ev.button.button == SDL_BUTTON_LEFT) {
                        if (scene == 7) {
                            (void)y400_c;
                            front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                        } else if (scene == 5) {
                            RESET_WORLD_FOR_NEW_GAME();
                            if (net.active) { START_SCENE_FADE(8); }
                            else { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                        } else if (scene == 6) {
                            bool back_s6 = (touch_ui && mouse_x >= 0 && mouse_x < 68 && y424_c >= 0 && y424_c < 38);
                            if (back_s6 || outro_char >= 23) {
                                RESET_WORLD_FOR_NEW_GAME();
                                if (net.active) { START_SCENE_FADE(8); }
                                else { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                            } else {
                                outro_char = (outro_char + 1) % 24;
                                outro_timer = 0;
                            }
                        } else if (scene == 4 && menu_wipe_y == 0 && s_tap_menu_ticks == 0) {
                            if (touch_ui && mouse_x >= 0 && mouse_x < 68 && y420_c >= 0 && y420_c < 38) {
                                if (front_submenu == 1) { START_MENU_WIPE(6, 0); play_menu_nav_sfx(); }
                                else if (front_submenu >= 2 && front_submenu <= 5) { START_MENU_WIPE(7, 0); play_menu_nav_sfx(); }
                                else if (front_submenu == 7) { START_MENU_WIPE(6, pending_gtype); play_menu_nav_sfx(); }
                                else if (front_submenu == 6) { START_MENU_WIPE(0, 0); play_menu_nav_sfx(); }
                                else if (front_submenu == 0) { running = false; }
                                continue;
                            }
                            static const int k_y_main[6]  = {125, 179, 233, 287, 287, 287};
                            static const int k_y_train[6] = {125, 169, 213, 257, 301, 301};
                            static const int k_y_act13[6] = {105, 149, 193, 237, 333, 333};
                            static const int k_y_act4[6]  = {105, 149, 193, 237, 281, 333};
                            int sm = (front_submenu >= 0 && front_submenu <= 7) ? front_submenu : 0;
                            const int *item_y = (sm == 6) ? k_y_main : ((sm == 0 || sm == 1 || sm == 7) ? k_y_train : ((sm == 5) ? k_y_act4 : k_y_act13));
                            int cnt = frontend_submenu_count(sm);
                            int hit_row = -1;
                            for (int r = 0; r < cnt; r++) {
                                if (mouse_x >= 50 && mouse_x < 590 && y420_c >= item_y[r] - 2 && y420_c < item_y[r] + 42) { hit_row = r; break; }
                            }
                            if (hit_row >= 0) {
                                menu_choice = hit_row;
                                if (s_pointer_is_mouse) {
                                    SDL_Event fake_key;
                                    memset(&fake_key, 0, sizeof(fake_key));
                                    fake_key.type = SDL_KEYDOWN;
                                    fake_key.key.keysym.sym = SDLK_RETURN;
                                    SDL_PushEvent(&fake_key);
                                } else {
                                    /* On touch, visibly show the bounding box snap onto hit_row for 4 ticks (80ms) before activating! */
                                    play_menu_nav_sfx();
                                    s_tap_menu_ticks = 4;
                                }
                            }
                        } else if (scene == 3) {
                            if (touch_ui && mouse_x >= 0 && mouse_x < 68 && y436_c >= 0 && y436_c < 38) {
                                if (net.active) { hg_net_send_return_lobby(&net, "Returned to Lobby."); START_SCENE_FADE(8); }
                                else { front_submenu = (pending_act_map > 0) ? 2 : 7; menu_choice = 0; START_SCENE_FADE(4); }
                                continue;
                            }
                            bool online_mp = net.active;
                            int req_squad = online_mp ? ((net.num_players <= 2) ? 4 : net.num_players) : ((num_players == 3) ? 3 : 4);
                            static const int16_t sx4[4] = {458, 458 + 80, 458, 458 + 80};
                            static const int16_t sy4[4] = {16,  16,       16 + 96, 16 + 96};
                            static const int16_t sx3[3] = {458, 458 + 80, 458 + 40};
                            static const int16_t sy3[3] = {16,  16,       16 + 96};
                            int bot_y = y436_c - 226;
                            bool removed_thumb = false;
                            if (bot_y >= 0 && bot_y < 210) {
                                for (int i = 0; i < req_squad; i++) {
                                    int tx = (req_squad == 3) ? sx3[i] : sx4[i];
                                    int ty = (req_squad == 3) ? sy3[i] : sy4[i];
                                    if (mouse_x >= tx && mouse_x < tx + 64 && bot_y >= ty && bot_y < ty + 88) {
                                        if (online_mp) {
                                            int owner_p = (net.num_players == 1) ? 0 : ((net.num_players == 2) ? (i / 2) : i);
                                            if (owner_p == net.local_slot && net.slots[i].char_locked) {
                                                hg_net_send_chsl_update(&net, i, net.slots[i].char_id, false);
                                            }
                                        } else if (i < squad_count) {
                                            for (int k = i; k < squad_count - 1; k++) {
                                                squad_ids[k] = squad_ids[k + 1];
                                            }
                                            squad_count--;
                                        }
                                        removed_thumb = true;
                                        break;
                                    }
                                }
                            }
                            if (!removed_thumb) {
                                bool all_locked = false;
                                if (online_mp) {
                                    int lcnt = 0;
                                    for (int s = 0; s < req_squad; s++) if (net.slots[s].char_locked) lcnt++;
                                    all_locked = (lcnt >= req_squad);
                                } else {
                                    all_locked = (squad_count >= req_squad);
                                }
                                if ((mouse_x >= 98 && mouse_x < 258) || (all_locked && bot_y >= 0 && mouse_x < 440)) {
                                    SDL_Event fake_key;
                                    memset(&fake_key, 0, sizeof(fake_key));
                                    fake_key.type = SDL_KEYDOWN;
                                    fake_key.key.keysym.sym = SDLK_RETURN;
                                    SDL_PushEvent(&fake_key);
                                } else if (mouse_x < 98) {
                                    if (chselect_direct == 0 && chselect_x > 142) {
                                        chselect_direct = -160;
                                    }
                                } else {
                                    if (chselect_direct == 0 && chselect_x < 1902) {
                                        chselect_direct = 160;
                                    }
                                }
                            }
                        } else if (scene == 2) {
                            if (touch_ui && mouse_x >= 0 && mouse_x < 68 && y424_c >= 0 && y424_c < 38) {
                                if (wm_prompt_locn >= 0 && (!net.active || net.is_host)) {
                                    wm_prompt_locn = -1;
                                    if (net.active && net.is_host) {
                                        hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                    }
                                } else if (net.active) {
                                    hg_net_send_return_lobby(&net, "Returned to Lobby.");
                                    START_SCENE_FADE(8);
                                } else {
                                    front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                                }
                                continue;
                            }
                            if (!net.active || net.is_host) {
                                int my = y424_c / 2;
                                int mx = mouse_x;
                                bool in_map = (mx >= 48 && mx < 48 + 544 && my >= 0 && my < 160);
                                int tap_x = in_map ? ((wm_cam_x + (mx - 48) / 2) & ~1) : wm_cur_x;
                                int tap_y = in_map ? ((wm_cam_y + my) & ~1) : wm_cur_y;
                                int snap_x = tap_x, snap_y = tap_y;
                                int hit = in_map
                                          ? (s_pointer_is_mouse ? worldmap_hit_location(&assets, tap_x, tap_y)
                                                                : worldmap_hit_location_touch(&assets, tap_x, tap_y, &snap_x, &snap_y))
                                          : -1;
                                if (wm_prompt_locn >= 0) {
                                    /* Prompt active: tapping the same location again re-explores it; tapping elsewhere moves there! */
                                    if (in_map && hit == wm_prompt_locn) {
                                        wm_last_locn   = wm_locn;
                                        wm_locn        = wm_prompt_locn;
                                        locn_idx       = wm_prompt_locn;
                                        wm_prompt_locn = -1;
                                        if (net.active && net.is_host) hg_net_send_wmap_launch(&net, locn_idx, false, 0);
                                        START_SCENE_FADE(1);
                                    } else {
                                        wm_locn        = wm_prompt_locn;
                                        wm_last_locn   = wm_locn;
                                        locn_idx       = wm_locn;
                                        wm_prompt_locn = -1;
                                        if (assets.locations_dat && wm_locn >= 0 && wm_locn <= 20) {
                                            wm_cur_x = (int)hg_be16(assets.locations_dat + wm_locn * 542 + 0) & ~1;
                                            wm_cur_y = (int)hg_be16(assets.locations_dat + wm_locn * 542 + 2) & ~1;
                                        }
                                        if (net.active && net.is_host) {
                                            hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                        }
                                    }
                                } else if (in_map) {
                                    wm_cur_x = (hit >= 0) ? snap_x : tap_x;
                                    wm_cur_y = (hit >= 0) ? snap_y : tap_y;
                                    if (wm_cur_x < 18) wm_cur_x = 18; else if (wm_cur_x > 474) wm_cur_x = 474;
                                    if (wm_cur_y < 8)  wm_cur_y = 8;  else if (wm_cur_y > 376) wm_cur_y = 376;
                                    if (hit >= 0 && worldmap_is_valid_choice(&assets, wm_locn, hit)) {
                                        bool done = (hit < 32 && world.completed_locns[hit] != 0) || (hit == 12);
                                        if (done) {
                                            if (hit == 12) {
                                                wm_locn = 12; wm_last_locn = 12; locn_idx = 12;
                                            } else {
                                                wm_prompt_locn = hit;
                                            }
                                            if (net.active && net.is_host) {
                                                hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                            }
                                        } else {
                                            wm_last_locn = wm_locn;
                                            wm_locn      = hit;
                                            locn_idx     = hit;
                                            if (net.active && net.is_host) hg_net_send_wmap_launch(&net, locn_idx, false, 0);
                                            START_SCENE_FADE(1);
                                        }
                                    } else if (net.active && net.is_host) {
                                        hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                    }
                                }
                            }
                        } else {
                            /* Scene 1: top-left Back returns to World Map; tapping anywhere else launches mission */
                            if (touch_ui && mouse_x >= 0 && mouse_x < 68 && y442_c >= 0 && y442_c < 38) {
                                if (!net.active || net.is_host) {
                                    wm_locn = wm_last_locn; locn_idx = wm_last_locn; wm_prompt_locn = -1;
                                    if (net.active && net.is_host) {
                                        hg_net_send_goto_wmap(&net, wm_locn, wm_last_locn, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, world.completed_locns);
                                    }
                                    START_SCENE_FADE(2);
                                }
                            } else {
                                LAUNCH_BRIEFING_TO_GAME();
                            }
                        }
                    } else if (ev.button.button == SDL_BUTTON_RIGHT) {
                        if (scene == 7) {
                            front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                        } else if (scene == 3) {
                            if (net.active) {
                                int req_squad = (net.num_players <= 2) ? 4 : net.num_players;
                                int unlock_s = -1;
                                for (int s = req_squad - 1; s >= 0; s--) {
                                    int owner_p = (net.num_players == 1) ? 0 : ((net.num_players == 2) ? (s / 2) : s);
                                    if (owner_p == net.local_slot && net.slots[s].char_locked) { unlock_s = s; break; }
                                }
                                if (unlock_s >= 0) hg_net_send_chsl_update(&net, unlock_s, net.slots[unlock_s].char_id, false);
                            } else if (squad_count > 0) {
                                squad_count--;
                            }
                        } else if (scene == 4 && front_submenu == 1) {
                            START_MENU_WIPE(6, 0); play_menu_nav_sfx();
                        } else if (scene == 4 && front_submenu >= 2 && front_submenu <= 5) {
                            START_MENU_WIPE(7, 0); play_menu_nav_sfx();
                        } else if (scene == 4 && front_submenu == 7) {
                            START_MENU_WIPE(6, pending_gtype); play_menu_nav_sfx();
                        } else if (scene == 4 && front_submenu == 6) {
                            START_MENU_WIPE(0, 0); play_menu_nav_sfx();
                        } else if (scene == 5 || scene == 6) {
                            if (net.active) { START_SCENE_FADE(8); }
                            else { front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4); }
                        } else if (scene == 1) {
                            LAUNCH_BRIEFING_TO_GAME();
                        } else if (scene == 2) {
                            if (wm_prompt_locn >= 0 && (!net.active || net.is_host)) {
                                wm_locn        = wm_prompt_locn;
                                wm_last_locn   = wm_locn;
                                locn_idx       = wm_locn;
                                wm_prompt_locn = -1;
                                if (net.active && net.is_host) {
                                    hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                                }
                            } else if (net.active) {
                                hg_net_send_return_lobby(&net, "Returned to Lobby.");
                                START_SCENE_FADE(8);
                            } else {
                                front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                            }
                        }
                    }
                }
            }
        }

        if (want_import_wizard) {
            hg_audio_stop_music();
            hg_audio_stop_all_sfx();
            hg_audio_stop_ambient();
            bool any_dirty = false;
            bool step_dirty = false;
            int mres = run_setup_wizard_modal(ren, tex_game_large, fb_game_large, &cfg, true,
                                              want_import_drop[0] ? want_import_drop : NULL, &step_dirty);
            any_dirty |= step_dirty;
            while (mres != 0 && !hg_importer_has_valid_assets(cfg.assets_root, NULL)) {
                step_dirty = false;
                mres = run_setup_wizard_modal(ren, tex_game_large, fb_game_large, &cfg, false, NULL, &step_dirty);
                any_dirty |= step_dirty;
            }
            if (mres == 0) {
                running = false;
            } else if (any_dirty) {
                settings.open = false;
                fade_dir = 0; fade_alpha = 0; fade_target = -1; last_drawn_tex = NULL;
                memset(&lv_anim, 0, sizeof(lv_anim));
                hg_audio_stop_music();
                hg_audio_stop_all_sfx();
                hg_audio_stop_ambient();
                hg_audio_set_banks(NULL, 0, NULL, 0, NULL, 0);
                hg_map_free(&world);
                free_demo_assets(&assets);
                memset(&assets, 0, sizeof(assets));
                memset(&world, 0, sizeof(world));
                if (load_demo_assets(&cfg, &assets)) {
                    gather_squad_figs(&assets, squad_ids, sq_figs, sq_sz);
                    if (hg_map_load(&cfg, &world, k_valid_maps[map_list_idx],
                                    assets.misc_gfx, assets.misc_gfx_sz,
                                    sq_figs, sq_sz,
                                    assets.characters_dat, assets.characters_sz, squad_ids)) {
                        hg_map_bind_game_fast(&world, assets.game_fast, assets.game_fast_sz);
                        hg_map_bind_game_chip(&world, assets.game_chip, assets.game_chip_sz);
                    }
                    hg_audio_set_banks(assets.game_chip, assets.game_chip_sz,
                                       assets.game_fast, assets.game_fast_sz,
                                       assets.extra_sfx, assets.extra_sfx_sz);
                    hg_net_set_asset_hash(&net, hg_assets_compute_hash(&cfg));
                    scrolly.lang = (int)cfg.language;
                    apply_language_assets(&cfg, &assets, &world);
                    hg_scrolly_init(&scrolly, world.players[0].name, world.players[1].name,
                                    world.players[2].name, world.players[3].name);
                    RESET_WORLD_FOR_NEW_GAME();
                    front_submenu = 0; menu_choice = 0; pending_act_map = 0;
                    chselect_x = 142; chselect_direct = 0; squad_count = 0;
                    scene = assets.intro.loaded ? 7 : 4;
                    prev_scene = -1;
                    sync_scene_audio(scene, locn_idx, &assets, &world);
                } else {
                    running = false;
                }
            } else {
                prev_scene = -1;
            }
            continue;
        }

        {
            static int s_prev_text_edit = 0;
            if (scene != 8 && net.edit_field != 0) {
                net.edit_field = 0;
            }
            int cur_text_edit = (scene == 8 && !settings.open && fade_dir == 0) ? net.edit_field : 0;
            if (cur_text_edit != 0 && cur_text_edit != s_prev_text_edit) {
                SDL_StartTextInput();
            } else if (cur_text_edit == 0 && s_prev_text_edit != 0) {
                SDL_StopTextInput();
            }
            s_prev_text_edit = cur_text_edit;
        }

        if (net.active) {
            uint8_t lbits = (net.num_players == 1) ? 0x0FU :
                            ((net.num_players == 2) ? ((net.local_slot == 0) ? 0x03U : 0x0CU) :
                                                      (uint8_t)(1U << (net.local_slot & 3)));
            bool ptr_ctrl = (settings.player_ctrl[0] == HG_CTRL_MOUSE ||
                             settings.player_ctrl[0] == HG_CTRL_MOUSE_KB ||
                             settings.player_ctrl[0] == HG_CTRL_TOUCH);
            world.mouse_char_mask = ptr_ctrl ? lbits : 0U;
        } else {
            world.mouse_char_mask = hg_settings_get_mouse_char_mask(&settings, world.num_players);
        }
        update_large_viewport_anim(ren, true, &lv_anim, &world, &net, false);

        if (scene != prev_scene || (scene == 1 && locn_idx != prev_locn)) {
            sync_scene_audio(scene, locn_idx, &assets, &world);
            prev_scene = scene;
            prev_locn  = locn_idx;
        }

        /* 50.0 Hz PAL real-time accumulator driven by sub-microsecond performance counter */
        uint64_t frame_start_pc = SDL_GetPerformanceCounter();
        static uint64_t s_perf_freq = 0;
        static uint64_t s_last_pc   = 0;
        if (s_perf_freq == 0) s_perf_freq = SDL_GetPerformanceFrequency();
        if (s_last_pc == 0)   s_last_pc   = frame_start_pc;
        double dt_ms = (s_perf_freq > 0)
            ? ((double)(frame_start_pc - s_last_pc) * 1000.0 / (double)s_perf_freq)
            : 0.0;
        s_last_pc = frame_start_pc;
        (void)last_ms;
        if (dt_ms < 0.0)   dt_ms = 0.0;
        if (dt_ms > 200.0) dt_ms = 200.0;
        accum_ms += dt_ms;

        const Uint8 *ks = SDL_GetKeyboardState(NULL);
        while (accum_ms >= 20.0) {
            accum_ms -= 20.0;
            tick++;
            update_large_viewport_anim(ren, true, &lv_anim, &world, &net, true);
            /* Step screen fade-out / fade-in transition (do NOT refresh to next screen until fade-out completes!) */
            if (fade_dir > 0) {
                fade_alpha += 32;
                if (fade_alpha >= 255) {
                    fade_alpha = 255;
                    if (fade_target >= 0) {
                        if (fade_target == 3) {
                            chselect_x = 142;
                            chselect_direct = 0;
                            squad_count = 0;
                        }
                        scene = fade_target;
                        fade_target = -1;
                    }
                    fade_dir = -1;
                }
            } else if (fade_dir < 0) {
                fade_alpha -= 32;
                if (fade_alpha <= 0) {
                    fade_alpha = 0;
                    fade_dir   = 0;
                }
            }
            /* Step touch menu highlight feedback countdown so tapped row visibly highlights before activating */
            if (s_tap_menu_ticks > 0) {
                if (scene != 4 || settings.open || menu_wipe_y != 0) {
                    s_tap_menu_ticks = 0;
                } else {
                    s_tap_menu_ticks--;
                    if (s_tap_menu_ticks == 0) {
                        SDL_Event fake_key;
                        memset(&fake_key, 0, sizeof(fake_key));
                        fake_key.type = SDL_KEYDOWN;
                        fake_key.key.keysym.sym = SDLK_RETURN;
                        SDL_PushEvent(&fake_key);
                    }
                }
            }
            /* Step Front-End scan_rock Copper gradient wipe transition (Front.s:718-750):
             * Slide Copper bar from top (46) to bottom (408) cleaning old menu to rock, THEN switch to next menu! */
            if (scene == 4 && menu_wipe_y > 0) {
                menu_wipe_y += 18;
                if (menu_wipe_y >= 408) {
                    menu_wipe_y = 0;
                    if (menu_wipe_sm >= 0) {
                        front_submenu = menu_wipe_sm;
                        menu_choice   = menu_wipe_ch;
                        menu_wipe_sm  = -1;
                    }
                }
            }
            /* In Online Multiplayer (net.active), opening the Options screen does NOT pause the game! */
            if (settings.open && !net.active) continue;
            hg_scrolly_tick(&scrolly, &assets.game_font);
            if (scene != 0 || settings.open) {
                if (scene != 0) s_rumble_init = false;
                for (int i = 0; i < 4; i++) {
                    s_kb_gren_hold[i]      = false;
                    s_pad_btn_gren_hold[i] = false;
                    s_gren_aiming[i]       = false;
                    s_gren_aim_char[i]     = -1;
                    if (s_pad_rumbling[i] && pads[i]) {
                        SDL_GameControllerRumble(pads[i], 0, 0, 0);
                        s_pad_rumbling[i] = false;
                    }
                }
            }
            if (scene == 0) {
                /* 50Hz Keyboard & Digital-Button Fire Hold Grenade Range Cycling (50 ticks = 1.0s per step: 1,2,3,4,3,2,1,2,3,4...) */
                static const int k_gren_bounce[6] = {0, 1, 2, 3, 2, 1};
                const Uint8 *kstate_g = SDL_GetKeyboardState(NULL);
                int match_np_g = net.active ? 1 : world.num_players;
                for (int khp = 0; khp < 4; khp++) {
                    if (s_kb_gren_hold[khp]) {
                        int kc = s_kb_gren_char[khp];
                        SDL_Scancode gsc = SDL_GetScancodeFromKey(s_kb_gren_sym[khp]);
                        bool key_still_down = (kstate_g && gsc != SDL_SCANCODE_UNKNOWN) ? (kstate_g[gsc] != 0) : true;
                        bool valid = key_still_down && (kc >= 0 && kc < 4 && !world.players[kc].dead &&
                                      world.players[kc].window_type == 0 && world.players[kc].using_item > 0 &&
                                      world.items_table && (size_t)world.players[kc].using_item * 286 <= world.items_table_sz &&
                                      world.items_table[(size_t)(world.players[kc].using_item - 1) * 286 + 254] == 21 &&
                                      !hg_map_player_facing_button_or_block(&world, kc, NULL, NULL));
                        if (!valid) {
                            s_kb_gren_hold[khp] = false;
                        } else {
                            s_kb_gren_ticks[khp]++;
                            if (s_kb_gren_ticks[khp] < 50) {
                                /* < 1.0s hold: inform player that releasing now throws at Max Range (Range 4, sprite 18) */
                                s_gren_hud_dist[kc] = 3;
                            } else {
                                int step_d = k_gren_bounce[((s_kb_gren_ticks[khp] - 50) / 50) % 6];
                                world.players[kc].throw_grenade = (int16_t)step_d;
                                s_gren_hud_dist[kc] = step_d;
                                if (((s_kb_gren_ticks[khp] - 50) % 50) == 0) {
                                    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 32, 240, 0);
                                }
                            }
                        }
                    }
                    if (s_pad_btn_gren_hold[khp]) {
                        int pc = s_pad_btn_gren_char[khp];
                        bool valid = (pc >= 0 && pc < 4 && !world.players[pc].dead &&
                                      world.players[pc].window_type == 0 && world.players[pc].using_item > 0 &&
                                      world.items_table && (size_t)world.players[pc].using_item * 286 <= world.items_table_sz &&
                                      world.items_table[(size_t)(world.players[pc].using_item - 1) * 286 + 254] == 21 &&
                                      !hg_map_player_facing_button_or_block(&world, pc, NULL, NULL));
                        if (!valid) {
                            s_pad_btn_gren_hold[khp] = false;
                        } else {
                            s_pad_btn_gren_tks[khp]++;
                            if (s_pad_btn_gren_tks[khp] < 50) {
                                /* < 1.0s hold: inform player that releasing now throws at Max Range (Range 4, sprite 18) */
                                s_gren_hud_dist[pc] = 3;
                            } else {
                                int step_d = k_gren_bounce[((s_pad_btn_gren_tks[khp] - 50) / 50) % 6];
                                world.players[pc].throw_grenade = (int16_t)step_d;
                                s_gren_hud_dist[pc] = step_d;
                                if (((s_pad_btn_gren_tks[khp] - 50) % 50) == 0) {
                                    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 32, 240, 0);
                                    if (pads[khp] && hg_settings_get_pad_owner_strict(&settings, khp, match_np_g) >= 0) {
                                        SDL_GameControllerRumble(pads[khp], 0x1800, 0x3000, 25);
                                        s_pad_rumbling[khp] = true;
                                    }
                                }
                            }
                        }
                    }
                }
                /* 50Hz Gamepad Analog Pad Grenade Range Selection (Y-axis sets range 1..4 while pushed forward; releasing cancels/adjusts; L3/R3 stick press throws!) */
                {
                    for (int g = 0; g < 4; g++) {
                        if (g >= num_gamepads || !pads[g]) {
                            s_gren_aiming[g]   = false;
                            s_gren_aim_char[g] = -1;
                            continue;
                        }
                        int ghp = hg_settings_match_pad_human(&settings, g, match_np_g);
                        if (ghp < 0) {
                            s_gren_aiming[g]   = false;
                            s_gren_aim_char[g] = -1;
                            continue;
                        }
                        int gtc = 0;
                        if (net.active) {
                            if (net.num_players == 1)      gtc = world.active_player;
                            else if (net.num_players == 2) gtc = (net.local_slot == 0) ? world.active_player : world.active_player2;
                            else                           gtc = net.local_slot;
                        } else if (world.num_players == 1) gtc = world.active_player;
                        else if (world.num_players == 2)   gtc = (ghp == 0) ? world.active_player : world.active_player2;
                        else                               gtc = ghp;

                        bool has_gren = (gtc >= 0 && gtc < 4 && !world.players[gtc].dead &&
                                         world.players[gtc].window_type == 0 && world.players[gtc].using_item > 0 &&
                                         world.items_table && (size_t)world.players[gtc].using_item * 286 <= world.items_table_sz &&
                                         world.items_table[(size_t)(world.players[gtc].using_item - 1) * 286 + 254] == 21 &&
                                         !hg_map_player_facing_button_or_block(&world, gtc, NULL, NULL));
                        if (!has_gren) {
                            s_gren_aiming[g]   = false;
                            s_gren_aim_char[g] = -1;
                            continue;
                        }

                        int fbind     = hg_settings_get_pad_bind(&settings, ghp, HG_BIND_ACTIVATE);
                        int fbind_alt = hg_settings_get_pad_bind_alt(&settings, ghp, HG_BIND_ACTIVATE);
                        int amt = 0;
                        int8_t stick_id = 0; /* 1 = Left Analog Y-Axis (L3 throws), 2 = Right Analog Y-Axis (R3 throws) */
                        if (fbind == HG_PAD_AXIS_LU)           { amt = (s_pad_ly[g] < 0) ? -s_pad_ly[g] : 0; stick_id = 1; }
                        else if (fbind == HG_PAD_AXIS_LD)      { amt = (s_pad_ly[g] > 0) ?  s_pad_ly[g] : 0; stick_id = 1; }
                        else if (fbind == HG_PAD_AXIS_RU)      { amt = (s_pad_ry[g] < 0) ? -s_pad_ry[g] : 0; stick_id = 2; }
                        else if (fbind == HG_PAD_AXIS_RD)      { amt = (s_pad_ry[g] > 0) ?  s_pad_ry[g] : 0; stick_id = 2; }
                        if (stick_id == 0) {
                            if (fbind_alt == HG_PAD_AXIS_LU)      { amt = (s_pad_ly[g] < 0) ? -s_pad_ly[g] : 0; stick_id = 1; }
                            else if (fbind_alt == HG_PAD_AXIS_LD) { amt = (s_pad_ly[g] > 0) ?  s_pad_ly[g] : 0; stick_id = 1; }
                            else if (fbind_alt == HG_PAD_AXIS_RU) { amt = (s_pad_ry[g] < 0) ? -s_pad_ry[g] : 0; stick_id = 2; }
                            else if (fbind_alt == HG_PAD_AXIS_RD) { amt = (s_pad_ry[g] > 0) ?  s_pad_ry[g] : 0; stick_id = 2; }
                        }

                        if (stick_id != 0 && amt >= 4500) {
                            int dist = (amt < 11500) ? 0 : ((amt < 18500) ? 1 : ((amt < 25500) ? 2 : 3));
                            s_gren_aiming[g]   = true;
                            s_gren_aim_char[g] = gtc;
                            world.players[gtc].throw_grenade = (int16_t)dist;
                            s_gren_hud_dist[gtc] = dist;
                        } else {
                            /* Releasing the analog pad never throws and hides the range icon immediately */
                            s_gren_aiming[g]   = false;
                            s_gren_aim_char[g] = -1;
                        }
                    }
                }

                hg_map_tick_50hz(&world, tick, &scrolly);

                /* 50Hz Gamepad Haptic / Vibration Feedback:
                 * Vibrates ONLY if an active human player explicitly uses that controller (Gamepad 1..4) AND rumble criteria are met! */
                if (num_gamepads > 0) {
                    int match_np_r = net.active ? 1 : world.num_players;
                    for (int g = 0; g < num_gamepads && g < 4; g++) {
                        if (s_pad_rumbling[g] && pads[g] && hg_settings_get_pad_owner_strict(&settings, g, match_np_r) < 0) {
                            SDL_GameControllerRumble(pads[g], 0, 0, 0);
                            s_pad_rumbling[g] = false;
                        }
                    }
                    if (!s_rumble_init || world.map_num != s_rumble_map_num || fade_dir != 0) {
                        s_rumble_init    = true;
                        s_rumble_map_num = world.map_num;
                        s_prev_shake     = world.shake_power;
                        for (int c = 0; c < 4; c++) {
                            s_prev_fit[c]       = world.players[c].fitness;
                            s_prev_dead[c]      = world.players[c].dead;
                            s_prev_fire_anim[c] = world.players[c].fire_anim;
                            s_prev_fire_dur[c]  = world.players[c].fire_duration;
                        }
                    } else {
                        uint64_t rnow = SDL_GetTicks64();
                        /* 1. Grenade / Mine / Explosion Screen Shake (shake_power counts up from 17/20 to 40) */
                        if (world.shake_power > 0 && (s_prev_shake == 0 || world.shake_power < s_prev_shake)) {
                            for (int g = 0; g < num_gamepads && g < 4; g++) {
                                if (pads[g] && hg_settings_get_pad_owner_strict(&settings, g, match_np_r) >= 0) {
                                    SDL_GameControllerRumble(pads[g], 0xF800, 0xC000, 550);
                                    s_pad_strong_end[g] = rnow + 550ULL;
                                    s_pad_rumbling[g]   = true;
                                }
                            }
                        }
                        /* 2. Per-character Fitness Decrease, Death, and Weapon-Specific Active Fire Vibration */
                        int max_cp_r = (world.num_players == 3) ? 3 : 4;
                        for (int c = 0; c < max_cp_r; c++) {
                            const HG_PlayerState *rps = &world.players[c];
                            bool died_now = (rps->dead && !s_prev_dead[c]);
                            uint16_t fit_drop = (!rps->dead && rps->fitness < s_prev_fit[c])
                                                ? (uint16_t)(s_prev_fit[c] - rps->fitness) : 0;
                            bool shot_started = (rps->fire_anim > 0 && (s_prev_fire_anim[c] == 0 || rps->fire_duration > s_prev_fire_dur[c]));
                            bool firing_active = (rps->fire_anim > 0 && rps->fire_duration > 0);
                            if (died_now || fit_drop >= 80 || shot_started || firing_active) {
                                /* Compute weapon-type-specific vibration strength & duration */
                                uint16_t w_lo = 0x4800, w_hi = 0x7400;
                                uint32_t w_dur = 95;
                                bool     w_sustained = false;
                                if (rps->using_item > 0 && world.items_table && (size_t)rps->using_item * 286 <= world.items_table_sz) {
                                    const uint8_t *wit = world.items_table + (size_t)(rps->using_item - 1) * 286;
                                    uint8_t ucat = wit[254];
                                    uint8_t fanm = wit[264];
                                    int8_t  rdur = (int8_t)wit[265];
                                    uint8_t udmg = wit[285];
                                    if (ucat == 20 || ucat == 16) {
                                        /* Grenade Launcher / Heavy Fireball & Rocket Launchers */
                                        w_lo = 0xEA00; w_hi = 0x9800; w_dur = 320;
                                    } else if (ucat == 15) {
                                        /* Flamethrower: sustained roaring flame vibration */
                                        w_lo = 0x7400; w_hi = 0xA000; w_dur = 240;
                                        w_sustained = true;
                                    } else if (rdur <= 2 && (udmg >= 32 || fanm >= 3)) {
                                        /* Heavy Shotgun / Cannon / High-Power Plasma */
                                        w_lo = 0xD400; w_hi = 0xA800; w_dur = 235;
                                    } else if (rdur >= 3) {
                                        /* Automatic SMG / Assault Rifle / Pulse / Minigun: duration scales with burst length & stays active while firing */
                                        uint32_t bms = (uint32_t)rdur * 75U;
                                        if (bms < 150U) bms = 150U;
                                        if (bms > 480U) bms = 480U;
                                        w_lo = (udmg >= 18 || fanm >= 2) ? 0x8000 : 0x5800;
                                        w_hi = (udmg >= 18 || fanm >= 2) ? 0xB800 : 0x8800;
                                        w_dur = bms;
                                        w_sustained = true;
                                    } else if (udmg >= 16) {
                                        /* Medium Pistol / Carbine / Laser */
                                        w_lo = 0x6400; w_hi = 0x8C00; w_dur = 135;
                                    }
                                }
                                for (int g = 0; g < num_gamepads && g < 4; g++) {
                                    if (!pads[g]) continue;
                                    int rhp = hg_settings_get_pad_owner_strict(&settings, g, match_np_r);
                                    if (rhp < 0) continue;
                                    bool owns_c   = false;
                                    bool active_c = false;
                                    if (net.active) {
                                        if (net.num_players == 1) {
                                            owns_c   = (c == world.active_player || died_now || fit_drop >= 1200);
                                            active_c = (c == world.active_player);
                                        } else if (net.num_players == 2) {
                                            owns_c   = (net.local_slot == 0) ? (c < 2) : (c >= 2);
                                            active_c = (c == ((net.local_slot == 0) ? world.active_player : world.active_player2));
                                        } else {
                                            owns_c   = (c == net.local_slot);
                                            active_c = owns_c;
                                        }
                                    } else if (world.num_players == 1) {
                                        owns_c   = (c == world.active_player || died_now || fit_drop >= 1200);
                                        active_c = (c == world.active_player);
                                    } else if (world.num_players == 2) {
                                        owns_c   = (rhp == 0) ? (c < 2) : (c >= 2);
                                        active_c = (c == ((rhp == 0) ? world.active_player : world.active_player2));
                                    } else {
                                        owns_c   = (c == rhp);
                                        active_c = owns_c;
                                    }
                                    if (!owns_c) continue;
                                    if (died_now) {
                                        SDL_GameControllerRumble(pads[g], 0xFFFF, 0xFFFF, 950);
                                        s_pad_strong_end[g] = rnow + 950ULL;
                                        s_pad_rumbling[g]   = true;
                                    } else if (fit_drop >= 3500) {
                                        SDL_GameControllerRumble(pads[g], 0xE800, 0xC800, 520);
                                        s_pad_strong_end[g] = rnow + 520ULL;
                                        s_pad_rumbling[g]   = true;
                                    } else if (fit_drop >= 80 && rnow >= s_pad_dmg_cd_end[g]) {
                                        SDL_GameControllerRumble(pads[g], 0x9800, 0xB800, 360);
                                        s_pad_strong_end[g] = rnow + 360ULL;
                                        s_pad_dmg_cd_end[g] = rnow + 320ULL;
                                        s_pad_rumbling[g]   = true;
                                    } else if (active_c && rnow >= s_pad_strong_end[g]) {
                                        if (shot_started) {
                                            SDL_GameControllerRumble(pads[g], w_lo, w_hi, w_dur);
                                            s_pad_fire_next[g] = rnow + 65ULL;
                                            s_pad_rumbling[g]  = true;
                                        } else if (firing_active && w_sustained && rnow >= s_pad_fire_next[g]) {
                                            uint32_t rem_ms = (uint32_t)rps->fire_duration * 80U;
                                            if (rem_ms < 90U) rem_ms = 90U;
                                            if (rem_ms > w_dur) rem_ms = w_dur;
                                            SDL_GameControllerRumble(pads[g], w_lo, w_hi, rem_ms);
                                            s_pad_fire_next[g] = rnow + 65ULL;
                                            s_pad_rumbling[g]  = true;
                                        }
                                    }
                                }
                            }
                            s_prev_fit[c]       = rps->fitness;
                            s_prev_dead[c]      = rps->dead;
                            s_prev_fire_anim[c] = rps->fire_anim;
                            s_prev_fire_dur[c]  = rps->fire_duration;
                        }
                        s_prev_shake = world.shake_power;
                    }
                }
                /* Authoritative Host World Sync in Online Multiplayer:
                 * sync immediately whenever lift_timer wraps to 0 (right after tick_lifts steps any elevator!)
                 * or periodically every 20 ticks (0.4s) to keep elevators, buttons, and map_data1/2/3 in lockstep! */
                if (net.active && net.is_host && (host_sync_urgent || world.lift_timer == 0 || (tick % 20) == 0)) {
                    host_sync_urgent = false;
                    broadcast_live_world_sync(&net, &world);
                }
                if (world.action_time_up) {
                    world.action_time_up = false;
                    START_SCENE_FADE(5);
                } else if (world.all_dead) {
                    /* All mercenaries killed -> transition to Death Sequence (Scene 5)! (Main.s:240, 447) */
                    world.all_dead = false;
                    START_SCENE_FADE(5);
                } else if (world.mission_complete) {
                    /* All living mercenaries reached the Level Exit (window_type == 7)! (Main.s:519-520, WorldMap.s:136-138) */
                    world.mission_complete = false;
                    if (locn_idx >= 0 && locn_idx < 32) {
                        world.completed_locns[locn_idx] = 0xFFU;
                        refresh_worldmap_markers(&assets, world.completed_locns);
                    }
                    if (!world.is_campaign_game || locn_idx >= 21) {
                        /* Training / Short Action standalone mission completed -> return to Lobby (if Online MP) or Main Menu (Scene 4)! */
                        if (net.active) {
                            hg_net_send_return_lobby(&net, "Mission Completed! Returned to Lobby.");
                            START_SCENE_FADE(8);
                        } else {
                            front_submenu = 0;
                            menu_choice   = 0;
                            START_SCENE_FADE(4);
                        }
                    } else if (locn_idx == 20) {
                        /* Final Campaign Mission (Spaceport Map 21) completed -> Victory End Sequence (Scene 6)! */
                        outro_char  = 0;
                        outro_timer = 0;
                        START_SCENE_FADE(6);
                    } else {
                        sync_worldmap_pos_to_locn(&assets, locn_idx, &wm_locn, &wm_last_locn, &wm_prompt_locn,
                                                  &wm_cur_x, &wm_cur_y, &wm_cam_x, &wm_cam_y);
                        if (net.active && net.is_host) {
                            hg_net_send_goto_wmap(&net, wm_locn, wm_last_locn, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, world.completed_locns);
                        }
                        static const uint8_t done_msg[] = "\x01MISSION ACCOMPLISHED! RETURNING TO GRAVEYARD WORLD MAP.   ";
                        hg_scrolly_push_msg(&scrolly, done_msg);
                        START_SCENE_FADE(2); /* Transition back to World Map */
                    }
                }
            } else if (scene == 7) {
                hg_intro_tick_50hz(&assets.intro, &cfg);
                if (assets.intro.finished) {
                    front_submenu = 0; menu_choice = 0; START_SCENE_FADE(4);
                }
            } else if (scene == 6) {
                outro_timer++;
                int limit = ((outro_char & 1) == 0) ? 250 : 1000;
                if (outro_timer >= limit) {
                    outro_timer = 0;
                    if (net.active && outro_char == 23) {
                        /* End Sequence finished in Online Multiplayer -> return to Lobby! */
                        START_SCENE_FADE(8);
                    } else {
                        outro_char = (outro_char + 1) % 24;
                    }
                }
            } else if (scene == 2 && wm_prompt_locn < 0 && (!net.active || net.is_host)) {
                /* Authentic WorldMap.s smooth arrow scrolling (+-2 map units/tick, even-aligned) & zero-stutter camera follow! */
                int old_cx = wm_cur_x, old_cy = wm_cur_y;
                bool pad_l = (num_gamepads > 0) && (s_pad_lx[0] < -12000 || (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_LEFT)));
                bool pad_r = (num_gamepads > 0) && (s_pad_lx[0] >  12000 || (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_RIGHT)));
                bool pad_u = (num_gamepads > 0) && (s_pad_ly[0] < -12000 || (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_UP)));
                bool pad_d = (num_gamepads > 0) && (s_pad_ly[0] >  12000 || (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_DOWN)));
                if (ks[SDL_SCANCODE_LEFT]  || ks[SDL_SCANCODE_A] || pad_l) wm_cur_x -= 2;
                if (ks[SDL_SCANCODE_RIGHT] || ks[SDL_SCANCODE_D] || pad_r) wm_cur_x += 2;
                if (ks[SDL_SCANCODE_UP]    || ks[SDL_SCANCODE_W] || pad_u) wm_cur_y -= 2;
                if (ks[SDL_SCANCODE_DOWN]  || ks[SDL_SCANCODE_S] || pad_d) wm_cur_y += 2;
                wm_cur_x &= ~1;
                wm_cur_y &= ~1;
                if (wm_cur_x < 18)  wm_cur_x = 18;
                if (wm_cur_x > 474) wm_cur_x = 474;
                if (wm_cur_y < 8)   wm_cur_y = 8;
                if (wm_cur_y > 376) wm_cur_y = 376;

                /* reposition_worldmap smooth camera follow (clamped +-2 step prevents any 1px border/diagonal stutter) */
                int dx = wm_cur_x - (wm_cam_x + 136);
                int dy = wm_cur_y - (wm_cam_y + 80);
                if (dx > 2) dx = 2; else if (dx < -2) dx = -2;
                if (dy > 2) dy = 2; else if (dy < -2) dy = -2;
                wm_cam_x += dx;
                wm_cam_y += dy;
                if (wm_cam_x < 16)  wm_cam_x = 16;
                if (wm_cam_x > 208) wm_cam_x = 208;
                if (wm_cam_y < 0)   wm_cam_y = 0;
                if (wm_cam_y > 224) wm_cam_y = 224;
                if (net.active && net.is_host && (wm_cur_x != old_cx || wm_cur_y != old_cy || (tick & 7) == 0)) {
                    hg_net_send_wmap_state(&net, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, wm_locn, wm_prompt_locn);
                }
            } else if (scene == 3) {
                /* Smooth ChSelect horizontal slide (+-4 px/tick = 0.80s per portrait) with ZERO key-buffer stacking! */
                if (chselect_direct == 0) {
                    bool ch_pad_l = (num_gamepads > 0) && (s_pad_lx[0] < -16000 || s_pad_rx[0] < -16000 || (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_LEFT)));
                    bool ch_pad_r = (num_gamepads > 0) && (s_pad_lx[0] >  16000 || s_pad_rx[0] >  16000 || (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_RIGHT)));
                    if ((ks[SDL_SCANCODE_LEFT] || ks[SDL_SCANCODE_A] || ch_pad_l) && chselect_x > 142) {
                        chselect_direct = -160;
                    } else if ((ks[SDL_SCANCODE_RIGHT] || ks[SDL_SCANCODE_D] || ch_pad_r) && chselect_x < 1902) {
                        chselect_direct = 160;
                    }
                }
                if (chselect_direct > 0) {
                    int step = (chselect_direct >= 4) ? 4 : chselect_direct;
                    chselect_x += step;
                    chselect_direct -= step;
                    if (chselect_x >= 1902) { chselect_x = 1902; chselect_direct = 0; }
                } else if (chselect_direct < 0) {
                    int step = (chselect_direct <= -4) ? 4 : -chselect_direct;
                    chselect_x -= step;
                    chselect_direct += step;
                    if (chselect_x <= 142) { chselect_x = 142; chselect_direct = 0; }
                }
            }
        }

        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);

        bool render_lv_full = (fade_dir > 0 && last_drawn_tex == tex_game_large) ||
                              (fade_dir <= 0 && !settings.open && scene == 0 && is_large_viewport_active(&cfg, &world, &net));
        bool render_full = cfg.aspect_full || render_lv_full;
        apply_aspect_ratio(ren, render_full);

        uint8_t cur_mouse_only_mask = net.active
                                      ? ((settings.player_ctrl[0] == HG_CTRL_MOUSE || settings.player_ctrl[0] == HG_CTRL_MOUSE_KB) ? world.mouse_char_mask : 0U)
                                      : hg_settings_get_mouse_only_char_mask(&settings, world.num_players);
        bool draw_sw_cursor = s_pointer_is_mouse && ((scene != 0 || settings.open) || cur_mouse_only_mask != 0U);

        if (fade_dir > 0 && last_drawn_tex) {
            /* During fade-out, keep presenting the frozen texture of the old screen so it never refreshes early! */
            render_tex_present(ren, render_full, last_drawn_tex, last_drawn_h);
        } else if (settings.open) {
            int cur_y420 = cfg.aspect_full ? ((mouse_y * 420) / 512) : (mouse_y - (512 - 420) / 2);
            const uint8_t *ef_dat = NULL; size_t ef_sz = 0;
            resolve_fill_backdrop(&assets, &ef_dat, &ef_sz);
            hg_settings_render(&settings, &cfg, ef_dat, ef_sz,
                               &assets.lace_fontb, &assets.static_font, assets.phrasebook, fb_menu);
            if (touch_ui) hg_draw_touch_back_badge(fb_menu, 640, 420, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
            if (draw_sw_cursor) {
                blit_game_mouse_sprite(fb_menu, 640, 420, assets.game_chip, assets.game_chip_sz,
                                       10, mouse_x, cur_y420, 2);
            }
            SDL_UpdateTexture(tex_menu, NULL, fb_menu, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_menu; last_drawn_h = 420;
            render_tex_present(ren, cfg.aspect_full, tex_menu, 420);
        } else if (scene == 8) {
            int cur_y420 = cfg.aspect_full ? ((mouse_y * 420) / 512) : (mouse_y - (512 - 420) / 2);
            const uint8_t *ef_dat = NULL; size_t ef_sz = 0;
            resolve_fill_backdrop(&assets, &ef_dat, &ef_sz);
            hg_net_gui_render(&net, &cfg, ef_dat, ef_sz,
                              &assets.lace_fontb, &assets.worldmap_font, assets.phrasebook, fb_menu);
            if (touch_ui) hg_draw_touch_back_badge(fb_menu, 640, 420, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
            if (draw_sw_cursor) {
                blit_game_mouse_sprite(fb_menu, 640, 420, assets.game_chip, assets.game_chip_sz,
                                       10, mouse_x, cur_y420, 2);
            }
            SDL_UpdateTexture(tex_menu, NULL, fb_menu, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_menu; last_drawn_h = 420;
            render_tex_present(ren, cfg.aspect_full, tex_menu, 420);
        } else if (scene == 0) {
            hg_map_render_frame(&world, assets.game_fast, assets.game_fast_sz,
                                assets.items_gfx, assets.items_gfx_sz,
                                &assets.game_font, assets.phrasebook, &scrolly, tick, fb_game);
            /* Overlay X-centered authentic Amiga grenade throw-range mouse pointer gfx (sprites 15..18) ONLY while:
             * 1) Touching center zone in touch mode, 2) Pressing bound Fire key/gamepad button, or 3) Pushing bound analog pad Y-axis forward */
            for (int gp = 0; gp < 4; gp++) {
                if (!world.players[gp].dead && world.players[gp].window_type == 0 &&
                    world.players[gp].using_item > 0 && world.items_table &&
                    (size_t)world.players[gp].using_item * 286 <= world.items_table_sz &&
                    world.items_table[(size_t)(world.players[gp].using_item - 1) * 286 + 254] == 21 &&
                    !hg_map_player_facing_button_or_block(&world, gp, NULL, NULL)) {
                    bool show_gren_icon = false;
                    int gd = s_gren_hud_dist[gp];
                    if (s_touch_hold_active && s_touch_hold_kind == 20 && s_touch_hold_p == gp) {
                        show_gren_icon = true;
                        gd = s_touch_gren_slid ? s_touch_gren_dist : 3;
                    }
                    for (int khp = 0; khp < 4 && !show_gren_icon; khp++) {
                        if (s_kb_gren_hold[khp] && s_kb_gren_char[khp] == gp) {
                            show_gren_icon = true;
                            gd = s_gren_hud_dist[gp];
                        }
                    }
                    for (int g = 0; g < 4 && !show_gren_icon; g++) {
                        if (s_pad_btn_gren_hold[g] && s_pad_btn_gren_char[g] == gp) {
                            show_gren_icon = true;
                            gd = s_gren_hud_dist[gp];
                        } else if (s_gren_aiming[g] && s_gren_aim_char[g] == gp) {
                            show_gren_icon = true;
                            gd = s_gren_hud_dist[gp];
                        }
                    }
                    if (show_gren_icon) {
                        if (gd < 0) gd = 0; else if (gd > 3) gd = 3;
                        int vx320 = (gp < 2) ? ((gp == 0) ? 0 : 160) : ((world.num_players == 3) ? 80 : ((gp == 2) ? 0 : 160));
                        int vy256 = (gp < 2) ? 0 : 113;
                        blit_game_mouse_sprite(fb_game, 320, 256, assets.game_chip, assets.game_chip_sz,
                                               15 + gd, vx320 + 74, vy256 + (68 - gd * 9), 1);
                    }
                }
            }
            int sx320 = 0, sy256 = 0;
            map_game_mouse_coords(ren, &cfg, &world, &net, mouse_x, mouse_y, &sx320, &sy256);
            int spr = (sx320 >= 0 && sy256 >= 0) ? hg_map_get_cursor_sprite(&world, sx320, sy256) : 10;
            if (is_large_viewport_active(&cfg, &world, &net)) {
                render_game_large_viewport(ren, true, &world, &net, &lv_anim, fb_game, fb_game_large);
                if (draw_sw_cursor) {
                    blit_game_mouse_sprite(fb_game_large, 640, 512, assets.game_chip, assets.game_chip_sz,
                                           spr, mouse_x, mouse_y, 2);
                }
                SDL_UpdateTexture(tex_game_large, NULL, fb_game_large, 640 * sizeof(uint32_t));
                last_drawn_tex = tex_game_large; last_drawn_h = 512;
                render_tex_present(ren, true, tex_game_large, 512);
            } else if (touch_ui) {
                hg_map_render_action_timer_lores(&world, fb_game);
                render_game_touch_4view(&world, &assets.game_font, assets.phrasebook, fb_game, fb_game_large);
                if (draw_sw_cursor) {
                    blit_game_mouse_sprite(fb_game_large, 640, 512, assets.game_chip, assets.game_chip_sz,
                                           spr, mouse_x, mouse_y, 2);
                }
                SDL_UpdateTexture(tex_game_large, NULL, fb_game_large, 640 * sizeof(uint32_t));
                last_drawn_tex = tex_game_large; last_drawn_h = 512;
                render_tex_present(ren, cfg.aspect_full, tex_game_large, 512);
            } else {
                hg_map_render_action_timer_lores(&world, fb_game);
                if (draw_sw_cursor) {
                    blit_game_mouse_sprite(fb_game, 320, 256, assets.game_chip, assets.game_chip_sz,
                                           spr, mouse_x / 2, mouse_y / 2, 1);
                }
                SDL_UpdateTexture(tex_game, NULL, fb_game, 320 * sizeof(uint32_t));
                last_drawn_tex = tex_game; last_drawn_h = 512;
                render_tex_present(ren, cfg.aspect_full, tex_game, 512);
            }
        } else if (scene == 1) {
            int cur_y442 = cfg.aspect_full ? ((mouse_y * 442) / 512) : (mouse_y - (512 - 442) / 2);
            render_scene_static_briefing(&assets, locn_idx, fb_stat);
            if (touch_ui) hg_draw_touch_back_badge(fb_stat, 640, 442, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
            if (draw_sw_cursor) {
                blit_game_mouse_sprite(fb_stat, 640, 442, assets.game_chip, assets.game_chip_sz,
                                       10, mouse_x, cur_y442, 2);
            }
            SDL_UpdateTexture(tex_stat, NULL, fb_stat, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_stat; last_drawn_h = 442;
            render_tex_present(ren, cfg.aspect_full, tex_stat, 442);
        } else if (scene == 2) {
            int hovered = worldmap_hit_location(&assets, wm_cur_x, wm_cur_y);
            render_scene_worldmap(&assets, wm_cam_x, wm_cam_y, wm_cur_x, wm_cur_y, hovered, wm_locn, world.completed_locns, wm_prompt_locn, tick, fb_wmap);
            if (touch_ui) hg_draw_touch_back_badge(fb_wmap, 640, 424, 6, 4, &assets.worldmap_font, assets.phrasebook, (int)cfg.language);
            SDL_UpdateTexture(tex_wmap, NULL, fb_wmap, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_wmap; last_drawn_h = 424;
            render_tex_present(ren, cfg.aspect_full, tex_wmap, 424);
        } else if (scene == 3) {
            int cur_y436 = cfg.aspect_full ? ((mouse_y * 436) / 512) : (mouse_y - (512 - 436) / 2);
            render_scene_chselect(&assets, chselect_x, squad_ids, squad_count, num_players, &net, fb_chsl);
            if (touch_ui) hg_draw_touch_back_badge(fb_chsl, 640, 436, 6, 4, &assets.static_font, assets.phrasebook, (int)cfg.language);
            if (draw_sw_cursor) {
                int bot_y = cur_y436 - 226;
                bool over_thumb = (bot_y >= 16 && bot_y < 200 && mouse_x >= 458 && mouse_x < 602);
                int cspr = over_thumb ? 10 : ((mouse_x < 98) ? 14 : ((mouse_x >= 258) ? 13 : 10));
                blit_game_mouse_sprite(fb_chsl, 640, 436, assets.game_chip, assets.game_chip_sz,
                                       cspr, mouse_x, cur_y436, 2);
            }
            SDL_UpdateTexture(tex_chsl, NULL, fb_chsl, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_chsl; last_drawn_h = 436;
            render_tex_present(ren, cfg.aspect_full, tex_chsl, 436);
        } else if (scene == 4) {
            int cur_y420 = cfg.aspect_full ? ((mouse_y * 420) / 512) : (mouse_y - (512 - 420) / 2);
            render_scene_frontend_menu_wipe(&assets, front_submenu, menu_choice, menu_wipe_y, fb_menu);
            if (menu_wipe_y == 0) {
                if (touch_ui) {
                    hg_draw_touch_back_badge(fb_menu, 640, 420, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
                }
                if (draw_sw_cursor) {
                    blit_game_mouse_sprite(fb_menu, 640, 420, assets.game_chip, assets.game_chip_sz,
                                           10, mouse_x, cur_y420, 2);
                }
            }
            SDL_UpdateTexture(tex_menu, NULL, fb_menu, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_menu; last_drawn_h = 420;
            render_tex_present(ren, cfg.aspect_full, tex_menu, 420);
        } else if (scene == 5) {
            render_scene_death_sequence(&assets, fb_wmap);
            if (touch_ui) hg_draw_touch_back_badge(fb_wmap, 640, 424, 6, 4, &assets.worldmap_font, assets.phrasebook, (int)cfg.language);
            SDL_UpdateTexture(tex_wmap, NULL, fb_wmap, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_wmap; last_drawn_h = 424;
            render_tex_present(ren, cfg.aspect_full, tex_wmap, 424);
        } else if (scene == 6) {
            render_scene_end_sequence(&assets, outro_char, fb_wmap);
            if (touch_ui) hg_draw_touch_back_badge(fb_wmap, 640, 424, 6, 4, &assets.worldmap_font, assets.phrasebook, (int)cfg.language);
            SDL_UpdateTexture(tex_wmap, NULL, fb_wmap, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_wmap; last_drawn_h = 424;
            render_tex_present(ren, cfg.aspect_full, tex_wmap, 424);
        } else if (scene == 7) {
            hg_intro_render(&assets.intro, fb_intr);
            if (touch_ui) hg_draw_touch_back_badge(fb_intr, 640, 400, 8, 6, &assets.static_font, assets.phrasebook, (int)cfg.language);
            SDL_UpdateTexture(tex_intr, NULL, fb_intr, 640 * sizeof(uint32_t));
            last_drawn_tex = tex_intr; last_drawn_h = 400;
            render_tex_present(ren, cfg.aspect_full, tex_intr, 400);
        }

        if (fade_alpha > 0) {
            SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)fade_alpha);
            SDL_RenderFillRect(ren, NULL);
        }

        SDL_RenderPresent(ren);

        uint64_t after_pc = SDL_GetPerformanceCounter();
        double render_ms = (s_perf_freq > 0)
            ? ((double)(after_pc - frame_start_pc) * 1000.0 / (double)s_perf_freq)
            : 0.0;
        if (has_hw_vsync) {
            /* Hardware VSync (macOS Metal, Linux OpenGL/Android SurfaceFlinger) paces natively at 60/120Hz;
             * only yield briefly if window is minimized/occluded and SDL_RenderPresent returned immediately. */
            if (render_ms < 1.0) {
                SDL_Delay(4);
            }
        } else {
            /* Software/GDI present (Windows): pace smoothly at ~120 FPS (8.0 ms) with 1ms timer precision */
            if (render_ms < 7.5) {
                Uint32 sleep_ms = (Uint32)(8.0 - render_ms);
                if (sleep_ms > 0) SDL_Delay(sleep_ms);
            }
        }
    }

    SDL_StopTextInput();
cleanup_sdl:
    hg_net_shutdown(&net);
    hg_audio_shutdown();
    for (int g = 0; g < num_gamepads; g++) {
        if (pads[g]) SDL_GameControllerClose(pads[g]);
    }
    free(fb_game);
    free(fb_game_large);
    free(fb_stat);
    free(fb_wmap);
    free(fb_chsl);
    free(fb_menu);
    free(fb_intr);
    SDL_DestroyTexture(tex_game);
    SDL_DestroyTexture(tex_game_large);
    SDL_DestroyTexture(tex_stat);
    SDL_DestroyTexture(tex_wmap);
    SDL_DestroyTexture(tex_chsl);
    SDL_DestroyTexture(tex_menu);
    SDL_DestroyTexture(tex_intr);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    hg_map_free(&world);
    free_demo_assets(&assets);
    return 0;
}
