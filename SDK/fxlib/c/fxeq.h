#ifndef FXEQ_H
#define FXEQ_H
/* Roland's shelving equalizer coefficients (VariOS-8 1.20: low shelf sub_8C02A280, high shelf sub_8C02A430),
 * bit-exact, integer only. Used by most multi-effects' EQ, damping and pre-shift bands (fxlib/README.md). */
#include <stdint.h>

typedef struct { int16_t value; uint8_t shift; } fxl_coef;   /* shift: the word's shift select (0-3) */

/* freq: index 0-19 (low) or 0-8 (high); gain: -36..36 dB (negative = cut). Roland's three coefficients, in the
 * order its routines write them; which ESP words take them depends on the type (its parameter table). */
void fxl_low_shelf(int freq, int gain, fxl_coef c[3]);
void fxl_high_shelf(int freq, int gain, fxl_coef c[3]);

/* Roland's peaking equalizer (sub_8C02A8B0; single-precision float, as Roland's code): freq 0-26, q 0-5,
 * gain 0-30 (= dB + 15). Seven coefficients in Roland's word-table order (0 and 1 are equal, so are 2 and 4). */
void fxl_peak(int freq, int q, int gain, fxl_coef c[7]);

/* payload of host command 0x35 (coefficient write: the 10-bit fields of two words) for one coefficient */
uint32_t fxl_coef_payload(fxl_coef c);
#endif
