#ifndef FXMATH_H
#define FXMATH_H
/* Roland's single-precision maths library (VariOS-8 1.20), ported for the effect routines that need it. Call inside
 * round_zero() (fxfloat.h), as all of VariOS runs: the results are exact against Roland's code there. Every FMAC is
 * __builtin_fmaf (SH-4 FMAC, fused); build without contraction (the .c files that include this turn it off). */
#include <stdint.h>

/* SH-4 FTRC: truncation that saturates (+inf / too large: 0x7FFFFFFF; -inf, too small or NaN: 0x80000000) */
static inline int32_t ftrc(float x)
{
    if (x != x || x <= -2147483648.0f) return INT32_MIN;
    if (x >= 2147483648.0f) return INT32_MAX;
    return (int32_t)x;
}

static inline uint32_t fbits(float x) { union { float f; uint32_t u; } b = { x }; return b.u; }
static inline float bitsf(uint32_t u) { union { uint32_t u; float f; } b = { u }; return b.f; }

/* sub_8C02BDC0: the FPU's square root (fsqrt; IEEE, so the PC's sqrtf in the same rounding mode). On the SH-4, inline
 * and in single precision (GCC's -m4 code may run with FPSCR.PR set here; instrument builds have no libm). */
static inline float roland_sqrtf(float x)
{
#if defined(__SH4__) || defined(__SH4_SINGLE__) || defined(__SH4_SINGLE_ONLY__)
    unsigned old, single;
    __asm__ volatile("sts fpscr, %0\n\tmov %0, %1\n\tand %3, %1\n\tlds %1, fpscr\n\tfsqrt %2\n\tlds %0, fpscr"
                     : "=&r"(old), "=&r"(single), "+f"(x) : "r"(~0x80000u));
    return x;
#else
    return __builtin_sqrtf(x);
#endif
}

/* logf (sub_8C1EAFD4 -> sub_8C1ECBFC), for positive finite x: m = mantissa in [1, 2), s = (m - sqrt 2) / (m + sqrt 2),
 * log x = (e + 0.5) ln 2 + s P(s^2), P by Horner with FMAC */
static const float fxm_log_c[8] = { 0.13237528502941132f, 0.153877392411232f, 0.18181757628917694f, 0.2222222238779068f,
                                    0.2857142984867096f, 0.4000000059604645f, 0.6666666865348816f, 2.0f };
static inline float roland_logf(float x)
{
    if (x == 0.0f) return -__builtin_inff();   /* Roland: zero -> -inf (tempo 0) */
    if (x == 1.0f) return 0.0f;
    uint32_t b = fbits(x);
    float m = bitsf((b & 0x807FFFFFu) | 0x3F800000u);
    volatile float e = ((float)((int)((b & 0x7F800000u) >> 23) - 127) + 0.5f) * 0.6931471824645996f;
    volatile float s = (m + -1.4142135381698608f) / (m + 1.4142135381698608f), z = s * s, poly = fxm_log_c[0];
    for (int k = 1; k < 8; k++) poly = __builtin_fmaf(z, poly, fxm_log_c[k]);
    volatile float sp = s * poly;
    return e + sp;
}

/* ldexpf (sub_8C1EDA00): no denormals (zero or denormal in, or underflow: signed zero); overflow: signed infinity */
static inline float roland_ldexpf(float x, int n)
{
    uint32_t b = fbits(x), e = b & 0x7F800000u, sign = b & 0x80000000u;
    if (e == 0x7F800000u) return x;
    if (e == 0) return bitsf(sign);
    int k = (int)(e >> 23) + n;
    if (k > 0 && k < 255) return bitsf(sign | (uint32_t)k << 23 | (b & 0x7FFFFFu));
    return n >= 0 ? bitsf(sign | 0x7F800000u) : bitsf(sign);
}

/* expf (sub_8C1ECA84): t = x / ln 2 split into n + f, |f| < 0.5, then 2^f as a Pade ratio P(z) / P(-z), z = f ln 2
 * (both by Horner with FMAC), scaled by 2^n. |x| >= 32768: infinity (x > 0) or 0 */
static const float fxm_exp_p[7] = { 1.2648365554923657e-06f, 5.314212467055768e-05f, 0.001063032541424036f,
                                    0.012757531367242336f, 0.09568547457456589f, 0.4210224747657776f, 0.8420449495315552f };
static const float fxm_exp_q[7] = { 1.2648365554923657e-06f, -5.314212467055768e-05f, 0.001063032541424036f,
                                    -0.012757531367242336f, 0.09568547457456589f, -0.4210224747657776f, 0.8420449495315552f };
static inline float roland_expf(float x)
{
    if (x != x) return x;
    if (x == 0.0f) return 1.0f;
    uint32_t b = fbits(x);
    if ((int)((b & 0x7F800000u) >> 23) - 127 >= 15) return b & 0x80000000u ? 0.0f : __builtin_inff();
    volatile float t = x * 1.4426950216293335f, tr = t;
    uint32_t tb = fbits(t);
    if ((tb & 0x7F800000u) < 0x4B000000u) tr = (float)ftrc(t);
    tr = bitsf(fbits(tr) | (tb & 0x80000000u));
    int n = ftrc(tr);
    volatile float f = t - tr;
    if ((int)((fbits(f) & 0x7F800000u) >> 23) - 127 >= -1) {
        if (fbits(f) & 0x80000000u) { f = 1.0f + f; n--; }
        else { f = -1.0f + f; n++; }
    }
    volatile float z = f * 0.6931471824645996f, p = fxm_exp_p[0], q = fxm_exp_q[0];
    for (int k = 1; k < 7; k++) p = __builtin_fmaf(z, p, fxm_exp_p[k]);
    for (int k = 1; k < 7; k++) q = __builtin_fmaf(z, q, fxm_exp_q[k]);
    volatile float r = p / q;
    return roland_ldexpf(r, n);
}

/* powf (sub_8C1EB1F4 -> sub_8C1ECD28) for x > 0: expf(logf(x) y); y = 0: 1 */
static inline float roland_powf(float x, float y)
{
    if (y == 0.0f) return 1.0f;
    volatile float l = roland_logf(x) * y;
    return roland_expf(l);
}
#endif
