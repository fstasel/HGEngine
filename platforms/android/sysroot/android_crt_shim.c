#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

extern int *__errno(void);

int *__errno_location(void) {
    return __errno();
}

long __isoc23_strtol(const char *nptr, char **endptr, int base) {
    return strtol(nptr, endptr, base);
}

int __isoc99_sscanf(const char *str, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    void *a0 = va_arg(ap, void *);
    void *a1 = va_arg(ap, void *);
    void *a2 = va_arg(ap, void *);
    void *a3 = va_arg(ap, void *);
    void *a4 = va_arg(ap, void *);
    void *a5 = va_arg(ap, void *);
    va_end(ap);
    return sscanf(str, fmt, a0, a1, a2, a3, a4, a5);
}

int __isoc23_sscanf(const char *str, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    void *a0 = va_arg(ap, void *);
    void *a1 = va_arg(ap, void *);
    void *a2 = va_arg(ap, void *);
    void *a3 = va_arg(ap, void *);
    void *a4 = va_arg(ap, void *);
    void *a5 = va_arg(ap, void *);
    va_end(ap);
    return sscanf(str, fmt, a0, a1, a2, a3, a4, a5);
}

char *SDL_AndroidGetInternalStoragePath(void) __attribute__((weak));
char *SDL_AndroidGetInternalStoragePath(void) {
    return "/data/data/com.demoteam.hgengine/files";
}
