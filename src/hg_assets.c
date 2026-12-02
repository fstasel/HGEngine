#include "hg_assets.h"
#include "hg_decompress.h"
#include "hg_endian.h"
#include "hg_importer.h"
#include "hg_tables.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
extern uint32_t GetFileAttributesA(const char *lpFileName);
#elif defined(HG_PLATFORM_MACOS)
#include "hg_mac_fs.h"
#include <strings.h>
#else
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#endif

static int hg_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return (int)ca - (int)cb;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static char *hg_strtok_r(char *str, const char *delim, char **saveptr) {
    char *s = str ? str : *saveptr;
    if (!s) return NULL;
    s += strspn(s, delim);
    if (!*s) {
        *saveptr = NULL;
        return NULL;
    }
    char *tok = s;
    s = strpbrk(tok, delim);
    if (!s) {
        *saveptr = NULL;
    } else {
        *s = '\0';
        *saveptr = s + 1;
    }
    return tok;
}

static bool file_exists(const char *path) {
    if (!path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

static bool dir_has_file(const char *dir_path, const char *rel_file) {
    if (!dir_path || !dir_path[0]) return false;
    char probe[768];
    snprintf(probe, sizeof(probe), "%s/%s", dir_path, rel_file);
    return file_exists(probe);
}

static bool dir_exists(const char *dir_path) {
    if (!dir_path || !dir_path[0]) return false;
#if defined(_WIN32)
    uint32_t attr = GetFileAttributesA(dir_path);
    if (attr != 0xFFFFFFFFU && (attr & 0x10U) != 0) return true;
#elif defined(HG_PLATFORM_MACOS)
    int is_dir = 0;
    if (hg_mac_stat_info(dir_path, &is_dir, NULL, NULL) == 0 && is_dir) return true;
#else
    struct stat st;
    if (stat(dir_path, &st) == 0 && S_ISDIR(st.st_mode)) return true;
#endif
    return dir_has_file(dir_path, "Front/Front.dat") ||
           dir_has_file(dir_path, "hg_edition.cfg") ||
           dir_has_file(dir_path, "hg_config.cfg");
}

static void strip_trailing_slash(char *path) {
    size_t len = strlen(path);
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\')) {
        path[--len] = '\0';
    }
}

static void get_user_data_dir(char *out_dir, size_t out_cap) {
#if defined(HG_PLATFORM_ANDROID)
    {
        char *abase = SDL_GetBasePath();
        if (abase) {
            snprintf(out_dir, out_cap, "%s", abase);
            SDL_free(abase);
            strip_trailing_slash(out_dir);
            return;
        }
    }
#endif
    /* 1. Portable working-directory mode */
    if (file_exists("./hg_config.cfg") || dir_exists("./imported_assets")) {
        snprintf(out_dir, out_cap, ".");
        return;
    }
#if defined(HG_PLATFORM_MACOS)
    {
        char *pref = SDL_GetPrefPath("Demoteam", "HGEngine");
        if (pref) {
            snprintf(out_dir, out_cap, "%s", pref);
            SDL_free(pref);
            strip_trailing_slash(out_dir);
            return;
        }
    }
#endif
    /* 2. Executable base directory (portable release folder) */
    char *base = SDL_GetBasePath();
    if (base) {
        snprintf(out_dir, out_cap, "%s", base);
        SDL_free(base);
        strip_trailing_slash(out_dir);
        return;
    }
    snprintf(out_dir, out_cap, ".");
}

void hg_get_config_file_path(char *out_path, size_t out_cap) {
    char dir[512];
    get_user_data_dir(dir, sizeof(dir));
    snprintf(out_path, out_cap, "%s/hg_config.cfg", dir);
}

void hg_get_save_slot_path(int slot_idx, bool is_mp_slot, char *out_path, size_t out_cap) {
    char dir[512];
    get_user_data_dir(dir, sizeof(dir));
    snprintf(out_path, out_cap, "%s/%ssave_slot%d.bin", dir, is_mp_slot ? "mp_" : "", slot_idx + 1);
}

void hg_config_init_defaults(HG_Config *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->profile      = HG_PROFILE_AGA_CD32;
    cfg->language     = HG_LANG_ENGLISH;
    cfg->window_scale = 2;
    cfg->aspect_full  = true;
    get_user_data_dir(cfg->user_data_dir, sizeof(cfg->user_data_dir));

    char exe_dir[512] = ".";
    char *base = SDL_GetBasePath();
    if (base) {
        snprintf(exe_dir, sizeof(exe_dir), "%s", base);
        SDL_free(base);
        strip_trailing_slash(exe_dir);
    }

    char default_imp[512];
    snprintf(default_imp, sizeof(default_imp), "%s/imported_assets", cfg->user_data_dir);

    HG_Profile det_prof = HG_PROFILE_AGA_CD32;
    if (hg_importer_has_valid_assets(default_imp, &det_prof)) {
        snprintf(cfg->assets_root, sizeof(cfg->assets_root), "%s", default_imp);
        snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "%s", default_imp);
        cfg->profile = det_prof;
    } else {
        /* Fallback check for manually placed ./assets folders alongside executable */
        char exe_assets[512];
        snprintf(exe_assets, sizeof(exe_assets), "%s/assets", exe_dir);
        if (hg_importer_has_valid_assets(exe_assets, &det_prof)) {
            snprintf(cfg->assets_root, sizeof(cfg->assets_root), "%s", exe_assets);
            snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "%s", exe_assets);
            cfg->profile = det_prof;
        } else if (hg_importer_has_valid_assets("./assets", &det_prof)) {
            snprintf(cfg->assets_root, sizeof(cfg->assets_root), "./assets");
            snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "./assets");
            cfg->profile = det_prof;
        } else {
            snprintf(cfg->assets_root, sizeof(cfg->assets_root), "%s", default_imp);
            snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "%s", default_imp);
        }
    }

    char enh_cand[512];
    snprintf(enh_cand, sizeof(enh_cand), "%s/assets_enhanced", exe_dir);
    if (dir_exists(enh_cand)) {
        snprintf(cfg->enhanced_root, sizeof(cfg->enhanced_root), "%s", enh_cand);
    } else {
        snprintf(cfg->enhanced_root, sizeof(cfg->enhanced_root), "%s/assets_enhanced", cfg->user_data_dir);
    }
}

/* Case-insensitive path component resolver on POSIX filesystems */
static bool resolve_case_insensitive_path(const char *root_dir, const char *rel_path,
                                          char *out_full, size_t out_cap) {
    const char *colon = strchr(rel_path, ':');
    if (colon) rel_path = colon + 1;
    while (*rel_path == '/' || *rel_path == '\\') rel_path++;

    char current[512];
    snprintf(current, sizeof(current), "%s", root_dir);

    char rel_copy[256];
    snprintf(rel_copy, sizeof(rel_copy), "%s", rel_path);
    for (char *p = rel_copy; *p; p++) {
        if (*p == '\\') *p = '/';
    }

    char *saveptr = NULL;
    char *token = hg_strtok_r(rel_copy, "/", &saveptr);
    while (token) {
        char candidate[512];
        snprintf(candidate, sizeof(candidate), "%s/%s", current, token);
        char *next_tok = hg_strtok_r(NULL, "/", &saveptr);
        bool exists = next_tok ? dir_exists(candidate) : file_exists(candidate);
        if (exists) {
            snprintf(current, sizeof(current), "%s", candidate);
        } else {
#if defined(HG_PLATFORM_MACOS)
            void *d = hg_mac_opendir(current);
            if (!d) return false;
            const char *ename;
            bool found = false;
            while ((ename = hg_mac_readdir_name(d)) != NULL) {
                if (hg_strcasecmp(ename, token) == 0) {
                    snprintf(candidate, sizeof(candidate), "%s/%s", current, ename);
                    snprintf(current, sizeof(current), "%s", candidate);
                    found = true;
                    break;
                }
            }
            hg_mac_closedir(d);
            if (!found) return false;
#elif !defined(_WIN32)
            DIR *d = opendir(current);
            if (!d) return false;
            struct dirent *ent;
            bool found = false;
            while ((ent = readdir(d)) != NULL) {
                if (hg_strcasecmp(ent->d_name, token) == 0) {
                    snprintf(candidate, sizeof(candidate), "%s/%s", current, ent->d_name);
                    snprintf(current, sizeof(current), "%s", candidate);
                    found = true;
                    break;
                }
            }
            closedir(d);
            if (!found) return false;
#else
            snprintf(current, sizeof(current), "%s", candidate);
#endif
        }
        token = next_tok;
    }

    if (!file_exists(current)) return false;
    snprintf(out_full, out_cap, "%s", current);
    return true;
}

static bool load_raw_file(const char *full_path, uint8_t **out_buf, size_t *out_size) {
    FILE *f = fopen(full_path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return false; }
    rewind(f);

    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 16);
    if (!buf) { fclose(f); return false; }
    memset(buf, 0, (size_t)sz + 16);
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (rd != (size_t)sz) {
        free(buf);
        return false;
    }
    *out_buf  = buf;
    *out_size = (size_t)sz;
    return true;
}

bool hg_asset_load(const HG_Config *cfg, const char *amiga_path, bool unpack_rnc,
                   uint8_t **out_data, size_t *out_size) {
    char full_path[512];
    bool found = false;

    if (cfg->profile == HG_PROFILE_ENHANCED) {
        found = resolve_case_insensitive_path(cfg->enhanced_root, amiga_path, full_path, sizeof(full_path));
        if (!found) {
            found = resolve_case_insensitive_path(cfg->assets_root, amiga_path, full_path, sizeof(full_path));
        }
    } else if (cfg->profile == HG_PROFILE_OCS_ECS) {
        found = resolve_case_insensitive_path(cfg->whdload_root, amiga_path, full_path, sizeof(full_path));
        if (!found && strcmp(cfg->whdload_root, cfg->assets_root) != 0) {
            found = resolve_case_insensitive_path(cfg->assets_root, amiga_path, full_path, sizeof(full_path));
        }
    } else {
        found = resolve_case_insensitive_path(cfg->assets_root, amiga_path, full_path, sizeof(full_path));
    }

    if (!found) return false;

    uint8_t *raw = NULL;
    size_t raw_size = 0;
    if (!load_raw_file(full_path, &raw, &raw_size)) return false;

    if (unpack_rnc && hg_is_rnc1(raw, raw_size)) {
        uint32_t unp_sz = hg_rnc1_unpacked_size(raw, raw_size);
        uint8_t *unp = (uint8_t *)malloc((size_t)unp_sz + 16);
        if (!unp) { free(raw); return false; }
        memset(unp, 0, (size_t)unp_sz + 16);
        int32_t res = hg_rnc1_unpack(raw, raw_size, unp, unp_sz);
        free(raw);
        if (res != (int32_t)unp_sz) {
            free(unp);
            return false;
        }
        *out_data = unp;
        *out_size = (size_t)unp_sz;
        return true;
    }

    *out_data = raw;
    *out_size = raw_size;
    return true;
}

bool hg_asset_load_cr(const HG_Config *cfg, const char *amiga_path,
                      uint8_t **out_data, size_t *out_size) {
    uint8_t *raw = NULL;
    size_t raw_size = 0;
    if (!hg_asset_load(cfg, amiga_path, false, &raw, &raw_size)) return false;
    if (raw_size < 10) { free(raw); return false; }

    uint32_t unp_sz = hg_be32(raw + 2);
    uint8_t *unp = (uint8_t *)malloc((size_t)unp_sz + 16);
    if (!unp) { free(raw); return false; }
    memset(unp, 0, (size_t)unp_sz + 16);

    int32_t res = hg_cr_decrunch(raw, raw_size, unp, unp_sz);
    free(raw);
    if (res != (int32_t)unp_sz) {
        free(unp);
        return false;
    }
    *out_data = unp;
    *out_size = (size_t)unp_sz;
    return true;
}

int hg_assets_run_selftest(const HG_Config *cfg) {
    printf("=== HG Engine: Asset & Decompressor Self-Test (%s) ===\n",
           (cfg->profile == HG_PROFILE_OCS_ECS) ? "OCS/ECS" : "AGA/CD32");
    int failures = 0;

    int maps_loaded = 0;
    for (int m = 1; m <= 47; m++) {
        if (m == 13 || m == 16 || m == 22 || m == 24 || m == 32 || m == 36) continue;
        char path[64];
        snprintf(path, sizeof(path), "Maps/%02d.map", m);
        uint8_t *map_buf = NULL;
        size_t map_sz = 0;
        if (!hg_asset_load(cfg, path, true, &map_buf, &map_sz) || map_sz != 157738) {
            printf("[FAIL] Missing or bad %s (sz=%zu)\n", path, map_sz);
            failures++;
        } else {
            maps_loaded++;
        }
        free(map_buf);
    }
    printf("[PASS] Verified %d/41 3D Maps\n", maps_loaded);

    const char *chars[12] = {
        "Adele", "Bonden", "Cheule", "CIM", "CIM-Lite", "Clavius",
        "Desverger", "Jenillee", "Katrina", "Kiurcher", "Miyriel", "Rorian"
    };
    int char_ok = 0;
    for (int i = 0; i < 12; i++) {
        char path[64];
        snprintf(path, sizeof(path), "CharactersGfx/%s.gfx", chars[i]);
        uint8_t *buf = NULL;
        size_t sz = 0;
        if (hg_asset_load_cr(cfg, path, &buf, &sz) && sz == 15350) char_ok++;
        else failures++;
        free(buf);
    }
    printf("[PASS] Verified %d/12 Mercenary 3D Figure+Face packs\n", char_ok);

    int mons_ok = 0;
    for (int i = 1; i <= 19; i++) {
        char path[64];
        snprintf(path, sizeof(path), "MonstersGfx/Monster%02d.gfx", i);
        uint8_t *buf = NULL;
        size_t sz = 0;
        if (hg_asset_load_cr(cfg, path, &buf, &sz) && sz == 19302) mons_ok++;
        else failures++;
        free(buf);
    }
    printf("[PASS] Verified %d/19 Monster 3D Figure+Dead+Attack packs\n", mons_ok);

    return failures;
}

static uint64_t fnv1a_feed(uint64_t h, const uint8_t *data, size_t sz) {
    for (size_t i = 0; i < sz; i++) {
        h ^= (uint64_t)data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

uint64_t hg_assets_compute_hash(const HG_Config *cfg) {
    if (!cfg) return 0;
    uint64_t h = 14695981039346656037ULL;
    uint8_t prof = (uint8_t)cfg->profile;
    h = fnv1a_feed(h, &prof, 1);

    static const char * const k_core_paths[] = {
        "hg_tables.bin",
        "World/Locations.dat",
        "ChSelect/Characters.dat",
        "ChSelect/ChSelect.dat",
        "Front/Front.dat",
        "Game/GameFast.dat",
        "Game/GameChip.dat",
        "Game/Misc.gfx",
        "Game/Items.gfx"
    };
    for (size_t i = 0; i < sizeof(k_core_paths) / sizeof(k_core_paths[0]); i++) {
        uint8_t *buf = NULL;
        size_t sz = 0;
        uint32_t usz = 0;
        if (hg_asset_load(cfg, k_core_paths[i], true, &buf, &sz) && buf) {
            usz = (uint32_t)sz;
        }
        uint8_t sz_be[4] = {
            (uint8_t)(usz >> 24), (uint8_t)(usz >> 16), (uint8_t)(usz >> 8), (uint8_t)usz
        };
        h = fnv1a_feed(h, sz_be, 4);
        if (buf && sz > 0) h = fnv1a_feed(h, buf, sz);
        free(buf);
    }

    for (int m = 1; m <= 47; m++) {
        if (m == 13 || m == 16 || m == 22 || m == 24 || m == 32 || m == 36) continue;
        char path[64];
        snprintf(path, sizeof(path), "Maps/%02d.map", m);
        uint8_t *buf = NULL;
        size_t sz = 0;
        uint32_t usz = 0;
        if (hg_asset_load(cfg, path, true, &buf, &sz) && buf) {
            usz = (uint32_t)sz;
        }
        uint8_t sz_be[4] = {
            (uint8_t)(usz >> 24), (uint8_t)(usz >> 16), (uint8_t)(usz >> 8), (uint8_t)usz
        };
        h = fnv1a_feed(h, sz_be, 4);
        if (buf && sz > 0) h = fnv1a_feed(h, buf, sz);
        free(buf);
    }
    return (h != 0) ? h : 1ULL;
}
