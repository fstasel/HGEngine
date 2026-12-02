#include <stddef.h>
#include <stdint.h>
#include <limits.h>

typedef struct _IO_FILE FILE;

extern int *__error(void);
extern FILE *__stderrp;
extern FILE *__stdoutp;
extern FILE *__stdinp;

FILE *stderr = NULL;
FILE *stdout = NULL;
FILE *stdin  = NULL;

__attribute__((constructor))
static void init_mac_std_streams(void) {
    stderr = __stderrp;
    stdout = __stdoutp;
    stdin  = __stdinp;
}

int *__errno_location(void) {
    return __error();
}

static unsigned long hg_parse_u_base(const char *nptr, char **endptr, int base, int *out_neg, int *out_any) {
    const char *s = nptr;
    *out_neg = 0;
    *out_any = 0;
    if (!s) {
        if (endptr) *endptr = NULL;
        return 0;
    }
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r' || *s == '\f' || *s == '\v') s++;
    if (*s == '-') { *out_neg = 1; s++; }
    else if (*s == '+') { s++; }

    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        base = 16;
    } else if (base == 0) {
        base = (s[0] == '0') ? 8 : 10;
    }
    if (base < 2 || base > 36) {
        if (endptr) *endptr = (char *)nptr;
        return 0;
    }

    unsigned long acc = 0;
    for (;; s++) {
        unsigned char c = (unsigned char)*s;
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
        else break;
        if (d >= base) break;
        *out_any = 1;
        if (acc > (ULONG_MAX - (unsigned long)d) / (unsigned long)base) {
            acc = ULONG_MAX;
        } else {
            acc = acc * (unsigned long)base + (unsigned long)d;
        }
    }
    if (endptr) *endptr = (char *)(*out_any ? s : nptr);
    return acc;
}

long __isoc23_strtol(const char *nptr, char **endptr, int base) {
    int neg = 0, any = 0;
    unsigned long u = hg_parse_u_base(nptr, endptr, base, &neg, &any);
    if (!any) return 0;
    if (neg) {
        unsigned long lim = (unsigned long)(-(LONG_MIN + 1)) + 1UL;
        if (u >= lim) return LONG_MIN;
        return -(long)u;
    }
    if (u > (unsigned long)LONG_MAX) return LONG_MAX;
    return (long)u;
}

unsigned long __isoc23_strtoul(const char *nptr, char **endptr, int base) {
    int neg = 0, any = 0;
    unsigned long u = hg_parse_u_base(nptr, endptr, base, &neg, &any);
    if (!any) return 0;
    return neg ? (0UL - u) : u;
}

long long __isoc23_strtoll(const char *nptr, char **endptr, int base) {
    return (long long)__isoc23_strtol(nptr, endptr, base);
}

/* Darwin 64-bit filesystem ABI shims (matches arm64 native & x86_64 $INODE64 layouts,
 * avoiding Linux <sys/stat.h> / <dirent.h> struct layout mismatches when cross-compiling) */
typedef struct {
    int32_t  st_dev;
    uint16_t st_mode;
    uint16_t st_nlink;
    uint64_t st_ino;
    uint32_t st_uid;
    uint32_t st_gid;
    int32_t  st_rdev;
    int32_t  st_pad0;
    int64_t  st_timespec[8];
    int64_t  st_size;
    int64_t  st_blocks;
    int32_t  st_blksize;
    uint32_t st_flags;
    uint32_t st_gen;
    int32_t  st_lspare;
    int64_t  st_qspare[2];
} HG_DarwinStat64;

typedef struct {
    uint64_t d_ino;
    uint64_t d_seekoff;
    uint16_t d_reclen;
    uint16_t d_namlen;
    uint8_t  d_type;
    char     d_name[1024];
} HG_DarwinDirent64;

_Static_assert(sizeof(HG_DarwinStat64) == 144, "Darwin stat64 size mismatch");

#if defined(__x86_64__)
extern int hg_raw_stat(const char *path, HG_DarwinStat64 *buf) __asm__("_stat$INODE64");
extern void *hg_raw_opendir(const char *path) __asm__("_opendir$INODE64");
extern HG_DarwinDirent64 *hg_raw_readdir(void *dirp) __asm__("_readdir$INODE64");
#else
extern int stat(const char *path, HG_DarwinStat64 *buf);
extern void *opendir(const char *path);
extern HG_DarwinDirent64 *readdir(void *dirp);
#define hg_raw_stat    stat
#define hg_raw_opendir opendir
#define hg_raw_readdir readdir
#endif

extern int closedir(void *dirp);
extern int mkdir(const char *path, uint16_t mode);
extern int rmdir(const char *path);

int hg_mac_stat_info(const char *path, int *out_is_dir, int *out_is_reg, uint64_t *out_size) {
    if (out_is_dir) *out_is_dir = 0;
    if (out_is_reg) *out_is_reg = 0;
    if (out_size)   *out_size   = 0;
    if (!path || !path[0]) return -1;
    HG_DarwinStat64 st;
    if (hg_raw_stat(path, &st) != 0) return -1;
    uint16_t ft = st.st_mode & 0170000U;
    if (out_is_dir) *out_is_dir = (ft == 0040000U) ? 1 : 0;
    if (out_is_reg) *out_is_reg = (ft == 0100000U) ? 1 : 0;
    if (out_size)   *out_size   = (st.st_size > 0) ? (uint64_t)st.st_size : 0ULL;
    return 0;
}

void *hg_mac_opendir(const char *path) {
    return (path && path[0]) ? hg_raw_opendir(path) : NULL;
}

const char *hg_mac_readdir_name(void *dirp) {
    if (!dirp) return NULL;
    HG_DarwinDirent64 *de = hg_raw_readdir(dirp);
    return de ? de->d_name : NULL;
}

int hg_mac_closedir(void *dirp) {
    return dirp ? closedir(dirp) : -1;
}

int hg_mac_mkdir(const char *path) {
    return (path && path[0]) ? mkdir(path, 0755) : -1;
}

int hg_mac_rmdir(const char *path) {
    return (path && path[0]) ? rmdir(path) : -1;
}
