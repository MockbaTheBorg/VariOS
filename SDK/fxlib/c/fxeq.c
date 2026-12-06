/* Roland's shelving equalizer coefficients: fxeq.h. Ported from the SH-4 code of VariOS-8 1.20 (private: Roland's
 * tables). The peaking EQ uses float arithmetic rounded toward zero, as VariOS runs the SH-4 FPU (FPSCR RM = 1):
 * build with -ffp-contract=off -frounding-math (no fused multiply-add, no folding at compile time). Checked against the chip writes Roland's code makes in Vemu (fxlib/tests/eqcheck.py). */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("fp-contract=off")     /* Roland's arithmetic step by step: no fused multiply-adds but the explicit
                                             * __builtin_fmaf (SH-4 FMAC) */
#endif
#include "fxeq.h"
#include "fxfloat.h"

static const int16_t freq_low[20] = { 32535, 32475, 32397, 32304, 32190, 32029, 31847, 31621, 31329, 30952, 30513, 29951, 29231, 28403, 27396, 26036, 24546, 22771, 20589, 17920 };      /* 0x8C1F1E10 */
static const int16_t freq_high[9] = { 24546, 17920, 14997, 11466, 7173, 2397, -3456, -12125, -24365 };      /* 0x8C1F1E38 */
static const uint16_t gain[37] = { 32768, 29204, 26028, 23197, 20675, 18426, 16422, 14636, 13045, 11626, 10362, 9235, 8230, 7335, 6538, 5827, 5193, 4628, 4125, 3676, 3276, 2920, 2602, 2319, 2067, 1842, 1642, 1463, 1304, 1162, 1036, 923, 823, 733, 653, 582, 519 };   /* 0x8C1F1E4A: 32768 * 10^(-dB/20) */

static int clamp16(int x) { return x < -32768 ? -32768 : x > 32767 ? 32767 : x; }
static int half(int x) { return (x + (x < 0)) >> 1; }                 /* rounds toward zero, as Roland's code */
static int16_t hi16(int32_t x) { return (int16_t)((uint32_t)x << 1 >> 16); }   /* bits 30-15 */

/* sub_8C02A1C0: a value of up to 20 bits as a 16-bit coefficient and a shift select */
static void split(int32_t x, fxl_coef *c)
{
    int32_t a = x < 0 ? -x : x;
    if (a > 0x80000) { c->value = x > 0 ? 32767 : -32768; c->shift = 3; }
    else if (a >= 0x20000) { c->value = (int16_t)(x / 16); c->shift = 3; }
    else if (a >= 0x10000) { c->value = (int16_t)(x / 4); c->shift = 2; }
    else if (a >= 0x8000) { c->value = (int16_t)(x / 2); c->shift = 1; }
    else { c->value = (int16_t)x; c->shift = 0; }
}

static void set(fxl_coef *c, int v, int s) { c->value = (int16_t)v; c->shift = (uint8_t)s; }

static int flat(int g, fxl_coef c[3])
{
    if (g) return 0;
    set(&c[0], 0x4000, 1); set(&c[1], 0, 0); set(&c[2], 0, 0);
    return 1;
}

static int limit_gain(int g) { return g < -36 ? -36 : g > 36 ? 36 : g; }

void fxl_low_shelf(int freq, int g, fxl_coef c[3])
{
    const int K = 0x4000;
    g = limit_gain(g);
    if (flat(g, c)) return;
    int F = freq_low[freq < 0 ? 0 : freq > 19 ? 19 : freq], G = gain[g < 0 ? -g : g];
    if (g < 0) {
        int h = half(F), p = hi16(G * (K - h));
        set(&c[0], clamp16(p + K + h), 0);
        set(&c[1], clamp16(p - (K + h)), 0);
        set(&c[2], F, 0);
        return;
    }
    int h = half(G), p = hi16((K - h) * F);
    int32_t D = 0x40000000 / (K + h + p), r = -(D * F) / 32768;
    split(D, &c[0]); split(r, &c[1]); split(D - r - 32768, &c[2]);
}

void fxl_high_shelf(int freq, int g, fxl_coef c[3])
{
    const int K = 0x4000;
    g = limit_gain(g);
    if (flat(g, c)) return;
    int F = freq_high[freq < 0 ? 0 : freq > 8 ? 8 : freq], G = gain[g < 0 ? -g : g];
    if (g < 0) {
        int h = half(F), p = hi16((h + K) * G);
        set(&c[0], clamp16(K - h + p), 0);
        set(&c[1], clamp16(K - h - p), 0);
        set(&c[2], F, 0);
        return;
    }
    int h = half(G), q = F * (K - h) / 0x8000;
    int32_t D = 0x40000000 / (K + h - q), r = -((D >> 1) * (F >> 1)) / 8192;
    split(D, &c[0]); split(r, &c[1]); split(0x8000 - D - r, &c[2]);
}

uint32_t fxl_coef_payload(fxl_coef c)
{
    uint32_t v = (uint16_t)c.value, s = c.shift & 3u;
    return ((s << 8) | (v >> 8)) | (((s << 8) | ((v & 0xFFu) >> 1)) << 10);
}

/* peaking EQ tables: 0x8C1F1E94 (two per frequency), 0x8C1F1F6C (per frequency and Q), 0x8C1F21F4 (per gain),
 * 0x8C1F2270 (per Q) */
static const int32_t peak_f[27][2] = {
    { 116, 233 },
    { 147, 294 },
    { 186, 373 },
    { 233, 466 },
    { 291, 583 },
    { 373, 746 },
    { 466, 933 },
    { 583, 1167 },
    { 735, 1470 },
    { 933, 1867 },
    { 1167, 2333 },
    { 1471, 2940 },
    { 1869, 3732 },
    { 2338, 4664 },
    { 2925, 5828 },
    { 3751, 7453 },
    { 4700, 9305 },
    { 5898, 11610 },
    { 7479, 14583 },
    { 9598, 18422 },
    { 12191, 22852 },
    { 15780, 28435 },
    { 20998, 35359 },
    { 28300, 42836 },
    { 40494, 50945 },
    { 71262, 59542 },
    { 222782, 64838 }
};
static const int32_t peak_fq[27][6] = {
    { 16383, 22937, 32767, 65535, 131071, 262142 },
    { 16383, 22937, 32767, 65535, 131071, 262142 },
    { 16383, 22937, 32767, 65535, 131070, 262141 },
    { 16383, 22937, 32767, 65534, 131069, 262139 },
    { 16383, 22936, 32767, 65534, 131068, 262137 },
    { 16383, 22936, 32766, 65533, 131066, 262132 },
    { 16382, 22936, 32765, 65531, 131063, 262126 },
    { 16382, 22935, 32764, 65529, 131058, 262116 },
    { 16381, 22933, 32762, 65524, 131049, 262099 },
    { 16379, 22931, 32759, 65518, 131036, 262073 },
    { 16377, 22927, 32754, 65508, 131016, 262033 },
    { 16372, 22922, 32745, 65491, 130983, 261967 },
    { 16366, 22912, 32732, 65465, 130930, 261860 },
    { 16356, 22898, 32712, 65425, 130850, 261700 },
    { 16340, 22876, 32681, 65362, 130725, 261450 },
    { 16312, 22838, 32625, 65251, 130503, 261007 },
    { 16272, 22782, 32545, 65091, 130183, 260367 },
    { 16210, 22694, 32420, 64841, 129683, 259366 },
    { 16108, 22551, 32216, 64432, 128864, 257729 },
    { 15938, 22313, 31876, 63752, 127505, 255010 },
    { 15685, 21959, 31370, 62740, 125481, 250962 },
    { 15268, 21376, 30537, 61075, 122151, 244302 },
    { 14570, 20398, 29141, 58282, 116564, 233129 },
    { 13513, 18919, 27027, 54055, 108111, 216222 },
    { 11805, 16528, 23611, 47223, 94446, 188892 },
    { 8586, 12021, 17173, 34347, 68695, 137390 },
    { 3433, 4806, 6866, 13733, 27467, 54935 }
};
static const int32_t peak_g[31] = {
    -26940, -26229, -25432, -24537, -23532, -22405, -21141, -19722, -18131, -16345, -14341,
    -12092, -9570, -6739, -3563, 0, 3998, 8484, 13518, 19165, 25502, 32612,
    40590, 49541, 59584, 70853, 83497, 97683, 113601, 131461, 151500
};
static const int32_t peak_q[6] = { 16384, 22937, 32768, 65536, 131072, 262144 };

void fxl_peak(int freq, int q, int g, fxl_coef c[7])
{
    const float S = 32768.0f;
    unsigned rounding = round_zero();
    freq = freq < 0 ? 0 : freq > 26 ? 26 : freq;
    q = q < 0 ? 0 : q > 5 ? 5 : q;
    g = g < 0 ? 0 : g > 30 ? 30 : g;
    float a = (float)peak_f[freq][0] / S, b = (float)peak_f[freq][1] / S, w = (float)peak_fq[freq][q] / S, m;
    if (g < 15) {
        w = (float)(peak_g[g] + 0x8000) * w / S;
        m = peak_q[q] >= peak_g[30 - g] ? 1.0f : w;
    } else {
        m = peak_q[q] >= 0x8000 ? 1.0f : w;
    }
    float aaw = a * a * w, d = aaw + a + w;
    /* volatile: the compiler may not move the arithmetic past round_back (GCC does, even with -frounding-math) */
    volatile int32_t x0 = (int32_t)(a * m / d / b * S);
    volatile int32_t x1 = (int32_t)(b * S);
    volatile int32_t x3 = (int32_t)(-(a * 2.0f) / d / b * S);
    volatile int32_t x5 = (int32_t)(-(aaw * 4.0f) / d / (b * b) * S);
    volatile int32_t x6 = (int32_t)((float)peak_g[g] / m);
    round_back(rounding);
    split(x0, &c[0]); split(x0, &c[1]);
    split(x1, &c[2]); split(x1, &c[4]);   /* (a struct copy here is a memcpy call)*/
    split(x3, &c[3]);
    split(x5, &c[5]);
    split(x6, &c[6]);
}
