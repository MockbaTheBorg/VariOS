/* Compiled twice, natively and for the SH-4, and run on the PC and on the emulated CPU: every case must give
 * the same number. Plain integer and floating point C that makes the compiler use the whole instruction set it
 * uses for the synths. No library calls (libgcc only, on the SH-4). */
#include <stdint.h>

#define ROUNDS 400

static uint32_t rnd(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s ^ *s >> 13; }
static uint32_t mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u + (h >> 17); }
static uint32_t bits(float f) { union { float f; uint32_t u; } c; c.f = f; return c.u; }
static uint32_t dmix(uint32_t h, double d)
{
    union { double d; uint32_t u[2]; } c;
    c.d = d;
    return mix(mix(h, c.u[0]), c.u[1]);
}
/* finite, normal, either sign, 2^-20 .. 2^19 */
static float flt(uint32_t *s)
{
    uint32_t r = rnd(s);
    union { float f; uint32_t u; } c;
    c.u = (r & 0x80000000u) | (107u + (r >> 23 & 31)) << 23 | (rnd(s) & 0x7FFFFFu);
    return c.f;
}

#define CASE(name) uint32_t name(uint32_t seed)
#define LOOP uint32_t s = seed, h = 2166136261u; for (int i = 0; i < ROUNDS; i++)

CASE(int_addsub)
{
    LOOP {
        uint32_t a = rnd(&s), b = rnd(&s), c = rnd(&s), d = rnd(&s);
        uint64_t x = (uint64_t)a << 32 | b, y = (uint64_t)c << 32 | d;
        uint64_t p = x + y, m = x - y, n = -x;
        h = mix(h, (uint32_t)p); h = mix(h, (uint32_t)(p >> 32));
        h = mix(h, (uint32_t)m); h = mix(h, (uint32_t)(m >> 32)); h = mix(h, (uint32_t)(n >> 32));
        h = mix(h, x < y); h = mix(h, (int64_t)x < (int64_t)y); h = mix(h, a > b); h = mix(h, (int32_t)a >= (int32_t)b);
        int32_t o;
        h = mix(h, __builtin_add_overflow((int32_t)a, (int32_t)b, &o)); h = mix(h, (uint32_t)o);
        h = mix(h, __builtin_sub_overflow((int32_t)c, (int32_t)d, &o)); h = mix(h, (uint32_t)o);
    }
    return h;
}

CASE(int_logic_shift)
{
    LOOP {
        uint32_t a = rnd(&s), b = rnd(&s);
        int n = (int)(b & 31);
        h = mix(h, a << n); h = mix(h, a >> n); h = mix(h, (uint32_t)((int32_t)a >> n));
        h = mix(h, a << 1 | a >> 31); h = mix(h, a >> 1 | a << 31); h = mix(h, a << 2); h = mix(h, a >> 8);
        h = mix(h, a << 16); h = mix(h, a >> 16); h = mix(h, (uint32_t)((int32_t)a >> 16));
        h = mix(h, __builtin_bswap32(a)); h = mix(h, __builtin_bswap16((uint16_t)a)); h = mix(h, a >> 16 | b << 16);
        h = mix(h, (a & b) ^ (a | ~b)); h = mix(h, (a & 0x55) != 0); h = mix(h, (a ^ 0x33u) | 0x80u);
        h = mix(h, (uint32_t)(int8_t)a); h = mix(h, (uint32_t)(int16_t)a); h = mix(h, (uint8_t)b); h = mix(h, (uint16_t)b);
        uint64_t w = (uint64_t)a << 32 | b;
        h = mix(h, (uint32_t)(w << n)); h = mix(h, (uint32_t)((w >> n) >> 32)); h = mix(h, (uint32_t)((int64_t)w >> n));
        h = mix(h, (uint32_t)__builtin_clz(a | 1)); h = mix(h, (uint32_t)__builtin_popcount(b));
    }
    return h;
}

CASE(int_multiply)
{
    int64_t acc = 0;
    LOOP {
        uint32_t a = rnd(&s), b = rnd(&s);
        uint64_t u = (uint64_t)a * b;
        int64_t v = (int64_t)(int32_t)a * (int32_t)b;
        acc += v;
        h = mix(h, (uint32_t)u); h = mix(h, (uint32_t)(u >> 32)); h = mix(h, (uint32_t)((uint64_t)v >> 32));
        h = mix(h, a * b); h = mix(h, (uint32_t)((int16_t)a * (int16_t)b)); h = mix(h, (uint32_t)((uint16_t)a * (uint32_t)(uint16_t)b));
        h = mix(h, (uint32_t)(acc >> 32));
    }
    return h;
}

CASE(int_divide)
{
    LOOP {
        uint32_t a = rnd(&s), b = rnd(&s) >> (rnd(&s) & 31);
        if (!b) b = 3;
        int32_t sa = (int32_t)a, sb = (int32_t)b;
        if (sb == -1) sb = 7;
        h = mix(h, a / b); h = mix(h, a % b); h = mix(h, (uint32_t)(sa / sb)); h = mix(h, (uint32_t)(sa % sb));
        h = mix(h, a / 10u); h = mix(h, (uint32_t)(sa / 1000)); h = mix(h, a % 12000u);
        uint64_t w = (uint64_t)a << 20 | b;
        h = mix(h, (uint32_t)(w / (b | 1)));
    }
    return h;
}

/* multiply-accumulate loops over arrays: MAC.L / MAC.W, post-increment loads, byte and word stores */
static int32_t la[64], lb[64];
static int16_t wa[64], wb[64];
static uint8_t bytes[256];

CASE(memory)
{
    LOOP {
        for (int k = 0; k < 64; k++) {
            la[k] = (int32_t)rnd(&s) >> 3; lb[k] = (int32_t)rnd(&s) >> 3;
            wa[k] = (int16_t)rnd(&s); wb[k] = (int16_t)rnd(&s);
        }
        int64_t m = 0;
        int32_t n = 0;
        for (int k = 0; k < 64; k++) m += (int64_t)la[k] * lb[k];
        for (int k = 0; k < 64; k++) n += wa[k] * wb[k];
        h = mix(h, (uint32_t)m); h = mix(h, (uint32_t)(m >> 32)); h = mix(h, (uint32_t)n);
        uint8_t *p = bytes + (rnd(&s) & 63);
        for (int k = 0; k < 64; k++) *p++ = (uint8_t)(la[k] >> 5);
        signed char *q = (signed char *)bytes + 191;
        int sum = 0;
        for (int k = 0; k < 128; k++) sum += *q--;
        h = mix(h, (uint32_t)sum);
        volatile uint8_t *v = bytes + (rnd(&s) & 255);
        *v |= 0x80; h = mix(h, *v);
        *v &= 0x0F; h = mix(h, *v);
        *v ^= 0x3C; h = mix(h, *v);
    }
    return h;
}

static __attribute__((noinline)) uint32_t pick(uint32_t k, uint32_t a)
{
    switch (k & 15) {
    case 0: return a + 1;  case 1: return a * 3;  case 2: return a ^ 0x1234; case 3: return a >> 3;
    case 4: return a - 77; case 5: return a << 5; case 6: return ~a;         case 7: return 0u - a;
    case 8: return a & 0xFF00FF; case 9: return a | 0x101; case 10: return a + (a >> 7); case 11: return a % 1021;
    default: return 42;
    }
}

static uint32_t (*const table[])(uint32_t, uint32_t) = { pick, pick };

CASE(branches)
{
    LOOP {
        uint32_t a = rnd(&s), k = rnd(&s);
        h = mix(h, pick(k, a));
        h = mix(h, table[k >> 7 & 1](k >> 3, a));
        int32_t x = (int32_t)a >> 8;
        if (x > 0) h = mix(h, 1); else if (x < -1000) h = mix(h, 2); else h = mix(h, 3);
        for (uint32_t j = 0; j < (k >> 20 & 15); j++) h += j ^ a;
    }
    return h;
}

CASE(float_arithmetic)
{
    float acc = 1.0f;
    LOOP {
        float a = flt(&s), b = flt(&s), c = flt(&s);
        h = mix(h, bits(a + b)); h = mix(h, bits(a - b)); h = mix(h, bits(a * b)); h = mix(h, bits(a / b));
        h = mix(h, bits(-a)); h = mix(h, bits(__builtin_fabsf(b))); h = mix(h, bits(__builtin_sqrtf(__builtin_fabsf(a))));
        h = mix(h, a < b); h = mix(h, a >= c); h = mix(h, a == b);
        h = mix(h, bits(__builtin_fmaf(a, b, c)));
        acc = acc * 0.999f + a * 1.0e-6f;
        h = mix(h, bits(acc));
    }
    return h;
}

CASE(float_convert)
{
    LOOP {
        float a = flt(&s);
        int32_t n = (int32_t)rnd(&s);
        h = mix(h, bits((float)n)); h = mix(h, bits((float)(n >> 9)));
        h = mix(h, (uint32_t)(int32_t)a); h = mix(h, (uint32_t)(int32_t)(a * 1000.0f));
        h = mix(h, (uint32_t)(int16_t)(a * 0.001f)); h = mix(h, bits((float)(uint32_t)n));
    }
    return h;
}

CASE(float_double)
{
    LOOP {
        float a = flt(&s), b = flt(&s);
        double x = (double)a * 1.000001, y = (double)b / 3.0;
        h = dmix(h, x + y); h = dmix(h, x - y); h = dmix(h, x * y); h = dmix(h, x / y);
        h = dmix(h, __builtin_sqrt(__builtin_fabs(x))); h = dmix(h, -x); h = dmix(h, __builtin_fabs(y));
        h = mix(h, bits((float)(x * y))); h = mix(h, x < y); h = mix(h, x == y);
        int32_t n = (int32_t)rnd(&s);
        h = dmix(h, (double)n); h = mix(h, (uint32_t)(int32_t)x); h = mix(h, (uint32_t)(y * 77.0 > 0 ? (int32_t)(y * 77.0) : -1));
    }
    return h;
}

/* a loop like a synth's: phases, a one-pole filter, an array of floats */
static float buf[32];

CASE(float_dsp)
{
    float ph = 0.1f, z = 0.0f;
    LOOP {
        float inc = __builtin_fabsf(flt(&s)) * 1.0e-8f, g = 0.2f + (float)(s & 255) * 0.001f;
        for (int k = 0; k < 32; k++) {
            ph += inc; if (ph >= 1.0f) ph -= 1.0f;
            float x = ph * 2.0f - 1.0f;
            z += g * (x - z);
            buf[k] = z * z * 0.5f + x * 0.25f;
        }
        float sum = 0.0f;
        for (int k = 0; k < 32; k++) sum += buf[k] * buf[31 - k];
        h = mix(h, bits(sum)); h = mix(h, bits(z));
    }
    return h;
}
