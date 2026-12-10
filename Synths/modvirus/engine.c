/* Mod-Virus engine: voices, modulation, part effects, MIDI. Float code, no libm, 32-sample blocks.
 * One voice: osc 1 + osc 2 (+ sub, osc 3, noise, ring) -> filter 1 -> saturation -> filter 2 -> VCA -> pan.
 * The part: distortion -> bass boost -> phaser -> chorus -> delay. The reverb is the VariOS effects chip. */
#include "modvirus.h"
#include "varios.h"
#include "fx.h"
#include "curves.h"
#include "tempo.h"

#define N       VA_BLOCK_FRAMES
#define SR      VA_SAMPLE_RATE
#define BLOCK_S ((float)N / SR)
/* a full-scale sine of the init patch comes out of the original at this level (1.0 = full scale) */
#define OUT_LEVEL (0.0851f * VA_FULL_SCALE)

volatile uint32_t mv_cpu;
volatile uint8_t mv_voice_limit = MV_DEF_VOICES, mv_active;

/* ---------- maths ---------- */
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float absf(float x) { return x < 0 ? -x : x; }
static inline int ifloor(float x) { int i = (int)x; return i - (x < (float)i); }
static float exp2_(float x)
{
    x = clampf(x, -100.0f, 100.0f);
    int i = ifloor(x);
    float f = x - (float)i;
    union { uint32_t u; float f; } s = { (uint32_t)(i + 127) << 23 };
    return s.f * (1.0f + f * (.6957f + f * (.2249f + f * .0794f)));
}
static inline float note_hz(float n) { return 440.0f * exp2_((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tan_(float x)
{
    float x2 = x * x;
    return x * (945.0f - 105.0f * x2 + x2 * x2) / (945.0f - 420.0f * x2 + 15.0f * x2 * x2);
}
static inline float sine_(float p)     /* one cycle over 0..1 */
{
    p -= (float)ifloor(p);
    float x = p * 2.0f - 1.0f;          /* -1..1 */
    float y = 4.0f * x * (1.0f - absf(x));
    return -(y + .225f * (y * absf(y) - y));
}
static uint32_t rng = 0x1234567u;
static inline float noise_(void)       /* -1..1 */
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (float)(int32_t)rng * (1.0f / 2147483648.0f);
}

/* ---------- state ---------- */
struct env { float level; uint8_t stage; };
enum { E_OFF, E_ATTACK, E_DECAY, E_SUSTAIN, E_RELEASE };
struct lfo { float phase, held, next, value, start, travel; uint8_t done; };
struct svf { float s1, s2; };

struct voice {
    uint8_t on, key, vel, held, sustained, uni, nuni;
    uint32_t age;
    float pitch, glide;                 /* semitones: current, target */
    uint32_t p1, p2, p3, subhalf;       /* oscillator phases, a cycle is 2^32; subhalf: which half the sub is in */
    struct env aenv, fenv;
    struct lfo lfo[3];
    struct svf f1a, f1b, f2;
    float gl, gr;                       /* VCA gains reached in the last block */
    float noise_z, rnd, age_s, sat_dc, sat_hold, sat_count;
    float punch;                        /* extra gain still to come at the start of the note */
};
static struct voice voices[MV_MAX_VOICES];
static uint32_t note_count;
static struct lfo mono_lfo[3];
static float last_pitch = -1.0f;

static struct {
    float bend, wheel, pressure, breath, foot, expression, volume;
    float cc[128];
    uint8_t sustain;
} ctl = { .volume = 1.0f, .expression = 1.0f };

static uint8_t held[32];
static int nheld;

#define NDEST 123
static float mod[NDEST];
static uint8_t touched[32];     /* the destinations the last voice's matrix wrote, to clear again */
static int ntouched;

/* the patch byte as the voice sees it: the stored value plus what the modulation matrix adds */
#define PB(i) ((float)mv_patch[i])

/* ---------- envelopes ---------- */
/* Attack times in ms to full level. The two envelopes of the original differ (measured): the amplifier's doubles every
 * 8 steps, the filter's follows the decay table */
static float amp_attack(float v)    { return v < .5f ? 0.0f : 87.5f * exp2_((v - 64.0f) * .125f); }
static float filter_attack(float v) { return v < .5f ? 0.0f : .436f * CURVE(c_fall, v); }

static float env_run(struct env *e, float atk, float dec, float sus, float sust, float rel)
{
    switch (e->stage) {
    case E_ATTACK: {
        float ms = atk;
        e->level += ms > .7f ? BLOCK_S * 1000.0f / ms : 1.0f;
        if (e->level >= 1.0f) { e->level = 1.0f; e->stage = E_DECAY; }
        break;
    }
    case E_DECAY:
        e->level *= exp2_(-6.644f * BLOCK_S * 1000.0f / CURVE(c_fall, dec));
        if (e->level <= sus) { e->level = sus; e->stage = E_SUSTAIN; }
        break;
    case E_SUSTAIN: {
        float d = sust - 64.0f;
        if (d > -.5f && d < .5f) { e->level += (sus - e->level) * .2f; break; }
        float db = CURVE(c_slope, absf(d)) * BLOCK_S;
        if (d < 0) e->level *= exp2_(-db * .1661f);
        else {
            e->level = (e->level < .001f ? .001f : e->level) * exp2_(db * .1661f);
            if (e->level > 1.0f) e->level = 1.0f;
        }
        break;
    }
    case E_RELEASE:
        e->level *= exp2_(-6.644f * BLOCK_S * 1000.0f / CURVE(c_fall, rel));
        if (e->level < .00003f) { e->level = 0.0f; e->stage = E_OFF; }
        break;
    default:
        e->level = 0.0f;
    }
    return e->level;
}

/* ---------- tempo ---------- */
/* note lengths of the clock settings, in quarter notes; the tempo is the framework's (a patch writes its own there) */
static const float clock_len[22] = { 0, .0625f, .125f, .25f, .5f, 1, 2, .1875f, .375f, .75f, 1.5f, .16667f, .33333f,
                                     .66667f, 1.33333f, 2.66667f, 3, 4, 8, 16, 32, 64 };
static float clock_seconds(int division)
{
    return clock_len[clampi(division, 0, 21)] * 60.0f / va_tempo();
}

/* ---------- LFOs ---------- */
/* cycles a block: from the rate, or one cycle a note length when the LFO follows the clock */
static float lfo_step(float rate, int division)
{
    return division ? BLOCK_S / clock_seconds(division) : exp2_(CURVE(c_lfo, rate)) * BLOCK_S;
}

static float lfo_run(struct lfo *l, float step, int shape, int oneshot, float sym)
{
    float p = l->phase;
    float v;
    switch (shape) {
    /* "symmetry" bends each shape its own way (measured) */
    case 0:                             /* sine, starts at the bottom: triangle .. sine .. square */
        v = sine_(p + .75f);
        if (sym < 63.5f) v += (1.0f - 4.0f * absf(p - .5f) - v) * (64.0f - sym) * (1.0f / 64.0f);
        else if (sym > 64.5f) v = clampf(v / (1.02f - (sym - 64.0f) * (1.0f / 63.0f)), -1.0f, 1.0f);
        break;
    case 1: {                           /* triangle: where the peak is */
        float peak = clampf(sym * (1.0f / 127.0f), .001f, .999f);
        v = p < peak ? -1.0f + 2.0f * p / peak : 1.0f - 2.0f * (p - peak) / (1.0f - peak);
        break;
    }
    case 2:                             /* falling saw: bent down .. straight .. square */
        v = 1.0f - 2.0f * p;
        if (sym < 63.5f) {
            float u = 1.0f - p;
            v += (2.0f * u * u * u - 1.0f - v) * (64.0f - sym) * (1.0f / 64.0f);
        } else if (sym > 64.5f) v = clampf(v / (1.02f - (sym - 64.0f) * (1.0f / 63.0f)), -1.0f, 1.0f);
        break;
    case 3: v = p < sym * (1.0f / 127.0f) ? 1.0f : -1.0f; break;
    case 4: v = l->held; break;                                 /* sample and hold */
    case 5: v = l->held + (l->next - l->held) * p; break;       /* sample and glide */
    default: {                          /* the oscillator waves; symmetry below 64 reads only that much of one */
        int w = clampi(shape - 4, 2, 63);
        const int16_t *t = mv_waves + (uint32_t)w * MV_LEVELS * MV_TSIZE;
        float at = (sym < 64.0f ? p * sym * (1.0f / 64.0f) : p) + (float)lfo_wavephase[w - 2] * (1.0f / 256.0f);
        v = (float)t[(int)(at * MV_TSIZE) & (MV_TSIZE - 1)] * (1.0f / 16383.0f);
    }
    }
    if (oneshot) {
        /* envelope mode: one cycle from the key trigger phase, 1.83 times as fast, upwards from 0; then it stays just
         * short of where it began (measured) */
        v += 1.0f;
        step = l->done ? 0.0f : step * 1.83f;
        l->travel += step;
        if (l->travel >= 1.0f) {
            l->done = 1;
            p = l->start > 0.0f ? l->start - .0001f : .9999f;
        } else {
            p += step;
            if (p >= 1.0f) p -= 1.0f;
        }
    } else {
        p += step;
        if (p >= 1.0f) {
            p -= (float)ifloor(p);
            l->held = l->next;
            l->next = noise_();
        }
    }
    l->phase = p;
    return l->value = v;
}

static void lfo_start(struct lfo *l, float trig)      /* trig: start phase 0..1 */
{
    l->phase = l->start = trig;
    l->travel = 0.0f;
    l->done = 0;
    l->held = noise_();
    l->next = noise_();
}

/* ---------- modulation matrix ---------- */
static float source(const struct voice *v, int s)
{
    switch (s) {
    case 1: return ctl.bend;
    case 2: return ctl.pressure;
    case 3: return ctl.wheel;
    case 4: return ctl.breath;
    case 6: return ctl.foot;
    case 10: return ctl.expression;
    case 16: return (float)ctl.sustain;
    case 19: return v->aenv.level;
    case 20: return v->fenv.level;
    case 21: return v->lfo[0].value;
    case 22: return v->lfo[1].value;
    case 23: return v->lfo[2].value;
    case 24: return (float)v->vel * (1.0f / 127.0f);
    case 25: return v->held ? 0.0f : (float)v->vel * (1.0f / 127.0f);
    case 26: return ((float)v->key - 60.0f) * (1.0f / 64.0f);
    case 27: return v->rnd;
    default:
        return (s >= 5 && s <= 15) ? ctl.cc[s == 5 ? 3 : s == 7 ? 6 : s == 8 ? 8 : s] : 0.0f;
    }
}

static const uint8_t assign_at[][2] = {     /* source, destination (the amount follows the destination) */
    {B_ + 64, B_ + 65}, {B_ + 67, B_ + 68}, {B_ + 67, B_ + 70}, {B_ + 72, B_ + 73}, {B_ + 72, B_ + 75},
    {B_ + 72, B_ + 77}, {B_ + 103, B_ + 104}, {B_ + 106, B_ + 107}, {B_ + 109, B_ + 110},
};

static void matrix(const struct voice *v)
{
    for (int i = 0; i < ntouched; i++) mod[touched[i]] = 0.0f;
    ntouched = 0;
    for (unsigned i = 0; i < sizeof assign_at / sizeof assign_at[0]; i++) {
        int s = mv_patch[assign_at[i][0]], d = mv_patch[assign_at[i][1]];
        if (!s || !d || d >= NDEST) continue;
        /* destinations 82..87 are the amounts of the first three slots' six assignments */
        float amount = (float)(mv_patch[assign_at[i][1] + 1] - 64) + (i < 6 ? mod[82 + i] * .5f : 0.0f);
        /* a source from 0 to 1 reaches twice the amount, an LFO (-1 to 1) the amount itself (measured) */
        mod[d] += source(v, s) * amount * (s >= 21 && s <= 23 ? 1.0f : 2.0f);
        touched[ntouched++] = (uint8_t)d;
    }
    /* LFO 1 and 2 each have one more free destination */
    for (int l = 0; l < 2; l++) {
        int d = mv_patch[B_ + 79 + 2 * l];
        if (d && d < NDEST) {
            mod[d] += v->lfo[l].value * ((float)(mv_patch[B_ + 80 + 2 * l] - 64) + mod[100 + l] * .5f);
            touched[ntouched++] = (uint8_t)d;
        }
    }
}

/* ---------- oscillators ---------- */
static const int16_t *wave_table(int wave, float inc)
{
    int level = 0;                              /* level k holds 512 >> k harmonics */
    float h = inc > 0.0f ? .46f / inc : 512.0f;
    while (level < MV_LEVELS - 1 && (float)(512 >> level) > h) level++;
    return mv_waves + (uint32_t)(wave * MV_LEVELS + level) * MV_TSIZE;
}
#define WAVE_SCALE (1.0f / 16383.0f)
/* the table at phase ph, in table units (16383 = 1.0) */
static inline float read_(const int16_t *t, uint32_t ph)
{
    uint32_t i = ph >> 22;
    float f = (float)(int)((ph >> 6) & 0xFFFFu) * (1.0f / 65536.0f);
    float a = (float)t[i], b = (float)t[(i + 1) & (MV_TSIZE - 1)];
    return a + (b - a) * f;
}
/* a phase or increment of 0 <= x < 1 cycles */
static inline uint32_t phase_(float x) { return (uint32_t)(int32_t)(x * 2147483648.0f) << 1; }
/* adds a table, read from phase ph, at gain g */
static void __attribute__((noinline)) osc_add(float *out, const int16_t *t, uint32_t ph, uint32_t inc, float g)
{
    if (g == 0.0f) return;
    g *= WAVE_SCALE;
    for (int i = 0; i < N; i++) {
        out[i] += read_(t, ph) * g;
        ph += inc;
    }
}

/* an oscillator's timbre: wave a read at p, plus a saw read at p + offset */
struct timbre { const int16_t *a, *b; float ga, gb, offset; };

static void timbre_of(struct timbre *t, int wave, float shape, float pw, float inc)
{
    shape = clampf(shape, 0.0f, 127.0f);
    const int16_t *saw = wave_table(MV_SAW, inc);
    if (shape <= 64.0f) {               /* spectral wave -> saw */
        float s = shape * (1.0f / 64.0f);
        t->a = wave_table(clampi(wave, 0, 63), inc);
        t->b = saw;
        t->ga = 1.0f - s;
        t->gb = s;
        t->offset = 0.0f;
    } else {                            /* saw -> pulse (two saws, width apart) */
        float s = (shape - 64.0f) * (1.0f / 63.0f);
        float width = .5f * (1.0f - clampf(pw, 0.0f, 127.0f) * (1.0f / 127.0f));
        t->a = t->b = saw;
        t->ga = (1.0f - s) + .746f * s;
        t->gb = -.746f * s;
        t->offset = width;
    }
}
/* one table where the other has no part */
static inline float timbre_read(const struct timbre *t, uint32_t p, uint32_t offset)
{
    float x = t->ga != 0.0f ? read_(t->a, p) * t->ga : 0.0f;
    if (t->gb != 0.0f) x += read_(t->b, p + offset) * t->gb;
    return x * WAVE_SCALE;
}

/* ---------- saturation ---------- */
struct shaper { int curve; float amount, mix, scale; const int16_t *a, *b; float hold, count, dc, z; };

static void shaper_set(struct shaper *s, int curve, float drive)      /* drive 0..1 */
{
    s->curve = curve;
    s->amount = drive = clampf(drive, 0.0f, 1.0f);
    if (curve == 6) s->scale = .70f * exp2_(2.94f * drive);            /* cycles a unit of level */
    else if (curve == 8) s->scale = .635f * exp2_(7.0f * (drive - 1.0f));   /* step */
    else if (curve == 9) s->scale = 120.0f * exp2_(5.5f * (drive - 1.0f));  /* samples held */
    if (curve >= 1 && curve <= 5) {
        float x = drive * 2.0f;                 /* tables at drive 0, .5, 1 */
        int k = x >= 1.0f ? 1 : 0;
        s->mix = x - (float)k;
        s->a = mv_shapers + (uint32_t)((curve - 1) * 3 + k) * MV_SHAPE_SIZE;
        s->b = s->a + MV_SHAPE_SIZE;
    }
}
/* the part's distortion: curves 1..5 have measured tables of their own, 10 and 11 are one-pole filters */
static void dist_set(struct shaper *s, int curve, float value)        /* value 0..127 */
{
    shaper_set(s, curve, value * (1.0f / 127.0f));
    if (curve >= 1 && curve <= 5) {
        float x = value * (4.0f / 127.0f);
        int k = clampi((int)x, 0, 3);
        s->mix = x - (float)k;
        s->a = mv_shapers + (uint32_t)(MV_DIST_TABLES + (curve - 1) * 5 + k) * MV_SHAPE_SIZE;
        s->b = s->a + MV_SHAPE_SIZE;
    } else if (curve == 10 || curve == 11) {
        float hz = 21.0f * exp2_((curve == 10 ? 127.0f - value : value) * (1.0f / 12.5f));
        float g = tan_(3.14159265f / SR * clampf(hz, 10.0f, 19000.0f));
        s->scale = g / (1.0f + g);
    }
}

static float shaper_run(struct shaper *s, float x)
{
    switch (s->curve) {
    case 1: case 2: case 3: case 4: case 5: {
        float u = clampf((x + 2.0f) * (float)((MV_SHAPE_SIZE - 1) / 4), 0.0f, (float)(MV_SHAPE_SIZE - 1) - .01f);
        int i = (int)u;
        float f = u - (float)i;
        float ya = (float)s->a[i] + (float)(s->a[i + 1] - s->a[i]) * f;
        float yb = (float)s->b[i] + (float)(s->b[i + 1] - s->b[i]) * f;
        return (ya + (yb - ya) * s->mix) * (1.0f / 16383.0f);
    }
    case 6:                                     /* shaper: folds the more the higher the level and the drive */
        return (.35f - .06f * s->amount) * sine_(x * s->scale);
    case 7: {                                   /* rectifier, its offset taken out */
        float y = x + (2.0f * absf(x) - x) * s->amount;
        s->dc += (y - s->dc) * .003f;
        return y - s->dc;
    }
    case 8:                                     /* bit reducer */
        return s->amount > 0.0f ? (float)ifloor(x / s->scale + .5f) * s->scale : x;
    case 9:                                     /* rate reducer */
        s->count += 1.0f;
        if (s->count >= s->scale || s->amount <= 0.0f) { s->count = 0.0f; s->hold = x; }
        return s->hold;
    case 10: case 11: {                         /* low pass, high pass */
        float v = (x - s->z) * s->scale, low = s->z + v;
        s->z = low + v;
        return s->curve == 10 ? low : x - low;
    }
    default:
        return x;
    }
}

static void __attribute__((noinline)) shaper_block(struct shaper *s, float *x)
{
    if (s->curve >= 1 && s->curve <= 5) {       /* the tables, in one loop */
        const int16_t *a = s->a, *b = s->b;
        float mix = s->mix;
        for (int i = 0; i < N; i++) {
            float u = clampf(x[i] * (float)((MV_SHAPE_SIZE - 1) / 4) + (float)((MV_SHAPE_SIZE - 1) / 2), 0.0f,
                             (float)(MV_SHAPE_SIZE - 1) - .01f);
            int k = (int)u;
            float f = u - (float)k;
            float ya = (float)a[k] + (float)(a[k + 1] - a[k]) * f;
            float yb = (float)b[k] + (float)(b[k + 1] - b[k]) * f;
            x[i] = (ya + (yb - ya) * mix) * WAVE_SCALE;
        }
        return;
    }
    for (int i = 0; i < N; i++) x[i] = shaper_run(s, x[i]);
}

/* ---------- filters (2-pole state variable, trapezoidal) ---------- */
struct coeff { float g, k, a1, a2, a3, gain, bp; };

static float cut_hz(float c) { return clampf(798.0f * exp2_((c - 64.0f) * (1.0f / 12.8f)), 18.0f, 19500.0f); }

static void coeff_set(struct coeff *c, float cutoff, float q, float gain)
{
    c->g = tan_(3.14159265f / SR * cut_hz(cutoff));
    c->k = 1.0f / q;
    c->a1 = 1.0f / (1.0f + c->g * (c->g + c->k));
    c->a2 = c->g * c->a1;
    c->a3 = c->g * c->a2;
    c->gain = gain;
}
/* mode 0 LP, 1 HP, 2 BP, 3 BS; 4.. (the analog modes) play as LP */
static void filter_block(struct svf *s, const struct coeff *c, int mode, const float *in, float *out)
{
    float s1 = s->s1, s2 = s->s2;
    float mx = 0, mb = 0, ml = 1;       /* out = mx*in + mb*band + ml*low */
    if (mode == 1) { mx = 1; mb = -c->k; ml = -1; }
    else if (mode == 2) { mx = 0; mb = c->bp; ml = 0; }    /* its gain has a curve of its own */
    else if (mode == 3) { mx = 1; mb = -c->k; ml = 0; }
    float g = mode == 2 ? 1.0f : c->gain, a1 = c->a1, a2 = c->a2, a3 = c->a3;
    if (mode != 1 && mode != 2 && mode != 3) {          /* low pass, the common case */
        for (int i = 0; i < N; i++) {
            float v3 = in[i] * g - s2;
            float v1 = a1 * s1 + a2 * v3;
            float v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1;
            s2 = 2.0f * v2 - s2;
            out[i] = v2;
        }
        if (absf(s1) > 40.0f) s1 *= .7f;
    } else for (int i = 0; i < N; i++) {
        float x = in[i] * g;
        float v3 = x - s2;
        float v1 = a1 * s1 + a2 * v3;
        float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        if (absf(s1) > 40.0f) s1 *= .7f;        /* self-oscillation stays bounded */
        out[i] = mx * x + mb * v1 + ml * v2;
    }
    s->s1 = absf(s1) < 1e-15f ? 0.0f : s1;
    s->s2 = absf(s2) < 1e-15f ? 0.0f : s2;
}

/* ---------- one voice, one block ---------- */
static void voice_block(struct voice *v, float *outl, float *outr)
{
    matrix(v);                          /* from last block's LFOs and envelopes */
#define PM(i, d) (PB(i) + mod[d])
    float vel = (float)v->vel * (1.0f / 127.0f);
    float velb = vel * 2.0f;              /* the velocity amounts reach twice their value (measured) */
#define VEL(i, d) (PB(i) + mod[d] - 64.0f)

    /* envelopes */
    float fenv = env_run(&v->fenv, filter_attack(PM(A_FATK, 33)), PM(A_FDEC, 34), clampf(PM(A_FSUS, 35) * (1.0f / 127.0f), 0, 1),
                         PM(A_FSUST, 36), PM(A_FREL, 37));
    float aenv = env_run(&v->aenv, amp_attack(PM(A_AATK, 38)), PM(A_ADEC, 39), CURVE(c_level, PM(A_ASUS, 40)),
                         PM(A_ASUST, 41), PM(A_AREL, 42));

    /* LFOs */
    float l[3];
    for (int i = 0; i < 2; i++) {
        int base = i ? A_LFO2RATE : A_LFO1RATE;
        /* a key triggered LFO is the voice's own even in "mono" mode (measured) */
        struct lfo *s = mv_patch[base + 3] && !mv_patch[base + 6] ? &mono_lfo[i] : &v->lfo[i];
        l[i] = s == &mono_lfo[i] ? s->value
             : lfo_run(s, lfo_step(PM(base, i ? 50 : 43), mv_patch[i ? B_LFO2CLOCK : B_LFO1CLOCK]), mv_patch[base + 1],
                       mv_patch[base + 2], PM(base + 4, i ? 51 : 44));
        v->lfo[i].value = l[i];
    }
    if (mv_patch[B_LFO3MODE]) v->lfo[2].value = mono_lfo[2].value;
    else lfo_run(&v->lfo[2], lfo_step(PM(B_LFO3RATE, 57), mv_patch[B_LFO3CLOCK]), mv_patch[B_LFO3SHAPE], 0, 64.0f);
    float fade = 1.0f;
    if (mv_patch[B_LFO3FADE]) fade = clampf(v->age_s / (.02f * exp2_(PB(B_LFO3FADE) * (1.0f / 14.0f))), 0, 1);
    l[2] = v->lfo[2].value * fade;
    v->age_s += BLOCK_S;

    /* pitch */
    if (v->pitch != v->glide) {
        float porta = PM(A_PORTA, 5);
        float k = porta < .5f ? 1.0f : clampf(BLOCK_S * 1000.0f / (CURVE(c_porta, porta) + .1f), 0, 1);
        v->pitch += (v->glide - v->pitch) * k;
        if (absf(v->glide - v->pitch) < .01f) v->pitch = v->glide;
    }
    float bend = ctl.bend >= 0 ? ctl.bend * (float)(mv_patch[B_BENDUP] - 64) : -ctl.bend * (float)(mv_patch[B_BENDDOWN] - 64);
    float uni = 0.0f, spread = 0.0f;
    if (v->nuni > 1) {
        float pos = 2.0f * (float)v->uni / (float)(v->nuni - 1) - 1.0f;
        uni = pos * CURVE(c_unison, PM(A_UNIDET, 59)) * .01f;
        spread = pos * clampf(PM(A_UNISPREAD, 60) * (1.0f / 127.0f), 0, 1);
    }
    float common = bend + uni + (float)(mv_patch[A_TRANSPOSE] - 64) + (float)((int)mv_value[P_TRANSPOSE] - 24) +
                   mod[4];
    float rel = v->pitch - 60.0f;
    float kf1 = (PM(A_O1KEY, 10) - 64.0f) * (1.0f / 32.0f), kf2 = (PM(A_O2KEY, 19) - 64.0f) * (1.0f / 32.0f);
    float n1 = 60.0f + rel * kf1 + common + (float)(mv_patch[A_O1SEMI] - 64) + clampf(mod[9], -48, 48);
    float n2 = 60.0f + rel * kf2 + common + (float)(mv_patch[A_O2SEMI] - 64) + clampf(mod[14], -48, 48);
    float e2 = PM(A_O2ENVAMT, 17) - 64.0f;
    if (e2 != 0.0f) n2 += (e2 < 0 ? -1.0f : 1.0f) * CURVE(c_oscenv, absf(e2)) * fenv;
    float a1 = PB(A_L1OSC1) + mod[45] - 64.0f, a2 = PB(A_L1OSC2) + mod[46] - 64.0f;
    n1 += (a1 < 0 ? -1.0f : 1.0f) * CURVE(c_lfopitch, absf(a1)) * l[0];
    n2 += (a2 < 0 ? -1.0f : 1.0f) * CURVE(c_lfopitch, absf(a2)) * l[0];
    float d3 = CURVE(c_lfo3, PM(B_LFO3AMT, 58)) * l[2];
    int dest3 = mv_patch[B_LFO3DEST];
    if (dest3 == 0 || dest3 == 1) n1 += d3;
    if (dest3 == 1 || dest3 == 2) n2 += d3;
    n2 += CURVE(c_detune, PM(A_O2DETUNE, 15)) * .01f;

    float inc1 = clampf(note_hz(n1) / SR, 0.0f, .45f), inc2 = clampf(note_hz(n2) / SR, 0.0f, .45f);

    /* timbres */
    float pwmod = (PB(A_L1PW) + mod[47] - 64.0f) * l[0] + VEL(B_VEL_PW, 74) * velb;
    if (dest3 == 3 || dest3 == 4) pwmod += d3 * 8.0f;
    float shmod = (PB(A_L2SHAPE) + mod[52] - 64.0f) * l[1];
    struct timbre t1, t2;
    timbre_of(&t1, mv_patch[A_O1WAVE] + (int)mod[8],
              PM(A_O1SHAPE, 6) + shmod + VEL(B_VEL_O1SHAPE, 72) * velb, PM(A_O1PW, 7) + pwmod, inc1);
    timbre_of(&t2, mv_patch[A_O2WAVE] + (int)mod[13],
              PM(A_O2SHAPE, 11) + shmod + VEL(B_VEL_O2SHAPE, 73) * velb, PM(A_O2PW, 12) + pwmod, inc2);

    /* mixer */
    float bal = clampf(PM(A_BALANCE, 20), 0, 127);
    float g1 = bal <= 64.0f ? 1.0f - .2f * bal * (1.0f / 64.0f) : .8f * (127.0f - bal) * (1.0f / 63.0f);
    float g2 = bal >= 63.0f ? 1.0f - .2f * (127.0f - bal) * (1.0f / 63.0f) : .8f * bal * (1.0f / 63.0f);
    float mainraw = clampf(PM(A_MAINVOL, 22), 0, 127);
    float mainv = CURVE(c_level, clampf(mainraw * 2.0f, 0, 127));
    float drive = (mainraw - 64.0f) * (1.0f / 63.0f);
    float gsub = CURVE(c_square, PM(A_SUBVOL, 21));
    float gnoise = .744f * CURVE(c_square, PM(A_NOISEVOL, 23));
    float gring = 2.82f * CURVE(c_square, PM(A_RINGVOL, 90));
    int o3mode = mv_patch[B_OSC3MODE];
    float g3 = o3mode ? CURVE(c_square, PM(B_OSC3VOL, 97)) : 0.0f;

    float fm = PM(A_FMAMT, 16) + (PB(A_L2FM) + mod[53] - 64.0f) * l[1] + VEL(B_VEL_FM, 75) * velb;
    fm = CURVE(c_fm, clampf(fm, 0, 127));
    float fme = PM(A_FMENVAMT, 18) - 64.0f;
    if (fme != 0.0f) fm = clampf(fm + (fme < 0 ? -1.0f : 1.0f) * CURVE(c_fmenv, absf(fme)) * fenv, 0, 40);
    int sync = mv_patch[A_SYNC] != 0;
    int fmmode = mv_patch[B_FMMODE];
    /* linear frequency modulation of oscillator 2: mode 0 by a positive triangle, the others around zero */
    float fmrate = fm * (fmmode == 0 ? .5f : .44f);

    const int16_t *t3 = 0;
    float inc3 = 0.0f, o3g = 0.0f;
    if (o3mode == 1) {                  /* slave: a second osc 2, below */
        g3 = 0.0f;
    } else if (o3mode) {
        float n3 = 60.0f + rel + common + (float)(mv_patch[B_OSC3SEMI] - 64) + mod[98] +
                   CURVE(c_detune, PM(B_OSC3DETUNE, 99)) * .01f;
        inc3 = clampf(note_hz(n3) / SR, 0.0f, .45f);
        int w = o3mode == 2 ? MV_SAW : o3mode == 3 ? MV_SAW : o3mode == 4 ? 0 : o3mode == 5 ? 1 : clampi(o3mode - 4, 0, 63);
        t3 = wave_table(w, inc3);
        o3g = o3mode == 3 ? 1.22f : 1.55f;
    }
    int sub_tri = mv_patch[A_SUBSHAPE] != 0;
    const int16_t *tsub = wave_table(sub_tri ? 1 : MV_SAW, inc1 * .5f);

    float mix[N], mix2[N], ring[N];
    int routing = mv_patch[A_ROUTING];
    /* split: osc 1 and the sub go through filter 1, osc 2, osc 3 and the noise through filter 2; no ring modulator
     * (measured) */
    float *second = mix;
    if (routing == 3) {
        second = mix2;
        gring = 0.0f;
        for (int i = 0; i < N; i++) mix2[i] = 0.0f;
    }
    uint32_t p1 = v->p1, p2 = v->p2, p3 = v->p3;
    uint32_t i1 = phase_(inc1), i2 = phase_(inc2);
    uint32_t off1 = phase_(t1.offset), off2 = phase_(t2.offset);
    uint32_t half = v->subhalf;
    int want_o2 = g2 > 0.0f || gring > 0.0f;

    for (int i = 0; i < N; i++) mix[i] = 0.0f;
    if (gsub > 0.0f) {                  /* sub: half the frequency of osc 1, in step with it */
        uint32_t p = p1, h = half, is = i1 >> 1;
        float g = gsub * (sub_tri ? 2.66f : .99f) * WAVE_SCALE;
        for (int i = 0; i < N; i++) {
            uint32_t ph = (p >> 1) + (h << 31);
            float x = read_(tsub, ph);
            if (!sub_tri) x -= read_(tsub, ph + 0x80000000u);
            mix[i] += x * g;
            p += i1;
            if (p < i1) h ^= 1u;
        }
        (void)is;
    }

    if (!sync && fmrate == 0.0f && gring == 0.0f) {     /* the two oscillators on their own: table by table */
        osc_add(mix, t1.a, p1, i1, t1.ga * g1);
        osc_add(mix, t1.b, p1 + off1, i1, t1.gb * g1);
        if (want_o2) {
            osc_add(second, t2.a, p2, i2, t2.ga * g2);
            osc_add(second, t2.b, p2 + off2, i2, t2.gb * g2);
        }
        half ^= (uint32_t)(((uint64_t)p1 + (uint64_t)i1 * N) >> 32) & 1u;
        p1 += i1 * N;
        p2 += i2 * N;
    } else {
        float cycles = inc1 > 0.0f ? inc2 / inc1 : 0.0f;
        for (int i = 0; i < N; i++) {
            float s1 = timbre_read(&t1, p1, off1), s2 = 0.0f;
            if (want_o2) s2 = timbre_read(&t2, p2, off2);
            mix[i] += s1 * g1;
            second[i] += s2 * g2;
            ring[i] = s1 * s2 * gring;
            if (fmrate > 0.0f) {
                float tri = 1.0f - 4.0f * absf((float)(int32_t)(p1 >> 1) * (1.0f / 2147483648.0f) - .5f);     /* -1..1 */
                float m = fmmode == 0 ? .5f + .5f * tri : fmmode == 2 ? s1 : fmmode == 3 ? noise_() : tri;
                float d = inc2 * (1.0f + fmrate * m);
                p2 += phase_(d - (float)ifloor(d));
            } else {
                p2 += i2;
            }
            p1 += i1;
            if (p1 < i1) {
                half ^= 1u;
                if (sync) p2 = phase_(clampf((float)(int32_t)(p1 >> 1) * (1.0f / 2147483648.0f) * cycles, 0.0f, .999f));
            }
        }
    }
    if (o3mode == 1 && g2 > 0.0f) {
        /* "slave": one more osc 2, as loud as it, whatever osc 3's volume, without its FM and sync (measured) */
        osc_add(second, t2.a, p3, i2, t2.ga * g2);
        osc_add(second, t2.b, p3 + off2, i2, t2.gb * g2);
        p3 += i2 * N;
    }
    if (g3 > 0.0f && t3) {
        uint32_t i3 = phase_(inc3);
        osc_add(second, t3, p3, i3, o3g * g3);
        if (o3mode == 3) osc_add(second, t3, p3 + 0x80000000u, i3, -o3g * g3);
        p3 += i3 * N;
    }
    v->p1 = p1; v->p2 = p2; v->p3 = p3; v->subhalf = half;
    if (gring > 0.0f) for (int i = 0; i < N; i++) mix[i] = mix[i] * mainv + ring[i];
    else if (mainv != 1.0f) for (int i = 0; i < N; i++) mix[i] *= mainv;
    if (routing == 3 && mainv != 1.0f) for (int i = 0; i < N; i++) mix2[i] *= mainv;
    if (gnoise > 0.0f) {
        float col = PM(A_NOISECOL, 91);
        float z = v->noise_z;
        float k = 1.0f, hp = 0.0f, boost = 1.0f;
        if (col < 63.5f) {              /* darker: one-pole low pass */
            k = clampf(exp2_((col - 64.0f) * (1.0f / 11.0f)), .015f, 1.0f);
            boost = 1.0f + (64.0f - col) * (1.0f / 20.0f);
        } else if (col > 64.5f) {
            k = clampf(exp2_((col - 127.0f) * (1.0f / 11.0f)) * .7f, .002f, .7f);
            hp = 1.0f;
        }
        for (int i = 0; i < N; i++) {
            float w = noise_();
            z += (w - z) * k;
            second[i] += (hp ? w - z : z * boost) * gnoise;
        }
        v->noise_z = z;
    }

    /* filters */
    float envp1 = CURVE(c_envamt, PM(A_ENVAMT1, 28)), envp2 = CURVE(c_envamt, PM(A_ENVAMT2, 29));
    float vs1 = VEL(B_VEL_ENV1, 76), vs2 = VEL(B_VEL_ENV2, 77);
    envp1 *= clampf(1.0f - (vs1 > 0 ? vs1 * (1.0f - vel) : -vs1 * vel) * (1.0f / 63.0f), 0, 1);
    envp2 *= clampf(1.0f - (vs2 > 0 ? vs2 * (1.0f - vel) : -vs2 * vel) * (1.0f / 63.0f), 0, 1);
    if (!mv_patch[B_F1POL]) envp1 = -envp1;
    if (!mv_patch[B_F2POL]) envp2 = -envp2;
    /* the patch's transpose moves the filters' keyboard follow too (measured) */
    float keyrel = (v->pitch + (float)(mv_patch[A_TRANSPOSE] - 64) - (float)mv_patch[B_KEYBASE]) * (1.0667f / 64.0f);
    float k1 = (PM(A_KEYF1, 30) - 64.0f) * keyrel, k2 = (PM(A_KEYF2, 31) - 64.0f) * keyrel;
    float lc1 = PB(A_L2CUT1) + mod[54] - 64.0f, lc2 = PB(A_L2CUT2) + mod[55] - 64.0f;
    lc1 = (lc1 < 0 ? -1.0f : 1.0f) * CURVE(c_lfocut, absf(lc1)) * l[1];
    lc2 = (lc2 < 0 ? -1.0f : 1.0f) * CURVE(c_lfocut, absf(lc2)) * l[1];
    float base1 = PM(A_CUT1, 24);
    float base2 = PM(A_CUT2, 25);
    if (mv_patch[B_F2LINK]) base2 = base1 + (base2 < 64.0f ? -1.0f : 1.0f) * CURVE(c_link, absf(base2 - 64.0f));
    float c1 = clampf(base1, 0, 127) + envp1 * fenv + k1 + lc1;
    float c2 = clampf(base2, 0, 127) + envp2 * fenv + k2 + lc2;
    float lr = PB(A_L1RESO) + mod[48] - 64.0f;
    float resl = (lr < 0 ? -1.0f : 1.0f) * CURVE(c_lfores, absf(lr)) * l[0];
    float r1 = clampf(PM(A_RES1, 26) + resl + VEL(B_VEL_RES1, 78) * vel, 0, 127);
    float r2 = clampf(PM(A_RES2, 27) + resl + VEL(B_VEL_RES2, 79) * vel, 0, 127);
    int m1 = mv_patch[A_F1MODE], m2 = mv_patch[A_F2MODE];
    float fbal = clampf(PM(A_FILTBAL, 32), 0, 127);

    struct coeff k1c, k2c;
    /* resonance takes level out of the pass band, except for the band stop */
    coeff_set(&k1c, c1, routing == 1 ? CURVE(c_q6, r1) : CURVE(c_q, r1), m1 == 3 ? 1.0f : CURVE(c_qgain, r1));
    coeff_set(&k2c, c2, CURVE(c_q, r2), m2 == 3 ? 1.0f : CURVE(c_qgain, r2));
    if (routing == 1) k1c.bp = __builtin_sqrtf(CURVE(c_bp6, r1));
    else k1c.bp = CURVE(c_bp, r1);
    k2c.bp = CURVE(c_bp, r2);
    struct shaper sat = { 0 };
    sat.dc = v->sat_dc;
    sat.hold = v->sat_hold;
    sat.count = v->sat_count;
    int satc = mv_patch[A_SATCURVE];
    shaper_set(&sat, satc <= 9 ? satc : 0, drive);

    float y1[N], y2[N];
    float *left = mix, *right = 0;
    filter_block(&v->f1a, &k1c, m1, mix, y1);
    if (routing == 1) {                 /* serial 6: filter 1 has four poles */
        struct coeff k1d;
        coeff_set(&k1d, c1, CURVE(c_q6, r1), 1.0f);
        k1d.bp = __builtin_sqrtf(CURVE(c_bp6, r1));
        filter_block(&v->f1b, &k1d, m1, y1, y1);
    }
    if (routing <= 1) {
        /* serial. Above 64 the balance leads the unfiltered mix into filter 2, round filter 1 and the saturation;
         * below 64 it leads filter 2's input past it to the output */
        if (sat.curve) shaper_block(&sat, y1);
        if (fbal > 64.0f) {
            float w = CURVE(c_around, fbal - 64.0f);
            for (int i = 0; i < N; i++) y1[i] += (mix[i] - y1[i]) * w;
        }
        filter_block(&v->f2, &k2c, m2, y1, y2);
        left = y2;
        if (fbal < 64.0f) {
            float w = CURVE(c_around, 64.0f - fbal);
            for (int i = 0; i < N; i++) y2[i] += (y1[i] - y2[i]) * w;
        }
    } else {                            /* parallel 4 and split */
        filter_block(&v->f2, &k2c, m2, second, y2);
        if (sat.curve) shaper_block(&sat, y1);
        if (routing == 2) {
            float p1g = CURVE(c_par, 64.0f - fbal), p2g = CURVE(c_par, fbal - 64.0f);
            for (int i = 0; i < N; i++) mix[i] = y1[i] * p1g + y2[i] * p2g;
        } else {
            /* split: filter 1 on the left, filter 2 on the right; the balance fades one of them out */
            float other = 127.0f - fbal;
            float g = fbal <= 64.0f ? 1.79f - .52f * fbal * (1.0f / 64.0f) : 1.267f * (127.0f - fbal) * (1.0f / 63.0f);
            float h = other <= 64.0f ? 1.79f - .52f * other * (1.0f / 64.0f) : 1.267f * (127.0f - other) * (1.0f / 63.0f);
            for (int i = 0; i < N; i++) { y1[i] *= g; y2[i] *= h; }
            left = y1;
            right = y2;
        }
    }

    v->sat_dc = sat.dc;
    v->sat_hold = sat.hold;
    v->sat_count = sat.count;

    /* amplifier */
    float va = PB(B_VEL_AMP) + mod[80] - 64.0f;
    float u = va >= 0 ? 1.0f - va * (1.0f / 63.0f) * (1.0f - vel) : 1.0f + va * (1.0f / 64.0f) * vel;
    float amp = aenv * CURVE(c_square, clampf(u, 0, 1) * 127.0f);    /* patch volume comes after the distortion */
    float lg = PB(A_L1GAIN) + mod[49] - 64.0f;
    if (lg != 0.0f) {                   /* it takes level away on both sides */
        float up = CURVE(c_gain_up, absf(lg)), down = CURVE(c_gain_down, absf(lg));
        float s = .5f + .5f * clampf(lg < 0.0f ? -l[0] : l[0], -1.0f, 1.0f);
        amp *= down + (up - down) * s;
    }
    if (v->nuni > 1) {
        amp *= .8f;
        int want = mv_patch[A_UNIMODE] + 1;     /* more voices asked for than are used: keep their level */
        if (want > v->nuni) amp *= __builtin_sqrtf((float)want / (float)v->nuni);
    }
    float pan = PM(A_PAN, 3) + (PB(A_L2PAN) + mod[56] - 64.0f) * l[1] + VEL(B_VEL_PAN, 81) * velb +
                spread * 64.0f;
    pan = clampf(pan, 0, 127);
    float gl = amp * CURVE(c_pan, pan), gr = amp * CURVE(c_pan, 127.0f - pan);
    float cl = v->gl, cr = v->gr, dl = (gl - cl) * (1.0f / N), dr = (gr - cr) * (1.0f / N);
    if (!right) right = left;
    float punch = v->punch;
    if (punch > 0.0f) {                 /* a click: no fade in over the first block */
        cl = gl; cr = gr; dl = dr = 0.0f;
        for (int i = 0; i < N; i++) {
            outl[i] += left[i] * cl * punch;
            outr[i] += right[i] * cr * punch;
            punch *= .77f;
        }
        v->punch = 0.0f;
    }
    for (int i = 0; i < N; i++) {
        cl += dl;
        cr += dr;
        outl[i] += left[i] * cl;
        outr[i] += right[i] * cr;
    }
    v->gl = gl;
    v->gr = gr;
    if (v->aenv.stage == E_OFF) v->on = 0;
#undef PM
#undef VEL
}

/* ---------- part effects ---------- */
#define DLY_LEN  32768                  /* 0.74 s a side */
#define DLY_MAX  (.697f * SR)            /* the longest the original delays */
#define CHO_LEN  2048
static float dly[2][DLY_LEN], cho[2][CHO_LEN];
static uint32_t dly_pos, cho_pos;
static struct lfo dly_lfo;
static float dly_swing;
static float cho_phase, ph_phase, dly_lp[2], dly_time_l = 4000, dly_time_r = 4000, bass_z[2];
static float eq_low[2], eq_high[2], eq_mid[2][2];
static float ph_z[2][6], ph_fb[2];
static struct shaper dist[2];

static inline float line_read(const float *line, uint32_t mask, uint32_t pos, float back)
{
    int b = (int)back;
    float f = back - (float)b;
    float a = line[(pos - (uint32_t)b) & mask], c = line[(pos - (uint32_t)b - 1) & mask];
    return a + (c - a) * f;
}

static float fx_vol;            /* patch volume as reached in the last block */
static float fxmod[NDEST];      /* the part effects take the modulation of the newest voice */
#define PF(i, d) clampf(PB(i) + fxmod[d], 0.0f, 127.0f)

/* a first-order shelf: x + (gain - 1) * the part below (low shelf) or above (high shelf) the corner */
static void shelf(float *x, float *z, float hz, float gain, int high)
{
    /* the pole sits so that half the gain in dB falls on hz */
    float root = __builtin_sqrtf(gain);
    float g = tan_(3.14159265f / SR * clampf(high ? hz * root : hz / root, 10.0f, 14000.0f));
    float a = g / (1.0f + g), s = *z, d = gain - 1.0f;
    for (int i = 0; i < N; i++) {
        float v = (x[i] - s) * a, lp = v + s;
        s = lp + v;
        x[i] += d * (high ? x[i] - lp : lp);
    }
    *z = s;
}

/* the equalizer: low shelf, a peak, high shelf; gains +-16 dB, 64 = flat (measured) */
static void equalize(float *ch[2])
{
    int low = mv_patch[B_LOWEQGAIN], mid = mv_patch[B_MIDEQGAIN], high = mv_patch[B_HIGHEQGAIN];
    if (low != 64) {
        float hz = 60.0f * exp2_((float)mv_patch[B_LOWEQFREQ] * (1.0f / 31.2f));
        float gain = exp2_((float)(low - 64) * (16.0f / 64.0f / 6.0206f));
        for (int c = 0; c < 2; c++) shelf(ch[c], &eq_low[c], hz, gain, 0);
    }
    if (mid != 64) {
        float amp = exp2_((float)(mid - 64) * (16.0f / 64.0f / 12.0412f));      /* square root of the gain */
        float hz = 650.0f * exp2_((float)(mv_patch[B_MIDEQFREQ] - 64) * (1.0f / 12.6f));
        float g = tan_(3.14159265f / SR * clampf(hz, 20.0f, 14000.0f));
        /* a cut is as wide as the same boost taken narrow: not its mirror (measured) */
        float k = 1.0f / ((amp > 1.0f ? amp : 1.0f / amp) * CURVE(c_eqq, mv_patch[B_MIDEQQ]));
        float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2, mix = k * (amp * amp - 1.0f);
        for (int c = 0; c < 2; c++) {
            float s1 = eq_mid[c][0], s2 = eq_mid[c][1];
            for (int i = 0; i < N; i++) {
                float v3 = ch[c][i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2.0f * v1 - s1;
                s2 = 2.0f * v2 - s2;
                ch[c][i] += mix * v1;
            }
            eq_mid[c][0] = s1;
            eq_mid[c][1] = s2;
        }
    }
    if (high != 64) {
        float hz = 680.0f * exp2_((float)mv_patch[B_HIGHEQFREQ] * (1.0f / 30.0f));
        float gain = exp2_((float)(high - 64) * (16.0f / 64.0f / 6.0206f));
        for (int c = 0; c < 2; c++) shelf(ch[c], &eq_high[c], hz, gain, 1);
    }
}

static void effects(float *l, float *r, float *rvb)
{
    float *ch[2] = { l, r };

    int dc = mv_patch[B_DISTCURVE];
    if (dc && dc <= 11) {
        float value = PF(B_DISTINT, 95);
        for (int c = 0; c < 2; c++) {
            dist_set(&dist[c], dc, value);
            shaper_block(&dist[c], ch[c]);
        }
    }

    /* patch volume comes after the distortion */
    float vol = CURVE(c_pvol, PF(A_PVOL, 1)), step = (vol - fx_vol) * (1.0f / N);
    for (int i = 0; i < N; i++) {
        fx_vol += step;
        l[i] *= fx_vol;
        r[i] *= fx_vol;
    }

    equalize(ch);

    float bass = PF(B_BASS, 93) * (1.0f / 127.0f);
    if (bass > 0.0f) {
        /* analog boost: a first-order shelf, up below its corner and down above it (measured, linear). Gains of
         * the two sides by intensity 0, 32, 64, 127 and tune 0, 32, 64, 96, 127 */
        static const float low[4][5] = { {1,1,1,1,1}, {1.33f,1.30f,1.22f,1.135f,1.06f},
                                         {1.78f,1.70f,1.48f,1.27f,1.11f}, {2.02f,2.0f,2.0f,1.64f,1.23f} };
        static const float high[4][5] = { {1,1,1,1,1}, {1,.977f,.871f,.776f,.692f},
                                          {1,.944f,.75f,.596f,.473f}, {1,.891f,.562f,.363f,.237f} };
        float x = clampf(bass * 127.0f, 0.0f, 127.0f), tune = clampf(PF(B_BASSTUNE, 94), 0.0f, 127.0f);
        int i0 = x < 32.0f ? 0 : x < 64.0f ? 1 : 2, j0 = clampi((int)tune >> 5, 0, 3);
        float u = i0 < 2 ? (x - 32.0f * (float)i0) * (1.0f / 32.0f) : (x - 64.0f) * (1.0f / 63.0f);
        float w = (tune - 32.0f * (float)j0) * (j0 < 3 ? 1.0f / 32.0f : 1.0f / 31.0f);
#define AT(t) ((t[i0][j0] * (1 - w) + t[i0][j0 + 1] * w) * (1 - u) + (t[i0 + 1][j0] * (1 - w) + t[i0 + 1][j0 + 1] * w) * u)
        float lo = AT(low), hi = AT(high);
#undef AT
        float g = tan_(3.14159265f / SR * 98.0f * exp2_(tune * (1.0f / 23.8f)));
        float k = g / (1.0f + g);
        for (int c = 0; c < 2; c++) {
            float z = bass_z[c];
            for (int i = 0; i < N; i++) {
                float y = (ch[c][i] - z) * k, lp = y + z;
                z = lp + y;
                ch[c][i] = ch[c][i] * hi + lp * (lo - hi);
            }
            bass_z[c] = z;
        }
    }

    /* phaser: two or three equal second-order all-passes, their Q by the mode (fitted to the notches) */
    float phmix = PF(B_PHMIX, 102);
    int mode_ph = mv_patch[B_PHMODE];
    if (phmix > 0.0f && mode_ph) {
        static const float q_of[6] = { 2.8f, 1.6f, 2.0f, 1.4f, 1.2f, 1.2f };
        int pm = clampi(mode_ph - 1, 0, 5), sections = pm < 2 ? 2 : 3;
        float damp = 1.0f / q_of[pm];
        float pwet = CURVE(c_chwet, phmix), pdry = CURVE(c_chdry, phmix);
        float fb = clampf((PF(B_PHFB, 106) - 64.0f) * (1.0f / 68.0f), -.92f, .92f);
        ph_phase += exp2_(CURVE(c_lfo, PF(B_PHRATE, 103)) - 1.0f) * BLOCK_S;
        ph_phase -= (float)ifloor(ph_phase);
        for (int c = 0; c < 2; c++) {
            float p = ph_phase + (c ? PF(B_PHSPREAD, 107) * (.5f / 127.0f) : 0.0f);
            float up = absf(2.0f * (p - (float)ifloor(p)) - 1.0f);          /* 1 .. 0 .. 1 */
            float hz = 920.0f * exp2_((PF(B_PHFREQ, 105) - 64.0f) * (1.0f / 13.4f) + up * PF(B_PHDEPTH, 104) * (6.0f / 127.0f));
            float g = tan_(3.14159265f / SR * clampf(hz, 30.0f, 17000.0f));
            float a1 = 1.0f / (1.0f + g * (g + damp)), a2 = g * a1, a3 = g * a2;
            float f = ph_fb[c];
            for (int i = 0; i < N; i++) {
                float x = ch[c][i] + f * fb;
                for (int n = 0; n < sections; n++) {
                    float *z = &ph_z[c][2 * n];
                    float v3 = x - z[1];
                    float v1 = a1 * z[0] + a2 * v3;
                    float v2 = z[1] + a2 * z[0] + a3 * v3;
                    z[0] = 2.0f * v1 - z[0];
                    z[1] = 2.0f * v2 - z[1];
                    x -= 2.0f * damp * v1;
                }
                f = x;
                ch[c][i] = ch[c][i] * pdry + x * pwet;
            }
            ph_fb[c] = f;
        }
    }

    float cmix = PF(A_CHMIX, 62);
    if (cmix > 0.0f) {
        /* the delay swings between its set time (0.171 ms a step) and a shorter one, left and right opposed */
        float base = PF(A_CHDELAY, 65) * 7.54f + 1.0f, depth = PF(A_CHDEPTH, 64) * (1.0f / 127.0f);
        float cwet = CURVE(c_chwet, cmix), cdry = CURVE(c_chdry, cmix);
        float fb = clampf((PF(A_CHFB, 66) - 64.0f) * (1.0f / 64.0f), -.97f, .97f);
        float p0 = cho_phase, p1 = p0 + exp2_(CURVE(c_lfo, PF(A_CHRATE, 63)) - 1.0f) * BLOCK_S;    /* half an LFO's speed */
        int sine = mv_patch[A_CHSHAPE] == 0;
        float m0 = sine ? .5f + .5f * sine_(p0 + .75f) : 1.0f - 2.0f * absf(p0 - (float)ifloor(p0) - .5f);
        float m1 = sine ? .5f + .5f * sine_(p1 + .75f) : 1.0f - 2.0f * absf(p1 - (float)ifloor(p1) - .5f);
        cho_phase = p1 - (float)ifloor(p1);
        for (int c = 0; c < 2; c++) {
            float d = base * (1.0f - depth * (c ? 1.0f - m0 : m0)) + 1.0f;
            float dd = (base * (1.0f - depth * (c ? 1.0f - m1 : m1)) + 1.0f - d) * (1.0f / N);
            for (int i = 0; i < N; i++) {
                uint32_t p = cho_pos + (uint32_t)i;
                float w = line_read(cho[c], CHO_LEN - 1, p, d);
                cho[c][p & (CHO_LEN - 1)] = ch[c][i] + w * fb;
                ch[c][i] = ch[c][i] * cdry + w * cwet;
                d += dd;
            }
        }
        cho_pos += N;
    }

    /* delay: mode 1 plain, 5.. two taps of different length. Modes 2..4 are the reverb, on the effects chip: 2 and 3
     * after a pre-delay of the delay time, 3 and 4 with feedback. rvb: what goes to the reverb. */
    int mode = mv_patch[A_DLYMODE];
    float send = CURVE(c_echo, PF(A_SEND, 67)), dry = CURVE(c_echodry, PF(A_SEND, 67));
    int on = mode >= 1;
    /* the balance of the original's two output pairs (at 0 the main pair has it all) moves the direct sound only,
     * not what the delay and the reverb give back (measured) */
    float direct = CURVE(c_pan, PB(B_SECOND));
    dry *= direct;
    float t = PF(A_DLYTIME, 68) * (5.4625f * SR / 1000.0f), tl = t, tr = t;
    if (mv_patch[B_DLYCLOCK]) {
        t = clock_seconds(mv_patch[B_DLYCLOCK]) * SR;
        while (t > DLY_MAX) t *= .5f;           /* a note length the delay cannot hold is halved (measured) */
        tl = tr = t;
    }
    if (mode >= 9 && mode <= 25) {
        /* the pattern modes: left and right in sixteenths of the tempo, the set time plays no part; both
         * are halved while one is longer than the delay can be (measured) */
        static const uint8_t pat[17][2] = { {1,1}, {2,1}, {3,1}, {4,1}, {5,1}, {2,3}, {2,5}, {3,2}, {3,3}, {3,4},
                                            {3,5}, {4,3}, {4,5}, {5,2}, {5,3}, {5,4}, {5,5} };
        float step = 15.0f / va_tempo() * SR;
        tl = step * (float)pat[mode - 9][0];
        tr = step * (float)pat[mode - 9][1];
        while (tl > DLY_MAX || tr > DLY_MAX) { tl *= .5f; tr *= .5f; }
    } else if (mode >= 5 && mode <= 8) {        /* the right side shorter, in delay times */
        static const float right[4] = { .5f, .75f, .25f, .875f };
        tr = t * right[mode - 5];
    }
    /* the delay time swings below its set value by up to 24.5 samples a step of depth, at half an LFO's speed and in
     * the LFOs' shapes (measured) */
    float swing = dly_swing, target = 0.0f;
    if (on && mv_patch[A_DLYDEPTH]) {
        float v = lfo_run(&dly_lfo, exp2_(CURVE(c_lfo, PF(A_DLYRATE, 70)) - 1.0f) * BLOCK_S, mv_patch[A_DLYSHAPE], 0, 64.0f);
        target = PF(A_DLYDEPTH, 71) * 24.5f * (.5f + .5f * v);
    }
    float dswing = (target - swing) * (1.0f / N);
    dly_swing = target;
    int reverb = mode >= 2 && mode <= 4;
    static const float of_type[4] = { 1.0f, .75f, .95f, .75f };      /* room types, measured levels */
    float rvsend = reverb ? (mode == 2 ? 15.0f : 19.0f) * of_type[mv_patch[A_DLYDEPTH] & 3] * CURVE(c_square, PF(A_SEND, 67)) *
                            CURVE(c_rvgain, PF(A_DLYRATE, 108)) : 0.0f;
    tl = clampf(tl, 16, DLY_LEN - 4);
    tr = clampf(tr, 16, DLY_LEN - 4);
    float fb = PF(A_DLYFB, 69) * (1.0f / 128.0f);
    float color = (PF(A_DLYCOLOR, 92) - 64.0f) * (1.0f / 64.0f);
    /* colour: below 64 a low pass coming down, above a high pass going up, in the feedback */
    float damp = color < 0.0f ? exp2_(color * 4.0f) : color * .11f;
    for (int i = 0; i < N; i++) rvb[i] = mode == 4 ? (l[i] + r[i]) * .5f * rvsend : 0.0f;
    if (reverb) {                               /* one line: pre-delay and feedback ahead of the reverb */
        float d = clampf(tl, 16, DLY_LEN - 4), g = mode == 2 ? 0.0f : fb;
        for (int i = 0; i < N; i++) {
            uint32_t p = dly_pos + (uint32_t)i;
            float w = line_read(dly[0], DLY_LEN - 1, p, d);
            dly[0][p & (DLY_LEN - 1)] = (l[i] + r[i]) * .5f + w * g;
            if (mode != 4) rvb[i] = w * rvsend;
            else rvb[i] += w * fb * rvsend;         /* mode 4: reverb now and its echoes */
        }
        dly_pos += N;
        /* colour filters what goes into the reverb */
        if (color != 0.0f) {
            float k = color < 0.0f ? exp2_(color * 5.0f) : damp, z = dly_lp[0];
            for (int i = 0; i < N; i++) {
                z += (rvb[i] - z) * k;
                rvb[i] = color < 0.0f ? z : rvb[i] - z;
            }
            dly_lp[0] = z;
        }
        for (int i = 0; i < N; i++) { l[i] *= direct; r[i] *= direct; }
    } else if (mode >= 5) {
        /* one loop, as long as the left side; the right side taps it at its own length, which may be longer */
        float loop = tl, d = dly_time_l;
        float tap_r = tr / loop;
        float dd = (loop - d) * (.02f / N), z = dly_lp[0];
        for (int i = 0; i < N; i++) {
            uint32_t p = dly_pos + (uint32_t)i;
            float sw = swing + dswing * (float)i;
            float w = line_read(dly[0], DLY_LEN - 1, p, d > sw + 16.0f ? d - sw : d);
            float wr = tap_r == 1.0f ? w : line_read(dly[0], DLY_LEN - 1, p, d * tap_r);
            float x = w;
            if (color < 0.0f) { z += (w - z) * damp; x = z; }
            else if (color > 0.0f) { z += (w - z) * damp; x = w - z; }
            dly[0][p & (DLY_LEN - 1)] = (l[i] + r[i]) * .5f + x * fb;
            l[i] = l[i] * dry + w * send;
            r[i] = r[i] * dry + wr * send;
            d += dd;
        }
        dly_time_l = d;
        dly_lp[0] = z;
        dly_pos += N;
    } else if (on) {
        float tgt[2] = { tl, tr };
        float *cur[2] = { &dly_time_l, &dly_time_r };
        for (int c = 0; c < 2; c++) {
            float d = *cur[c], dd = (tgt[c] - d) * (.02f / N);
            float z = dly_lp[c];
            for (int i = 0; i < N; i++) {
                uint32_t p = dly_pos + (uint32_t)i;
                float sw = swing + dswing * (float)i;
                float w = line_read(dly[c], DLY_LEN - 1, p, d > sw + 16.0f ? d - sw : d);
                float x = w;
                if (color < 0.0f) { z += (w - z) * damp; x = z; }
                else if (color > 0.0f) { z += (w - z) * damp; x = w - z; }
                dly[c][p & (DLY_LEN - 1)] = ch[c][i] + x * fb;
                ch[c][i] = ch[c][i] * dry + w * send;
                d += dd;
            }
            *cur[c] = d;
            dly_lp[c] = z;
        }
        dly_pos += N;
    } else {
        dly_time_l = tl;
        dly_time_r = tr;
        for (int i = 0; i < N; i++) { l[i] *= direct; r[i] *= direct; }
    }
}

/* ---------- voices and notes ---------- */
/* ---------- arpeggiator: the keys held, in the order they came ---------- */
#define ARP_KEYS 16
static struct {
    uint8_t key[ARP_KEYS], vel[ARP_KEYS], down[ARP_KEYS];
    uint8_t n, ndown, playing[ARP_KEYS], nplaying;
    int step, index;
    float wait, off_in;         /* seconds to the next step and to the end of the sounding notes */
} arp;

static void sound_on(int key, int vel);
static void sound_off(int key);

static void arp_silence(void)
{
    for (int i = 0; i < arp.nplaying; i++) sound_off(arp.playing[i]);
    arp.nplaying = 0;
}

static void arp_reset(void)
{
    arp.n = arp.ndown = arp.nplaying = 0;
}

static void arp_key_on(int key, int vel)
{
    if (!arp.ndown) {                   /* a new chord (with hold it replaces the one kept) */
        if (!arp.n) { arp.step = 0; arp.index = 0; arp.wait = .015f; }     /* a chord arrives first */
        arp.n = 0;
    }
    int i = 0;
    while (i < arp.n && arp.key[i] != key) i++;
    if (i == arp.n) {
        if (arp.n >= ARP_KEYS) return;
        arp.n++;
    } else if (arp.down[i]) return;
    arp.key[i] = (uint8_t)key;
    arp.vel[i] = (uint8_t)vel;
    arp.down[i] = 1;
    arp.ndown++;
}

static void arp_key_off(int key)
{
    for (int i = 0; i < arp.n; i++) {
        if (arp.key[i] != key || !arp.down[i]) continue;
        arp.down[i] = 0;
        arp.ndown--;
        if (mv_patch[B_ARPHOLD] || ctl.sustain) return;
        for (int k = i; k + 1 < arp.n; k++) {
            arp.key[k] = arp.key[k + 1];
            arp.vel[k] = arp.vel[k + 1];
            arp.down[k] = arp.down[k + 1];
        }
        arp.n--;
        return;
    }
}

/* the position-th note of the cycle: which key and how many octaves up */
static int arp_pick(int mode, int position, int *vel)
{
    uint8_t order[ARP_KEYS];
    int n = arp.n;
    for (int i = 0; i < n; i++) order[i] = (uint8_t)i;
    if (mode != 4)                      /* all but "as played" go by pitch */
        for (int i = 1; i < n; i++)
            for (int k = i; k > 0 && arp.key[order[k]] < arp.key[order[k - 1]]; k--) {
                uint8_t t = order[k]; order[k] = order[k - 1]; order[k - 1] = t;
            }
    int octaves = clampi(mv_patch[B_ARPRANGE] + 1, 1, 4), len = n * octaves;
    int at;
    if (mode == 2) at = len - 1 - (position + n - 1) % len;     /* where the original starts (measured) */
    else if (mode == 3 && len > 1) {
        at = position % (2 * len - 2);
        if (at >= len) at = 2 * len - 2 - at;
    } else if (mode == 5) {
        noise_();
        at = (int)(rng % (uint32_t)len);
    } else at = (position + (mode == 4 ? n : 0)) % len;
    int i = order[at % n];
    *vel = arp.vel[i];
    return arp.key[i] + 12 * (at / n);
}

static void arp_block(void)
{
    /* note lengths of the arpeggiator's clock, quarter notes */
    static const float len[18] = { .25f, .03125f, .0625f, .125f, .25f, .5f, 1, .09375f, .1875f, .375f, .75f,
                                   .08333f, .16667f, .33333f, .66667f, 1.33333f, 1.5f, 2 };
    int mode = mv_patch[B_ARPMODE];
    if (arp.nplaying) {
        arp.off_in -= BLOCK_S;
        if (arp.off_in <= 0.0f) arp_silence();
    }
    if (!mode || !arp.n) {
        if (arp.nplaying) arp_silence();
        return;
    }
    arp.wait -= BLOCK_S;
    if (arp.wait > 0.0f) return;
    float step = len[clampi(mv_patch[B_ARPCLOCK], 0, 17)] * 60.0f / va_tempo();
    float swing = step * PB(B_ARPSWING) * (1.0f / 300.0f);      /* every second step comes late */
    arp.wait += step + ((arp.step & 1) ? -swing : swing);
    const uint8_t *pat = mv_patterns + clampi(mv_patch[B_ARPPATTERN], 0, MV_NPATTERNS - 1) * MV_PATTERN;
    int period = clampi(pat[0], 1, 32);
    const uint8_t *s = pat + 2 + 2 * (arp.step % period);
    arp.step = (arp.step + 1) % (period * 64);
    if (!s[0]) return;
    float gate = step * (float)s[1] * (1.0f / 32.0f) * PB(B_ARPLEN) * (1.0f / 64.0f);
    arp_silence();
    for (int k = 0; k < (mode == 6 ? arp.n : 1); k++) {
        int vel, key;
        if (mode == 6) { key = arp.key[k]; vel = arp.vel[k]; }
        else key = arp_pick(mode, arp.index, &vel);
        vel = clampi((int)s[0] - (127 - vel), 0, 127);     /* a soft key takes the same off every step */
        if (!vel) continue;
        if (key > 127) key -= 12;
        sound_on(key, vel);
        arp.playing[arp.nplaying++] = (uint8_t)key;
    }
    arp.index = (arp.index + 1) % 7680;
    arp.off_in = mv_patch[B_ARPLEN] >= 127 ? 1e9f : gate > .005f ? gate : .005f;
}

static void all_off(int cut)
{
    arp_reset();
    for (int i = 0; i < MV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on) continue;
        v->held = v->sustained = 0;
        if (cut) v->on = 0;
        else v->aenv.stage = v->fenv.stage = E_RELEASE;
    }
    if (cut) {
        for (int c = 0; c < 2; c++) {
            for (int i = 0; i < DLY_LEN; i++) dly[c][i] = 0.0f;
            for (int i = 0; i < CHO_LEN; i++) cho[c][i] = 0.0f;
        }
    }
    nheld = 0;
}

static int limit(void)
{
    int l = mv_voice_limit, v = mv_voices;
    return l < v ? l : v;
}

static struct voice *new_voice(void)
{
    int n = 0, lim = limit();
    struct voice *free = 0, *best = 0;
    float score = 1e30f;
    for (int i = 0; i < MV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on) { if (!free) free = v; continue; }
        n++;
        /* released voices first, the quietest of them; then the oldest */
        float s = v->aenv.stage == E_RELEASE ? v->aenv.level : 10.0f + (float)(v->age) * 1e-6f;
        if (s < score) { score = s; best = v; }
    }
    if (free && n < lim) return free;
    return best ? best : free ? free : &voices[0];
}

static void start_voice(struct voice *v, int key, int vel, int uni, int nuni, float from)
{
    int was_on = v->on;
    v->on = v->held = 1;
    v->sustained = 0;
    v->key = (uint8_t)key;
    v->vel = (uint8_t)vel;
    v->uni = (uint8_t)uni;
    v->nuni = (uint8_t)nuni;
    v->age = ++note_count;
    v->glide = (float)key;
    v->pitch = from >= 0.0f && mv_patch[A_PORTA] ? from : (float)key;
    v->aenv.stage = v->fenv.stage = E_ATTACK;
    if (!was_on) {
        v->punch = CURVE(c_punch, mv_patch[B_PUNCH]);
        v->aenv.level = v->fenv.level = 0.0f;
        v->f1a.s1 = v->f1a.s2 = v->f1b.s1 = v->f1b.s2 = v->f2.s1 = v->f2.s2 = 0.0f;
        v->gl = v->gr = v->noise_z = v->sat_dc = v->sat_hold = v->sat_count = 0.0f;
        /* oscillator start phase: fixed when the patch asks, else free running */
        if (mv_patch[B_INITPHASE]) {
            v->p1 = v->p3 = v->subhalf = 0;
            v->p2 = phase_((float)(mv_patch[B_INITPHASE] - 1) / 254.0f);
        } else {
            v->p1 = rng;
            noise_();
            v->p2 = rng;
        }
    }
    if (nuni > 1 && !mv_patch[B_INITPHASE]) { noise_(); v->p2 = rng; }
    for (int i = 0; i < 3; i++) {
        int trig = i == 0 ? mv_patch[A_LFO1TRIG] : i == 1 ? mv_patch[A_LFO2TRIG] : 1;
        int once = i < 2 && mv_patch[i ? A_LFO2ENV : A_LFO1ENV];
        /* key trigger 0: the LFO runs free, so a new voice takes the phase of the common one */
        lfo_start(&v->lfo[i], trig ? (float)(trig - 1) / 127.0f : once ? 0.0f : mono_lfo[i].phase);
        v->lfo[i].value = 0.0f;
    }
    v->rnd = noise_();
    v->age_s = 0.0f;
}

static void play(int key, int vel, float from)
{
    int nuni = clampi(mv_patch[A_UNIMODE] + 1, 1, 6);
    if (nuni > limit()) nuni = limit();
    for (int u = 0; u < nuni; u++) {
        struct voice *v = new_voice();
        start_voice(v, key, vel, u, nuni, from);
    }
}

static int mono(void) { int m = mv_patch[A_KEYMODE]; return m >= 1 && m <= 4; }

static void held_del(int key)
{
    int n = 0;
    for (int i = 0; i < nheld; i++)
        if (held[i] != key) held[n++] = held[i];
    nheld = n;
}

static void sound_on(int key, int vel)
{
    if (!mv_ready) return;
    int legato = nheld > 0;
    held_del(key);
    if (nheld < (int)sizeof held) held[nheld++] = (uint8_t)key;
    float from = last_pitch;
    last_pitch = (float)key;
    if (mono()) {
        int mode = mv_patch[A_KEYMODE];
        int found = 0;
        for (int i = 0; i < MV_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (!v->on || (!v->held && !v->sustained)) continue;
            found = 1;
            v->key = (uint8_t)key;
            v->glide = (float)key;
            v->held = 1;
            v->sustained = 0;
            if (!mv_patch[A_PORTA]) v->pitch = (float)key;
            if (mode <= 2) {                                              /* Mono 1, 2 retrigger */
                v->aenv.stage = v->fenv.stage = E_ATTACK;
                for (int l = 0; l < 2; l++) {                             /* key triggered LFOs too (measured) */
                    int trig = mv_patch[l ? A_LFO2TRIG : A_LFO1TRIG];
                    if (trig) lfo_start(&v->lfo[l], (float)(trig - 1) / 127.0f);
                }
            }
        }
        if (found && legato) return;
        for (int i = 0; i < MV_MAX_VOICES; i++)
            if (voices[i].on) voices[i].aenv.stage = voices[i].fenv.stage = E_RELEASE, voices[i].held = 0;
        play(key, vel, legato || mode >= 3 ? from : -1.0f);
        return;
    }
    for (int i = 0; i < MV_MAX_VOICES; i++) {      /* the same key again: let the old one go */
        struct voice *v = &voices[i];
        if (v->on && v->key == key && (v->held || v->sustained)) {
            v->held = v->sustained = 0;
            v->aenv.stage = v->fenv.stage = E_RELEASE;
        }
    }
    play(key, vel, from);
}

static void release(struct voice *v)
{
    v->held = 0;
    if (ctl.sustain || mv_patch[A_KEYMODE] == 5) { v->sustained = 1; return; }
    v->aenv.stage = v->fenv.stage = E_RELEASE;
}

static void sound_off(int key)
{
    held_del(key);
    if (mono() && nheld) {              /* back to the key still held */
        for (int i = 0; i < MV_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (v->on && v->held) {
                v->key = held[nheld - 1];
                v->glide = (float)v->key;
                if (!mv_patch[A_PORTA]) v->pitch = v->glide;
                if (mv_patch[A_KEYMODE] <= 2) v->aenv.stage = v->fenv.stage = E_ATTACK;
            }
        }
        last_pitch = (float)held[nheld - 1];
        return;
    }
    for (int i = 0; i < MV_MAX_VOICES; i++)
        if (voices[i].on && voices[i].held && voices[i].key == key) release(&voices[i]);
}

static void note_on(int key, int vel)
{
    if (!mv_ready) return;
    if (mv_patch[B_ARPMODE]) arp_key_on(key, vel);
    else sound_on(key, vel);
}

static void note_off(int key)
{
    if (mv_patch[B_ARPMODE]) arp_key_off(key);
    else sound_off(key);
}

/* ---------- MIDI ---------- */
static void control(int cc, int value)
{
    float x = (float)value * (1.0f / 127.0f);
    ctl.cc[cc & 127] = x;
    switch (cc) {
    case 0: case 32: return;
    case 1: ctl.wheel = x; return;
    case 2: ctl.breath = x; return;
    case 4: ctl.foot = x; return;
    case 7: ctl.volume = x * x; return;
    case 11: ctl.expression = x; return;
    case 64:
        ctl.sustain = value >= 64;
        if (!ctl.sustain) {             /* the arpeggiator lets go of keys no longer down */
            for (int i = arp.n - 1; i >= 0; i--)
                if (!arp.down[i] && !mv_patch[B_ARPHOLD]) {
                    for (int k = i; k + 1 < arp.n; k++) {
                        arp.key[k] = arp.key[k + 1];
                        arp.vel[k] = arp.vel[k + 1];
                        arp.down[k] = arp.down[k + 1];
                    }
                    arp.n--;
                }
        }
        if (!ctl.sustain)
            for (int i = 0; i < MV_MAX_VOICES; i++)
                if (voices[i].on && voices[i].sustained) {
                    voices[i].sustained = 0;
                    voices[i].aenv.stage = voices[i].fenv.stage = E_RELEASE;
                }
        return;
    case 120: all_off(1); return;
    case 121:
        ctl.bend = ctl.wheel = ctl.pressure = ctl.breath = ctl.foot = 0.0f;
        ctl.expression = ctl.volume = 1.0f;
        ctl.sustain = 0;
        return;
    case 123: all_off(0); return;
    }
    if (cc >= 5 && cc < 120 && cc != 6 && cc != 96 && cc != 97) mv_patch_byte(cc, value);   /* the Virus's own map */
}

/* the Virus's SysEx: F0 00 20 33 01 dev cmd ... F7; 10 = single dump, 70 / 71 = parameter of page A / B */
static void sysex(const uint8_t *d, uint32_t len)
{
    if (len < 8 || d[1] != 0x00 || d[2] != 0x20 || d[3] != 0x33 || d[4] != 0x01) return;
    if (d[6] == 0x10 && len >= 9 + MV_PATCH + 2) {
        all_off(0);
        mv_receive(d + 9);
    } else if ((d[6] == 0x70 || d[6] == 0x71) && len >= 11) {
        mv_patch_byte((d[6] == 0x71 ? 128 : 0) + (d[8] & 127), d[9] & 127);
    }
    va_midi_consume = 1;
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01) {
        if (va_remote_midi(m)) { va_midi_consume = 1; return; }
        const struct va_sysex *s = (const struct va_sysex *)(uintptr_t)va_midi_ext;
        sysex(s->data, s->len);
        return;
    }
    if (st < 0x80 || st >= 0xF0) return;
    va_midi_consume = 1;
    if (mv_channel && (st & 15) != mv_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { note_on(m[1], m[2]); return; }
        /* fall through */
    case 0x80: note_off(m[1]); return;
    case 0xA0: mv_patch_byte(128 + m[1], m[2]); return;         /* poly pressure writes page B, as on the Virus */
    case 0xB0: control(m[1], m[2]); return;
    case 0xC0: {
        int msb = (int)(ctl.cc[0] * 127.0f + .5f);
        if (msb >= VA_USER_BANK_CC) { va_patch_program(msb, m[1]); va_service_wake = 1; return; }   /* our user banks */
        int bank = (int)(ctl.cc[32] * 127.0f + .5f);
        if (bank >= mv_npatches / 128) bank = 0;
        all_off(0);
        mv_select(bank * 128 + m[1]);
        return;
    }
    case 0xD0: ctl.pressure = (float)m[1] * (1.0f / 127.0f); return;
    case 0xE0: ctl.bend = (float)((m[1] | m[2] << 7) - 8192) * (1.0f / 8192.0f); return;
    }
}

/* ---------- render ---------- */
static uint32_t peak_ticks, peak_ms, fx_tail;
static uint8_t previewing;
static uint32_t seen_loads;

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    if (!mv_ready) return;
    if (mv_panic) { mv_panic = 0; all_off(1); }
    if (mv_preview != previewing) {
        previewing = mv_preview;
        if (previewing) note_on(60, 100); else note_off(60);
    }
    if (mv_loads != seen_loads) {       /* a new sound: what the old one set up does not carry over */
        seen_loads = mv_loads;
        for (int i = 0; i < 3; i++) { mono_lfo[i].phase = 0.0f; mono_lfo[i].done = 0; mono_lfo[i].travel = 0.0f; }
        for (int d = 0; d < NDEST; d++) fxmod[d] = 0.0f;
    }
    static uint8_t arp_was;
    if (!mv_patch[B_ARPMODE] != !arp_was) {     /* switched on or off: held keys would hang */
        arp_was = mv_patch[B_ARPMODE];
        all_off(0);
    }
    arp_block();
    static float l[N], r[N];
    for (int i = 0; i < N; i++) l[i] = r[i] = 0.0f;

    /* the LFOs in mono mode run once for all voices */
    lfo_run(&mono_lfo[0], lfo_step(PB(A_LFO1RATE), mv_patch[B_LFO1CLOCK]), mv_patch[A_LFO1SHAPE], 0, PB(A_LFO1SYM));
    lfo_run(&mono_lfo[1], lfo_step(PB(A_LFO2RATE), mv_patch[B_LFO2CLOCK]), mv_patch[A_LFO2SHAPE], 0, PB(A_LFO2SYM));
    lfo_run(&mono_lfo[2], lfo_step(PB(B_LFO3RATE), mv_patch[B_LFO3CLOCK]), mv_patch[B_LFO3SHAPE], 0, 64.0f);

    int active = 0;
    uint32_t newest = 0;
    for (int i = 0; i < MV_MAX_VOICES; i++)
        if (voices[i].on) {
            active++;
            voice_block(&voices[i], l, r);
            if (voices[i].age >= newest) {
                newest = voices[i].age;
                for (int d = 0; d < NDEST; d++) fxmod[d] = 0.0f;
                for (int k = 0; k < ntouched; k++) fxmod[touched[k]] = mod[touched[k]];
            }
        }
    mv_active = (uint8_t)active;

    if (active) fx_tail = (uint32_t)(8.0f / BLOCK_S);
    if (fx_tail) {
        fx_tail--;
        float rvb[N];
        effects(l, r, rvb);
        /* the VariOS's output path loses about 2 dB at the top against the original (measured in Vemu) */
        static float air[2];
        shelf(l, &air[0], 4500.0f, 1.33f, 1);
        shelf(r, &air[1], 4500.0f, 1.33f, 1);
        float gain = OUT_LEVEL * (float)mv_value[P_VOLUME] * (1.0f / 100.0f) * ctl.volume;
        for (int i = 0; i < N; i++) {
            float xl = clampf(l[i] * gain, -VA_LEVEL_MAX, VA_LEVEL_MAX);
            float xr = clampf(r[i] * gain, -VA_LEVEL_MAX, VA_LEVEL_MAX);
            bus[i][VA_OUT_L] += xl;
            bus[i][VA_OUT_R] += xr;
            bus[i][VA_SEND_REVERB] += clampf(rvb[i] * gain, -VA_LEVEL_MAX, VA_LEVEL_MAX);
        }
    }

    /* voices the CPU can carry: down when a block takes too long, up again slowly */
    uint32_t t = va_ticks_since(t0);
    if (t > peak_ticks) peak_ticks = t;
    if (t > VA_BLOCK_TICKS * 85u / 100u && active > 1) {
        mv_voice_limit = (uint8_t)(active - 1);
        struct voice *q = 0;
        for (int i = 0; i < MV_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (v->on && (!q || (v->aenv.stage == E_RELEASE) > (q->aenv.stage == E_RELEASE) ||
                          ((v->aenv.stage == E_RELEASE) == (q->aenv.stage == E_RELEASE) && v->age < q->age)))
                q = v;
        }
        if (q) q->on = 0;
    }
    uint32_t now = va_ms();
    if (now - peak_ms >= 500) {
        peak_ms = now;
        mv_cpu = peak_ticks * 100u / VA_BLOCK_TICKS;
        if (mv_cpu < 60 && mv_voice_limit < mv_voices) mv_voice_limit++;
        if (mv_voice_limit > mv_voices) mv_voice_limit = mv_voices;
        peak_ticks = 0;
    }
}

void instrument_init(void)
{
    va_tempo_use();
    mv_voice_limit = mv_voices = MV_DEF_VOICES;
    mv_panel_init();
}
