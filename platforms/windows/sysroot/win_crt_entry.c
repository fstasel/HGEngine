#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <limits.h>
#include <winsock2.h>

typedef struct _IO_FILE FILE;

extern int SDL_main(int argc, char **argv);
extern int __getmainargs(int *argc, char ***argv, char ***env, int do_wildcards, int *start_info);
extern int *_errno(void);
extern FILE *__iob_func(void);
extern int _vsnprintf(char *buffer, size_t count, const char *format, va_list argptr);
extern size_t strlen(const char *s);
extern void exit(int status);

FILE *stderr = NULL;
FILE *stdout = NULL;
FILE *stdin  = NULL;

int *__errno(void) {
    return _errno();
}

int *__errno_location(void) {
    return _errno();
}

static uint64_t hg_win_parse_u64(const char *nptr, char **endptr, int base, int *out_neg, int *out_any) {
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

    uint64_t acc = 0;
    for (;; s++) {
        unsigned char c = (unsigned char)*s;
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
        else break;
        if (d >= base) break;
        *out_any = 1;
        if (acc > (UINT64_MAX - (uint64_t)d) / (uint64_t)base) {
            acc = UINT64_MAX;
        } else {
            acc = acc * (uint64_t)base + (uint64_t)d;
        }
    }
    if (endptr) *endptr = (char *)(*out_any ? s : nptr);
    return acc;
}

long __isoc23_strtol(const char *nptr, char **endptr, int base) {
    int neg = 0, any = 0;
    uint64_t u = hg_win_parse_u64(nptr, endptr, base, &neg, &any);
    if (!any) return 0;
    if (neg) {
        uint64_t lim = (uint64_t)(-(LONG_MIN + 1L)) + 1ULL;
        if (u >= lim) return LONG_MIN;
        return -(long)u;
    }
    if (u > (uint64_t)LONG_MAX) return LONG_MAX;
    return (long)u;
}

unsigned long __isoc23_strtoul(const char *nptr, char **endptr, int base) {
    int neg = 0, any = 0;
    uint64_t u = hg_win_parse_u64(nptr, endptr, base, &neg, &any);
    if (!any) return 0;
    if (u > (uint64_t)ULONG_MAX) u = (uint64_t)ULONG_MAX;
    return neg ? (0UL - (unsigned long)u) : (unsigned long)u;
}

long long __isoc23_strtoll(const char *nptr, char **endptr, int base) {
    int neg = 0, any = 0;
    uint64_t u = hg_win_parse_u64(nptr, endptr, base, &neg, &any);
    if (!any) return 0;
    if (neg) {
        uint64_t lim = (uint64_t)(-(LLONG_MIN + 1LL)) + 1ULL;
        if (u >= lim) return LLONG_MIN;
        return -(long long)u;
    }
    if (u > (uint64_t)LLONG_MAX) return LLONG_MAX;
    return (long long)u;
}

int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap) {
    if (!buf || sz == 0) return 0;
    int r = _vsnprintf(buf, sz, fmt, ap);
    buf[sz - 1] = '\0';
    if (r < 0 || (size_t)r >= sz) {
        return (int)strlen(buf);
    }
    return r;
}

int snprintf(char *buf, size_t sz, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, sz, fmt, ap);
    va_end(ap);
    return r;
}

void __chkstk(void) {}
void ___chkstk_ms(void) {}

int mainCRTStartup(void) {
    /* On x64 Windows msvcrt.dll, struct _iobuf is 48 bytes (not glibc's 216-byte FILE) */
    uint8_t *iob_bytes = (uint8_t *)__iob_func();
    if (iob_bytes) {
        stdin  = (FILE *)(iob_bytes + 0 * 48);
        stdout = (FILE *)(iob_bytes + 1 * 48);
        stderr = (FILE *)(iob_bytes + 2 * 48);
    }
    WSADATA wsa;
    WSAStartup(0x0202, &wsa);
    int argc = 0;
    char **argv = NULL;
    char **env = NULL;
    int si = 0;
    __getmainargs(&argc, &argv, &env, 0, &si);
    static char *fallback_argv[2] = { (char *)"hg_engine.exe", NULL };
    if (argc <= 0 || !argv) {
        argc = 1;
        argv = fallback_argv;
    }
    int rc = SDL_main(argc, argv);
    WSACleanup();
    exit(rc);
    return rc;
}

int WinMainCRTStartup(void) {
    return mainCRTStartup();
}
