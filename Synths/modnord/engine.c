/* Mod-Nord engine: voices, modulation, arpeggiator, MIDI. Float code, no libm, 32-sample blocks.
 * One voice: osc 1 (frequency modulated by osc 2) and osc 2 (or ring modulator) -> mix -> filter -> distortion -> VCA.
 * An oscillator at full level is 1.0 here. Every law and table below is measured on renders of the original. */
#include "modnord.h"
#include "nrpn.h"
#include "varios.h"

#define N       VA_BLOCK_FRAMES
#define SR      VA_SAMPLE_RATE
#define BLOCK_S ((float)N / SR)
/* an oscillator of the original comes out at 0.406 of full scale; here a quarter of that, for headroom */
#define OUT_LEVEL (0.406f * 0.25f * VA_FULL_SCALE)
#define NOKBD_KEY 56.0f         /* where osc 2 sits with keyboard tracking off */
#define FKBD_KEY 36.0f          /* the filter's keyboard tracking turns about this key */

volatile uint32_t mn_cpu;
volatile uint8_t mn_voice_limit = MN_DEF_VOICES, mn_active;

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
static inline float log2_(float x)      /* x >= 1 */
{
    union { float f; uint32_t u; } s = { x };
    int e = (int)(s.u >> 23) - 127;
    s.u = (s.u & 0x7FFFFFu) | 0x3F800000u;
    float m = s.f - 1.0f;
    return (float)e + m * (1.4237f + m * (-.5834f + m * .1597f));
}
static inline float note_hz(float n) { return 440.0f * exp2_((n - 69.0f) * (1.0f / 12.0f)); }
static inline float tan_(float x)
{
    float x2 = x * x;
    return x * (945.0f - 105.0f * x2 + x2 * x2) / (945.0f - 420.0f * x2 + 15.0f * x2 * x2);
}
static inline float sine_(float p)      /* one cycle over 0..1, from 0 upwards */
{
    float x = p * 2.0f - 1.0f;
    float y = 4.0f * x * (1.0f - absf(x));
    return -(y + .225f * (y * absf(y) - y));
}
static uint32_t rng = 0x1234567u;
static inline float noise_(void)        /* -1..1 */
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (float)(int32_t)rng * (1.0f / 2147483648.0f);
}

/* ---------- tables: values at 0, 16, 32 ... 112, 127 ---------- */
static float table(const float *t, float v)
{
    v = clampf(v, 0.0f, 127.0f);
    int i = (int)(v * (1.0f / 16.0f));
    if (i > 7) i = 7;
    float f = (v - 16.0f * (float)i) * (i < 7 ? 1.0f / 16.0f : 1.0f / 15.0f);
    return t[i] + (t[i + 1] - t[i]) * f;
}
/* attack: ms to full level */
static const float t_attack[9] = { .5f, 3, 13, 34, 128, 494, 1955, 7960, 28000 };
/* decay and release: ms to fall 40 dB; the top of the scale holds */
static const float t_decay[9] = { 6, 22, 52, 126, 328, 900, 2528, 7300, 1e7f };
static const float t_porta[9] = { 0, 20, 45, 105, 200, 450, 900, 2100, 4500 };
/* resonance: Q and pass band gain (dB), for the 24 dB filters, the 12 dB low pass and the band pass */
static const float q24[9]  = { .5f, .95f, 1.52f, 2.7f, 4.6f, 6.9f, 9.8f, 13.3f, 17.2f };
static const float g24[9]  = { 0, -4.6f, -8.7f, -13.0f, -16.5f, -18.8f, -20.5f, -21.8f, -22.9f };
static const float q12[9]  = { .5f, 1.4f, 5.0f, 13.0f, 32.0f, 60.0f, 90.0f, 110.0f, 130.0f };
static const float g12[9]  = { -1.1f, -6.5f, -11.6f, -16.0f, -19.4f, -21.6f, -23.3f, -24.6f, -25.6f };
static const float qbp[9]  = { .5f, .9f, 1.5f, 2.6f, 4.5f, 6.8f, 9.5f, 11.0f, 11.5f };
static const float gbp[9]  = { -12.0f, -6.8f, -1.7f, 4.2f, 9.8f, 14.8f, 18.8f, 20.0f, 20.0f };

/* ---------- state ---------- */
enum { E_OFF, E_ATTACK, E_DECAY, E_RELEASE };
struct env { float out; uint8_t stage; };
struct svf { float s1, s2; };

struct voice {
    uint8_t on, key, vel, held, sustained, uni, nuni;
    uint32_t age;
    float pitch, glide, step;           /* semitones: current, target, portamento per block */
    uint32_t p1, p2;                    /* oscillator phases, a cycle is 2^32 */
    struct env aenv, fenv, menv;
    struct svf f1, f2;
    float gl, gr, noise_z, dc;          /* VCA gains reached in the last block */
};
static struct voice voices[MN_MAX_VOICES];
static uint32_t note_count;
static float last_pitch = -1.0f;

static struct { float bend, wheel; uint8_t sustain, bank, msb; } ctl;

static uint8_t held[32], held_vel[32];
static int nheld;

/* the two LFOs run once for all voices */
static struct { float p1, p2, held, next, v1, v2; } lfo;

/* ---------- envelopes ---------- */
static void env_start(struct env *e) { e->stage = E_ATTACK; }
static void env_release(struct env *e) { if (e->stage != E_OFF) e->stage = E_RELEASE; }

/* how far the log2 of an exponential fall of 40 dB in ms moves in a block */
static float fall(float v) { return 6.644f * BLOCK_S * 1000.0f / table(t_decay, v); }

/* all three envelopes have one shape: linear attack, exponential decay to the square of the sustain value and
 * exponential release. The mod envelope has no sustain and does not see the key go (sus 0, release off) */
static float env_run(struct env *e, float atk, float dec, float sus, float rel)
{
    switch (e->stage) {
    case E_ATTACK:
        e->out += BLOCK_S * 1000.0f / table(t_attack, atk);
        if (e->out >= 1.0f) { e->out = 1.0f; e->stage = E_DECAY; }
        break;
    case E_DECAY: {
        float s = sus * (1.0f / 127.0f);
        s *= s;
        e->out = s + (e->out - s) * exp2_(-fall(dec));
        break;
    }
    case E_RELEASE:
        e->out *= exp2_(-fall(rel));
        if (e->out < .00004f) { e->out = 0.0f; e->stage = E_OFF; }
        break;
    default:
        e->out = 0.0f;
    }
    return e->out;
}

/* an envelope on pitch or cutoff moves the frequency linearly: depth semitones at 1, the way in semitones is this */
static float sweep(float depth, float env)
{
    float up = (exp2_(absf(depth) * (1.0f / 12.0f)) - 1.0f) * env;
    float semis = 12.0f * log2_(1.0f + up);
    return depth < 0.0f ? -semis : semis;
}

/* ---------- LFOs ---------- */
static float lfo_hz(float rate) { return 3.17f * exp2_((rate - 64.0f) * (1.0f / 12.0f)); }
/* depth of an LFO on pitch (semitones), cutoff and pulse width (steps): the cube of the amount */
static float cube(float a) { return a * a * a * (1.0f / 32768.0f); }

static void lfo_block(void)
{
    float p = lfo.p1;
    switch (mn_patch[N_L1WAVE]) {
    case 0: lfo.v1 = lfo.held; break;                                   /* random steps */
    case 1: lfo.v1 = 1.0f - 2.0f * p; break;                            /* falling saw */
    case 2: lfo.v1 = p < .25f ? 4.0f * p : p < .75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f; break;
    case 3: lfo.v1 = p < .5f ? -1.0f : 1.0f; break;
    default: lfo.v1 = lfo.held + (lfo.next - lfo.held) * p;             /* smooth random */
    }
    lfo.p1 += lfo_hz((float)mn_patch[N_L1RATE]) * BLOCK_S;
    if (lfo.p1 >= 1.0f) {
        lfo.p1 -= (float)ifloor(lfo.p1);
        lfo.held = lfo.next;
        lfo.next = noise_();
    }
    p = lfo.p2;
    lfo.v2 = p < .25f ? 4.0f * p : p < .75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
    lfo.p2 += lfo_hz((float)mn_patch[N_L2RATE]) * BLOCK_S;
    lfo.p2 -= (float)ifloor(lfo.p2);
}

/* ---------- oscillators ---------- */
/* the correction round a step in a naive wave (polynomial band limited step); t phase, dt increment, both 0..1 */
static inline float blep(float t, float dt, float inv)
{
    if (t < dt) { float x = t * inv; return x + x - x * x - 1.0f; }
    if (t > 1.0f - dt) { float x = (t - 1.0f) * inv; return x * x + x + x + 1.0f; }
    return 0.0f;
}
static inline float phase_f(uint32_t p) { return (float)(int32_t)(p >> 1) * (1.0f / 2147483648.0f); }
/* a falling saw */
static inline float saw_(uint32_t p, float dt, float inv)
{
    float t = phase_f(p);
    return 1.0f - 2.0f * t + blep(t, dt, inv);
}
enum { W_PULSE, W_SAW, W_TRI, W_SINE };         /* osc 2: 3 is noise */
static inline float wave_(int w, uint32_t p, uint32_t width, float dt, float inv)
{
    switch (w) {
    case W_PULSE: return saw_(p, dt, inv) - saw_(p + width, dt, inv);     /* two saws, no DC */
    case W_SAW: return saw_(p, dt, inv);
    case W_TRI: {
        float t = phase_f(p + 0x40000000u);
        return 1.0f - 4.0f * absf(t - .5f);
    }
    default: return sine_(phase_f(p));
    }
}
/* a phase or increment of -0.5 < x < 0.5 cycles */
static inline uint32_t phase_(float x) { return (uint32_t)(int32_t)(x * 2147483648.0f) << 1; }

/* ---------- filter (2-pole state variable, trapezoidal) ---------- */
enum { F_LOW, F_HIGH, F_BAND, F_NOTCH };
struct coeff { float k, a1, a2, a3; };

static void coeff_set(struct coeff *c, float g, float q)
{
    c->k = 1.0f / q;
    c->a1 = 1.0f / (1.0f + g * (g + c->k));
    c->a2 = g * c->a1;
    c->a3 = g * c->a2;
}

static void __attribute__((noinline)) filter_block(struct svf *s, const struct coeff *c, int mode, float gain, float *x)
{
    float s1 = s->s1, s2 = s->s2, a1 = c->a1, a2 = c->a2, a3 = c->a3, k = c->k;
    /* out = mx * in + mb * band + ml * low */
    float mx = mode == F_HIGH || mode == F_NOTCH ? 1.0f : 0.0f;
    float mb = mode == F_BAND ? k : mode == F_LOW ? 0.0f : -k;
    float ml = mode == F_LOW ? 1.0f : mode == F_HIGH ? -1.0f : 0.0f;
    for (int i = 0; i < N; i++) {
        float in = x[i] * gain;
        float v3 = in - s2;
        float v1 = a1 * s1 + a2 * v3;
        float v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        x[i] = mx * in + mb * v1 + ml * v2;
    }
    if (absf(s1) > 12.0f) { s1 *= .8f; s2 *= .8f; }        /* self-oscillation stays bounded */
    s->s1 = absf(s1) < 1e-15f ? 0.0f : s1;
    s->s2 = absf(s2) < 1e-15f ? 0.0f : s2;
}

static float db_(float db) { return exp2_(db * (1.0f / 6.0206f)); }

static void filter(struct voice *v, int type, float cutoff, float reso, float *x)
{
    float res = clampf(reso * (1.0f / 32.0f), 0.0f, 1.0f);
    cutoff = clampf(cutoff, 0.0f, 127.0f);
    /* with resonance the frequency rises only .55 semitones a step above 104, and above 105 the peak grows by
     * .48 dB a step: top is the factor on Q for one of two stages */
    float top = db_(.24f * clampf(cutoff - 105.0f, 0.0f, 22.0f) * res);
    if (cutoff > 104.0f) cutoff -= .45f * (cutoff - 104.0f) * res;
    float hz = 308.0f * exp2_((cutoff - 48.0f) * (1.0f / 12.0f));
    /* with little resonance the top of the range opens faster than a semitone a step */
    float w = hz * (1.0f / 12000.0f);
    hz *= 1.0f + 2.0f * w * w * (1.0f - res);
    if (type == 0) hz *= .86f + .14f * res;
    float g = tan_(3.14159265f / SR * clampf(hz, 16.0f, 19000.0f));
    struct coeff c;
    switch (type) {
    case 0:                             /* low pass 12 dB */
        coeff_set(&c, g, table(q12, reso) * top * top);
        filter_block(&v->f1, &c, F_LOW, db_(table(g12, reso)), x);
        break;
    case 1:                             /* low pass 24 dB */
    case 2:                             /* high pass 24 dB */
        coeff_set(&c, g, table(q24, reso) * top);
        filter_block(&v->f1, &c, type == 1 ? F_LOW : F_HIGH, db_(table(g24, reso)), x);
        filter_block(&v->f2, &c, type == 1 ? F_LOW : F_HIGH, 1.0f, x);
        break;
    case 3:                             /* band pass */
        coeff_set(&c, g, table(qbp, reso) * top);
        /* a band pass stage peaks at 1 whatever its Q, so the growth goes into the gain */
        filter_block(&v->f1, &c, F_BAND, db_(table(gbp, reso)) * top * top, x);
        filter_block(&v->f2, &c, F_BAND, 1.0f, x);
        break;
    default:                            /* notch and low pass */
        coeff_set(&c, g, table(q24, reso) * top);
        filter_block(&v->f1, &c, F_NOTCH, .79f, x);
        filter_block(&v->f2, &c, F_LOW, 1.0f, x);
    }
}

enum { M_MONO, M_LEGATO, M_POLY };

/* ---------- one voice, one block ---------- */
/* the FM amount as a frequency swing, cycles a sample */
static float fm_dev(float fm) { return fm > .5f ? 14.9f * (exp2_(fm * (1.0f / 12.0f)) - 1.0f) / SR : 0.0f; }

/* a continuous byte with its morph amount applied; m is the morph position 0..1 */
static inline float par(int i, float m)
{
    return clampf((float)mn_patch[i] + (float)(int8_t)mn_patch[N_CONT + i] * m, 0.0f, 127.0f);
}

/* the unison voices' detune (semitones), left side then right. Mono and legato stack two voices a side, poly one */
static const float uni_detune[4] = { .031f, .079f, -.063f, -.038f };
static const float pair_detune[2] = { .052f, -.044f };

static void voice_block(struct voice *v, float *outl, float *outr)
{
    int wheeldest = mn_patch[N_WHEELDEST];
    /* the morph position: the wheel when it is set to morph, else the key's velocity */
    float m = wheeldest == 4 ? ctl.wheel : (float)v->vel * (1.0f / 127.0f);
    float wheel = ctl.wheel * 127.0f;

    float aenv = env_run(&v->aenv, par(N_AATK, m), par(N_ADEC, m), par(N_ASUS, m), par(N_AREL, m));
    float fenv = env_run(&v->fenv, par(N_FATK, m), par(N_FDEC, m), par(N_FSUS, m), par(N_FREL, m));
    float menv = env_run(&v->menv, par(N_MATK, m), par(N_MDEC, m), 0.0f, par(N_MDEC, m));

    float mamt = (par(N_MAMT, m) - 64.0f) * 2.0f;      /* the mod envelope's depth at 1 */
    int mdest = mn_patch[N_MDEST];
    float l1amt = clampf(par(N_L1AMT, m) + (wheeldest == 3 ? wheel : 0.0f), 0.0f, 127.0f);
    float l1 = cube(l1amt) * lfo.v1;
    int l1dest = mn_patch[N_L1DEST];
    float l2amt = par(N_L2AMT, m);
    int l2mode = mn_patch[N_L2MODE];

    /* pitch */
    if (v->pitch != v->glide) {
        v->pitch += v->step;
        if ((v->step >= 0.0f) == (v->pitch >= v->glide)) v->pitch = v->glide;
    }
    float common = ctl.bend * (float)mn_value[P_BEND] + (float)((int)mn_value[P_TRANSPOSE] - 24) +
                   (float)(((int)mn_patch[N_OCTAVE] - 2) * 12);
    float side = 0.0f;
    if (v->nuni == 4) { common += uni_detune[v->uni]; side = v->uni < 2 ? -1.0f : 1.0f; }
    else if (v->nuni == 2) { common += pair_detune[v->uni]; side = v->uni ? 1.0f : -1.0f; }
    if (l2mode == 4) common += cube(l2amt) * lfo.v2;
    float n1 = v->pitch + common + (l1dest == 3 ? l1 : 0.0f);
    float semi = clampf(par(N_O2SEMI, m) - 60.0f, -60.0f, 60.0f);
    /* without keyboard tracking neither the key nor the octave switch moves it */
    float base2 = mn_patch[N_O2KBD] ? v->pitch : NOKBD_KEY - (float)(((int)mn_patch[N_OCTAVE] - 2) * 12);
    float n2 = base2 + common + semi + (par(N_O2FINE, m) - 64.0f) * (1.0f / 128.0f) +
               (l1dest == 2 || l1dest == 3 ? l1 : 0.0f);
    if (mdest == 0) n2 += sweep(mamt * absf(mamt) * (1.0f / 128.0f), menv);
    if (wheeldest == 2) n2 += wheel * (60.0f / 128.0f);
    float hz2 = note_hz(n2);
    float inc1 = clampf(note_hz(n1) / SR, 0.0f, .45f), inc2 = clampf(hz2 / SR, 0.0f, .45f);

    /* timbre */
    float pw = par(N_PW, m) + (l1dest == 0 ? l1 : 0.0f) + (mdest == 2 ? mamt * menv : 0.0f);
    uint32_t width = phase_(.49f * (1.0f - clampf(pw, 0.0f, 127.0f) * (1.0f / 128.0f))) +
                     phase_(.01f * (1.0f - clampf(pw, 0.0f, 127.0f) * (1.0f / 128.0f)));
    float fm = par(N_FM, m) + (l1dest == 4 ? l1 : 0.0f) + (wheeldest == 1 ? wheel : 0.0f);
    fm = clampf(fm, 0.0f, 127.0f);
    /* osc 2 moves osc 1's frequency up and down by this many Hz, through zero */
    float dev = fm_dev(fm);
    if (mdest == 1) dev += (fm_dev(clampf(fm + mamt, 0.0f, 127.0f)) - dev) * menv;
    float mix = par(N_MIX, m) * (1.0f / 127.0f);
    float g1 = 1.0f - mix, g2 = mix;
    int w1 = mn_patch[N_O1WAVE] & 3, w2 = mn_patch[N_O2WAVE] & 3;
    int sync = mn_patch[N_FLAGS] & MN_SYNC, ring = mn_patch[N_FLAGS] & MN_RING;

    float x[N];
    uint32_t p1 = v->p1, p2 = v->p2, i1 = phase_(inc1), i2 = phase_(inc2);
    float inv1 = inc1 > 1e-6f ? 1.0f / inc1 : 1e6f, inv2 = inc2 > 1e-6f ? 1.0f / inc2 : 1e6f;
    float dt1 = inc1, dt2 = inc2;
    /* noise: white through a low pass a fifth of osc 2's frequency, held at one level */
    float nk = clampf(hz2 * (6.2831853f / 5.0f / SR), .0002f, .6f);
    float ngain = .32f * __builtin_sqrtf((2.0f - nk) / nk);
    float z = v->noise_z;
    float ratio = inc1 > 0.0f ? inc2 / inc1 : 0.0f;
    float rg = w1 == W_SINE ? 1.0f : .5f;       /* the ring modulator is half as loud unless osc 1 is the sine */
    for (int i = 0; i < N; i++) {
        float s2;
        if (w2 == 3) {
            z += (noise_() - z) * nk;
            s2 = clampf(z * ngain, -.5f, .5f);
        } else s2 = wave_(w2, p2, width, dt2, inv2);
        float s1 = wave_(w1, p1, width, dt1, inv1);
        x[i] = s1 * g1 + (ring ? s1 * s2 * rg : s2) * g2;
        p2 += i2;
        uint32_t step = i1;
        if (dev > 0.0f) {
            float d = inc1 + dev * s2;
            d -= (float)ifloor(d + .5f);
            step = phase_(clampf(d, -.499f, .499f));
        }
        uint32_t was = p1;
        p1 += step;
        if (sync && p1 < was && (int32_t)step > 0)      /* osc 1 starts osc 2 again */
            p2 = (uint32_t)(int32_t)(clampf(phase_f(p1) * ratio, 0.0f, .999f) * 2147483648.0f) << 1;
    }
    v->p1 = p1;
    v->p2 = p2;
    v->noise_z = z;

    /* filter */
    int fvel = mn_patch[N_FVEL];
    float famt = par(N_FENVAMT, m) * (fvel ? (float)v->vel * (1.0f / 127.0f) : 1.0f);
    static const float kbd[4] = { 0.0f, .354f, .667f, 1.0f };
    float cutoff = clampf(par(N_CUTOFF, m), 0.0f, 127.0f) + sweep(famt, fenv) + kbd[mn_patch[N_FKBD] & 3] * (v->pitch + common - FKBD_KEY);
    if (l1dest == 1) cutoff += l1;
    if (l2mode == 7) cutoff += cube(l2amt) * lfo.v2;
    if (wheeldest == 0) cutoff += wheel * .81f;
    filter(v, mn_patch[N_FTYPE], cutoff, par(N_RESO, m), x);

    if (mn_patch[N_FLAGS] & MN_DIST) {
        /* a little gain, then the top is cut off while the bottom passes; the offset this leaves is taken out */
        float dc = v->dc;
        for (int i = 0; i < N; i++) {
            float y = clampf(x[i] * 1.3f, -1.4f, .55f);
            dc += (y - dc) * .004f;
            x[i] = y - dc;
        }
        v->dc = dc;
    }

    /* amplifier */
    float gain = par(N_GAIN, m) * (1.0f / 127.0f);
    float amp = aenv * gain * gain;
    if (l2mode == 3) amp *= 1.0f - l2amt * (1.0f / 127.0f) * (.5f - .5f * lfo.v2);
    float gl = side > 0.0f ? 0.0f : amp, gr = side < 0.0f ? 0.0f : amp;
    float cl = v->gl, cr = v->gr, dl = (gl - cl) * (1.0f / N), dr = (gr - cr) * (1.0f / N);
    for (int i = 0; i < N; i++) {
        cl += dl;
        cr += dr;
        outl[i] += x[i] * cl;
        outr[i] += x[i] * cr;
    }
    v->gl = gl;
    v->gr = gr;
    if (v->aenv.stage == E_OFF) v->on = 0;
}

/* ---------- voices and notes ---------- */
static int limit(void)
{
    int l = mn_voice_limit, v = mn_voices;
    return l < v ? l : v;
}

static struct voice *new_voice(void)
{
    int n = 0, lim = limit();
    struct voice *free = 0, *best = 0;
    float score = 1e30f;
    for (int i = 0; i < MN_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on) { if (!free) free = v; continue; }
        n++;
        /* released voices first, the quietest of them; then the oldest */
        float s = v->aenv.stage == E_RELEASE ? v->aenv.out : 10.0f + (float)v->age * 1e-6f;
        if (s < score) { score = s; best = v; }
    }
    if (free && n < lim) return free;
    return best ? best : free ? free : &voices[0];
}

static void set_glide(struct voice *v, int key, int slide)
{
    v->key = (uint8_t)key;
    v->glide = (float)key;
    float ms = table(t_porta, (float)mn_patch[N_PORTA]);
    if (!slide || ms < 1.0f) v->pitch = v->glide;
    else v->step = (v->glide - v->pitch) * (BLOCK_S * 1000.0f) / ms;
}

static void envs_start(struct voice *v)
{
    env_start(&v->aenv);
    env_start(&v->fenv);
    env_start(&v->menv);
}

static void release_voice(struct voice *v)
{
    v->held = v->sustained = 0;
    env_release(&v->aenv);
    env_release(&v->fenv);
}

static void play(int key, int vel, float from)
{
    int nuni = !mn_patch[N_UNISON] ? 1 : mn_patch[N_VOICEMODE] == M_POLY ? 2 : 4;
    if (nuni > limit()) nuni = limit() >= 2 ? 2 : 1;
    for (int u = 0; u < nuni; u++) {
        struct voice *v = new_voice();
        if (!v->on) {
            v->aenv.out = v->fenv.out = v->menv.out = 0.0f;
            v->f1.s1 = v->f1.s2 = v->f2.s1 = v->f2.s2 = 0.0f;
            v->gl = v->gr = v->noise_z = v->dc = 0.0f;
        }
        noise_();
        v->p1 = rng;
        noise_();
        v->p2 = rng;
        v->on = v->held = 1;
        v->sustained = 0;
        v->vel = (uint8_t)vel;
        v->uni = (uint8_t)u;
        v->nuni = (uint8_t)nuni;
        v->age = ++note_count;
        v->pitch = from >= 0.0f ? from : (float)key;
        set_glide(v, key, from >= 0.0f);
        envs_start(v);
    }
}

static int held_at(int key)
{
    for (int i = 0; i < nheld; i++)
        if (held[i] == key) return i;
    return -1;
}

static void held_del(int key)
{
    int n = 0;
    for (int i = 0; i < nheld; i++)
        if (held[i] != key) { held[n] = held[i]; held_vel[n++] = held_vel[i]; }
    nheld = n;
}

static void sound_on(int key, int vel)
{
    int mode = mn_patch[N_VOICEMODE];
    int legato = 0;
    for (int i = 0; i < MN_MAX_VOICES; i++)
        if (voices[i].on && voices[i].held) legato = 1;
    /* "auto" portamento only slides between notes played legato */
    float from = last_pitch >= 0.0f && (!mn_patch[N_AUTO] || legato) ? last_pitch : -1.0f;
    last_pitch = (float)key;
    if (mode != M_POLY) {
        int found = 0;
        for (int i = 0; i < MN_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (!v->on || !v->held) continue;
            found = 1;
            set_glide(v, key, from >= 0.0f);
            v->vel = (uint8_t)vel;
            if (mode == M_MONO) envs_start(v);
        }
        if (found) return;
        for (int i = 0; i < MN_MAX_VOICES; i++)
            if (voices[i].on) release_voice(&voices[i]);
    } else {
        for (int i = 0; i < MN_MAX_VOICES; i++)             /* the same key again: let the old one go */
            if (voices[i].on && voices[i].key == key && (voices[i].held || voices[i].sustained))
                release_voice(&voices[i]);
    }
    play(key, vel, from);
}

static void sound_off(int key)
{
    if (mn_patch[N_VOICEMODE] != M_POLY && nheld) {         /* back to the key still held */
        int back = held[nheld - 1];
        int moved = 0;
        for (int i = 0; i < MN_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (!v->on || !v->held || v->key != key) continue;
            set_glide(v, back, 1);
            if (mn_patch[N_VOICEMODE] == M_MONO) envs_start(v);
            moved = 1;
        }
        if (moved) last_pitch = (float)back;
        return;
    }
    for (int i = 0; i < MN_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on || !v->held || v->key != key) continue;
        v->held = 0;
        if (ctl.sustain) v->sustained = 1;
        else release_voice(v);
    }
}

/* ---------- arpeggiator: an LFO 2 mode, stepping at the LFO's rate ---------- */
/* from: the held key of the last step, -1 at the start; the walk goes on from there however the keys change */
static struct { int from, octave, down, playing; float wait; } arp = { -1, 0, 0, -1, 0 };
static uint8_t latched[32], latched_vel[32];    /* the keys it plays: those held, or the last chord with hold */
static int nlatched;

static int arp_on(void)
{
    int m = mn_patch[N_L2MODE];
    return (m <= 2 || m == 5) && mn_patch[N_L2AMT];     /* with no range the keys play as they are */
}

static void arp_silence(void)
{
    if (arp.playing < 0) return;
    int key = arp.playing;
    arp.playing = -1;
    for (int i = 0; i < MN_MAX_VOICES; i++)
        if (voices[i].on && voices[i].held && voices[i].key == key) release_voice(&voices[i]);
}

/* the nearest of the keys above (dir 1) or below (dir -1) key, or -1 */
static int arp_near(int key, int dir)
{
    int best = -1;
    for (int i = 0; i < nlatched; i++) {
        int k = latched[i];
        if ((k - key) * dir > 0 && (best < 0 || (best - k) * dir > 0)) best = k;
    }
    return best;
}

/* one step: through the keys, then the same an octave on */
static void arp_walk(int dir, int octaves)
{
    int k = arp_near(arp.from, dir);
    if (k < 0) {
        k = arp_near(dir > 0 ? -1 : 128, dir);
        arp.octave += dir;
        if (arp.octave >= octaves) arp.octave = 0;
        else if (arp.octave < 0) arp.octave = octaves - 1;
    }
    arp.from = k;
}

static void arp_block(void)
{
    if (!mn_hold) {
        nlatched = nheld;
        for (int i = 0; i < nheld; i++) { latched[i] = held[i]; latched_vel[i] = held_vel[i]; }
    } else if (nheld) {
        for (int i = 0; i < nheld; i++) { latched[i] = held[i]; latched_vel[i] = held_vel[i]; }
        nlatched = nheld;
    }
    if (!nlatched) {
        arp_silence();
        arp.from = -1;
        arp.wait = .002f;                /* a chord arrives first */
        return;
    }
    arp.wait -= BLOCK_S;
    if (arp.wait > 0.0f) return;
    arp.wait += 1.0f / lfo_hz((float)mn_patch[N_L2RATE]);

    int mode = mn_patch[N_L2MODE];
    int octaves = clampi(1 + (int)mn_patch[N_L2AMT] / 32, 1, 4);
    if (arp.from < 0) {                                 /* the first step: the lowest key, going down the highest */
        arp.octave = arp.down = 0;
        arp.from = mode == 0 ? arp_near(128, -1) : arp_near(-1, 1);
    } else if (mode == 5) {                             /* random */
        noise_();
        arp.from = latched[rng % (uint32_t)nlatched];
        noise_();
        arp.octave = (int)(rng % (uint32_t)octaves);
    } else {
        if (mode == 2) {                                /* up and down: turn round at either end */
            if (!arp.down && arp.octave >= octaves - 1 && arp_near(arp.from, 1) < 0) arp.down = 1;
            else if (arp.down && arp.octave <= 0 && arp_near(arp.from, -1) < 0) arp.down = 0;
        }
        arp_walk(mode == 0 || (mode == 2 && arp.down) ? -1 : 1, octaves);
    }
    int key = arp.from + 12 * arp.octave;
    while (key > 127) key -= 12;
    int vel = 100;
    for (int i = 0; i < nlatched; i++)
        if (latched[i] == arp.from) vel = latched_vel[i];
    /* mono and legato move the one voice along, so its envelopes go on from where they are; poly takes a new one */
    int moved = 0;
    if (mn_patch[N_VOICEMODE] != M_POLY && arp.playing >= 0)
        for (int i = 0; i < MN_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (!v->on || !v->held || v->key != arp.playing) continue;
            set_glide(v, key, 0);
            v->vel = (uint8_t)vel;
            envs_start(v);
            moved = 1;
        }
    if (!moved) arp_silence();
    arp.playing = key;
    if (!moved) play(key, vel, -1.0f);
}

static void note_on(int key, int vel)
{
    if (!mn_ready) return;
    held_del(key);
    if (nheld < (int)sizeof held) { held[nheld] = (uint8_t)key; held_vel[nheld++] = (uint8_t)vel; }
    if (!arp_on()) sound_on(key, vel);
}

static void note_off(int key)
{
    if (held_at(key) < 0) return;
    held_del(key);
    if (!arp_on()) sound_off(key);
}

static void all_off(int cut)
{
    nheld = nlatched = 0;
    arp.playing = arp.from = -1;
    for (int i = 0; i < MN_MAX_VOICES; i++) {
        if (!voices[i].on) continue;
        release_voice(&voices[i]);
        if (cut) voices[i].on = 0;
    }
}

/* ---------- MIDI ---------- */
/* the Nord Lead's controllers: number, byte of the sound */
static const uint8_t cc_map[][2] = {
    {5, N_PORTA}, {7, N_GAIN}, {8, N_MIX}, {15, N_VOICEMODE}, {16, N_UNISON}, {17, N_OCTAVE}, {18, N_WHEELDEST},
    {19, N_L1RATE}, {20, N_L1WAVE}, {21, N_L1DEST}, {22, N_L1AMT}, {23, N_L2RATE}, {24, N_L2MODE}, {25, N_L2AMT},
    {26, N_MATK}, {27, N_MDEC}, {28, N_MDEST}, {29, N_MAMT}, {30, N_O1WAVE}, {31, N_O2WAVE}, {33, N_O2FINE},
    {34, N_O2KBD}, {36, N_ADEC}, {37, N_ASUS}, {38, N_FATK}, {39, N_FDEC}, {40, N_FSUS}, {41, N_FREL}, {42, N_RESO},
    {43, N_FENVAMT}, {44, N_FTYPE}, {45, N_FVEL}, {46, N_FKBD}, {65, N_AUTO}, {70, N_FM}, {72, N_AREL}, {73, N_AATK},
    {74, N_CUTOFF}, {78, N_O2SEMI}, {79, N_PW},
};

static struct va_nrpn nrpn;

/* the effects block: CC 91 / 93 (sends) and its NRPNs. CC 36 / 37 / 39 are the Nord's own (envelopes), not C1-C3 */
static int fx_control(int cc, int value)
{
    if (cc == 91 || cc == 93) {
        mn_set(P_FX + (cc == 91 ? VA_FXP_RVSEND : VA_FXP_CHSEND), value);
        return 1;
    }
    for (int p = P_FX; p < NPARAM; p++)
        if (mn_params[p].cc == cc) { mn_set(p, va_param_scale(&mn_params[p], value)); return 1; }
    return 0;
}

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) { fx_control(id, value); return; }
    if (cc == 91 || cc == 93) { fx_control(cc, value); return; }
    switch (cc) {
    case 1: ctl.wheel = (float)value * (1.0f / 127.0f); return;
    case 28: if (value > 2) return; break;      /* the original takes 0..2 only */
    case 0: ctl.msb = (uint8_t)value; return;            /* 100..109: our user banks (patch.c) */
    case 32: ctl.bank = (uint8_t)value; return;
    case 35: mn_patch_byte(N_FLAGS, (mn_patch[N_FLAGS] & ~(MN_SYNC | MN_RING)) | (value & 3)); return;
    case 80: mn_patch_byte(N_FLAGS, (mn_patch[N_FLAGS] & ~MN_DIST) | (value ? MN_DIST : 0)); return;
    case 64:
        ctl.sustain = value >= 64;
        if (!ctl.sustain)
            for (int i = 0; i < MN_MAX_VOICES; i++)
                if (voices[i].on && voices[i].sustained) release_voice(&voices[i]);
        return;
    case 120: all_off(1); return;
    case 121: ctl.bend = ctl.wheel = 0.0f; ctl.sustain = 0; return;
    case 123: all_off(0); return;
    }
    for (unsigned i = 0; i < sizeof cc_map / sizeof cc_map[0]; i++)
        if (cc_map[i][0] == cc) { mn_patch_byte(cc_map[i][1], value); return; }
}

/* the Nord Lead's SysEx: F0 33 dev 04 type spec, the sound as nibbles (low first), F7.
 * Type 0 is the edit buffer, 1..4 a bank slot: both are played, neither is stored. */
static void sysex(const uint8_t *d, uint32_t len)
{
    if (len < 7 + 2 * MN_PATCH || d[1] != 0x33 || d[3] != 0x04 || d[4] > 4) return;
    uint8_t p[MN_PATCH];
    for (int i = 0; i < MN_PATCH; i++) p[i] = (uint8_t)((d[6 + 2 * i] & 15) | (d[7 + 2 * i] & 15) << 4);
    all_off(0);
    mn_receive(p);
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
    if (mn_channel && (st & 15) != mn_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { note_on(m[1], m[2]); return; }
        /* fall through */
    case 0x80: note_off(m[1]); return;
    case 0xB0: control(m[1], m[2]); return;
    case 0xC0:
        if (ctl.msb >= VA_USER_BANK_CC) { va_patch_program(ctl.msb, m[1]); va_service_wake = 1; return; }
        if (m[1] >= MN_PER_BANK) return;
        all_off(0);
        mn_select((ctl.bank < mn_npatches / MN_PER_BANK ? ctl.bank : 0) * MN_PER_BANK + m[1]);
        return;
    case 0xE0: ctl.bend = (float)((m[1] | m[2] << 7) - 8192) * (1.0f / 8192.0f); return;
    }
}

/* ---------- render ---------- */
static uint32_t peak_ticks, peak_ms;
static uint8_t previewing;

/* a first-order high shelf: x + (gain - 1) * the part above the corner */
static void shelf(float *x, float *z)
{
    const float root = 1.153f, gain = 1.33f;
    float g = tan_(3.14159265f / SR * 4500.0f * root);
    float a = g / (1.0f + g), s = *z;
    for (int i = 0; i < N; i++) {
        float v = (x[i] - s) * a, lp = v + s;
        s = lp + v;
        x[i] += (gain - 1.0f) * (x[i] - lp);
    }
    *z = s;
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    if (!mn_ready) return;
    if (mn_panic) { mn_panic = 0; all_off(1); }
    if (mn_preview != previewing) {
        previewing = mn_preview;
        if (previewing) note_on(60, 100); else note_off(60);
    }
    static uint8_t arp_was;
    if (arp_on() != arp_was) {          /* switched on or off: sounding keys would hang */
        arp_was = (uint8_t)arp_on();
        all_off(0);
    }
    lfo_block();
    if (arp_was) arp_block();

    static float l[N], r[N];
    for (int i = 0; i < N; i++) l[i] = r[i] = 0.0f;
    int active = 0;
    for (int i = 0; i < MN_MAX_VOICES; i++)
        if (voices[i].on) {
            active++;
            voice_block(&voices[i], l, r);
        }
    mn_active = (uint8_t)active;

    static uint32_t tail;
    if (active) tail = 64;
    if (tail) {
        tail--;
        /* the VariOS's output path loses about 2 dB at the top (measured in Vemu) */
        static float air[2];
        shelf(l, &air[0]);
        shelf(r, &air[1]);
        float gain = OUT_LEVEL * (float)mn_value[P_VOLUME] * (1.0f / 100.0f);
        const float reverb = (float)mn_value[P_RVSEND] * (1.0f / 127.0f);
        const float chorus = mn_value[P_CHTYPE] >= 2 ? (float)mn_value[P_CHSEND] * (1.0f / 127.0f) : 0.0f;
        const int out = mn_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;   /* into the multi-effect once it runs */
        for (int i = 0; i < N; i++) {
            float ol = clampf(l[i] * gain, -VA_LEVEL_MAX, VA_LEVEL_MAX), or_ = clampf(r[i] * gain, -VA_LEVEL_MAX, VA_LEVEL_MAX);
            float mono = (ol + or_) * 0.5f;
            bus[i][out] += ol;
            bus[i][out + 1] += or_;
            bus[i][VA_SEND_REVERB] += mono * reverb;
            bus[i][VA_SEND_CHORUS] += mono * chorus;
        }
    }

    /* voices the CPU can carry: down when a block takes too long, up again slowly */
    uint32_t t = va_ticks_since(t0);
    if (t > peak_ticks) peak_ticks = t;
    if (t > VA_BLOCK_TICKS * 85u / 100u && active > 1) {
        mn_voice_limit = (uint8_t)(active - 1);
        struct voice *q = 0;
        for (int i = 0; i < MN_MAX_VOICES; i++) {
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
        mn_cpu = peak_ticks * 100u / VA_BLOCK_TICKS;
        if (mn_cpu < 60 && mn_voice_limit < mn_voices) mn_voice_limit++;
        if (mn_voice_limit > mn_voices) mn_voice_limit = mn_voices;
        peak_ticks = 0;
    }
}

void instrument_init(void)
{
    mn_voice_limit = mn_voices = MN_DEF_VOICES;
    lfo.next = noise_();
    mn_panel_init();
}
