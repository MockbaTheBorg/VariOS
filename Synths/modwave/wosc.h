/* MOD-WAVE oscillators: single cycles, looped samples and one-shots (waves.h). Float, render only. */
#ifndef MODWAVE_OSC_H
#define MODWAVE_OSC_H

#include "waves.h"

#define MW_SCALE    (1.0f / 32768.0f)
#define MW_STEP_MAX 32.0f           /* frames per output sample: five octaves above the root */

/* one oscillator of a voice: samples keep their own position, single cycles use the voice's free-running phase */
struct mw_pos { uint32_t at; float frac; };

/* frames per cycle of the root pitch */
static inline float mw_period(const struct mw_wave *w)
{
    if (w->period) return (float)w->period;
    return (float)w->rate * (1.0f / 440) * fexp2(((float)w->note_q8 * (1.0f / 256) - 69.0f) * (-1.0f / 12));
}

/* the octave table whose harmonics stay below half the sample rate at inc cycles per sample */
static inline int mw_level(float inc)
{
    int level = 0;
    for (float step = inc * (float)(1 << MW_BITS); step > 1.0f && level < MW_MIPS - 1; step *= 0.5f) level++;
    return level;
}

static inline float mw_cycle(const int16_t *t, float size, float *phase, float inc)
{
    float ph = *phase + inc;
    if (ph >= 1.0f) ph -= 1.0f;
    *phase = ph;
    float x = ph * size;
    int i = (int)x;
    float a = (float)t[i];
    return (a + ((float)t[i + 1] - a) * (x - (float)i)) * MW_SCALE;
}

/* Which octave copies a sample plays from at `step` frames per output sample: octave k at a step of 1..2, and how
 * much of octave k + 1 is mixed in. Octave k alone up to a step of 1 (nothing folds back); then a crossfade, done
 * at 1.5, where octave k + 1 still reaches 0.75 of half the rate. What octave k folds back meanwhile lands above
 * a quarter of the rate, and it is faded down while it moves lower. */
struct mw_lv { int k; float mix; };

static inline struct mw_lv mw_sample_level(const struct mw_wave *w, float step)
{
    struct mw_lv l = { 0, 0.0f };
    while (step >= 2.0f && l.k < w->levels - 1) { step *= 0.5f; l.k++; }
    if (step > 1.0f && l.k < w->levels - 1) l.mix = step >= 1.5f ? 1.0f : 2.0f * (step - 1.0f);
    return l;
}

/* octave k at frame at + frac of the data */
static inline float mw_read(const struct mw_wave *w, int k, uint32_t at, float frac)
{
    const int16_t *d = w->mip[k];
    uint32_t i = at >> k;
    static const float inv[MW_SMIPS] = { 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.03125f };
    float f = k ? ((float)(at & ((1u << k) - 1)) + frac) * inv[k] : frac;
    float a = (float)d[i];
    return a + ((float)d[i + 1] - a) * f;
}

static inline float mw_sample(const struct mw_wave *w, struct mw_pos *p, float step, struct mw_lv l)
{
    uint32_t at = p->at;
    if (at >= w->len) {
        if (w->kind != MW_LOOP) return 0.0f;                    /* a one-shot is over */
        uint32_t span = w->len - w->loop;
        do at -= span; while (at >= w->len);
        p->at = at;
    }
    float y = mw_read(w, l.k, at, p->frac);
    if (l.mix != 0.0f) y += (mw_read(w, l.k + 1, at, p->frac) - y) * l.mix;
    y *= MW_SCALE;
    float f = p->frac + step;
    int whole = (int)f;
    p->at = at + (uint32_t)whole;
    p->frac = f - (float)whole;
    return y;
}

/* a block of one oscillator added into out (mult: per-sample pitch factors, or 0); returns the last raw output */
static __attribute__((noinline)) float mw_add(const struct mw_wave *w, struct mw_pos *p, float *phase, float inc,
                                              float level, const float *mult, float *out)
{
    float y = 0.0f;
    float first = mult ? inc * mult[0] : inc;
    if (w->kind == MW_CYCLE) {
        int k = mw_level(first);
        const int16_t *t = w->mip[k];
        float size = (float)((1 << MW_BITS) >> k);
        if (!mult) inc = clampf(inc, 1e-6f, 0.35f);
        for (int i = 0; i < N; i++) {
            y = mw_cycle(t, size, phase, mult ? clampf(inc * mult[i], 1e-6f, 0.35f) : inc);
            out[i] += level * y;
        }
    } else if (w->kind != MW_EMPTY) {
        float period = mw_period(w), step = clampf(inc * period, 0.0f, MW_STEP_MAX);
        struct mw_lv l = mw_sample_level(w, clampf(first * period, 0.0f, MW_STEP_MAX));
        for (int i = 0; i < N; i++) {
            y = mw_sample(w, p, mult ? clampf(inc * mult[i] * period, 0.0f, MW_STEP_MAX) : step, l);
            out[i] += level * y;
        }
    }
    return y;
}

/* one sample, for oscillator 3 as a modulation source */
static inline float mw_one(const struct mw_wave *w, struct mw_pos *p, float *phase, float inc)
{
    if (w->kind == MW_CYCLE) {
        int k = mw_level(inc);
        return mw_cycle(w->mip[k], (float)((1 << MW_BITS) >> k), phase, clampf(inc, 1e-6f, 0.35f));
    }
    if (w->kind == MW_EMPTY) return 0.0f;
    float step = clampf(inc * mw_period(w), 0.0f, MW_STEP_MAX);
    return mw_sample(w, p, step, mw_sample_level(w, step));
}

#endif
