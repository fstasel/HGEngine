#ifndef HG_TABLES_H
#define HG_TABLES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Runtime-computed & user-asset-extracted tables (zero copyrighted static tables in source) */
extern uint8_t  g_audio_dist[1728];
extern int8_t   g_block_removal[67][8][4];
extern uint32_t g_sky_grad[5][44];
extern uint32_t g_planet_grad[5][44];
extern uint32_t g_mist_grad[5][44];

/* Initialize procedural audio attenuation, sky mist gradients, and fallback frustum/sky tables */
void hg_tables_init(void);

/* Reset tables back to clean procedural defaults (called when clearing cache or switching editions) */
void hg_tables_reset(void);

/* Extract occlusion & sky tables directly from user-supplied Amiga executable buffer
 * (supports both CD32/AGA uncompressed exe and WHDLoad/ADF RNC1-unpacked exe) */
bool hg_tables_extract_from_exe(const uint8_t *exe_buf, size_t exe_sz,
                                bool *out_found_occ, bool *out_found_sky);

/* Save / load extracted tables cache (<assets_root>/hg_tables.bin) */
bool hg_tables_save_file(const char *path);
bool hg_tables_load_file(const char *path);

#endif /* HG_TABLES_H */
