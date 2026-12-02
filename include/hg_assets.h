#ifndef HG_ASSETS_H
#define HG_ASSETS_H

#include "hg_config.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Resolve and load a relative Amiga path (e.g. "Maps/00.map", "Static/Static.dat").
 * Automatically strips "DF0:".."DF3:" prefixes, handles case-insensitive lookups,
 * and transparently unpacks RNC\x01 compressed files if unpack_rnc is true.
 * Caller must free(*out_data).
 */
bool hg_asset_load(const HG_Config *cfg, const char *amiga_path, bool unpack_rnc,
                   uint8_t **out_data, size_t *out_size);

/* Resolve and load a cr_decrunch compressed character/monster file
 * (e.g. "CharactersGfx/Cheule.gfx", "MonstersGfx/Monster01.gfx").
 * Caller must free(*out_data).
 */
bool hg_asset_load_cr(const HG_Config *cfg, const char *amiga_path,
                      uint8_t **out_data, size_t *out_size);

/* Run comprehensive self-test verifying RNC1 & CR decompression across
 * both AGA/CD32 and WHDLoad OCS/ECS asset trees.
 */
int hg_assets_run_selftest(const HG_Config *cfg);

/* Compute canonical 64-bit FNV-1a fingerprint over active edition + core data/maps
 * so online multiplayer peers can verify identical datasets before game start. */
uint64_t hg_assets_compute_hash(const HG_Config *cfg);

#endif /* HG_ASSETS_H */
