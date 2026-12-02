#include "hg_archive.h"
#include "hg_endian.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int arc_tolower(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (c + 32) : c;
}

static int ci_ends_with(const char *s, const char *suf) {
    if (!s || !suf) return 0;
    size_t ls = strlen(s), lsf = strlen(suf);
    if (ls < lsf) return 0;
    s += ls - lsf;
    for (size_t i = 0; i < lsf; i++) {
        if (arc_tolower((unsigned char)s[i]) != arc_tolower((unsigned char)suf[i])) return 0;
    }
    return 1;
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t rd_be32(const uint8_t *p) {
    return hg_be32(p);
}

const char *hg_archive_type_name(HG_ArchiveType t) {
    switch (t) {
        case HG_ARC_ISO: return "ISO-9660 CD Image";
        case HG_ARC_ZIP: return "ZIP Archive";
        case HG_ARC_LHA: return "Amiga LHA Archive";
        case HG_ARC_ADF: return "Amiga ADF Floppy";
        default:         return "Unknown";
    }
}

/* Determine ISO sector geometry (stride 2048 or 2352, user payload offset 0, 16, or 24) */
static bool detect_iso_geometry(const uint8_t *data, size_t size, size_t *out_stride, size_t *out_hdr_off) {
    if (!data || size < 17 * 2048) return false;
    if (size >= 17 * 2048 && memcmp(data + 16 * 2048 + 1, "CD001", 5) == 0 && data[16 * 2048] == 1) {
        *out_stride = 2048;
        *out_hdr_off = 0;
        return true;
    }
    if (size >= 17 * 2352) {
        if (memcmp(data + 16 * 2352 + 16 + 1, "CD001", 5) == 0 && data[16 * 2352 + 16] == 1) {
            *out_stride = 2352;
            *out_hdr_off = 16; /* Mode 1 */
            return true;
        }
        if (memcmp(data + 16 * 2352 + 24 + 1, "CD001", 5) == 0 && data[16 * 2352 + 24] == 1) {
            *out_stride = 2352;
            *out_hdr_off = 24; /* Mode 2 XA Form 1 */
            return true;
        }
    }
    return false;
}

static bool is_lha_method(const uint8_t *m) {
    return (m[0] == '-' && m[4] == '-' &&
            ((m[1] == 'l' && m[2] == 'h' && (m[3] == '0' || m[3] == '1' || m[3] == '4' || m[3] == '5' || m[3] == '6' || m[3] == '7' || m[3] == 'd')) ||
             (m[1] == 'l' && m[2] == 'z' && (m[3] == 's' || m[3] == '5' || m[3] == '4'))));
}

HG_ArchiveType hg_archive_detect(const uint8_t *data, size_t size, const char *filename_hint) {
    if (!data || size < 32) return HG_ARC_UNKNOWN;

    /* 1. Amiga ADF: exact 880KB DD (901,120) or 1.76MB HD (1,802,240) with "DOS\0".."DOS\5" */
    if ((size == 901120 || size == 1802240) && memcmp(data, "DOS", 3) == 0 && data[3] <= 5) {
        return HG_ARC_ADF;
    }

    /* 2. PKZIP */
    if (size >= 4 && ((memcmp(data, "PK\x03\x04", 4) == 0) || (memcmp(data, "PK\x05\x06", 4) == 0))) {
        return HG_ARC_ZIP;
    }

    /* 3. LHA */
    if (size >= 22 && (data[20] <= 2) && is_lha_method(data + 2)) {
        return HG_ARC_LHA;
    }

    /* 4. ISO-9660 */
    size_t stride = 0, hdr_off = 0;
    if (detect_iso_geometry(data, size, &stride, &hdr_off)) {
        return HG_ARC_ISO;
    }

    if (filename_hint) {
        if (ci_ends_with(filename_hint, ".adf")) return (size >= 880 * 1024 && memcmp(data, "DOS", 3) == 0) ? HG_ARC_ADF : HG_ARC_UNKNOWN;
        if (ci_ends_with(filename_hint, ".lha") || ci_ends_with(filename_hint, ".lzh")) {
            if (size >= 22 && is_lha_method(data + 2)) return HG_ARC_LHA;
        }
    }
    return HG_ARC_UNKNOWN;
}

#ifdef _WIN32
extern int     _fseeki64(FILE *stream, int64_t offset, int origin);
extern int64_t _ftelli64(FILE *stream);
static int hg_fseek64(FILE *f, int64_t off, int whence) { return _fseeki64(f, off, whence); }
static int64_t hg_ftell64(FILE *f) { return _ftelli64(f); }
#else
static int hg_fseek64(FILE *f, int64_t off, int whence) { return fseek(f, (long)off, whence); }
static int64_t hg_ftell64(FILE *f) { return (int64_t)ftell(f); }
#endif

/* =========================================================================
 * 1. ISO-9660 / Raw CD Reader (Buffer & 64-bit Streaming FILE* Modes)
 * ========================================================================= */
typedef struct {
    const uint8_t *buf;
    FILE          *fp;
    uint64_t       size;
    size_t         stride;
    size_t         hdr_off;
} IsoSource;

static bool iso_read_extent(const IsoSource *src, uint32_t lba, uint32_t byte_len, uint8_t *out) {
    if (byte_len == 0) return true;
    uint32_t sectors = (byte_len + 2047U) / 2048U;
    uint32_t last_cp = byte_len - (sectors - 1U) * 2048U;
    uint64_t last_sector = (uint64_t)lba + (uint64_t)(sectors - 1U);
    if (last_sector > (UINT64_MAX - (uint64_t)src->hdr_off - (uint64_t)last_cp) / (uint64_t)src->stride) {
        return false;
    }
    uint64_t end_off = last_sector * (uint64_t)src->stride + (uint64_t)src->hdr_off + (uint64_t)last_cp;
    if (end_off > src->size) return false;

    uint32_t rem = byte_len;
    for (uint32_t s = 0; s < sectors; s++) {
        uint64_t soff = ((uint64_t)lba + (uint64_t)s) * (uint64_t)src->stride + (uint64_t)src->hdr_off;
        uint32_t cp = (rem > 2048U) ? 2048U : rem;
        if (src->buf) {
            memcpy(out + (size_t)s * 2048U, src->buf + soff, cp);
        } else {
            if (hg_fseek64(src->fp, (int64_t)soff, SEEK_SET) != 0) return false;
            if (fread(out + (size_t)s * 2048U, 1, cp, src->fp) != cp) return false;
        }
        rem -= cp;
    }
    return true;
}

static bool iso_walk_dir(const IsoSource *src,
                         uint32_t dir_lba, uint32_t dir_sz, const char *prefix,
                         int depth, HG_ArchiveFileCb cb, void *user) {
    if (depth > 12 || dir_sz == 0 || dir_sz > 8 * 1024 * 1024) return true;
    uint8_t *dir_buf = (uint8_t *)malloc(dir_sz);
    if (!dir_buf) return false;
    if (!iso_read_extent(src, dir_lba, dir_sz, dir_buf)) {
        free(dir_buf);
        return false;
    }

    size_t pos = 0;
    while (pos < dir_sz) {
        uint8_t rec_len = dir_buf[pos];
        if (rec_len == 0) {
            /* Advance to next 2048-byte ISO sector boundary */
            pos = ((pos / 2048U) + 1U) * 2048U;
            continue;
        }
        if (pos + rec_len > dir_sz || rec_len < 33) break;

        uint32_t ext_lba = rd_le32(dir_buf + pos + 2);
        uint32_t ext_sz  = rd_le32(dir_buf + pos + 10);
        uint8_t  flags   = dir_buf[pos + 25];
        uint8_t  id_len  = dir_buf[pos + 32];
        if (pos + 33 + id_len <= pos + rec_len && id_len > 0) {
            const uint8_t *id = dir_buf + pos + 33;
            if (!(id_len == 1 && (id[0] == 0x00 || id[0] == 0x01))) {
                char name[256];
                size_t nlen = (id_len < sizeof(name) - 1) ? id_len : (sizeof(name) - 1);
                memcpy(name, id, nlen);
                name[nlen] = '\0';
                /* Strip ";1" ISO-9660 version suffix */
                char *semi = strchr(name, ';');
                if (semi) *semi = '\0';
                /* Trim trailing dot added on some ISOs */
                size_t nl = strlen(name);
                if (nl > 0 && name[nl - 1] == '.') name[nl - 1] = '\0';

                if (name[0] != '\0') {
                    char full_path[512];
                    if (prefix[0]) snprintf(full_path, sizeof(full_path), "%s/%s", prefix, name);
                    else           snprintf(full_path, sizeof(full_path), "%s", name);

                    if ((flags & 0x02U) != 0) {
                        if (!iso_walk_dir(src, ext_lba, ext_sz, full_path, depth + 1, cb, user)) {
                            free(dir_buf);
                            return false;
                        }
                    } else if (ext_sz <= 64U * 1024U * 1024U) {
                        uint8_t *fbuf = (uint8_t *)malloc(ext_sz + 1);
                        if (!fbuf) { free(dir_buf); return false; }
                        if (iso_read_extent(src, ext_lba, ext_sz, fbuf)) {
                            fbuf[ext_sz] = 0;
                            bool cont = cb(full_path, fbuf, ext_sz, user);
                            free(fbuf);
                            if (!cont) { free(dir_buf); return true; }
                        } else {
                            free(fbuf);
                        }
                    }
                }
            }
        }
        pos += rec_len;
    }
    free(dir_buf);
    return true;
}

static bool walk_iso_buffer(const uint8_t *data, size_t size, HG_ArchiveFileCb cb, void *user) {
    size_t stride = 0, hdr_off = 0;
    if (!detect_iso_geometry(data, size, &stride, &hdr_off)) return false;

    const uint8_t *pvd = data + 16 * stride + hdr_off;
    const uint8_t *root_rec = pvd + 156;
    uint32_t root_lba = rd_le32(root_rec + 2);
    uint32_t root_sz  = rd_le32(root_rec + 10);
    IsoSource src = { data, NULL, (uint64_t)size, stride, hdr_off };
    return iso_walk_dir(&src, root_lba, root_sz, "", 0, cb, user);
}

static bool open_iso_stream(const char *path, FILE **out_fp, uint64_t *out_sz,
                            size_t *out_stride, size_t *out_hdr_off, uint8_t pvd_buf[2048]) {
    if (!path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (hg_fseek64(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    int64_t fsz = hg_ftell64(f);
    if (fsz < (int64_t)(17 * 2048)) { fclose(f); return false; }
    if (hg_fseek64(f, 0, SEEK_SET) != 0) { fclose(f); return false; }

    size_t probe_sz = (size_t)((fsz < 17 * 2352) ? fsz : 17 * 2352);
    uint8_t *probe = (uint8_t *)malloc(probe_sz);
    if (!probe) { fclose(f); return false; }
    size_t rd = fread(probe, 1, probe_sz, f);
    size_t stride = 0, hdr_off = 0;
    bool is_iso = detect_iso_geometry(probe, rd, &stride, &hdr_off);
    if (is_iso && pvd_buf) {
        memcpy(pvd_buf, probe + 16 * stride + hdr_off, 2048);
    }
    free(probe);
    if (!is_iso) {
        fclose(f);
        return false;
    }
    if (out_fp)      *out_fp      = f; else fclose(f);
    if (out_sz)      *out_sz      = (uint64_t)fsz;
    if (out_stride)  *out_stride  = stride;
    if (out_hdr_off) *out_hdr_off = hdr_off;
    return true;
}

bool hg_archive_is_iso_file(const char *path) {
    return open_iso_stream(path, NULL, NULL, NULL, NULL, NULL);
}

bool hg_archive_walk_iso_file(const char *path, HG_ArchiveFileCb cb, void *user) {
    if (!path || !cb) return false;
    FILE *f = NULL;
    uint64_t fsz = 0;
    size_t stride = 0, hdr_off = 0;
    uint8_t pvd[2048];
    if (!open_iso_stream(path, &f, &fsz, &stride, &hdr_off, pvd)) return false;

    const uint8_t *root_rec = pvd + 156;
    uint32_t root_lba = rd_le32(root_rec + 2);
    uint32_t root_sz  = rd_le32(root_rec + 10);
    IsoSource src = { NULL, f, fsz, stride, hdr_off };
    bool ok = iso_walk_dir(&src, root_lba, root_sz, "", 0, cb, user);
    fclose(f);
    return ok;
}

/* =========================================================================
 * 2. Pure-C11 RFC 1951 DEFLATE Inflater + PKZIP Reader
 * ========================================================================= */
typedef struct {
    const uint8_t *src;
    size_t         src_len;
    size_t         byte_pos;
    uint32_t       bit_buf;
    int            bit_cnt;
} InfBits;

static void inf_ensure(InfBits *b, int n) {
    while (b->bit_cnt < n && b->byte_pos < b->src_len) {
        b->bit_buf |= (uint32_t)b->src[b->byte_pos++] << b->bit_cnt;
        b->bit_cnt += 8;
    }
}

static uint32_t inf_bits(InfBits *b, int n) {
    if (n == 0) return 0;
    inf_ensure(b, n);
    uint32_t v = b->bit_buf & ((1U << n) - 1U);
    b->bit_buf >>= n;
    b->bit_cnt = (b->bit_cnt >= n) ? (b->bit_cnt - n) : 0;
    return v;
}

#define INF_MAXBITS 15
#define INF_MAXLCODES 288
#define INF_MAXDCODES 32

typedef struct {
    uint16_t count[INF_MAXBITS + 1];
    uint16_t symbol[INF_MAXLCODES];
} InfTree;

static int inf_build_tree(InfTree *t, const uint8_t *lengths, int num_syms) {
    uint16_t offs[INF_MAXBITS + 1];
    for (int i = 0; i <= INF_MAXBITS; i++) t->count[i] = 0;
    for (int i = 0; i < num_syms; i++) {
        if (lengths[i] > INF_MAXBITS) return -1;
        t->count[lengths[i]]++;
    }
    if (t->count[0] == num_syms) return 0;

    int left = 1;
    for (int len = 1; len <= INF_MAXBITS; len++) {
        left <<= 1;
        left -= t->count[len];
        if (left < 0) return -1;
    }
    offs[1] = 0;
    for (int len = 1; len < INF_MAXBITS; len++) {
        offs[len + 1] = (uint16_t)(offs[len] + t->count[len]);
    }
    for (int sym = 0; sym < num_syms; sym++) {
        if (lengths[sym] != 0) {
            t->symbol[offs[lengths[sym]]++] = (uint16_t)sym;
        }
    }
    return 0;
}

static int inf_decode(InfBits *b, const InfTree *t) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= INF_MAXBITS; len++) {
        code |= (int)inf_bits(b, 1);
        int count = t->count[len];
        if (code - count < first) {
            return (int)t->symbol[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static bool inflate_raw(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len) {
    static const uint16_t k_len_base[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static const uint8_t k_len_ext[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static const uint16_t k_dist_base[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static const uint8_t k_dist_ext[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static const uint8_t k_cl_order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    InfBits b = { src, src_len, 0, 0, 0 };
    size_t out_pos = 0;
    int bfinal = 0;

    do {
        bfinal = (int)inf_bits(&b, 1);
        int btype = (int)inf_bits(&b, 2);
        if (btype == 0) {
            /* Stored block */
            b.bit_buf = 0;
            b.bit_cnt = 0;
            if (b.byte_pos + 4 > b.src_len) return false;
            uint16_t len = rd_le16(b.src + b.byte_pos);
            uint16_t nlen = rd_le16(b.src + b.byte_pos + 2);
            b.byte_pos += 4;
            if ((uint16_t)(len ^ 0xFFFFU) != nlen) return false;
            if (b.byte_pos + len > b.src_len || out_pos + len > dst_len) return false;
            memcpy(dst + out_pos, b.src + b.byte_pos, len);
            b.byte_pos += len;
            out_pos += len;
        } else if (btype == 1 || btype == 2) {
            InfTree lit_tree, dist_tree;
            uint8_t lens[INF_MAXLCODES + INF_MAXDCODES];
            if (btype == 1) {
                for (int i = 0; i <= 143; i++) lens[i] = 8;
                for (int i = 144; i <= 255; i++) lens[i] = 9;
                for (int i = 256; i <= 279; i++) lens[i] = 7;
                for (int i = 280; i <= 287; i++) lens[i] = 8;
                if (inf_build_tree(&lit_tree, lens, 288) != 0) return false;
                for (int i = 0; i < 32; i++) lens[i] = 5;
                if (inf_build_tree(&dist_tree, lens, 32) != 0) return false;
            } else {
                int hlit = (int)inf_bits(&b, 5) + 257;
                int hdist = (int)inf_bits(&b, 5) + 1;
                int hclen = (int)inf_bits(&b, 4) + 4;
                if (hlit > INF_MAXLCODES || hdist > INF_MAXDCODES) return false;
                uint8_t cl_lens[19];
                memset(cl_lens, 0, sizeof(cl_lens));
                for (int i = 0; i < hclen; i++) cl_lens[k_cl_order[i]] = (uint8_t)inf_bits(&b, 3);
                InfTree cl_tree;
                if (inf_build_tree(&cl_tree, cl_lens, 19) != 0) return false;
                int idx = 0;
                int total = hlit + hdist;
                while (idx < total) {
                    int sym = inf_decode(&b, &cl_tree);
                    if (sym < 0) return false;
                    if (sym < 16) {
                        lens[idx++] = (uint8_t)sym;
                    } else {
                        uint8_t rep_val = (sym == 16 && idx > 0) ? lens[idx - 1] : 0;
                        int rep_cnt = (sym == 16) ? (3 + (int)inf_bits(&b, 2))
                                    : (sym == 17) ? (3 + (int)inf_bits(&b, 3))
                                                  : (11 + (int)inf_bits(&b, 7));
                        if (idx + rep_cnt > total) return false;
                        for (int r = 0; r < rep_cnt; r++) lens[idx++] = rep_val;
                    }
                }
                if (inf_build_tree(&lit_tree, lens, hlit) != 0) return false;
                if (inf_build_tree(&dist_tree, lens + hlit, hdist) != 0) return false;
            }

            for (;;) {
                int sym = inf_decode(&b, &lit_tree);
                if (sym < 0) return false;
                if (sym < 256) {
                    if (out_pos >= dst_len) return false;
                    dst[out_pos++] = (uint8_t)sym;
                } else if (sym == 256) {
                    break;
                } else {
                    int lidx = sym - 257;
                    if (lidx < 0 || lidx >= 29) return false;
                    uint32_t mlen = (uint32_t)k_len_base[lidx] + inf_bits(&b, k_len_ext[lidx]);
                    int dsym = inf_decode(&b, &dist_tree);
                    if (dsym < 0 || dsym >= 30) return false;
                    uint32_t dist = (uint32_t)k_dist_base[dsym] + inf_bits(&b, k_dist_ext[dsym]);
                    if (dist == 0 || dist > out_pos || out_pos + mlen > dst_len) return false;
                    for (uint32_t k = 0; k < mlen; k++) {
                        dst[out_pos] = dst[out_pos - dist];
                        out_pos++;
                    }
                }
            }
        } else {
            return false;
        }
    } while (!bfinal);

    return (out_pos == dst_len);
}

static bool walk_zip_buffer(const uint8_t *data, size_t size, HG_ArchiveFileCb cb, void *user) {
    if (!data || size < 22) return false;
    /* Find End of Central Directory PK\x05\x06 */
    size_t min_off = (size > 65558U) ? (size - 65558U) : 0;
    size_t eocd = SIZE_MAX;
    for (size_t i = size - 22; ; i--) {
        if (memcmp(data + i, "PK\x05\x06", 4) == 0) { eocd = i; break; }
        if (i == min_off) break;
    }
    if (eocd == SIZE_MAX) return false;

    uint16_t num_entries = rd_le16(data + eocd + 10);
    uint32_t cd_off      = rd_le32(data + eocd + 16);
    if (cd_off >= size) return false;

    size_t pos = cd_off;
    for (uint16_t e = 0; e < num_entries; e++) {
        if (pos + 46 > size || memcmp(data + pos, "PK\x01\x02", 4) != 0) break;
        uint16_t method  = rd_le16(data + pos + 10);
        uint32_t csize   = rd_le32(data + pos + 20);
        uint32_t usize   = rd_le32(data + pos + 24);
        uint16_t fn_len  = rd_le16(data + pos + 28);
        uint16_t ex_len  = rd_le16(data + pos + 30);
        uint16_t cm_len  = rd_le16(data + pos + 32);
        uint32_t lfh_off = rd_le32(data + pos + 42);
        if (pos + 46 + fn_len > size) break;

        char fname[512];
        size_t cp_fn = (fn_len < sizeof(fname) - 1) ? fn_len : (sizeof(fname) - 1);
        memcpy(fname, data + pos + 46, cp_fn);
        fname[cp_fn] = '\0';
        for (size_t k = 0; k < cp_fn; k++) if (fname[k] == '\\') fname[k] = '/';

        pos += 46U + fn_len + ex_len + cm_len;

        if (cp_fn == 0 || fname[cp_fn - 1] == '/') continue;
        if (lfh_off + 30 > size || memcmp(data + lfh_off, "PK\x03\x04", 4) != 0) continue;
        uint16_t l_fn = rd_le16(data + lfh_off + 26);
        uint16_t l_ex = rd_le16(data + lfh_off + 28);
        size_t pay_off = (size_t)lfh_off + 30U + l_fn + l_ex;
        if (pay_off + csize > size) continue;
        if (usize > 64U * 1024U * 1024U) continue;

        uint8_t *out = (uint8_t *)malloc(usize + 1);
        if (!out) return false;
        bool ok = false;
        if (method == 0 && csize == usize) {
            memcpy(out, data + pay_off, usize);
            ok = true;
        } else if (method == 8) {
            ok = inflate_raw(data + pay_off, csize, out, usize);
        }
        if (ok) {
            out[usize] = 0;
            bool cont = cb(fname, out, usize, user);
            free(out);
            if (!cont) return true;
        } else {
            free(out);
        }
    }
    return true;
}

/* =========================================================================
 * 3. Amiga LHA Reader (-lh0-, -lh4-, -lh5-, -lh6-)
 * ========================================================================= */
#define LHA_BITBUF_BITS 16
#define LHA_NC (256 + 256 + 2) /* 510 symbols for lh5/lh6 */
#define LHA_NP 17              /* max offset code table size (14 for lh5, 16 for lh6, 17 for lh7) */
#define LHA_NT 19

typedef struct {
    const uint8_t *src;
    size_t         src_len;
    size_t         src_pos;
    uint16_t       bitbuf;
    uint16_t       subbitbuf;
    int            bitcount;
} LhaBits;

static void lha_fillbuf(LhaBits *b, int n) {
    b->bitbuf = (uint16_t)((b->bitbuf << n) & 0xFFFFU);
    while (n > b->bitcount) {
        b->bitbuf |= (uint16_t)(b->subbitbuf << (n -= b->bitcount));
        b->subbitbuf = (b->src_pos < b->src_len) ? b->src[b->src_pos++] : 0;
        b->bitcount = 8;
    }
    b->bitcount -= n;
    b->bitbuf |= (uint16_t)(b->subbitbuf >> b->bitcount);
}

static uint16_t lha_getbits(LhaBits *b, int n) {
    if (n == 0) return 0;
    uint16_t x = (uint16_t)(b->bitbuf >> (16 - n));
    lha_fillbuf(b, n);
    return x;
}

typedef struct {
    uint16_t table[4096];
    uint16_t left[2 * LHA_NC];
    uint16_t right[2 * LHA_NC];
    uint8_t  len[LHA_NC];
} LhaTree;

static bool lha_make_table(int nchar, const uint8_t *bitlen, int tablebits, uint16_t *table,
                           uint16_t *left, uint16_t *right) {
    uint16_t count[17], weight[17], start[18];
    for (int i = 0; i <= 16; i++) count[i] = 0;
    for (int i = 0; i < nchar; i++) {
        if (bitlen[i] > 16) return false;
        count[bitlen[i]]++;
    }
    start[1] = 0;
    for (int i = 1; i <= 16; i++) {
        start[i + 1] = (uint16_t)(start[i] + (count[i] << (16 - i)));
    }
    if (start[17] != 0) return false; /* Must wrap to 65536 (0 mod 65536) */

    int jutbits = 16 - tablebits;
    for (int i = 1; i <= tablebits; i++) {
        start[i] >>= jutbits;
        weight[i] = (uint16_t)(1U << (tablebits - i));
    }
    for (int i = tablebits + 1; i <= 16; i++) {
        weight[i] = (uint16_t)(1U << (16 - i));
    }

    int avail = nchar;
    uint16_t mask = (uint16_t)(1U << (15 - tablebits));
    uint16_t i_fill = (uint16_t)(start[tablebits + 1] >> jutbits);
    if (i_fill != 0) {
        uint16_t end = (uint16_t)(1U << tablebits);
        while (i_fill != end) table[i_fill++] = 0;
    }

    for (int ch = 0; ch < nchar; ch++) {
        int len = bitlen[ch];
        if (len == 0) continue;
        uint16_t nextcode = (uint16_t)(start[len] + weight[len]);
        if (len <= tablebits) {
            for (uint16_t i = start[len]; i < nextcode && i < (uint16_t)(1U << tablebits); i++) {
                table[i] = (uint16_t)ch;
            }
        } else {
            uint16_t k = start[len];
            uint16_t *p = &table[k >> jutbits];
            int r = len - tablebits;
            while (r != 0) {
                if (*p == 0) {
                    if (avail >= 2 * LHA_NC) return false;
                    left[avail] = right[avail] = 0;
                    *p = (uint16_t)avail++;
                }
                if (*p >= 2 * LHA_NC) return false;
                p = (k & mask) ? &right[*p] : &left[*p];
                k <<= 1;
                r--;
            }
            *p = (uint16_t)ch;
        }
        start[len] = nextcode;
    }
    return true;
}

static bool lha_read_pt_len(LhaBits *b, LhaTree *pt, int nn, int nbit, int i_special) {
    int n = (int)lha_getbits(b, nbit);
    if (n == 0) {
        int c = (int)lha_getbits(b, nbit);
        for (int i = 0; i < nn; i++) pt->len[i] = 0;
        for (int i = 0; i < 256; i++) pt->table[i] = (uint16_t)c;
        return true;
    }
    if (n > nn) return false;
    int i = 0;
    while (i < n) {
        int c = (int)(b->bitbuf >> (16 - 3));
        if (c == 7) {
            uint16_t mask = (uint16_t)(1U << (15 - 3));
            while (mask & b->bitbuf) {
                mask >>= 1;
                c++;
            }
        }
        lha_fillbuf(b, (c < 7) ? 3 : (c - 3));
        pt->len[i++] = (uint8_t)c;
        if (i == i_special) {
            int zeros = (int)lha_getbits(b, 2);
            while (--zeros >= 0 && i < nn) pt->len[i++] = 0;
        }
    }
    while (i < nn) pt->len[i++] = 0;
    return lha_make_table(nn, pt->len, 8, pt->table, pt->left, pt->right);
}

static bool lha_read_c_len(LhaBits *b, LhaTree *c_tree, const LhaTree *pt_tree) {
    int n = (int)lha_getbits(b, 9);
    if (n == 0) {
        int c = (int)lha_getbits(b, 9);
        for (int i = 0; i < LHA_NC; i++) c_tree->len[i] = 0;
        for (int i = 0; i < 4096; i++) c_tree->table[i] = (uint16_t)c;
        return true;
    }
    if (n > LHA_NC) return false;
    int i = 0;
    while (i < n) {
        uint16_t c = pt_tree->table[b->bitbuf >> (16 - 8)];
        if (c >= LHA_NT) {
            uint16_t mask = (uint16_t)(1U << (15 - 8));
            do {
                if (c >= 2 * LHA_NC) return false;
                c = (b->bitbuf & mask) ? pt_tree->right[c] : pt_tree->left[c];
                mask >>= 1;
            } while (c >= LHA_NT);
        }
        lha_fillbuf(b, pt_tree->len[c]);
        if (c <= 2) {
            int run = (c == 0) ? 1 : (c == 1) ? ((int)lha_getbits(b, 4) + 3) : ((int)lha_getbits(b, 9) + 20);
            while (--run >= 0 && i < n) c_tree->len[i++] = 0;
        } else {
            c_tree->len[i++] = (uint8_t)(c - 2);
        }
    }
    while (i < LHA_NC) c_tree->len[i++] = 0;
    return lha_make_table(LHA_NC, c_tree->len, 12, c_tree->table, c_tree->left, c_tree->right);
}

static uint16_t lha_decode_c(LhaBits *b, const LhaTree *c_tree, const LhaTree *pt_tree, uint32_t *blocksize) {
    if (*blocksize == 0) {
        *blocksize = lha_getbits(b, 16);
        /* Caller refills trees before calling decode_c */
    }
    (*blocksize)--;
    uint16_t j = c_tree->table[b->bitbuf >> (16 - 12)];
    if (j < LHA_NC) {
        lha_fillbuf(b, c_tree->len[j]);
    } else {
        lha_fillbuf(b, 12);
        while (j >= LHA_NC && j < 2 * LHA_NC) {
            j = (b->bitbuf & 0x8000U) ? c_tree->right[j] : c_tree->left[j];
            lha_fillbuf(b, 1);
        }
    }
    (void)pt_tree;
    return j;
}

static uint16_t lha_decode_p(LhaBits *b, const LhaTree *pt_tree, int np) {
    uint16_t j = pt_tree->table[b->bitbuf >> (16 - 8)];
    if (j < (uint16_t)np) {
        lha_fillbuf(b, pt_tree->len[j]);
    } else {
        lha_fillbuf(b, 8);
        while (j >= (uint16_t)np && j < 2 * LHA_NC) {
            j = (b->bitbuf & 0x8000U) ? pt_tree->right[j] : pt_tree->left[j];
            lha_fillbuf(b, 1);
        }
    }
    if (j != 0) {
        j = (uint16_t)((1U << (j - 1)) + lha_getbits(b, j - 1));
    }
    return j;
}

static bool lha_decode_lh456(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len, int dicbit) {
    int np = (dicbit == 13) ? 14 : (dicbit == 12) ? 14 : (dicbit + 1);
    int pbit = (dicbit >= 14) ? 5 : 4;
    uint32_t dicsize = 1U << dicbit;

    LhaBits b;
    b.src = src;
    b.src_len = src_len;
    b.src_pos = 0;
    b.bitbuf = 0;
    b.subbitbuf = 0;
    b.bitcount = 0;
    lha_fillbuf(&b, 16);

    LhaTree pt_tree, c_tree;
    memset(&pt_tree, 0, sizeof(pt_tree));
    memset(&c_tree, 0, sizeof(c_tree));

    uint32_t blocksize = 0;
    size_t out_pos = 0;
    while (out_pos < dst_len) {
        if (blocksize == 0) {
            blocksize = lha_getbits(&b, 16);
            if (!lha_read_pt_len(&b, &pt_tree, LHA_NT, 5, 3)) return false;
            if (!lha_read_c_len(&b, &c_tree, &pt_tree)) return false;
            if (!lha_read_pt_len(&b, &pt_tree, np, pbit, -1)) return false;
        }
        uint16_t c = lha_decode_c(&b, &c_tree, &pt_tree, &blocksize);
        if (c < 256) {
            dst[out_pos++] = (uint8_t)c;
        } else {
            uint32_t mlen = (uint32_t)c - 253U; /* threshold=3: 256 -> len 3 */
            uint32_t off = (uint32_t)lha_decode_p(&b, &pt_tree, np) + 1U;
            if (off > dicsize || out_pos + mlen > dst_len) return false;
            for (uint32_t k = 0; k < mlen; k++) {
                dst[out_pos] = (off <= out_pos) ? dst[out_pos - off] : (uint8_t)' ';
                out_pos++;
            }
        }
    }
    return true;
}

static bool walk_lha_buffer(const uint8_t *data, size_t size, HG_ArchiveFileCb cb, void *user) {
    size_t pos = 0;
    while (pos + 22 <= size && data[pos] != 0) {
        uint8_t lvl = data[pos + 20];
        if (!is_lha_method(data + pos + 2)) break;
        char method[6];
        memcpy(method, data + pos + 2, 5);
        method[5] = '\0';

        uint32_t skip_sz = 0, usz = 0;
        size_t hdr_total = 0, comp_sz = 0;
        char dirpath[512] = "";
        char filename[256] = "";

        if (lvl == 0 || lvl == 1) {
            size_t hsz = (size_t)data[pos] + 2U;
            if (pos + hsz > size) break;
            skip_sz = rd_le32(data + pos + 7);
            usz     = rd_le32(data + pos + 11);
            uint8_t fn_len = data[pos + 21];
            if (pos + 22 + fn_len <= pos + hsz) {
                size_t cp = (fn_len < sizeof(filename) - 1) ? fn_len : (sizeof(filename) - 1);
                memcpy(filename, data + pos + 22, cp);
                filename[cp] = '\0';
            }
            size_t ext_total = 0;
            if (lvl == 1) {
                size_t ep = pos + hsz - 2;
                while (ep + 2 <= size) {
                    uint16_t ext_sz = rd_le16(data + ep);
                    if (ext_sz == 0) { ep += 2; break; }
                    if (ep + ext_sz > size || ext_sz < 3) break;
                    uint8_t etype = data[ep + 2];
                    size_t dlen = ext_sz - 3U;
                    if (etype == 0x01) {
                        size_t cp = (dlen < sizeof(filename) - 1) ? dlen : (sizeof(filename) - 1);
                        memcpy(filename, data + ep + 3, cp);
                        filename[cp] = '\0';
                    } else if (etype == 0x02) {
                        size_t cp = (dlen < sizeof(dirpath) - 1) ? dlen : (sizeof(dirpath) - 1);
                        memcpy(dirpath, data + ep + 3, cp);
                        dirpath[cp] = '\0';
                    }
                    ext_total += ext_sz;
                    ep += ext_sz;
                }
            }
            hdr_total = hsz + ext_total;
            comp_sz = (skip_sz >= ext_total) ? (skip_sz - ext_total) : 0;
        } else if (lvl == 2) {
            uint16_t hsz2 = rd_le16(data + pos);
            if (hsz2 < 26 || pos + hsz2 > size) break;
            comp_sz = rd_le32(data + pos + 7);
            usz     = rd_le32(data + pos + 11);
            size_t ep = pos + 24;
            while (ep + 2 <= pos + hsz2) {
                uint16_t ext_sz = rd_le16(data + ep);
                if (ext_sz == 0) break;
                if (ep + ext_sz > pos + hsz2 || ext_sz < 3) break;
                uint8_t etype = data[ep + 2];
                size_t dlen = ext_sz - 3U;
                if (etype == 0x01) {
                    size_t cp = (dlen < sizeof(filename) - 1) ? dlen : (sizeof(filename) - 1);
                    memcpy(filename, data + ep + 3, cp);
                    filename[cp] = '\0';
                } else if (etype == 0x02) {
                    size_t cp = (dlen < sizeof(dirpath) - 1) ? dlen : (sizeof(dirpath) - 1);
                    memcpy(dirpath, data + ep + 3, cp);
                    dirpath[cp] = '\0';
                }
                ep += ext_sz;
            }
            hdr_total = hsz2;
        } else {
            break;
        }

        size_t pay_off = pos + hdr_total;
        size_t next_pos = (lvl == 1) ? (pos + (size_t)data[pos] + 2U + skip_sz) : (pay_off + comp_sz);
        if (pay_off + comp_sz > size) break;

        for (char *p = dirpath; *p; p++) {
            if ((uint8_t)*p == 0xFFU || *p == '\\') *p = '/';
        }
        for (char *p = filename; *p; p++) {
            if ((uint8_t)*p == 0xFFU || *p == '\\') *p = '/';
        }

        if (strcmp(method, "-lhd-") != 0 && filename[0] != '\0' && usz <= 64U * 1024U * 1024U) {
            char full[768];
            size_t dl = strlen(dirpath);
            if (dl > 0 && dirpath[dl - 1] != '/') snprintf(full, sizeof(full), "%s/%s", dirpath, filename);
            else if (dl > 0)                      snprintf(full, sizeof(full), "%s%s", dirpath, filename);
            else                                  snprintf(full, sizeof(full), "%s", filename);

            uint8_t *out = (uint8_t *)malloc(usz + 1);
            if (!out) return false;
            bool ok = false;
            if (strcmp(method, "-lh0-") == 0 && comp_sz >= usz) {
                memcpy(out, data + pay_off, usz);
                ok = true;
            } else if (strcmp(method, "-lh4-") == 0) {
                ok = lha_decode_lh456(data + pay_off, comp_sz, out, usz, 12);
            } else if (strcmp(method, "-lh5-") == 0) {
                ok = lha_decode_lh456(data + pay_off, comp_sz, out, usz, 13);
            } else if (strcmp(method, "-lh6-") == 0) {
                ok = lha_decode_lh456(data + pay_off, comp_sz, out, usz, 15);
            } else if (strcmp(method, "-lh7-") == 0) {
                ok = lha_decode_lh456(data + pay_off, comp_sz, out, usz, 16);
            }
            if (ok) {
                out[usz] = 0;
                bool cont = cb(full, out, usz, user);
                free(out);
                if (!cont) return true;
            } else {
                free(out);
            }
        }
        pos = next_pos;
    }
    return true;
}

/* =========================================================================
 * 4. AmigaDOS ADF Reader (OFS & FFS, 880KB DD & 1.76MB HD)
 * ========================================================================= */
static bool adf_extract_file_bytes(const uint8_t *adf, uint32_t num_secs, bool is_ffs,
                                   const uint8_t *hdr_sec, uint32_t fsize, uint8_t *out) {
    uint32_t pos = 0;
    const uint8_t *cur = hdr_sec;
    int guard = 0;
    while (cur && pos < fsize && guard++ < 4096) {
        /* data_blocks[0..71] at offsets 24..311 stored in reverse order: first block at slot 71 */
        uint32_t high_seq = rd_be32(cur + 8);
        if (high_seq > 72U) high_seq = 72U;
        for (uint32_t i = 0; i < high_seq && pos < fsize; i++) {
            uint32_t bsec = rd_be32(cur + 24 + (71U - i) * 4U);
            if (bsec == 0 || bsec >= num_secs) return false;
            const uint8_t *dsec = adf + (size_t)bsec * 512U;
            if (is_ffs) {
                uint32_t cp = ((fsize - pos) > 512U) ? 512U : (fsize - pos);
                memcpy(out + pos, dsec, cp);
                pos += cp;
            } else {
                if (rd_be32(dsec + 0) != 8U) return false; /* T_DATA = 8 */
                uint32_t dsz = rd_be32(dsec + 12);
                if (dsz > 488U) dsz = 488U;
                if (dsz > fsize - pos) dsz = fsize - pos;
                memcpy(out + pos, dsec + 24, dsz);
                pos += dsz;
            }
        }
        uint32_t ext_sec = rd_be32(cur + 504);
        if (ext_sec == 0 || ext_sec >= num_secs) break;
        cur = adf + (size_t)ext_sec * 512U;
    }
    return (pos == fsize);
}

static bool adf_walk_dir_block(const uint8_t *adf, uint32_t num_secs, bool is_ffs,
                               uint32_t dir_sec, const char *prefix, int depth,
                               HG_ArchiveFileCb cb, void *user) {
    if (depth > 16 || dir_sec >= num_secs) return true;
    const uint8_t *blk = adf + (size_t)dir_sec * 512U;
    for (int h = 0; h < 72; h++) {
        uint32_t entry_sec = rd_be32(blk + 24 + h * 4);
        int chain_guard = 0;
        while (entry_sec != 0 && entry_sec < num_secs && chain_guard++ < 1024) {
            const uint8_t *esec = adf + (size_t)entry_sec * 512U;
            if (rd_be32(esec + 0) != 2U) break; /* T_HEADER = 2 */
            int32_t sec_type = (int32_t)rd_be32(esec + 508);
            uint8_t nlen = esec[432];
            if (nlen > 30) nlen = 30;
            char name[32];
            memcpy(name, esec + 433, nlen);
            name[nlen] = '\0';

            if (name[0] != '\0') {
                char full[512];
                if (prefix[0]) snprintf(full, sizeof(full), "%s/%s", prefix, name);
                else           snprintf(full, sizeof(full), "%s", name);

                if (sec_type == 2) { /* ST_USERDIR */
                    if (!adf_walk_dir_block(adf, num_secs, is_ffs, entry_sec, full, depth + 1, cb, user)) {
                        return false;
                    }
                } else if (sec_type == -3) { /* ST_FILE */
                    uint32_t fsize = rd_be32(esec + 324);
                    if (fsize <= 16U * 1024U * 1024U) {
                        uint8_t *fbuf = (uint8_t *)malloc(fsize + 1);
                        if (!fbuf) return false;
                        if (adf_extract_file_bytes(adf, num_secs, is_ffs, esec, fsize, fbuf)) {
                            fbuf[fsize] = 0;
                            bool cont = cb(full, fbuf, fsize, user);
                            free(fbuf);
                            if (!cont) return false;
                        } else {
                            free(fbuf);
                        }
                    }
                }
            }
            entry_sec = rd_be32(esec + 496); /* hash_chain */
        }
    }
    return true;
}

static bool walk_adf_buffer(const uint8_t *data, size_t size, HG_ArchiveFileCb cb, void *user) {
    if (!data || size < 512 * 1760 || memcmp(data, "DOS", 3) != 0) return false;
    bool is_ffs = ((data[3] & 1U) != 0);
    uint32_t num_secs = (uint32_t)(size / 512U);
    uint32_t root_sec = num_secs / 2U;
    if (root_sec >= num_secs) return false;
    const uint8_t *rblk = data + (size_t)root_sec * 512U;
    if (rd_be32(rblk + 0) != 2U || (int32_t)rd_be32(rblk + 508) != 1) return false; /* T_HEADER, ST_ROOT */
    adf_walk_dir_block(data, num_secs, is_ffs, root_sec, "", 0, cb, user);
    return true;
}

/* =========================================================================
 * Public Entrypoints
 * ========================================================================= */
bool hg_archive_walk_buffer(HG_ArchiveType type, const uint8_t *data, size_t size,
                            HG_ArchiveFileCb cb, void *user) {
    if (!data || !cb) return false;
    if (type == HG_ARC_UNKNOWN) type = hg_archive_detect(data, size, NULL);
    switch (type) {
        case HG_ARC_ISO: return walk_iso_buffer(data, size, cb, user);
        case HG_ARC_ZIP: return walk_zip_buffer(data, size, cb, user);
        case HG_ARC_LHA: return walk_lha_buffer(data, size, cb, user);
        case HG_ARC_ADF: return walk_adf_buffer(data, size, cb, user);
        default:         return false;
    }
}

bool hg_archive_walk_file(const char *path, HG_ArchiveType *out_type,
                          HG_ArchiveFileCb cb, void *user) {
    if (!path || !cb) return false;
    if (hg_archive_is_iso_file(path)) {
        if (out_type) *out_type = HG_ARC_ISO;
        return hg_archive_walk_iso_file(path, cb, user);
    }

    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (hg_fseek64(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    int64_t sz = hg_ftell64(f);
    if (sz <= 0 || sz > 512LL * 1024LL * 1024LL) { fclose(f); return false; }
    if (hg_fseek64(f, 0, SEEK_SET) != 0) { fclose(f); return false; }

    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return false; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (rd != (size_t)sz) { free(buf); return false; }

    HG_ArchiveType t = hg_archive_detect(buf, rd, path);
    if (out_type) *out_type = t;
    bool ok = (t != HG_ARC_UNKNOWN) ? hg_archive_walk_buffer(t, buf, rd, cb, user) : false;
    free(buf);
    return ok;
}
