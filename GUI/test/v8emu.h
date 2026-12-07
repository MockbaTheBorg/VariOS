/* A VariOS-8 as seen over USB MIDI, for tests: Roland exclusive (model 00 6D, device 10H) on Setup (01 00 00 00),
 * the temporary patch (10 00 00 00) and the 128 user patches (20 nn 00 00); bank select and program change on
 * channel 1. v8_init_303 makes it a VariOS 303 instead: the same model ID and Setup, its patch blocks at 00 10 00.
 * Like the unit, a data request is answered with the one block it starts in (Setup, Patch Common,
 * Patch Effect or Patch Tone), cut at that block's end, whatever size was asked. */
#ifndef V8EMU_H
#define V8EMU_H

#include <stdint.h>

#define V8_PATCH    (9 * 128)                   /* block k of a patch at offset 128 k (VariOS-8: 3, 303: 9) */
#define V8_USER     128

struct v8 {
    int tb303;                                  /* 1: a VariOS 303 (blocks 00 10 .. 00 18: common, effect, tone,
                                                 * patterns 1-6), else a VariOS-8 (00 00 .. 00 02) */
    uint8_t setup[9];                           /* bank select MSB, LSB, program, master tune (4), clock, channel */
    uint8_t temp[V8_PATCH];
    uint8_t user[V8_USER][V8_PATCH];
    int msb, lsb;
    int writes, requests, silent;
};

void v8_init(struct v8 *u);
void v8_init_303(struct v8 *u);
void v8_midi(struct v8 *u, const uint8_t *m, int n, void (*out)(void *user, const uint8_t *m, int n), void *user);
/* the size of patch block b (VariOS-8 0-2, 303 0-8) */
int v8_block_size(const struct v8 *u, int b);
void v8_set_name(uint8_t *patch, const char *name);
void v8_get_name(const uint8_t *patch, char *out);  /* 13 bytes, trailing spaces removed */

#endif
