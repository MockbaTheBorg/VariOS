/* Reverb parameter routines that tables cannot hold (FXL_P_CODE parts of fxl_rev_types): Roland's code, ported from
 * VariOS-8 1.20 (each type's commit routine, the fourth entry of its handler object, table at 0x8C33D32C), checked
 * against Roland's own writes in Vemu (fxlib/README.md). Roland's tables come from the generated file: private. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("fp-contract=off")
#endif
#include "fxlib.h"
#include "fxfloat.h"
#include "fxmath.h"

extern const int32_t fxl_rt_rev_time[64];   /* 0x8C1F4510 (sub_8C02C2E0): reverb time values 0-63, in samples x 20 */

/* sub_8C02A1C0 + sub_8C029490: a value of up to 20 bits as a coefficient (host command 0x35) */
static void coef20(int address, int32_t x)
{
    int32_t a = x < 0 ? -x : x;
    int v, s;
    if (a > 0x80000) { v = x > 0 ? 32767 : -32768; s = 3; }
    else if (a >= 0x20000) { v = x / 16; s = 3; }
    else if (a >= 0x10000) { v = x / 4; s = 2; }
    else if (a >= 0x8000) { v = x / 2; s = 1; }
    else { v = x; s = 0; }
    uint32_t w = (uint16_t)v;
    fxl_send(0x35, address, (((uint32_t)s << 8) | (w >> 8)) | ((((uint32_t)s << 8) | ((w & 0xFFu) >> 1)) << 10));
}

/* sub_8C029770: the low 10 bits of a word (shift << 8 | byte) */
static void low10(const fxl_part *p, int u, int byte, int shift)
{
    fxl_low10(p->unit[u] & 0xFFF, (uint32_t)(shift & 3) << 8 | ((uint32_t)byte & 0xFFu));
}

/* sub_8C02BCE0: an allpass-style triple of words from one byte v (0: 0, 0, 64/1; 128: 64/1, 128, 0) */
static void triple(const fxl_part *p, int u, int v)
{
    v &= 0xFF;
    if (v == 0) { low10(p, u, 0, 0); low10(p, u + 1, 0, 0); low10(p, u + 2, 64, 1); return; }
    if (v == 0x80) { low10(p, u, 64, 1); low10(p, u + 1, 0x80, 0); low10(p, u + 2, 0, 0); return; }
    int neg = -v & 0xFF, m = v >= 0x80 ? neg : v;
    low10(p, u, v, 0);
    low10(p, u + 1, neg, 0);
    low10(p, u + 2, 0x80 - ((m * m * 2) >> 8), 0);
}

/* Room 1 (type 1), parameters 7, 8, 12, 14: sub_8C04AA50(a, b, c, size). n = size x 33380 / 38 + 7028 (size at most
 * 38); g(t) = 10^(-n / 2 / time[t]); the decay words from g(a) - g(b), g(b) and the larger g (time 7 or 8 whichever
 * is longer); then the diffusion triples from the larger g x 21 / 16 and x 13 / 16 (x 128), at most c x 128 / 99
 * (c at most 99, at most 64). Units: 4C8 4C6 4B0 534 4CE 56A 54C (0x35), then six triples (0x34). */
void fxl_code_room1_time(const fxl_part *p, const uint8_t *value, int changed)
{
    int a = (int8_t)value[7], b = (int8_t)value[8], c = (int8_t)value[14], size = (int8_t)value[12];
    (void)changed;
    if (c > 99) c = 99;
    if (size >= 39) size = 38;
    int n = (size * 0x8264 + 19) / 38 + 0x1B74;
    unsigned r = round_zero();
    volatile float m = -((float)n * 0.5f);
    volatile float eb = m / (float)fxl_rt_rev_time[b > 63 ? 63 : b], ea = m / (float)fxl_rt_rev_time[a > 63 ? 63 : a];
    volatile float gb = roland_powf(10.0f, eb), ga = roland_powf(10.0f, ea);
    volatile float big = a < b ? gb : ga, d = ga - gb;
    volatile float x1 = d * 32768.0f, x2 = gb * 32768.0f, x3 = big * 32768.0f, x4 = -x3;
    int32_t i1 = ftrc(x1), i2 = ftrc(x2), i3 = ftrc(x4), i4 = ftrc(x3);
    volatile float y1 = big * 21.0f / 16.0f * 128.0f, y2 = big * 13.0f / 16.0f * 128.0f;
    int32_t q1 = ftrc(y1), q2 = ftrc(y2);
    round_back(r);
    coef20(0x4C8, i1);
    coef20(0x4C6, i2);
    coef20(0x4B0, i3);
    coef20(0x534, i4);
    coef20(0x4CE, i4);
    coef20(0x56A, i4);
    coef20(0x54C, i4);
    int lim = (unsigned)(c & 0xFF) * 128u / 99u;
    if ((lim & 0xFF) >= 64) lim = 64;
    if ((q1 & 0xFF) > (lim & 0xFF)) q1 = lim;
    for (int k = 0; k < 4; k++) triple(p, 7 + 3 * k, q1);
    if ((q2 & 0xFF) > (lim & 0xFF)) q2 = lim;
    for (int k = 4; k < 6; k++) triple(p, 7 + 3 * k, q2);
}

extern const int32_t fxl_rt_rev_time80[80]; /* 0x8C1F4610 (sub_8C02C300): reverb time values 0-79 (Hall 1, Room 2 ...) */

/* Hall 1 (type 4), parameters 7, 8, 12, 14: sub_8C049590(a, b, c, size). size at most 49; n = (size < 18 ? (size x 321
 * + 8) / 17 + 190 : 511) + (size x 21727 + 24) / 49 + 2220; g(t) = 10^(-1.5 n / time80[t]); 51F, 47C from g(a) -
 * g(b), 522, 47E from g(b); triples from g(b) x 15 / 13 x 128 (at most c x 128 / 99, at most 64), then six triples
 * from 128 - c x 128 / 99 (at most 32). */
void fxl_code_hall1_time(const fxl_part *p, const uint8_t *value, int changed)
{
    int a = (int8_t)value[7], b = (int8_t)value[8], c = (int8_t)value[14], size = (int8_t)value[12];
    (void)changed;
    if (c > 99) c = 99;
    if (size >= 50) size = 49;
    int n = (unsigned)size >= 18 ? 0x1FF : (int)(((unsigned)(size * 0x141) + 8u) / 17u) + 0xBE;
    n += (size * 0x54DF + 24) / 49 + 0x8AC;
    unsigned r = round_zero();
    volatile float m = -((float)n * 1.5f);
    volatile float eb = m / (float)fxl_rt_rev_time80[b > 79 ? 79 : b], ea = m / (float)fxl_rt_rev_time80[a > 79 ? 79 : a];
    volatile float gb = roland_powf(10.0f, eb), ga = roland_powf(10.0f, ea);
    volatile float d = ga - gb, x1 = d * 32768.0f, x2 = gb * 32768.0f;
    int32_t i1 = ftrc(x1), i2 = ftrc(x2);
    volatile float y = gb * 15.0f / 13.0f * 128.0f;
    int32_t q = ftrc(y);
    round_back(r);
    int lim = (int)((unsigned)(c & 0xFF) << 7) / 99;
    if ((lim & 0xFF) >= 64) lim = 64;
    coef20(0x51F, i1);
    coef20(0x47C, i1);
    coef20(0x522, i2);
    coef20(0x47E, i2);
    if ((q & 0xFF) > (lim & 0xFF)) q = lim;
    for (int k = 0; k < 4; k++) triple(p, 4 + 3 * k, q);
    int e = 0x80 - (c << 7) / 99;
    if ((e & 0xFF) > 32) e = 32;
    for (int k = 4; k < 10; k++) triple(p, 4 + 3 * k, e);
}

/* Plate (type 8), parameters 7, 8, 12, 14: sub_8C04A150(a, b, c, size). size at most 41; n = size x 29904 / 41 + 5852;
 * g(t) = 10^(-0.6 n / time[t]); 59B from g(a) - g(b), 59D from g(b), 4BC, 4A4, 50A, 5A9 from the larger g; five
 * triples from g(b) x 16 / 14 x 128 (at most c x 128 / 99, at most 64). */
void fxl_code_plate_time(const fxl_part *p, const uint8_t *value, int changed)
{
    int a = (int8_t)value[7], b = (int8_t)value[8], c = (int8_t)value[14], size = (int8_t)value[12];
    (void)changed;
    if (c > 99) c = 99;
    if (size >= 42) size = 41;
    int n = size * 0x74D0 / 41 + 0x16DC;
    unsigned r = round_zero();
    volatile float m = -((float)n * 0.5999999642372131f);
    volatile float eb = m / (float)fxl_rt_rev_time[b > 63 ? 63 : b], ea = m / (float)fxl_rt_rev_time[a > 63 ? 63 : a];
    volatile float gb = roland_powf(10.0f, eb), ga = roland_powf(10.0f, ea);
    volatile float big = a < b ? gb : ga, d = ga - gb;
    volatile float x1 = d * 32768.0f, x2 = gb * 32768.0f, x3 = big * 32768.0f, x4 = -x3;
    int32_t i1 = ftrc(x1), i2 = ftrc(x2), i3 = ftrc(x4), i4 = ftrc(x3);
    volatile float y = gb * 16.0f / 14.0f * 128.0f;
    int32_t q = ftrc(y);
    round_back(r);
    coef20(0x59B, i1);
    coef20(0x59D, i2);
    coef20(0x4BC, i3);
    coef20(0x4A4, i4);
    coef20(0x50A, i4);
    coef20(0x5A9, i4);
    int lim = (unsigned)(c & 0xFF) * 128u / 99u;
    if ((lim & 0xFF) >= 64) lim = 64;
    if ((q & 0xFF) > (lim & 0xFF)) q = lim;
    for (int k = 0; k < 5; k++) triple(p, 6 + 3 * k, q);
}

/* sub_8C02A120 + sub_8C029770: a value of up to 12 bits as a byte and a shift select, into the low 10 bits */
static void low12(int address, int x)
{
    int v = (int16_t)x, a = v < 0 ? -v : v, b, s;
    if (a > 0x800) { b = v > 0 ? 127 : 0x80; s = 3; }
    else if (a >= 0x200) { b = v / 16; s = 3; }
    else if (a >= 0x100) { b = v / 4; s = 2; }
    else if (a >= 0x80) { b = v / 2; s = 1; }
    else { b = v; s = 0; }
    fxl_low10(address, (uint32_t)s << 8 | ((uint32_t)b & 0xFFu));
}

/* Room 2 / Hall 2 (types 2, 5), parameters 7 (time) and 10 (size): sub_8C04C530(time, size). size at most 9; X =
 * time[t] (Room 2: 64 values, Hall 2: time80); per size twelve delays d[k] (Room 2: 0x8C208AEC, Hall 2: 0x8C208C2C);
 * g(d) = 10^(-3 d / X); h = 1 - g(d[0]); 49D = sqrt(h) x 0.43125 (shift 1); per k: the comb feedback -g(d[k])
 * (0x8C208D1C[k]) and its damping sqrt(8 / sqrt h) / 27.6 x (1 - g(d[k])) / h x 128 into two words (0x8C208D34). */
extern const int16_t fxl_rt_rev2_delay[2][120];
static const uint16_t room2_comb[12] = { 0x53B, 0x546, 0x551, 0x55C, 0x567, 0x572, 0x57D, 0x588, 0x593, 0x59E, 0x5A9, 0x5B5 };
static const uint16_t room2_damp[24] = { 0x4AA, 0x4F2, 0x4A9, 0x4F1, 0x4B6, 0x4FE, 0x4B5, 0x4FD, 0x4C2, 0x50A, 0x4C1, 0x509,
                                         0x4CE, 0x516, 0x4CD, 0x515, 0x4DA, 0x522, 0x4D9, 0x521, 0x4E5, 0x52D, 0x4E6, 0x52E };
static void room2(int hall, const uint8_t *value)
{
    int t = (int8_t)value[7], size = (int8_t)value[10];
    if (size >= 10) size = 9;
    const int16_t *d = &fxl_rt_rev2_delay[hall][size * 12];
    unsigned r = round_zero();
    volatile float x = hall ? (float)fxl_rt_rev_time80[(unsigned)(t & 0xFF) >= 80 ? 79 : t]
                            : (float)fxl_rt_rev_time[(unsigned)(t & 0xFF) >= 64 ? 63 : t];
    volatile float e0 = -((float)d[0] * 3.0f) / x, g0 = roland_powf(10.0f, e0), h = 1.0f - g0, sq = roland_sqrtf(h);
    volatile float c0 = sq * 0.4312499761581421f, c1 = c0 * 32768.0f;
    int32_t head = ftrc(c1);
    volatile float w = 8.0f / sq;
    int32_t fb[12], dm[12];
    for (int k = 0; k < 12; k++) {
        volatile float ek = -((float)d[k] * 3.0f) / x, gk = roland_powf(10.0f, ek), s2 = roland_sqrtf(w);
        volatile float v = s2 / 27.599998474121094f, one = 1.0f - gk;
        v = v * one;
        v = v / h;
        volatile float f = gk * 32768.0f, y = v * 128.0f;
        fb[k] = ftrc(-f);
        dm[k] = ftrc(y);
    }
    round_back(r);
    uint32_t hv = (uint16_t)head;
    fxl_send(0x35, 0x49D, ((1u << 8) | (hv >> 8)) | (((1u << 8) | ((hv & 0xFFu) >> 1)) << 10));
    for (int k = 0; k < 12; k++) {
        coef20(room2_comb[k], fb[k]);
        low12(room2_damp[2 * k], dm[k]);
        low12(room2_damp[2 * k + 1], dm[k]);
    }
}
void fxl_code_room2_time(const fxl_part *p, const uint8_t *value, int changed) { (void)p; (void)changed; room2(0, value); }
void fxl_code_hall2_time(const fxl_part *p, const uint8_t *value, int changed) { (void)p; (void)changed; room2(1, value); }

/* sub_8C029490 with shift s: a 16-bit value as a coefficient (host command 0x35) */
static void coef16(int address, int32_t x, int s)
{
    uint32_t w = (uint16_t)x;
    fxl_send(0x35, address, (((uint32_t)s << 8) | (w >> 8)) | ((((uint32_t)s << 8) | ((w & 0xFFu) >> 1)) << 10));
}

/* Room 3 / Hall 3 / Garage (types 3, 6, 7), parameters 7 (time), 10 (size), 12 (density): sub_8C04D510 (time),
 * sub_8C04D3F0 (density), sub_8C04D210 (damping, after either). Hall 3 uses time80, the others the 64-value table.
 * Per size a row of 16 delays (Room 3 0x8C209564, Hall 3 0x8C2096A4, Garage 0x8C2097E4, 32 bytes a row); four
 * feedback gains g[k] = 10^(-3 S[k] / X), S[k] = row[2k] + ... + row[2k + 3]; density byte b = 0x8C209924[p12]
 * into eight word pairs (+b / -b; Hall 3 the other way round), F = b / 128; then 4A1, 4A4 and four groups of four
 * damping words (sub_8C04D0D0) from sqrt(1 - max g), sqrt(1 - F) and the row. */
extern const int16_t fxl_rt_rev3_row[3][160];
extern const uint8_t fxl_rt_rev3_density[100];
static const uint16_t rev3_gain[4] = { 0x4E7, 0x511, 0x577, 0x5A1 };
static const uint16_t rev3_dens_a[8] = { 0x4F0, 0x4FC, 0x51A, 0x526, 0x580, 0x58C, 0x5AA, 0x5B6 };
static const uint16_t rev3_dens_b[8] = { 0x4E6, 0x4F9, 0x510, 0x523, 0x576, 0x589, 0x5A0, 0x5B3 };
static const uint16_t rev3_damp[16] = { 0x540, 0x4DA, 0x546, 0x4E0, 0x4B0, 0x54C, 0x4B6, 0x558,
                                        0x55E, 0x4BC, 0x564, 0x4C8, 0x4CE, 0x56A, 0x4D4, 0x570 };

static void rev3_damp4(const uint16_t *w, float p, float q, int a, int b)   /* sub_8C04D0D0 */
{
    volatile float af = (float)a, bf = (float)b, t, y;
    int32_t v[4];
    t = af / 6.0f; y = p * __builtin_fmaf(t, q, 1.0f); y = y * 128.0f; v[0] = ftrc(y);
    t = af * 7.0f; t = t / 18.0f; y = p * __builtin_fmaf(t, q, 1.0f); y = y * 128.0f; v[1] = ftrc(y);
    t = bf / 6.0f; t = t + af; y = p * __builtin_fmaf(t, q, 1.0f); y = y * 128.0f; v[2] = ftrc(y);
    t = bf * 7.0f; t = t / 18.0f; t = t + af; y = p * __builtin_fmaf(t, q, 1.0f); y = y * 128.0f; v[3] = ftrc(y);
    for (int k = 0; k < 4; k++) low12(w[k], v[k]);
}

static void room3(int mode, const uint8_t *value)
{
    int t = (int8_t)value[7], size = (int8_t)value[10], dens = (int8_t)value[12];
    if (size >= 8) size = 7;
    if ((unsigned)(dens & 0xFF) >= 100) dens = 99;
    const int16_t *row = &fxl_rt_rev3_row[mode][size * 16];
    int b = fxl_rt_rev3_density[dens], s[4];
    for (int k = 0; k < 4; k++) s[k] = (int16_t)(row[2 * k] + row[2 * k + 1] + row[2 * k + 2] + row[2 * k + 3]);
    unsigned r = round_zero();
    volatile float x = mode == 1 ? (float)fxl_rt_rev_time80[(unsigned)(t & 0xFF) >= 80 ? 79 : t]
                                 : (float)fxl_rt_rev_time[(unsigned)(t & 0xFF) >= 64 ? 63 : t];
    volatile float g[4];
    int32_t gain[4];
    for (int k = 0; k < 4; k++) {
        volatile float e = (float)s[k] * 3.0f;
        e = -e / x;
        g[k] = roland_powf(10.0f, e);
        volatile float y = g[k] * 32768.0f;
        y = 65536.0f - y;
        gain[k] = ftrc(y);
    }
    volatile float f = (float)(int8_t)b / 128.0f;
    volatile float big0 = g[0] > g[1] ? g[0] : g[1], big1 = g[2] > g[3] ? g[2] : g[3];
    volatile float sa = roland_sqrtf(1.0f - big0), sb = roland_sqrtf(1.0f - big1), sf = roland_sqrtf(1.0f - f);
    volatile float c = sa * sf; c = c * 0.125f; c = c * 32768.0f;
    int32_t c1 = ftrc(c);
    c = sb * sf; c = c * 0.125f; c = c * 32768.0f;
    int32_t c2 = ftrc(c);
    volatile float ten = sf * 10.0f, pa = roland_sqrtf(11.0f / sa) / ten, pb = roland_sqrtf(11.0f / sb) / ten;
    volatile float q[4];
    for (int k = 0; k < 4; k++) q[k] = (g[k] + -1.0f) / (float)s[k];
    for (int k = 0; k < 4; k++) rev3_damp4(&rev3_damp[4 * k], k < 2 ? pa : pb, q[k], row[4 * k + 1], row[4 * k + 3]);
    round_back(r);
    for (int k = 0; k < 4; k++) coef16(rev3_gain[k], gain[k], 0);
    for (int k = 0; k < 8; k++) {
        fxl_low10(rev3_dens_a[k], (uint32_t)(mode == 1 ? b : -b) & 0xFFu);
        fxl_low10(rev3_dens_b[k], (uint32_t)(mode == 1 ? -b : b) & 0xFFu);
    }
    coef20(0x4A1, c1);
    coef20(0x4A4, c2);
}
void fxl_code_room3(const fxl_part *p, const uint8_t *value, int changed) { (void)p; (void)changed; room3(0, value); }
void fxl_code_hall3(const fxl_part *p, const uint8_t *value, int changed) { (void)p; (void)changed; room3(1, value); }
void fxl_code_garage(const fxl_part *p, const uint8_t *value, int changed) { (void)p; (void)changed; room3(2, value); }

/* sub_8C0295D0: a delay offset (0x36) of up to 18 bits; the first field (bits 27-23 of word a) stays, bits 31-30 of
 * word a + 4 ride along in the last byte as Roland sends them */
static void delay18(int a, uint32_t v)
{
    uint32_t b0 = fxl_prog[a & 0x7FF] >> 20 & 0xF8u, b3 = (v >> 16 & 3u) | (fxl_prog[(a + 4) & 0x7FF] >> 24 & 0xC0u);
    fxl_send(0x36, a, b0 | (v & 0xFFFFu) << 8 | b3 << 24);
}

/* Non-Linear (type 9), parameters 10-18: sub_8C04B780 (taps), sub_8C04BD60 (envelope), sub_8C04B9E0 (tap gains).
 * Four segment lengths D[k] = L(p12 + k) x p11 / 100 (L(x) = 441 x, at least 44; p11 10-120), T = their sum (at most
 * 44100); n = T / 240 taps (2-39); ratio = T / tap[n]; tap j at tap[j] x ratio samples. The envelope runs 0, p16,
 * p17, p18, 0 (percent) across the four segments; tap j's gain from it into two words, as p10 (gate shape) says. */
extern const uint16_t fxl_rt_nl_tap[40];
extern const uint32_t fxl_rt_nl_base[8];
extern const int16_t fxl_rt_nl_end[11][4];
static const uint16_t nl_delay[40] = {
    0x4A6, 0x4AC, 0x4B2, 0x4B8, 0x4BE, 0x4C4, 0x4CA, 0x4D0, 0x4D6, 0x4DC, 0x4E2, 0x4E8, 0x4EE, 0x4F4, 0x4FA, 0x500,
    0x506, 0x50C, 0x512, 0x518, 0x51E, 0x524, 0x52A, 0x530, 0x536, 0x53C, 0x542, 0x548, 0x54E, 0x554, 0x55A, 0x560,
    0x566, 0x56C, 0x572, 0x578, 0x57E, 0x584, 0x58A, 0x590 };
static const uint16_t nl_a[40] = {
    0x4B0, 0x4B6, 0x4BC, 0x4C2, 0x4C8, 0x4CE, 0x4D4, 0x4DA, 0x4E0, 0x4E6, 0x4EC, 0x4F2, 0x4F8, 0x4FE, 0x504, 0x50A,
    0x510, 0x516, 0x51C, 0x522, 0x528, 0x52E, 0x534, 0x53A, 0x540, 0x546, 0x54C, 0x552, 0x558, 0x55E, 0x564, 0x56A,
    0x570, 0x576, 0x57C, 0x582, 0x588, 0x58E, 0x594, 0x59A };
static const uint16_t nl_b[40] = {
    0x4C3, 0x4C4, 0x4C5, 0x4C6, 0x4DB, 0x4DC, 0x4DD, 0x4DE, 0x4F3, 0x4F4, 0x4F5, 0x4F6, 0x50B, 0x50C, 0x50D, 0x50E,
    0x523, 0x524, 0x525, 0x526, 0x53B, 0x53C, 0x53D, 0x53E, 0x553, 0x554, 0x555, 0x556, 0x56B, 0x56C, 0x56D, 0x56E,
    0x583, 0x584, 0x585, 0x586, 0x59B, 0x59C, 0x59D, 0x59E };

static int nl_len(int x) { if (x >= 100) x = 99; return x ? x * 441 : 44; }   /* sub_8C04B700 */

void fxl_code_nonlinear(const fxl_part *p, const uint8_t *value, int changed)
{
    (void)p; (void)changed;
    int shape = (int8_t)value[10], scale = (int8_t)value[11], d[4];
    if (scale < 10) scale = 10;
    else if (scale > 120) scale = 120;
    for (int k = 0; k < 4; k++) d[k] = nl_len((int8_t)value[12 + k]) * scale / 100;
    int T = d[0] + d[1] + d[2] + d[3];
    if (T > 44100) T = 44100;
    int n = (int8_t)(T / 240);
    if ((unsigned)n > 39) n = 39;
    else if (n < 2) n = 2;
    unsigned r = round_zero();
    volatile float ratio = (float)T / (float)fxl_rt_nl_tap[n];
    int gate = -1;
    if (!(ratio > 1.0f)) { volatile float g = ratio * 32.0f; gate = ftrc(g); }
    volatile float k360 = ratio * 360.0f;
    int32_t shift = ftrc(k360);
    uint16_t m[40];
    for (int j = 0; j < 40; j++) { volatile float x = (float)fxl_rt_nl_tap[j] * ratio; m[j] = (uint16_t)ftrc(x); }
    /* the envelope (sub_8C04BD60) */
    volatile float env[40];
    volatile float a = (float)(int8_t)value[16] / 100.0f, b = (float)(int8_t)value[17] / 100.0f,
                   c = (float)(int8_t)value[18] / 100.0f;
    int e0 = d[0], e1 = e0 + d[1], e2 = e1 + d[2], e3 = e2 + d[3], j = 0;
    volatile float s = a / (float)d[0];
    while (j <= n && m[j] <= e0) { env[j] = (float)m[j] * s; j++; }
    s = (b - a) / (float)d[1];
    while (j <= n && m[j] <= e1) { env[j] = __builtin_fmaf(s, (float)(m[j] - e0), a); j++; }
    s = (c - b) / (float)d[2];
    while (j <= n && m[j] <= e2) { env[j] = __builtin_fmaf(s, (float)(m[j] - e1), b); j++; }
    s = -c / (float)d[3];
    while (j <= n && m[j] <= e3) { env[j] = __builtin_fmaf(s, (float)(m[j] - e2), c); j++; }
    for (; j < 40; j++) env[j] = 0.0f;
    /* tap gains (sub_8C04B9E0) */
    int32_t ga[40], gb[40];
    volatile float r8 = roland_sqrtf(8.0f), inv = (float)T * r8;
    inv = 1.0f / inv;
    if (shape == 0 || shape == 2) {
        for (int k = 0, sg = 1; k <= n; k++, sg = -sg) {
            volatile float x = (float)(T - m[k]) * env[k], y = (float)m[k] * env[k];
            x = x * (float)sg; x = x * inv; x = x * 128.0f;
            y = y * (float)sg; y = y * inv; y = y * 128.0f;
            ga[k] = ftrc(shape == 0 ? y : x);
            gb[k] = ftrc(shape == 0 ? x : y);
        }
    } else {
        for (int k = 0, sg = 1; k <= n; k += 2, sg = -sg) {
            volatile float x = env[k] * (float)sg, y = 0.0f;
            x = x * 32.0f;
            ga[k] = ftrc(x);
            if (n > 2 * k * k) { y = env[k] * 0.8999999761581421f; y = y / (float)n; y = y * (float)(n - 2 * k * k); y = y * (float)sg; y = y * 32.0f; }
            gb[k] = ftrc(y);
        }
        for (int k = 1, sg = 1; k <= n; k += 2, sg = -sg) {
            volatile float x = 0.0f, y = env[k] * (float)sg;
            if (n > 2 * k * k) { x = env[k] * 0.8999999761581421f; x = x / (float)n; x = x * (float)(n - 2 * k * k); x = x * (float)sg; x = x * 32.0f; }
            ga[k] = ftrc(x);
            y = y * 32.0f; y = -y;
            gb[k] = ftrc(y);
        }
    }
    round_back(r);
    /* sub_8C04B780's writes, then sub_8C04B730's, then the gains */
    fxl_low10(0x5A0, gate < 0 ? 32u : (uint32_t)gate & 0xFFu);
    fxl_low10(0x5A6, gate < 0 ? 32u : (uint32_t)gate & 0xFFu);
    delay18(0x596, fxl_rt_nl_base[6] + (uint32_t)shift);
    delay18(0x59C, fxl_rt_nl_base[7] + (uint32_t)shift);
    for (int k = 0; k < 40; k++) delay18(nl_delay[k], m[k] + fxl_rt_nl_base[5]);
    const int16_t *e = fxl_rt_nl_end[T / 4410];
    delay18(0x470, fxl_rt_nl_base[1] + (uint32_t)e[0]);
    delay18(0x476, fxl_rt_nl_base[2] + (uint32_t)e[1]);
    delay18(0x488, fxl_rt_nl_base[3] + (uint32_t)e[2]);
    delay18(0x48E, fxl_rt_nl_base[4] + (uint32_t)e[3]);
    for (int k = 0; k <= n; k++) { low12(nl_a[k], ga[k]); low12(nl_b[k], gb[k]); }
}
