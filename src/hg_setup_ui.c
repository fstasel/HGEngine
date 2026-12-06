#include "hg_setup_ui.h"
#include "hg_builtin_font.h"
#include "hg_assets.h"
#include "hg_png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
typedef struct {
    uint32_t dwFileAttributes;
    uint32_t ftCreationTime[2];
    uint32_t ftLastAccessTime[2];
    uint32_t ftLastWriteTime[2];
    uint32_t nFileSizeHigh;
    uint32_t nFileSizeLow;
    uint32_t dwReserved0;
    uint32_t dwReserved1;
    char     cFileName[260];
    char     cAlternateFileName[14];
} HG_WIN32_FIND_DATAA;
extern void    *FindFirstFileA(const char *lpFileName, HG_WIN32_FIND_DATAA *lpFindFileData);
extern int      FindNextFileA(void *hFindFile, HG_WIN32_FIND_DATAA *lpFindFileData);
extern int      FindClose(void *hFindFile);
extern uint32_t GetFileAttributesA(const char *lpFileName);
extern uint32_t GetLogicalDrives(void);
#define HG_INVALID_HANDLE ((void *)(intptr_t)-1)
#elif defined(HG_PLATFORM_MACOS)
#include "hg_mac_fs.h"
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static int su_tolower(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (c + 32) : c;
}

static int su_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = su_tolower((unsigned char)*a++);
        int cb = su_tolower((unsigned char)*b++);
        if (ca != cb) return ca - cb;
    }
    return su_tolower((unsigned char)*a) - su_tolower((unsigned char)*b);
}

static bool su_ends_ci(const char *s, const char *ext) {
    size_t ls = strlen(s), le = strlen(ext);
    return ls >= le && su_strcasecmp(s + ls - le, ext) == 0;
}

static bool su_is_supported_media(const char *name) {
    return su_ends_ci(name, ".iso") || su_ends_ci(name, ".bin") ||
           su_ends_ci(name, ".lha") || su_ends_ci(name, ".lzh") ||
           su_ends_ci(name, ".zip") || su_ends_ci(name, ".adf");
}

static bool su_dir_exists(const char *p) {
    if (!p || !p[0]) return false;
#if defined(_WIN32)
    uint32_t attr = GetFileAttributesA(p);
    return (attr != 0xFFFFFFFFU) && ((attr & 0x10U) != 0);
#elif defined(HG_PLATFORM_MACOS)
    int is_dir = 0;
    return hg_mac_stat_info(p, &is_dir, NULL, NULL) == 0 && is_dir;
#else
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static void su_norm_dir(char *p) {
    size_t n = strlen(p);
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '\\') p[i] = '/';
    }
    while (n > 1 && p[n - 1] == '/') {
        if (n == 3 && p[1] == ':') break; /* Keep C:/ */
        p[--n] = '\0';
    }
}

static int su_cmp_entry(const void *a, const void *b) {
    const HG_SetupDirEntry *ea = (const HG_SetupDirEntry *)a;
    const HG_SetupDirEntry *eb = (const HG_SetupDirEntry *)b;
    if (ea->is_parent != eb->is_parent) return ea->is_parent ? -1 : 1;
    if ((ea->android_action != 0) != (eb->android_action != 0)) return (ea->android_action != 0) ? -1 : 1;
    if (ea->android_action != 0 && eb->android_action != 0) return (int)ea->android_action - (int)eb->android_action;
    if (ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
    if (ea->is_media != eb->is_media) return ea->is_media ? -1 : 1;
    return su_strcasecmp(ea->name, eb->name);
}

void hg_setup_ui_refresh_dir(HG_SetupUI *ui) {
    if (!ui) return;
    su_norm_dir(ui->current_dir);
    ui->entry_count  = 0;
    ui->scroll_top   = 0;
    ui->selected_idx = 0;

    if (strcmp(ui->current_dir, "/") != 0) {
        HG_SetupDirEntry *pe = &ui->entries[ui->entry_count++];
        memset(pe, 0, sizeof(*pe));
        snprintf(pe->name, sizeof(pe->name), "..");
        pe->is_dir    = true;
        pe->is_parent = true;
    }

#if defined(_WIN32)
    if (ui->current_dir[0] == '\0' || strcmp(ui->current_dir, "/") == 0) {
        uint32_t mask = GetLogicalDrives();
        for (int d = 0; d < 26 && ui->entry_count < HG_SETUP_MAX_ENTRIES; d++) {
            if ((mask & (1U << d)) == 0) continue;
            HG_SetupDirEntry *en = &ui->entries[ui->entry_count++];
            memset(en, 0, sizeof(*en));
            snprintf(en->name, sizeof(en->name), "%c:/", 'A' + d);
            en->is_dir = true;
        }
        return;
    }
    char pattern[560];
    if (ui->current_dir[strlen(ui->current_dir) - 1] == '/')
        snprintf(pattern, sizeof(pattern), "%s*", ui->current_dir);
    else
        snprintf(pattern, sizeof(pattern), "%s/*", ui->current_dir);

    HG_WIN32_FIND_DATAA wfd;
    void *hf = FindFirstFileA(pattern, &wfd);
    if (hf != HG_INVALID_HANDLE) {
        do {
            if (strcmp(wfd.cFileName, ".") == 0 || strcmp(wfd.cFileName, "..") == 0) continue;
            if (ui->entry_count >= HG_SETUP_MAX_ENTRIES) break;
            HG_SetupDirEntry *en = &ui->entries[ui->entry_count++];
            memset(en, 0, sizeof(*en));
            snprintf(en->name, sizeof(en->name), "%s", wfd.cFileName);
            en->is_dir   = (wfd.dwFileAttributes & 0x10U) != 0;
            en->is_media = !en->is_dir && su_is_supported_media(en->name);
            en->size     = ((uint64_t)wfd.nFileSizeHigh << 32) | (uint64_t)wfd.nFileSizeLow;
        } while (FindNextFileA(hf, &wfd));
        FindClose(hf);
    }
#elif defined(HG_PLATFORM_MACOS)
    void *d = hg_mac_opendir(ui->current_dir[0] ? ui->current_dir : "/");
    if (d) {
        const char *ename;
        while ((ename = hg_mac_readdir_name(d)) != NULL && ui->entry_count < HG_SETUP_MAX_ENTRIES) {
            if (strcmp(ename, ".") == 0 || strcmp(ename, "..") == 0) continue;
            if (ename[0] == '.') continue;
            char full[640];
            if (strcmp(ui->current_dir, "/") == 0) snprintf(full, sizeof(full), "/%s", ename);
            else snprintf(full, sizeof(full), "%s/%s", ui->current_dir, ename);
            int is_dir = 0;
            uint64_t fsize = 0;
            if (hg_mac_stat_info(full, &is_dir, NULL, &fsize) != 0) continue;
            HG_SetupDirEntry *en = &ui->entries[ui->entry_count++];
            memset(en, 0, sizeof(*en));
            snprintf(en->name, sizeof(en->name), "%s", ename);
            en->is_dir   = (is_dir != 0);
            en->is_media = !en->is_dir && su_is_supported_media(en->name);
            en->size     = fsize;
        }
        hg_mac_closedir(d);
    }
#else
    DIR *d = opendir(ui->current_dir[0] ? ui->current_dir : "/");
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && ui->entry_count < HG_SETUP_MAX_ENTRIES) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            if (de->d_name[0] == '.') continue;
            char full[640];
            if (strcmp(ui->current_dir, "/") == 0) snprintf(full, sizeof(full), "/%s", de->d_name);
            else snprintf(full, sizeof(full), "%s/%s", ui->current_dir, de->d_name);
            struct stat st;
            if (stat(full, &st) != 0) continue;
            HG_SetupDirEntry *en = &ui->entries[ui->entry_count++];
            memset(en, 0, sizeof(*en));
            snprintf(en->name, sizeof(en->name), "%s", de->d_name);
            en->is_dir   = S_ISDIR(st.st_mode);
            en->is_media = !en->is_dir && su_is_supported_media(en->name);
            en->size     = (uint64_t)st.st_size;
        }
        closedir(d);
    }
#endif

    if (ui->entry_count > 1) {
        qsort(ui->entries, (size_t)ui->entry_count, sizeof(HG_SetupDirEntry), su_cmp_entry);
    }
#if defined(HG_PLATFORM_ANDROID)
    {
        int vis_files = 0;
        for (int i = 0; i < ui->entry_count; i++) {
            if (!ui->entries[i].is_dir && !ui->entries[i].is_parent && ui->entries[i].android_action == 0) {
                vis_files++;
            }
        }
        if (vis_files == 0 &&
            (strncmp(ui->current_dir, "/sdcard", 7) == 0 ||
             strncmp(ui->current_dir, "/storage", 8) == 0 ||
             strcmp(ui->current_dir, "/") == 0) &&
            ui->entry_count + 2 <= HG_SETUP_MAX_ENTRIES) {
            HG_SetupDirEntry *fe = &ui->entries[ui->entry_count++];
            memset(fe, 0, sizeof(*fe));
            snprintf(fe->name, sizeof(fe->name), "Tap to Pick File (.iso/.bin/.lha/.zip/.adf)...");
            fe->is_media       = true;
            fe->android_action = 1;

            HG_SetupDirEntry *de = &ui->entries[ui->entry_count++];
            memset(de, 0, sizeof(*de));
            snprintf(de->name, sizeof(de->name), "Tap to Pick Folder (Extracted / Multi-ADF)...");
            de->is_dir         = true;
            de->android_action = 2;

            qsort(ui->entries, (size_t)ui->entry_count, sizeof(HG_SetupDirEntry), su_cmp_entry);
        }
    }
#endif
}

static void su_pick_default_dir(const HG_Config *cfg, char *out, size_t cap) {
#if defined(HG_PLATFORM_ANDROID)
    if (su_dir_exists("/sdcard/Download")) { snprintf(out, cap, "/sdcard/Download"); return; }
    if (su_dir_exists("/sdcard")) { snprintf(out, cap, "/sdcard"); return; }
#endif
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = getenv("USERPROFILE");
    if (home && home[0]) {
        char dl[560];
        snprintf(dl, sizeof(dl), "%s/Downloads", home);
        if (su_dir_exists(dl)) { snprintf(out, cap, "%s", dl); return; }
        if (su_dir_exists(home)) { snprintf(out, cap, "%s", home); return; }
    }
    if (cfg && cfg->user_data_dir[0] && su_dir_exists(cfg->user_data_dir)) {
        snprintf(out, cap, "%s", cfg->user_data_dir);
        return;
    }
    snprintf(out, cap, ".");
}

void hg_setup_ui_push_log(HG_SetupUI *ui, const HG_Config *cfg, int pct, const char *msg) {
    if (!ui) return;
    if (pct >= 0) {
        if (pct > 100) pct = 100;
        ui->progress_pct = pct;
    }
    if (msg && msg[0]) {
        snprintf(ui->status_msg, sizeof(ui->status_msg), "%s", msg);
        if (ui->log_count > 0 && strcmp(ui->log_lines[ui->log_count - 1], msg) == 0) {
            /* Replace same latest line cleanly */
            snprintf(ui->log_lines[ui->log_count - 1], sizeof(ui->log_lines[0]), "%s", msg);
        } else if (ui->log_count < HG_SETUP_LOG_LINES) {
            snprintf(ui->log_lines[ui->log_count++], sizeof(ui->log_lines[0]), "%s", msg);
        } else {
            for (int i = 0; i + 1 < HG_SETUP_LOG_LINES; i++) {
                memcpy(ui->log_lines[i], ui->log_lines[i + 1], sizeof(ui->log_lines[0]));
            }
            snprintf(ui->log_lines[HG_SETUP_LOG_LINES - 1], sizeof(ui->log_lines[0]), "%s", msg);
        }
    }
    if (ui->pump_cb) {
        uint64_t now = SDL_GetTicks64();
        if (pct <= 0 || pct >= 99 || now < ui->last_pump_ms || (now - ui->last_pump_ms) >= 16ULL) {
            ui->last_pump_ms = now;
            ui->pump_cb(ui, cfg, ui->pump_user);
        }
    }
}

void hg_setup_ui_init(HG_SetupUI *ui, const HG_Config *cfg, bool can_cancel) {
    memset(ui, 0, sizeof(*ui));
    ui->active     = true;
    ui->can_cancel = can_cancel;
    ui->hover_idx  = -1;
    ui->hover_btn  = -1;

    HG_Profile det = HG_PROFILE_AGA_CD32;
    ui->has_valid_assets = (cfg && hg_importer_has_valid_assets(cfg->assets_root, &det));
    su_pick_default_dir(cfg, ui->current_dir, sizeof(ui->current_dir));
    hg_setup_ui_refresh_dir(ui);

    hg_setup_ui_push_log(ui, cfg, 0, "HG Engine ready. No copyrighted game assets are bundled.");
    if (ui->has_valid_assets) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Cached Hired Guns (%s) ready. Launch or import new media.",
                 (det == HG_PROFILE_AGA_CD32) ? "AGA / CD32" : "OCS / ECS");
        ui->progress_pct = 100;
        hg_setup_ui_push_log(ui, cfg, 100, buf);
    } else {
        hg_setup_ui_push_log(ui, cfg, 0,
                             "Select .iso/.bin, WHDLoad .lha/.zip, .adf, or extracted folder.");
    }
}

bool hg_setup_ui_clear_cache(HG_SetupUI *ui, HG_Config *cfg) {
    if (!ui || !cfg || ui->is_busy) return false;
    ui->is_busy = true;
    hg_setup_ui_push_log(ui, cfg, 15, "Erasing imported Hired Guns asset cache...");

    char dst_dir[512];
    hg_importer_get_default_dir(cfg, dst_dir, sizeof(dst_dir));
    hg_importer_clear_assets(dst_dir);
    if (cfg->assets_root[0] && strcmp(cfg->assets_root, dst_dir) != 0) {
        if (strstr(cfg->assets_root, "imported_assets") != NULL) {
            hg_importer_clear_assets(cfg->assets_root);
        }
    }
    if (strcmp(dst_dir, "./imported_assets") != 0 && su_dir_exists("./imported_assets")) {
        hg_importer_clear_assets("./imported_assets");
    }

    snprintf(cfg->assets_root,  sizeof(cfg->assets_root),  "%s", dst_dir);
    snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "%s", dst_dir);
    cfg->profile          = HG_PROFILE_AGA_CD32;
#if defined(HG_PLATFORM_ANDROID)
    hg_android_clear_staging_cache();
#endif
    ui->has_valid_assets  = false;
    ui->cache_erased      = true;
    ui->dirty_reload      = true;
    ui->can_cancel        = false;
    ui->has_import_result = false;
    ui->import_ok         = false;
    ui->is_busy           = false;

    hg_setup_ui_refresh_dir(ui);
    hg_setup_ui_push_log(ui, cfg, 0, "Cache erased & engine tables reset. Select media to import.");
    return true;
}

typedef struct {
    HG_SetupUI      *ui;
    const HG_Config *cfg;
} SU_ProgressCtx;

static int su_map_import_pct(int base_pct, int raw_pct, int cur_pct, bool is_busy) {
    if (raw_pct <= 0 || raw_pct >= 100) return raw_pct;
    int b = (base_pct > 0 && base_pct < 90) ? base_pct : 0;
    int mapped = b + ((100 - b) * raw_pct) / 100;
    if (mapped > 99) mapped = 99;
    if (is_busy && mapped < cur_pct) mapped = cur_pct;
    return mapped;
}

static void su_import_progress_cb(int pct, const char *stage, void *user) {
    SU_ProgressCtx *ctx = (SU_ProgressCtx *)user;
    if (!ctx || !ctx->ui) return;
    int mapped = su_map_import_pct(ctx->ui->progress_base_pct, pct, ctx->ui->progress_pct, ctx->ui->is_busy);
    hg_setup_ui_push_log(ctx->ui, ctx->cfg, mapped, stage);
}

bool hg_setup_ui_import_path(HG_SetupUI *ui, HG_Config *cfg, const char *src_path) {
    if (!ui || !cfg || !src_path || !src_path[0] || ui->is_busy) return false;

    char dst_dir[512];
    hg_importer_get_default_dir(cfg, dst_dir, sizeof(dst_dir));

    ui->progress_base_pct = (ui->is_staging && ui->progress_pct > 5 && ui->progress_pct < 50)
                            ? ui->progress_pct : 0;
    ui->is_staging        = false;
    ui->is_busy           = true;
    ui->has_import_result = false;
    int start_pct         = (ui->progress_base_pct > 5) ? ui->progress_base_pct : 5;
    ui->progress_pct      = start_pct;
    ui->last_pump_ms      = 0;
    {
        const char *bn = strrchr(src_path, '/');
        const char *bs = strrchr(src_path, '\\');
        if (bs && (!bn || bs > bn)) bn = bs;
        char start_msg[192];
        snprintf(start_msg, sizeof(start_msg), "Starting import: %s", bn ? (bn + 1) : src_path);
        hg_setup_ui_push_log(ui, cfg, start_pct, start_msg);
    }

    const char *plist[1] = { src_path };
    HG_ImportResult rep;
    memset(&rep, 0, sizeof(rep));
    SU_ProgressCtx pctx = { ui, cfg };
    bool ok = hg_importer_import_paths(plist, 1, dst_dir, su_import_progress_cb, &pctx, &rep) && rep.success;
    ui->last_report       = rep;
    ui->has_import_result = true;
    ui->import_ok         = ok;
    ui->is_busy           = false;

    if (ok) {
        snprintf(cfg->assets_root,  sizeof(cfg->assets_root),  "%s", dst_dir);
        snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "%s", dst_dir);
        cfg->profile          = rep.detected_profile;
        ui->has_valid_assets  = true;
        ui->dirty_reload      = true;
        ui->cache_erased      = false;
        char ready_msg[192];
        snprintf(ready_msg, sizeof(ready_msg),
                 "READY: %s (%d files, %d maps). Click LAUNCH GAME!",
                 (rep.detected_profile == HG_PROFILE_AGA_CD32) ? "AGA / CD32" : "OCS / ECS",
                 rep.files_imported, rep.maps_count);
        hg_setup_ui_push_log(ui, cfg, 100, ready_msg);
    } else {
        HG_Profile det = HG_PROFILE_AGA_CD32;
        ui->has_valid_assets = hg_importer_has_valid_assets(dst_dir, &det);
        const char *err = rep.status_msg[0] ? rep.status_msg : "No complete Hired Guns dataset found.";
        hg_setup_ui_push_log(ui, cfg, ui->has_valid_assets ? 100 : 0, err);
    }
    return ok;
}

static void su_enter_dir(HG_SetupUI *ui, const char *name) {
    if (strcmp(name, "..") == 0) {
        size_t len = strlen(ui->current_dir);
#if defined(_WIN32)
        if (len <= 3 && ui->current_dir[1] == ':') {
            snprintf(ui->current_dir, sizeof(ui->current_dir), "/");
            hg_setup_ui_refresh_dir(ui);
            return;
        }
#endif
        while (len > 1 && ui->current_dir[len - 1] != '/') len--;
        if (len <= 1) snprintf(ui->current_dir, sizeof(ui->current_dir), "/");
        else {
#if defined(_WIN32)
            if (len == 3 && ui->current_dir[1] == ':') ui->current_dir[3] = '\0';
            else ui->current_dir[len - 1] = '\0';
#else
            ui->current_dir[len - 1] = '\0';
#endif
        }
        hg_setup_ui_refresh_dir(ui);
        return;
    }

    char next[640];
#if defined(_WIN32)
    if (strcmp(ui->current_dir, "/") == 0) snprintf(next, sizeof(next), "%s", name);
    else if (ui->current_dir[strlen(ui->current_dir) - 1] == '/') snprintf(next, sizeof(next), "%s%s", ui->current_dir, name);
    else snprintf(next, sizeof(next), "%s/%s", ui->current_dir, name);
#else
    if (strcmp(ui->current_dir, "/") == 0) snprintf(next, sizeof(next), "/%s", name);
    else snprintf(next, sizeof(next), "%s/%s", ui->current_dir, name);
#endif
    snprintf(ui->current_dir, sizeof(ui->current_dir), "%s", next);
    hg_setup_ui_refresh_dir(ui);
}

static void su_entry_full_path(const HG_SetupUI *ui, int idx, char *out, size_t cap) {
    if (idx < 0 || idx >= ui->entry_count) { out[0] = '\0'; return; }
    const char *nm = ui->entries[idx].name;
    if (strcmp(nm, "..") == 0) { snprintf(out, cap, "%s", ui->current_dir); return; }
    if (strcmp(ui->current_dir, "/") == 0) {
#if defined(_WIN32)
        snprintf(out, cap, "%s", nm);
#else
        snprintf(out, cap, "/%s", nm);
#endif
    } else if (ui->current_dir[strlen(ui->current_dir) - 1] == '/') {
        snprintf(out, cap, "%s%s", ui->current_dir, nm);
    } else {
        snprintf(out, cap, "%s/%s", ui->current_dir, nm);
    }
}

#define SU_LIST_Y0   151
#define SU_ROW_H     19
#define SU_VIS_ROWS  11

static int su_hit_quick_btn(int mx, int my) {
    if (my >= 102 && my < 126) {
#if defined(HG_PLATFORM_ANDROID)
        if (mx >= 24  && mx < 150) return 3; /* Pick File(s)... (SAF) */
        if (mx >= 156 && mx < 284) return 1; /* Pick Folder... (SAF) */
        if (mx >= 290 && mx < 424) return 2; /* App Storage */
        if (mx >= 430 && mx < 616) return 4; /* Erase Data Cache */
#else
        if (mx >= 24  && mx < 108) return 0; /* Home */
        if (mx >= 114 && mx < 222) return 1; /* Downloads */
        if (mx >= 228 && mx < 340) return 2; /* Root/Drives */
        if (mx >= 430 && mx < 616) return 4; /* Erase Imported Cache */
#endif
    }
    if (my >= 370 && my < 404) {
        if (mx >= 24  && mx < 214) return 10; /* Import Current Folder / Pick Folder */
        if (mx >= 224 && mx < 414) return 11; /* Import Selected Item / Pick File(s) */
        if (mx >= 424 && mx < 616) return 12; /* Launch Game / Back */
    }
    return -1;
}

static bool su_activate_entry(HG_SetupUI *ui, HG_Config *cfg, int idx) {
    if (!ui || idx < 0 || idx >= ui->entry_count) return false;
    const HG_SetupDirEntry *en = &ui->entries[idx];
#if defined(HG_PLATFORM_ANDROID)
    if (en->android_action == 1) {
        ui->is_staging = true;
        ui->has_import_result = false;
        hg_setup_ui_push_log(ui, cfg, 2, "Opening Android file picker (SAF)...");
        hg_android_open_document_picker();
        return true;
    }
    if (en->android_action == 2) {
        ui->is_staging = true;
        ui->has_import_result = false;
        hg_setup_ui_push_log(ui, cfg, 2, "Opening Android folder picker (SAF)...");
        hg_android_open_folder_picker();
        return true;
    }
#endif
    if (en->is_dir) {
        su_enter_dir(ui, en->name);
        return true;
    }
    char p[640];
    su_entry_full_path(ui, idx, p, sizeof(p));
    hg_setup_ui_import_path(ui, cfg, p);
    return true;
}

int hg_setup_ui_handle_event(HG_SetupUI *ui, HG_Config *cfg, const SDL_Event *ev, int mx640, int my512) {
    if (!ui || !ev) return HG_SETUP_ACT_NONE;
    if (ui->is_busy) {
        if (ev->type == SDL_DROPFILE && ev->drop.file) SDL_free(ev->drop.file);
        return HG_SETUP_ACT_NONE;
    }

    if (ev->type == SDL_DROPFILE && ev->drop.file) {
        char dropped[512];
        snprintf(dropped, sizeof(dropped), "%s", ev->drop.file);
        SDL_free(ev->drop.file);
        hg_setup_ui_import_path(ui, cfg, dropped);
        return HG_SETUP_ACT_NONE;
    }

    if (ev->type == SDL_MOUSEMOTION) {
        ui->hover_btn = su_hit_quick_btn(mx640, my512);
        if (mx640 >= 24 && mx640 < 616 && my512 >= SU_LIST_Y0 && my512 < SU_LIST_Y0 + SU_VIS_ROWS * SU_ROW_H) {
            int row = (my512 - SU_LIST_Y0) / SU_ROW_H;
            int idx = ui->scroll_top + row;
            ui->hover_idx = (idx < ui->entry_count) ? idx : -1;
        } else {
            ui->hover_idx = -1;
        }
    } else if (ev->type == SDL_MOUSEWHEEL) {
        if (ev->wheel.y < 0 && ui->scroll_top + SU_VIS_ROWS < ui->entry_count) ui->scroll_top++;
        else if (ev->wheel.y > 0 && ui->scroll_top > 0) ui->scroll_top--;
    } else if (ev->type == SDL_MOUSEBUTTONDOWN && ev->button.button == SDL_BUTTON_LEFT) {
        int btn = su_hit_quick_btn(mx640, my512);
        if (btn == 0) {
            const char *h = getenv("HOME");
            if (!h || !h[0]) h = getenv("USERPROFILE");
            if (h && h[0] && su_dir_exists(h)) snprintf(ui->current_dir, sizeof(ui->current_dir), "%s", h);
            hg_setup_ui_refresh_dir(ui);
        } else if (btn == 1) {
#if defined(HG_PLATFORM_ANDROID)
            ui->is_staging = true;
            ui->has_import_result = false;
            hg_setup_ui_push_log(ui, cfg, 2, "Opening Android folder picker (SAF)...");
            hg_android_open_folder_picker();
#else
            const char *h = getenv("HOME");
            if (!h || !h[0]) h = getenv("USERPROFILE");
            if (h && h[0]) {
                char dl[560];
                snprintf(dl, sizeof(dl), "%s/Downloads", h);
                if (su_dir_exists(dl)) snprintf(ui->current_dir, sizeof(ui->current_dir), "%s", dl);
            }
            hg_setup_ui_refresh_dir(ui);
#endif
        } else if (btn == 2) {
#if defined(HG_PLATFORM_ANDROID)
            if (cfg && cfg->user_data_dir[0] && su_dir_exists(cfg->user_data_dir)) {
                snprintf(ui->current_dir, sizeof(ui->current_dir), "%s", cfg->user_data_dir);
            } else {
                snprintf(ui->current_dir, sizeof(ui->current_dir), "%s", su_dir_exists("/sdcard") ? "/sdcard" : "/");
            }
#else
            snprintf(ui->current_dir, sizeof(ui->current_dir), "/");
#endif
            hg_setup_ui_refresh_dir(ui);
        } else if (btn == 3) {
#if defined(HG_PLATFORM_ANDROID)
            ui->is_staging = true;
            ui->has_import_result = false;
            hg_setup_ui_push_log(ui, cfg, 2, "Opening Android file picker (SAF)...");
            hg_android_open_document_picker();
#endif
        } else if (btn == 4) {
            hg_setup_ui_clear_cache(ui, cfg);
        } else if (btn == 10) {
#if defined(HG_PLATFORM_ANDROID)
            if (strncmp(ui->current_dir, "/sdcard", 7) == 0 ||
                strncmp(ui->current_dir, "/storage", 8) == 0) {
                ui->is_staging = true;
                ui->has_import_result = false;
                hg_setup_ui_push_log(ui, cfg, 2, "Opening Android folder picker (SAF)...");
                hg_android_open_folder_picker();
            } else {
                hg_setup_ui_import_path(ui, cfg, ui->current_dir);
            }
#else
            hg_setup_ui_import_path(ui, cfg, ui->current_dir);
#endif
        } else if (btn == 11) {
#if defined(HG_PLATFORM_ANDROID)
            if (ui->selected_idx >= 0 && ui->selected_idx < ui->entry_count &&
                !ui->entries[ui->selected_idx].is_parent && !ui->entries[ui->selected_idx].is_dir &&
                ui->entries[ui->selected_idx].android_action == 0) {
                char p[640];
                su_entry_full_path(ui, ui->selected_idx, p, sizeof(p));
                hg_setup_ui_import_path(ui, cfg, p);
            } else {
                ui->is_staging = true;
                ui->has_import_result = false;
                hg_setup_ui_push_log(ui, cfg, 2, "Opening Android file picker (SAF)...");
                hg_android_open_document_picker();
            }
#else
            if (ui->selected_idx >= 0 && ui->selected_idx < ui->entry_count && !ui->entries[ui->selected_idx].is_parent) {
                char p[640];
                su_entry_full_path(ui, ui->selected_idx, p, sizeof(p));
                hg_setup_ui_import_path(ui, cfg, p);
            } else {
                hg_setup_ui_import_path(ui, cfg, ui->current_dir);
            }
#endif
        } else if (btn == 12) {
            if (ui->has_valid_assets) {
                ui->active = false;
                return HG_SETUP_ACT_LAUNCH;
            } else if (ui->can_cancel) {
                ui->active = false;
                return HG_SETUP_ACT_CANCEL;
            }
        } else if (mx640 >= 24 && mx640 < 616 && my512 >= SU_LIST_Y0 && my512 < SU_LIST_Y0 + SU_VIS_ROWS * SU_ROW_H) {
            int row = (my512 - SU_LIST_Y0) / SU_ROW_H;
            int idx = ui->scroll_top + row;
            if (idx >= 0 && idx < ui->entry_count) {
                if (ui->entries[idx].android_action != 0) {
                    ui->selected_idx = idx;
                    su_activate_entry(ui, cfg, idx);
                } else if (ui->selected_idx == idx) {
                    su_activate_entry(ui, cfg, idx);
                } else {
                    ui->selected_idx = idx;
                }
            }
        }
    } else if (ev->type == SDL_KEYDOWN) {
        SDL_Keycode sym = ev->key.keysym.sym;
        if (sym == SDLK_UP) {
            if (ui->selected_idx > 0) ui->selected_idx--;
            if (ui->selected_idx < ui->scroll_top) ui->scroll_top = ui->selected_idx;
        } else if (sym == SDLK_DOWN) {
            if (ui->selected_idx + 1 < ui->entry_count) ui->selected_idx++;
            if (ui->selected_idx >= ui->scroll_top + SU_VIS_ROWS) ui->scroll_top = ui->selected_idx - SU_VIS_ROWS + 1;
        } else if (sym == SDLK_BACKSPACE) {
            su_enter_dir(ui, "..");
        } else if (sym == SDLK_DELETE) {
            hg_setup_ui_clear_cache(ui, cfg);
        } else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE) {
            su_activate_entry(ui, cfg, ui->selected_idx);
        } else if (sym == SDLK_F5) {
            hg_setup_ui_import_path(ui, cfg, ui->current_dir);
        } else if (sym == SDLK_ESCAPE) {
            if (ui->has_valid_assets) {
                ui->active = false;
                return HG_SETUP_ACT_LAUNCH;
            } else if (ui->can_cancel) {
                ui->active = false;
                return HG_SETUP_ACT_CANCEL;
            }
        }
    } else if (ev->type == SDL_CONTROLLERBUTTONDOWN) {
        uint8_t b = ev->cbutton.button;
        if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) {
            if (ui->selected_idx > 0) ui->selected_idx--;
            if (ui->selected_idx < ui->scroll_top) ui->scroll_top = ui->selected_idx;
        } else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
            if (ui->selected_idx + 1 < ui->entry_count) ui->selected_idx++;
            if (ui->selected_idx >= ui->scroll_top + SU_VIS_ROWS) ui->scroll_top = ui->selected_idx - SU_VIS_ROWS + 1;
        } else if (b == SDL_CONTROLLER_BUTTON_A) {
            su_activate_entry(ui, cfg, ui->selected_idx);
        } else if (b == SDL_CONTROLLER_BUTTON_X) {
            hg_setup_ui_import_path(ui, cfg, ui->current_dir);
        } else if (b == SDL_CONTROLLER_BUTTON_Y && ui->has_valid_assets) {
            ui->active = false;
            return HG_SETUP_ACT_LAUNCH;
        } else if (b == SDL_CONTROLLER_BUTTON_B) {
            su_enter_dir(ui, "..");
        }
    }
    return HG_SETUP_ACT_NONE;
}

static void su_fill_rect(uint32_t *fb, int w, int h, int x0, int y0, int rw, int rh, uint32_t col) {
    for (int y = y0; y < y0 + rh; y++) {
        if (y < 0 || y >= h) continue;
        uint32_t *row = fb + y * w;
        for (int x = x0; x < x0 + rw; x++) {
            if (x >= 0 && x < w) row[x] = col;
        }
    }
}

static void su_draw_frame(uint32_t *fb, int w, int h, int x0, int y0, int rw, int rh,
                          uint32_t fill, uint32_t border_hi, uint32_t border_lo) {
    su_fill_rect(fb, w, h, x0, y0, rw, rh, fill);
    for (int x = x0; x < x0 + rw; x++) {
        if (x < 0 || x >= w) continue;
        if (y0 >= 0 && y0 < h) fb[y0 * w + x] = border_hi;
        if (y0 + rh - 1 >= 0 && y0 + rh - 1 < h) fb[(y0 + rh - 1) * w + x] = border_lo;
    }
    for (int y = y0; y < y0 + rh; y++) {
        if (y < 0 || y >= h) continue;
        if (x0 >= 0 && x0 < w) fb[y * w + x0] = border_hi;
        if (x0 + rw - 1 >= 0 && x0 + rw - 1 < w) fb[y * w + (x0 + rw - 1)] = border_lo;
    }
}

static void su_draw_text_scale(uint32_t *fb, int w, int h, int x0, int y0, const char *s,
                               uint32_t col, int scale, int max_chars) {
    if (!s || scale < 1) return;
    int cx = x0;
    for (int i = 0; s[i] && (max_chars <= 0 || i < max_chars); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c > 126) c = '?';
        const uint8_t *gl = k_hg_font8x8[c - 32];
        for (int r = 0; r < 8; r++) {
            uint8_t bits = gl[r];
            for (int colb = 0; colb < 8; colb++) {
                if ((bits & (0x80U >> colb)) == 0) continue;
                for (int sy = 0; sy < scale; sy++) {
                    int py = y0 + r * scale + sy;
                    if (py < 0 || py >= h) continue;
                    uint32_t *row = fb + py * w;
                    for (int sx = 0; sx < scale; sx++) {
                        int px = cx + colb * scale + sx;
                        if (px >= 0 && px < w) row[px] = col;
                    }
                }
            }
        }
        cx += 8 * scale;
    }
}

static void su_draw_text(uint32_t *fb, int w, int h, int x0, int y0, const char *s, uint32_t col, int max_chars) {
    su_draw_text_scale(fb, w, h, x0, y0, s, col, 1, max_chars);
}

static void su_draw_bg_grid(uint32_t *fb, int w, int h) {
    for (int y = 0; y < h; y++) {
        uint32_t *row = fb + y * w;
        uint32_t grad_r = (uint32_t)(10 + (y * 8) / h);
        uint32_t grad_g = (uint32_t)(16 + (y * 12) / h);
        uint32_t grad_b = (uint32_t)(24 + (y * 16) / h);
        uint32_t bg = 0xFF000000U | (grad_r << 16) | (grad_g << 8) | grad_b;
        for (int x = 0; x < w; x++) {
            bool grid = ((x % 32) == 0 || (y % 32) == 0);
            row[x] = grid ? (bg + 0x00060A0EU) : bg;
        }
    }
}

void hg_setup_ui_render(const HG_SetupUI *ui, const HG_Config *cfg, uint32_t *out_argb_640x512) {
    if (!ui || !out_argb_640x512) return;
    su_draw_bg_grid(out_argb_640x512, 640, 512);

    /* Header Banner */
    su_draw_frame(out_argb_640x512, 640, 512, 16, 10, 608, 44, 0xFF13222EU, 0xFF3CC2B4U, 0xFF1B454DU);
    su_draw_text_scale(out_argb_640x512, 640, 512, 28, 17, "HG ENGINE  v1.0.0", 0xFFF4B844U, 2, 0);
    su_draw_text(out_argb_640x512, 640, 512, 28, 39, "ENGINE PORT FOR HIRED GUNS  |  MEDIA IMPORTER", 0xFF8CCAC6U, 52);

    bool active_import = (ui->is_busy || ui->is_staging);
    const char *badge = active_import ? "IMPORTING..."
                        : (ui->has_valid_assets
                           ? ((cfg && cfg->profile == HG_PROFILE_OCS_ECS) ? "OCS / ECS READY" : "AGA / CD32 READY")
                           : "NO GAME DATA");
    uint32_t badge_bg = active_import ? 0xFF1C3C60U : (ui->has_valid_assets ? 0xFF184A38U : 0xFF5A3416U);
    uint32_t badge_bd = active_import ? 0xFF60C8FFU : (ui->has_valid_assets ? 0xFF4CE09AU : 0xFFF4A838U);
    su_draw_frame(out_argb_640x512, 640, 512, 462, 18, 150, 28, badge_bg, badge_bd, badge_bd);
    su_draw_text(out_argb_640x512, 640, 512, 474, 28, badge, 0xFFFFFFFFU, 18);

    /* Instructions Strip */
    su_draw_frame(out_argb_640x512, 640, 512, 24, 60, 592, 36, 0xFF101922U, 0xFF284858U, 0xFF1A2D38U);
    su_draw_text(out_argb_640x512, 640, 512, 34, 66, "Supported: Hired Guns CD32 .iso/.bin | WHDLoad .lha/.zip | .adf | Folder", 0xFFD8E8F0U, 72);
    su_draw_text(out_argb_640x512, 640, 512, 34, 80, "Auto-Priority: AGA/CD32 wins over OCS/ECS. No Game Assets Bundled.", 0xFF7FAAB8U, 72);

    /* Quick Jump + Cache Clean Row */
#if defined(HG_PLATFORM_ANDROID)
    su_draw_frame(out_argb_640x512, 640, 512, 24,  102, 126, 24, ui->hover_btn == 3 ? 0xFF336870U : 0xFF204A52U, 0xFFF4B844U, 0xFF22505AU);
    su_draw_text(out_argb_640x512, 640, 512, 34,  110, "Pick File(s)", 0xFFFFE090U, 14);
    su_draw_frame(out_argb_640x512, 640, 512, 156, 102, 128, 24, ui->hover_btn == 1 ? 0xFF234B5AU : 0xFF18303EU, 0xFF4CC0B8U, 0xFF1B3A44U);
    su_draw_text(out_argb_640x512, 640, 512, 168, 110, "Pick Folder", 0xFFFFFFFFU, 14);
    su_draw_frame(out_argb_640x512, 640, 512, 290, 102, 134, 24, ui->hover_btn == 2 ? 0xFF234B5AU : 0xFF18303EU, 0xFF4CC0B8U, 0xFF1B3A44U);
    su_draw_text(out_argb_640x512, 640, 512, 312, 110, "App Storage", 0xFFFFFFFFU, 14);
    su_draw_frame(out_argb_640x512, 640, 512, 430, 102, 186, 24, ui->hover_btn == 4 ? 0xFF6A2828U : 0xFF441C1CU, 0xFFFF7868U, 0xFF5A2424U);
    su_draw_text(out_argb_640x512, 640, 512, 459, 110, "Erase Data Cache", 0xFFFFD8D0U, 20);
#else
    su_draw_frame(out_argb_640x512, 640, 512, 24,  102, 84,  24, ui->hover_btn == 0 ? 0xFF234B5AU : 0xFF18303EU, 0xFF4CC0B8U, 0xFF1B3A44U);
    su_draw_text(out_argb_640x512, 640, 512, 50,  110, "Home", 0xFFFFFFFFU, 8);
    su_draw_frame(out_argb_640x512, 640, 512, 114, 102, 108, 24, ui->hover_btn == 1 ? 0xFF234B5AU : 0xFF18303EU, 0xFF4CC0B8U, 0xFF1B3A44U);
    su_draw_text(out_argb_640x512, 640, 512, 132, 110, "Downloads", 0xFFFFFFFFU, 11);
    su_draw_frame(out_argb_640x512, 640, 512, 228, 102, 112, 24, ui->hover_btn == 2 ? 0xFF234B5AU : 0xFF18303EU, 0xFF4CC0B8U, 0xFF1B3A44U);
    su_draw_text(out_argb_640x512, 640, 512, 240, 110, "Root/Drives", 0xFFFFFFFFU, 12);
    su_draw_frame(out_argb_640x512, 640, 512, 430, 102, 186, 24, ui->hover_btn == 4 ? 0xFF6A2828U : 0xFF441C1CU, 0xFFFF7868U, 0xFF5A2424U);
    su_draw_text(out_argb_640x512, 640, 512, 443, 110, "Erase Imported Cache", 0xFFFFD8D0U, 21);
#endif

    /* Path bar */
    su_fill_rect(out_argb_640x512, 640, 512, 24, 131, 592, 14, 0xFF0A1118U);
    char path_lbl[80];
    size_t pl = strlen(ui->current_dir);
    if (pl > 68) snprintf(path_lbl, sizeof(path_lbl), "DIR: ...%s", ui->current_dir + (pl - 64));
    else snprintf(path_lbl, sizeof(path_lbl), "DIR: %s", ui->current_dir);
    su_draw_text(out_argb_640x512, 640, 512, 28, 134, path_lbl, 0xFFAADCD6U, 72);

    /* File Browser Box */
    su_draw_frame(out_argb_640x512, 640, 512, 24, SU_LIST_Y0 - 3, 592, SU_VIS_ROWS * SU_ROW_H + 6, 0xFF0B1117U, 0xFF336674U, 0xFF1D3B46U);
    for (int r = 0; r < SU_VIS_ROWS; r++) {
        int idx = ui->scroll_top + r;
        if (idx >= ui->entry_count) break;
        const HG_SetupDirEntry *en = &ui->entries[idx];
        int ry = SU_LIST_Y0 + r * SU_ROW_H;
        if (idx == ui->selected_idx) {
            su_fill_rect(out_argb_640x512, 640, 512, 27, ry, 586, SU_ROW_H - 1, 0xFF1E4B5AU);
        } else if (idx == ui->hover_idx) {
            su_fill_rect(out_argb_640x512, 640, 512, 27, ry, 586, SU_ROW_H - 1, 0xFF142834U);
        }
        const char *tag = (en->android_action == 1) ? "[FILES]"
                        : ((en->android_action == 2) ? "[FLDR] "
                        : (en->is_dir ? "[DIR]  " : (en->is_media ? "[MEDIA]" : "[FILE] ")));
        uint32_t col = (en->android_action != 0) ? 0xFF6CF0B8U
                     : (en->is_dir ? 0xFF70D8FFU : (en->is_media ? 0xFFF4C048U : 0xFF90A0ACU));
        su_draw_text(out_argb_640x512, 640, 512, 34, ry + 5, tag, col, 8);
        su_draw_text(out_argb_640x512, 640, 512, 106, ry + 5, en->name,
                     (en->android_action != 0) ? 0xFFFFE8A0U : 0xFFECF4F8U, 58);
        if (!en->is_dir && en->android_action == 0) {
            char szbuf[24];
            if (en->size >= 1024ULL * 1024ULL) snprintf(szbuf, sizeof(szbuf), "%llu MB", (unsigned long long)(en->size / (1024ULL * 1024ULL)));
            else snprintf(szbuf, sizeof(szbuf), "%llu KB", (unsigned long long)((en->size + 1023ULL) / 1024ULL));
            su_draw_text(out_argb_640x512, 640, 512, 530, ry + 5, szbuf, 0xFF88A4B0U, 10);
        }
    }

    /* Action Buttons */
    su_draw_frame(out_argb_640x512, 640, 512, 24,  370, 190, 34, ui->hover_btn == 10 ? 0xFF285864U : 0xFF183C46U, 0xFF56D4C4U, 0xFF1D4850U);
#if defined(HG_PLATFORM_ANDROID)
    su_draw_text(out_argb_640x512, 640, 512, 46,  383, "Select Folder...", 0xFFFFFFFFU, 20);
#else
    su_draw_text(out_argb_640x512, 640, 512, 35,  383, "Import Current Folder", 0xFFFFFFFFU, 22);
#endif

    su_draw_frame(out_argb_640x512, 640, 512, 224, 370, 190, 34, ui->hover_btn == 11 ? 0xFF285864U : 0xFF183C46U, 0xFFF4B844U, 0xFF4A3C1EU);
#if defined(HG_PLATFORM_ANDROID)
    su_draw_text(out_argb_640x512, 640, 512, 248, 383, "Select File(s)...", 0xFFFFE8A0U, 20);
#else
    su_draw_text(out_argb_640x512, 640, 512, 239, 383, "Import Selected File", 0xFFFFE8A0U, 21);
#endif

    uint32_t l_bg = ui->has_valid_assets ? (ui->hover_btn == 12 ? 0xFF287850U : 0xFF1C5A3CU) : 0xFF222A32U;
    uint32_t l_bd = ui->has_valid_assets ? 0xFF60F0A0U : 0xFF40505CU;
    su_draw_frame(out_argb_640x512, 640, 512, 424, 370, 192, 34, l_bg, l_bd, l_bd);
    su_draw_text(out_argb_640x512, 640, 512, 466, 383,
                 ui->has_valid_assets ? "LAUNCH GAME >" : (ui->can_cancel ? "< BACK" : "WAITING DATA"),
                 ui->has_valid_assets ? 0xFFFFFFFFU : 0xFF8898A4U, 16);

    /* Live Import Progress Bar & Multi-Line Info Log Panel */
    su_draw_frame(out_argb_640x512, 640, 512, 24, 410, 592, 92, 0xFF0C151DU, 0xFF2B5260U, 0xFF1A323CU);
    su_draw_frame(out_argb_640x512, 640, 512, 34, 416, 516, 12, 0xFF070D12U, 0xFF244654U, 0xFF18303AU);
    int pct = (ui->progress_pct < 0) ? 0 : ((ui->progress_pct > 100) ? 100 : ui->progress_pct);
    if (pct > 0) {
        int fw = (512 * pct) / 100;
        if (fw < 2) fw = 2;
        uint32_t bar_col = (ui->is_busy || ui->is_staging) ? 0xFF3CC8E8U
                         : ((ui->has_import_result && !ui->import_ok) ? 0xFFE86850U : 0xFF48DC90U);
        su_fill_rect(out_argb_640x512, 640, 512, 36, 418, fw, 8, bar_col);
    }
    char pstr[16];
    snprintf(pstr, sizeof(pstr), "%3d%%", pct);
    su_draw_text(out_argb_640x512, 640, 512, 558, 418, pstr, 0xFFD8F0F8U, 6);

    for (int li = 0; li < ui->log_count && li < HG_SETUP_LOG_LINES; li++) {
        bool is_last = (li == ui->log_count - 1);
        uint32_t lcol = is_last ? ((ui->has_import_result && !ui->import_ok) ? 0xFFFF7860U
                                   : ((ui->is_busy || ui->is_staging) ? 0xFF7CE8FFU : 0xFF6CF0B8U))
                                : 0xFF88A8B6U;
        su_draw_text(out_argb_640x512, 640, 512, 34, 433 + li * 13, ui->log_lines[li], lcol, 72);
    }
    su_draw_text(out_argb_640x512, 640, 512, 34, 488, "Keys: Up/Down=Nav | Enter=Open/Import | Del=Erase Cache | Esc=Launch", 0xFF688896U, 72);
}

/* --- Zero-Copyright 1280x720 Play Store Showcase Screenshots --- */
static void sc_blit_640_to_1280x720(const uint32_t *src640x512, uint32_t *dst1280x720) {
    for (int y = 0; y < 720; y++) {
        int sy = (y * 512) / 720;
        const uint32_t *srow = src640x512 + sy * 640;
        uint32_t *drow = dst1280x720 + y * 1280;
        for (int x = 0; x < 1280; x++) {
            drow[x] = srow[x >> 1];
        }
    }
}

static void sc_draw_card(uint32_t *fb, int x, int y, int w, int h, const char *title, const char **lines, int nlines, uint32_t accent) {
    su_draw_frame(fb, 1280, 720, x, y, w, h, 0xFF101A24U, accent, 0xFF1C3542U);
    su_fill_rect(fb, 1280, 720, x + 2, y + 2, w - 4, 38, 0xFF162836U);
    su_draw_text_scale(fb, 1280, 720, x + 16, y + 13, title, accent, 2, 0);
    for (int i = 0; i < nlines; i++) {
        su_draw_text_scale(fb, 1280, 720, x + 18, y + 58 + i * 28, lines[i], 0xFFDCE8F0U, 2, 0);
    }
}

bool hg_setup_render_clean_store_assets(const char *out_dir) {
    if (!out_dir || !out_dir[0]) return false;
    uint32_t *fb = (uint32_t *)malloc(1280U * 720U * sizeof(uint32_t));
    uint32_t *s640 = (uint32_t *)malloc(640U * 512U * sizeof(uint32_t));
    if (!fb || !s640) { free(fb); free(s640); return false; }

    /* 1. Setup Importer UI (clean synthetic listing, zero game assets) */
    {
        HG_SetupUI sui;
        memset(&sui, 0, sizeof(sui));
        HG_Config scfg;
        memset(&scfg, 0, sizeof(scfg));
        scfg.profile = HG_PROFILE_AGA_CD32;
        snprintf(sui.current_dir, sizeof(sui.current_dir), "/Downloads/HiredGunsMedia");
        sui.has_valid_assets = true;
        sui.selected_idx = 1;
        sui.entry_count = 6;
        snprintf(sui.entries[0].name, 128, ".."); sui.entries[0].is_dir = true; sui.entries[0].is_parent = true;
        snprintf(sui.entries[1].name, 128, "HiredGuns_CD32.iso"); sui.entries[1].is_media = true; sui.entries[1].size = 18ULL * 1024 * 1024;
        snprintf(sui.entries[2].name, 128, "HiredGuns_WHDLoad.lha"); sui.entries[2].is_media = true; sui.entries[2].size = 2400ULL * 1024;
        snprintf(sui.entries[3].name, 128, "HiredGuns_Disk1.adf"); sui.entries[3].is_media = true; sui.entries[3].size = 880ULL * 1024;
        snprintf(sui.entries[4].name, 128, "HiredGuns_Disk2.adf"); sui.entries[4].is_media = true; sui.entries[4].size = 880ULL * 1024;
        snprintf(sui.entries[5].name, 128, "User_Extracted_Folder"); sui.entries[5].is_dir = true;
        sui.progress_pct = 100;
        sui.log_count = 3;
        snprintf(sui.log_lines[0], sizeof(sui.log_lines[0]), "Streaming ISO-9660 CD Image: HiredGuns_CD32.iso");
        snprintf(sui.log_lines[1], sizeof(sui.log_lines[1]), "Detected AGA / CD32 Edition (163 files, 41 maps).");
        snprintf(sui.log_lines[2], sizeof(sui.log_lines[2]), "READY: AGA / CD32 Edition imported! Tap LAUNCH GAME.");
        hg_setup_ui_render(&sui, &scfg, s640);
        sc_blit_640_to_1280x720(s640, fb);
        char p[560];
        snprintf(p, sizeof(p), "%s/1_setup_importer.png", out_dir);
        hg_write_png_argb(p, fb, 1280, 720);
    }

    /* 2. Smart Format Auto-Detector & Dual-Edition Architecture */
    {
        su_draw_bg_grid(fb, 1280, 720);
        su_draw_frame(fb, 1280, 720, 32, 24, 1216, 86, 0xFF13222EU, 0xFF3CC2B4U, 0xFF1B454DU);
        su_draw_text_scale(fb, 1280, 720, 54, 42, "HG ENGINE  --  HIRED GUNS ENGINE PORT", 0xFFF4B844U, 3, 0);
        su_draw_text_scale(fb, 1280, 720, 54, 78, "Zero Game Assets Bundled  |  Supply Your Own Original Hired Guns Media", 0xFF8CCAC6U, 2, 0);

        const char *c1[] = { "Reads ISO-9660 (2048 & 2352)", "Extracts HAM8 Worlds & Full SFX", "64-Color Shaded 3D Rendering", "Auto-Wins When Paired w/ OCS" };
        const char *c2[] = { "Reads WHDLoad .LHA & .ADF Disks", "Supports OFS/FFS & RNC1 Streams", "Authentic 32-Color & HAM6 Mode", "100% OCS SFX & Mod Playback" };
        const char *c3[] = { "Android SAF (No Storage Perm.)", "Desktop Drag-and-Drop Support", "Multi-Floppy Folder Merging", "Zero Cloud Upload - 100% Local" };
        const char *c4[] = { "Clean-Room C11 + SDL2 Engine", "6 Multi-Language Runtime Overlays", "Procedural Occlusion & Audio LUTs", "Open-Source MIT Engine Core" };
        sc_draw_card(fb, 32,  136, 592, 260, "AGA / CD32 EDITION (PRIORITIZED)", c1, 4, 0xFF4CE09AU);
        sc_draw_card(fb, 656, 136, 592, 260, "OCS / ECS FLOPPY & WHDLOAD",       c2, 4, 0xFF56D4F4U);
        sc_draw_card(fb, 32,  424, 592, 260, "ZERO-PERMISSION IMPORT FLOWS",    c3, 4, 0xFFF4B844U);
        sc_draw_card(fb, 656, 424, 592, 260, "OPEN-SOURCE PORT ARCHITECTURE",   c4, 4, 0xFFD08CFFU);

        char p[560];
        snprintf(p, sizeof(p), "%s/2_format_autodetect.png", out_dir);
        hg_write_png_argb(p, fb, 1280, 720);
    }

    /* 3. Clean-Room Display, Audio & Multi-Language Options */
    {
        su_draw_bg_grid(fb, 1280, 720);
        su_draw_frame(fb, 1280, 720, 32, 24, 1216, 86, 0xFF13222EU, 0xFF3CC2B4U, 0xFF1B454DU);
        su_draw_text_scale(fb, 1280, 720, 54, 42, "HG ENGINE  --  ENGINE SETTINGS & VIDEO", 0xFFF4B844U, 3, 0);
        su_draw_text_scale(fb, 1280, 720, 54, 78, "Custom Clean-Room Configuration, Video Scaler & Audio Mixer", 0xFF8CCAC6U, 2, 0);

        const char *opts[] = {
            "SFX Mixer Volume         [==========] 100%",
            "OctaMED Music Volume     [========  ]  80%",
            "Aspect Ratio Mode        < Full Window >",
            "Large Viewport Split     < ON (1 | 2;3;4) >",
            "Active Interface Lang    < English / 6 Langs >",
            "Active Data Profile      AGA / CD32 (Auto)",
            "Game Data Manager        Import / Replace Media...",
            "Quick Save / Load        5 Local + MP Save Slots"
        };
        sc_draw_card(fb, 64, 136, 1152, 540, "DISPLAY, AUDIO & ENGINE OPTIONS", opts, 8, 0xFF56D4C4U);

        char p[560];
        snprintf(p, sizeof(p), "%s/3_display_audio_options.png", out_dir);
        hg_write_png_argb(p, fb, 1280, 720);
    }

    /* 4. 4-Player Co-Op Controls & Online LAN Multiplayer */
    {
        su_draw_bg_grid(fb, 1280, 720);
        su_draw_frame(fb, 1280, 720, 32, 24, 1216, 86, 0xFF13222EU, 0xFFF4B844U, 0xFF4A3C1EU);
        su_draw_text_scale(fb, 1280, 720, 54, 42, "HG ENGINE  --  4P CONTROLS & LAN MULTIPLAYER", 0xFFF4B844U, 3, 0);
        su_draw_text_scale(fb, 1280, 720, 54, 78, "Simultaneous 4-Player Local Split-Screen + Cross-Platform UDP Netplay", 0xFF8CCAC6U, 2, 0);

        const char *pctrl[] = {
            "P1 : Touch / Mouse + WASD Keys",
            "P2 : Gamepad 1 (Dual Analog)",
            "P3 : Gamepad 2 (Plug & Play)",
            "P4 : Dedicated Keyboard Bindings",
            "SFX: Hardware Gamepad Rumble"
        };
        const char *netl[] = {
            "Host Server : UDP 19930 (LAN)",
            "Client Sync : Interpolated UDP",
            "Squad Roles : 1-4P Slot Sharing",
            "Cross-Play  : Linux/Win/Mac/And",
            "Privacy     : Direct P2P Only"
        };
        sc_draw_card(fb, 32,  140, 592, 536, "PER-PLAYER INPUT MATRIX", pctrl, 5, 0xFF4CE09AU);
        sc_draw_card(fb, 656, 140, 592, 536, "ONLINE / LAN CO-OP LOBBY", netl, 5, 0xFFF4B844U);

        char p[560];
        snprintf(p, sizeof(p), "%s/4_controls_netplay.png", out_dir);
        hg_write_png_argb(p, fb, 1280, 720);
    }

    free(s640);
    free(fb);
    return true;
}
