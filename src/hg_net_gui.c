#include "hg_net.h"
#include "hg_endian.h"
#include "hg_video.h"
#include "hg_settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int k_mp_action_maps[17] = {
    23, 25, 26, 27, 28, 29, 30, 31, 33, 34, 35, 37, 38, 39, 40, 41, 42
};

#define broadcast_packet     hg_net_broadcast_packet
#define host_broadcast_lobby hg_net_host_broadcast_lobby

/* --- Single-Screen 640x420 Online Multiplayer GUI Rendering & Interaction --- */
static int measure_font_substr_px(const HG_Font *sf, const char *s, int count) {
    if (!sf || !s || count <= 0) return 0;
    uint16_t fixed_step = (sf->spacing == 0) ? sf->width : 0;
    int px = 0;
    for (int i = 0; i < count && s[i] != '\0'; i++) {
        uint8_t c = (uint8_t)s[i];
        if (c >= 32 && c <= 240) {
            uint16_t gidx = (uint16_t)(c - 32);
            if (fixed_step == 0 && gidx < 140) px += (int8_t)sf->widths[gidx];
            px += (int)fixed_step;
        }
    }
    return px;
}

static void compute_textbox_slice(const HG_Font *sf, const char *full_str, int cursor, bool editing,
                                  int max_px, char *out_vis, size_t vis_cap, int *out_caret_dx) {
    if (out_caret_dx) *out_caret_dx = -1;
    if (!out_vis || vis_cap == 0) return;
    out_vis[0] = '\0';
    if (!full_str) return;
    int len = (int)strlen(full_str);
    if (cursor < 0) cursor = 0;
    if (cursor > len) cursor = len;

    int start_idx = 0;
    if (editing && sf) {
        while (start_idx < cursor &&
               measure_font_substr_px(sf, full_str + start_idx, cursor - start_idx) > (max_px - 6)) {
            start_idx++;
        }
    }
    size_t out_n = 0;
    int cur_px = 0;
    for (int i = start_idx; i < len && out_n + 1 < vis_cap; i++) {
        int ch_w = sf ? measure_font_substr_px(sf, full_str + i, 1) : 8;
        if (cur_px + ch_w > max_px) break;
        out_vis[out_n++] = full_str[i];
        cur_px += ch_w;
    }
    out_vis[out_n] = '\0';
    if (editing && out_caret_dx) {
        *out_caret_dx = sf ? measure_font_substr_px(sf, full_str + start_idx, cursor - start_idx)
                           : ((cursor - start_idx) * 8);
    }
}

static void blit_net_button_text(HG_BobCanvas *scanv, HG_Font *sf,
                                 const char *txt, const uint8_t *phrasebook,
                                 int box_x, int box_w, int text_y) {
    uint8_t btn_stream[80];
    btn_stream[0] = HG_TEXT_ABSPOS;
    btn_stream[1] = (uint8_t)((box_x >> 8) & 0xFF);
    btn_stream[2] = (uint8_t)(box_x & 0xFF);
    btn_stream[3] = 0;
    btn_stream[4] = (uint8_t)text_y;
    btn_stream[5] = HG_TEXT_CENTREON;
    btn_stream[6] = (uint8_t)(box_w / 2);
    snprintf((char *)(btn_stream + 7), sizeof(btn_stream) - 7, "%s", txt);
    hg_blit_text(scanv, sf, btn_stream, phrasebook, 0, 0, 0x8F, 1, 0);
}

static void draw_box_bevel(uint32_t *fb, int x0, int y0, int w, int h,
                           uint32_t bg, uint32_t hi, uint32_t lo, bool selected) {
    int x1 = x0 + w, y1 = y0 + h;
    for (int y = y0; y < y1; y++) {
        if (y < 0 || y >= 420) continue;
        bool top = (y == y0 || y == y0 + 1);
        bool bot = (y == y1 - 2 || y == y1 - 1);
        for (int x = x0; x < x1; x++) {
            if (x < 0 || x >= 640) continue;
            bool lft = (x == x0 || x == x0 + 1);
            bool rgt = (x == x1 - 2 || x == x1 - 1);
            if (top || lft)      fb[y * 640 + x] = selected ? 0xFF55FF66U : hi;
            else if (bot || rgt) fb[y * 640 + x] = selected ? 0xFF22AA33U : lo;
            else                 fb[y * 640 + x] = bg;
        }
    }
}

void hg_net_gui_render(const HG_NetState *net, const HG_Config *cfg,
                       const uint8_t *fill_dat, size_t fill_sz,
                       const HG_Font *title_font, const HG_Font *small_font,
                       const uint8_t *phrasebook,
                       uint32_t *out_argb_640x420) {
    if (!net || !out_argb_640x420) return;
    memset(out_argb_640x420, 0, 640 * 420 * sizeof(uint32_t));
    int L = (cfg && (int)cfg->language >= 0 && (int)cfg->language < HG_LANG_COUNT) ? (int)cfg->language : 0;

    static const char * const k_lbl_pname[6] = { "Player Name:", "Nom Joueur:", "Spielername:", "Nome Gioc.:", "Nombre Jug.:", "Oyuncu Adi:" };
    static const char * const k_lbl_ip[6]    = { "IP:Port:", "IP:Port:", "IP:Port:", "IP:Porta:", "IP:Puerto:", "IP:Port:" };
    static const char * const k_lbl_host[6]  = { "Host Server", "Heberger", "Server Hosten", "Ospita Server", "Crear Servidor", "Sunucu Kur" };
    static const char * const k_lbl_host_a[6]= { "HOSTING ACTIVE", "HEBERGEMENT ACTIF", "HOST AKTIV", "SERVER ATTIVO", "SERVIDOR ACTIVO", "SUNUCU AKTIF" };
    static const char * const k_lbl_join[6]  = { "Join Server", "Rejoindre", "Server Beitreten", "Unisciti", "Unirse", "Sunucuya Katil" };
    static const char * const k_lbl_conn[6]  = { "CONNECTED", "CONNECTE", "VERBUNDEN", "CONNESSO", "CONECTADO", "BAGLANDI" };
    static const char * const k_lbl_disc[6]  = { "Disconnect", "Deconnecter", "Trennen", "Disconnetti", "Desconectar", "Baglantiyi Kes" };
    static const char * const k_lbl_lan[6]   = {
        "LAN Servers (Auto-Detect):", "Serveurs LAN (Auto):", "LAN-Server (Auto-Suche):",
        "Server LAN (Auto-Rileva):", "Servidores LAN (Auto):", "LAN Sunuculari (Otomatik):"
    };
    static const char * const k_lbl_scan[6]  = {
        "Scanning LAN UDP :19931...", "Recherche LAN UDP :19931...", "Suche LAN UDP :19931...",
        "Ricerca LAN UDP :19931...", "Buscando LAN UDP :19931...", "LAN UDP :19931 taraniyor..."
    };
    static const char * const k_gmodes[6][3] = {
        { "Mode: < New Campaign >", "Mode: < Short Action >", "Mode: < From Saved Game >" },
        { "Mode: < Nouvelle Campagne >", "Mode: < Action Breve >", "Mode: < Partie Sauvee >" },
        { "Modus: < Neue Kampagne >", "Modus: < Kurz-Action >", "Modus: < Spielstand Laden >" },
        { "Mod.: < Nuova Campagna >", "Mod.: < Gioco Ridotto >", "Mod.: < Da Gioco Salvato >" },
        { "Modo: < Nueva Campana >", "Modo: < Accion Breve >", "Modo: < Partida Guardada >" },
        { "Mod: < Yeni Sefer >", "Mod: < Kisa Aksiyon >", "Mod: < Kayitli Oyundan >" }
    };
    static const char * const k_cmp_l1[6] = {
        "Campaign: World Map", "Campagne: Carte du Monde", "Kampagne: Weltkarte",
        "Campagna: Mappa Mondo", "Campana: Mapa del Mundo", "Sefer: Dunya Haritasi"
    };
    static const char * const k_cmp_l2[6] = {
        "Host controls Map & Saves", "L'hote controle Carte & Sauv.", "Host steuert Karte & Speichern",
        "L'host controlla Mappa e Salv.", "Host controla Mapa y Guardado", "Harita ve Kayit Kurucuda"
    };
    static const char * const k_act_l2[6] = {
        "Left/Right or Click cycle", "Gauche/Droite ou Clic changer", "Links/Rechts oder Klick",
        "Sin./Des. o Clic cambia", "Izq./Der. o Clic cambiar", "Sol/Sag veya Tikla degistir"
    };
    static const char * const k_sav_l2[6] = {
        "Checks # of players match", "Verifie le nombre de joueurs", "Pruft Spieleranzahl",
        "Verifica numero giocatori", "Verifica num. de jugadores", "Oyuncu sayisi eslesmeli"
    };
    static const char * const k_lby_col_lobby[6] = { "LOBBY (%d/4)", "SALON (%d/4)", "LOBBY (%d/4)", "SALA (%d/4)", "SALA (%d/4)", "LOBI (%d/4)" };
    static const char * const k_lby_col_name[6]  = { "NAME", "NOM", "NAME", "NOME", "NOMBRE", "ISIM" };
    static const char * const k_lby_col_role[6]  = { "ROLE", "ROLE", "ROLLE", "RUOLO", "ROL", "ROL" };
    static const char * const k_lby_col_stat[6]  = { "STATUS", "STATUT", "STATUS", "STATO", "ESTADO", "DURUM" };
    static const char * const k_you_tag[6]  = { " (You)", " (Vous)", " (Du)", " (Tu)", " (Tu)", " (Sen)" };
    static const char * const k_open_sl[6]  = { "--- Open Slot ---", "--- Emplacement Libre ---", "--- Freier Platz ---", "--- Slot Libero ---", "--- Ranura Libre ---", "--- Bos Slot ---" };
    static const char * const k_rdy_on[6]   = { "Ready: ON", "Pret: OUI", "Bereit: JA", "Pronto: SI", "Listo: SI", "Hazir: ACIK" };
    static const char * const k_rdy_off[6]  = { "Ready: OFF", "Pret: NON", "Bereit: NEIN", "Pronto: NO", "Listo: NO", "Hazir: KAPALI" };
    static const char * const k_start_h[6]  = { "Start Game (Host)", "Lancer (Hote)", "Spiel Starten (Host)", "Avvia Gioco (Host)", "Iniciar (Host)", "Oyunu Baslat (Kurucu)" };
    static const char * const k_wait_h[6]   = { "Waiting for Host", "Attente de l'hote", "Warte auf Host", "In attesa dell'Host", "Esperando al Host", "Kurucu Bekleniyor" };
    static const char * const k_main_m[6]   = { "Main Menu", "Menu Principal", "Hauptmenu", "Menu Principale", "Menu Principal", "Ana Menu" };

    /* 1. Draw authentic Front/Fill.dat rock texture background */
    uint8_t *planes = (uint8_t *)calloc(5 * 80 * 420, 1);
    if (!planes) return;
    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, planes, 80, 420, 5, 0, 0, 640, 420);
    if (fill_dat && fill_sz >= 160018) {
        HG_Bob fill_bob;
        hg_bob_from_amiga(&fill_bob, fill_dat, fill_dat);
        hg_draw_bob(&canvas, &fill_bob, 0, 0, 0x1F);
    } else if (fill_dat && fill_sz >= 13460) {
        HG_Bob fill_bob;
        hg_bob_from_amiga(&fill_bob, fill_dat, fill_dat);
        for (int ry = 0; ry < 10; ry++) {
            hg_draw_bob(&canvas, &fill_bob, 0, (int16_t)(ry * 42), 0x0F);
        }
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

    /* Darken center panel area slightly for crisp single-screen readability */
    for (int y = 40; y < 412; y++) {
        for (int x = 16; x < 624; x++) {
            uint32_t px = out_argb_640x420[y * 640 + x];
            uint32_t r = ((px >> 16) & 0xFF) * 45 / 100;
            uint32_t g = ((px >>  8) & 0xFF) * 48 / 100;
            uint32_t b = ( px        & 0xFF) * 55 / 100;
            out_argb_640x420[y * 640 + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }

    /* 2. Draw UI boxes & buttons onto ARGB buffer:
     *    ctrl 0: Player Name input box (156, 48, 174, 24)
     *    ctrl 1: IP:Port input box     (400, 48, 214, 24)
     *    ctrl 2: Host Server button    (24,  78, 184, 26)
     *    ctrl 3: Join Server button    (220, 78, 184, 26)
     *    ctrl 4: Disconnect button     (416, 78, 198, 26)
     *    ctrl 5: LAN Server list box   (24, 112, 290, 96)
     *    ctrl 6: Game Mode cycle box   (326,112, 288, 26)
     *    ctrl 7: Map / Save Slot box   (326,144, 288, 64)
     *    Lobby table                   (24, 216, 590, 122)
     *    ctrl 8: Ready / Unready btn   (24, 346, 184, 30)
     *    ctrl 9: Start Game (Host) btn (220,346, 200, 30)
     *    ctrl 10: Back to Main Menu    (432,346, 182, 30)
     */
    int sel = net->selected_ctrl;
    draw_box_bevel(out_argb_640x420, 156,  48, 174,  24, (net->edit_field == 1) ? 0xFF223848U : 0xFF141C24U, 0xFF8899AAU, 0xFF334455U, sel == 0);
    draw_box_bevel(out_argb_640x420, 400,  48, 214,  24, (net->edit_field == 2) ? 0xFF223848U : 0xFF141C24U, 0xFF8899AAU, 0xFF334455U, sel == 1);
    draw_box_bevel(out_argb_640x420,  24,  78, 184,  26, (net->active && net->is_host)  ? 0xFF1E4828U : 0xFF1C2836U, 0xFF99AABB, 0xFF334455U, sel == 2);
    draw_box_bevel(out_argb_640x420, 220,  78, 184,  26, (net->active && !net->is_host) ? 0xFF1E4828U : 0xFF1C2836U, 0xFF99AABB, 0xFF334455U, sel == 3);
    draw_box_bevel(out_argb_640x420, 416,  78, 198,  26, 0xFF341C22U, 0xFFAA8899U, 0xFF552233U, sel == 4);

    /* Left: Auto-detect LAN Servers panel */
    draw_box_bevel(out_argb_640x420,  24, 112, 290,  96, 0xFF101820U, 0xFF778899U, 0xFF223344U, sel == 5);
    /* Right: Game Mode & Save Slot / Map selector panel */
    draw_box_bevel(out_argb_640x420, 326, 112, 288,  26, 0xFF1C2836U, 0xFF8899AAU, 0xFF334455U, sel == 6);
    draw_box_bevel(out_argb_640x420, 326, 144, 288,  64, 0xFF101820U, 0xFF778899U, 0xFF223344U, sel == 7);

    /* Bottom: 4-Player Lobby Table */
    draw_box_bevel(out_argb_640x420,  24, 216, 590, 122, 0xFF10161EU, 0xFF778899U, 0xFF223344U, false);
    for (int s = 0; s < 4; s++) {
        int ry = 240 + s * 23;
        uint32_t rbg = (net->active && s == net->local_slot) ? 0xFF1C3028U : ((s & 1) ? 0xFF161E28U : 0xFF121A22U);
        draw_box_bevel(out_argb_640x420, 30, ry, 578, 21, rbg, 0xFF445566U, 0xFF1A222CU, false);
    }

    /* Bottom Action Buttons */
    draw_box_bevel(out_argb_640x420,  24, 346, 174,  30, 0xFF1C3628U, 0xFF88BB99U, 0xFF225533U, sel == 8);
    draw_box_bevel(out_argb_640x420, 208, 346, 224,  30, 0xFF24384CU, 0xFF99BBDD,  0xFF224466U, sel == 9);
    draw_box_bevel(out_argb_640x420, 442, 346, 172,  30, 0xFF2C2228U, 0xFFAA8899U, 0xFF442233U, sel == 10);

    /* 3. Render all crisp text overlays using compact small_font (worldmap_font, 8px height, 2x vertically scaled to 16px in 640x420 lace) */
    memset(planes, 0, 5 * 80 * 420);
    if (title_font) {
        static const uint8_t hdr_stream[] = {
            HG_TEXT_ABSPOS, 0, 45, 0, 26,
            HG_TEXT_CENTRE,
            HG_TEXT_PHRASEBOOK, 0, 6,
            HG_TEXT_NEWLINE,
            HG_TEXT_ENDTEXT
        };
        HG_Font tf = *title_font;
        hg_blit_text(&canvas, &tf, hdr_stream, phrasebook, 0, 0, 0x1F, 1, -25);
    }
    uint32_t *t_argb = (uint32_t *)malloc(640 * 420 * sizeof(uint32_t));
    if (t_argb) {
        hg_planar_to_argb(planes, 640, 420, 5, f_pal, t_argb, 640);
        for (int i = 0; i < 640 * 420; i++) {
            if ((t_argb[i] & 0xFFFFFFU) != 0) out_argb_640x420[i] = t_argb[i];
        }
    }

    if (small_font) {
        /* Render into 640x210 non-lace 4-plane canvas and double lines 2x vertically with 1px black drop shadow so font is compact & ultra-crisp! */
        uint8_t *splanes = (uint8_t *)calloc(4 * 80 * 210, 1);
        if (splanes) {
            HG_BobCanvas scanv;
            hg_bob_set_canvas(&scanv, splanes, 80, 210, 4, 0, 0, 640, 210);
            HG_Font sf = *small_font;
            char line[128];

            int caret_x = -1;
            int caret_dx = -1;

            hg_blit_text(&scanv, &sf, (const uint8_t *)k_lbl_pname[L], phrasebook, 26, 27, 0x8F, 1, 0);
            compute_textbox_slice(&sf, net->player_name, net->edit_cursor, (net->edit_field == 1),
                                  158, line, sizeof(line), &caret_dx);
            hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 162, 27, 0x8F, 1, 0);
            if (net->edit_field == 1 && caret_dx >= 0) caret_x = 162 + caret_dx;

            hg_blit_text(&scanv, &sf, (const uint8_t *)k_lbl_ip[L], phrasebook, 336, 27, 0x8F, 1, 0);
            compute_textbox_slice(&sf, net->ip_port_str, net->edit_cursor, (net->edit_field == 2),
                                  198, line, sizeof(line), &caret_dx);
            hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 406, 27, 0x8F, 1, 0);
            if (net->edit_field == 2 && caret_dx >= 0) caret_x = 406 + caret_dx;

            blit_net_button_text(&scanv, &sf, net->active && net->is_host ? k_lbl_host_a[L] : k_lbl_host[L], phrasebook,  24, 184, 43);
            blit_net_button_text(&scanv, &sf, net->active && !net->is_host ? k_lbl_conn[L] : k_lbl_join[L],  phrasebook, 220, 184, 43);
            blit_net_button_text(&scanv, &sf, k_lbl_disc[L],                                                 phrasebook, 416, 198, 43);

            /* LAN Server Discovery Box */
            hg_blit_text(&scanv, &sf, (const uint8_t *)k_lbl_lan[L], phrasebook, 32, 59, 0x8F, 1, 0);
            if (net->lan_count == 0) {
                hg_blit_text(&scanv, &sf, (const uint8_t *)k_lbl_scan[L], phrasebook, 36, 75, 0x8F, 1, 0);
            } else {
                for (int i = 0; i < net->lan_count && i < 3; i++) {
                    const HG_LanServerInfo *ls = &net->lan_servers[i];
                    snprintf(line, sizeof(line), "%s%.12s (%s:%u)",
                             (i == net->selected_lan) ? "> " : "  ",
                             ls->host_name, ls->ip_str, (unsigned)ls->port);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 32, (int16_t)(71 + i * 10), 0x8F, 1, 0);
                }
            }

            /* Game Mode & MP Save Slot Selector */
            hg_blit_text(&scanv, &sf, (const uint8_t *)k_gmodes[L][net->game_mode % 3], phrasebook, 334, 59, 0x8F, 1, 0);

            static const char * const k_map_fmt[6] = {
                "Map: <%02d: %.17s>", "Carte: <%02d: %.15s>", "Karte: <%02d: %.15s>",
                "Mappa: <%02d: %.15s>", "Mapa: <%02d: %.16s>", "Harita: <%02d: %.15s>"
            };
            static const char * const k_slot_fmt[6] = {
                "Slot %d: <%.15s (%uP)>", "Sauv. %d: <%.14s (%uP)>", "Platz %d: <%.14s (%uP)>",
                "Slot %d: <%.15s (%uP)>", "Ranura %d: <%.13s (%uP)>", "Kayit %d: <%.14s (%uP)>"
            };
            static const char * const k_empty_slot_fmt[6] = {
                "MP Slot %d: < --- >", "MP Sauv. %d: < --- >", "MP Platz %d: < --- >",
                "MP Slot %d: < --- >", "MP Ranura %d: < --- >", "MP Kayit %d: < --- >"
            };
            static const char * const k_role_host[6]   = { "HOST", "HOTE", "HOST", "HOST", "HOST", "KURUCU" };
            static const char * const k_role_client[6] = { "CLIENT", "CLIENT", "CLIENT", "CLIENT", "CLIENTE", "OYUNCU" };
            static const char * const k_st_ready[6]    = { "< READY >", "< PRET >", "< BEREIT >", "< PRONTO >", "< LISTO >", "< HAZIR >" };
            static const char * const k_st_wait[6]     = { "< WAIT >", "< ATTENTE >", "< WARTE >", "< ATTESA >", "< ESPERA >", "< BEKLE >" };
            static const char * const k_st_ok[6]       = { "OK", "OK", "OK", "OK", "OK", "TAMAM" };
            static const char * const k_st_mismatch[6] = { "MISMATCH", "INCOMP.", "UNGLEICH", "INCOMP.", "INCOMP.", "UYUMSUZ" };

            if (net->game_mode == 0) {
                hg_blit_text(&scanv, &sf, (const uint8_t *)k_cmp_l1[L], phrasebook, 332, 77, 0x8F, 1, 0);
                hg_blit_text(&scanv, &sf, (const uint8_t *)k_cmp_l2[L], phrasebook, 332, 90, 0x8F, 1, 0);
            } else if (net->game_mode == 1) {
                int amap = k_mp_action_maps[net->action_map_idx % 17];
                snprintf(line, sizeof(line), k_map_fmt[L], amap, hg_settings_map_name_lang(amap, L));
                hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 332, 77, 0x8F, 1, 0);
                hg_blit_text(&scanv, &sf, (const uint8_t *)k_act_l2[L], phrasebook, 332, 90, 0x8F, 1, 0);
            } else {
                int sl = net->mp_save_slot;
                if (net->mp_slot_occupied[sl]) {
                    const HG_SaveSlotHeader *sh = &net->mp_slot_info[sl];
                    snprintf(line, sizeof(line), k_slot_fmt[L], sl + 1, hg_settings_map_name_lang(sh->map_num, L), (unsigned)sh->num_players);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 332, 77, 0x8F, 1, 0);
                    snprintf(line, sizeof(line), "%s (%s)", sh->timestamp,
                             (sh->num_players == net->num_players) ? k_st_ok[L] : k_st_mismatch[L]);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 332, 90, 0x8F, 1, 0);
                } else {
                    snprintf(line, sizeof(line), k_empty_slot_fmt[L], sl + 1);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)line, phrasebook, 332, 77, 0x8F, 1, 0);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)k_sav_l2[L], phrasebook, 332, 90, 0x8F, 1, 0);
                }
            }

            /* 4-Player Lobby Table (fixed pixel column X-coordinates across all proportional fonts & languages) */
            snprintf(line, sizeof(line), k_lby_col_lobby[L], net->num_players);
            hg_blit_text(&scanv, &sf, (const uint8_t *)line,              phrasebook,  36, 111, 0x8F, 1, 0);
            hg_blit_text(&scanv, &sf, (const uint8_t *)k_lby_col_name[L],  phrasebook, 156, 111, 0x8F, 1, 0);
            hg_blit_text(&scanv, &sf, (const uint8_t *)k_lby_col_role[L],  phrasebook, 368, 111, 0x8F, 1, 0);
            hg_blit_text(&scanv, &sf, (const uint8_t *)k_lby_col_stat[L],  phrasebook, 468, 111, 0x8F, 1, 0);
            for (int s = 0; s < 4; s++) {
                int16_t ry = (int16_t)(123 + s * 11 + (s / 2));
                const HG_NetSlot *ns = &net->slots[s];
                if (ns->occupied) {
                    char slot_txt[24], name_txt[20];
                    snprintf(slot_txt, sizeof(slot_txt), "P%d%s", s + 1, (s == net->local_slot) ? k_you_tag[L] : "");
                    snprintf(name_txt, sizeof(name_txt), "%.15s", ns->name);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)slot_txt,                              phrasebook,  36, ry, 0x8F, 1, 0);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)name_txt,                              phrasebook, 156, ry, 0x8F, 1, 0);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)((s == 0) ? k_role_host[L] : k_role_client[L]), phrasebook, 368, ry, 0x8F, 1, 0);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)(ns->ready ? k_st_ready[L] : k_st_wait[L]),     phrasebook, 468, ry, 0x8F, 1, 0);
                } else {
                    char slot_txt[16];
                    snprintf(slot_txt, sizeof(slot_txt), "P%d", s + 1);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)slot_txt,     phrasebook,  36, ry, 0x8F, 1, 0);
                    hg_blit_text(&scanv, &sf, (const uint8_t *)k_open_sl[L], phrasebook, 156, ry, 0x8F, 1, 0);
                }
            }

            /* Bottom Buttons (centered horizontally inside boxes: ctrl 8 at x=24..198, ctrl 9 at x=208..432, ctrl 10 at x=442..614) */
            bool loc_rdy = net->slots[net->local_slot].ready;
            blit_net_button_text(&scanv, &sf, loc_rdy ? k_rdy_on[L] : k_rdy_off[L],                   phrasebook,  24, 174, 177);
            blit_net_button_text(&scanv, &sf, (!net->active || net->is_host) ? k_start_h[L] : k_wait_h[L], phrasebook, 208, 224, 177);
            blit_net_button_text(&scanv, &sf, k_main_m[L],                                            phrasebook, 442, 172, 177);

            /* Status Footer (translate any English status message to active language L!) */
            if (net->status_msg[0]) {
                static const struct { const char *t[6]; } k_net_stat_tr[] = {
                    {{
                        "Ready: Host a server or select a LAN server to Join",
                        "Pret: Hebergez un serveur ou rejoignez un serveur LAN",
                        "Bereit: Server hosten oder LAN-Server zum Beitreten wahlen",
                        "Pronto: Ospita un server o seleziona un server LAN",
                        "Listo: Crea un servidor o selecciona un servidor LAN",
                        "Hazir: Sunucu kurun veya katilmak icin LAN sunucusu secin"
                    }},
                    {{
                        "Disconnected.",
                        "Deconnecte.",
                        "Verbindung getrennt.",
                        "Disconnesso.",
                        "Desconectado.",
                        "Baglanti kesildi."
                    }},
                    {{
                        "Only the Host can start the game!",
                        "Seul l'hote peut lancer la partie !",
                        "Nur der Host kann das Spiel starten!",
                        "Solo l'Host puo avviare la partita!",
                        "Solo el Host puede iniciar la partida!",
                        "Oyunu sadece Kurucu baslatabilir!"
                    }},
                    {{
                        "Cannot start: All connected players must be READY!",
                        "Impossible de lancer : tous les joueurs doivent etre PRETS !",
                        "Start nicht moglich: Alle Spieler mussen BEREIT sein!",
                        "Impossibile avviare: tutti i giocatori devono essere PRONTI!",
                        "No se puede iniciar: todos los jugadores deben estar LISTOS!",
                        "Baslatilamiyor: Tum bagli oyuncular HAZIR olmalidir!"
                    }},
                    {{
                        "Cannot load: Selected MP Save Slot is empty!",
                        "Impossible de charger : l'emplacement MP est vide !",
                        "Laden nicht moglich: Der gewahlte MP-Platz ist leer!",
                        "Impossibile caricare: lo slot MP selezionato e vuoto!",
                        "No se puede cargar: la ranura MP seleccionada esta vacia!",
                        "Yuklenemiyor: Secilen MP Kayit Yuvasi bos!"
                    }},
                    {{
                        "Disconnected from Host - Returned to Lobby.",
                        "Deconnecte de l'hote - Retour au salon.",
                        "Vom Host getrennt - Zuruck zur Lobby.",
                        "Disconnesso dall'Host - Ritorno alla Lobby.",
                        "Desconectado del Host - De vuelta a la Sala.",
                        "Kurucuyla baglanti kesildi - Lobiye donuldu."
                    }},
                    {{
                        "Host disconnected - Game Auto-saved by Host.",
                        "L'hote s'est deconnecte - Partie sauvegardee par l'hote.",
                        "Host getrennt - Spiel wurde vom Host automatisch gespeichert.",
                        "Host disconnesso - Partita salvata automaticamente dall'Host.",
                        "Host desconectado - Partida guardada automaticamente por el Host.",
                        "Kurucu ayrildi - Oyun Kurucu tarafindan otomatik kaydedildi."
                    }},
                    {{
                        "Disconnected - Game Auto-saved!",
                        "Deconnecte - Partie sauvegardee automatiquement !",
                        "Getrennt - Spiel automatisch gespeichert!",
                        "Disconnesso - Partita salvata automaticamente!",
                        "Desconectado - Partida guardada automaticamente!",
                        "Baglanti kesildi - Oyun otomatik kaydedildi!"
                    }},
                    {{
                        "Disconnected from server - Returned to Lobby.",
                        "Deconnecte du serveur - Retour au salon.",
                        "Vom Server getrennt - Zuruck zur Lobby.",
                        "Disconnesso dal server - Ritorno alla Lobby.",
                        "Desconectado del servidor - De vuelta a la Sala.",
                        "Sunucuyla baglanti kesildi - Lobiye donuldu."
                    }},
                    {{
                        "Connection timed out - Returned to Lobby.",
                        "Delai de connexion expire - Retour au salon.",
                        "Zeituberschreitung - Zuruck zur Lobby.",
                        "Connessione scaduta - Ritorno alla Lobby.",
                        "Tiempo de espera agotado - De vuelta a la Sala.",
                        "Baglanti zaman asimina ugradi - Lobiye donuldu."
                    }},
                    {{
                        "Mission Completed! Returned to Lobby.",
                        "Mission accomplie ! Retour au salon.",
                        "Mission abgeschlossen! Zuruck zur Lobby.",
                        "Missione completata! Ritorno alla Lobby.",
                        "Mision completada! De vuelta a la Sala.",
                        "Gorev Tamamlandi! Lobiye donuldu."
                    }},
                    {{
                        "Returned to Lobby.",
                        "Retour au salon.",
                        "Zuruck zur Lobby.",
                        "Ritorno alla Lobby.",
                        "De vuelta a la Sala.",
                        "Lobiye donuldu."
                    }},
                    {{
                        "Error: Port already in use",
                        "Erreur : Port deja utilise",
                        "Fehler: Port bereits belegt",
                        "Errore: Porta gia in uso",
                        "Error: Puerto ya en uso",
                        "Hata: Port zaten kullanimda"
                    }},
                    {{
                        "Error: Invalid IP address",
                        "Erreur : Adresse IP invalide",
                        "Fehler: Ungultige IP-Adresse",
                        "Errore: Indirizzo IP non valido",
                        "Error: Direccion IP no valida",
                        "Hata: Gecersiz IP adresi"
                    }},
                    {{
                        "Error: Could not resolve host / IP",
                        "Erreur : Hote / IP introuvable",
                        "Fehler: Host / IP nicht auflosbar",
                        "Errore: Impossibile risolvere Host / IP",
                        "Error: No se pudo resolver Host / IP",
                        "Hata: Sunucu / IP cozulemedi"
                    }},
                    {{
                        "Error: Connection refused by host",
                        "Erreur : Connexion refusee par l'hote",
                        "Fehler: Verbindung vom Host abgelehnt",
                        "Errore: Connessione rifiutata dall'Host",
                        "Error: Conexion rechazada por el Host",
                        "Hata: Baglanti kurucu tarafindan reddedildi"
                    }},
                    {{
                        "Error: Failed to create TCP host socket",
                        "Erreur : Impossible de creer le socket hote TCP",
                        "Fehler: TCP-Host-Socket konnte nicht erstellt werden",
                        "Errore: Impossibile creare il socket TCP dell'Host",
                        "Error: No se pudo crear el socket TCP del Host",
                        "Hata: TCP sunucu soketi olusturulamadi"
                    }},
                    {{
                        "Error: Failed to create client socket",
                        "Erreur : Impossible de creer le socket client",
                        "Fehler: Client-Socket konnte nicht erstellt werden",
                        "Errore: Impossibile creare il socket client",
                        "Error: No se pudo crear el socket cliente",
                        "Hata: Istemci soketi olusturulamadi"
                    }}
                };
                const char *st_txt = net->status_msg;
                char tr_stat[128];
                if (L > 0 && L < 6) {
                    bool matched = false;
                    for (size_t i = 0; i < sizeof(k_net_stat_tr) / sizeof(k_net_stat_tr[0]); i++) {
                        if (strcmp(st_txt, k_net_stat_tr[i].t[0]) == 0) {
                            st_txt = k_net_stat_tr[i].t[L];
                            matched = true;
                            break;
                        }
                    }
                    unsigned u1 = 0, u2 = 0;
                    char s1[64];
                    if (!matched && strncmp(st_txt, "Hosting on port ", 16) == 0) {
                        u1 = (unsigned)atoi(st_txt + 16);
                        static const char * const fmt[6] = {
                            "Hosting on port %u (LAN Broadcast active)",
                            "Hebergement sur le port %u (Diffusion LAN active)",
                            "Host auf Port %u aktiv (LAN-Broadcast aktiv)",
                            "Server attivo sulla porta %u (Broadcast LAN attivo)",
                            "Servidor en puerto %u (Difusion LAN activa)",
                            "Port %u uzerinde sunucu aktif (LAN yayini acik)"
                        };
                        snprintf(tr_stat, sizeof(tr_stat), fmt[L], u1);
                        st_txt = tr_stat;
                    } else if (!matched && strncmp(st_txt, "Connected to ", 13) == 0) {
                        snprintf(s1, sizeof(s1), "%s", st_txt + 13);
                        char *sp = strchr(s1, ' ');
                        if (sp) *sp = '\0';
                        static const char * const fmt[6] = {
                            "Connected to %s", "Connecte a %s", "Verbunden mit %s",
                            "Connesso a %s", "Conectado a %s", "%s adresine baglandi"
                        };
                        snprintf(tr_stat, sizeof(tr_stat), fmt[L], s1);
                        st_txt = tr_stat;
                    } else if (!matched && strncmp(st_txt, "Player count mismatch! Save requires ", 37) == 0) {
                        u1 = (unsigned)atoi(st_txt + 37);
                        const char *lh = strstr(st_txt + 37, "Lobby has ");
                        u2 = lh ? (unsigned)atoi(lh + 10) : 0;
                        static const char * const fmt[6] = {
                            "Player count mismatch! Save requires %uP, Lobby has %uP.",
                            "Nombre de joueurs incompatible ! Sauvegarde: %uJ, Salon: %uJ.",
                            "Spieleranzahl stimmt nicht! Spielstand: %uS, Lobby: %uS.",
                            "Numero giocatori non valido! Salvataggio: %uG, Lobby: %uG.",
                            "Numero de jugadores no coincide! Partida: %uJ, Sala: %uJ.",
                            "Oyuncu sayisi uyumsuz! Kayit %uP gerektiriyor, Lobide %uP var."
                        };
                        snprintf(tr_stat, sizeof(tr_stat), fmt[L], u1, u2);
                        st_txt = tr_stat;
                    } else if (!matched && strstr(st_txt, " joined slot P") != NULL) {
                        const char *p = strstr(st_txt, " joined slot P");
                        u1 = (unsigned)atoi(p + 14);
                        static const char * const fmt[6] = {
                            "%.*s joined slot P%u", "%.*s a rejoint P%u", "%.*s ist P%u beigetreten",
                            "%.*s si e unito a P%u", "%.*s se unio a P%u", "%.*s P%u slotuna katildi"
                        };
                        snprintf(tr_stat, sizeof(tr_stat), fmt[L], (int)(p - st_txt), st_txt, u1);
                        st_txt = tr_stat;
                    } else if (!matched && strstr(st_txt, ") disconnected - Host Auto-saved!") != NULL) {
                        const char *p = strstr(st_txt, ") disconnected - Host Auto-saved!");
                        static const char * const fmt[6] = {
                            "%.*s) disconnected - Host Auto-saved!",
                            "%.*s) deconnecte - Sauvegarde auto par l'hote !",
                            "%.*s) getrennt - Automatisch vom Host gespeichert!",
                            "%.*s) disconnesso - Salvataggio auto dall'Host!",
                            "%.*s) desconectado - Guardado auto por el Host!",
                            "%.*s) ayrildi - Kurucu otomatik kaydetti!"
                        };
                        snprintf(tr_stat, sizeof(tr_stat), fmt[L], (int)(p - st_txt), st_txt);
                        st_txt = tr_stat;
                    }
                }
                hg_blit_text(&scanv, &sf, (const uint8_t *)st_txt, phrasebook, 26, 195, 0x8F, 1, 0);
            }

            static const uint16_t wp_pal16[16] = {
                0x000,0xFFF,0xCCD,0xAAC,0x88A,0x669,0x447,0x224,
                0x000,0xCFE,0xADC,0x8BA,0x697,0x565,0x343,0x121
            };
            uint32_t s_pal[16];
            for (int i = 0; i < 16; i++) s_pal[i] = hg_amiga12_to_argb(wp_pal16[i]);
            const uint32_t p_sz = 80U * 210U;
            for (int sy = 0; sy < 210; sy++) {
                int dy0 = sy * 2;
                if (dy0 + 1 >= 420) break;
                for (int sx = 0; sx < 640; sx++) {
                    uint32_t boff = (uint32_t)sy * 80U + (uint32_t)(sx >> 3);
                    int bit = 7 - (sx & 7);
                    uint8_t idx = (uint8_t)((((splanes[0 * p_sz + boff] >> bit) & 1U) << 0) |
                                            (((splanes[1 * p_sz + boff] >> bit) & 1U) << 1) |
                                            (((splanes[2 * p_sz + boff] >> bit) & 1U) << 2) |
                                            (((splanes[3 * p_sz + boff] >> bit) & 1U) << 3));
                    if (idx != 0) {
                        if (sx + 1 < 640 && dy0 + 2 < 420) {
                            out_argb_640x420[(dy0 + 1) * 640 + (sx + 1)] = 0xFF000000U;
                            out_argb_640x420[(dy0 + 2) * 640 + (sx + 1)] = 0xFF000000U;
                        }
                        out_argb_640x420[(dy0 + 0) * 640 + sx] = s_pal[idx];
                        out_argb_640x420[(dy0 + 1) * 640 + sx] = s_pal[idx];
                    }
                }
            }
            if (caret_x >= 0 && caret_x + 1 < 640) {
                for (int cy = 52; cy <= 68; cy++) {
                    out_argb_640x420[cy * 640 + caret_x]     = 0xFF66FF99U;
                    out_argb_640x420[cy * 640 + caret_x + 1] = 0xFF66FF99U;
                }
            }
            free(splanes);
        }
    }

    free(t_argb);
    free(planes);
}

static int trigger_start_game(HG_NetState *net) {
    if (!net) return HG_NET_ACT_NONE;
    if (net->active && !net->is_host) {
        hg_net_set_status(net, "Only the Host can start the game!");
        return HG_NET_ACT_NONE;
    }
    if (!net->active) {
        /* Auto-start local host on default port if user clicks Start Game directly */
        if (!hg_net_start_host(net, 0)) return HG_NET_ACT_NONE;
    }
    for (int s = 0; s < HG_NET_MAX_PEERS; s++) {
        if (net->slots[s].occupied && !net->slots[s].ready) {
            hg_net_set_status(net, "Cannot start: All connected players must be READY!");
            return HG_NET_ACT_NONE;
        }
    }
    net->slots[0].asset_hash = net->local_asset_hash;
    for (int s = 1; s < HG_NET_MAX_PEERS; s++) {
        if (net->slots[s].occupied &&
            (net->slots[0].asset_hash == 0 || net->slots[s].asset_hash != net->slots[0].asset_hash)) {
            hg_net_broadcast_status(net, "Error: Assets do not match.");
            return HG_NET_ACT_NONE;
        }
    }
    if (net->game_mode == 2) {
        /* Start from a saved game: check that slot is occupied AND # of players matches! */
        int sl = net->mp_save_slot;
        if (!net->mp_slot_occupied[sl]) {
            hg_net_set_status(net, "Cannot load: Selected MP Save Slot is empty!");
            return HG_NET_ACT_NONE;
        }
        int saved_np = net->mp_slot_info[sl].num_players;
        if (saved_np != net->num_players) {
            char emsg[80];
            snprintf(emsg, sizeof(emsg), "Player count mismatch! Save requires %dP, Lobby has %dP.", saved_np, net->num_players);
            hg_net_set_status(net, emsg);
            return HG_NET_ACT_NONE;
        }
        return HG_NET_ACT_START_LOAD;
    }
    /* New Campaign or Short Action -> Enter Online Multiplayer Character Selection (Scene 3) with completely clean unlocked slots! */
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        net->slots[i].char_locked = false;
        net->slots[i].char_id     = 0;
        net->chsel_cursor[i]      = 0;
    }
    host_broadcast_lobby(net);
    net->session_num_players = net->num_players;
    uint8_t dummy = 1;
    broadcast_packet(net, HG_NMSG_START_CHSEL, &dummy, 1, -1);
    return HG_NET_ACT_START_CHSEL;
}

static void toggle_local_ready(HG_NetState *net) {
    if (!net) return;
    int s = net->local_slot;
    net->slots[s].ready = !net->slots[s].ready;
    if (net->active) {
        if (net->is_host) {
            host_broadcast_lobby(net);
        } else {
            uint8_t p[2] = { (uint8_t)s, net->slots[s].ready ? 1 : 0 };
            broadcast_packet(net, HG_NMSG_READY_TOGGLE, p, 2, -1);
        }
    }
}

int hg_net_gui_handle_key(HG_NetState *net, SDL_Keycode sym, const char *text_input) {
    if (!net) return HG_NET_ACT_NONE;

    if (net->edit_field != 0) {
        char *buf = (net->edit_field == 1) ? net->player_name : net->ip_port_str;
        /* Limit Player Name field to at most 15 characters; IP:Port / domain up to 127 chars */
        size_t max_len = (net->edit_field == 1) ? 15 : (sizeof(net->ip_port_str) - 1);
        size_t len = strlen(buf);
        if (net->edit_cursor < 0) net->edit_cursor = 0;
        if ((size_t)net->edit_cursor > len) net->edit_cursor = (int)len;

        if (sym == SDLK_RETURN || sym == SDLK_ESCAPE || sym == SDLK_TAB) {
            net->edit_field = 0;
            net->player_name[15] = '\0';
            snprintf(net->slots[net->local_slot].name, sizeof(net->slots[net->local_slot].name), "%.15s", net->player_name);
            if (net->active && net->is_host) host_broadcast_lobby(net);
        } else if (sym == SDLK_LEFT) {
            if (net->edit_cursor > 0) net->edit_cursor--;
        } else if (sym == SDLK_RIGHT) {
            if ((size_t)net->edit_cursor < len) net->edit_cursor++;
        } else if (sym == SDLK_HOME) {
            net->edit_cursor = 0;
        } else if (sym == SDLK_END) {
            net->edit_cursor = (int)len;
        } else if (sym == SDLK_BACKSPACE) {
            if (net->edit_cursor > 0) {
                int cur = net->edit_cursor;
                memmove(buf + cur - 1, buf + cur, len - (size_t)cur + 1);
                net->edit_cursor = cur - 1;
            }
        } else if (sym == SDLK_DELETE) {
            if ((size_t)net->edit_cursor < len) {
                int cur = net->edit_cursor;
                memmove(buf + cur, buf + cur + 1, len - (size_t)cur);
            }
        } else if (text_input && text_input[0] != '\0') {
            for (size_t ti = 0; text_input[ti] != '\0'; ti++) {
                unsigned char ch = (unsigned char)text_input[ti];
                if (ch >= 32 && ch < 127) {
                    len = strlen(buf);
                    if (len < max_len) {
                        int cur = net->edit_cursor;
                        if (cur < 0) cur = 0;
                        if ((size_t)cur > len) cur = (int)len;
                        memmove(buf + cur + 1, buf + cur, len - (size_t)cur + 1);
                        buf[cur] = (char)ch;
                        net->edit_cursor = cur + 1;
                    }
                }
            }
        }
        return HG_NET_ACT_NONE;
    }

    if (sym == SDLK_ESCAPE) {
        return HG_NET_ACT_BACK_MENU;
    } else if (sym == SDLK_UP) {
        net->selected_ctrl = (net->selected_ctrl > 0) ? (net->selected_ctrl - 1) : 10;
    } else if (sym == SDLK_DOWN || sym == SDLK_TAB) {
        net->selected_ctrl = (net->selected_ctrl + 1) % 11;
    } else if (sym == SDLK_LEFT || sym == SDLK_RIGHT) {
        int dir = (sym == SDLK_RIGHT) ? 1 : -1;
        if (net->selected_ctrl == 6 && (!net->active || net->is_host)) {
            net->game_mode = (net->game_mode + dir + 3) % 3;
            if (net->active && net->is_host) host_broadcast_lobby(net);
        } else if (net->selected_ctrl == 7 && (!net->active || net->is_host)) {
            if (net->game_mode == 1) {
                net->action_map_idx = (net->action_map_idx + dir + 17) % 17;
            } else if (net->game_mode == 2) {
                net->mp_save_slot = (net->mp_save_slot + dir + HG_MAX_SAVE_SLOTS) % HG_MAX_SAVE_SLOTS;
            }
            if (net->active && net->is_host) host_broadcast_lobby(net);
        } else if (net->selected_ctrl == 5 && net->lan_count > 0) {
            net->selected_lan = (net->selected_lan + dir + net->lan_count) % net->lan_count;
            const HG_LanServerInfo *ls = &net->lan_servers[net->selected_lan];
            snprintf(net->ip_port_str, sizeof(net->ip_port_str), "%s:%u", ls->ip_str, (unsigned)ls->port);
        }
    } else if (sym == SDLK_RETURN || sym == SDLK_SPACE) {
        switch (net->selected_ctrl) {
            case 0: net->edit_field = 1; net->edit_cursor = (int)strlen(net->player_name); break;
            case 1: net->edit_field = 2; net->edit_cursor = (int)strlen(net->ip_port_str); break;
            case 2: hg_net_start_host(net, 0); break;
            case 3: hg_net_join_server(net, net->ip_port_str); break;
            case 4: hg_net_disconnect(net); break;
            case 5:
                if (net->lan_count > 0) {
                    const HG_LanServerInfo *ls = &net->lan_servers[net->selected_lan % net->lan_count];
                    snprintf(net->ip_port_str, sizeof(net->ip_port_str), "%s:%u", ls->ip_str, (unsigned)ls->port);
                    hg_net_join_server(net, net->ip_port_str);
                }
                break;
            case 6:
                if (!net->active || net->is_host) {
                    net->game_mode = (net->game_mode + 1) % 3;
                    if (net->active && net->is_host) host_broadcast_lobby(net);
                }
                break;
            case 7:
                if (!net->active || net->is_host) {
                    if (net->game_mode == 1) net->action_map_idx = (net->action_map_idx + 1) % 17;
                    else if (net->game_mode == 2) net->mp_save_slot = (net->mp_save_slot + 1) % HG_MAX_SAVE_SLOTS;
                    if (net->active && net->is_host) host_broadcast_lobby(net);
                }
                break;
            case 8: toggle_local_ready(net); break;
            case 9: return trigger_start_game(net);
            case 10: return HG_NET_ACT_BACK_MENU;
        }
    }
    return HG_NET_ACT_NONE;
}

static int hit_test_net_gui(int x, int y) {
    if (y >= 48 && y < 72) {
        if (x >= 156 && x < 330) return 0;
        if (x >= 400 && x < 614) return 1;
    } else if (y >= 78 && y < 104) {
        if (x >= 24  && x < 208) return 2;
        if (x >= 220 && x < 404) return 3;
        if (x >= 416 && x < 614) return 4;
    } else if (y >= 112 && y < 208) {
        if (x >= 24 && x < 314) return 5;
        if (x >= 326 && x < 614) {
            if (y < 140) return 6;
            return 7;
        }
    } else if (y >= 346 && y < 376) {
        if (x >= 24  && x < 198) return 8;
        if (x >= 208 && x < 432) return 9;
        if (x >= 442 && x < 614) return 10;
    }
    return -1;
}

void hg_net_gui_handle_hover(HG_NetState *net, int x640, int y420) {
    if (!net) return;
    int h = hit_test_net_gui(x640, y420);
    if (h >= 0) net->selected_ctrl = h;
}

int hg_net_gui_handle_click(HG_NetState *net, int x640, int y420) {
    if (!net) return HG_NET_ACT_NONE;
    int h = hit_test_net_gui(x640, y420);
    net->edit_field = 0;
    if (h < 0) return HG_NET_ACT_NONE;
    net->selected_ctrl = h;
    if (h == 5 && net->lan_count > 0) {
        int row = (y420 - 138) / 21;
        if (row >= 0 && row < net->lan_count) {
            net->selected_lan = row;
            const HG_LanServerInfo *ls = &net->lan_servers[row];
            snprintf(net->ip_port_str, sizeof(net->ip_port_str), "%s:%u", ls->ip_str, (unsigned)ls->port);
        }
    }
    return hg_net_gui_handle_key(net, SDLK_RETURN, NULL);
}
