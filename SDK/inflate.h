#ifndef BARE_INFLATE_H
#define BARE_INFLATE_H
#include <stdint.h>
/* Unpack a zlib stream (RFC 1950 / 1951). Returns 0 and the length and Adler-32 if the stream is whole and its
 * checksum matches; a negative number otherwise. Never reads past src + src_max or writes past dst + dst_max. */
int zlib_unpack(const volatile uint8_t *src, uint32_t src_max, uint8_t *dst, uint32_t dst_max,
                uint32_t *length, uint32_t *adler);
#endif
