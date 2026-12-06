/* Casio CZ phase-distortion waves, from Model X (_CZWave), written in cycles instead of radians. */
#ifndef CZ_H
#define CZ_H

/* mmCos(x * 2 pi) of Model X: parabolic cosine, x in cycles, x >= -0.25 */
static inline float mx_cos(float x)
{
    float t = x + 0.25f;
    t = x - (0.25f + (float)(int)t);
    return 16.0f * t * (__builtin_fabsf(t) - 0.5f);
}

static inline float mx_min(float a, float b) { return a < b ? a : b; }
static inline float mx_frac(float x) { return x - (float)(int)x; }      /* x >= 0 */

/* p = phase 0..1, s = shape 0.01..0.99, r1 = 1/(1-s), k1 = s/(1-s), k2 = s/(1+s) */
static inline __attribute__((always_inline)) float cz_wave(int wave, float p, float s, float r1, float k1, float k2)
{
    switch (wave) {
    case 0:                                                             /* Saw */
        return mx_cos(p + mx_min(p * k1, (1.0f - p) * k2));
    case 1: {                                                           /* Square */
        float a = p < 0.5f ? 1.0f : p > 0.5f ? -1.0f : 0.0f;
        float b = mx_frac(2.0f * p);
        float d = 0.5f * (b - mx_min(b, (1.0f - b) * k1));
        return mx_cos(d) * a;
    }
    case 2: {                                                           /* Pulse */
        float a = (1.0f - p) * r1;
        float c = 1.0f - a;
        if (c < 0.0f) c = 0.0f;
        return mx_cos(mx_min(a, c));
    }
    case 3:                                                             /* DblSine */
        return mx_cos(2.0f * (p + mx_min(p * k1, (1.0f - p) * k2)));
    case 4: {                                                           /* SawPulse */
        float a = 2.0f - 2.0f * p;
        float c = 0.5f * (a - mx_min(a, (1.0f - a) * k1));
        return mx_cos(mx_min(c, p));
    }
    case 5:                                                             /* Reso1 */
        return mx_cos(p * (0.0625f + s) * 16.0f) * (1.0f - p) + p;
    case 6: {                                                           /* Reso2 */
        float a = 2.0f * p;
        float c = mx_min(a, 2.0f - a);
        return mx_cos(mx_frac(p * (0.0625f + s) * 16.0f)) * c + (1.0f - c);
    }
    default: {                                                          /* Reso3 */
        float b = mx_min(2.0f - 2.0f * p, 1.0f);
        return mx_cos(p * (0.0625f + s) * 16.0f) * b + (1.0f - b);
    }
    }
}

/* The largest shape that keeps a wave clean enough at `inc` cycles per sample (aliasing below 16 kHz under about
 * -45 dB; test/czalias.py checks it). The warped waves squeeze a half cosine into
 * (1 - shape) of the cycle, so it acts like a partial at f0 / (1 - shape); the Reso waves have a partial at
 * (1/16 + shape) * 16 * f0. Lower notes keep the whole range. */
#define CZ_F_WARP   (8000.0f / 44100.0f)        /* Saw, Square, SawPulse; DblSine counts twice */
#define CZ_F_PULSE  (5500.0f / 44100.0f)
#define CZ_F_RESO   (5000.0f / 44100.0f)
static inline float cz_shape_max(int wave, float inc)
{
    float m;
    if (inc < 1e-6f) return 0.99f;
    if (wave >= 5) m = CZ_F_RESO / (16.0f * inc) - 0.0625f;
    else m = 1.0f - inc * (wave == 2 ? 1.0f / CZ_F_PULSE : wave == 3 ? 2.0f / CZ_F_WARP : 1.0f / CZ_F_WARP);
    return m < 0.01f ? 0.01f : m > 0.99f ? 0.99f : m;
}

#endif
