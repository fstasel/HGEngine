#include "hg_importer.h"
#include "hg_archive.h"
#include "hg_decompress.h"
#include "hg_tables.h"
#include "hg_turkish_pack.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int imp_tolower(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (c + 32) : c;
}
static int imp_isdigit(unsigned char c) {
    return (c >= '0' && c <= '9');
}
#ifdef _WIN32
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
} HG_IMP_WIN32_FIND_DATAA;
extern void    *FindFirstFileA(const char *lpFileName, HG_IMP_WIN32_FIND_DATAA *lpFindFileData);
extern int      FindNextFileA(void *hFindFile, HG_IMP_WIN32_FIND_DATAA *lpFindFileData);
extern int      FindClose(void *hFindFile);
extern uint32_t GetFileAttributesA(const char *lpFileName);
extern int      CreateDirectoryA(const char *lpPathName, void *lpSecurityAttributes);
extern int      RemoveDirectoryA(const char *lpPathName);
#define hg_mkdir(p) CreateDirectoryA((p), NULL)
#define hg_rmdir(p) RemoveDirectoryA(p)
#define HG_IMP_INVALID_HANDLE ((void *)(intptr_t)-1)
#elif defined(HG_PLATFORM_MACOS)
#include "hg_mac_fs.h"
#define hg_mkdir(p) hg_mac_mkdir(p)
#define hg_rmdir(p) hg_mac_rmdir(p)
#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#define hg_mkdir(p) mkdir((p), 0755)
#define hg_rmdir(p) rmdir(p)
#endif

static int imp_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = imp_tolower((unsigned char)*a++);
        int cb = imp_tolower((unsigned char)*b++);
        if (ca != cb) return ca - cb;
    }
    return imp_tolower((unsigned char)*a) - imp_tolower((unsigned char)*b);
}

static bool imp_ends_with_ci(const char *s, const char *suf) {
    if (!s || !suf) return false;
    size_t ls = strlen(s), lsf = strlen(suf);
    if (ls < lsf) return false;
    return imp_strcasecmp(s + ls - lsf, suf) == 0;
}

static bool imp_file_exists(const char *p) {
    if (!p || !p[0]) return false;
#ifdef _WIN32
    uint32_t a = GetFileAttributesA(p);
    return (a != 0xFFFFFFFFU) && ((a & 0x10U) == 0);
#elif defined(HG_PLATFORM_MACOS)
    int is_reg = 0;
    return hg_mac_stat_info(p, NULL, &is_reg, NULL) == 0 && is_reg;
#else
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
#endif
}

static size_t imp_file_size(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    size_t sz = 0;
    if (fseek(f, 0, SEEK_END) == 0) {
        long t = ftell(f);
        if (t > 0) sz = (size_t)t;
    }
    fclose(f);
    return sz;
}

static bool imp_dir_exists(const char *p) {
    if (!p || !p[0]) return false;
#ifdef _WIN32
    uint32_t a = GetFileAttributesA(p);
    return (a != 0xFFFFFFFFU) && ((a & 0x10U) != 0);
#elif defined(HG_PLATFORM_MACOS)
    int is_dir = 0;
    return hg_mac_stat_info(p, &is_dir, NULL, NULL) == 0 && is_dir;
#else
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static void imp_mkdir_p(const char *dir) {
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char c = *p;
            *p = '\0';
            if (!imp_dir_exists(tmp)) hg_mkdir(tmp);
            *p = c;
        }
    }
    if (!imp_dir_exists(tmp)) hg_mkdir(tmp);
}

static void imp_rm_rf_contents(const char *dir) {
#ifdef _WIN32
    char pat[640];
    snprintf(pat, sizeof(pat), "%s/*", dir);
    HG_IMP_WIN32_FIND_DATAA wfd;
    void *hf = FindFirstFileA(pat, &wfd);
    if (hf == HG_IMP_INVALID_HANDLE) return;
    do {
        if (strcmp(wfd.cFileName, ".") == 0 || strcmp(wfd.cFileName, "..") == 0) continue;
        char sub[640];
        snprintf(sub, sizeof(sub), "%s/%s", dir, wfd.cFileName);
        if (wfd.dwFileAttributes & 0x10U) {
            imp_rm_rf_contents(sub);
            hg_rmdir(sub);
        } else {
            remove(sub);
        }
    } while (FindNextFileA(hf, &wfd));
    FindClose(hf);
#elif defined(HG_PLATFORM_MACOS)
    void *d = hg_mac_opendir(dir);
    if (!d) return;
    const char *ename;
    while ((ename = hg_mac_readdir_name(d)) != NULL) {
        if (strcmp(ename, ".") == 0 || strcmp(ename, "..") == 0) continue;
        char sub[640];
        snprintf(sub, sizeof(sub), "%s/%s", dir, ename);
        if (imp_dir_exists(sub)) {
            imp_rm_rf_contents(sub);
            hg_rmdir(sub);
        } else {
            remove(sub);
        }
    }
    hg_mac_closedir(d);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char sub[640];
        snprintf(sub, sizeof(sub), "%s/%s", dir, ent->d_name);
        if (imp_dir_exists(sub)) {
            imp_rm_rf_contents(sub);
            hg_rmdir(sub);
        } else {
            chmod(sub, 0666);
            remove(sub);
        }
    }
    closedir(d);
#endif
}

void hg_importer_get_default_dir(const HG_Config *cfg, char *out_dir, size_t out_cap) {
    if (cfg && cfg->user_data_dir[0]) {
        snprintf(out_dir, out_cap, "%s/imported_assets", cfg->user_data_dir);
    } else {
        snprintf(out_dir, out_cap, "./imported_assets");
    }
}

/* Map raw archive relative paths cleanly into canonical engine folder names */
static bool canonicalize_rel_path(const char *raw_path, char *out_rel, size_t out_cap) {
    if (!raw_path || !raw_path[0]) return false;
    char norm[512];
    snprintf(norm, sizeof(norm), "%s", raw_path);
    for (char *p = norm; *p; p++) {
        if (*p == '\\') *p = '/';
    }

    const char *base = strrchr(norm, '/');
    base = base ? (base + 1) : norm;
    if (!base[0]) return false;
    if (imp_ends_with_ci(base, ".info")) return false;

    /* Skip workbench/system files not needed by the engine */
    if (imp_strcasecmp(base, "Hired Guns") == 0 ||
        imp_strcasecmp(base, "Hired Guns (Mouse)") == 0 ||
        imp_strcasecmp(base, "HiredGuns") == 0) {
        snprintf(out_rel, out_cap, "Hired Guns");
        return true;
    }

    static const char * const k_canon_dirs[12] = {
        "Atmos", "ChSelect", "CharactersGfx", "Front", "Game", "Intro",
        "Languages", "Maps", "MonstersGfx", "Static", "Styles", "World"
    };

    /* Split norm into tokens and search from the right for one of the 12 canonical directories */
    char copy[512];
    snprintf(copy, sizeof(copy), "%s", norm);
    const char *segs[32];
    int nseg = 0;
    for (char *p = copy; *p && nseg < 32; ) {
        while (*p == '/') p++;
        if (!*p) break;
        segs[nseg++] = p;
        while (*p && *p != '/') p++;
        if (*p == '/') { *p = '\0'; p++; }
    }
    if (nseg >= 2) {
        /* Match immediate parent folder only so ancestor names like "HiredGuns/game/Characters/Adele"
         * do not falsely map to "Game/Adele". */
        for (int d = 0; d < 12; d++) {
            if (imp_strcasecmp(segs[nseg - 2], k_canon_dirs[d]) == 0) {
                char canon_file[256];
                snprintf(canon_file, sizeof(canon_file), "%s", segs[nseg - 1]);
                snprintf(out_rel, out_cap, "%s/%s", k_canon_dirs[d], canon_file);
                return true;
            }
        }
    }

    /* Floppy / root-flat fallback: infer canonical folder from filename */
    if (imp_ends_with_ci(base, ".map") && strlen(base) == 6 && imp_isdigit((unsigned char)base[0]) && imp_isdigit((unsigned char)base[1])) {
        snprintf(out_rel, out_cap, "Maps/%s", base);
        return true;
    }
    if (imp_ends_with_ci(base, ".sfx")) {
        snprintf(out_rel, out_cap, "Atmos/%s", base);
        return true;
    }
    if (imp_ends_with_ci(base, ".ilbm") || imp_strcasecmp(base, "Intro.mod") == 0) {
        snprintf(out_rel, out_cap, "Intro/%s", base);
        return true;
    }
    if (strncmp(base, "Phrasebook.", 11) == 0 || strncmp(base, "phrasebook.", 11) == 0) {
        snprintf(out_rel, out_cap, "Languages/%s", base);
        return true;
    }
    if (strncmp(base, "Style", 5) == 0 || strncmp(base, "style", 5) == 0) {
        if (imp_ends_with_ci(base, ".gfx")) {
            snprintf(out_rel, out_cap, "Styles/%s", base);
            return true;
        }
    }
    if (strncmp(base, "Monster", 7) == 0 || strncmp(base, "monster", 7) == 0) {
        if (imp_ends_with_ci(base, ".gfx")) {
            snprintf(out_rel, out_cap, "MonstersGfx/%s", base);
            return true;
        }
    }
    static const char * const k_chars_names[12] = {
        "Clavius.gfx", "Cheule.gfx", "CIM.gfx", "Desverger.gfx", "Adele.gfx", "Miyriel.gfx",
        "Rorian.gfx", "Jenillee.gfx", "Kiurcher.gfx", "Bonden.gfx", "Katrina.gfx", "CIM-Lite.gfx"
    };
    for (int i = 0; i < 12; i++) {
        if (imp_strcasecmp(base, k_chars_names[i]) == 0) {
            snprintf(out_rel, out_cap, "CharactersGfx/%s", k_chars_names[i]);
            return true;
        }
    }
    if (imp_strcasecmp(base, "ChSelect.dat") == 0 || imp_strcasecmp(base, "Characters.dat") == 0) {
        snprintf(out_rel, out_cap, "ChSelect/%s", base);
        return true;
    }
    if (imp_strcasecmp(base, "Front.dat") == 0 || imp_strcasecmp(base, "Fill.dat") == 0 ||
        imp_strcasecmp(base, "Mesg.dat") == 0 || imp_strcasecmp(base, "SmallMesg.dat") == 0 ||
        imp_strcasecmp(base, "Death.dat") == 0 || imp_strcasecmp(base, "Outro.dat") == 0 ||
        imp_strcasecmp(base, "Intro.dat") == 0 ||
        strncmp(base, "Outro.", 6) == 0 || strncmp(base, "outro.", 6) == 0) {
        snprintf(out_rel, out_cap, "Front/%s", base);
        return true;
    }
    if (imp_strcasecmp(base, "World.dat") == 0 || imp_strcasecmp(base, "Map.pic") == 0 ||
        imp_strcasecmp(base, "Locations.dat") == 0 || imp_strcasecmp(base, "WorldForeign.dat") == 0) {
        snprintf(out_rel, out_cap, "World/%s", base);
        return true;
    }
    if (imp_strcasecmp(base, "Static.dat") == 0 || imp_strcasecmp(base, "World.pic") == 0 ||
        ((strncmp(base, "Static", 6) == 0 || strncmp(base, "static", 6) == 0) &&
         (imp_ends_with_ci(base, ".pic") || imp_ends_with_ci(base, ".mod")))) {
        snprintf(out_rel, out_cap, "Static/%s", base);
        return true;
    }
    if (imp_strcasecmp(base, "Game.cpr") == 0 || imp_strcasecmp(base, "Game3.cpr") == 0 ||
        imp_strcasecmp(base, "GameChip.dat") == 0 || imp_strcasecmp(base, "GameFast.dat") == 0 ||
        imp_strcasecmp(base, "ExtraSfx.dat") == 0 || imp_strcasecmp(base, "Misc.gfx") == 0 ||
        imp_strcasecmp(base, "Items.gfx") == 0 || imp_strcasecmp(base, "Foreign.font") == 0 ||
        strncmp(base, "Items.", 6) == 0 || strncmp(base, "items.", 6) == 0 ||
        strncmp(base, "Messages.", 9) == 0 || strncmp(base, "messages.", 9) == 0) {
        snprintf(out_rel, out_cap, "Game/%s", base);
        return true;
    }
    return false;
}

/* Fix uppercase ISO-9660 names like MAPS/01.MAP -> Maps/01.map or CHARS/CLAVIUS.GFX -> CharactersGfx/Clavius.gfx */
static void normalize_canonical_filename(char *rel) {
    char *slash = strchr(rel, '/');
    if (!slash) return;
    char *fn = slash + 1;
    static const char * const k_exact[] = {
        "Atmos00.sfx","Atmos01.sfx","Atmos02.sfx","Atmos03.sfx","Atmos04.sfx","Atmos05.sfx","Atmos06.sfx","Atmos07.sfx","Water.sfx",
        "ChSelect.dat","Characters.dat",
        "Clavius.gfx","Cheule.gfx","CIM.gfx","Desverger.gfx","Adele.gfx","Miyriel.gfx",
        "Rorian.gfx","Jenillee.gfx","Kiurcher.gfx","Bonden.gfx","Katrina.gfx","CIM-Lite.gfx",
        "Front.dat","Fill.dat","Mesg.dat","SmallMesg.dat","Death.dat","Outro.dat","Intro.dat",
        "Outro.fre","Outro.ger","Outro.ita","Outro.spa",
        "Game.cpr","Game3.cpr","GameChip.dat","GameFast.dat","ExtraSfx.dat","Misc.gfx","Items.gfx","Foreign.font",
        "Items.fre","Items.ger","Items.ita","Items.spa",
        "Messages.fre","Messages.ger","Messages.ita","Messages.spa",
        "1.ilbm","3.ilbm","4.ilbm","5.ilbm","6.ilbm","7.ilbm","7_2.ilbm","8.ilbm","9.ilbm",
        "10.ilbm","10_2.ilbm","10_3.ilbm","11.ilbm","12.ilbm","12_2.ilbm","12text.ilbm",
        "DMA.ilbm","Psygnosis.ilbm","Scott.ilbm","Title.ilbm","Intro.mod",
        "Phrasebook.eng","Phrasebook.fre","Phrasebook.ger","Phrasebook.ita","Phrasebook.spa",
        "Static.dat","World.pic",
        "Static01.pic","Static02.pic","Static03.pic","Static04.pic","Static05.pic","Static07.pic",
        "Static08.pic","Static09.pic","Static10.pic","Static11.pic","Static12.pic","Static13.pic","Static14.pic",
        "Static01.mod","Static02.mod","Static03.mod","Static04.mod","Static05.mod",
        "Style00.gfx","Style01.gfx","Style02.gfx","Style03.gfx","Style04.gfx",
        "World.dat","Map.pic","Locations.dat","WorldForeign.dat"
    };
    for (size_t i = 0; i < sizeof(k_exact) / sizeof(k_exact[0]); i++) {
        if (imp_strcasecmp(fn, k_exact[i]) == 0) {
            strcpy(fn, k_exact[i]);
            return;
        }
    }
    if (strncmp(rel, "Maps/", 5) == 0) {
        for (char *p = fn; *p; p++) *p = (char)imp_tolower((unsigned char)*p);
    } else if (strncmp(rel, "MonstersGfx/", 12) == 0 && strlen(fn) >= 13) {
        /* MonsterXX.gfx */
        fn[0] = 'M';
        for (int i = 1; i < 7; i++) fn[i] = (char)imp_tolower((unsigned char)fn[i]);
        for (char *p = fn + 7; *p; p++) *p = (char)imp_tolower((unsigned char)*p);
    }
}

typedef enum {
    ED_TAG_COMMON = 0,
    ED_TAG_OCS    = 1,
    ED_TAG_AGA    = 2
} EditionTag;

typedef struct {
    char       rel[128];
    uint8_t   *data;
    size_t     size;
    EditionTag tag;
} ImportedFile;

typedef struct {
    ImportedFile *files;
    int           count;
    int           cap;
    bool          saw_aga;
    bool          saw_ocs;
    bool          saw_adf_only;
    int           sources_scanned;
    HG_ImportProgressCb cb;
    void               *cb_user;
} ImportCollector;

static EditionTag classify_file_edition(const char *rel, size_t unp_sz) {
    if (imp_strcasecmp(rel, "Styles/Style00.gfx") == 0) {
        if (unp_sz >= 243000) return ED_TAG_AGA;
        if (unp_sz >= 230000) return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "Game/Game.cpr") == 0) {
        if (unp_sz >= 6000) return ED_TAG_AGA;
        if (unp_sz >= 4000) return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "World/World.dat") == 0) {
        if (unp_sz < 200000) return ED_TAG_AGA;
        return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "Front/Front.dat") == 0) {
        if (unp_sz == 201556) return ED_TAG_AGA;
        if (unp_sz >= 210000) return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "ChSelect/ChSelect.dat") == 0) {
        if (unp_sz >= 350000) return ED_TAG_AGA;
        if (unp_sz >= 200000) return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "Static/Static.dat") == 0) {
        if (unp_sz >= 55000) return ED_TAG_AGA;
        if (unp_sz >= 20000) return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "Front/Fill.dat") == 0 ||
               imp_strcasecmp(rel, "World/Map.pic") == 0 ||
               imp_strcasecmp(rel, "Static/World.pic") == 0 ||
               strncmp(rel, "Intro/", 6) == 0) {
        return ED_TAG_AGA;
    } else if (imp_strcasecmp(rel, "Front/Intro.dat") == 0 ||
               imp_strcasecmp(rel, "Game/Game3.cpr") == 0) {
        return ED_TAG_OCS;
    } else if (imp_strcasecmp(rel, "Game/ExtraSfx.dat") == 0) {
        if (unp_sz >= 500000) return ED_TAG_AGA;
        if (unp_sz >= 380000) return ED_TAG_OCS;
    }
    return ED_TAG_COMMON;
}

static void collector_add(ImportCollector *col, const char *rel, const uint8_t *raw, size_t raw_sz, EditionTag batch_hint) {
    /* Transparently unpack RNC1 on import so disk cache is fast, uniform, and Turkish-patchable */
    uint8_t *payload = NULL;
    size_t pay_sz = 0;
    if (hg_is_rnc1(raw, raw_sz)) {
        uint32_t usz = hg_rnc1_unpacked_size(raw, raw_sz);
        if (usz > 0 && usz <= 16U * 1024U * 1024U) {
            payload = (uint8_t *)malloc(usz + 16);
            if (payload) {
                memset(payload, 0, usz + 16);
                if (hg_rnc1_unpack(raw, raw_sz, payload, usz) == (int32_t)usz) {
                    pay_sz = usz;
                } else {
                    free(payload);
                    payload = NULL;
                }
            }
        }
    }
    if (!payload) {
        payload = (uint8_t *)malloc(raw_sz + 1);
        if (!payload) return;
        memcpy(payload, raw, raw_sz);
        payload[raw_sz] = 0;
        pay_sz = raw_sz;
    }

    EditionTag ftag = classify_file_edition(rel, pay_sz);
    if (ftag == ED_TAG_COMMON) ftag = batch_hint;
    if (ftag == ED_TAG_AGA) col->saw_aga = true;
    else if (ftag == ED_TAG_OCS) col->saw_ocs = true;

    for (int i = 0; i < col->count; i++) {
        if (imp_strcasecmp(col->files[i].rel, rel) == 0) {
            /* Keep AGA over OCS/Common; for equal edition tag (e.g. multi-disk Foreign.font), keep larger payload */
            if (col->files[i].tag == ED_TAG_AGA && ftag != ED_TAG_AGA) {
                free(payload);
                return;
            }
            if (col->files[i].tag == ftag && pay_sz <= col->files[i].size) {
                free(payload);
                return;
            }
            free(col->files[i].data);
            col->files[i].data = payload;
            col->files[i].size = pay_sz;
            col->files[i].tag  = ftag;
            return;
        }
    }

    if (col->count >= col->cap) {
        int ncap = (col->cap > 0) ? col->cap * 2 : 256;
        ImportedFile *nf = (ImportedFile *)realloc(col->files, (size_t)ncap * sizeof(ImportedFile));
        if (!nf) { free(payload); return; }
        col->files = nf;
        col->cap = ncap;
    }
    ImportedFile *dst = &col->files[col->count++];
    snprintf(dst->rel, sizeof(dst->rel), "%s", rel);
    dst->data = payload;
    dst->size = pay_sz;
    dst->tag  = ftag;
}

typedef struct {
    ImportCollector *col;
    EditionTag       batch_hint;
    bool             found_any_aga;
    bool             found_any_ocs;
    int              count;
} WalkCtx;

static void scan_buffer_or_nested(ImportCollector *col, const char *name_hint,
                                  const uint8_t *data, size_t size, int depth);

#ifdef _WIN32
extern int     _fseeki64(FILE *stream, int64_t offset, int origin);
extern int64_t _ftelli64(FILE *stream);
static int imp_fseek64(FILE *f, int64_t off, int whence) { return _fseeki64(f, off, whence); }
static int64_t imp_ftell64(FILE *f) { return _ftelli64(f); }
#else
static int imp_fseek64(FILE *f, int64_t off, int whence) { return fseek(f, (long)off, whence); }
static int64_t imp_ftell64(FILE *f) { return (int64_t)ftell(f); }
#endif

static const char *imp_basename(const char *path) {
    if (!path) return "";
    const char *s = strrchr(path, '/');
    const char *b = strrchr(path, '\\');
    if (b && (!s || b > s)) s = b;
    return s ? (s + 1) : path;
}

static bool archive_entry_cb(const char *rel_path, const uint8_t *data, size_t size, void *user) {
    WalkCtx *ctx = (WalkCtx *)user;
    /* Check if this entry inside a ZIP is a nested .iso/.lha/.adf */
    if (size >= 32 && (imp_ends_with_ci(rel_path, ".iso") || imp_ends_with_ci(rel_path, ".lha") ||
                       imp_ends_with_ci(rel_path, ".lzh") || imp_ends_with_ci(rel_path, ".adf"))) {
        HG_ArchiveType nt = hg_archive_detect(data, size, rel_path);
        if (nt != HG_ARC_UNKNOWN) {
            if (ctx->col->cb) {
                char msg[200];
                snprintf(msg, sizeof(msg), "Opening nested %s: %s", hg_archive_type_name(nt), imp_basename(rel_path));
                ctx->col->cb(22, msg, ctx->col->cb_user);
            }
            scan_buffer_or_nested(ctx->col, rel_path, data, size, 1);
            return true;
        }
    }
    char canon[160];
    if (ctx->batch_hint == ED_TAG_COMMON) ctx->col->saw_adf_only = false;
    if (!canonicalize_rel_path(rel_path, canon, sizeof(canon))) return true;
    normalize_canonical_filename(canon);
    EditionTag et = classify_file_edition(canon, hg_is_rnc1(data, size) ? hg_rnc1_unpacked_size(data, size) : size);
    if (et == ED_TAG_AGA) ctx->found_any_aga = true;
    else if (et == ED_TAG_OCS) ctx->found_any_ocs = true;
    collector_add(ctx->col, canon, data, size, ctx->batch_hint);
    ctx->count++;
    if (ctx->col->cb && (ctx->count == 1 || (ctx->count % 3) == 0)) {
        int pct = 25 + (ctx->col->count * 33) / 180;
        if (pct > 58) pct = 58;
        char msg[200];
        snprintf(msg, sizeof(msg), "Unpacking & indexing %s (%d files)...", canon, ctx->col->count);
        ctx->col->cb(pct, msg, ctx->col->cb_user);
    }
    return true;
}

static void scan_buffer_or_nested(ImportCollector *col, const char *name_hint,
                                  const uint8_t *data, size_t size, int depth) {
    if (depth > 2) return;
    HG_ArchiveType t = hg_archive_detect(data, size, name_hint);
    if (t == HG_ARC_UNKNOWN) return;
    col->sources_scanned++;
    if (t != HG_ARC_ADF && t != HG_ARC_ZIP) col->saw_adf_only = false;
    WalkCtx ctx = {
        col,
        (t == HG_ARC_ISO) ? ED_TAG_AGA : ((t == HG_ARC_LHA || t == HG_ARC_ADF) ? ED_TAG_OCS : ED_TAG_COMMON),
        false, false, 0
    };
    hg_archive_walk_buffer(t, data, size, archive_entry_cb, &ctx);
    /* Tag previously batch-neutral files if this archive proved to be AGA or OCS */
    if (ctx.found_any_aga && !ctx.found_any_ocs) col->saw_aga = true;
    else if (ctx.found_any_ocs && !ctx.found_any_aga) col->saw_ocs = true;
}

static void scan_filesystem_path(ImportCollector *col, const char *path, int depth) {
    if (!path || depth > 5) return;
    if (imp_dir_exists(path)) {
        if (depth == 0 && col->cb) {
            char msg[200];
            snprintf(msg, sizeof(msg), "Scanning folder: %s", imp_basename(path));
            col->cb(12, msg, col->cb_user);
        }
#ifdef _WIN32
        char pat[640];
        snprintf(pat, sizeof(pat), "%s/*", path);
        HG_IMP_WIN32_FIND_DATAA wfd;
        void *hf = FindFirstFileA(pat, &wfd);
        if (hf == HG_IMP_INVALID_HANDLE) return;
        do {
            if (strcmp(wfd.cFileName, ".") == 0 || strcmp(wfd.cFileName, "..") == 0) continue;
            char sub[640];
            snprintf(sub, sizeof(sub), "%s/%s", path, wfd.cFileName);
            scan_filesystem_path(col, sub, depth + 1);
        } while (FindNextFileA(hf, &wfd));
        FindClose(hf);
#elif defined(HG_PLATFORM_MACOS)
        void *d = hg_mac_opendir(path);
        if (!d) return;
        const char *ename;
        while ((ename = hg_mac_readdir_name(d)) != NULL) {
            if (strcmp(ename, ".") == 0 || strcmp(ename, "..") == 0) continue;
            char sub[640];
            snprintf(sub, sizeof(sub), "%s/%s", path, ename);
            scan_filesystem_path(col, sub, depth + 1);
        }
        hg_mac_closedir(d);
#else
        DIR *d = opendir(path);
        if (!d) return;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char sub[640];
            snprintf(sub, sizeof(sub), "%s/%s", path, ent->d_name);
            scan_filesystem_path(col, sub, depth + 1);
        }
        closedir(d);
#endif
        return;
    }
    if (!imp_file_exists(path)) return;

    /* Stream ISO-9660 / CD32 .iso & .bin directly from FILE* (no RAM size limit) */
    if (hg_archive_is_iso_file(path)) {
        if (col->cb) {
            char msg[200];
            snprintf(msg, sizeof(msg), "Streaming ISO-9660 CD Image: %s", imp_basename(path));
            col->cb(16, msg, col->cb_user);
        }
        col->sources_scanned++;
        col->saw_adf_only = false;
        WalkCtx ctx = { col, ED_TAG_AGA, false, false, 0 };
        hg_archive_walk_iso_file(path, archive_entry_cb, &ctx);
        if (ctx.found_any_aga || ctx.count > 0) col->saw_aga = true;
        return;
    }

    /* Check non-ISO archive (ZIP / LHA / ADF) or loose canonical asset file */
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (imp_fseek64(f, 0, SEEK_END) != 0) { fclose(f); return; }
    int64_t sz = imp_ftell64(f);
    if (sz <= 0 || sz > 512LL * 1024LL * 1024LL) { fclose(f); return; }
    if (imp_fseek64(f, 0, SEEK_SET) != 0) { fclose(f); return; }

    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return; }

    size_t total = (size_t)sz;
    size_t rd = 0;
    const size_t chunk = 2U * 1024U * 1024U;
    while (rd < total) {
        size_t want = total - rd;
        if (want > chunk) want = chunk;
        size_t got = fread(buf + rd, 1, want, f);
        if (got == 0) break;
        rd += got;
        if (col->cb && total > chunk) {
            int pct = 12 + (int)((rd * 10U) / total);
            char msg[200];
            snprintf(msg, sizeof(msg), "Reading %s (%llu / %llu MB)...",
                     imp_basename(path),
                     (unsigned long long)(rd / (1024ULL * 1024ULL)),
                     (unsigned long long)((total + 1024ULL * 1024ULL - 1ULL) / (1024ULL * 1024ULL)));
            col->cb(pct, msg, col->cb_user);
        }
    }
    fclose(f);
    if (rd != total) { free(buf); return; }

    HG_ArchiveType at = hg_archive_detect(buf, rd, path);
    if (at != HG_ARC_UNKNOWN) {
        if (col->cb) {
            char msg[200];
            snprintf(msg, sizeof(msg), "Detected %s: %s", hg_archive_type_name(at), imp_basename(path));
            col->cb(24, msg, col->cb_user);
        }
        scan_buffer_or_nested(col, path, buf, rd, 0);
    } else {
        char canon[160];
        if (canonicalize_rel_path(path, canon, sizeof(canon))) {
            normalize_canonical_filename(canon);
            col->saw_adf_only = false;
            collector_add(col, canon, buf, rd, ED_TAG_COMMON);
            if (col->cb && (col->count == 1 || (col->count % 4) == 0)) {
                int lpct = 14 + (col->count * 42) / 180;
                if (lpct > 56) lpct = 56;
                char msg[200];
                snprintf(msg, sizeof(msg), "Scanning %s (%d files)...", canon, col->count);
                col->cb(lpct, msg, col->cb_user);
            }
        }
    }
    free(buf);
}

static bool has_core_files_on_disk(const char *dir, HG_Profile *out_prof) {
    static const char * const k_req[] = {
        "Front/Front.dat",
        "ChSelect/ChSelect.dat",
        "ChSelect/Characters.dat",
        "World/World.dat",
        "World/Locations.dat",
        "Static/Static.dat",
        "Game/GameFast.dat",
        "Game/GameChip.dat",
        "Game/Game.cpr",
        "Game/Misc.gfx",
        "Game/Items.gfx",
        "Front/Outro.dat",
        "Languages/Phrasebook.eng",
        "Maps/01.map",
        "Maps/02.map",
        "Styles/Style00.gfx",
        "CharactersGfx/Clavius.gfx",
        "MonstersGfx/Monster01.gfx"
    };
    for (size_t i = 0; i < sizeof(k_req) / sizeof(k_req[0]); i++) {
        char p[600];
        snprintf(p, sizeof(p), "%s/%s", dir, k_req[i]);
        if (!imp_file_exists(p)) return false;
    }

    char sty[600], map_pic[600], cpr[600], extra_sfx[600];
    snprintf(sty, sizeof(sty), "%s/Styles/Style00.gfx", dir);
    snprintf(map_pic, sizeof(map_pic), "%s/World/Map.pic", dir);
    snprintf(cpr, sizeof(cpr), "%s/Game/Game.cpr", dir);
    snprintf(extra_sfx, sizeof(extra_sfx), "%s/Game/ExtraSfx.dat", dir);
    bool is_aga = false;
    if (imp_file_size(sty) >= 243000) is_aga = true;
    if (imp_file_size(cpr) >= 6000) is_aga = true;
    if (imp_file_exists(map_pic)) is_aga = true;
    if (is_aga && !imp_file_exists(extra_sfx)) return false;
    if (out_prof) *out_prof = is_aga ? HG_PROFILE_AGA_CD32 : HG_PROFILE_OCS_ECS;
    return true;
}

bool hg_importer_has_valid_assets(const char *assets_dir, HG_Profile *out_profile) {
    if (!assets_dir || !imp_dir_exists(assets_dir)) return false;
    char cfg_p[600];
    snprintf(cfg_p, sizeof(cfg_p), "%s/hg_edition.cfg", assets_dir);
    FILE *f = fopen(cfg_p, "r");
    if (!f) {
        return has_core_files_on_disk(assets_dir, out_profile);
    }
    char line[128];
    int complete = 0;
    HG_Profile prof = HG_PROFILE_AGA_CD32;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "profile=ocs", 11) == 0) prof = HG_PROFILE_OCS_ECS;
        else if (strncmp(line, "profile=aga", 11) == 0) prof = HG_PROFILE_AGA_CD32;
        else if (strncmp(line, "complete=1", 10) == 0) complete = 1;
    }
    fclose(f);
    if (!complete) return false;
    HG_Profile disk_prof = prof;
    if (!has_core_files_on_disk(assets_dir, &disk_prof)) return false;
    if (out_profile) *out_profile = prof;
    return true;
}

static bool imp_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t k = 0;
        while (k < nl && p[k] && imp_tolower((unsigned char)p[k]) == imp_tolower((unsigned char)needle[k])) k++;
        if (k == nl) return true;
    }
    return false;
}

static bool is_sibling_floppy_name(const char *name) {
    return imp_ends_with_ci(name, ".adf") ||
           (imp_ends_with_ci(name, ".zip") && imp_contains_ci(name, "disk"));
}

static void scan_sibling_floppies(ImportCollector *col, const char *file_path) {
    if (!col || !file_path || !file_path[0]) return;
    char dir[560];
    snprintf(dir, sizeof(dir), "%s", file_path);
    char *sep = NULL;
    for (char *p = dir; *p; p++) {
        if (*p == '/' || *p == '\\') sep = p;
    }
    if (!sep) {
        snprintf(dir, sizeof(dir), ".");
    } else if (sep == dir) {
        sep[1] = '\0';
    } else if (sep == dir + 2 && dir[1] == ':') {
        sep[1] = '\0';
    } else {
        *sep = '\0';
    }
    const char *orig_base = sep ? (file_path + (sep - dir) + 1) : file_path;

#ifdef _WIN32
    char pat[640];
    snprintf(pat, sizeof(pat), "%s/*", dir);
    HG_IMP_WIN32_FIND_DATAA wfd;
    void *hf = FindFirstFileA(pat, &wfd);
    if (hf == HG_IMP_INVALID_HANDLE) return;
    do {
        if (strcmp(wfd.cFileName, ".") == 0 || strcmp(wfd.cFileName, "..") == 0) continue;
        if (imp_strcasecmp(wfd.cFileName, orig_base) == 0) continue;
        if (!is_sibling_floppy_name(wfd.cFileName)) continue;
        char sub[640];
        snprintf(sub, sizeof(sub), "%s/%s", dir, wfd.cFileName);
        if (imp_file_exists(sub)) scan_filesystem_path(col, sub, 1);
    } while (FindNextFileA(hf, &wfd));
    FindClose(hf);
#elif defined(HG_PLATFORM_MACOS)
    void *d = hg_mac_opendir(dir);
    if (!d) return;
    const char *ename;
    while ((ename = hg_mac_readdir_name(d)) != NULL) {
        if (strcmp(ename, ".") == 0 || strcmp(ename, "..") == 0) continue;
        if (imp_strcasecmp(ename, orig_base) == 0) continue;
        if (!is_sibling_floppy_name(ename)) continue;
        char sub[640];
        snprintf(sub, sizeof(sub), "%s/%s", dir, ename);
        if (imp_file_exists(sub)) scan_filesystem_path(col, sub, 1);
    }
    hg_mac_closedir(d);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        if (imp_strcasecmp(ent->d_name, orig_base) == 0) continue;
        if (!is_sibling_floppy_name(ent->d_name)) continue;
        char sub[640];
        snprintf(sub, sizeof(sub), "%s/%s", dir, ent->d_name);
        if (imp_file_exists(sub)) scan_filesystem_path(col, sub, 1);
    }
    closedir(d);
#endif
}

bool hg_importer_clear_assets(const char *dest_assets_dir) {
    if (!dest_assets_dir || !dest_assets_dir[0]) return false;
    if (imp_dir_exists(dest_assets_dir)) {
        imp_rm_rf_contents(dest_assets_dir);
        hg_rmdir(dest_assets_dir);
    }
    hg_tables_reset();
    return true;
}

bool hg_importer_import_paths(const char *const *paths, int num_paths,
                              const char *dest_assets_dir,
                              HG_ImportProgressCb progress_cb, void *progress_user,
                              HG_ImportResult *out_res) {
    HG_ImportResult res;
    memset(&res, 0, sizeof(res));
    if (!paths || num_paths <= 0 || !dest_assets_dir || !dest_assets_dir[0]) {
        snprintf(res.status_msg, sizeof(res.status_msg), "No input paths provided");
        if (out_res) *out_res = res;
        return false;
    }

    ImportCollector col;
    memset(&col, 0, sizeof(col));
    col.saw_adf_only = true;
    col.cb = progress_cb;
    col.cb_user = progress_user;

    if (progress_cb) progress_cb(8, "Scanning selected game media...", progress_user);
    for (int i = 0; i < num_paths; i++) {
        scan_filesystem_path(&col, paths[i], 0);
    }
    if (num_paths == 1 && imp_file_exists(paths[0]) && col.saw_adf_only && !col.saw_aga) {
        if (progress_cb) progress_cb(48, "Scanning sibling Amiga floppy disks...", progress_user);
        scan_sibling_floppies(&col, paths[0]);
    }
    res.sources_scanned = col.sources_scanned;

    if (col.count == 0) {
        free(col.files);
        snprintf(res.status_msg, sizeof(res.status_msg), "No recognized Hired Guns assets found in selection");
        if (progress_cb) progress_cb(0, res.status_msg, progress_user);
        if (out_res) *out_res = res;
        return false;
    }

    HG_Profile target_prof = col.saw_aga ? HG_PROFILE_AGA_CD32 : HG_PROFILE_OCS_ECS;
    res.detected_profile = target_prof;

    /* Preserve incremental ADF staging only if dest has incomplete OCS files and we are importing ADF(s) */
    bool keep_existing = false;
    if (col.saw_adf_only && target_prof == HG_PROFILE_OCS_ECS) {
        HG_Profile dummy = HG_PROFILE_OCS_ECS;
        if (!hg_importer_has_valid_assets(dest_assets_dir, &dummy) && imp_dir_exists(dest_assets_dir)) {
            keep_existing = true;
        }
    }
    if (!keep_existing) {
        hg_tables_reset();
        if (imp_dir_exists(dest_assets_dir)) {
            if (progress_cb) progress_cb(59, "Clearing previous cached assets...", progress_user);
            imp_rm_rf_contents(dest_assets_dir);
        }
    }
    imp_mkdir_p(dest_assets_dir);

    if (progress_cb) {
        char msg[160];
        snprintf(msg, sizeof(msg), "Detected %s (%d files). Writing cache...",
                 (target_prof == HG_PROFILE_AGA_CD32) ? "AGA / CD32 Edition" : "OCS / ECS Edition",
                 col.count);
        progress_cb(60, msg, progress_user);
    }

    bool has_occ = false, has_sky = false;
    for (int i = 0; i < col.count; i++) {
        ImportedFile *f = &col.files[i];
        /* If AGA was detected across inputs, drop conflicting OCS-only files cleanly */
        if (target_prof == HG_PROFILE_AGA_CD32 && f->tag == ED_TAG_OCS) {
            continue;
        }
        if (strcmp(f->rel, "Hired Guns") == 0) {
            bool o = false, s = false;
            int epct = 60 + ((i + 1) * 24) / col.count;
            if (progress_cb) progress_cb(epct, "Extracting occlusion & sky tables from exe...", progress_user);
            hg_tables_extract_from_exe(f->data, f->size, &o, &s);
            if (o) has_occ = true;
            if (s) has_sky = true;
            continue; /* Don't keep Amiga Hunk binary in imported_assets/ */
        }

        char dst_path[640];
        snprintf(dst_path, sizeof(dst_path), "%s/%s", dest_assets_dir, f->rel);
        if (keep_existing && imp_file_exists(dst_path) && imp_file_size(dst_path) >= f->size) {
            continue;
        }
        char *slash = strrchr(dst_path, '/');
        if (slash) {
            *slash = '\0';
            imp_mkdir_p(dst_path);
            *slash = '/';
        }
        FILE *fp = fopen(dst_path, "wb");
        if (fp) {
            if (fwrite(f->data, 1, f->size, fp) == f->size) {
                res.files_imported++;
                if (strncmp(f->rel, "Maps/", 5) == 0 && imp_ends_with_ci(f->rel, ".map")) {
                    res.maps_count++;
                }
            }
            fclose(fp);
        }
        if (progress_cb && ((i + 1) % 3 == 0 || i + 1 == col.count)) {
            int pct = 60 + ((i + 1) * 24) / col.count;
            char msg[192];
            snprintf(msg, sizeof(msg), "Writing %s (%d/%d)...", f->rel, i + 1, col.count);
            progress_cb(pct, msg, progress_user);
        }
    }
    for (int i = 0; i < col.count; i++) free(col.files[i].data);
    free(col.files);

    if (has_occ || has_sky) {
        if (progress_cb) progress_cb(87, "Saving lookup tables (hg_tables.bin)...", progress_user);
        char tpath[640];
        snprintf(tpath, sizeof(tpath), "%s/hg_tables.bin", dest_assets_dir);
        res.has_tables = hg_tables_save_file(tpath);
    }

    if (progress_cb) progress_cb(91, "Installing multi-language & Turkish overlays...", progress_user);
    /* Ensure target subfolders exist before applying Turkish pack */
    static const char * const k_tur_dirs[5] = { "Languages", "Front", "Game", "World", "ChSelect" };
    for (int i = 0; i < 5; i++) {
        char d[600];
        snprintf(d, sizeof(d), "%s/%s", dest_assets_dir, k_tur_dirs[i]);
        imp_mkdir_p(d);
    }
    hg_turkish_pack_install(dest_assets_dir);

    if (progress_cb) progress_cb(96, "Verifying core Hired Guns dataset...", progress_user);
    HG_Profile verify_prof = target_prof;
    bool complete = has_core_files_on_disk(dest_assets_dir, &verify_prof);
    res.complete = complete;
    res.detected_profile = verify_prof;
    res.partial_needed = (!complete && col.saw_adf_only);

    char cfg_p[640];
    snprintf(cfg_p, sizeof(cfg_p), "%s/hg_edition.cfg", dest_assets_dir);
    FILE *fc = fopen(cfg_p, "w");
    if (fc) {
        fprintf(fc, "profile=%s\ncomplete=%d\n", (verify_prof == HG_PROFILE_AGA_CD32) ? "aga" : "ocs", complete ? 1 : 0);
        fclose(fc);
    }

    if (complete) {
        res.success = true;
        snprintf(res.status_msg, sizeof(res.status_msg),
                 "Imported %s (%d files) cleanly!",
                 (verify_prof == HG_PROFILE_AGA_CD32) ? "AGA / CD32 Edition" : "OCS / ECS Edition",
                 res.files_imported);
    } else if (res.partial_needed) {
        res.success = false;
        snprintf(res.status_msg, sizeof(res.status_msg),
                 "Imported floppy disk (%d files). Add remaining ADF disks!",
                 res.files_imported);
    } else {
        res.success = false;
        snprintf(res.status_msg, sizeof(res.status_msg),
                 "Incomplete game data (%d files imported) - missing core files",
                 res.files_imported);
    }

    if (progress_cb) progress_cb(100, res.status_msg, progress_user);
    if (out_res) *out_res = res;
    return res.complete;
}

bool hg_importer_try_auto_nearby(HG_Config *cfg) {
    if (!cfg) return false;
    char exe_dir[512] = ".";
    char *base = SDL_GetBasePath();
    if (base) {
        snprintf(exe_dir, sizeof(exe_dir), "%s", base);
        SDL_free(base);
        size_t l = strlen(exe_dir);
        while (l > 0 && (exe_dir[l - 1] == '/' || exe_dir[l - 1] == '\\')) exe_dir[--l] = '\0';
    }
    char gamedata_exe[600];
    snprintf(gamedata_exe, sizeof(gamedata_exe), "%s/gamedata", exe_dir);
    const char *cand_dirs[2] = { gamedata_exe, "./gamedata" };
    for (int i = 0; i < 2; i++) {
        if (imp_dir_exists(cand_dirs[i])) {
            char imp_dir[512];
            hg_importer_get_default_dir(cfg, imp_dir, sizeof(imp_dir));
            HG_ImportResult res;
            if (hg_importer_import_paths(&cand_dirs[i], 1, imp_dir, NULL, NULL, &res)) {
                snprintf(cfg->assets_root, sizeof(cfg->assets_root), "%s", imp_dir);
                snprintf(cfg->whdload_root, sizeof(cfg->whdload_root), "%s", imp_dir);
                cfg->profile = res.detected_profile;
                return true;
            }
        }
    }
    return false;
}
