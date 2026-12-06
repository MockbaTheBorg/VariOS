/* See dx.h. Names and order of the code follow Dexed so the two can be compared. */
#include "dx.h"

#define N     DX_N
#define LG_N  DX_LG_N

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline int iabs(int a) { return a < 0 ? -a : a; }
static inline int32_t mulshift(int32_t a, int32_t b, int shift) { return (int32_t)(((int64_t)a * b) >> shift); }

static inline int32_t sin_lookup(int32_t phase)
{
    const int SHIFT = 24 - 10;
    int lowbits = phase & ((1 << SHIFT) - 1);
    int i = (phase >> (SHIFT - 1)) & (1023 << 1);
    return dx_sintab[i + 1] + mulshift(dx_sintab[i], lowbits, SHIFT);
}

static inline int32_t exp2_lookup(int32_t x)
{
    const int SHIFT = 24 - 10;
    int lowbits = x & ((1 << SHIFT) - 1);
    int i = (x >> (SHIFT - 1)) & (1023 << 1);
    int32_t y = dx_exp2tab[i + 1] + mulshift(dx_exp2tab[i], lowbits, SHIFT);
    return y >> ((6 - (x >> 24)) & 31);   /* count masked as the PC does it; SH-4 would shift left */
}

static int32_t freq_lookup(int32_t logfreq)
{
    int ix = (logfreq & 0xffffff) >> 14;
    int32_t y0 = dx_freqlut[ix], y1 = dx_freqlut[ix + 1];
    int32_t y = y0 + mulshift(y1 - y0, logfreq & 0x3fff, 14);
    return y >> ((20 - (logfreq >> 24)) & 31);   /* above the table: as Dexed on a PC */
}

/* ---------- envelope ---------- */

static const uint8_t levellut[20] = { 0, 5, 9, 13, 17, 20, 23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 42, 43, 45, 46 };

static const int32_t statics[] = {
    1764000, 1764000, 1411200, 1411200, 1190700, 1014300, 992250, 882000, 705600, 705600, 584325, 507150, 502740,
    441000, 418950, 352800, 308700, 286650, 253575, 220500, 220500, 176400, 145530, 145530, 125685, 110250, 110250,
    88200, 88200, 74970, 61740, 61740, 55125, 48510, 44100, 37485, 31311, 30870, 27562, 27562, 22050, 18522, 17640,
    15435, 14112, 13230, 11025, 9261, 9261, 7717, 6615, 6615, 5512, 5512, 4410, 3969, 3969, 3439, 2866, 2690, 2249,
    1984, 1896, 1808, 1411, 1367, 1234, 1146, 926, 837, 837, 705, 573, 573, 529, 441, 441
};

static int scaleoutlevel(int l) { return l >= 20 ? 28 + l : levellut[l]; }

static void env_advance(struct dx_env *e, int newix)
{
    e->ix = newix;
    if (e->ix >= 4) return;
    int newlevel = e->levels[e->ix];
    int actual = scaleoutlevel(newlevel) >> 1;
    actual = (actual << 6) + e->outlevel - 4256;
    actual = actual < 16 ? 16 : actual;
    e->targetlevel = actual << 16;
    e->rising = e->targetlevel > e->level;

    int qrate = (e->rates[e->ix] * 41) >> 6;
    qrate += e->rate_scaling;
    qrate = imin(qrate, 63);

    if (e->targetlevel == e->level || (e->ix == 0 && newlevel == 0)) {
        int staticrate = e->rates[e->ix];
        staticrate += e->rate_scaling;
        staticrate = imin(staticrate, 99);
        e->staticcount = staticrate < 77 ? statics[staticrate] : 20 * (99 - staticrate);
        if (staticrate < 77 && (e->ix == 0 && newlevel == 0)) e->staticcount /= 20;
    } else {
        e->staticcount = 0;
    }
    e->inc = (4 + (qrate & 3)) << (2 + LG_N + (qrate >> 2));
}

static void env_set(struct dx_env *e, const uint8_t *p, int outlevel, int rate_scaling)
{
    for (int i = 0; i < 4; i++) { e->rates[i] = p[i]; e->levels[i] = p[4 + i]; }
    e->outlevel = outlevel;
    e->rate_scaling = rate_scaling;
}

static void env_init(struct dx_env *e, const uint8_t *p, int outlevel, int rate_scaling)
{
    env_set(e, p, outlevel, rate_scaling);
    e->initialised = 1;
    e->level = 0;
    e->down = 1;
    env_advance(e, 0);
}

static void env_update(struct dx_env *e, const uint8_t *p, int outlevel, int rate_scaling)
{
    env_set(e, p, outlevel, rate_scaling);
    if (e->down) {
        int actual = scaleoutlevel(e->levels[2]) >> 1;
        actual = (actual << 6) - 4256;
        actual = actual < 16 ? 16 : actual;
        e->targetlevel = actual << 16;
        env_advance(e, 2);
    }
}

static int32_t env_sample(struct dx_env *e)
{
    if (e->staticcount) {
        e->staticcount -= N;
        if (e->staticcount <= 0) {
            e->staticcount = 0;
            env_advance(e, e->ix + 1);
        }
    }
    if (e->ix < 3 || (e->ix < 4 && !e->down)) {
        if (e->staticcount) {
        } else if (e->rising) {
            const int32_t jumptarget = 1716 << 16;
            if (e->level < jumptarget) e->level = jumptarget;
            e->level += (((17 << 24) - e->level) >> 24) * e->inc;
            if (e->level >= e->targetlevel) {
                e->level = e->targetlevel;
                env_advance(e, e->ix + 1);
            }
        } else {
            e->level -= e->inc;
            if (e->level <= e->targetlevel) {
                e->level = e->targetlevel;
                env_advance(e, e->ix + 1);
            }
        }
    }
    return e->level;
}

static void env_keydown(struct dx_env *e, int d)
{
    if (e->down != d) {
        e->down = (uint8_t)d;
        env_advance(e, d ? 0 : 3);
    }
}

/* ---------- pitch envelope ---------- */

static const uint8_t pitchenv_rate[100] = {
    1, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 16, 16, 17, 18, 18,
    19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 30, 31, 33, 34, 36, 37, 38, 39, 41, 42, 44, 46, 47, 49, 51, 53, 54, 56,
    58, 60, 62, 64, 66, 68, 70, 72, 74, 76, 79, 82, 85, 88, 91, 94, 98, 102, 106, 110, 115, 120, 125, 130, 135, 141,
    147, 153, 159, 165, 171, 178, 185, 193, 202, 211, 232, 243, 254, 255
};

static const int8_t pitchenv_tab[100] = {
    -128, -116, -104, -95, -85, -76, -68, -61, -56, -52, -49, -46, -43, -41, -39, -37, -35, -33, -32, -31, -30, -29,
    -28, -27, -26, -25, -24, -23, -22, -21, -20, -19, -18, -17, -16, -15, -14, -13, -12, -11, -10, -9, -8, -7, -6,
    -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
    26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 38, 40, 43, 46, 49, 53, 58, 65, 73, 82, 92, 103, 115, 127
};

static void pitchenv_advance(struct dx_pitchenv *e, int newix)
{
    e->ix = newix;
    if (e->ix >= 4) return;
    e->targetlevel = pitchenv_tab[e->levels[e->ix]] * (1 << 19);
    e->rising = e->targetlevel > e->level;
    e->inc = pitchenv_rate[e->rates[e->ix]] * dx_pitchenv_unit;
}

static void pitchenv_set(struct dx_pitchenv *e, const uint8_t *r, const uint8_t *l)
{
    for (int i = 0; i < 4; i++) { e->rates[i] = r[i]; e->levels[i] = l[i]; }
    e->level = pitchenv_tab[l[3]] * (1 << 19);
    e->down = 1;
    pitchenv_advance(e, 0);
}

static int32_t pitchenv_sample(struct dx_pitchenv *e)
{
    if (e->ix < 3 || (e->ix < 4 && !e->down)) {
        if (e->rising) {
            e->level += e->inc;
            if (e->level >= e->targetlevel) {
                e->level = e->targetlevel;
                pitchenv_advance(e, e->ix + 1);
            }
        } else {
            e->level -= e->inc;
            if (e->level <= e->targetlevel) {
                e->level = e->targetlevel;
                pitchenv_advance(e, e->ix + 1);
            }
        }
    }
    return e->level;
}

/* ---------- LFO ---------- */

void dx_lfo_reset(struct dx_lfo *l, const uint8_t *p)
{
    l->delta = dx_lfo_delta[p[0]];
    int a = 99 - p[1];
    if (a == 99) {
        l->delayinc = l->delayinc2 = ~0u;
    } else {
        a = (16 + (a & 15)) << (1 + (a >> 4));
        l->delayinc = dx_lfo_unit * (uint32_t)a;
        a &= 0xff80;
        a = imax(0x80, a);
        l->delayinc2 = dx_lfo_unit * (uint32_t)a;
    }
    l->waveform = p[5];
    l->sync = p[4] != 0;
}

int32_t dx_lfo_sample(struct dx_lfo *l)
{
    l->phase += l->delta;
    int32_t x;
    switch (l->waveform) {
    case 0:
        x = (int32_t)(l->phase >> 7);
        x ^= -(int32_t)(l->phase >> 31);
        return x & ((1 << 24) - 1);
    case 1: return (int32_t)((~l->phase ^ (1u << 31)) >> 8);
    case 2: return (int32_t)((l->phase ^ (1u << 31)) >> 8);
    case 3: return (int32_t)(((~l->phase) >> 7) & (1u << 24));
    case 4: return (1 << 23) + (sin_lookup((int32_t)(l->phase >> 8)) >> 1);
    case 5:
        if (l->phase < l->delta) l->randstate = (uint8_t)(l->randstate * 179 + 17);
        x = l->randstate ^ 0x80;
        return (x + 1) << 16;
    }
    return 1 << 23;
}

int32_t dx_lfo_delay(struct dx_lfo *l)
{
    uint32_t delta = l->delaystate < (1u << 31) ? l->delayinc : l->delayinc2;
    uint64_t d = (uint64_t)l->delaystate + delta;
    if (d > ~0u) return 1 << 24;
    l->delaystate = (uint32_t)d;
    if (d < (1u << 31)) return 0;
    return (int32_t)((d >> 7) & ((1 << 24) - 1));
}

void dx_lfo_keydown(struct dx_lfo *l)
{
    if (l->sync) l->phase = (1u << 31) - 1;
    l->delaystate = 0;
}

/* ---------- operators ---------- */

enum { OUT_BUS_ADD = 4 };

static const uint8_t algorithms[32][6] = {
    { 0xc1, 0x11, 0x11, 0x14, 0x01, 0x14 }, { 0x01, 0x11, 0x11, 0x14, 0xc1, 0x14 },
    { 0xc1, 0x11, 0x14, 0x01, 0x11, 0x14 }, { 0xc1, 0x11, 0x94, 0x01, 0x11, 0x14 },
    { 0xc1, 0x14, 0x01, 0x14, 0x01, 0x14 }, { 0xc1, 0x94, 0x01, 0x14, 0x01, 0x14 },
    { 0xc1, 0x11, 0x05, 0x14, 0x01, 0x14 }, { 0x01, 0x11, 0xc5, 0x14, 0x01, 0x14 },
    { 0x01, 0x11, 0x05, 0x14, 0xc1, 0x14 }, { 0x01, 0x05, 0x14, 0xc1, 0x11, 0x14 },
    { 0xc1, 0x05, 0x14, 0x01, 0x11, 0x14 }, { 0x01, 0x05, 0x05, 0x14, 0xc1, 0x14 },
    { 0xc1, 0x05, 0x05, 0x14, 0x01, 0x14 }, { 0xc1, 0x05, 0x11, 0x14, 0x01, 0x14 },
    { 0x01, 0x05, 0x11, 0x14, 0xc1, 0x14 }, { 0xc1, 0x11, 0x02, 0x25, 0x05, 0x14 },
    { 0x01, 0x11, 0x02, 0x25, 0xc5, 0x14 }, { 0x01, 0x11, 0x11, 0xc5, 0x05, 0x14 },
    { 0xc1, 0x14, 0x14, 0x01, 0x11, 0x14 }, { 0x01, 0x05, 0x14, 0xc1, 0x14, 0x14 },
    { 0x01, 0x14, 0x14, 0xc1, 0x14, 0x14 }, { 0xc1, 0x14, 0x14, 0x14, 0x01, 0x14 },
    { 0xc1, 0x14, 0x14, 0x01, 0x14, 0x04 }, { 0xc1, 0x14, 0x14, 0x14, 0x04, 0x04 },
    { 0xc1, 0x14, 0x14, 0x04, 0x04, 0x04 }, { 0xc1, 0x05, 0x14, 0x01, 0x14, 0x04 },
    { 0x01, 0x05, 0x14, 0xc1, 0x14, 0x04 }, { 0x04, 0xc1, 0x11, 0x14, 0x01, 0x14 },
    { 0xc1, 0x14, 0x01, 0x14, 0x04, 0x04 }, { 0x04, 0xc1, 0x11, 0x14, 0x04, 0x04 },
    { 0xc1, 0x14, 0x04, 0x04, 0x04, 0x04 }, { 0xc4, 0x04, 0x04, 0x04, 0x04, 0x04 },
};

static int32_t busbuf[2][N];

/* Each kernel comes in a replacing and an adding form (the constant `add` is folded by the compiler). */
#define KERNEL static inline __attribute__((always_inline)) void

/* --- the "Modern" (msfa) engine: linear gain, 24-bit sine --- */

KERNEL msfa_loop(int32_t *restrict out, const int32_t *restrict in, int32_t phase, int32_t freq, int32_t gain,
                 int32_t dgain, const int add)
{
    for (int i = 0; i < N; i++) {
        gain += dgain;
        int32_t y = mulshift(sin_lookup(in ? phase + in[i] : phase), gain, 24);
        out[i] = add ? out[i] + y : y;
        phase += freq;
    }
}

KERNEL msfa_fb_loop(int32_t *out, int32_t phase, int32_t freq, int32_t gain, int32_t dgain, int32_t *fb, int shift,
                    const int add)
{
    int32_t y0 = fb[0], y = fb[1];
    for (int i = 0; i < N; i++) {
        gain += dgain;
        int32_t scaled = (y0 + y) >> (shift + 1);
        y0 = y;
        y = mulshift(sin_lookup(phase + scaled), gain, 24);
        out[i] = add ? out[i] + y : y;
        phase += freq;
    }
    fb[0] = y0;
    fb[1] = y;
}

static void msfa_render(struct dx_note *n, int32_t *output)
{
    const int level_thresh = 1120;
    const uint8_t *alg = algorithms[n->algorithm];
    int has_contents[3] = { 1, 0, 0 };
    for (int op = 0; op < 6; op++) {
        int flags = alg[op];
        int add = (flags & OUT_BUS_ADD) != 0;
        struct dx_op *p = &n->op[op];
        int inbus = (flags >> 4) & 3, outbus = flags & 3;
        int32_t *out = outbus == 0 ? output : busbuf[outbus - 1];
        int32_t gain1 = p->gain_out;
        int32_t gain2 = exp2_lookup(p->level_in - (14 * (1 << 24)));
        p->gain_out = gain2;
        if (gain1 >= level_thresh || gain2 >= level_thresh) {
            if (!has_contents[outbus]) add = 0;
            int32_t dgain = (gain2 - gain1 + (N >> 1)) >> LG_N;
            if (inbus == 0 || !has_contents[inbus]) {
                if ((flags & 0xc0) == 0xc0 && n->fb_shift < 16) {
                    if (add) msfa_fb_loop(out, p->phase, p->freq, gain1, dgain, n->fb_buf, n->fb_shift, 1);
                    else     msfa_fb_loop(out, p->phase, p->freq, gain1, dgain, n->fb_buf, n->fb_shift, 0);
                } else {
                    if (add) msfa_loop(out, 0, p->phase, p->freq, gain1, dgain, 1);
                    else     msfa_loop(out, 0, p->phase, p->freq, gain1, dgain, 0);
                }
            } else {
                if (add) msfa_loop(out, busbuf[inbus - 1], p->phase, p->freq, gain1, dgain, 1);
                else     msfa_loop(out, busbuf[inbus - 1], p->phase, p->freq, gain1, dgain, 0);
            }
            has_contents[outbus] = 1;
        } else if (!add) {
            has_contents[outbus] = 0;
        }
        p->phase += p->freq << LG_N;
    }
}

/* --- the Mark I engine (Dexed's default): log sine and exponent tables as in the DX7 chips --- */

#define ENV_BITDEPTH 14
#define ENV_MAX      (1 << ENV_BITDEPTH)

static inline __attribute__((always_inline)) int32_t mki_sin(int32_t phase, int32_t env)
{
    uint32_t v = (uint16_t)(dx_mksin[(phase >> 12) & 4095] + (uint16_t)env);
    int32_t sign = -(int32_t)(v >> 15);
    int32_t result = (4096 + dx_mkexp[(v & 0x3ff) ^ 0x3ff]) >> ((v >> 10) & 31);
    return (result ^ sign) * (1 << 13);
}

/* in may equal out: each element is read before it is written */
KERNEL mki_loop(int32_t *out, const int32_t *in, int32_t phase, int32_t freq, int32_t gain, int32_t dgain,
                const int add)
{
    for (int i = 0; i < N; i++) {
        gain += dgain;
        int32_t y = mki_sin(in ? phase + in[i] : phase, gain);
        out[i] = add ? out[i] + y : y;
        phase += freq;
    }
}

KERNEL mki_fb_loop(int32_t *out, int32_t phase, int32_t freq, int32_t gain, int32_t dgain, int32_t *fb, int shift,
                   const int add)
{
    int32_t y0 = fb[0], y = fb[1];
    for (int i = 0; i < N; i++) {
        gain += dgain;
        int32_t scaled = (y0 + y) >> (shift + 1);
        y0 = y;
        y = mki_sin(phase + scaled, gain);
        out[i] = add ? out[i] + y : y;
        phase += freq;
    }
    fb[0] = y0;
    fb[1] = y;
}

/* feedback loop over `count` operators (algorithms 6 and 4), as Dexed does it */
static void mki_fb_chain(int32_t *out, const struct dx_note *n, struct dx_op *parms, int count, int32_t gain01,
                         int32_t gain02, int32_t *fb, int shift)
{
    int32_t dgain[3], gain[3], phase[3];
    int32_t y0 = fb[0], y = fb[1];
    (void)n;
    for (int k = 0; k < count; k++) phase[k] = parms[k].phase;
    for (int k = 1; k < count; k++) parms[k].gain_out = ENV_MAX - (parms[k].level_in >> (28 - ENV_BITDEPTH));
    gain[0] = gain01;
    dgain[0] = (gain02 - gain01 + (N >> 1)) >> LG_N;
    for (int k = 1; k < count; k++) {
        gain[k] = parms[k].gain_out == 0 ? ENV_MAX - 1 : parms[k].gain_out;
        dgain[k] = parms[k].gain_out - gain[k];
    }
    for (int i = 0; i < N; i++) {
        int32_t scaled = (y0 + y) >> (shift + 1);
        gain[0] += dgain[0];
        y0 = y;
        y = mki_sin(phase[0] + scaled, gain[0]);
        phase[0] += parms[0].freq;
        for (int k = 1; k < count; k++) {
            gain[k] += dgain[k];
            y = mki_sin(phase[k] + y, gain[k]);
            phase[k] += parms[k].freq;
        }
        out[i] = y;
    }
    fb[0] = y0;
    fb[1] = y;
}

static void mki_render(struct dx_note *n, int32_t *output)
{
    const int level_thresh = ENV_MAX - 100;
    int algorithm = n->algorithm;
    int has_contents[3] = { 1, 0, 0 };
    int fb_on = n->fb_shift < 16;
    for (int op = 0; op < 6; op++) {
        int flags = algorithms[algorithm][op];
        if (op == 0 && fb_on && (algorithm == 3 || algorithm == 5)) flags = 0xc4;
        int add = (flags & OUT_BUS_ADD) != 0;
        struct dx_op *p = &n->op[op];
        int inbus = (flags >> 4) & 3, outbus = flags & 3;
        int32_t *out = outbus == 0 ? output : busbuf[outbus - 1];
        int32_t gain1 = p->gain_out == 0 ? ENV_MAX - 1 : p->gain_out;
        int32_t gain2 = ENV_MAX - (p->level_in >> (28 - ENV_BITDEPTH));
        p->gain_out = gain2;
        if (gain1 <= level_thresh || gain2 <= level_thresh) {
            if (!has_contents[outbus]) add = 0;
            int32_t dgain = (gain2 - gain1 + (N >> 1)) >> LG_N;
            if (inbus == 0 || !has_contents[inbus]) {
                if ((flags & 0xc0) == 0xc0 && fb_on) {
                    int shift = n->fb_shift;
                    if (algorithm == 3) {
                        mki_fb_chain(out, n, p, 3, gain1, gain2, n->fb_buf, imin(shift + 2, 16));
                        p[1].phase += p[1].freq << LG_N;
                        p[2].phase += p[2].freq << LG_N;
                        has_contents[outbus] = 1;
                        p->phase += p->freq << LG_N;
                        op += 2;
                        continue;
                    } else if (algorithm == 5) {
                        mki_fb_chain(out, n, p, 2, gain1, gain2, n->fb_buf, imin(shift + 2, 16));
                        p[1].phase += p[1].freq << LG_N;
                        has_contents[outbus] = 1;
                        p->phase += p->freq << LG_N;
                        op++;
                        continue;
                    }
                    if (algorithm == 31) shift = imin(shift + 2, 16);
                    if (add) mki_fb_loop(out, p->phase, p->freq, gain1, dgain, n->fb_buf, shift, 1);
                    else     mki_fb_loop(out, p->phase, p->freq, gain1, dgain, n->fb_buf, shift, 0);
                } else {
                    if (add) mki_loop(out, 0, p->phase, p->freq, gain1, dgain, 1);
                    else     mki_loop(out, 0, p->phase, p->freq, gain1, dgain, 0);
                }
            } else {
                if (add) mki_loop(out, busbuf[inbus - 1], p->phase, p->freq, gain1, dgain, 1);
                else     mki_loop(out, busbuf[inbus - 1], p->phase, p->freq, gain1, dgain, 0);
            }
            has_contents[outbus] = 1;
        } else if (!add) {
            has_contents[outbus] = 0;
        }
        p->phase += p->freq << LG_N;
    }
}

/* ---------- notes ---------- */

static const uint8_t velocity_data[64] = {
    0, 70, 86, 97, 106, 114, 121, 126, 132, 138, 142, 148, 152, 156, 160, 163, 166, 170, 173, 174, 178, 181, 184,
    186, 189, 190, 194, 196, 198, 200, 202, 205, 206, 209, 211, 214, 216, 218, 220, 222, 224, 225, 227, 229, 230,
    232, 233, 235, 237, 238, 240, 241, 242, 243, 244, 246, 246, 248, 249, 250, 251, 252, 253, 254
};

static const uint8_t exp_scale_data[33] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 14, 16, 19, 23, 27, 33, 39, 47, 56, 66, 80, 94, 110, 126, 142, 158, 174, 190,
    206, 222, 238, 250
};

static const uint8_t pitchmodsenstab[8] = { 0, 10, 20, 33, 55, 92, 153, 255 };
static const int32_t ampmodsenstab[4] = { 0, 4342338, 7171437, 16777216 };

static int scale_velocity(int velocity, int sensitivity)
{
    int v = imax(0, imin(127, velocity));
    return ((sensitivity * (velocity_data[v >> 1] - 239) + 7) >> 3) * 16;
}

static int scale_rate(int midinote, int sensitivity)
{
    int x = imin(31, imax(0, midinote / 3 - 7));
    return (sensitivity * x) >> 3;
}

static int scale_curve(int group, int depth, int curve)
{
    int scale;
    if (curve == 0 || curve == 3) scale = (group * depth * 329) >> 12;
    else scale = (exp_scale_data[imin(group, 32)] * depth * 329) >> 15;
    return curve < 2 ? -scale : scale;
}

static int scale_level(int midinote, const uint8_t *p)
{
    int offset = midinote - p[DXO_BP] - 17;
    if (offset >= 0) return scale_curve((offset + 1) / 3, p[DXO_RD], p[DXO_RC]);
    return scale_curve(-(offset - 1) / 3, p[DXO_LD], p[DXO_LC]);
}

static int32_t osc_freq(int midinote, const uint8_t *p)
{
    int mode = p[DXO_MODE], coarse = p[DXO_COARSE], fine = p[DXO_FINE], detune = p[DXO_DETUNE];
    if (mode == 0)
        return 50857777 + ((1 << 24) / 12) * midinote + dx_detune[midinote * 15 + detune] +
               dx_coarse[coarse & 31] + (fine ? dx_fine[fine] : 0);
    int32_t logfreq = (4458616 * ((coarse & 3) * 100 + fine)) >> 3;
    return logfreq + (detune > 7 ? 13457 * (detune - 7) : 0);
}

static int op_outlevel(const uint8_t *p, int midinote, int velocity)
{
    int level = scaleoutlevel(p[DXO_OL]) + scale_level(midinote, p);
    level = imin(127, level) * 32;
    level += scale_velocity(velocity, p[DXO_KVS]);
    return imax(0, level);
}

static void note_common(struct dx_note *n, const uint8_t *v)
{
    n->algorithm = v[DXV_ALG] & 31;
    n->fb_shift = v[DXV_FEEDBACK] ? 8 - v[DXV_FEEDBACK] : 16;
    n->pitchmoddepth = (v[DXV_LFO_PMD] * 165) >> 6;
    n->pitchmodsens = pitchmodsenstab[v[DXV_PMS] & 7];
    n->ampmoddepth = (v[DXV_LFO_AMD] * 165) >> 6;
    n->opswitch = v[DXV_OP_ON];
}

void dx_note_reset(struct dx_note *n)
{
    volatile uint8_t *b = (uint8_t *)n;
    for (unsigned i = 0; i < sizeof *n; i++) b[i] = 0;
}

void dx_note_init(struct dx_note *n, const uint8_t *v, int midinote, int velocity)
{
    n->initialised = 1;
    for (int op = 0; op < 6; op++) {
        const uint8_t *p = v + op * DX_OP_SIZE;
        env_init(&n->env[op], p, op_outlevel(p, midinote, velocity), scale_rate(midinote, p[DXO_RS]));
        int32_t freq = osc_freq(midinote, p);
        n->opmode[op] = p[DXO_MODE];
        n->basepitch[op] = n->porta_curpitch[op] = freq;
        n->ampmodsens[op] = ampmodsenstab[p[DXO_AMS] & 3];
    }
    pitchenv_set(&n->pitchenv, v + DXV_PR1, v + DXV_PL1);
    note_common(n, v);
}

void dx_note_update(struct dx_note *n, const uint8_t *v, int midinote, int velocity)
{
    for (int op = 0; op < 6; op++) {
        const uint8_t *p = v + op * DX_OP_SIZE;
        n->basepitch[op] = osc_freq(midinote, p);
        n->ampmodsens[op] = ampmodsenstab[p[DXO_AMS] & 3];
        n->opmode[op] = p[DXO_MODE];
        env_update(&n->env[op], p, op_outlevel(p, midinote, velocity), scale_rate(midinote, p[DXO_RS]));
    }
    note_common(n, v);
}

void dx_refresh(struct dx_controllers *c)
{
    const struct dx_mod *mod[4] = { &c->wheel, &c->breath, &c->foot, &c->at };
    const int cc[4] = { c->modwheel_cc, c->breath_cc, c->foot_cc, c->aftertouch_cc };
    c->amp_mod = c->pitch_mod = c->eg_mod = 0;
    int any_eg = 0;
    for (int i = 0; i < 4; i++) {
        int total = (int)((float)cc[i] * dx_modrange[mod[i]->range < 100 ? mod[i]->range : 99]);
        if (mod[i]->assign & DX_ASSIGN_AMP) c->amp_mod = imax(c->amp_mod, total);
        if (mod[i]->assign & DX_ASSIGN_PITCH) c->pitch_mod = imax(c->pitch_mod, total);
        if (mod[i]->assign & DX_ASSIGN_EG) c->eg_mod = imax(c->eg_mod, total), any_eg = 1;
    }
    if (!any_eg) c->eg_mod = 127;
}

/* 2^x for x in 0..30 (amplitude modulation); relative error < 1e-4 */
static inline float fexp2(float x)
{
    int i = (int)x;
    float f = x - (float)i;
    union { float f; uint32_t u; } b;
    b.u = (uint32_t)(i + 127) << 23;
    return b.f * (1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f)))));
}

void dx_note_compute(struct dx_note *n, int32_t *buf, int32_t lfo_val, int32_t lfo_delay,
                     const struct dx_controllers *c)
{
    /* pitch */
    uint32_t pmd = (uint32_t)(n->pitchmoddepth * lfo_delay);
    int32_t senslfo = n->pitchmodsens * (lfo_val - (1 << 23));
    int32_t pmod_1 = iabs((int32_t)(((int64_t)pmd * (int64_t)senslfo) >> 39));
    int32_t pmod_2 = iabs((int32_t)(((int64_t)c->pitch_mod * (int64_t)senslfo) >> 14));
    int32_t pitch_mod = imax(pmod_1, pmod_2);
    pitch_mod = pitchenv_sample(&n->pitchenv) + pitch_mod * (senslfo < 0 ? -1 : 1);

    int32_t pb = c->pitch_cc - 0x2000;
    if (pb != 0) {
        if (c->pitch_step == 0) {
            pb = pb * 2048 * (pb >= 0 ? c->pitch_up : c->pitch_down) / 12;
        } else {
            /* stp = 12 / step and 8191 / stp, without dividing at run time */
            static const uint8_t stps[13] = { 0, 12, 6, 4, 3, 2, 2, 1, 1, 1, 1, 1, 1 };
            static const uint16_t size[13] = { 0, 682, 1365, 2047, 2730, 4095, 4095, 8191, 8191, 8191, 8191, 8191, 8191 };
            int k = c->pitch_step > 12 ? 12 : c->pitch_step;
            pb = pb * stps[k] / 8191;
            pb = (pb * size[k]) * 2048;
        }
    }
    int32_t pitch_base = pb + c->master_tune;
    pitch_mod += pitch_base;

    /* amplitude modulation */
    lfo_val = (1 << 24) - lfo_val;
    uint32_t amod_1 = (uint32_t)(((int64_t)n->ampmoddepth * (int64_t)lfo_delay) >> 8);
    amod_1 = (uint32_t)(((int64_t)amod_1 * (int64_t)lfo_val) >> 24);
    uint32_t amod_2 = (uint32_t)(((int64_t)c->amp_mod * (int64_t)lfo_val) >> 7);
    uint32_t amd_mod = amod_1 > amod_2 ? amod_1 : amod_2;
    uint32_t amod_3 = (uint32_t)(c->eg_mod + 1) << 17;
    if ((1u << 24) - amod_3 > amd_mod) amd_mod = (1u << 24) - amod_3;

    const int32_t *rates = c->porta_on && c->porta_gliss ? dx_porta_gliss : dx_porta;
    int32_t porta_rate = rates[c->porta_on ? c->porta_cc & 127 : 0];

    for (int op = 0; op < 6; op++) {
        if (!(n->opswitch & (1u << op))) {
            env_sample(&n->env[op]);
            n->op[op].level_in = 0;
            continue;
        }
        int32_t basepitch = n->basepitch[op];
        if (n->opmode[op]) {
            n->op[op].freq = freq_lookup(basepitch + pitch_base);
        } else {
            if (n->porta_curpitch[op] != n->basepitch[op]) {
                basepitch = n->porta_curpitch[op];
                if (c->porta_gliss) {
                    const int32_t base = 50857777, step = (1 << 24) / 12;
                    basepitch -= (basepitch - base) % step;
                }
                int32_t cur = n->porta_curpitch[op], dst = n->basepitch[op];
                int up = cur < dst;
                int32_t next = cur + (up ? porta_rate : -porta_rate);
                if ((up && next > dst) || (!up && next < dst)) next = dst;
                n->porta_curpitch[op] = next;
            }
            n->op[op].freq = freq_lookup(basepitch + pitch_mod);
        }
        int32_t level = env_sample(&n->env[op]);
        if (n->ampmodsens[op] != 0) {
            uint32_t sensamp = (uint32_t)(((uint64_t)amd_mod * (uint64_t)n->ampmodsens[op]) >> 24);
            /* exp(sensamp / 262144 * 0.07 + 12.2) */
#ifdef DX_LIBM_EXP                     /* test/engine.sh: everything else must then match Dexed exactly */
            extern uint32_t dx_libm_pt(uint32_t sensamp);
            uint32_t pt = dx_libm_pt(sensamp);
#else
            uint32_t pt = (uint32_t)fexp2(((float)sensamp * (0.07f / 262144.0f) + 12.2f) * 1.44269504f);
#endif
            uint32_t ldiff = (uint32_t)(((uint64_t)level * ((uint64_t)pt << 4)) >> 28);
            level -= (int32_t)ldiff;
        }
        n->op[op].level_in = level;
    }
    if (c->engine == DX_ENGINE_MARKI) mki_render(n, buf);
    else msfa_render(n, buf);
}

void dx_note_keyup(struct dx_note *n)
{
    for (int op = 0; op < 6; op++) env_keydown(&n->env[op], 0);
    if (n->pitchenv.down) {
        n->pitchenv.down = 0;
        pitchenv_advance(&n->pitchenv, 3);
    }
}

int dx_note_playing(const struct dx_note *n)
{
    if (!n->initialised) return 0;
    for (int op = 0; op < 6; op++) {
        const struct dx_env *e = &n->env[op];
        if ((algorithms[n->algorithm][op] & OUT_BUS_ADD) && e->initialised && (e->ix < 4 || e->levels[3] > 0))
            return 1;
    }
    return 0;
}

void dx_note_porta_from(struct dx_note *n, const struct dx_note *from)
{
    for (int i = 0; i < 6; i++) n->porta_curpitch[i] = from->porta_curpitch[i];
}

static void copy_env(struct dx_env *to, const struct dx_env *from)
{
    uint8_t keep = to->initialised;
    volatile uint8_t *t = (uint8_t *)to;
    const uint8_t *f = (const uint8_t *)from;
    for (unsigned i = 0; i < sizeof *to; i++) t[i] = f[i];
    to->initialised = keep;
}

void dx_note_transfer_signal(struct dx_note *n, const struct dx_note *from)
{
    for (int i = 0; i < 6; i++) {
        n->op[i].gain_out = from->op[i].gain_out;
        n->op[i].phase = from->op[i].phase;
    }
}

void dx_note_transfer_state(struct dx_note *n, const struct dx_note *from)
{
    for (int i = 0; i < 6; i++) copy_env(&n->env[i], &from->env[i]);
    dx_note_transfer_signal(n, from);
}

void dx_note_transfer_phase(struct dx_note *n, const struct dx_note *from)
{
    for (int i = 0; i < 6; i++) n->op[i].phase = from->op[i].phase;
}

void dx_note_osc_sync(struct dx_note *n)
{
    for (int i = 0; i < 6; i++) n->op[i].gain_out = n->op[i].phase = 0;
}
