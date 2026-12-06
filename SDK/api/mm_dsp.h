/* The modulation matrix of mm.h, sound side (float: render task only). Everything runs at control points: the
 * instrument calls mm_voice_step() once per `step` samples per voice, adds up the slots with mm_sum() and applies
 * the sums to its own destinations. */
#ifndef VA_MM_DSP_H
#define VA_MM_DSP_H

#include <stdint.h>
#include "mm.h"

enum { MM_E_IDLE, MM_E_ATTACK, MM_E_DECAY, MM_E_RELEASE };

struct mm_set {
    struct { float a_coef, a_base, d_coef, s; } env[MM_NENV];
    int n;                                          /* slots in use */
    uint8_t src[MM_NSLOTS], dst[MM_NSLOTS];
    float amt[MM_NSLOTS];
    unsigned srcmask, dstmask;                      /* sources and destinations in use */
};
struct mm_voice { float level[MM_NENV]; uint8_t state[MM_NENV]; };

static inline float mm_exp_neg(float y)             /* exp(-y), y >= 0 */
{
    if (y >= 40.0f) return 0.0f;
    float x = y * (1.0f / 16);
    x = 1.0f - x * (1.0f - x * (0.5f - x * (1.0f / 6 - x * (1.0f / 24 - x * (1.0f / 120)))));
    if (x < 0.0f) return 0.0f;
    x *= x; x *= x; x *= x;
    return x * x;
}

static inline float mm_env_coef(int knob, float ln, int step, float rate)
{
    float u = knob * (1.0f / 127);
    float samples = u / (1.0f + (1.0f - u) * 6.0f) * 15.0f * rate;
    return samples < (float)step ? 0.0f : mm_exp_neg(ln * (float)step / samples);
}

/* v: the instrument's values of the matrix parameters (MM_COUNT of them); pitch: mask of the destinations that are
 * pitches (finer near the centre, +-2 octaves at the ends); other amounts are -1..1 */
static inline void mm_params(struct mm_set *m, const volatile uint8_t *v, unsigned pitch, int step, float rate)
{
    for (int k = 0; k < MM_NENV; k++) {
        float s = v[3 * k + 2] * (1.0f / 127);
        s = s / (1.0f + (1.0f - s) * 6.0f);
        m->env[k].s = s;
        m->env[k].a_coef = mm_env_coef(v[3 * k], 1.4663371f, step, rate);
        m->env[k].a_base = 1.3f * (1.0f - m->env[k].a_coef);
        m->env[k].d_coef = mm_env_coef(v[3 * k + 1], 9.2104404f, step, rate);
    }
    m->n = 0;
    m->srcmask = m->dstmask = 0;
    for (int i = 0; i < MM_NSLOTS; i++) {
        int src = v[MM_SLOT + 3 * i], dst = v[MM_SLOT + 3 * i + 1];
        float a = (v[MM_SLOT + 3 * i + 2] - 64) * (1.0f / 63);
        a = a < -1.0f ? -1.0f : a > 1.0f ? 1.0f : a;
        if (src == MM_S_OFF || src >= MM_NSRC || a == 0.0f) continue;
        if (pitch & (1u << dst)) a = a * __builtin_fabsf(a) * 2.0f;
        m->src[m->n] = (uint8_t)src;
        m->dst[m->n] = (uint8_t)dst;
        m->amt[m->n] = a;
        m->n++;
        m->srcmask |= 1u << src;
        m->dstmask |= 1u << dst;
    }
}

static inline void mm_trigger(struct mm_voice *v)
{
    for (int k = 0; k < MM_NENV; k++) v->state[k] = MM_E_ATTACK;
}

static inline void mm_kill(struct mm_voice *v)
{
    for (int k = 0; k < MM_NENV; k++) { v->state[k] = MM_E_IDLE; v->level[k] = 0.0f; }
}

/* advances the envelopes by one control step and puts their levels into src[]; gate 0 releases (release = decay) */
static inline void mm_voice_step(const struct mm_set *m, struct mm_voice *v, int gate, float *src)
{
    for (int k = 0; k < MM_NENV; k++) {
        float x = v->level[k];
        int state = v->state[k];
        if (!gate && (state == MM_E_ATTACK || state == MM_E_DECAY)) state = MM_E_RELEASE;
        if (state == MM_E_ATTACK) {
            x = m->env[k].a_base + x * m->env[k].a_coef;
            if (x >= 1.0f) { x = 1.0f; state = MM_E_DECAY; }
        } else if (state == MM_E_DECAY) {
            x = m->env[k].s + (x - m->env[k].s) * m->env[k].d_coef;
        } else if (state == MM_E_RELEASE) {
            x *= m->env[k].d_coef;
            if (x < 1e-4f) { x = 0.0f; state = MM_E_IDLE; }
        }
        v->level[k] = x;
        v->state[k] = (uint8_t)state;
        src[MM_S_ENVA + k] = x;
    }
}

static inline void mm_sum(const struct mm_set *m, const float *src, float *sum, int ndst)
{
    for (int d = 0; d < ndst; d++) sum[d] = 0.0f;
    for (int n = 0; n < m->n; n++)
        if (m->dst[n] < ndst) sum[m->dst[n]] += m->amt[n] * src[m->src[n]];
}

/* the general LFO of synths that have none: -1..1, triangle or square */
static inline float mm_lfo(float *phase, float inc, int square)
{
    float ph = *phase + inc;
    if (ph >= 1.0f) ph -= 1.0f;
    *phase = ph;
    if (square) return ph < 0.5f ? 1.0f : -1.0f;
    return ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
}

#endif
