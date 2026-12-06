/* Internals shared by store.c, sf2.c and sfz.c. Integer code only: no float, no libc, and no division by a
 * non-constant (use ms_udiv). Never read multi-byte values through casted pointers: SH-4 traps on
 * unaligned access. */
#ifndef MODSF2_LOADER_H
#define MODSF2_LOADER_H

#include "modsf2.h"
#include "fs.h"

/* sample memory: a bump allocator over one large block */
void *ms_alloc(uint32_t bytes);                 /* 4-byte aligned, 0 = full */
uint32_t ms_mark(void);
void ms_release(uint32_t mark);

uint32_t ms_udiv(uint32_t n, uint32_t d);
int32_t ms_log2_q16(uint32_t x);                /* x >= 1 */
int ms_cents(uint32_t num, uint32_t den);       /* 1200 * log2(num / den) */

/* strings */
int ms_len(const char *s);
void ms_copy(char *to, const char *from, int size);     /* always NUL terminated */
void ms_append(char *to, const char *from, int size);
int ms_lower(int c);
int ms_has_ext(const char *name, const char *ext);      /* case-insensitive, ext includes the dot */
void ms_zero(void *p, uint32_t n);
void ms_bytes(void *to, const void *from, uint32_t n);

static inline uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static inline int32_t sle16(const uint8_t *p) { return (int16_t)le16(p); }
static inline uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

/* file reading with a position that is tracked here; seek falls back to reading forward */
struct ms_stream { int fd; uint8_t is_open; uint32_t pos; char path[MS_PATH]; };
int ms_open(struct ms_stream *s, const char *path);             /* 0 = ok */
int ms_read(struct ms_stream *s, void *buf, uint32_t n);        /* 0 = all of n read */
int ms_goto(struct ms_stream *s, uint32_t pos);                 /* 0 = ok */
void ms_close(struct ms_stream *s);

/* progress of the running load; returns non-zero when a newer request cancels it */
int ms_progress(uint32_t done, uint32_t total);
void ms_fail(const char *why);                  /* sets ms_error */

#define MS_CANCEL 1                             /* returned by the load functions */
#define MS_FAILED (-1)

void ms_region_defaults(struct ms_region *r);

/* sf2.c: open reads the preset list (kept in sample memory while the file is open) */
int sf2_open(const char *path, int *npresets);
int sf2_load(int preset, int *nregions);
void sf2_preset_name(int preset, char *out);
void sf2_preset_number(int preset, int *bank, int *program);

/* sfz.c: one file = one preset */
int sfz_load(const char *path, int *nregions);

#endif
