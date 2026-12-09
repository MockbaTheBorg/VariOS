/* One JP-8000 voice at 88.2 kHz for the SH-4, 32-bit integer: OSC 1 (Super Saw, pulse, saw, triangle), OSC 2 (pulse,
 * saw, triangle, noise, Triangle Mod), sync, cross and ring modulation, mixer, DC blocker, multimode filter, amplifier. Written from the sound chips' programs of the
 * original: the arithmetic, the clipping and the one-sample delays are theirs, kept to 32 bits. Signals are chip values
 * x 16, oscillator phases chip values x 256, filter and gain settings chip values x 256. A block adds into mix[] in chip
 * units. */
#ifndef JP_DSP_H
#define JP_DSP_H

#include <stdint.h>

#define JP_BLOCK 64                     /* 88.2 kHz samples: 32 output frames */
enum { JP_HP, JP_BP, JP_LP };
enum { JP_PULSE, JP_SAW, JP_TRI };      /* OSC 2 waveforms, as the patch numbers them */
enum { JP1_SUPERSAW = 0, JP1_TWM = 1, JP1_NOISE = 2, JP1_FEEDBACK = 3, JP1_PULSE = 4, JP1_SAW = 5, JP1_TRI = 6 };    /* OSC 1, the same */

/* the terms of an oscillator's shaper that follow its pitch */
struct jp_shaper {
    int32_t kk, c, w;                   /* saw */
    int32_t pw, c1, c2, c3;             /* pulse */
};

struct jp_dsp {
    uint32_t ph[7], step[7], ph2, step2;
    int32_t g_side, g_out, hf1, hf2;            /* Super Saw gains and its two high-pass coefficients */
    int32_t low1, band1, low2, band2;           /* Super Saw high passes */
    struct jp_shaper s1, s2;                    /* OSC 1, OSC 2 */
    int32_t shape1, shape1_to, pw, pw_to;       /* OSC 1 shape, OSC 2 width: gliding to what the control code wrote */
    int32_t mi, mb, dc, was1, was2;             /* balance gains, DC blocker, the mixer's one-sample delay */
    int32_t xd, xd_to, xm1, xm2;                /* cross modulation depth (gliding), the modulator's last samples */
    int32_t f, q, l1, b1, l2, b2, g;            /* filter and amplifier state */
    int32_t f_to, q_to, g_to;                   /* what the control code last wrote ... */
    int32_t f_k, g_k;                           /* ... and the glide per sample: rate / 16384 as rate << 18 */
    int32_t nx, nn, nf, nd, nf_to, nd_to;       /* noise: its recursion, its filter's cutoff and damping (gliding) */
    int32_t nb1, nl1, nb2, nl2;                 /* the noise filter's two stages */
    uint32_t phm;                               /* sync: OSC 1's master phase */
    int32_t ratio, sp, se;                      /* sync: OSC 2's ratio; the saw's last phase and edge term */
    uint8_t type, slope24, wave1, wave2, ring, sync;
    int32_t fb_x_to, fb_c1_to, fb_e_to;         /* feedback: the targets of the delay, the second tap's offset and the feedback gain */
    int32_t fb_a, fb_c, fb_e, fb_z, fb_q;       /* ... their glides, the DC blocker and the saw's phase */
    uint32_t fb_pos;                            /* ... the position in its history, counting down */
    uint16_t fb_ram[1 << 14];                   /* ... its history, as the chips' external memory keeps it (14 bit mantissa, 2 bit exponent) */
};

static inline int32_t jp_mh(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 32); }
static inline int32_t jp_sat24(int32_t v) { return v > 0x7fffff ? 0x7fffff : v < -0x800000 ? -0x800000 : v; }
static inline int32_t jp_clip(int32_t v) { const int32_t m = 0x7fffff << 4; return v > m ? m : v < -m ? -m : v; }
/* the chips' 15-bit product a x k / 2^(shift + 16), in their two 7-bit steps */
static inline int32_t jp_mul15(int32_t a, int32_t k, int shift)
{
    return ((a * (int8_t)(k >> 16)) >> shift) + (((a >> 7) * ((k >> 9) & 0x7f)) >> shift);
}

/* i: the oscillator's phase step */
static inline __attribute__((always_inline)) void jp_shaper_saw(struct jp_shaper *s, int32_t i)
{
    const int32_t a = jp_sat24((i * -32) >> 3), b = jp_sat24((a * 96) >> 5);
    s->kk = jp_sat24(0x800000 + ((a * 40) >> 7) + ((b * 88) >> 7)) << 8;
    s->c = jp_sat24(((b * 80) >> 5) + 0xC0000) + 0x800000;
    s->w = jp_sat24(0x100000 + jp_mul15(i, i, 6)) << 8;
}
static inline __attribute__((always_inline)) void jp_shaper_pulse(struct jp_shaper *s, int32_t i)
{
    const int32_t a2 = jp_sat24(2 * i);
    const int32_t u1 = jp_sat24((i * -128) >> 5), u2 = jp_sat24((u1 * 128) >> 5), u3 = jp_sat24((u2 * 128) >> 5);
    s->pw = jp_sat24(jp_mul15(a2, ~a2, 7) + 0x800000) << 5;
    s->c1 = jp_sat24(u1 + 0x800000) << 8;
    s->c2 = jp_sat24(u2 + 0x800000) << 8;
    s->c3 = jp_sat24(u3 + 0x800000);
}
static inline __attribute__((always_inline)) void jp_shaper_twm(struct jp_shaper *s, int32_t i)
{
    const int32_t a = jp_sat24((i * -64) >> 3), b = jp_sat24((a * 96) >> 5);
    s->kk = jp_sat24(0x800000 + ((a * 40) >> 7) + ((b * 88) >> 7)) << 8;
    s->c = jp_sat24(((b * 80) >> 5) + 0xC0000) + 0x800000;
}
static inline void jp_shaper_set(struct jp_shaper *s, int32_t i)
{
    jp_shaper_saw(s, i);
    jp_shaper_pulse(s, i);
}

/* The oscillators' settings: inc = OSC 1 phase step, side / detune = Super Saw words, k2 = OSC 2 pitch ratio
 * (0x80000 = unison), bal = balance word. Set wave1 first. Filter, amplifier and phases are not touched. */
static inline void jp_dsp_osc(struct jp_dsp *v, int32_t inc, int32_t side, int32_t detune, int32_t k2, int32_t bal)
{
    if (v->wave1 == JP1_SUPERSAW) {
        const int32_t d = jp_mul15(inc, detune, 7), dc = jp_sat24(d);
        const int32_t steps[7] = { inc, inc + d, inc - dc, inc + ((dc * 102) >> 5), inc + ((dc * -103) >> 5),
                                   inc + ((dc * 88) >> 4), inc + ((dc * -90) >> 4) };
        for (int i = 0; i < 7; i++) v->step[i] = (uint32_t)steps[i] << 8;
        const int32_t ck0 = jp_sat24((side * 70) >> 5), ck = ck0 >= 0 ? (~ck0 & 0x7fffff) : ~(ck0 & 0x7fffff);
        const int32_t hf = jp_sat24((inc * 98) >> 6);
        v->g_side = (int32_t)(int8_t)(side >> 16) << 25;
        v->g_out = (ck >> 9) << 17;
        v->hf1 = hf << 8;
        v->hf2 = hf << 9;
    } else {
        v->step[0] = (uint32_t)inc << 8;
        jp_shaper_set(&v->s1, jp_sat24(inc));
        if (v->wave1 == JP1_TWM) jp_shaper_twm(&v->s1, jp_sat24(inc));
    }
    const int32_t i2 = jp_sat24((jp_sat24(2 * jp_mul15(jp_sat24(inc), k2, 3)) * 64) >> 7);
    v->step2 = (uint32_t)i2 << 8;
    v->ratio = k2;
    jp_shaper_set(&v->s2, i2);
    v->mb = bal << 8;
    v->mi = (bal >= 0 ? (~bal & 0x7fffff) : ~(bal & 0x7fffff)) << 8;
}

/* The waveforms, a sample from the phase (chip value x 256); results are chip x 16.
 * saw: t = 1 - |phase|, d = c + kk t + t; OSC 2 gives d x phase x w, OSC 1 bends the phase by its shape first
 * pulse: z = width x pw + 1 - 2|phase|, then a polynomial that sharpens the edge as far as the pitch allows
 * triangle: OSC 2 gives the folded phase; OSC 1 bends the phase by its shape, folds it twice and shapes it again */
static inline __attribute__((always_inline)) int32_t jp_saw_d(const struct jp_shaper *s, int32_t ph)
{
    const int32_t t = 0x800000 - ((ph ^ (ph >> 31)) >> 8);
    return jp_sat24(s->c + (jp_mh(t, s->kk) << 5) + t);
}
static inline __attribute__((always_inline)) int32_t jp_wave_pulse(const struct jp_shaper *s, int32_t ph, int32_t width)
{
    const int32_t t = 0x800000 - (((ph ^ (ph >> 31)) >> 8) << 1);
    const int32_t y = jp_mh(width << 4, s->pw);
    const int32_t z = jp_sat24(y + t);
    const int32_t z4 = jp_sat24(z << 2);
    const int32_t x = jp_sat24(z + jp_mh(s->c1, z << 3) + jp_mh(s->c2, z4 << 3) + (z >= 0 ? s->c3 : -s->c3));
    return (((x << 4) + (x << 1) + x) >> 3) - (((y << 4) + (y << 2)) >> 3);         /* x x 19 / 128 - y x 20 / 128 */
}
static inline __attribute__((always_inline)) int32_t jp_wave_saw1(const struct jp_shaper *s, int32_t ph, int32_t shape)
{
    const int32_t p3 = jp_mh(jp_mh(ph, ph) << 1, ph) << 1;
    const int32_t q = jp_sat24(((ph >> 3) + (ph >> 4) - (p3 >> 3) + jp_mh(p3 - ph, shape << 8)) >> 5);
    const int32_t x = jp_sat24(jp_mh(q << 8, jp_saw_d(s, ph) << 8) >> 7);
    const int32_t y = jp_sat24(jp_mh(x << 8, s->w) >> 5);
    return jp_sat24((y * 23) >> 5) << 4;
}
static inline __attribute__((always_inline)) int32_t jp_wave_tri1(int32_t ph, int32_t shape)
{
    const int32_t sh = shape << 8;
    const int32_t h = (ph >> 1) + 0x40000000;
    const int32_t h3 = jp_mh(jp_mh(h, h) << 1, h) << 1;
    const int32_t m = h + (jp_mh(h3 - h, sh) << 1);
    const int32_t f = (m - 0x40000000) << 1;
    const int32_t v = ((f ^ (f >> 31)) - 0x40000000) << 1;
    const int32_t v3 = jp_mh(jp_mh(v, v) << 1, v) << 1;
    const int32_t q = jp_sat24(((v >> 3) + jp_mh((v3 >> 1) - (v >> 1), sh) * 2) >> 5);
    const int32_t x = jp_mh(q << 8, 0x7fffffff - (sh >> 1)) >> 7;
    return (x * 39) >> 3;
}

/* Triangle Mod: a triangle of the phase, stretched by the shape and wrapped, with the saw's kind of edge term */
static inline __attribute__((always_inline)) int32_t jp_wave_twm(const struct jp_shaper *s, int32_t ph, int32_t shape)
{
    const int32_t t = 0x800000 - 2 * ((ph ^ (ph >> 31)) >> 8);
    const int32_t b = (int32_t)((uint32_t)(((t * 72) >> 6) + jp_mh(t << 1, shape << 8)) << 8) >> 8;
    const int32_t f = 0x800000 - ((b ^ (b >> 31)) & 0x7fffff);
    const int32_t d = jp_sat24(s->c + jp_mh(f << 5, s->kk) + f);
    return (jp_sat24(jp_mh(b << 1, d << 8)) * 20) >> 3;
}

/* passes over a block, so that each loop's values stay in registers */
static __attribute__((noinline)) void jp_pass_supersaw(struct jp_dsp *v, int32_t *out)
{
    uint32_t p0 = v->ph[0], p1 = v->ph[1], p2 = v->ph[2], p3 = v->ph[3], p4 = v->ph[4], p5 = v->ph[5], p6 = v->ph[6];
    int32_t low1 = v->low1, band1 = v->band1, low2 = v->low2, band2 = v->band2;
    const int32_t g_side = v->g_side, g_out = v->g_out, hf1 = v->hf1, hf2 = v->hf2;
    int n = JP_BLOCK;
    do {
        p0 += v->step[0]; p1 += v->step[1]; p2 += v->step[2]; p3 += v->step[3];
        p4 += v->step[4]; p5 += v->step[5]; p6 += v->step[6];
        const int32_t sides = ((int32_t)p1 >> 3) + ((int32_t)p2 >> 3) + ((int32_t)p3 >> 3) +
                              ((int32_t)p4 >> 3) + ((int32_t)p5 >> 3) + ((int32_t)p6 >> 3);
        int32_t x = jp_mh(sides, g_side) + jp_mh((int32_t)p0 >> 3, 25 << 25);
        const int32_t lim = 0x7fffff << 5;
        x = x > lim ? lim : x < -lim ? -lim : x;                /* the summed saws clip: part of the sound */
        x = jp_mh(x, g_out) << 2;
        low1 += jp_mh(band1, hf1) << 1;
        const int32_t h1 = (x >> 1) - low1 - band1;
        low2 += jp_mh(band2, hf2) << 1;
        band1 += jp_mh(h1, hf2) << 1;
        const int32_t h2 = jp_mh(h1, 40 << 25) - low2 - band2;
        band2 += jp_mh(h2, hf2) << 1;
        *out++ = jp_clip(jp_mh(h2, 29 << 26) << 1);             /* x 14.5 / 16 */
    } while (--n);
    v->ph[0] = p0; v->ph[1] = p1; v->ph[2] = p2; v->ph[3] = p3; v->ph[4] = p4; v->ph[5] = p5; v->ph[6] = p6;
    v->low1 = low1; v->band1 = band1; v->low2 = low2; v->band2 = band2;
}

static inline __attribute__((always_inline)) void jp_osc1(struct jp_dsp *v, int32_t *out, const int wave)
{
    uint32_t p = v->ph[0];
    int32_t shape = v->shape1;
    const uint32_t step = v->step[0];
    const int32_t to = v->shape1_to;
    const struct jp_shaper s = v->s1;
    int n = JP_BLOCK;
    do {
        p += step;
        const int32_t was = shape;
        shape += (jp_sat24(to - shape) >> 7) >> 4;
        *out++ = wave == JP1_PULSE ? jp_wave_pulse(&s, (int32_t)p, was)
                 : wave == JP1_TWM ? jp_wave_twm(&s, (int32_t)p, shape)
                 : wave == JP1_SAW ? jp_wave_saw1(&s, (int32_t)p, shape) : jp_wave_tri1((int32_t)p, shape);
    } while (--n);
    v->ph[0] = p;
    v->shape1 = shape;
}
/* Cross modulation: OSC 1's step moves with every sample of OSC 2 (mod, chip units), by the depth word / 128 x 51. The
 * pulse's and the saw's shapers take their pitch from the moved step, as on the chip. */
static inline __attribute__((always_inline)) void jp_osc1_xmod(struct jp_dsp *v, const int32_t *mod, int32_t *out,
                                                               const int wave)
{
    uint32_t p = v->ph[0];
    int32_t shape = v->shape1, depth = v->xd;
    const int32_t inc = (int32_t)(v->step[0] >> 8), to = v->shape1_to, depth_to = v->xd_to;
    struct jp_shaper s = v->s1;
    int n = JP_BLOCK;
    do {
        depth += (depth_to - depth) >> 9;
        const int32_t k = (depth * 51) >> 7;
        int32_t i = (int32_t)((uint32_t)(inc + jp_mul15(*mod++, k, 7)) << 8) >> 8;
        if (wave == JP1_TRI) i = jp_sat24(jp_sat24(i + 0x400000) - 0x400000);
        p += (uint32_t)i << 8;
        const int32_t was = shape;
        shape += (jp_sat24(to - shape) >> 7) >> 4;
        if (wave == JP1_SAW) {
            jp_shaper_saw(&s, i);
            *out++ = jp_wave_saw1(&s, (int32_t)p, shape);
        } else if (wave == JP1_PULSE) {
            jp_shaper_pulse(&s, i);
            *out++ = jp_wave_pulse(&s, (int32_t)p, was);
        } else if (wave == JP1_TWM) {
            jp_shaper_twm(&s, i);
            *out++ = jp_wave_twm(&s, (int32_t)p, shape);
        } else {
            *out++ = jp_wave_tri1((int32_t)p, shape);
        }
    } while (--n);
    v->ph[0] = p;
    v->shape1 = shape;
    v->xd = depth;
}
static __attribute__((noinline)) void jp_pass_pulse1x(struct jp_dsp *v, const int32_t *mod, int32_t *out)
{
    jp_osc1_xmod(v, mod, out, JP1_PULSE);
}
static __attribute__((noinline)) void jp_pass_saw1x(struct jp_dsp *v, const int32_t *mod, int32_t *out)
{
    jp_osc1_xmod(v, mod, out, JP1_SAW);
}
static __attribute__((noinline)) void jp_pass_twmx(struct jp_dsp *v, const int32_t *mod, int32_t *out)
{
    jp_osc1_xmod(v, mod, out, JP1_TWM);
}
static __attribute__((noinline)) void jp_pass_tri1x(struct jp_dsp *v, const int32_t *mod, int32_t *out)
{
    jp_osc1_xmod(v, mod, out, JP1_TRI);
}

/* OSC 1 Feedback: a saw whose output comes back through a delay of one period and a second, shorter tap, the sound
 * chips' external memory in 2^14 words (the longest delay, at the lowest keys, is 16383 samples). Chip 0 core 1 words
 * 0x3C-0x9B; bit exact against the chip's program in research/fb_lean_test.c. mod = OSC 2 for cross modulation, or 0. */
static inline __attribute__((always_inline)) uint16_t jp_fb_pack(int32_t v)
{
    for (unsigned e = 0; e < 4; ++e) {
        const int32_t m = v >> (4 + 2 * e);
        if (m >= -8192 && m <= 8191) return (uint16_t)((m & 0x3fff) | (e << 14));
    }
    return 0;
}
static inline __attribute__((always_inline)) int32_t jp_fb_unpack(uint16_t v)
{
    return (int32_t)(((v & 0x1fff) - (v & 0x2000)) * (1 << (4 + 2 * (v >> 14))));
}
/* two neighbouring words of the history, mixed by the 7 high bits of the offset's fraction, each product twice */
static inline __attribute__((always_inline)) int32_t jp_fb_tap(const uint16_t *ram, uint32_t pos, uint32_t var)
{
    const uint32_t a = pos + ((var >> 12) & 0x3ffff);
    const int32_t x0 = jp_fb_unpack(ram[a & 0x3fff]), x1 = jp_fb_unpack(ram[(a + 1) & 0x3fff]), h = (var >> 5) & 0x7f;
    return jp_sat24(((x0 * (127 - h)) >> 7) * 2 + ((x1 * h) >> 7) * 2);
}
static __attribute__((noinline)) void jp_pass_feedback(struct jp_dsp *v, const int32_t *mod, int32_t *out)
{
    int32_t a = v->fb_a, c = v->fb_c, e = v->fb_e, z = v->fb_z, q = v->fb_q, depth = v->xd;
    uint32_t pos = v->fb_pos;
    const int32_t step = (int32_t)(v->step[0] >> 8), xt = v->fb_x_to, ct = v->fb_c1_to, et = v->fb_e_to, dt = v->xd_to;
    uint16_t *const ram = v->fb_ram;
    int n = JP_BLOCK;
    do {
        const int32_t k0 = jp_sat24((c >> 1) + 0x200000);
        const int32_t s6 = jp_fb_tap(ram, pos, (uint32_t)a * 8);
        const int32_t s11 = jp_fb_tap(ram, pos, (uint32_t)jp_mul15(a, k0, 3));
        const int32_t k2 = jp_sat24((e * 51) >> 6), k1 = jp_sat24((depth * 51) >> 7);
        const int32_t s12 = jp_sat24(((q * 70) >> 7) + ((s6 * 40) >> 7) + jp_mul15(s11, k2, 7));
        const int32_t s14 = jp_sat24(((s12 * 127) >> 7) + (((s12 >> 7) * 96) >> 7) + z);
        const int32_t s17 = jp_sat24((s14 * 42) >> 6);
        ram[pos & 0x3fff] = jp_fb_pack(s17);
        *out++ = jp_sat24((s17 * 23) >> 6) << 4;
        z = jp_sat24((-s14 >> 7) + (((s14 >> 7) * 64) >> 7) + z);
        q = (int32_t)((uint32_t)(jp_mul15(jp_sat24(mod ? *mod++ : 0), k1, 7) + step + q) << 8) >> 8;
        a = jp_sat24(a + (jp_sat24(xt - a) >> 7));
        e = jp_sat24(e + (((jp_sat24(et - e) >> 7) * 8) >> 7));
        c = jp_sat24(c + (((jp_sat24(ct - c) >> 7) * 8) >> 7));
        depth = jp_sat24(depth + (((jp_sat24(dt - depth) >> 7) * 32) >> 7));
        pos--;
    } while (--n);
    v->fb_a = a; v->fb_c = c; v->fb_e = e; v->fb_z = z; v->fb_q = q; v->fb_pos = pos; v->xd = depth;
    v->ph[0] += (uint32_t)JP_BLOCK * v->step[0];
}

/* OSC 1 noise: a two-value recursion that wraps at 24 bits (kept to the bit) through two state-variable stages. It
 * does not use the pitch; the control code moves the filter with it. */
static __attribute__((noinline)) void jp_pass_noise(struct jp_dsp *v, int32_t *out)
{
    int32_t x = v->nx, no = v->nn, f = v->nf, d = v->nd;
    int32_t b1 = v->nb1, l1 = v->nl1, b2 = v->nb2, l2 = v->nl2;
    const int32_t f_to = v->nf_to, d_to = v->nd_to;
    const int32_t gain = jp_sat24(jp_sat24((d * 38) >> 3) + 0x170A00) << 8;
    int n = JP_BLOCK;
    do {
        const int32_t was = no;
        x = (int32_t)((uint32_t)(0x3E7900 + ((x * -116) >> 6) + (((x >> 7) * 83) >> 6) + ((no * 127) >> 7) +
                                 (((no >> 7) * 62) >> 7)) << 8) >> 8;
        const int32_t y = (int32_t)((uint32_t)(((x * -127) >> 6) + (((x >> 7) * 58) >> 6) + ((no * 126) >> 6) +
                                               (((no >> 7) * 39) >> 6)) << 8) >> 8;
        no = y >> 1;
        f += (jp_sat24(f_to - f) >> 7) >> 4;
        d += (jp_sat24(d_to - d) >> 7) >> 4;
        const int32_t fk = f << 8, dk = d << 8;
        const int32_t nl1 = jp_sat24(jp_mh(b1 << 1, fk) + l1);
        const int32_t t1 = jp_sat24(nl1 + jp_mh(b1 << 2, dk));
        const int32_t nl2 = jp_sat24(jp_mh(b2 << 1, fk) + l2);
        const int32_t h1 = jp_sat24(-t1 + jp_mh(was << 1, dk) + (was >> 9));
        const int32_t t2 = jp_sat24(nl2 + jp_mh(b2 << 2, dk));
        b1 = jp_sat24(jp_mh(h1 << 1, fk) + b1);
        const int32_t h2 = jp_sat24(-t2 + ((l1 * 53) >> 6) + (((l1 >> 7) * 97) >> 6));
        b2 = jp_sat24(b2 + jp_mh(h2 << 1, fk));
        *out++ = (jp_sat24(jp_mh(l2 << 2, gain)) * 60) >> 3;
        l1 = nl1;
        l2 = nl2;
    } while (--n);
    v->nx = x; v->nn = no; v->nf = f; v->nd = d;
    v->nb1 = b1; v->nl1 = l1; v->nb2 = b2; v->nl2 = l2;
}

static __attribute__((noinline)) void jp_pass_pulse1(struct jp_dsp *v, int32_t *out) { jp_osc1(v, out, JP1_PULSE); }
static __attribute__((noinline)) void jp_pass_saw1(struct jp_dsp *v, int32_t *out) { jp_osc1(v, out, JP1_SAW); }
static __attribute__((noinline)) void jp_pass_twm(struct jp_dsp *v, int32_t *out) { jp_osc1(v, out, JP1_TWM); }
static __attribute__((noinline)) void jp_pass_tri1(struct jp_dsp *v, int32_t *out) { jp_osc1(v, out, JP1_TRI); }

/* one sample of OSC 2: steps the phase *q (and the pulse width *pw) */
static inline __attribute__((always_inline)) int32_t jp_osc2_sample(uint32_t *q, uint32_t step, const struct jp_shaper *s,
                                                                    int32_t *pw, int32_t pw_to, const int wave)
{
    if (wave == JP_TRI) {                       /* of the phase before this step */
        const int32_t ph = (int32_t)*q;
        *q += step;
        return (((ph ^ (ph >> 31)) >> 8) - 0x400000) * 10;
    }
    *q += step;
    const int32_t ph = (int32_t)*q;
    if (wave == JP_SAW) return jp_mh(jp_mh(jp_saw_d(s, ph) << 8, ph) << 1, s->w) << 1 >> 3;
    *pw += (jp_sat24(pw_to - *pw) >> 7) >> 4;
    return jp_wave_pulse(s, ph, *pw);
}

/* the mixer and the DC blocker, with the mixer's one-sample delay */
#define JP_MIX(in1, in2, out) do { \
        int32_t m = jp_clip((jp_mh(was1, mi) << 1) + (jp_mh(was2, mb) << 1)); \
        m = jp_clip(m + dc); \
        dc -= m >> 11; \
        was1 = (in1); \
        was2 = (in2); \
        (out) = m; \
    } while (0)

/* OSC 2, mixer and DC blocker; buf: OSC 1 in, mix out */
static inline __attribute__((always_inline)) void jp_osc2_mix(struct jp_dsp *v, int32_t *buf, const int wave)
{
    uint32_t q2 = v->ph2;
    int32_t dc = v->dc, was1 = v->was1, was2 = v->was2, pw = v->pw;
    const uint32_t step2 = v->step2;
    const int32_t mi = v->mi, mb = v->mb, pw_to = v->pw_to;
    const struct jp_shaper s = v->s2;
    int n = JP_BLOCK;
    do {
        const int32_t o2 = jp_osc2_sample(&q2, step2, &s, &pw, pw_to, wave);
        JP_MIX(*buf, o2, *buf);
        buf++;
    } while (--n);
    v->ph2 = q2; v->dc = dc; v->was1 = was1; v->was2 = was2; v->pw = pw;
}
static __attribute__((noinline)) void jp_pass_pulse(struct jp_dsp *v, int32_t *buf) { jp_osc2_mix(v, buf, JP_PULSE); }
static __attribute__((noinline)) void jp_pass_saw(struct jp_dsp *v, int32_t *buf) { jp_osc2_mix(v, buf, JP_SAW); }
static __attribute__((noinline)) void jp_pass_tri(struct jp_dsp *v, int32_t *buf) { jp_osc2_mix(v, buf, JP_TRI); }

/* For cross modulation OSC 2 runs first: its output into out, and into mod what moves OSC 1. That is OSC 2 one sample
 * later for the saw and the triangle (the triangle before its output gain) and two samples later for the pulse. */
static inline __attribute__((always_inline)) void jp_osc2_alone(struct jp_dsp *v, int32_t *out, int32_t *mod,
                                                                const int wave)
{
    uint32_t q2 = v->ph2;
    int32_t pw = v->pw, m1 = v->xm1, m2 = v->xm2;
    const uint32_t step2 = v->step2;
    const int32_t pw_to = v->pw_to;
    const struct jp_shaper s = v->s2;
    int n = JP_BLOCK;
    do {
        const uint32_t was = q2;
        const int32_t o2 = jp_osc2_sample(&q2, step2, &s, &pw, pw_to, wave);
        *out++ = o2;
        if (wave == JP_PULSE) {
            *mod++ = m2;
            m2 = m1;
        } else {
            *mod++ = m1;
        }
        m1 = wave == JP_TRI ? ((((int32_t)was ^ ((int32_t)was >> 31)) >> 8) - 0x400000) : jp_sat24(o2 >> 4);
    } while (--n);
    v->ph2 = q2; v->pw = pw; v->xm1 = m1; v->xm2 = m2;
}
static __attribute__((noinline)) void jp_pass_pulse2(struct jp_dsp *v, int32_t *o, int32_t *m) { jp_osc2_alone(v, o, m, JP_PULSE); }
static __attribute__((noinline)) void jp_pass_saw2(struct jp_dsp *v, int32_t *o, int32_t *m) { jp_osc2_alone(v, o, m, JP_SAW); }
static __attribute__((noinline)) void jp_pass_tri2(struct jp_dsp *v, int32_t *o, int32_t *m) { jp_osc2_alone(v, o, m, JP_TRI); }
/* Oscillator sync: OSC 2 has no phase of its own. It is worked out from OSC 1's master phase times the ratio, from two
 * samples before (the saw: three), with the chips' edge terms. Also gives the cross modulation signal. */
static inline int32_t jp_fold24(int32_t x) { return (x ^ (x >> 31)) & 0x7fffff; }
static inline __attribute__((always_inline)) void jp_osc2_sync(struct jp_dsp *v, int32_t *out, int32_t *mod,
                                                               const int wave)
{
    const uint32_t step = v->step[0];
    const int32_t inc = (int32_t)step >> 8, r = v->ratio, rk = r << 5, pw_to = v->pw_to;
    uint32_t m = v->phm - (wave == JP_SAW ? 3u : 2u) * step;
    int32_t pw = v->pw, p1 = v->sp, e1 = v->se, m1 = v->xm1, m2 = v->xm2;
    /* the terms that follow the pitch hold for the whole block */
    const int32_t slave = jp_sat24(2 * jp_mul15(inc, r, 3)) >> 1;
    const int32_t sh = wave == JP_TRI ? inc : slave;
    const int32_t A = jp_sat24((sh * -32) >> 3), B = jp_sat24((A * 96) >> 5);
    const int32_t kk = jp_sat24(0x800000 + ((A * 40) >> 7) + ((B * 88) >> 7)) << 8;
    const int32_t c = jp_sat24(((B * 80) >> 5) + 0xC0000) + 0x800000;
    const int32_t w = wave == JP_SAW ? jp_sat24(jp_mul15(inc, inc, 6) + 0x100000) << 8 : 0;
    const int32_t j = jp_mul15(-0x800000, ~r, 3);
    const int32_t v2 = jp_sat24(0x800000 - jp_fold24((int32_t)((uint32_t)(2 * j) << 8) >> 8));
    struct jp_shaper s;
    jp_shaper_pulse(&s, slave);
    if (wave == JP_PULSE) {
        const int32_t a2 = jp_sat24(2 * slave);
        s.pw = jp_sat24(jp_mul15(a2, a2, 7) + 0x800000) << 5;       /* not a2 x ~a2 as without sync */
    }
    int n = JP_BLOCK;
    do {
        m += step;
        const int32_t M = (int32_t)m >> 8;
        const int32_t x8 = jp_mh(M << 8, rk);                       /* M x ratio, not wrapped */
        int32_t o;
        if (wave == JP_SAW) {
            const int32_t s8 = x8 + (r << 4);
            const int32_t P = (int32_t)((uint32_t)(s8 - 0x800000) << 8) >> 8;
            const int32_t y = jp_sat24(0x800000 - jp_sat24(s8));
            const int32_t e = jp_sat24(0x800000 + y - jp_fold24(P));
            const int32_t f = 0x800000 - jp_fold24(M);
            const int32_t m15 = jp_sat24((jp_mh(e << 5, kk)) + e + c);
            const int32_t m13 = jp_sat24((jp_mh(f << 5, kk)) + f + c);
            const int32_t edge = jp_sat24(jp_mh(e1 << 1, p1 << 8));
            const int32_t h = jp_sat24((edge >> 1) + 0x400000);
            const int32_t z = jp_sat24(jp_mh(h << 2, m13 << 8) - 0x800000);
            o = jp_sat24(jp_mh(z << 2, w)) << 4;
            e1 = m15;
            p1 = P;
        } else if (wave == JP_PULSE) {
            const int32_t P = (int32_t)((uint32_t)x8 << 8) >> 8;
            const int32_t t = jp_sat24(0x800000 - 2 * jp_fold24(P));
            pw += (jp_sat24(pw_to - pw) >> 7) >> 4;
            const int32_t y = jp_mh(pw << 4, s.pw);
            const int32_t z = jp_sat24(y + t);
            const int32_t z4 = jp_sat24(z << 2);
            const int32_t q = jp_sat24(jp_mh(s.c1, z << 3) + jp_mh(s.c2, z4 << 3) + (z >= 0 ? s.c3 : -s.c3));
            o = (((q << 4) + (q << 1) + q) >> 3) - (((jp_sat24(y) << 4) + (jp_sat24(y) << 2)) >> 3);
        } else {
            const int32_t P = (int32_t)((uint32_t)(x8 + j - 0x800000) << 8) >> 8;
            const int32_t u = jp_sat24(0x800000 - 2 * jp_fold24(P));
            const int32_t q = 0x800000 - jp_fold24(M);
            const int32_t d = jp_sat24(c + jp_mh(q << 5, kk) + q);
            const int32_t h = jp_sat24((v2 >> 1) + (u >> 1));
            o = (jp_sat24(jp_mh(h << 2, d << 8) - v2) * 40) >> 3;
        }
        *out++ = o;
        /* the modulator: the saw's is half its output, the triangle's is nothing */
        if (wave == JP_TRI) {
            *mod++ = 0;
        } else {
            *mod++ = m2;
            m2 = m1;
            m1 = wave == JP_SAW ? o >> 5 : o >> 4;
        }
    } while (--n);
    v->phm += JP_BLOCK * step;
    v->pw = pw; v->sp = p1; v->se = e1; v->xm1 = m1; v->xm2 = m2;
}
static __attribute__((noinline)) void jp_sync_pulse(struct jp_dsp *v, int32_t *o, int32_t *m) { jp_osc2_sync(v, o, m, JP_PULSE); }
static __attribute__((noinline)) void jp_sync_saw(struct jp_dsp *v, int32_t *o, int32_t *m) { jp_osc2_sync(v, o, m, JP_SAW); }
static __attribute__((noinline)) void jp_sync_tri(struct jp_dsp *v, int32_t *o, int32_t *m) { jp_osc2_sync(v, o, m, JP_TRI); }

/* Ring modulation: OSC 2's mixer input is OSC 2 x OSC 1 / 2^21 (chip values) instead */
static inline int32_t jp_ring(int32_t o2, int32_t o1) { return jp_clip(jp_mh(o2 << 3, o1 << 3) << 1); }

/* the mixer of OSC 1 (buf) and OSC 2 (o2) that ran by itself */
static inline __attribute__((always_inline)) void jp_mix2(struct jp_dsp *v, int32_t *buf, const int32_t *o2, const int ring)
{
    int32_t dc = v->dc, was1 = v->was1, was2 = v->was2;
    const int32_t mi = v->mi, mb = v->mb;
    int n = JP_BLOCK;
    do {
        const int32_t b = ring ? jp_ring(*o2, *buf) : *o2;
        o2++;
        JP_MIX(*buf, b, *buf);
        buf++;
    } while (--n);
    v->dc = dc; v->was1 = was1; v->was2 = was2;
}
static __attribute__((noinline)) void jp_pass_mix(struct jp_dsp *v, int32_t *buf, const int32_t *o2) { jp_mix2(v, buf, o2, 0); }
static __attribute__((noinline)) void jp_pass_ring(struct jp_dsp *v, int32_t *buf, const int32_t *o2) { jp_mix2(v, buf, o2, 1); }

/* two state-variable stages; type and slope pick the second stage's input and the output, as the chips do */
static inline __attribute__((always_inline)) void jp_filter_amp(struct jp_dsp *v, const int32_t *in, int32_t *mix,
                                                                const int type, const int slope24)
{
    int32_t f = v->f, q = v->q, l1 = v->l1, b1 = v->b1, l2 = v->l2, b2 = v->b2, g = v->g;
    const int32_t f_to = v->f_to, q_to = v->q_to, g_to = v->g_to, f_k = v->f_k, g_k = v->g_k;
    int n = JP_BLOCK;
    do {
        f += jp_mh(f_to - f, f_k);
        q += (q_to - q) >> 9;
        const int32_t was_l1 = l1, was_b1 = b1, was_l2 = l2, was_b2 = b2;
        l1 = jp_clip(l1 + (jp_mh(b1, f) << 1));
        const int32_t high1 = jp_clip(*in++ - jp_clip(l1 + (jp_mh(b1, q) << 2)));
        l2 = jp_clip(l2 + (jp_mh(b2, f) << 1));
        b1 = jp_clip(b1 + (jp_mh(high1, f) << 1));
        const int32_t in2 = type == JP_HP ? high1 : type == JP_BP ? was_b1 : was_l1;
        const int32_t high2 = jp_clip((jp_mh(in2, q) << 2) - jp_clip(l2 + (jp_mh(b2, q) << 2)));
        b2 = jp_clip(b2 + (jp_mh(high2, f) << 1));
        const int32_t out = slope24 ? (type == JP_HP ? high2 : type == JP_BP ? was_b2 : was_l2)
                                    : (type == JP_HP ? high1 : type == JP_BP ? was_b1 : was_l1);
        g += jp_mh(g_to - g, g_k);
        *mix++ += jp_mh(out, g) >> 3;
    } while (--n);
    v->f = f; v->q = q; v->l1 = l1; v->b1 = b1; v->l2 = l2; v->b2 = b2; v->g = g;
}
static __attribute__((noinline)) void jp_pass_lp(struct jp_dsp *v, const int32_t *in, int32_t *mix)
{
    jp_filter_amp(v, in, mix, JP_LP, v->slope24);
}
static __attribute__((noinline)) void jp_pass_bp(struct jp_dsp *v, const int32_t *in, int32_t *mix)
{
    jp_filter_amp(v, in, mix, JP_BP, v->slope24);
}
static __attribute__((noinline)) void jp_pass_hp(struct jp_dsp *v, const int32_t *in, int32_t *mix)
{
    jp_filter_amp(v, in, mix, JP_HP, v->slope24);
}

/* The chips' voice sum is twice the voices' outputs added up, clipped to 24 bits; here it stays halved */
static inline int32_t jp_bus(int32_t mix) { return mix > 0x3fffff ? 0x3fffff : mix < -0x400000 ? -0x400000 : mix; }

/* The tone control (chip 3), on the sum of the voices: a low shelf (BASS) and then a high shelf (TREBLE), each one
 * pole and one zero that move linearly with the knob, 64 = flat. Cutting treble keeps the level at DC with a gain after
 * the first stage, boosting it with a gain after the second. Both stages clip as the chip's do. */
struct jp_tone {
    int32_t zb, pb, g1, zt, pt, g2;     /* coefficients / 2^14, gains: g1 / 2^13, g2 / 2^11 */
    int32_t x1, y1, u1, u2, y2;         /* chip values x 16 */
};
static inline void jp_tone_set(struct jp_tone *t, int bass, int treble)
{
    const int32_t low = bass < 64 ? 64 - bass : 0, high = bass > 64 ? bass - 64 : 0;
    const int32_t cut = treble < 64 ? 64 - treble : 0, boost = treble > 64 ? treble - 64 : 0;
    t->zb = 15872 + low * 8;
    t->pb = 15871 + high * 8;
    t->zt = 15295 - cut * 64;
    t->pt = 15294 - boost * 64;
    t->g1 = cut ? (int32_t)(8192u * 1090u / (uint32_t)(16384 - t->zt)) : 8192;
    t->g2 = boost ? (int32_t)(2048u * (uint32_t)(16384 - t->pt) / 1089u) : 2048;
}
static __attribute__((noinline)) void jp_tone_block(struct jp_tone *t, int32_t mix[JP_BLOCK])
{
    int32_t x1 = t->x1, y1 = t->y1, u1 = t->u1, u2 = t->u2, y2 = t->y2;
    const int32_t zb = t->zb << 16, pb = t->pb << 16, zt = t->zt << 16, pt = t->pt << 16;
    const int32_t g1 = t->g1 << 16, g2 = t->g2 << 16;
    for (int i = 0; i < JP_BLOCK; i++) {
        const int32_t x = jp_bus(mix[i]) << 5;                 /* the chip's sum x 16 */
        y1 = jp_clip(x - jp_mh(x1 << 2, zb) + jp_mh(y1 << 2, pb));
        x1 = x;
        y2 = jp_clip(u1 - jp_mh(u2 << 2, zt) + jp_mh(y2 << 2, pt));
        u2 = u1;
        u1 = jp_mh(y1 << 3, g1);
        mix[i] = (jp_mh(y2 << 3, g2) << 2) >> 5;
    }
    t->x1 = x1; t->y1 = y1; t->u1 = u1; t->u2 = u2; t->y2 = y2;
}

static inline void jp_dsp_block(struct jp_dsp *v, int32_t mix[JP_BLOCK])
{
    int32_t buf[JP_BLOCK];
    /* cross modulation does nothing to the Super Saw or the noise */
    const int xmod = v->wave1 != JP1_SUPERSAW && v->wave1 != JP1_NOISE && (v->xd_to || v->xd > 0x100);
    int32_t o2[JP_BLOCK], mod[JP_BLOCK];
    /* with sync, cross or ring modulation OSC 2 runs by itself, and with cross modulation before OSC 1 */
    if (v->sync) {
        if (v->wave2 == JP_SAW) jp_sync_saw(v, o2, mod);
        else if (v->wave2 == JP_PULSE) jp_sync_pulse(v, o2, mod);
        else jp_sync_tri(v, o2, mod);
    } else if (xmod || v->ring) {
        if (v->wave2 == JP_SAW) jp_pass_saw2(v, o2, mod);
        else if (v->wave2 == JP_PULSE) jp_pass_pulse2(v, o2, mod);
        else jp_pass_tri2(v, o2, mod);
    }
    if (v->wave1 == JP1_FEEDBACK) jp_pass_feedback(v, xmod ? mod : 0, buf);
    else if (xmod) {
        if (v->wave1 == JP1_PULSE) jp_pass_pulse1x(v, mod, buf);
        else if (v->wave1 == JP1_SAW) jp_pass_saw1x(v, mod, buf);
        else if (v->wave1 == JP1_TWM) jp_pass_twmx(v, mod, buf);
        else jp_pass_tri1x(v, mod, buf);
    } else {
        if (v->wave1 == JP1_SUPERSAW) jp_pass_supersaw(v, buf);
        else if (v->wave1 == JP1_NOISE) jp_pass_noise(v, buf);
        else if (v->wave1 == JP1_PULSE) jp_pass_pulse1(v, buf);
        else if (v->wave1 == JP1_SAW) jp_pass_saw1(v, buf);
        else if (v->wave1 == JP1_TWM) jp_pass_twm(v, buf);
        else jp_pass_tri1(v, buf);
    }
    if (v->ring) jp_pass_ring(v, buf, o2);
    else if (xmod || v->sync) jp_pass_mix(v, buf, o2);
    else if (v->wave2 == JP_SAW) jp_pass_saw(v, buf);
    else if (v->wave2 == JP_PULSE) jp_pass_pulse(v, buf);
    else jp_pass_tri(v, buf);
    if (v->type == JP_LP) jp_pass_lp(v, buf, mix);
    else if (v->type == JP_BP) jp_pass_bp(v, buf, mix);
    else jp_pass_hp(v, buf, mix);
}

#endif
