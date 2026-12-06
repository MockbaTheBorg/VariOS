/* Minimoog waves of the VCV Rack module "Model V" (_MaugOsc), one sample at a time. Jumps are band-limited
 * with a minimum-phase BLEP as in Model V; slope corners (not corrected there) with a two-point polyBLAMP.
 * Pulse widths can move (PWM). */
#ifndef MAUG_H
#define MAUG_H

#include "mblep.h"

enum { MW_TRI, MW_SHARK, MW_SAW, MW_SQUARE, MW_WIDE, MW_NARROW, MW_INVSAW };
#define MAUG_HP_C   701.8736f           /* 1 / (pi * 20 Hz / 44100): the pulses' high-pass */

struct maug {
    float buf[32];                      /* BLEP residuals still to be added */
    int pos, high;                      /* high: state of the pulse comparator */
    float xs, ys;                       /* pulse high-pass */
};

static inline void maug_reset(struct maug *m, float ph)
{
    for (int i = 0; i < 32; i++) m->buf[i] = 0.0f;
    m->pos = 0;
    m->high = ph < 0.5f;
    m->xs = m->ys = 0.0f;
}

/* a jump of x that happened t samples before this one (0 <= t < 1) */
static __attribute__((noinline)) void maug_blep(struct maug *m, float t, float x)
{
    float f = t * 32.0f;
    int k = (int)f;
    if (k < 0) k = 0;
    if (k > 31) k = 31;
    f -= (float)k;
    const float *a = mblep[k], *b = mblep[k + 1];
    int pos = m->pos;
    for (int j = 0; j < 32; j++) m->buf[(pos + j) & 31] += x * (a[j] + f * (b[j] - a[j]));
}

/* slope change `jump` (per cycle) at phase `at` */
static inline float maug_blamp(float ph, float inc, float at, float jump)
{
    float u = ph - at;
    if (u >= 0.5f) u -= 1.0f;
    else if (u < -0.5f) u += 1.0f;
    float d = __builtin_fabsf(u);
    if (d >= inc) return 0.0f;
    float r = 1.0f - d / inc;
    return jump * inc * r * r * r * (1.0f / 6);
}

static inline float maug_curve(float x) { return (3.0f + x * (-9.0f + 5.0f * x)) / (3.0f - 2.0f * x); }

/* the uncorrected waves, phase 0..1 */
static inline float maug_tri(float p)
{
    float x = p + 0.25f;
    if (x >= 1.0f) x -= 1.0f;
    float u = 2.0f * x;
    return x >= 0.5f ? maug_curve(u - 1.0f) : -maug_curve(u);
}
static inline float maug_shark(float p)
{
    float b = (p < 0.5f ? 1.0f : 3.0f) - 4.0f * p;
    float c = (b * b - 1.0f) * (1.0f / 7);
    return p < 0.5f ? 3.0f * p - 1.0f - c : b + c;
}
static inline float maug_saw(float p)
{
    float x = p + 0.5f;
    if (x >= 1.0f) x -= 1.0f;
    return -maug_curve(x);
}

/* One sample. *phase advances by inc (clamped by the caller to 1e-6..0.35); pw (0.02..0.98) matters for the
 * three pulse waves only. wave should be a constant where this is called, so the switch disappears. */
static inline __attribute__((always_inline)) float maug_sample(struct maug *m, int wave, float *phase, float inc,
                                                               float pw)
{
    float ph = *phase + inc, y;
    if (ph >= 1.0f) ph -= 1.0f;
    *phase = ph;
    float since_half = ph - 0.5f;
    int half = since_half >= 0.0f && since_half < inc;

    switch (wave) {
    case MW_TRI:
        return maug_tri(ph) + maug_blamp(ph, inc, 0.25f, -20.0f / 3) + maug_blamp(ph, inc, 0.75f, 20.0f / 3);
    case MW_SHARK:
        if (half) maug_blep(m, since_half / inc, 0.5f);
        y = maug_shark(ph) + maug_blamp(ph, inc, 0.5f, -7.0f) + maug_blamp(ph, inc, 0.0f, 7.0f);
        break;
    case MW_SAW:
    case MW_INVSAW:
        if (half) maug_blep(m, since_half / inc, -2.0f);
        y = maug_saw(ph) + maug_blamp(ph, inc, 0.5f, 4.0f / 3);
        break;
    default:
        if (ph < inc) {                         /* the cycle wrapped */
            if (m->high) {                      /* the falling edge fell between the last sample and the wrap */
                float t = (ph + 1.0f - pw) / inc;
                maug_blep(m, mx_min(t, 0.999f), -2.0f);
            }
            maug_blep(m, ph / inc, 2.0f);
            m->high = 1;
        }
        if (m->high && ph >= pw) {
            maug_blep(m, mx_min((ph - pw) / inc, 0.999f), -2.0f);
            m->high = 0;
        }
        y = m->high ? 1.0f : -1.0f;
        break;
    }
    y += m->buf[m->pos];
    m->buf[m->pos] = 0.0f;
    m->pos = (m->pos + 1) & 31;
    if (wave == MW_INVSAW) return -y;
    if (wave >= MW_SQUARE && wave <= MW_NARROW) {
        float low = (y + m->xs - m->ys * (1.0f - MAUG_HP_C)) * (1.0f / (1.0f + MAUG_HP_C));
        m->xs = y;
        m->ys = low;
        y = (y - low) * 0.95f;
        if (wave == MW_WIDE) y -= 0.4f;         /* Model V's offsets: they change how the filter clips */
        if (wave == MW_NARROW) y -= 0.6f;
    }
    return y;
}

#endif
