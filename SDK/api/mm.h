/* The modulation matrix of the Model-* synths: 6 slots (source, destination, amount) and 3 envelopes (A, D, S).
 * This file is the integer side (parameter table, pages, value display); mm_dsp.h is the sound side.
 * MOD-CZ, D and W have their own, older copy of the same matrix. */
#ifndef VA_MM_H
#define VA_MM_H

#include "ui.h"
#include "nrpn.h"

/* sources, the same in every synth */
enum { MM_S_OFF, MM_S_ENVA, MM_S_ENVB, MM_S_ENVC, MM_S_FENV, MM_S_LENV, MM_S_LFO, MM_S_VEL, MM_S_WHEEL, MM_S_AFTER,
       MM_S_EXPR, MM_S_KEY, MM_NSRC };
#define MM_NSLOTS       6
#define MM_NENV         3
#define MM_SLOT         (3 * MM_NENV)               /* offset of slot 1 from the first matrix parameter */
#define MM_COUNT        (MM_SLOT + 3 * MM_NSLOTS)   /* matrix parameters, contiguous in the instrument */
#define MM_NPAGES       (MM_NENV + MM_NSLOTS)
/* controllers: envelopes CC 105-113, slots NRPN 0-17; the general LFO of synths without one: NRPN 18, 19 */
#define MM_NRPN_LFO     18

extern const char *const va_mm_src_names[MM_NSRC];
void va_mm_format(int offset, int value, char *out);    /* offset from the first matrix parameter */

#define MM_ENV_(p, cc, f) \
    [p] = { "Att", cc, 0, 6, f, 0 }, [(p) + 1] = { "Dec", (cc) + 1, 0, 64, f, 0 }, \
    [(p) + 2] = { "Sus", (cc) + 2, 0, 89, f, 0 }
#define MM_SLOT_(first, n, fname, f, dsts, ndst) \
    [(first) + MM_SLOT + 3 * (n)] = { "Src", VA_NRPN(3 * (n)), MM_NSRC, 0, fname, va_mm_src_names }, \
    [(first) + MM_SLOT + 3 * (n) + 1] = { "Dest", VA_NRPN(3 * (n) + 1), ndst, 0, fname, dsts }, \
    [(first) + MM_SLOT + 3 * (n) + 2] = { "Amt", VA_NRPN(3 * (n) + 2), 0, 64, f, 0 }
/* fname: the instrument's format code for choices; f: its code for va_mm_format() */
#define MM_PARAMS(first, fname, f, dsts, ndst) \
    MM_ENV_(first, 105, f), MM_ENV_((first) + 3, 108, f), MM_ENV_((first) + 6, 111, f), \
    MM_SLOT_(first, 0, fname, f, dsts, ndst), MM_SLOT_(first, 1, fname, f, dsts, ndst), \
    MM_SLOT_(first, 2, fname, f, dsts, ndst), MM_SLOT_(first, 3, fname, f, dsts, ndst), \
    MM_SLOT_(first, 4, fname, f, dsts, ndst), MM_SLOT_(first, 5, fname, f, dsts, ndst)

#define MM_P3_(t, a)    VA_PAGE(t, (uint8_t)(a), (uint8_t)((a) + 1), (uint8_t)((a) + 2))
#define MM_PAGES(first) \
    MM_P3_("ENV A", first), MM_P3_("ENV B", (first) + 3), MM_P3_("ENV C", (first) + 6), \
    MM_P3_("SLOT 1", (first) + 9), MM_P3_("SLOT 2", (first) + 12), MM_P3_("SLOT 3", (first) + 15), \
    MM_P3_("SLOT 4", (first) + 18), MM_P3_("SLOT 5", (first) + 21), MM_P3_("SLOT 6", (first) + 24)

#endif
