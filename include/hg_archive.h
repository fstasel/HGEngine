#ifndef HG_ARCHIVE_H
#define HG_ARCHIVE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    HG_ARC_UNKNOWN = 0,
    HG_ARC_ISO     = 1, /* ISO-9660 (.iso / .bin / .img 2048 or 2352 raw) */
    HG_ARC_ZIP     = 2, /* PKZIP (.zip STORED / DEFLATE) */
    HG_ARC_LHA     = 3, /* Amiga LHA (.lha / .lzh -lh0- / -lh4- / -lh5- / -lh6-) */
    HG_ARC_ADF     = 4  /* AmigaDOS Floppy Disk (.adf 880KB DD / 1.76MB HD OFS & FFS) */
} HG_ArchiveType;

/* Callback invoked for each extracted file. Return true to continue, false to stop. */
typedef bool (*HG_ArchiveFileCb)(const char *rel_path, const uint8_t *data, size_t size, void *user);

HG_ArchiveType hg_archive_detect(const uint8_t *data, size_t size, const char *filename_hint);
const char *hg_archive_type_name(HG_ArchiveType t);

bool hg_archive_walk_buffer(HG_ArchiveType type, const uint8_t *data, size_t size,
                            HG_ArchiveFileCb cb, void *user);
bool hg_archive_walk_file(const char *path, HG_ArchiveType *out_type,
                          HG_ArchiveFileCb cb, void *user);

bool hg_archive_is_iso_file(const char *path);
bool hg_archive_walk_iso_file(const char *path, HG_ArchiveFileCb cb, void *user);

#endif /* HG_ARCHIVE_H */
