#include "hg_settings.h"
#include "hg_scrolly_tr.h"
#include "hg_audio.h"
#include "hg_video.h"
#include "hg_endian.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *k_ctrl_names[6][HG_CTRL_COUNT] = {
    { "Mouse", "Mouse + Keys", "Keyboard", "Gamepad 1", "Gamepad 2", "Gamepad 3", "Gamepad 4", "Touch" },
    { "Souris", "Souris+Clavier", "Clavier", "Manette 1", "Manette 2", "Manette 3", "Manette 4", "Tactile" },
    { "Maus", "Maus+Tastatur", "Tastatur", "Gamepad 1", "Gamepad 2", "Gamepad 3", "Gamepad 4", "Touch" },
    { "Mouse", "Mouse+Tastiera", "Tastiera", "Gamepad 1", "Gamepad 2", "Gamepad 3", "Gamepad 4", "Touch" },
    { "Raton", "Raton+Teclado", "Teclado", "Mando 1", "Mando 2", "Mando 3", "Mando 4", "Tactil" },
    { "Fare", "Fare + Tuslar", "Klavye", "Kumanda 1", "Kumanda 2", "Kumanda 3", "Kumanda 4", "Dokunmatik" }
};

static const char *k_profile_names[6][5] = {
    { "Player 1", "Player 2", "Player 3", "Player 4", "Common / Shortcuts" },
    { "Joueur 1", "Joueur 2", "Joueur 3", "Joueur 4", "Raccourcis" },
    { "Spieler 1", "Spieler 2", "Spieler 3", "Spieler 4", "Kurzwahltasten" },
    { "Giocatore 1", "Giocatore 2", "Giocatore 3", "Giocatore 4", "Scorciatoie" },
    { "Jugador 1", "Jugador 2", "Jugador 3", "Jugador 4", "Atajos" },
    { "Oyuncu 1", "Oyuncu 2", "Oyuncu 3", "Oyuncu 4", "Kisayollar" }
};

static const char *k_bind_names[6][HG_BIND_COUNT] = {
    {
        "Move Forward", "Move Backward", "Turn Left", "Turn Right", "Strafe Left", "Strafe Right",
        "Fire (Hold+U/D: Block)", "Reload Weapon", "Cycle HUD Tab", "Pick Up Item", "Drop Item", "Switch Char", "Follow Mode"
    },
    {
        "Avancer", "Reculer", "Tourner Gauche", "Tourner Droite", "Pas Gauche", "Pas Droite",
        "Tirer (Maint+H/B: Bloc)", "Recharger", "Changer HUD", "Ramasser Objet", "Poser Objet", "Changer Perso", "Mode Suivre"
    },
    {
        "Vorwarts", "Ruckwarts", "Links Drehen", "Rechts Drehen", "Links Schritt", "Rechts Schritt",
        "Feuer (Halt+O/U: Block)", "Nachladen", "HUD Wechseln", "Gegenst. Nehmen", "Gegenst. Ablegen", "Char Wechseln", "Folgemodus"
    },
    {
        "Avanti", "Indietro", "Gira Sinistra", "Gira Destra", "Passo Sinistra", "Passo Destra",
        "Fuoco (Tieni+S/G: Blocco)", "Ricarica Arma", "Cambia HUD", "Raccogli Oggetto", "Lascia Oggetto", "Cambia Pers.", "Mod. Segui"
    },
    {
        "Avanzar", "Retroceder", "Girar Izquierda", "Girar Derecha", "Paso Izquierda", "Paso Derecha",
        "Fuego (Mant+A/A: Bloque)", "Recargar Arma", "Cambiar HUD", "Recoger Objeto", "Soltar Objeto", "Cambiar Pers.", "Modo Seguir"
    },
    {
        "Ileri Git", "Geri Git", "Sola Don", "Saga Don", "Sola Kay", "Saga Kay",
        "Ates (Basili+Y/A: Blok)", "Sarjor Degistir", "HUD Degistir", "Esya Al", "Esya Birak", "Karakter Sec", "Takip Modu"
    }
};

static const char *k_common_names[6][6] = {
    { "Quick Save", "Quick Load", "P1 Select Char 1", "P1 Select Char 2", "P1 Select Char 3", "P1 Select Char 4" },
    { "Sauvegarde Rapide", "Chargement Rapide", "J1 Choisir Perso 1", "J1 Choisir Perso 2", "J1 Choisir Perso 3", "J1 Choisir Perso 4" },
    { "Schnellspeichern", "Schnellladen", "S1 Char 1 Wahlen", "S1 Char 2 Wahlen", "S1 Char 3 Wahlen", "S1 Char 4 Wahlen" },
    { "Salvataggio Rapido", "Caricamento Rapido", "G1 Selez. Pers. 1", "G1 Selez. Pers. 2", "G1 Selez. Pers. 3", "G1 Selez. Pers. 4" },
    { "Guardado Rapido", "Carga Rapida", "J1 Selec. Pers. 1", "J1 Selec. Pers. 2", "J1 Selec. Pers. 3", "J1 Selec. Pers. 4" },
    { "Hizli Kaydet", "Hizli Yukle", "O1 Karakter 1 Sec", "O1 Karakter 2 Sec", "O1 Karakter 3 Sec", "O1 Karakter 4 Sec" }
};

/* Non-overlapping default keyboard bindings for Players 1..4 */
static const int k_default_keys[4][HG_BIND_COUNT] = {
    /* Player 1: WASD + QE + Space/R/Tab/G/X/C/F */
    { SDLK_w, SDLK_s, SDLK_a, SDLK_d, SDLK_q, SDLK_e,
      SDLK_SPACE, SDLK_r, SDLK_TAB, SDLK_g, SDLK_x, SDLK_c, SDLK_f },
    /* Player 2: Arrows + ,/. + Return/RShift/RAlt/Backspace///;/' */
    { SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_COMMA, SDLK_PERIOD,
      SDLK_RETURN, SDLK_RSHIFT, SDLK_RALT, SDLK_BACKSPACE, SDLK_SLASH, SDLK_SEMICOLON, SDLK_QUOTE },
    /* Player 3: IJKL + UO + H/Y/T/N/B/Z/V */
    { SDLK_i, SDLK_k, SDLK_j, SDLK_l, SDLK_u, SDLK_o,
      SDLK_h, SDLK_y, SDLK_t, SDLK_n, SDLK_b, SDLK_z, SDLK_v },
    /* Player 4: Numpad 8/5/4/6 + 7/9 + 0/Enter/+/1/3/-/. */
    { SDLK_KP_8, SDLK_KP_5, SDLK_KP_4, SDLK_KP_6, SDLK_KP_7, SDLK_KP_9,
      SDLK_KP_0, SDLK_KP_ENTER, SDLK_KP_PLUS, SDLK_KP_1, SDLK_KP_3, SDLK_KP_MINUS, SDLK_KP_PERIOD }
};

static const int k_default_p1_chars[4] = { SDLK_1, SDLK_2, SDLK_3, SDLK_4 };

static const int k_default_pad_binds[HG_BIND_COUNT] = {
    HG_PAD_AXIS_LU,                      /* HG_BIND_FORWARD      (Left Analog Y+)  */
    HG_PAD_AXIS_LD,                      /* HG_BIND_BACKWARD     (Left Analog Y-)  */
    HG_PAD_AXIS_LL,                      /* HG_BIND_TURN_LEFT    (Left Analog X-)  */
    HG_PAD_AXIS_LR,                      /* HG_BIND_TURN_RIGHT   (Left Analog X+)  */
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER,  /* HG_BIND_STRAFE_LEFT  (LB / L1)         */
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, /* HG_BIND_STRAFE_RIGHT (RB / R1)         */
    HG_PAD_AXIS_RU,                      /* HG_BIND_ACTIVATE     (Right Analog Y+) */
    HG_PAD_AXIS_RD,                      /* HG_BIND_RELOAD       (Right Analog Y-) */
    SDL_CONTROLLER_BUTTON_X,             /* HG_BIND_CYCLE_HUD    */
    SDL_CONTROLLER_BUTTON_A,             /* HG_BIND_PICKUP       */
    SDL_CONTROLLER_BUTTON_B,             /* HG_BIND_DROP         */
    SDL_CONTROLLER_BUTTON_Y,             /* HG_BIND_NEXT_MERC    */
    SDL_CONTROLLER_BUTTON_BACK           /* HG_BIND_FOLLOW_MODE  */
};

static const int k_default_pad_binds_alt[HG_BIND_COUNT] = {
    SDL_CONTROLLER_BUTTON_DPAD_UP,    /* HG_BIND_FORWARD      (Simultaneous D-Pad Up)    */
    SDL_CONTROLLER_BUTTON_DPAD_DOWN,  /* HG_BIND_BACKWARD     (Simultaneous D-Pad Down)  */
    SDL_CONTROLLER_BUTTON_DPAD_LEFT,  /* HG_BIND_TURN_LEFT    (Simultaneous D-Pad Left)  */
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT, /* HG_BIND_TURN_RIGHT   (Simultaneous D-Pad Right) */
    HG_PAD_UNASSIGNED,                /* HG_BIND_STRAFE_LEFT  */
    HG_PAD_UNASSIGNED,                /* HG_BIND_STRAFE_RIGHT */
    HG_PAD_UNASSIGNED,                /* HG_BIND_ACTIVATE     */
    HG_PAD_UNASSIGNED,                /* HG_BIND_RELOAD       */
    HG_PAD_UNASSIGNED,                /* HG_BIND_CYCLE_HUD    */
    HG_PAD_UNASSIGNED,                /* HG_BIND_PICKUP       */
    HG_PAD_UNASSIGNED,                /* HG_BIND_DROP         */
    HG_PAD_UNASSIGNED,                /* HG_BIND_NEXT_MERC    */
    HG_PAD_UNASSIGNED                 /* HG_BIND_FOLLOW_MODE  */
};

static const char *pad_button_short_name(int btn) {
    if (btn < 0) return "---";
    switch (btn) {
        case SDL_CONTROLLER_BUTTON_A:             return "A / Cross";
        case SDL_CONTROLLER_BUTTON_B:             return "B / Circle";
        case SDL_CONTROLLER_BUTTON_X:             return "X / Square";
        case SDL_CONTROLLER_BUTTON_Y:             return "Y / Triangle";
        case SDL_CONTROLLER_BUTTON_BACK:          return "Back / Select";
        case SDL_CONTROLLER_BUTTON_GUIDE:         return "Guide";
        case SDL_CONTROLLER_BUTTON_START:         return "Start";
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return "L3 Click";
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return "R3 Click";
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return "LB / L1";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "RB / R1";
        case SDL_CONTROLLER_BUTTON_DPAD_UP:       return "D-Pad Up";
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return "D-Pad Down";
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return "D-Pad Left";
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return "D-Pad Right";
        case HG_PAD_BTN_LT:                       return "LT / L2";
        case HG_PAD_BTN_RT:                       return "RT / R2";
        case HG_PAD_AXIS_LU:                      return "L-Stick Up";
        case HG_PAD_AXIS_LD:                      return "L-Stick Down";
        case HG_PAD_AXIS_LL:                      return "L-Stick Left";
        case HG_PAD_AXIS_LR:                      return "L-Stick Right";
        case HG_PAD_AXIS_RU:                      return "R-Stick Up";
        case HG_PAD_AXIS_RD:                      return "R-Stick Down";
        case HG_PAD_AXIS_RL:                      return "R-Stick Left";
        case HG_PAD_AXIS_RR:                      return "R-Stick Right";
        default:                                  return "Pad Btn";
    }
}

const char *hg_settings_map_name_lang(int map_num, int lang) {
    if (lang < 0 || lang >= 6) lang = 0;
    switch (map_num) {
        case  1: { static const char * const s[6] = { "Entry Zone 1", "Zone d'Entree 1", "Eingangszone 1", "Zona d'Ingresso 1", "Zona de Entrada 1", "Giris Bolgesi 1" }; return s[lang]; }
        case  2: { static const char * const s[6] = { "Entry Zone 2", "Zone d'Entree 2", "Eingangszone 2", "Zona d'Ingresso 2", "Zona de Entrada 2", "Giris Bolgesi 2" }; return s[lang]; }
        case  3: { static const char * const s[6] = { "Waste Disposal", "Traitement Dechets", "Abfallentsorgung", "Smaltimento Rifiuti", "Residuos", "Atik Bertaraf" }; return s[lang]; }
        case  4: { static const char * const s[6] = { "The Sewers", "Les Egouts", "Die Kanalisation", "Le Fogne", "Las Cloacas", "Kanalizasyon" }; return s[lang]; }
        case  5: { static const char * const s[6] = { "Bio-Research", "Bio-Recherche", "Bio-Forschung", "Bio-Ricerca", "Bio-Investigacion", "Biyo-Arastirma" }; return s[lang]; }
        case  6: { static const char * const s[6] = { "Storage Complex", "Complexe Stockage", "Lagerkomplex", "Complesso Deposito", "Complejo Almacen", "Depo Kompleksi" }; return s[lang]; }
        case  7: { static const char * const s[6] = { "Hydroponics", "Hydroponie", "Hydroponik", "Idroponica", "Hidroponia", "Hidroponik" }; return s[lang]; }
        case  8: { static const char * const s[6] = { "Security Sector", "Secteur Securite", "Sicherheitssektor", "Settore Sicurezza", "Sector Seguridad", "Guvenlik Sektoru" }; return s[lang]; }
        case  9: { static const char * const s[6] = { "Power Core", "Coeur Energetique", "Energiekern", "Nucleo Energia", "Nucleo de Energia", "Guc Cekirdegi" }; return s[lang]; }
        case 10: { static const char * const s[6] = { "Chemical Plant", "Usine Chimique", "Chemiewerk", "Impianto Chimico", "Planta Quimica", "Kimya Tesisi" }; return s[lang]; }
        case 11: { static const char * const s[6] = { "Data Centre", "Centre de Donnees", "Datenzentrum", "Centro Dati", "Centro de Datos", "Veri Merkezi" }; return s[lang]; }
        case 12: { static const char * const s[6] = { "Command Bunker", "Bunker Commande", "Kommandobunker", "Bunker Comando", "Bunker de Mando", "Komuta Siginagi" }; return s[lang]; }
        case 14: { static const char * const s[6] = { "Cooling Towers", "Tours Refroidiss.", "Kuhlturme", "Torri Raffreddam.", "Torres Enfriam.", "Sogutma Kuleleri" }; return s[lang]; }
        case 15: { static const char * const s[6] = { "Defense Grid", "Reseau de Defense", "Verteidigungsnetz", "Rete di Difesa", "Red de Defensa", "Savunma Agi" }; return s[lang]; }
        case 17: { static const char * const s[6] = { "Foundry", "Fonderie", "Giesserei", "Fonderia", "Fundicion", "Dokumhane" }; return s[lang]; }
        case 18: { static const char * const s[6] = { "Bio-Containment", "Bio-Confinement", "Bio-Eindammung", "Bio-Contenimento", "Bio-Contencion", "Biyo-Karantina" }; return s[lang]; }
        case 19: { static const char * const s[6] = { "Reactor Access", "Acces Reacteur", "Reaktorzugang", "Accesso Reattore", "Acceso al Reactor", "Reaktor Erisimi" }; return s[lang]; }
        case 20: { static const char * const s[6] = { "Orbital Control", "Controle Orbital", "Orbitalkontrolle", "Controllo Orbitale", "Control Orbital", "Yorunge Kontrol" }; return s[lang]; }
        case 21: { static const char * const s[6] = { "Spaceport", "Spatioport", "Raumhafen", "Spazioporto", "Puerto Espacial", "Uzay Limani" }; return s[lang]; }
        case 23: { static const char * const s[6] = { "Animal Enclosure", "Enclos d'Animaux", "Tiergehege", "Recinto Animali", "Recinto Animal", "Hayvan Barinagi" }; return s[lang]; }
        case 25: { static const char * const s[6] = { "Reactor", "Reacteur", "Reaktor", "Reattore", "Reactor", "Reaktor" }; return s[lang]; }
        case 26: { static const char * const s[6] = { "Penitentiary", "Penitencier", "Gefangnis", "Penitenziario", "Penitenciaria", "Hapishane" }; return s[lang]; }
        case 27: { static const char * const s[6] = { "Staying Alive", "Rester en Vie", "Am Leben Bleiben", "Restare Vivi", "Sobrevivir", "Hayatta Kalma" }; return s[lang]; }
        case 28: { static const char * const s[6] = { "Garden of Jarrys", "Jardin de Jarrys", "Jarrys Garten", "Giardino di Jarrys", "Jardin de Jarrys", "Jarrys Bahcesi" }; return s[lang]; }
        case 29: { static const char * const s[6] = { "Lemming Wars 1", "Guerre Lemmings 1", "Lemming-Kriege 1", "Guerre Lemming 1", "Guerra Lemmings 1", "Lemming Savaslari 1" }; return s[lang]; }
        case 30: { static const char * const s[6] = { "Power Generator", "Generateur", "Stromgenerator", "Generatore", "Generador", "Guc Jeneratoru" }; return s[lang]; }
        case 31: { static const char * const s[6] = { "The Asylum", "L'Asile", "Die Anstalt", "Il Manicomio", "El Manicomio", "Akil Hastanesi" }; return s[lang]; }
        case 33: { static const char * const s[6] = { "Big Cheese", "Gros Bonnet", "Grosser Boss", "Pezzo Grosso", "Gran Jefe", "Buyuk Patron" }; return s[lang]; }
        case 34: { static const char * const s[6] = { "Escape To Death", "Fuite Mortelle", "Flucht in den Tod", "Fuga Mortale", "Fuga Mortal", "Olume Kacis" }; return s[lang]; }
        case 35: { static const char * const s[6] = { "Bat Mobile", "Bat Mobile", "Bat-Mobil", "Bat Mobile", "Bat Movil", "Yarasa Mobil" }; return s[lang]; }
        case 37: { static const char * const s[6] = { "Buckminster Park", "Parc Buckminster", "Buckminster-Park", "Parco Buckminster", "Parque Buckminster", "Buckminster Parki" }; return s[lang]; }
        case 38: { static const char * const s[6] = { "Leisure Centre", "Centre de Loisirs", "Freizeitzentrum", "Centro Ricreativo", "Centro de Ocio", "Eglence Merkezi" }; return s[lang]; }
        case 39: { static const char * const s[6] = { "Skeletal Hall", "Salle Squelette", "Skeletthalle", "Sala Scheletri", "Sala Esqueleto", "Iskelet Salonu" }; return s[lang]; }
        case 40: { static const char * const s[6] = { "Urban Dev", "Zone Urbaine", "Stadtgebiet", "Sviluppo Urbano", "Zona Urbana", "Kentsel Gelisim" }; return s[lang]; }
        case 41: { static const char * const s[6] = { "Shopping Mall", "Centre Commercial", "Einkaufszentrum", "Centro Commerciale", "Centro Comercial", "Alisveris Merkezi" }; return s[lang]; }
        case 42: { static const char * const s[6] = { "Lemming Wars 2", "Guerre Lemmings 2", "Lemming-Kriege 2", "Guerre Lemming 2", "Guerra Lemmings 2", "Lemming Savaslari 2" }; return s[lang]; }
        case 43: { static const char * const s[6] = { "Exploration", "Exploration", "Erkundung", "Esplorazione", "Exploracion", "Kesif" }; return s[lang]; }
        case 44: { static const char * const s[6] = { "Obstacles", "Obstacles", "Hindernisse", "Ostacoli", "Obstaculos", "Engeller" }; return s[lang]; }
        case 45: { static const char * const s[6] = { "Fire Fight", "Fusillade", "Feuergefecht", "Scontro a Fuoco", "Tiroteo", "Atesli Catisma" }; return s[lang]; }
        case 46: { static const char * const s[6] = { "Throwing Range", "Stand de Lancer", "Wurfstand", "Poligono di Lancio", "Campo de Tiro", "Atis Poligonu" }; return s[lang]; }
        case 47: { static const char * const s[6] = { "Sentry Duty", "Garde Sentinelle", "Wachdienst", "Servizio Sentinella", "Guardia Centinela", "Nobet Gorevi" }; return s[lang]; }
        default: { static const char * const s[6] = { "Graveyard Sector", "Secteur Cimetiere", "Friedhofssektor", "Settore Cimitero", "Sector Cementerio", "Mezarlik Sektoru" }; return s[lang]; }
    }
}

const char *hg_settings_map_name(int map_num) {
    return hg_settings_map_name_lang(map_num, 0);
}

static void keycode_short_name(int sym, char *out, size_t out_sz) {
    const char *kn = SDL_GetKeyName((SDL_Keycode)sym);
    if (!kn || kn[0] == '\0') {
        snprintf(out, out_sz, "Key %d", sym);
        return;
    }
    snprintf(out, out_sz, "%s", kn);
}

/* Check if controller c is currently occupied by another player (so it is removed from p's selectable list) */
static bool is_ctrl_taken_by_other(const HG_SettingsUI *ui, int p, HG_CtrlType c) {
    if (c == HG_CTRL_KEYBOARD) return false; /* Everyone can freely choose Keyboard */
    for (int o = 0; o < 4; o++) {
        if (o == p) continue;
        HG_CtrlType oc = ui->player_ctrl[o];
        if ((c == HG_CTRL_MOUSE || c == HG_CTRL_MOUSE_KB) &&
            (oc == HG_CTRL_MOUSE || oc == HG_CTRL_MOUSE_KB)) {
            return true; /* Mouse / Mouse + Keys occupied by another player */
        }
        if (c == HG_CTRL_TOUCH && oc == HG_CTRL_TOUCH) {
            return true; /* Touch occupied by another player */
        }
        if (c >= HG_CTRL_GAMEPAD1 && c <= HG_CTRL_GAMEPAD4 && oc == c) {
            return true; /* Same Gamepad X occupied by another player */
        }
    }
    return false;
}

static void enforce_unique_controller(HG_SettingsUI *ui, int changed_p) {
    HG_CtrlType c = ui->player_ctrl[changed_p];
    if (c == HG_CTRL_KEYBOARD) return;
    for (int p = 0; p < 4; p++) {
        if (p == changed_p) continue;
        HG_CtrlType oc = ui->player_ctrl[p];
        bool conflict = (oc == c) ||
                        ((c == HG_CTRL_MOUSE || c == HG_CTRL_MOUSE_KB) &&
                         (oc == HG_CTRL_MOUSE || oc == HG_CTRL_MOUSE_KB));
        if (conflict) {
            ui->player_ctrl[p] = HG_CTRL_KEYBOARD;
        }
    }
}

static HG_CtrlType step_available_ctrl(const HG_SettingsUI *ui, int p, int delta) {
    int cur = (int)ui->player_ctrl[p];
    int step = (delta >= 0) ? 1 : -1;
    for (int k = 1; k <= HG_CTRL_COUNT; k++) {
        int cand = (cur + step * k + HG_CTRL_COUNT * 4) % HG_CTRL_COUNT;
        if (!is_ctrl_taken_by_other(ui, p, (HG_CtrlType)cand)) {
            return (HG_CtrlType)cand;
        }
    }
    return HG_CTRL_KEYBOARD;
}

void hg_settings_save_config(const HG_SettingsUI *ui, const HG_Config *cfg) {
    if (!ui || !cfg) return;
    char cfg_path[512];
    hg_get_config_file_path(cfg_path, sizeof(cfg_path));
    FILE *f = fopen(cfg_path, "w");
    if (!f) return;
    fprintf(f, "sfx_vol=%d\n", hg_audio_get_sfx_volume());
    fprintf(f, "music_vol=%d\n", hg_audio_get_music_volume());
    fprintf(f, "fullscreen=%d\n", cfg->fullscreen ? 1 : 0);
    fprintf(f, "aspect_full=%d\n", cfg->aspect_full ? 1 : 0);
    fprintf(f, "large_viewport=%d\n", cfg->large_viewport ? 1 : 0);
    fprintf(f, "language=%d\n", (int)cfg->language);
    fprintf(f, "quick_save=%d\n", ui->quick_save_key);
    fprintf(f, "quick_load=%d\n", ui->quick_load_key);
    for (int p = 0; p < 4; p++) {
        fprintf(f, "ctrl_%d=%d\n", p, (int)ui->player_ctrl[p]);
        fprintf(f, "p1char_%d=%d\n", p, ui->p1_char_keys[p]);
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            fprintf(f, "pbind_%d_%d=%d\n", p, k, ui->key_binds[p][k]);
        }
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            fprintf(f, "gbind_%d_%d=%d\n", p, k, ui->pad_binds[p][k]);
            fprintf(f, "gbind_alt_%d_%d=%d\n", p, k, ui->pad_binds_alt[p][k]);
        }
    }
    fclose(f);
}

static void hg_settings_load_config(HG_SettingsUI *ui, HG_Config *cfg) {
    char cfg_path[512];
    hg_get_config_file_path(cfg_path, sizeof(cfg_path));
    FILE *f = fopen(cfg_path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "sfx_vol=", 8) == 0) {
            int val = atoi(line + 8);
            hg_audio_set_sfx_volume(((val + 2) / 5) * 5);
        } else if (strncmp(line, "music_vol=", 10) == 0) {
            int val = atoi(line + 10);
            hg_audio_set_music_volume(((val + 2) / 5) * 5);
        } else if (strncmp(line, "fullscreen=", 11) == 0) {
            int val = atoi(line + 11);
            if (cfg) cfg->fullscreen = (val != 0);
        } else if (strncmp(line, "aspect_full=", 12) == 0) {
            int val = atoi(line + 12);
            if (cfg) cfg->aspect_full = (val != 0);
        } else if (strncmp(line, "large_viewport=", 15) == 0) {
            int val = atoi(line + 15);
            if (cfg) cfg->large_viewport = (val != 0);
        } else if (strncmp(line, "language=", 9) == 0) {
            int val = atoi(line + 9);
            if (cfg && val >= 0 && val < HG_LANG_COUNT) cfg->language = (HG_Language)val;
        } else if (strncmp(line, "quick_save=", 11) == 0) {
            int val = atoi(line + 11);
            if (val != 0) ui->quick_save_key = val;
        } else if (strncmp(line, "quick_load=", 11) == 0) {
            int val = atoi(line + 11);
            if (val != 0) ui->quick_load_key = val;
        } else if (strncmp(line, "quick_sl=", 9) == 0) {
            int val = atoi(line + 9);
            if (val != 0) ui->quick_save_key = val;
        } else if (strncmp(line, "ctrl_", 5) == 0) {
            int p = atoi(line + 5);
            const char *eq = strchr(line + 5, '=');
            if (eq) {
                int val = atoi(eq + 1);
                if (p >= 0 && p < 4 && val >= 0 && val < HG_CTRL_COUNT) {
                    ui->player_ctrl[p] = (HG_CtrlType)val;
                    enforce_unique_controller(ui, p);
                }
            }
        } else if (strncmp(line, "p1char_", 7) == 0) {
            int p = atoi(line + 7);
            const char *eq = strchr(line + 7, '=');
            if (eq) {
                int val = atoi(eq + 1);
                if (p >= 0 && p < 4 && val != 0) ui->p1_char_keys[p] = val;
            }
        } else if (strncmp(line, "pbind_", 6) == 0) {
            int p = atoi(line + 6);
            const char *us = strchr(line + 6, '_');
            const char *eq = us ? strchr(us + 1, '=') : NULL;
            if (us && eq) {
                int k = atoi(us + 1);
                int val = atoi(eq + 1);
                if (p >= 0 && p < 4 && k >= 0 && k < HG_BIND_COUNT && val != 0) ui->key_binds[p][k] = val;
            }
        } else if (strncmp(line, "gbind_alt_", 10) == 0) {
            int p = atoi(line + 10);
            const char *us = strchr(line + 10, '_');
            const char *eq = us ? strchr(us + 1, '=') : NULL;
            if (us && eq) {
                int k = atoi(us + 1);
                int val = atoi(eq + 1);
                if (p >= 0 && p < 4 && k >= 0 && k < HG_BIND_COUNT && val >= HG_PAD_UNASSIGNED && val < 256) {
                    ui->pad_binds_alt[p][k] = val;
                }
            }
        } else if (strncmp(line, "gbind_", 6) == 0) {
            int p = atoi(line + 6);
            const char *us = strchr(line + 6, '_');
            const char *eq = us ? strchr(us + 1, '=') : NULL;
            if (us && eq) {
                int k = atoi(us + 1);
                int val = atoi(eq + 1);
                if (p >= 0 && p < 4 && k >= 0 && k < HG_BIND_COUNT && val >= 0) ui->pad_binds[p][k] = val;
            }
        }
    }
    fclose(f);

    /* Ensure no two actions for the same player share a keycode (e.g. when upgrading an older config file) */
    for (int p = 0; p < 4; p++) {
        for (int k2 = 1; k2 < HG_BIND_COUNT; k2++) {
            for (int k1 = 0; k1 < k2; k1++) {
                if (ui->key_binds[p][k1] == ui->key_binds[p][k2]) {
                    /* Try assigning k_default_keys[p][k1] to k1 if unused, else assign an unused default to k2 */
                    int def1 = k_default_keys[p][k1];
                    bool def1_used = false;
                    for (int m = 0; m < HG_BIND_COUNT; m++) {
                        if (ui->key_binds[p][m] == def1) { def1_used = true; break; }
                    }
                    if (!def1_used) {
                        ui->key_binds[p][k1] = def1;
                    } else {
                        for (int m = 0; m < HG_BIND_COUNT; m++) {
                            int cand = k_default_keys[p][m];
                            bool used = false;
                            for (int n = 0; n < HG_BIND_COUNT; n++) {
                                if (ui->key_binds[p][n] == cand) { used = true; break; }
                            }
                            if (!used) {
                                ui->key_binds[p][k2] = cand;
                                break;
                            }
                        }
                    }
                    break;
                }
            }
        }
    }

    /* Remove any duplicate conflict between primary pad_binds and pad_binds_alt per player */
    for (int p = 0; p < 4; p++) {
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            int alt = ui->pad_binds_alt[p][k];
            if (alt < 0) continue;
            bool dup = false;
            for (int m = 0; m < HG_BIND_COUNT; m++) {
                if (ui->pad_binds[p][m] == alt) { dup = true; break; }
            }
            if (!dup) {
                for (int m = 0; m < k; m++) {
                    if (ui->pad_binds_alt[p][m] == alt) { dup = true; break; }
                }
            }
            if (dup) ui->pad_binds_alt[p][k] = HG_PAD_UNASSIGNED;
        }
    }
}

void hg_settings_refresh_slots(HG_SettingsUI *ui) {
    if (!ui) return;
    for (int i = 0; i < HG_MAX_SAVE_SLOTS; i++) {
        ui->slot_occupied[i] = false;
        memset(&ui->slot_info[i], 0, sizeof(ui->slot_info[i]));
        char path[512];
        hg_get_save_slot_path(i, ui->net_active, path, sizeof(path));
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        HG_SaveSlotHeader hdr;
        if (fread(&hdr, sizeof(hdr), 1, f) == 1 && hdr.magic == HG_SAVE_MAGIC) {
            hdr.map_name[sizeof(hdr.map_name) - 1] = '\0';
            hdr.timestamp[sizeof(hdr.timestamp) - 1] = '\0';
            ui->slot_info[i] = hdr;
            ui->slot_occupied[i] = true;
        }
        fclose(f);
    }
}

void hg_settings_reset_controls(HG_SettingsUI *ui, const HG_Config *cfg) {
    if (!ui) return;
#if defined(HG_PLATFORM_ANDROID)
    ui->player_ctrl[0] = HG_CTRL_TOUCH;
#else
    ui->player_ctrl[0] = HG_CTRL_MOUSE_KB;
#endif
    ui->player_ctrl[1] = HG_CTRL_KEYBOARD;
    ui->player_ctrl[2] = HG_CTRL_KEYBOARD;
    ui->player_ctrl[3] = HG_CTRL_KEYBOARD;
    hg_settings_save_config(ui, cfg);
#if defined(HG_PLATFORM_ANDROID)
    hg_settings_set_status(ui, "Controls reset (P1 Touch, P2-P4 Keyboard)");
#else
    hg_settings_set_status(ui, "Controls reset (P1 Mouse+Keys, P2-P4 Keyboard)");
#endif
}

void hg_settings_reset_keys(HG_SettingsUI *ui, const HG_Config *cfg) {
    if (!ui) return;
    for (int p = 0; p < 4; p++) {
        ui->p1_char_keys[p] = k_default_p1_chars[p];
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            ui->key_binds[p][k] = k_default_keys[p][k];
        }
    }
    ui->quick_save_key = SDLK_F5;
    ui->quick_load_key = SDLK_F9;
    hg_settings_save_config(ui, cfg);
    hg_settings_set_status(ui, "All key bindings reset to defaults");
}

void hg_settings_reset_gamepad(HG_SettingsUI *ui, const HG_Config *cfg) {
    if (!ui) return;
    for (int p = 0; p < 4; p++) {
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            ui->pad_binds[p][k]     = k_default_pad_binds[k];
            ui->pad_binds_alt[p][k] = k_default_pad_binds_alt[k];
        }
    }
    hg_settings_save_config(ui, cfg);
    hg_settings_set_status(ui, "All gamepad bindings reset to defaults");
}

void hg_settings_init(HG_SettingsUI *ui, HG_Config *cfg) {
    memset(ui, 0, sizeof(*ui));
#if defined(HG_PLATFORM_ANDROID)
    ui->player_ctrl[0] = HG_CTRL_TOUCH;
#else
    ui->player_ctrl[0] = HG_CTRL_MOUSE_KB;
#endif
    ui->player_ctrl[1] = HG_CTRL_KEYBOARD;
    ui->player_ctrl[2] = HG_CTRL_KEYBOARD;
    ui->player_ctrl[3] = HG_CTRL_KEYBOARD;
    for (int p = 0; p < 4; p++) {
        ui->p1_char_keys[p] = k_default_p1_chars[p];
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            ui->key_binds[p][k]     = k_default_keys[p][k];
            ui->pad_binds[p][k]     = k_default_pad_binds[k];
            ui->pad_binds_alt[p][k] = k_default_pad_binds_alt[k];
        }
    }
    ui->quick_save_key = SDLK_F5;
    ui->quick_load_key = SDLK_F9;
    hg_settings_load_config(ui, cfg);
    hg_settings_refresh_slots(ui);
}

void hg_settings_open(HG_SettingsUI *ui, int current_scene, int initial_page, bool load_only, bool is_campaign, int num_gamepads) {
    if (!ui) return;
    ui->open              = true;
    ui->load_only         = load_only;
    ui->is_campaign       = is_campaign;
    ui->selected_row      = 0;
    ui->listening_for_key = false;
    ui->listening_for_pad = false;
    ui->save_btn          = 0;
    ui->return_scene      = current_scene;
    ui->page              = (ui->net_active && !ui->net_is_host && initial_page == HG_OPT_SAVELOAD) ? HG_OPT_MAIN : initial_page;
    ui->direct_saveload   = (ui->page == HG_OPT_SAVELOAD);
    ui->num_gamepads      = num_gamepads;
    ui->status_msg[0]     = '\0';
    if (!ui->net_active || ui->net_is_host) {
        hg_settings_refresh_slots(ui);
    }
}

void hg_settings_set_status(HG_SettingsUI *ui, const char *msg) {
    if (!ui) return;
    if (!msg) { ui->status_msg[0] = '\0'; return; }
    snprintf(ui->status_msg, sizeof(ui->status_msg), "%s", msg);
}

bool hg_settings_match_player_key(const HG_SettingsUI *ui, int sdl_keycode, int num_players,
                                  int *out_human_p, int *out_action) {
    if (!ui || !out_human_p || !out_action) return false;
    if (num_players < 1) num_players = 1;
    if (num_players > 4) num_players = 4;

    for (int hp = 0; hp < num_players; hp++) {
        bool allow_kb = (ui->player_ctrl[hp] == HG_CTRL_KEYBOARD || ui->player_ctrl[hp] == HG_CTRL_MOUSE_KB);
        if (!allow_kb) {
            continue;
        }
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            if (ui->key_binds[hp][k] == sdl_keycode) {
                *out_human_p = hp;
                *out_action  = k;
                return true;
            }
        }
    }
    return false;
}

int hg_settings_get_pad_owner_strict(const HG_SettingsUI *ui, int pad_slot, int num_players) {
    if (!ui || pad_slot < 0 || pad_slot >= 4) return -1;
    if (num_players < 1) num_players = 1;
    if (num_players > 4) num_players = 4;
    HG_CtrlType want_ctrl = (HG_CtrlType)(HG_CTRL_GAMEPAD1 + pad_slot);
    for (int hp = 0; hp < num_players; hp++) {
        if (ui->player_ctrl[hp] == want_ctrl) return hp;
    }
    return -1;
}

int hg_settings_match_pad_human(const HG_SettingsUI *ui, int pad_slot, int num_players) {
    return hg_settings_get_pad_owner_strict(ui, pad_slot, num_players);
}

bool hg_settings_pad_action_uses_input(const HG_SettingsUI *ui, int human_p, int bind_action, int pad_btn) {
    if (!ui || pad_btn < 0 || human_p < 0 || human_p >= 4 || bind_action < 0 || bind_action >= HG_BIND_COUNT) return false;
    return (ui->pad_binds[human_p][bind_action] == pad_btn) ||
           (ui->pad_binds_alt[human_p][bind_action] == pad_btn);
}

bool hg_settings_match_gamepad_button(const HG_SettingsUI *ui, int pad_slot, int pad_btn, int num_players,
                                      int *out_human_p, int *out_action) {
    if (!ui || pad_btn < 0 || !out_human_p || !out_action) return false;
    int matched_hp = hg_settings_match_pad_human(ui, pad_slot, num_players);
    if (matched_hp < 0) return false;

    for (int k = 0; k < HG_BIND_COUNT; k++) {
        if (hg_settings_pad_action_uses_input(ui, matched_hp, k, pad_btn)) {
            *out_human_p = matched_hp;
            *out_action  = k;
            return true;
        }
    }
    return false;
}

int hg_settings_get_pad_bind(const HG_SettingsUI *ui, int human_p, int bind_action) {
    if (!ui || human_p < 0 || human_p >= 4 || bind_action < 0 || bind_action >= HG_BIND_COUNT) return HG_PAD_UNASSIGNED;
    return ui->pad_binds[human_p][bind_action];
}

int hg_settings_get_pad_bind_alt(const HG_SettingsUI *ui, int human_p, int bind_action) {
    if (!ui || human_p < 0 || human_p >= 4 || bind_action < 0 || bind_action >= HG_BIND_COUNT) return HG_PAD_UNASSIGNED;
    return ui->pad_binds_alt[human_p][bind_action];
}

int hg_settings_handle_pad_button(HG_SettingsUI *ui, HG_Config *cfg, int pad_btn) {
    if (!ui || !ui->open || !ui->listening_for_pad) return HG_SET_ACT_NONE;
    if (pad_btn == SDL_CONTROLLER_BUTTON_START) {
        ui->listening_for_pad = false;
        hg_settings_set_status(ui, "Rebind cancelled");
        return HG_SET_ACT_NONE;
    }
    int idx = ui->selected_row - 1;
    int p   = (ui->pad_profile >= 0 && ui->pad_profile < 4) ? ui->pad_profile : 0;
    int col = (ui->pad_edit_col == 1) ? 1 : 0;
    int L   = (cfg && (int)cfg->language >= 0 && (int)cfg->language < HG_LANG_COUNT) ? (int)cfg->language : 0;
    if (idx >= 0 && idx < HG_BIND_COUNT) {
        if (col == 1 && ui->pad_binds_alt[p][idx] == pad_btn) {
            /* Pressing the same input again on an Alternate slot clears it cleanly (gamepads without keyboard) */
            ui->pad_binds_alt[p][idx] = HG_PAD_UNASSIGNED;
            char msg[80];
            snprintf(msg, sizeof(msg), "P%d %s (Alt) -> ---", p + 1, k_bind_names[L][idx]);
            hg_settings_set_status(ui, msg);
            hg_settings_save_config(ui, cfg);
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 200, 0);
            ui->listening_for_pad = false;
            return HG_SET_ACT_NONE;
        }
        int old_b = (col == 0) ? ui->pad_binds[p][idx] : ui->pad_binds_alt[p][idx];
        for (int k = 0; k < HG_BIND_COUNT; k++) {
            if ((col != 0 || k != idx) && ui->pad_binds[p][k] == pad_btn) {
                ui->pad_binds[p][k] = (old_b >= 0) ? old_b : k_default_pad_binds[k];
            }
            if ((col != 1 || k != idx) && ui->pad_binds_alt[p][k] == pad_btn) {
                ui->pad_binds_alt[p][k] = HG_PAD_UNASSIGNED;
            }
        }
        if (col == 0) ui->pad_binds[p][idx] = pad_btn;
        else          ui->pad_binds_alt[p][idx] = pad_btn;

        char msg[80];
        if (idx == HG_BIND_ACTIVATE && (pad_btn == HG_PAD_AXIS_LU || pad_btn == HG_PAD_AXIS_LD)) {
            snprintf(msg, sizeof(msg), "P%d %s%s -> %s (Gren: L3)", p + 1, k_bind_names[L][idx], col ? " (Alt)" : "", pad_button_short_name(pad_btn));
        } else if (idx == HG_BIND_ACTIVATE && (pad_btn == HG_PAD_AXIS_RU || pad_btn == HG_PAD_AXIS_RD)) {
            snprintf(msg, sizeof(msg), "P%d %s%s -> %s (Gren: R3)", p + 1, k_bind_names[L][idx], col ? " (Alt)" : "", pad_button_short_name(pad_btn));
        } else {
            snprintf(msg, sizeof(msg), "P%d %s%s -> %s", p + 1, k_bind_names[L][idx], col ? " (Alt)" : "", pad_button_short_name(pad_btn));
        }
        hg_settings_set_status(ui, msg);
        hg_settings_save_config(ui, cfg);
        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
    }
    ui->listening_for_pad = false;
    return HG_SET_ACT_NONE;
}

static uint8_t char_bits_for_human(int hp, int num_players) {
    if (num_players <= 1) return (hp == 0) ? 0x0FU : 0x00U;
    if (num_players == 2) return (hp == 0) ? 0x03U : ((hp == 1) ? 0x0CU : 0x00U);
    return (hp >= 0 && hp < num_players) ? (uint8_t)(1U << hp) : 0x00U;
}

uint8_t hg_settings_get_mouse_only_char_mask(const HG_SettingsUI *ui, int num_players) {
    if (!ui) return 0x00U;
    if (num_players < 1) num_players = 1;
    if (num_players > 4) num_players = 4;
    uint8_t mask = 0;
    for (int hp = 0; hp < num_players; hp++) {
        if (ui->player_ctrl[hp] == HG_CTRL_MOUSE ||
            ui->player_ctrl[hp] == HG_CTRL_MOUSE_KB) {
            mask |= char_bits_for_human(hp, num_players);
        }
    }
    return mask;
}

uint8_t hg_settings_get_mouse_char_mask(const HG_SettingsUI *ui, int num_players) {
    return (uint8_t)(hg_settings_get_mouse_only_char_mask(ui, num_players) |
                     hg_settings_get_touch_char_mask(ui, num_players));
}

uint8_t hg_settings_get_touch_char_mask(const HG_SettingsUI *ui, int num_players) {
    if (!ui) return 0x00U;
    if (num_players < 1) num_players = 1;
    if (num_players > 4) num_players = 4;
    uint8_t mask = 0;
    for (int hp = 0; hp < num_players; hp++) {
        if (ui->player_ctrl[hp] == HG_CTRL_TOUCH) {
            mask |= char_bits_for_human(hp, num_players);
        }
    }
    return mask;
}

bool hg_settings_has_touch_player(const HG_SettingsUI *ui, int num_players) {
    return hg_settings_get_touch_char_mask(ui, num_players) != 0;
}

static bool is_ingame(const HG_SettingsUI *ui) {
    return (ui->return_scene != 4);
}

/* In-Game Options rows:
 *   Offline / Online Host:
 *     0: SFX Volume, 1: Music Volume, 2: Aspect Ratio, 3: Large Viewport, 4: Language,
 *     5: Controllers, 6: Key Bindings, 7: Save/Load, 8: Restart Level,
 *     [9: Return to Map (if campaign)], next: Resume, last: Main Menu (Offline) or Disconnect (Online Host)
 *   Online Client (net_active && !net_is_host):
 *     0: SFX Volume, 1: Music Volume, 2: Aspect Ratio, 3: Large Viewport, 4: Language,
 *     5: Controllers, 6: Key Bindings, 7: Resume Game, 8: Disconnect
 */
static bool has_fullscreen_row(void) {
#if defined(HG_PLATFORM_ANDROID)
    return false;
#else
    return true;
#endif
}

static int main_base_rows(void) {
    return has_fullscreen_row() ? 8 : 7;
}

static bool is_net_client_ingame(const HG_SettingsUI *ui) {
    return is_ingame(ui) && ui->net_active && !ui->net_is_host;
}

static bool has_saveload_row_ingame(const HG_SettingsUI *ui) {
    return is_ingame(ui) && !is_net_client_ingame(ui) && !ui->is_training;
}

static int main_row_count(const HG_SettingsUI *ui) {
    int base = main_base_rows();
    if (!is_ingame(ui)) return base + 2; /* + Import Game Data, Back */
    if (is_net_client_ingame(ui)) return base + 2; /* + Resume Game, Disconnect */
    int n = base + 3; /* + Restart, Resume, MainMenu/Disconnect */
    if (has_saveload_row_ingame(ui)) n++;
    if (ui->is_campaign) n++;
    return n;
}

static int main_row_y(const HG_SettingsUI *ui, int r) {
    int base = main_base_rows();
    if (!is_ingame(ui)) {
        int step = (base >= 8) ? 28 : 31;
        return 96 + r * step;
    }
    if (is_net_client_ingame(ui)) {
        int step = (base >= 8) ? 26 : 28;
        int gap  = (r >= base) ? 7 : 0;
        return 94 + r * step + gap;
    }
    int total = main_row_count(ui);
    int step  = (total >= 12) ? 22 : ((total == 11) ? 24 : 26);
    int gap   = (r >= base) ? ((total >= 13) ? 3 : 5) : 0;
    int y0    = (total >= 13) ? 92 : 94;
    return y0 + r * step + gap;
}

static bool hide_quick_saveload_key(const HG_SettingsUI *ui) {
    return is_net_client_ingame(ui) || (is_ingame(ui) && ui->is_training);
}

static int keys_bind_count_for_ui(const HG_SettingsUI *ui) {
    if (ui->keys_profile == 4) {
        return hide_quick_saveload_key(ui) ? 4 : 6;
    }
    return HG_BIND_COUNT;
}

static int keys_common_slot(const HG_SettingsUI *ui, int row_idx) {
    return hide_quick_saveload_key(ui) ? (row_idx + 2) : row_idx;
}

static int page_row_count(const HG_SettingsUI *ui) {
    switch (ui->page) {
        case HG_OPT_MAIN:     return main_row_count(ui);
        case HG_OPT_CONTROLS: return 8;
        case HG_OPT_KEYS:     return 1 + keys_bind_count_for_ui(ui) + 2;
        case HG_OPT_SAVELOAD: return HG_MAX_SAVE_SLOTS + 1;
        case HG_OPT_GAMEPAD:  return 1 + HG_BIND_COUNT + 2;
        default:              return 1;
    }
}

static void goto_page(HG_SettingsUI *ui, int new_page) {
    if (new_page == HG_OPT_SAVELOAD && ((ui->net_active && !ui->net_is_host) || (is_ingame(ui) && ui->is_training))) {
        new_page = HG_OPT_MAIN;
    }
    ui->page              = new_page;
    ui->selected_row      = 0;
    ui->listening_for_key = false;
    ui->listening_for_pad = false;
    ui->save_btn          = 0;
    ui->status_msg[0]     = '\0';
    if (new_page == HG_OPT_SAVELOAD) hg_settings_refresh_slots(ui);
    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 52, 200, 0);
}

static int adjust_row(HG_SettingsUI *ui, HG_Config *cfg, int delta) {
    if (ui->page == HG_OPT_MAIN) {
        bool fs_row = has_fullscreen_row();
        int r_fs  = fs_row ? 2 : -1;
        int r_asp = fs_row ? 3 : 2;
        int r_lv  = fs_row ? 4 : 3;
        int r_lng = fs_row ? 5 : 4;
        if (ui->selected_row == 0) {
            hg_audio_set_sfx_volume(hg_audio_get_sfx_volume() + delta * 5);
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
            hg_settings_save_config(ui, cfg);
        } else if (ui->selected_row == 1) {
            hg_audio_set_music_volume(hg_audio_get_music_volume() + delta * 5);
            hg_settings_save_config(ui, cfg);
        } else if (ui->selected_row == r_fs) {
            if (cfg) cfg->fullscreen = !cfg->fullscreen;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
            hg_settings_save_config(ui, cfg);
            return HG_SET_ACT_FULLSCREEN;
        } else if (ui->selected_row == r_asp) {
            if (cfg) cfg->aspect_full = !cfg->aspect_full;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
            hg_settings_save_config(ui, cfg);
            return HG_SET_ACT_ASPECT;
        } else if (ui->selected_row == r_lv) {
            if (cfg) cfg->large_viewport = !cfg->large_viewport;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
            hg_settings_save_config(ui, cfg);
            return HG_SET_ACT_NONE;
        } else if (ui->selected_row == r_lng) {
            if (cfg) {
                int step = (delta >= 0) ? 1 : -1;
                cfg->language = (HG_Language)(((int)cfg->language + step + HG_LANG_COUNT) % HG_LANG_COUNT);
            }
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
            hg_settings_save_config(ui, cfg);
            return HG_SET_ACT_LANG;
        }
    } else if (ui->page == HG_OPT_CONTROLS) {
        if (ui->selected_row >= 0 && ui->selected_row < 4) {
            int p = ui->selected_row;
            ui->player_ctrl[p] = step_available_ctrl(ui, p, delta);
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
            hg_settings_save_config(ui, cfg);
        }
    } else if (ui->page == HG_OPT_KEYS) {
        if (ui->selected_row == 0) {
            ui->keys_profile = (ui->keys_profile + delta + 5) % 5;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 200, 0);
        }
    } else if (ui->page == HG_OPT_GAMEPAD) {
        if (ui->selected_row == 0) {
            ui->pad_profile = (ui->pad_profile + delta + 4) % 4;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 200, 0);
        } else if (ui->selected_row >= 1 && ui->selected_row <= HG_BIND_COUNT) {
            ui->pad_edit_col = (ui->pad_edit_col == 0) ? 1 : 0;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 48, 220, 0);
        }
    } else if (ui->page == HG_OPT_SAVELOAD) {
        int nbtn = ui->load_only ? 2 : 4;
        ui->save_btn = (ui->save_btn + delta + nbtn) % nbtn;
        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 48, 220, 0);
    }
    return HG_SET_ACT_NONE;
}

static int go_back(HG_SettingsUI *ui) {
    if (ui->listening_for_key || ui->listening_for_pad) {
        ui->listening_for_key = false;
        ui->listening_for_pad = false;
        hg_settings_set_status(ui, "Rebind cancelled");
        return HG_SET_ACT_NONE;
    }
    if (ui->load_only || ui->direct_saveload || ui->page == HG_OPT_MAIN) {
        ui->open = false;
        return HG_SET_ACT_RESUME;
    }
    if (ui->page == HG_OPT_GAMEPAD) {
        goto_page(ui, HG_OPT_CONTROLS);
        return HG_SET_ACT_NONE;
    }
    goto_page(ui, HG_OPT_MAIN);
    return HG_SET_ACT_NONE;
}

int hg_settings_go_back(HG_SettingsUI *ui) {
    if (!ui || !ui->open) return HG_SET_ACT_NONE;
    return go_back(ui);
}

static int activate_main_row(HG_SettingsUI *ui, HG_Config *cfg, int r) {
    int base  = main_base_rows();
    int r_ctl = base - 2;
    int r_key = base - 1;
    if (r < r_ctl)  return adjust_row(ui, cfg, +1);
    if (r == r_ctl) { goto_page(ui, HG_OPT_CONTROLS); return HG_SET_ACT_NONE; }
    if (r == r_key) { goto_page(ui, HG_OPT_KEYS);     return HG_SET_ACT_NONE; }
    if (!is_ingame(ui)) {
        if (r == base)     { ui->open = false; return HG_SET_ACT_IMPORT; }
        if (r == base + 1) { ui->open = false; return HG_SET_ACT_RESUME; }
        return HG_SET_ACT_NONE;
    }
    if (is_net_client_ingame(ui)) {
        if (r == base)     { ui->open = false; return HG_SET_ACT_RESUME; }
        if (r == base + 1) { ui->open = false; return HG_SET_ACT_DISCONNECT; }
        return HG_SET_ACT_NONE;
    }
    int cur = base;
    if (has_saveload_row_ingame(ui)) {
        if (r == cur) { ui->load_only = false; ui->direct_saveload = false; goto_page(ui, HG_OPT_SAVELOAD); return HG_SET_ACT_NONE; }
        cur++;
    }
    if (r == cur) { ui->open = false; return HG_SET_ACT_RESTART; }
    cur++;
    if (ui->is_campaign) {
        if (r == cur) { ui->open = false; return HG_SET_ACT_WORLDMAP; }
        cur++;
    }
    if (r == cur)     { ui->open = false; return HG_SET_ACT_RESUME; }
    if (r == cur + 1) {
        ui->open = false;
        return ui->net_active ? HG_SET_ACT_DISCONNECT : HG_SET_ACT_MAINMENU;
    }
    return HG_SET_ACT_NONE;
}

int hg_settings_handle_key(HG_SettingsUI *ui, HG_Config *cfg, int sym) {
    if (!ui || !ui->open) return HG_SET_ACT_NONE;

    if (ui->listening_for_pad) {
        if (ui->pad_edit_col == 1 && (sym == SDLK_DELETE || sym == SDLK_BACKSPACE)) {
            int idx = ui->selected_row - 1;
            int p   = (ui->pad_profile >= 0 && ui->pad_profile < 4) ? ui->pad_profile : 0;
            if (idx >= 0 && idx < HG_BIND_COUNT) {
                ui->pad_binds_alt[p][idx] = HG_PAD_UNASSIGNED;
                hg_settings_save_config(ui, cfg);
                hg_settings_set_status(ui, "Alternate binding cleared");
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 200, 0);
            }
            ui->listening_for_pad = false;
        } else if (sym == SDLK_ESCAPE || sym == SDLK_BACKSPACE) {
            ui->listening_for_pad = false;
            hg_settings_set_status(ui, "Rebind cancelled");
        }
        return HG_SET_ACT_NONE;
    }

    if (ui->listening_for_key) {
        if (sym == SDLK_ESCAPE) {
            ui->listening_for_key = false;
            hg_settings_set_status(ui, "Rebind cancelled");
            return HG_SET_ACT_NONE;
        }
        int idx = ui->selected_row - 1;
        char kn[32], msg[80];
        keycode_short_name(sym, kn, sizeof(kn));
        int L = (cfg && (int)cfg->language >= 0 && (int)cfg->language < HG_LANG_COUNT) ? (int)cfg->language : 0;
        if (ui->keys_profile >= 0 && ui->keys_profile < 4 && idx >= 0 && idx < HG_BIND_COUNT) {
            int p = ui->keys_profile;
            int old_k = ui->key_binds[p][idx];
            for (int k = 0; k < HG_BIND_COUNT; k++) {
                if (k != idx && ui->key_binds[p][k] == sym) ui->key_binds[p][k] = old_k;
            }
            ui->key_binds[p][idx] = sym;
            snprintf(msg, sizeof(msg), "P%d %s -> %s", p + 1, k_bind_names[L][idx], kn);
        } else if (ui->keys_profile == 4 && idx >= 0 && idx < keys_bind_count_for_ui(ui)) {
            int cslot = keys_common_slot(ui, idx);
            if (cslot == 0)      ui->quick_save_key = sym;
            else if (cslot == 1) ui->quick_load_key = sym;
            else                 ui->p1_char_keys[cslot - 2] = sym;
            snprintf(msg, sizeof(msg), "%s -> %s", k_common_names[L][cslot], kn);
        }
        ui->listening_for_key = false;
        hg_settings_save_config(ui, cfg);
        hg_settings_set_status(ui, msg);
        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
        return HG_SET_ACT_NONE;
    }

    int count = page_row_count(ui);
    switch (sym) {
        case SDLK_ESCAPE:
        case SDLK_BACKSPACE:
            return go_back(ui);
        case SDLK_UP:
        case SDLK_w:
            ui->selected_row = (ui->selected_row > 0) ? (ui->selected_row - 1) : (count - 1);
            if (ui->page == HG_OPT_SAVELOAD && ui->selected_row < HG_MAX_SAVE_SLOTS) ui->save_slot = ui->selected_row;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 48, 220, 0);
            return HG_SET_ACT_NONE;
        case SDLK_DOWN:
        case SDLK_s:
            ui->selected_row = (ui->selected_row < count - 1) ? (ui->selected_row + 1) : 0;
            if (ui->page == HG_OPT_SAVELOAD && ui->selected_row < HG_MAX_SAVE_SLOTS) ui->save_slot = ui->selected_row;
            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 48, 220, 0);
            return HG_SET_ACT_NONE;
        case SDLK_LEFT:
        case SDLK_a:
            return adjust_row(ui, cfg, -1);
        case SDLK_RIGHT:
        case SDLK_d:
            return adjust_row(ui, cfg, +1);
        case SDLK_DELETE:
            if (ui->page == HG_OPT_GAMEPAD && ui->pad_edit_col == 1 &&
                ui->selected_row >= 1 && ui->selected_row <= HG_BIND_COUNT) {
                int idx = ui->selected_row - 1;
                int p   = (ui->pad_profile >= 0 && ui->pad_profile < 4) ? ui->pad_profile : 0;
                ui->pad_binds_alt[p][idx] = HG_PAD_UNASSIGNED;
                hg_settings_save_config(ui, cfg);
                hg_settings_set_status(ui, "Alternate binding cleared");
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 200, 0);
            }
            return HG_SET_ACT_NONE;
        case SDLK_RETURN:
        case SDLK_SPACE:
            if (ui->page == HG_OPT_MAIN) {
                return activate_main_row(ui, cfg, ui->selected_row);
            } else if (ui->page == HG_OPT_CONTROLS) {
                if (ui->selected_row < 4) return adjust_row(ui, cfg, +1);
                if (ui->selected_row == 4) { goto_page(ui, HG_OPT_KEYS);    return HG_SET_ACT_NONE; }
                if (ui->selected_row == 5) { goto_page(ui, HG_OPT_GAMEPAD); return HG_SET_ACT_NONE; }
                if (ui->selected_row == 6) { hg_settings_reset_controls(ui, cfg); return HG_SET_ACT_NONE; }
                if (ui->selected_row == 7) return go_back(ui);
            } else if (ui->page == HG_OPT_KEYS) {
                int nb = keys_bind_count_for_ui(ui);
                if (ui->selected_row == 0) {
                    return adjust_row(ui, cfg, +1);
                } else if (ui->selected_row >= 1 && ui->selected_row <= nb) {
                    ui->listening_for_key = true;
                    hg_settings_set_status(ui, "Press any key to bind (ESC cancels)");
                    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 160, 0);
                } else if (ui->selected_row == nb + 1) {
                    hg_settings_reset_keys(ui, cfg);
                } else {
                    return go_back(ui);
                }
            } else if (ui->page == HG_OPT_GAMEPAD) {
                if (ui->selected_row == 0) {
                    return adjust_row(ui, cfg, +1);
                } else if (ui->selected_row >= 1 && ui->selected_row <= HG_BIND_COUNT) {
                    ui->listening_for_pad = true;
                    hg_settings_set_status(ui, (ui->pad_edit_col == 1)
                        ? "Press pad btn/stick (Del/same btn clears, ESC/Start cancels)"
                        : "Press any gamepad button/trigger (ESC/Start cancels)");
                    hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 160, 0);
                } else if (ui->selected_row == HG_BIND_COUNT + 1) {
                    hg_settings_reset_gamepad(ui, cfg);
                } else {
                    return go_back(ui);
                }
            } else if (ui->page == HG_OPT_SAVELOAD) {
                if (ui->net_active && !ui->net_is_host) return go_back(ui);
                if (ui->selected_row < HG_MAX_SAVE_SLOTS) {
                    ui->save_slot = ui->selected_row;
                    if (ui->load_only) {
                        if (ui->slot_occupied[ui->save_slot]) { ui->open = false; return HG_SET_ACT_LOAD; }
                        hg_settings_set_status(ui, "Slot is empty - select an occupied slot");
                    } else {
                        ui->selected_row = HG_MAX_SAVE_SLOTS;
                        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 52, 200, 0);
                    }
                } else if (ui->load_only) {
                    if (ui->save_btn == 0) {
                        if (ui->slot_occupied[ui->save_slot]) { ui->open = false; return HG_SET_ACT_LOAD; }
                        hg_settings_set_status(ui, "Selected slot is empty!");
                    } else {
                        return go_back(ui);
                    }
                } else {
                    if (ui->save_btn == 0) return HG_SET_ACT_SAVE;
                    if (ui->save_btn == 1) {
                        if (ui->slot_occupied[ui->save_slot]) { ui->open = false; return HG_SET_ACT_LOAD; }
                        hg_settings_set_status(ui, "Selected slot is empty!");
                    } else if (ui->save_btn == 2) {
                        return HG_SET_ACT_DELETE;
                    } else {
                        return go_back(ui);
                    }
                }
            }
            return HG_SET_ACT_NONE;
    }
    return HG_SET_ACT_NONE;
}

void hg_settings_handle_hover(HG_SettingsUI *ui, int x640, int y420) {
    if (!ui || !ui->open || ui->listening_for_key || ui->listening_for_pad) return;
    int prev_row = ui->selected_row;
    int prev_btn = ui->save_btn;

    if (ui->page == HG_OPT_MAIN) {
        int n = main_row_count(ui);
        int h = ui->is_campaign ? 21 : 23;
        for (int r = 0; r < n; r++) {
            int ry = main_row_y(ui, r);
            if (y420 >= ry - 3 && y420 < ry + h) { ui->selected_row = r; break; }
        }
    } else if (ui->page == HG_OPT_CONTROLS) {
        static const int cy[8] = {128, 154, 180, 206, 240, 266, 292, 318};
        for (int r = 0; r < 8; r++) {
            if (y420 >= cy[r] - 3 && y420 < cy[r] + 21) { ui->selected_row = r; break; }
        }
    } else if (ui->page == HG_OPT_KEYS || ui->page == HG_OPT_GAMEPAD) {
        int nb = (ui->page == HG_OPT_GAMEPAD) ? HG_BIND_COUNT : keys_bind_count_for_ui(ui);
        bool is_common = (ui->page == HG_OPT_KEYS && ui->keys_profile == 4);
        if (y420 >= 90 && y420 < 114) {
            ui->selected_row = 0;
        } else if (y420 >= 352 && y420 <= 384) {
            ui->selected_row = (x640 < 320) ? (nb + 1) : (nb + 2);
        } else {
            int step_y  = is_common ? 34 : 18;
            int start_y = is_common ? 126 : 116;
            for (int i = 0; i < nb; i++) {
                int ry = start_y + i * step_y;
                if (y420 >= ry - 2 && y420 < ry + step_y - 1) {
                    ui->selected_row = i + 1;
                    if (ui->page == HG_OPT_GAMEPAD) {
                        ui->pad_edit_col = (x640 >= 452) ? 1 : 0;
                    }
                    break;
                }
            }
        }
    } else if (ui->page == HG_OPT_SAVELOAD) {
        for (int i = 0; i < HG_MAX_SAVE_SLOTS; i++) {
            int sy = 112 + i * 36;
            if (y420 >= sy - 5 && y420 < sy + 27) {
                ui->selected_row = i;
                break;
            }
        }
        if (y420 >= 312 && y420 <= 350) {
            ui->selected_row = HG_MAX_SAVE_SLOTS;
            if (ui->load_only) {
                if (x640 >= 80 && x640 <= 300) ui->save_btn = 0;
                else if (x640 >= 340 && x640 <= 560) ui->save_btn = 1;
            } else {
                if (x640 >= 48 && x640 <= 178) ui->save_btn = 0;
                else if (x640 >= 186 && x640 <= 316) ui->save_btn = 1;
                else if (x640 >= 324 && x640 <= 454) ui->save_btn = 2;
                else if (x640 >= 462 && x640 <= 592) ui->save_btn = 3;
            }
        }
    }

    if (ui->selected_row != prev_row || (ui->page == HG_OPT_SAVELOAD && ui->save_btn != prev_btn)) {
        hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 40, 230, 0);
    }
}

int hg_settings_handle_click(HG_SettingsUI *ui, HG_Config *cfg, int x640, int y420) {
    if (!ui || !ui->open) return HG_SET_ACT_NONE;
    if (ui->listening_for_key || ui->listening_for_pad) {
        ui->listening_for_key = false;
        ui->listening_for_pad = false;
        hg_settings_set_status(ui, "Rebind cancelled");
        return HG_SET_ACT_NONE;
    }

    if (ui->page == HG_OPT_MAIN) {
        int n = main_row_count(ui);
        int h = ui->is_campaign ? 21 : 23;
        for (int r = 0; r < n; r++) {
            int ry = main_row_y(ui, r);
            if (y420 >= ry - 3 && y420 < ry + h) {
                ui->selected_row = r;
                if (r == 0 || r == 1) {
                    if (x640 >= 330 && x640 <= 560) {
                        int pct = ((x640 - 330) * 100) / 230;
                        pct = ((pct + 2) / 5) * 5;
                        if (r == 0) {
                            hg_audio_set_sfx_volume(pct);
                            hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 63, 182, 0);
                        } else {
                            hg_audio_set_music_volume(pct);
                        }
                        hg_settings_save_config(ui, cfg);
                    } else {
                        adjust_row(ui, cfg, (x640 < 240) ? -1 : +1);
                    }
                    return HG_SET_ACT_NONE;
                }
                int r_lng = has_fullscreen_row() ? 5 : 4;
                if (r == r_lng) {
                    return adjust_row(ui, cfg, (x640 >= 200 && x640 < 300) ? -1 : +1);
                }
                if (has_fullscreen_row() && r == 2) {
                    return adjust_row(ui, cfg, (x640 >= 230 && x640 < 340) ? -1 : +1);
                }
                return activate_main_row(ui, cfg, r);
            }
        }
    } else if (ui->page == HG_OPT_CONTROLS) {
        static const int cy[8] = {128, 154, 180, 206, 240, 266, 292, 318};
        for (int r = 0; r < 8; r++) {
            if (y420 >= cy[r] - 3 && y420 < cy[r] + 21) {
                ui->selected_row = r;
                if (r < 4) return adjust_row(ui, cfg, (x640 >= 295 && x640 < 390) ? -1 : +1);
                if (r == 4) { goto_page(ui, HG_OPT_KEYS);    return HG_SET_ACT_NONE; }
                if (r == 5) { goto_page(ui, HG_OPT_GAMEPAD); return HG_SET_ACT_NONE; }
                if (r == 6) { hg_settings_reset_controls(ui, cfg); return HG_SET_ACT_NONE; }
                if (r == 7) return go_back(ui);
            }
        }
    } else if (ui->page == HG_OPT_KEYS || ui->page == HG_OPT_GAMEPAD) {
        bool is_pad = (ui->page == HG_OPT_GAMEPAD);
        if (y420 >= 90 && y420 < 114) {
            ui->selected_row = 0;
            return adjust_row(ui, cfg, (x640 >= 230 && x640 < 350) ? -1 : +1);
        }
        int nb = is_pad ? HG_BIND_COUNT : keys_bind_count_for_ui(ui);
        bool is_common = (!is_pad && ui->keys_profile == 4);
        int step_y  = is_common ? 34 : 18;
        int start_y = is_common ? 126 : 116;
        for (int i = 0; i < nb; i++) {
            int ry = start_y + i * step_y;
            if (y420 >= ry - 2 && y420 < ry + step_y - 1) {
                ui->selected_row = i + 1;
                if (is_pad) {
                    ui->pad_edit_col = (x640 >= 452) ? 1 : 0;
                    ui->listening_for_pad = true;
                    hg_settings_set_status(ui, (ui->pad_edit_col == 1)
                        ? "Press pad btn/stick (Del/same btn clears, ESC/Start cancels)"
                        : "Press any gamepad button/trigger (ESC/Start cancels)");
                } else {
                    ui->listening_for_key = true;
                    hg_settings_set_status(ui, "Press any key to bind (ESC cancels)");
                }
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 56, 160, 0);
                return HG_SET_ACT_NONE;
            }
        }
        if (y420 >= 352 && y420 <= 384) {
            if (x640 < 320) {
                ui->selected_row = nb + 1;
                if (is_pad) hg_settings_reset_gamepad(ui, cfg);
                else        hg_settings_reset_keys(ui, cfg);
                return HG_SET_ACT_NONE;
            } else {
                ui->selected_row = nb + 2;
                return go_back(ui);
            }
        }
    } else if (ui->page == HG_OPT_SAVELOAD) {
        if (ui->net_active && !ui->net_is_host) return go_back(ui);
        for (int i = 0; i < HG_MAX_SAVE_SLOTS; i++) {
            int sy = 112 + i * 36;
            if (y420 >= sy - 5 && y420 < sy + 27) {
                bool was_selected = (ui->save_slot == i);
                ui->save_slot    = i;
                ui->selected_row = i;
                if (ui->load_only && was_selected && ui->slot_occupied[i]) {
                    ui->open = false;
                    return HG_SET_ACT_LOAD;
                }
                hg_audio_play_sfx(HG_SFX_BANK_CHIP, 7, 1, 50, 210, 0);
                return HG_SET_ACT_NONE;
            }
        }
        if (y420 >= 312 && y420 <= 350) {
            ui->selected_row = HG_MAX_SAVE_SLOTS;
            if (ui->load_only) {
                if (x640 >= 80 && x640 <= 300) {
                    ui->save_btn = 0;
                    if (ui->slot_occupied[ui->save_slot]) { ui->open = false; return HG_SET_ACT_LOAD; }
                    hg_settings_set_status(ui, "Selected slot is empty!");
                    return HG_SET_ACT_NONE;
                } else if (x640 >= 340 && x640 <= 560) {
                    ui->save_btn = 1;
                    return go_back(ui);
                }
            } else {
                if (x640 >= 48 && x640 <= 178) { ui->save_btn = 0; return HG_SET_ACT_SAVE; }
                if (x640 >= 186 && x640 <= 316) {
                    ui->save_btn = 1;
                    if (ui->slot_occupied[ui->save_slot]) { ui->open = false; return HG_SET_ACT_LOAD; }
                    hg_settings_set_status(ui, "Selected slot is empty!");
                    return HG_SET_ACT_NONE;
                }
                if (x640 >= 324 && x640 <= 454) { ui->save_btn = 2; return HG_SET_ACT_DELETE; }
                if (x640 >= 462 && x640 <= 592) { ui->save_btn = 3; return go_back(ui); }
            }
        }
    }
    return HG_SET_ACT_NONE;
}

static void draw_rect_argb(uint32_t *fb, int w, int h, int x0, int y0, int rw, int rh, uint32_t col) {
    for (int y = y0; y < y0 + rh; y++) {
        if (y < 0 || y >= h) continue;
        for (int x = x0; x < x0 + rw; x++) {
            if (x < 0 || x >= w) continue;
            fb[y * w + x] = col;
        }
    }
}

static void draw_box_outline(uint32_t *fb, int w, int h, int x0, int y0, int rw, int rh,
                             uint32_t border_col, int br, int bg, int bb) {
    int x1 = x0 + rw, y1 = y0 + rh;
    for (int y = y0; y < y1; y++) {
        if (y < 0 || y >= h) continue;
        bool by = (y == y0 || y == y0 + 1 || y == y1 - 2 || y == y1 - 1);
        for (int x = x0; x < x1; x++) {
            if (x < 0 || x >= w) continue;
            bool bx = (x == x0 || x == x0 + 1 || x == x1 - 2 || x == x1 - 1);
            if (by || bx) {
                fb[y * w + x] = border_col;
            } else if (br || bg || bb) {
                uint32_t px = fb[y * w + x];
                int r = (int)((px >> 16) & 0xFF) + br;
                int g = (int)((px >>  8) & 0xFF) + bg;
                int b = (int)( px        & 0xFF) + bb;
                if (r < 0) r = 0; else if (r > 255) r = 255;
                if (g < 0) g = 0; else if (g > 255) g = 255;
                if (b < 0) b = 0; else if (b > 255) b = 255;
                fb[y * w + x] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
    }
}

void hg_settings_render(const HG_SettingsUI *ui, const HG_Config *cfg,
                        const uint8_t *front_fill_dat, size_t front_fill_sz,
                        const HG_Font *title_font, const HG_Font *small_font,
                        const uint8_t *phrasebook,
                        uint32_t *out_argb_640x420) {
    memset(out_argb_640x420, 0, 640 * 420 * sizeof(uint32_t));

    uint8_t *planes = (uint8_t *)calloc(5 * 80 * 420, 1);
    if (!planes) return;
    HG_BobCanvas canvas;
    hg_bob_set_canvas(&canvas, planes, 80, 420, 5, 0, 0, 640, 420);

    if (front_fill_dat && front_fill_sz >= 160018) {
        HG_Bob fill_bob;
        hg_bob_from_amiga(&fill_bob, front_fill_dat, front_fill_dat);
        hg_draw_bob(&canvas, &fill_bob, 0, 0, 0x1F);
    } else if (front_fill_dat && front_fill_sz >= 13460) {
        HG_Bob fill_bob;
        hg_bob_from_amiga(&fill_bob, front_fill_dat, front_fill_dat);
        for (int ry = 0; ry < 10; ry++) {
            hg_draw_bob(&canvas, &fill_bob, 0, (int16_t)(ry * 42), 0x0F);
        }
    }

    if (title_font) {
        /* Exact same Y position as Front-End Main Menu (ABSPOS 45,34 + CENTRE + yoffset -25) so title never jumps! */
        static const uint8_t opt_title[] = {
            HG_TEXT_ABSPOS, 0, 45, 0, 34,
            HG_TEXT_CENTRE,
            HG_TEXT_PHRASEBOOK, 0, 6,
            HG_TEXT_NEWLINE,
            HG_TEXT_ENDTEXT
        };
        HG_Font tf = *title_font;
        hg_blit_text(&canvas, &tf, opt_title, phrasebook, 0, 0, 0x1F, 1, -25);
    }

    if (small_font) {
        HG_Font sf = *small_font;
        sf.plane_op[4] = HG_BOB_CLEAR;
        int L = (cfg && (int)cfg->language >= 0 && (int)cfg->language < HG_LANG_COUNT) ? (int)cfg->language : 0;

        static const char * const k_hdr_main[6] = { "OPTIONS", "OPTIONS", "OPTIONEN", "OPZIONI", "OPCIONES", "AYARLAR" };
        static const char * const k_hdr_ctrl[6] = {
            "OPTIONS  >  CONTROLLERS", "OPTIONS  >  CONTROLEURS", "OPTIONEN  >  STEUERUNG",
            "OPZIONI  >  CONTROLLER", "OPCIONES  >  CONTROLES", "AYARLAR  >  KONTROLCULER"
        };
        static const char * const k_hdr_keys[6] = {
            "OPTIONS  >  KEY BINDINGS", "OPTIONS  >  TOUCHES", "OPTIONEN  >  TASTENBELEGUNG",
            "OPZIONI  >  TASTI", "OPCIONES  >  TECLAS", "AYARLAR  >  TUS AYARLARI"
        };
        static const char * const k_hdr_pad[6] = {
            "OPTIONS  >  GAMEPAD BINDINGS", "OPTIONS  >  BOUTONS MANETTE", "OPTIONEN  >  GAMEPAD-BELEGUNG",
            "OPZIONI  >  PULSANTI GAMEPAD", "OPCIONES  >  BOTONES MANDO", "AYARLAR  >  KUMANDA TUSLARI"
        };
        static const char * const k_hdr_load[6] = {
            "CONTINUE  -  LOAD SAVED GAME", "CONTINUER  -  CHARGER PARTIE", "FORTSETZEN  -  SPIEL LADEN",
            "CONTINUA  -  CARICA GIOCO", "CONTINUAR  -  CARGAR PARTIDA", "DEVAM ET  -  KAYITLI OYUNU YUKLE"
        };
        static const char * const k_hdr_save[6] = {
            "OPTIONS  >  SAVE / LOAD GAME", "OPTIONS  >  SAUVER / CHARGER", "OPTIONEN  >  SPEICHERN / LADEN",
            "OPZIONI  >  SALVA / CARICA", "OPCIONES  >  GUARDAR / CARGAR", "AYARLAR  >  KAYDET / YUKLE"
        };

        const char *hdr = k_hdr_main[L];
        if (ui->page == HG_OPT_CONTROLS)      hdr = k_hdr_ctrl[L];
        else if (ui->page == HG_OPT_KEYS)     hdr = k_hdr_keys[L];
        else if (ui->page == HG_OPT_GAMEPAD)  hdr = k_hdr_pad[L];
        else if (ui->page == HG_OPT_SAVELOAD) hdr = ui->load_only ? k_hdr_load[L] : k_hdr_save[L];
        hg_blit_text(&canvas, &sf, (const uint8_t *)hdr, phrasebook, 56, 68, 0x1F, 1, 0);

        if (ui->page == HG_OPT_MAIN) {
            static const char * const k_lang_names[HG_LANG_COUNT] = {
                "English", "Francais", "Deutsch", "Italiano", "Espanol", "Turkce"
            };
            static const char * const k_sfx_fmt[6] = {
                "SFX Volume: %d%%", "Volume Effets: %d%%", "SFX-Lautstarke: %d%%",
                "Volume Effetti: %d%%", "Volumen Efectos: %d%%", "Ses Efektleri: %d%%"
            };
            static const char * const k_mus_fmt[6] = {
                "Music Volume: %d%%", "Volume Musique: %d%%", "Musiklautstarke: %d%%",
                "Volume Musica: %d%%", "Volumen Musica: %d%%", "Muzik Seviyesi: %d%%"
            };
            static const char * const k_asp_fmt[6] = {
                "Aspect Ratio: %s", "Format Ecran: %s", "Seitenverhaltnis: %s",
                "Formato Schermo: %s", "Relacion Aspecto: %s", "Ekran Orani: %s"
            };
            static const char * const k_asp_full[6] = { "Full", "Plein Ecran", "Vollbild", "Schermo Intero", "Completa", "Tam Ekran" };
            static const char * const k_asp_orig[6] = { "Original", "Original", "Original", "Originale", "Original", "Orijinal" };
            static const char * const k_lv_fmt[6] = {
                "Large Viewport: %s", "Grande Vue: %s", "Grosses Sichtfeld: %s",
                "Vista Grande: %s", "Vista Grande: %s", "Buyuk Gorunum: %s"
            };
            static const char * const k_on[6]  = { "On", "Oui", "Ein", "On", "Si", "Acik" };
            static const char * const k_off[6] = { "Off", "Non", "Aus", "Off", "No", "Kapali" };
            static const char * const k_lang_fmt[6] = {
                "Language: < %s >", "Langue: < %s >", "Sprache: < %s >",
                "Lingua: < %s >", "Idioma: < %s >", "Dil: < %s >"
            };
            static const char * const k_row_ctrl[6] = { "Controllers  >", "Controleurs  >", "Steuerung  >", "Controller  >", "Controles  >", "Kontrolculer  >" };
            static const char * const k_row_keys[6] = { "Key Bindings  >", "Touches Clavier  >", "Tastenbelegung  >", "Configura Tasti  >", "Configurar Teclas  >", "Tus Ayarlari  >" };
            static const char * const k_row_save[6] = { "Save / Load Game  >", "Sauver / Charger  >", "Speichern / Laden  >", "Salva / Carica  >", "Guardar / Cargar  >", "Oyunu Kaydet / Yukle  >" };
            static const char * const k_row_rst[6]  = { "Restart Level", "Recommencer Niveau", "Level Neustarten", "Ricomincia Livello", "Reiniciar Nivel", "Bolumu Yeniden Baslat" };
            static const char * const k_row_wmap[6] = { "Return to World Map", "Retour Carte du Monde", "Zuruck zur Weltkarte", "Torna a Mappa Mondo", "Volver al Mapa", "Dunya Haritasina Don" };
            static const char * const k_row_res[6]  = { "Resume Game", "Reprendre le Jeu", "Spiel Fortsetzen", "Riprendi Gioco", "Reanudar Juego", "Oyuna Don" };
            static const char * const k_row_mmenu[6]= { "Main Menu", "Menu Principal", "Hauptmenu", "Menu Principale", "Menu Principal", "Ana Menu" };
            static const char * const k_row_disc[6] = { "Disconnect", "Deconnecter", "Trennen", "Disconnetti", "Desconectar", "Baglantiyi Kes" };
            static const char * const k_row_imp[6]  = {
                "Import / Change Game Data...", "Importer Donnees du Jeu...", "Spieldaten Importieren...",
                "Importa Dati di Gioco...", "Importar Datos del Juego...", "Oyun Verisi Ice Aktar / Degistir..."
            };
            static const char * const k_row_backm[6]= { "< Back to Main Menu", "< Retour Menu Principal", "< Zuruck zum Hauptmenu", "< Torna al Menu", "< Volver al Menu", "< Ana Menuye Don" };

            static const char * const k_disp_fmt[6] = {
                "Display Mode: < %s >", "Affichage: < %s >", "Anzeigemodus: < %s >",
                "Modalita Video: < %s >", "Modo Pantalla: < %s >", "Goruntu Modu: < %s >"
            };
            static const char * const k_disp_win[6]  = { "Windowed", "Fenetre", "Fenster", "Finestra", "Ventana", "Pencere" };
            static const char * const k_disp_full[6] = { "Fullscreen", "Plein Ecran", "Vollbild", "Schermo Intero", "Pantalla Comp.", "Tam Ekran" };

            char l0[64], l1[64], l_fs[64], l2[64], l3[64], l4[64];
            snprintf(l0,   sizeof(l0),   k_sfx_fmt[L],  hg_audio_get_sfx_volume());
            snprintf(l1,   sizeof(l1),   k_mus_fmt[L],  hg_audio_get_music_volume());
            snprintf(l_fs, sizeof(l_fs), k_disp_fmt[L], (cfg && cfg->fullscreen) ? k_disp_full[L] : k_disp_win[L]);
            snprintf(l2,   sizeof(l2),   k_asp_fmt[L],  (cfg && cfg->aspect_full) ? k_asp_full[L] : k_asp_orig[L]);
            snprintf(l3,   sizeof(l3),   k_lv_fmt[L],   (cfg && cfg->large_viewport) ? k_on[L] : k_off[L]);
            snprintf(l4,   sizeof(l4),   k_lang_fmt[L], k_lang_names[L]);

            int r_idx = 0;
            hg_blit_text(&canvas, &sf, (const uint8_t *)l0, phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)l1, phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            if (has_fullscreen_row()) {
                hg_blit_text(&canvas, &sf, (const uint8_t *)l_fs, phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            }
            hg_blit_text(&canvas, &sf, (const uint8_t *)l2, phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)l3, phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)l4, phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_ctrl[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_keys[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            if (is_net_client_ingame(ui)) {
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_res[L],  phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_disc[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            } else if (is_ingame(ui)) {
                if (has_saveload_row_ingame(ui)) {
                    hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_save[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
                }
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_rst[L],  phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
                if (ui->is_campaign) {
                    hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_wmap[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
                }
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_res[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)(ui->net_active ? k_row_disc[L] : k_row_mmenu[L]), phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            } else {
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_imp[L],   phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_row_backm[L], phrasebook, 64, (int16_t)main_row_y(ui, r_idx++), 0x1F, 1, 0);
            }
        } else if (ui->page == HG_OPT_CONTROLS) {
            static const char * const k_gp_fmt[6] = {
                "Gamepads Connected: %d", "Manettes Connectees: %d", "Verb. Gamepads: %d",
                "Gamepad Connessi: %d", "Mandos Conectados: %d", "Bagli Kumanda: %d"
            };
            static const char * const k_pl_fmt[6] = {
                "Player %d:", "Joueur %d:", "Spieler %d:", "Giocatore %d:", "Jugador %d:", "Oyuncu %d:"
            };
            static const char * const k_edit_k[6] = {
                "Edit Key Bindings  >", "Modifier les Touches  >", "Tastenbelegung Andern  >",
                "Modifica Tasti  >", "Editar Teclas  >", "Klavye Tuslarini Duzenle  >"
            };
            static const char * const k_edit_p[6] = {
                "Edit Gamepad Bindings  >", "Boutons Manette  >", "Gamepad-Belegung Andern  >",
                "Pulsanti Gamepad  >", "Botones del Mando  >", "Kumanda Tuslarini Duzenle  >"
            };
            static const char * const k_rst_c[6] = {
                "Reset Controls", "Reinitialiser Controles", "Steuerung Zurucksetzen",
                "Ripristina Controlli", "Restablecer Controles", "Kontrolleri Sifirla"
            };
            static const char * const k_back_o[6] = {
                "< Back to Options", "< Retour aux Options", "< Zuruck zu Optionen",
                "< Torna a Opzioni", "< Volver a Opciones", "< Ayarlara Don"
            };
            char gp[64];
            snprintf(gp, sizeof(gp), k_gp_fmt[L], ui->num_gamepads);
            hg_blit_text(&canvas, &sf, (const uint8_t *)gp, phrasebook, 64, 98, 0x1F, 1, 0);
            for (int p = 0; p < 4; p++) {
                char pl[32], cl[48];
                snprintf(pl, sizeof(pl), k_pl_fmt[L], p + 1);
                snprintf(cl, sizeof(cl), "< %s >", k_ctrl_names[L][ui->player_ctrl[p] % HG_CTRL_COUNT]);
                hg_blit_text(&canvas, &sf, (const uint8_t *)pl, phrasebook,  64, (int16_t)(128 + p * 26), 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)cl, phrasebook, 310, (int16_t)(128 + p * 26), 0x1F, 1, 0);
            }
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_edit_k[L], phrasebook, 64, 240, 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_edit_p[L], phrasebook, 64, 266, 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_rst_c[L],  phrasebook, 64, 292, 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_back_o[L], phrasebook, 64, 318, 0x1F, 1, 0);
        } else if (ui->page == HG_OPT_KEYS || ui->page == HG_OPT_GAMEPAD) {
            bool is_pad = (ui->page == HG_OPT_GAMEPAD);
            static const char * const k_prof_fmt[6] = {
                "Edit Profile:  < %s >", "Profil:  < %s >", "Profil:  < %s >",
                "Profilo:  < %s >", "Perfil:  < %s >", "Profil:  < %s >"
            };
            static const char * const k_press_k[6] = {
                "PRESS KEY...", "APPUYEZ...", "TASTE...", "PREMI TASTO...", "PULSE TECLA...", "TUSA BASIN..."
            };
            static const char * const k_press_p[6] = {
                "PRESS PAD...", "BOUTON...", "TASTE...", "PREMI...", "BOTON...", "BASIN..."
            };
            static const char * const k_rst_k[6] = {
                "Reset All Keys", "Reinit. Touches", "Tasten Reset",
                "Ripristina Tasti", "Reiniciar Teclas", "Tuslari Sifirla"
            };
            static const char * const k_rst_p[6] = {
                "Reset Gamepad", "Reinit. Manette", "Gamepad Reset",
                "Reset Gamepad", "Reiniciar Mando", "Kumandayi Sifirla"
            };
            static const char * const k_back_s[6] = {
                "< Back", "< Retour", "< Zuruck", "< Indietro", "< Volver", "< Geri"
            };
            char prof_txt[64];
            int prof_idx = is_pad ? (ui->pad_profile % 4) : (ui->keys_profile % 5);
            if (is_pad) {
                static const char * const k_pad_pf[6] = { "Pad: < %s >", "Pad: < %s >", "Pad: < %s >", "Pad: < %s >", "Pad: < %s >", "Kol: < %s >" };
                static const char * const k_col_pri[6] = { "PRIMARY", "PRIMAIRE", "PRIMAR", "PRIMARIO", "PRIMARIO", "BIRINCIL" };
                static const char * const k_col_alt[6] = { "ALTERNATE", "ALTERNATIF", "ALTERNATIV", "ALTERNAT.", "ALTERNO", "IKINCIL" };
                snprintf(prof_txt, sizeof(prof_txt), k_pad_pf[L], k_profile_names[L][prof_idx]);
                hg_blit_text(&canvas, &sf, (const uint8_t *)prof_txt,     phrasebook,  56, 93, 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_col_pri[L], phrasebook, 312, 93, 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_col_alt[L], phrasebook, 458, 93, 0x1F, 1, 0);
            } else {
                snprintf(prof_txt, sizeof(prof_txt), k_prof_fmt[L], k_profile_names[L][prof_idx]);
                hg_blit_text(&canvas, &sf, (const uint8_t *)prof_txt, phrasebook, 64, 93, 0x1F, 1, 0);
            }

            int nb = is_pad ? HG_BIND_COUNT : keys_bind_count_for_ui(ui);
            bool is_common = (!is_pad && ui->keys_profile == 4);
            int step_y  = is_common ? 34 : 18;
            int start_y = is_common ? 126 : 116;
            for (int i = 0; i < nb; i++) {
                int16_t ry = (int16_t)(start_y + i * step_y);
                int cslot = keys_common_slot(ui, i);
                const char *lbl = is_common ? k_common_names[L][cslot] : k_bind_names[L][i];
                if (is_pad) {
                    char pri_txt[32], alt_txt[32];
                    if (ui->listening_for_pad && ui->selected_row == i + 1 && ui->pad_edit_col == 0) {
                        snprintf(pri_txt, sizeof(pri_txt), "%s", k_press_p[L]);
                    } else {
                        snprintf(pri_txt, sizeof(pri_txt), "%s", pad_button_short_name(ui->pad_binds[prof_idx][i]));
                    }
                    if (ui->listening_for_pad && ui->selected_row == i + 1 && ui->pad_edit_col == 1) {
                        snprintf(alt_txt, sizeof(alt_txt), "%s", k_press_p[L]);
                    } else {
                        snprintf(alt_txt, sizeof(alt_txt), "%s", pad_button_short_name(ui->pad_binds_alt[prof_idx][i]));
                    }
                    hg_blit_text(&canvas, &sf, (const uint8_t *)lbl,     phrasebook,  54, ry, 0x1F, 1, 0);
                    hg_blit_text(&canvas, &sf, (const uint8_t *)pri_txt, phrasebook, 312, ry, 0x1F, 1, 0);
                    hg_blit_text(&canvas, &sf, (const uint8_t *)alt_txt, phrasebook, 458, ry, 0x1F, 1, 0);
                } else {
                    char kn[32];
                    if (ui->listening_for_key && ui->selected_row == i + 1) {
                        snprintf(kn, sizeof(kn), "%s", k_press_k[L]);
                    } else if (is_common) {
                        int kc = (cslot == 0) ? ui->quick_save_key : ((cslot == 1) ? ui->quick_load_key : ui->p1_char_keys[cslot - 2]);
                        keycode_short_name(kc, kn, sizeof(kn));
                    } else {
                        keycode_short_name(ui->key_binds[ui->keys_profile][i], kn, sizeof(kn));
                    }
                    hg_blit_text(&canvas, &sf, (const uint8_t *)lbl, phrasebook,  64, ry, 0x1F, 1, 0);
                    hg_blit_text(&canvas, &sf, (const uint8_t *)kn,  phrasebook, 360, ry, 0x1F, 1, 0);
                }
            }
            hg_blit_text(&canvas, &sf, (const uint8_t *)(is_pad ? k_rst_p[L] : k_rst_k[L]), phrasebook,  74, 358, 0x1F, 1, 0);
            hg_blit_text(&canvas, &sf, (const uint8_t *)k_back_s[L], phrasebook, 386, 358, 0x1F, 1, 0);
        } else if (ui->page == HG_OPT_SAVELOAD) {
            static const char * const k_empty_sl[6] = {
                "%d. --- Empty Slot ---", "%d. --- Emplacement Vide ---", "%d. --- Leerer Platz ---",
                "%d. --- Slot Vuoto ---", "%d. --- Ranura Vacia ---", "%d. --- Bos Kayit ---"
            };
            static const char * const k_btn_load_sl[6] = { "Load Slot", "Charger", "Laden", "Carica", "Cargar", "Kaydi Yukle" };
            static const char * const k_btn_save[6]    = { "Save", "Sauver", "Speich.", "Salva", "Guardar", "Kaydet" };
            static const char * const k_btn_load[6]    = { "Load", "Charger", "Laden", "Carica", "Cargar", "Yukle" };
            static const char * const k_btn_del[6]     = { "Delete", "Suppr.", "Loschen", "Elimina", "Borrar", "Sil" };
            static const char * const k_btn_back[6]    = { "Back", "Retour", "Zuruck", "Indietro", "Volver", "Geri" };
            for (int i = 0; i < HG_MAX_SAVE_SLOTS; i++) {
                int16_t sy = (int16_t)(112 + i * 36);
                char left_txt[64];
                if (ui->slot_occupied[i]) {
                    const char *loc_mname = hg_settings_map_name_lang(ui->slot_info[i].map_num, L);
                    if (ui->net_active) {
                        snprintf(left_txt, sizeof(left_txt), "MP %d. %.15s (%uP)", i + 1, loc_mname, (unsigned)ui->slot_info[i].num_players);
                    } else {
                        snprintf(left_txt, sizeof(left_txt), "%d. %.18s", i + 1, loc_mname);
                    }
                    hg_blit_text(&canvas, &sf, (const uint8_t *)left_txt, phrasebook, 60, sy, 0x1F, 1, 0);
                    hg_blit_text(&canvas, &sf, (const uint8_t *)ui->slot_info[i].timestamp, phrasebook, 368, sy, 0x1F, 1, 0);
                } else {
                    snprintf(left_txt, sizeof(left_txt), k_empty_sl[L], i + 1);
                    hg_blit_text(&canvas, &sf, (const uint8_t *)left_txt, phrasebook, 60, sy, 0x1F, 1, 0);
                }
            }
            if (ui->load_only) {
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_btn_load_sl[L], phrasebook, 130, 320, 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_btn_back[L],    phrasebook, 405, 320, 0x1F, 1, 0);
            } else {
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_btn_save[L], phrasebook,  84, 320, 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_btn_load[L], phrasebook, 222, 320, 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_btn_del[L],  phrasebook, 350, 320, 0x1F, 1, 0);
                hg_blit_text(&canvas, &sf, (const uint8_t *)k_btn_back[L], phrasebook, 498, 320, 0x1F, 1, 0);
            }
        }

        static const char * const k_foot_def[6] = {
            "Arrows/Click: Select   Esc/Bksp: Back",
            "Fleches/Clic: Choisir   Echap/Ret: Retour",
            "Pfeile/Klick: Wahlen   Esc/Ruck: Zuruck",
            "Frecce/Clic: Seleziona   Esc/Back: Indietro",
            "Flechas/Clic: Elegir   Esc/Retr: Volver",
            "Oklar/Tikla: Sec   Esc/Geri: Don"
        };
        char tr_foot[128];
        const char *foot = ui->status_msg[0] ? hg_tr_status(ui->status_msg, L, tr_foot, sizeof(tr_foot)) : k_foot_def[L];
        hg_blit_text(&canvas, &sf, (const uint8_t *)foot, phrasebook, 56, 394, 0x1F, 1, 0);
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

    draw_rect_argb(out_argb_640x420, 640, 420, 48, 88,  544, 2, 0xFF447788U);
    draw_rect_argb(out_argb_640x420, 640, 420, 48, 388, 544, 1, 0xFF335566U);

    if (ui->page == HG_OPT_MAIN) {
        int y0 = main_row_y(ui, 0);
        int y1 = main_row_y(ui, 1);
        int sfx_w = (hg_audio_get_sfx_volume()   * 226) / 100;
        int mus_w = (hg_audio_get_music_volume() * 226) / 100;
        draw_rect_argb(out_argb_640x420, 640, 420, 330, y0 + 1, 230, 14, 0xFF112233U);
        draw_rect_argb(out_argb_640x420, 640, 420, 332, y0 + 3, sfx_w, 10, 0xFF66CCAAU);
        draw_rect_argb(out_argb_640x420, 640, 420, 330, y1 + 1, 230, 14, 0xFF112233U);
        draw_rect_argb(out_argb_640x420, 640, 420, 332, y1 + 3, mus_w, 10, 0xFF66AADDU);

        int r = ui->selected_row;
        int ry = main_row_y(ui, r);
        int bh = is_ingame(ui) ? (ui->is_campaign ? 19 : 21) : 24;
        draw_box_outline(out_argb_640x420, 640, 420, 48, ry - 3, 544, bh, 0xFF88EEBBU, 24, 36, 40);
    } else if (ui->page == HG_OPT_CONTROLS) {
        static const int cy[8] = {128, 154, 180, 206, 240, 266, 292, 318};
        int r = (ui->selected_row >= 0 && ui->selected_row < 8) ? ui->selected_row : 0;
        draw_box_outline(out_argb_640x420, 640, 420, 48, cy[r] - 3, 544, 22, 0xFF88EEBBU, 24, 36, 40);
    } else if (ui->page == HG_OPT_KEYS || ui->page == HG_OPT_GAMEPAD) {
        bool is_pad = (ui->page == HG_OPT_GAMEPAD);
        int nb = is_pad ? HG_BIND_COUNT : keys_bind_count_for_ui(ui);
        bool is_common = (!is_pad && ui->keys_profile == 4);
        bool listening = is_pad ? ui->listening_for_pad : ui->listening_for_key;
        if (ui->selected_row == 0) {
            draw_box_outline(out_argb_640x420, 640, 420, 48, 90, 544, 22, 0xFF66CCFFU, 22, 34, 48);
        } else if (ui->selected_row >= 1 && ui->selected_row <= nb) {
            int step_y  = is_common ? 34 : 18;
            int start_y = is_common ? 126 : 116;
            int ry = start_y + (ui->selected_row - 1) * step_y;
            if (is_pad) {
                int col_x = (ui->pad_edit_col == 1) ? 452 : 306;
                int col_w = (ui->pad_edit_col == 1) ? 142 : 142;
                draw_box_outline(out_argb_640x420, 640, 420, 48, ry - 2, 544, step_y + 1, 0xFF447788U, 14, 22, 26);
                if (listening) {
                    draw_box_outline(out_argb_640x420, 640, 420, col_x, ry - 2, col_w, step_y + 1, 0xFFFFCC44U, 55, 42, 10);
                } else {
                    draw_box_outline(out_argb_640x420, 640, 420, col_x, ry - 2, col_w, step_y + 1, 0xFF88EEBBU, 24, 36, 40);
                }
            } else if (listening) {
                draw_box_outline(out_argb_640x420, 640, 420, 48, ry - 2, 544, step_y + 1, 0xFFFFCC44U, 55, 42, 10);
            } else {
                draw_box_outline(out_argb_640x420, 640, 420, 48, ry - 2, 544, step_y + 1, 0xFF88EEBBU, 24, 36, 40);
            }
        }
        bool sel_rst  = (ui->selected_row == nb + 1);
        bool sel_back = (ui->selected_row == nb + 2);
        draw_box_outline(out_argb_640x420, 640, 420,  56, 353, 250, 26, sel_rst  ? 0xFFFFCC44U : 0xFF447788U, sel_rst  ? 36 : 10, sel_rst  ? 36 : 10, sel_rst  ? 24 : 10);
        draw_box_outline(out_argb_640x420, 640, 420, 334, 353, 250, 26, sel_back ? 0xFFFFCC44U : 0xFF447788U, sel_back ? 36 : 10, sel_back ? 36 : 10, sel_back ? 24 : 10);
    } else if (ui->page == HG_OPT_SAVELOAD) {
        int sy = 112 + ui->save_slot * 36;
        if (ui->selected_row < HG_MAX_SAVE_SLOTS) {
            draw_box_outline(out_argb_640x420, 640, 420, 48, sy - 5, 544, 28, 0xFF88EEBBU, 26, 40, 36);
        } else {
            draw_box_outline(out_argb_640x420, 640, 420, 48, sy - 5, 544, 28, 0xFF5599AAU, 14, 22, 26);
        }
        if (ui->load_only) {
            static const int bx[2] = {80, 340};
            for (int b = 0; b < 2; b++) {
                bool act = (ui->selected_row == HG_MAX_SAVE_SLOTS && ui->save_btn == b);
                draw_box_outline(out_argb_640x420, 640, 420, bx[b], 312, 220, 32, act ? 0xFFFFCC44U : 0xFF447788U, act ? 36 : 12, act ? 36 : 12, act ? 24 : 12);
            }
        } else {
            static const int bx[4] = {48, 186, 324, 462};
            for (int b = 0; b < 4; b++) {
                bool act = (ui->selected_row == HG_MAX_SAVE_SLOTS && ui->save_btn == b);
                draw_box_outline(out_argb_640x420, 640, 420, bx[b], 312, 130, 32, act ? 0xFFFFCC44U : 0xFF447788U, act ? 36 : 12, act ? 36 : 12, act ? 24 : 12);
            }
        }
    }
}
