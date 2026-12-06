/* MOD-ARP oscillators: sawtooth and pulse of one VCO, band-limited with the minimum-phase BLEP of MOD-MOOG
 * (../modcz/mblep.h), and hard sync of VCO 2 to VCO 1. Saw and pulse keep their own residual buffers, so the
 * mixer, the ring modulator and the S/H mixer can take either wave from the same oscillator. The ring modulator
 * (ovco_ring) is a pulse of its own: it flips at every pulse edge of either VCO and gets its own BLEPs there. */
#ifndef ODYOSC_H
#define ODYOSC_H

#include "../modcz/mblep.h"

struct ovco {
    float ph;                           /* 0..1 */
    int high;                           /* pulse state: high while ph < pw */
    int pos;                            /* read position of both residual buffers */
    float saw[32], pls[32];             /* BLEP residuals still to be added */
    float rng[32];                      /* ring modulator residuals (used in VCO 1 only) */
    int ne;                             /* pulse edges in this sample, in time order */
    float et[6], ex[6];                 /* their times (samples before the current one) and jumps */
};

static inline void ovco_reset(struct ovco *o, float ph)
{
    for (int i = 0; i < 32; i++) o->saw[i] = o->pls[i] = o->rng[i] = 0.0f;
    o->ne = 0;
    o->ph = ph;
    o->high = 0;                        /* the first step decides */
    o->pos = 0;
}

/* a jump of x that happened t samples before this one (0 <= t < 1) */
static __attribute__((noinline)) void ovco_blep(float *buf, int pos, float t, float x)
{
    float f = t * 32.0f;
    int k = (int)f;
    if (k < 0) k = 0;
    if (k > 31) k = 31;
    f -= (float)k;
    const float *a = mblep[k], *b = mblep[k + 1];
    for (int j = 0; j < 32; j++) buf[(pos + j) & 31] += x * (a[j] + f * (b[j] - a[j]));
}

static inline float ovco_t(float t) { return t < 0.0f ? 0.0f : t > 0.999f ? 0.999f : t; }

/* a pulse edge: its BLEP, and a note of it for the ring modulator */
static inline __attribute__((always_inline)) void ovco_edge(struct ovco *o, float t, float x)
{
    ovco_blep(o->pls, o->pos, t, x);
    if (o->ne < 6) { o->et[o->ne] = t; o->ex[o->ne] = x; o->ne++; }
}

/* Moves the phase on by d (< 1), a stretch that ends `tend` samples before the current sample, at a speed of
 * inc per sample. Records the saw and pulse jumps on the way. Returns the time of a wrap (samples before the
 * current one) or -1. */
static inline __attribute__((always_inline)) float ovco_advance(struct ovco *o, float d, float tend, float inc,
                                                                float pw, int saw, int pls)
{
    float ph = o->ph + d, wrap = -1.0f;
    float rinc = 0.0f;                  /* 1 / inc, only when an edge needs it: a divide is slow on the SH-4 */
    if (ph >= 1.0f) {
        rinc = 1.0f / inc;
        ph -= 1.0f;
        wrap = tend + ph * rinc;
        if (saw) ovco_blep(o->saw, o->pos, ovco_t(wrap), -2.0f);
        if (pls) {
            if (o->high) {                  /* the falling edge came first, in this stretch */
                float t = tend + (ph + 1.0f - pw) * rinc;
                ovco_edge(o, ovco_t(t > wrap ? t : wrap), -2.0f);
            }
            ovco_edge(o, ovco_t(wrap), 2.0f);
            o->high = 1;
        }
    }
    if (pls && o->high && ph >= pw) {
        if (wrap < 0.0f) rinc = 1.0f / inc;
        float t = tend + (ph - pw) * rinc;
        if (wrap >= 0.0f && t > wrap) t = wrap;
        ovco_edge(o, ovco_t(t), -2.0f);
        o->high = 0;
    } else if (pls && !o->high && ph < pw && wrap < 0.0f) {
        /* the width moved past the phase (PWM): rise now */
        ovco_edge(o, 0.0f, 2.0f);
        o->high = 1;
    }
    o->ph = ph;
    return wrap;
}

/* Restart at phase 0, `t` samples before the current one (hard sync). Call between two ovco_advance()s. */
static inline __attribute__((always_inline)) void ovco_sync(struct ovco *o, float t, int saw, int pls)
{
    if (saw && o->ph > 0.0f) ovco_blep(o->saw, o->pos, ovco_t(t), -2.0f * o->ph);
    if (pls && !o->high) { ovco_edge(o, ovco_t(t), 2.0f); o->high = 1; }
    o->ph = 0.0f;
}

/* The corrected waves at the current sample; then the buffers move on. Call once per sample. */
static inline __attribute__((always_inline)) void ovco_out(struct ovco *o, float *saw, float *pls)
{
    int pos = o->pos;
    *saw = 2.0f * o->ph - 1.0f + o->saw[pos];
    *pls = (o->high ? 1.0f : -1.0f) + o->pls[pos];
    o->saw[pos] = o->pls[pos] = o->rng[pos] = 0.0f;
    o->pos = (pos + 1) & 31;
    o->ne = 0;
}

/* Ring modulator -(pulse of a) * (pulse of b), band-limited. Call after both ovco_advance()s and before
 * ovco_out(a): it walks the pulse edges of this sample of both VCOs in time order. An edge of x in one pulse is
 * an edge of -x times the other pulse (at that moment) in the product. */
static inline __attribute__((always_inline)) float ovco_ring(struct ovco *a, struct ovco *b)
{
    float sa = a->high ? 1.0f : -1.0f, sb = b->high ? 1.0f : -1.0f;
    float ya = -sa * sb;                /* the naive product at the end of the sample */
    for (int i = 0; i < a->ne; i++) sa -= a->ex[i];      /* back to the start of the sample */
    for (int i = 0; i < b->ne; i++) sb -= b->ex[i];
    int i = 0, j = 0;
    while (i < a->ne || j < b->ne) {    /* larger t = earlier */
        if (j >= b->ne || (i < a->ne && a->et[i] >= b->et[j])) {
            ovco_blep(a->rng, a->pos, a->et[i], -a->ex[i] * sb);
            sa += a->ex[i++];
        } else {
            ovco_blep(a->rng, a->pos, b->et[j], -b->ex[j] * sa);
            sb += b->ex[j++];
        }
    }
    return ya + a->rng[a->pos];
}

#endif
