/* NRPN reception. A parameter's id (struct va_param.cc) is its controller number, or VA_NRPN2(msb, lsb) for an
 * NRPN. An NRPN is selected with CC 99 (MSB) / 98 (LSB) and set with CC 6 (data entry MSB, 0..127). A synth's own
 * parameters use MSB 0 (VA_NRPN(n)); MSB 1-3 are the standard effects block (fxstd.h). Integer code only. */
#ifndef VA_NRPN_H
#define VA_NRPN_H

#include <stdint.h>

#define VA_NRPN2(msb, lsb)  (128 + 128 * (msb) + (lsb))
#define VA_NRPN(n)          VA_NRPN2(0, n)
#define VA_NRPN_NONE        (-1)        /* not part of an NRPN: handle as an ordinary controller */
#define VA_NRPN_EATEN       (-2)

struct va_nrpn { uint8_t msb, lsb, active; };

/* returns VA_NRPN_NONE, VA_NRPN_EATEN, or the id of the parameter that value v sets */
static inline int va_nrpn(struct va_nrpn *s, int cc, int v)
{
    switch (cc) {
    case 99: s->msb = (uint8_t)v; s->active = 1; return VA_NRPN_EATEN;
    case 98: s->lsb = (uint8_t)v; s->active = 1; return VA_NRPN_EATEN;
    case 100: case 101: s->active = 0; return VA_NRPN_NONE;                 /* an RPN takes data entry back */
    case 6: if (!s->active) return VA_NRPN_NONE; return s->msb == 127 ? VA_NRPN_EATEN : VA_NRPN2(s->msb, s->lsb);
    case 38: return s->active ? VA_NRPN_EATEN : VA_NRPN_NONE;
    }
    return VA_NRPN_NONE;
}

#endif
