#ifndef HG_TURKISH_PACK_H
#define HG_TURKISH_PACK_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Install Demoteam's clean-room Turkish localization overlays (.tur files)
 * into `<assets_dir>/`, patching user-supplied Characters.dat & GameFast.dat
 * into Characters.tur & Items.tur while preserving original binary stats. */
bool hg_turkish_pack_install(const char *assets_dir);

/* Generate Characters.tur (3264 B) on the fly from user's Characters.dat */
bool hg_turkish_build_characters(const uint8_t *chars_dat, size_t chars_sz, uint8_t out_tur[3264]);

/* Generate Items.tur (32604 B) on the fly from user's GameFast.dat+103308 or Items base */
bool hg_turkish_build_items(const uint8_t *items_base_32604, uint8_t out_tur[32604]);

#endif /* HG_TURKISH_PACK_H */
