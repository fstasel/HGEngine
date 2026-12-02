#ifndef HG_PNG_H
#define HG_PNG_H

#include <stdint.h>
#include <stdbool.h>

/* Write a 32-bit ARGB8888 (0xAARRGGBB) buffer to a PNG file (uncompressed zlib blocks + CRC32/Adler32). */
bool hg_write_png_argb(const char *filepath, const uint32_t *argb, int width, int height);

#endif /* HG_PNG_H */
