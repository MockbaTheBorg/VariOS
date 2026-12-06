/* Mod-VS signal processing shared by engine.c and dsp.c (float; render code only). */
#ifndef VSDSP_H
#define VSDSP_H

#include <stdint.h>
#include "varios.h"
#include "modvs.h"

#define N           VA_BLOCK_FRAMES
#define SR          ((float)VA_SAMPLE_RATE)
#define BLOCK_RATE  ((float)VA_SAMPLE_RATE / (float)N)
#define PI          3.14159265f
#define TWO_PI      6.28318531f
#define COMB_LEN    2048                /* comb / side band filter delay line, samples (lowest pitch 21.5 Hz) */
#define MAX_GRAINS  6

typedef union { float f; uint32_t u; } fbits;

/* 2^x, relative error < 4e-6 */
static inline float fexp2(float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 60.0f) x = 60.0f;
    int i = (int)(x + 64.5f) - 64;
    float f = x - (float)i;
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    fbits b;
    b.u = (uint32_t)(i + 127) << 23;
    return p * b.f;
}
static inline float db(float d) { return fexp2(d * 0.16609640f); }
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float fabsf_(float x) { return x < 0.0f ? -x : x; }
/* sin(2 pi x) for any x, error < 1e-3 */
static inline float fsin1(float x)
{
    x -= (float)(int)x;
    if (x < 0.0f) x += 1.0f;
    float y = x < 0.5f ? x : x - 1.0f;     /* -0.5 .. 0.5 */
    float t = 8.0f * y - 16.0f * y * fabsf_(y);   /* parabola */
    return t * (0.775f + 0.225f * fabsf_(t));
}
/* sin 2 pi x for x in 0..1 (no wrap) */
static inline float fsin1u(float x)
{
    float y = x < 0.5f ? x : x - 1.0f;
    float t = 8.0f * y - 16.0f * y * fabsf_(y);
    return t * (0.775f + 0.225f * fabsf_(t));
}
static inline float ftanh(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}
/* tan(pi f / SR) for a cutoff f, as the TPT filters want it */
static inline float tan_w(float hz)
{
    hz = clampf(hz, 10.0f, 0.45f * SR);
    float w = hz * (PI / SR), w2 = w * w;
    return w * (15.0f - w2) / (15.0f - 6.0f * w2);
}
static inline uint32_t xrand(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s; }
static inline float frand(uint32_t *s) { return (float)(xrand(s) >> 8) * (2.0f / 16777216.0f) - 1.0f; }

/* ---------- oscillators (dsp.c) ---------- */

/* analog oscillator */
struct aosc {
    float ph, fat_ph, sub_ph, ss[7], fb, y1;
    uint32_t noise;
};
/* the block's settings of an analog oscillator */
struct aosc_in {
    int wave;                           /* 0..13 */
    float inc;                          /* cycles a sample */
    float pw;                           /* -1..1 */
    float fat;                          /* 0..1 */
    float sub_inc, sub_level;           /* sub oscillator (0 level = off) */
    const float *fm;                    /* X-MOD / FM: another oscillator's block, or 0 */
    float fm_depth;
    const float *sync;                  /* sync: where the master wrapped (fraction of the sample + 1), else 0 */
    float *wrap;                        /* out: this oscillator's wraps, for a slave (may be 0) */
};
void aosc_reset(struct aosc *o, uint32_t seed, int random_phase);
void aosc_run(struct aosc *o, const struct aosc_in *in, float *out);

/* PCM oscillator: plain playback, or VariPhrase (pitch, time and formant apart: pitch synchronous grains) */
struct grain { int32_t ipos; float frac, rate; uint32_t wpos, winc; };    /* window phase: 2^32 = the grain */
struct posc {
    const struct vsy_wave *w;
    uint32_t ipos;                      /* playback / analysis position */
    float frac;
    int dir, loop, done;
    float hop_left, pending;            /* pending: analysis movement not yet applied (advance at grain starts) */
    int ngr;
    struct grain gr[MAX_GRAINS];
};
struct posc_in {
    float ratio;                        /* pitch relative to the original key */
    float speed;                        /* analysis position per sample (VariPhrase), signed */
    float formant;                      /* grain read rate (1 = as recorded) */
    int vari;
};
void posc_start(struct posc *o, const struct vsy_wave *w, int loop, uint32_t offset, int reverse);
void posc_run(struct posc *o, const struct posc_in *in, float *out);

/* ---------- COSM (dsp.c) ---------- */

struct svf { float c1, c2; };
struct cosm {
    int type;
    float p[16];                        /* the parameters as stored (type's order) */
    float a[16];                        /* per block: coefficients computed by cosm_block */
    struct svf f[4];
    float s[12];                        /* other state */
    float hb[32];                       /* F-SHIFT allpass states */
    float follow;                       /* input envelope follower */
    int dpos, hold;
    float held;
    float *line;                        /* COMB_LEN samples */
    float *line2;
};
/* once a block: env1 / env2 the COSM's two envelopes (0..1, velocity applied), lfo its LFO (-1..1), mx[4] the
 * matrix offsets of #1, #2 (parameter units) and of the LFO depths #3, #4; note: the key; hz: the note's pitch
 * (side band and comb filters follow it) */
void cosm_block(struct cosm *c, float env1, float env2, float lfo, const float *mx, int note, float hz);
void cosm_run(struct cosm *c, float *x);
void cosm_reset(struct cosm *c);

#endif
