/* MOD-CZ: polyphonic Minimoog-style voice with Casio CZ phase-distortion oscillators, ported from the
 * VCV Rack module "Model X" (Mockba Modular). The phase-distortion amount (CZ "DCW") follows the filter
 * cutoff and filter contour, unless "Split" gives it its own knob and contour amount.
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument:
 * every bus slot is overwritten and all channel messages are consumed. */
#include "nrpn.h"
#include "patch.h"
#include "varios.h"
#include "modcz.h"
#include "fx.h"
#ifdef MOD_MOOG                          /* ../modmoog: the same engine with Minimoog oscillators (maug.h) */
#include "cz.h"                         /* mx_min */
#include "maug.h"
#elif defined(MOD_WAVE)                  /* ../modwave: the same engine playing .wav files (wosc.h) */
#include "cz.h"                         /* mx_min */
#include "waves.h"
#else
#define MX_CZ                           /* MOD-CZ itself: phase distortion */
#include "cz.h"
#endif

#define N            VA_BLOCK_FRAMES
#define FS           VA_SAMPLE_RATE
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         2.0f                /* voice sum -> clipper; default volume gives about 0.25 per voice */
/* our share of one block before voices are cut. Measured on hardware: no audio overruns up to 90 % */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define C4_INC       (261.6256f / VA_SAMPLE_RATE)
#define PREVIEW_VEL  100
#define LOAD_BLOCKS  689                /* the CPU display covers about half a second */
/* samples per update of pitch, shape and filter cutoff while the modulation sources are slow (LFO, filter
 * contour); between updates they are ramped. Noise and oscillator 3 as sources: every sample. A power of two
 * dividing N. */
#ifdef MX_TEST_FULL_RATE                /* PC tests: everything every sample, as Model X does */
#define STEP_SLOW    1
#else
#define STEP_SLOW    8
#endif
#define MM_STEP      8                  /* samples per update of the modulation matrix, ramped in between */
#define DC_POLE      0.9993f             /* output DC blocker, about 5 Hz: several CZ waves are asymmetric */

void mx_panel_init(void);

/* ---------- math ---------- */

typedef union { float f; uint32_t u; } fbits;

/* 2^x, relative error < 2e-6, x clamped to +-60 */
static inline float fexp2(float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 60.0f) x = 60.0f;
#ifdef MX_TEST_EXACT_EXP2               /* test/dsptest.c: rounding here would show as phase drift */
    return __builtin_exp2f(x);
#endif
    int i = (int)(x + 64.0f) - 64;
    float f = x - (float)i;
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    fbits b;
    b.u = (uint32_t)(i + 127) << 23;
    return p * b.f;
}

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float mx_clamp_pos(float x) { return x < 0.0f ? 0.0f : x; }

static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}

#ifdef MOD_WAVE
#include "wosc.h"
#endif

static float log_pot(float x) { return x / (1.0f + (1.0f - x) * 6.0f); }

/* ---------- parameters ---------- */

/* envelope: out = base + out * coef (exponential with target ratios, Model X _ADSR) */
#define TR_A   0.3f
#define TR_DR  0.0001f
#define LN_A   1.4663371f               /* ln((1 + TR_A) / TR_A) */
#define LN_DR  9.2104404f               /* ln((1 + TR_DR) / TR_DR) */

struct envp { float a_coef, a_base, d_coef, d_base, r_coef, r_base, s; };

static struct {
    float cutoff, emph, contour;
    int split;                          /* wave shape has its own knob and contour amount */
    float shape, shape_contour;
    int wave[3];
    float oct[3];                       /* range + tune, octaves */
    float level[3], noise;
    int white, o3kbd;
    float spread;
    int fmode;
    float kbdtr, fmod;
    struct envp f, l;
    float vel_l, vel_f;
    float mix, depth, oscmod;
    int modl, modr, lfo_sqr;
    float lfo_inc, glide, tune, volume, reverb, chorus;
    int chorus_type;                    /* stored value: 0 keep, 1 off, 2.. */
    int mfx;                            /* a multi-effect is chosen */
    int vmode, unison;                  /* VM_*, voices stacked per note in the mono modes */
    float udetune;                      /* octaves, the outermost unison voices either side */
    struct envp x[3];                   /* matrix envelopes A, B, C */
    float board;                        /* how far apart the voice boards are, 0..1 */
#ifdef MOD_MOOG
    float feedback, pw_off;             /* output back into the mixer; offset of the three pulse widths */
#elif defined(MOD_WAVE)
    float start[3];                     /* where a sample starts, 0..1 of its length */
#endif
    struct {
        int n;                          /* slots in use */
        struct { uint8_t src, dst; float amt; } slot[NSLOTS];
        unsigned src, dst;              /* bit masks of the sources and destinations in use */
    } mm;
} P;

/* exp(-y) for y >= 0; a series for small y, where float resolution next to 1 matters */
static float exp_neg(float y)
{
    if (y < 0.1f) return 1.0f - y * (1.0f - y * 0.5f * (1.0f - y * 0.33333333f * (1.0f - y * 0.25f)));
    return fexp2(-y * 1.4426950f);
}

static float env_coef(float knob, float ln)
{
    float samples = log_pot(knob) * 15.0f * FS;
    return samples <= 0.0f ? 0.0f : exp_neg(ln / samples);
}

static void env_params(struct envp *e, int a, int d, int s, int release)
{
    const float u = 1.0f / 127;
    e->s = log_pot(mx_value[s] * u);
    e->a_coef = env_coef(mx_value[a] * u, LN_A);
    e->a_base = (1.0f + TR_A) * (1.0f - e->a_coef);
    e->d_coef = env_coef(mx_value[d] * u, LN_DR);
    e->d_base = (e->s - TR_DR) * (1.0f - e->d_coef);
    e->r_coef = release ? e->d_coef : 0.0f;             /* release = decay, or instant */
    e->r_base = -TR_DR * (1.0f - e->r_coef);
}

static void voice_mode_changed(void);

/* the slots that do something; pitch amounts are in octaves, finer near the centre */
static void matrix_params(void)
{
    P.mm.n = 0;
    P.mm.src = P.mm.dst = 0;
    for (int i = 0; i < NSLOTS; i++) {
        int src = mx_value[P_SLOT1 + 3 * i], dst = mx_value[P_SLOT1 + 3 * i + 1];
        float a = clampf((mx_value[P_SLOT1 + 3 * i + 2] - 64) * (1.0f / 63), -1.0f, 1.0f);
        if (src == S_OFF || a == 0.0f) continue;
        if (dst >= D_PIT1 && dst <= D_PIT3) a = a * __builtin_fabsf(a) * 2.0f;
        P.mm.slot[P.mm.n].src = (uint8_t)src;
        P.mm.slot[P.mm.n].dst = (uint8_t)dst;
        P.mm.slot[P.mm.n].amt = a;
        P.mm.n++;
        P.mm.src |= 1u << src;
        P.mm.dst |= 1u << dst;
    }
}

static void apply(int p)
{
    int v = mx_value[p];
    float u = v * (1.0f / 127);
    if (p == P_VMODE || p == P_UNI) {
        int mode = mx_value[P_VMODE], unison = mx_value[P_UNI] + 1;
        if (mode != P.vmode || unison != P.unison) { P.vmode = mode; P.unison = unison; voice_mode_changed(); }
        return;
    }
    if (p == P_UDET) { P.udetune = u * u * (50.0f / 1200); return; }
    if (p >= P_SLOT1 && p < P_SLOT1 + 3 * NSLOTS) { matrix_params(); return; }
    if (p >= P_EA_A && p < P_SLOT1) {
        int k = (p - P_EA_A) / 3, base = P_EA_A + 3 * k;
        env_params(&P.x[k], base, base + 1, base + 2, 1);
        return;
    }
    switch (p) {
    case P_CUTOFF:  P.cutoff = log_pot(u); break;
    case P_EMPH:    P.emph = log_pot(u); break;
    case P_CONTOUR: P.contour = log_pot(u); break;
#ifdef MOD_MOOG
    case P_SHAPE:   P.feedback = log_pot(u); break;
    case P_SCONT:   P.pw_off = clampf((v - 64) * (1.0f / 63), -1.0f, 1.0f) * 0.4f; break;
#elif defined(MOD_WAVE)
    case P_SPLIT:   P.start[0] = u; break;
    case P_SHAPE:   P.start[1] = u; break;
    case P_SCONT:   P.start[2] = u; break;
#else
    case P_SPLIT:   P.split = v; break;
    case P_SHAPE:   P.shape = log_pot(u); break;
    case P_SCONT:   P.shape_contour = log_pot(u); break;
#endif
    case P_BOARD:   P.board = u; break;
    case P_W1:      P.wave[0] = v; break;
    case P_W2:      P.wave[1] = v; break;
    case P_W3:      P.wave[2] = v; break;
    case P_R1:      P.oct[0] = (float)(v - 3); break;
    case P_R2: case P_T2:
        P.oct[1] = (float)(mx_value[P_R2] - 3) + clampf((mx_value[P_T2] - 64) * (1.0f / 9), -7.0f, 7.0f) * (1.0f / 12);
        break;
    case P_R3: case P_T3:
        P.oct[2] = (float)(mx_value[P_R3] - 3) + clampf((mx_value[P_T3] - 64) * (1.0f / 9), -7.0f, 7.0f) * (1.0f / 12);
        break;
    case P_L1:      P.level[0] = log_pot(u); break;
    case P_L2:      P.level[1] = log_pot(u); break;
    case P_L3:      P.level[2] = log_pot(u); break;
    case P_NOISE:   P.noise = log_pot(u); break;
    case P_NTYPE:   P.white = v; break;
    case P_O3KBD:   P.o3kbd = v; break;
    case P_SPREAD:  P.spread = u * 10.0f; break;
    case P_FMODE:   P.fmode = v; break;
    case P_KBDTR:   P.kbdtr = (float)v * (1.0f / 45); break;
    case P_FMOD:    P.fmod = (float)v; break;
    case P_FA: case P_FD: case P_FS: case P_FDSW: env_params(&P.f, P_FA, P_FD, P_FS, mx_value[P_FDSW]); break;
    case P_LA: case P_LD: case P_LS: case P_LDSW: env_params(&P.l, P_LA, P_LD, P_LS, mx_value[P_LDSW]); break;
    case P_VELL:    P.vel_l = u; break;
    case P_VELF:    P.vel_f = u * 0.5f; break;
    case P_MIX:     P.mix = u; break;
    case P_DEPTH:   P.depth = u; break;
    case P_OSCMOD:  P.oscmod = (float)v; break;
    case P_MODL:    P.modl = v; break;
    case P_MODR:    P.modr = v; break;
    case P_LFOW:    P.lfo_sqr = v; break;
    case P_LFOR:    P.lfo_inc = clampf((0.05f + 199.95f * log_pot(u)) * (1.0f / FS), 1e-6f, 0.35f); break;
    case P_GLIDE:   P.glide = 1.0f / (1.0f + log_pot(u) * (FS - 1.0f)); break;
    case P_TUNE: {
        float d = clampf((v - 64) * (1.0f / 63), -1.0f, 1.0f);
        P.tune = d * (1.0f / 12) + d * d * d * (2.5f - 1.0f / 12);
        break;
    }
    case P_VOLUME:  P.volume = log_pot(u); break;
    case P_REVERB:  P.reverb = u * u; break;
    case P_CHTYPE:  P.chorus_type = v; break;
    case P_CHSEND:  P.chorus = u * u; break;
    case P_MFTYPE:  P.mfx = v != 0; break;
    }
}

static void apply_dirty(void)
{
    if (!mx_any) return;
    mx_any = 0;
    for (int p = 0; p < NPARAM; p++)
        if (mx_dirty[p]) { mx_dirty[p] = 0; apply(p); }
}

/* ---------- voices ---------- */

enum { E_IDLE, E_ATTACK, E_DECAY, E_SUSTAIN, E_RELEASE };

struct env { int state; float v; };

struct voice {
    int note, gate, held;               /* held = released while the sustain pedal is down */
    uint32_t age;
    float vel;
    float cv;                           /* gliding key voltage, octaves from C4 */
    float ph[3], det[3];
    float tol_cut, tol_f, tol_l;        /* voice board: cutoff and envelope time errors, -1..1 */
#ifdef MOD_MOOG
    struct maug mo[3];
    float fb_in, fb_out;                /* feedback path, AC coupled */
#elif defined(MOD_WAVE)
    struct mw_pos wp[3];
#endif
    float o3, fc_prev;                  /* previous sample: modulation feedback */
    struct ctl { float mult, shape, r1, k1, k2, cut; } ctl;     /* last control point under modulation */
    int ctl_valid;
    float s0, s1, s2, s3, d0;           /* ladder */
    struct env f, l, x[3];
    float mm_last[NDST];                /* matrix: last control point, valid for the bits in mm_valid */
    unsigned mm_valid;
    float upos;                         /* unison: place in the stack, -1..1; 0 when playing alone */
    float gain;                         /* unison: 1 / sqrt(voices) */
    uint32_t noise;
    int pink_frame;
    float pink[8], pink_sum;
};

static struct voice voices[MAX_VOICES];
static int voice_limit = DEF_VOICES, voice_setting = DEF_VOICES;
static uint32_t age_counter;
static float last_cv, bend, wheel, lfo_phase;
static float pressure, expression;          /* matrix sources, 0 until the controller moves */
static int sustain_pedal, preview_note = -1, last_note = 60;

/* CPU statistics (tools/vmon.py read modcz_ticks_peak 4 -w4 --map build/instrument.map) */
uint32_t modcz_ticks, modcz_ticks_peak, modcz_overloads;

static void env_release(struct env *e) { if (e->state != E_IDLE) e->state = E_RELEASE; }

/* one block of an envelope: a tight loop per segment instead of a state switch per sample */
static __attribute__((noinline)) void env_block(struct env *e, const struct envp *p, float *out)
{
    float v = e->v;
    int state = e->state, i = 0;
    while (i < N) {
        float coef, base, limit;
        switch (state) {
        case E_ATTACK:
            coef = p->a_coef; base = p->a_base;
            while (i < N) {
                v = base + v * coef;
                if (v >= 1.0f) { v = 1.0f; out[i++] = v; state = E_DECAY; break; }
                out[i++] = v;
            }
            break;
        case E_DECAY:
            coef = p->d_coef; base = p->d_base; limit = p->s;
            while (i < N) {
                v = base + v * coef;
                if (v <= limit) { v = limit; out[i++] = v; state = E_SUSTAIN; break; }
                out[i++] = v;
            }
            break;
        case E_RELEASE:
            coef = p->r_coef; base = p->r_base;
            while (i < N) {
                v = base + v * coef;
                if (v <= 0.0f) { v = 0.0f; out[i++] = v; state = E_IDLE; break; }
                out[i++] = v;
            }
            break;
        default:                        /* sustain follows the knob (Model X holds the old level); idle is 0 */
            v = state == E_SUSTAIN ? p->s : 0.0f;
            while (i < N) out[i++] = v;
            break;
        }
    }
    e->v = v;
    e->state = state;
}

static void voice_kill(struct voice *v)
{
    v->l.state = v->f.state = E_IDLE;
    v->l.v = v->f.v = 0.0f;
    for (int k = 0; k < 3; k++) { v->x[k].state = E_IDLE; v->x[k].v = 0.0f; }
    v->mm_valid = 0;
    v->s0 = v->s1 = v->s2 = v->s3 = v->d0 = 0.0f;
    v->o3 = v->fc_prev = 0.0f;
    v->ctl_valid = 0;
#ifdef MOD_MOOG
    for (int k = 0; k < 3; k++) maug_reset(&v->mo[k], v->ph[k]);
    v->fb_in = v->fb_out = 0.0f;
#elif defined(MOD_WAVE)
    for (int k = 0; k < 3; k++) { v->wp[k].at = 0; v->wp[k].frac = 0.0f; }
#endif
    v->gate = v->held = 0;
    v->note = -1;
}

/* mono modes: the keys held, newest last; the stack of voices plays the newest */
static uint8_t keys[128];
static int nkeys;
static const float unison_gain[8] = { 1.0f, 0.70710678f, 0.57735027f, 0.5f, 0.44721360f, 0.40824829f, 0.37796447f,
                                      0.35355339f };

static void key_remove(int note)
{
    int n = 0;
    for (int i = 0; i < nkeys; i++)
        if (keys[i] != note) keys[n++] = keys[i];
    nkeys = n;
}

#ifdef MOD_WAVE
/* Samples start again with the envelopes, at the Start knob. Matrix slots from velocity or the wheel into
 * "St1".."St3" move that point (read once, here). */
static void samples_start(struct voice *v)
{
    for (int j = 0; j < 3; j++) {
        const struct mw_wave *w = &mw_wave[P.wave[j]];
        float s = P.start[j];
        for (int n = 0; n < P.mm.n; n++) {
            if (P.mm.slot[n].dst != D_SHP1 + j) continue;
            if (P.mm.slot[n].src == S_VEL) s += P.mm.slot[n].amt * v->vel;
            else if (P.mm.slot[n].src == S_WHEEL) s += P.mm.slot[n].amt * wheel;
            else if (P.mm.slot[n].src == S_AFTER) s += P.mm.slot[n].amt * pressure;
            else if (P.mm.slot[n].src == S_EXPR) s += P.mm.slot[n].amt * expression;
            else if (P.mm.slot[n].src == S_KEY) s += P.mm.slot[n].amt * (v->note - 60) * (1.0f / 60);
        }
        v->wp[j].at = mw_ready && w->kind > MW_CYCLE ? (uint32_t)(clampf(s, 0.0f, 0.999f) * (float)w->len) : 0;
        v->wp[j].frac = 0.0f;
    }
}
#endif

static void voice_start(struct voice *v, int note, int vel, int trigger)
{
    float target = (float)(note - 60) * (1.0f / 12);
    if (v->l.state == E_IDLE) {
        voice_kill(v);                                  /* clean filter and envelopes */
        v->cv = P.glide < 1.0f ? last_cv : target;
        trigger = 1;
    }
    v->note = note;
    v->gate = 1;
    v->held = 0;
    v->age = ++age_counter;
    if (trigger) {
        v->vel = vel * (1.0f / 127);
        v->f.state = v->l.state = E_ATTACK;
        for (int i = 0; i < 3; i++) v->x[i].state = E_ATTACK;
#ifdef MOD_WAVE
        samples_start(v);
#endif
    }
}

/* Mono: every change of note starts the envelopes again. Legato: only when no key was down. */
static void mono_play(int note, int vel, int trigger)
{
    int n = P.unison < voice_limit ? P.unison : voice_limit;
    for (int i = 0; i < n; i++) {
        struct voice *v = &voices[i];
        v->upos = n > 1 ? (float)(2 * i) / (float)(n - 1) - 1.0f : 0.0f;
        v->gain = unison_gain[n - 1];
        voice_start(v, note, vel, trigger);
    }
    last_cv = (float)(note - 60) * (1.0f / 12);
}

static void note_on(int note, int vel)
{
    struct voice *v = 0;
    int i;
    if (P.vmode != VM_POLY) {
        key_remove(note);
        int first = nkeys == 0;
        keys[nkeys++] = (uint8_t)note;
        mono_play(note, vel, P.vmode == VM_MONO || first);
        return;
    }
    for (i = 0; i < voice_limit; i++)                   /* same note still sounding: retrigger it */
        if (voices[i].note == note && voices[i].l.state != E_IDLE) { v = &voices[i]; break; }
    if (!v)
        for (i = 0; i < voice_limit; i++)
            if (voices[i].l.state == E_IDLE) { v = &voices[i]; break; }
    if (!v) {                                           /* steal: oldest released voice, else oldest */
        struct voice *rel = 0, *old = 0;
        for (i = 0; i < voice_limit; i++) {
            struct voice *c = &voices[i];
            if (!c->gate && !c->held && (!rel || c->age < rel->age)) rel = c;
            if (!old || c->age < old->age) old = c;
        }
        v = rel ? rel : old;
    }
    v->upos = 0.0f;
    v->gain = 1.0f;
    voice_start(v, note, vel, 1);
    last_cv = (float)(note - 60) * (1.0f / 12);
}

static void release(struct voice *v)
{
    v->gate = v->held = 0;
    env_release(&v->f);
    env_release(&v->l);
    for (int k = 0; k < 3; k++) env_release(&v->x[k]);
}

static void note_off(int note)
{
    if (P.vmode != VM_POLY) {
        if (!nkeys) return;
        int sounding = keys[nkeys - 1] == note;
        key_remove(note);
        if (nkeys) {                                    /* back to the newest key still down */
            if (sounding) mono_play(keys[nkeys - 1], (int)(voices[0].vel * 127.0f + 0.5f), P.vmode == VM_MONO);
            return;
        }
    }
    for (int i = 0; i < MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (v->note != note || !v->gate) continue;
        if (sustain_pedal) { v->gate = 0; v->held = 1; }
        else release(v);
    }
}

static void pedal(int down)
{
    sustain_pedal = down;
    if (down) return;
    for (int i = 0; i < MAX_VOICES; i++)
        if (voices[i].held) release(&voices[i]);
}

static void all_off(int hard)
{
    sustain_pedal = 0;
    nkeys = 0;
    for (int i = 0; i < MAX_VOICES; i++) {
        if (hard) voice_kill(&voices[i]);
        else release(&voices[i]);
    }
}

static void voice_mode_changed(void) { all_off(0); }

static struct va_nrpn nrpn;
static uint8_t bank_msb;                /* CC 0: 0 factory, 1 user patches */

static void control(int cc, int v)
{
    int id = va_nrpn(&nrpn, cc, v);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&mx_value[P_FX], cc, &v);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { mx_set(P_FX + fx, v); return; }
    if (cc == 1) wheel = v * (1.0f / 127);      /* matrix source; CC 1 also sets the Model X mod depth below */
    if (cc == 11) { expression = v * (1.0f / 127); return; }
    switch (cc) {
    case 0:   bank_msb = (uint8_t)v; return;
    case 64:  pedal(v >= 64); return;
    case 120: all_off(1); return;
    case 121: bend = 0.0f; wheel = pressure = expression = 0.0f; pedal(0); return;
    case 123: all_off(0); return;
    }
    for (int p = 0; p < NPARAM; p++)
        if (mx_params[p].cc == cc) { mx_set(p, va_param_scale(&mx_params[p], v)); return; }
}

/* ---------- audio ---------- */

/* per-block scratch, one voice at a time (static: keeps the TGEN stack small) */
static struct {
    float fc[N], loud[N];               /* envelopes */
    float noise[N];
    struct warp { float shape[N], r1[N], k1[N], k2[N]; } w[4];  /* shared, then one per oscillator (matrix) */
    float m[NDST][N];                   /* matrix: offsets; pitch: factors; level, emphasis: final values */
    float ex[3][N];                     /* matrix envelopes */
    float pm[N], tmp[N];
    float mult[N];                      /* 2^(keyboard + modulation), only while the pitch moves */
    float cut[N], mix[N];
} B;
static float lfo_buf[N];
static float dc_in, dc_out;

static __attribute__((noinline)) void noise_block(struct voice *v)
{
    uint32_t r = v->noise;
    if (P.white) {                      /* sum of 4 uniforms, RMS 0.5 as Model X's normal() / 2 */
        for (int i = 0; i < N; i++) {
            float sum = 0.0f;
            for (int j = 0; j < 4; j++) { r = r * 1664525u + 1013904223u; sum += (float)(int32_t)r; }
            B.noise[i] = sum * (0.866f / 4294967296.0f);
        }
    } else {                            /* 8-row Voss-McCartney pink noise */
        int frame = v->pink_frame;
        float sum = v->pink_sum;
        for (int i = 0; i < N; i++) {
            int last = frame;
            frame = (frame + 1) & 255;
            unsigned diff = (unsigned)(last ^ frame) & 255u;   /* 8 rows; the first frame follows -1 */
            for (float *row = v->pink; diff; row++, diff >>= 1) {
                r = r * 1664525u + 1013904223u;
                float n = (float)(int32_t)r * (1.0f / 4294967296.0f);
                sum += n - *row;
                *row = n;
            }
            B.noise[i] = sum * 0.125f;
        }
        /* recompute the running sum now and then so rounding errors cannot pile up */
        if (!(frame & 224)) {
            sum = 0.0f;
            for (int j = 0; j < 8; j++) sum += v->pink[j];
        }
        v->pink_frame = frame;
        v->pink_sum = sum;
    }
    v->noise = r;
}

#ifdef MOD_MOOG
/* Oscillator loops, specialised per wave and for a constant or moving pitch (mult: per-sample factors of a
 * moving one) and pulse width (pwm: offsets from the matrix). Add into out and return the last raw output. */
static inline __attribute__((always_inline)) float osc_loop(int wave, int moving, struct maug *m, float *phase,
                                                           float inc, float level, float pw, const float *pwm,
                                                           const float *mult, float *out)
{
    float ph = *phase, y = 0.0f;
    for (int i = 0; i < N; i++) {
        float step = moving ? clampf(inc * mult[i], 1e-6f, 0.35f) : inc;
        float width = pwm ? clampf(pw + pwm[i] * 0.5f, 0.02f, 0.98f) : pw;
        y = maug_sample(m, wave, &ph, step, width);
        out[i] += level * y;
    }
    *phase = ph;
    return y;
}

/* the pulse width of a wave with the knob's offset */
static float pulse_width(int wave)
{
    float pw = wave == MW_WIDE ? 0.29f : wave == MW_NARROW ? 0.17f : wave == MW_SQUARE ? 0.48f : 0.5f;
    return clampf(pw + P.pw_off, 0.02f, 0.98f);
}

static __attribute__((noinline)) float osc_add(int wave, int moving, struct maug *m, float *phase, float inc,
                                               float level, const float *pwm, const float *mult, float *out)
{
    float pw = pulse_width(wave);
#define OSC(w, mv, p) osc_loop(w, mv, m, phase, inc, level, pw, p, mult, out)
#define WAVE(w) case w: return moving ? OSC(w, 1, 0) : OSC(w, 0, 0)
    if (!moving) inc = clampf(inc, 1e-6f, 0.35f);
    if (pwm && wave >= MW_SQUARE && wave <= MW_NARROW)          /* one general loop for PWM */
        return osc_loop(wave, moving, m, phase, inc, level, pw, pwm, mult, out);
    switch (wave) {
    WAVE(MW_TRI); WAVE(MW_SHARK); WAVE(MW_SAW); WAVE(MW_SQUARE); WAVE(MW_WIDE); WAVE(MW_NARROW);
    default: return moving ? OSC(MW_INVSAW, 1, 0) : OSC(MW_INVSAW, 0, 0);
    }
#undef WAVE
#undef OSC
}

/* oscillator 3 has no sharktooth: its second wave is the inverted saw (as on a Minimoog) */
static inline int wave_of(int osc) { return osc == 2 && P.wave[2] == MW_SHARK ? MW_INVSAW : P.wave[osc]; }

/* filter cutoff while pitch and modulation stand still */
static __attribute__((noinline)) void shape_static(float cut, float kbd, unsigned playing)
{
    float contour = P.contour;
    (void)playing;
    for (int i = 0; i < N; i++) B.cut[i] = clampf(cut + B.fc[i] * contour + kbd, 0.0f, 1.0f);
}

#elif defined(MOD_WAVE)
/* filter cutoff while pitch and modulation stand still (the oscillators are in wosc.h) */
static __attribute__((noinline)) void shape_static(float cut, float kbd, unsigned playing)
{
    float contour = P.contour;
    (void)playing;
    for (int i = 0; i < N; i++) B.cut[i] = clampf(cut + B.fc[i] * contour + kbd, 0.0f, 1.0f);
}

#else
/* Oscillator loops, specialised per wave and for a constant or moving pitch (mult: per-sample factors of a
 * moving one). Add into out and return the last raw output. inc is already clamped when the pitch is constant. */
static inline __attribute__((always_inline)) float osc_loop(int wave, int moving, float *phase, float inc, float level,
                                                           const struct warp *w, const float *mult, float *out)
{
    float ph = *phase, y = 0.0f;
    for (int i = 0; i < N; i++) {
        ph += moving ? mx_min(inc * mult[i], 0.35f) : inc;
        if (ph >= 1.0f) ph -= 1.0f;
        y = cz_wave(wave, ph, w->shape[i], w->r1[i], w->k1[i], w->k2[i]);
        out[i] += level * y;
    }
    *phase = ph;
    return y;
}

static __attribute__((noinline)) float osc_add(int wave, int moving, float *phase, float inc, float level,
                                               const struct warp *w, const float *mult, float *out)
{
#define OSC(n, m) osc_loop(n, m, phase, inc, level, w, mult, out)
#define WAVE(n) case n: return moving ? OSC(n, 1) : OSC(n, 0)
    if (!moving) inc = clampf(inc, 1e-6f, 0.35f);
    switch (wave) {
    WAVE(0); WAVE(1); WAVE(2); WAVE(3); WAVE(4); WAVE(5); WAVE(6);
    default: return moving ? OSC(7, 1) : OSC(7, 0);
    }
#undef WAVE
#undef OSC
}

/* Shape and filter cutoff while pitch and modulation stand still: only the warp factors the chosen
 * waves need (need_k: saw, square, double sine, saw-pulse; need_k2: saw, double sine). */
static inline __attribute__((always_inline)) void shape_loop(int need_k, int need_k2, float cut, float contour, float kbd,
                                                             float scut, float scontour)
{
    /* the warp factors divide, so they are computed every STEP_SLOW samples and ramped in between, as mod_loop does */
    float r1 = 0.0f, k1 = 0.0f, k2 = 0.0f, dr1 = 0.0f, dk1 = 0.0f, dk2 = 0.0f;
    for (int i = 0; i < N; i++) {
        float s = cut + B.fc[i] * contour;
        float shape = clampf(scut + B.fc[i] * scontour, 0.01f, 0.99f);
        B.w[0].shape[i] = shape;
        if (STEP_SLOW == 1) {
            if (need_k) { r1 = 1.0f / (1.0f - shape); k1 = shape * r1; }
            if (need_k2) k2 = shape / (1.0f + shape);
        } else {
            if (!(i & (STEP_SLOW - 1))) {
                float e = clampf(scut + B.fc[i + STEP_SLOW - 1] * scontour, 0.01f, 0.99f);
                if (i == 0) {                           /* the block starts exactly */
                    if (need_k) { r1 = 1.0f / (1.0f - shape); k1 = shape * r1; }
                    if (need_k2) k2 = shape / (1.0f + shape);
                }
                const float w = i == 0 ? 1.0f / (STEP_SLOW - 1) : 1.0f / STEP_SLOW;     /* steps to the end point */
                if (need_k) {
                    float er1 = 1.0f / (1.0f - e);
                    dr1 = (er1 - r1) * w;
                    dk1 = (e * er1 - k1) * w;
                }
                if (need_k2) dk2 = (e / (1.0f + e) - k2) * w;
            }
            if (i) { r1 += dr1; k1 += dk1; k2 += dk2; }
        }
        if (need_k) { B.w[0].r1[i] = r1; B.w[0].k1[i] = k1; }
        if (need_k2) B.w[0].k2[i] = k2;
        B.cut[i] = clampf(s + kbd, 0.0f, 1.0f);
    }
}

static __attribute__((noinline)) void shape_static(float cut, float kbd, unsigned playing)
{
    unsigned waves = 0;
    float contour = P.contour;
    float scut = P.split ? P.shape : cut, scontour = P.split ? P.shape_contour : contour;
    for (int j = 0; j < 3; j++)
        if (playing & (1u << j)) waves |= 1u << P.wave[j];
    if (waves & 0x09u) shape_loop(1, 1, cut, contour, kbd, scut, scontour);
    else if (waves & 0x16u) shape_loop(1, 0, cut, contour, kbd, scut, scontour);
    else shape_loop(0, 0, cut, contour, kbd, scut, scontour);
}

#endif

/* Shape, cutoff and pitch while modulated or gliding. They are computed at the last sample of every
 * `step` samples and ramped from the previous point; step 1 computes every sample. With fb (oscillator 3
 * is a modulation source) oscillator 3 has to run inside this loop: modulation uses its latest output. */
static inline __attribute__((always_inline)) void mod_loop(struct voice *v, int step, int fb, int own, int moving,
                                                           float cut, float inc3)
{
    unsigned dm = own ? P.mm.dst : 0;   /* own: the matrix modulates oscillator 3 (fb only) */
    float target = (float)(v->note - 60) * (1.0f / 12);
    float cv = v->cv, ph = v->ph[2], o3 = v->o3;
    float steady = fexp2(cv + bend);
    float depth = P.depth, mix = P.mix, oscmod = P.oscmod, fmod = P.fmod, contour = P.contour;
    float kbdtr = P.kbdtr, glide = P.glide, l3 = P.level[2];
    float scut = P.split ? P.shape : cut, scontour = P.split ? P.shape_contour : contour;
#ifdef MOD_MOOG
    int modl = P.modl, o3kbd = P.o3kbd, wave3 = wave_of(2);
    float pw3 = pulse_width(wave3);
    (void)scut; (void)scontour;
#elif defined(MOD_WAVE)
    int modl = P.modl, o3kbd = P.o3kbd;
    const struct mw_wave *wave3 = &mw_wave[P.wave[2]];
    (void)scut; (void)scontour;
#else
    int modl = P.modl, o3kbd = P.o3kbd, wave3 = P.wave[2];
    /* oscillator 3's shape limit (cz_shape_max) at the highest pitch it may reach in this block */
    float cap3 = 0.99f, cr1 = 0.0f, ck1 = 0.0f, ck2 = 0.0f;
    if (fb) {
        float hi = (cv > target ? cv : target) + bend + __builtin_fabsf(depth * oscmod);
        float top = o3kbd ? fexp2(hi) : 1.0f;
        if (dm & (1u << D_PIT3)) {
            float f = B.m[D_PIT3][0];
            for (int i = 1; i < N; i++) f = B.m[D_PIT3][i] > f ? B.m[D_PIT3][i] : f;
            top *= f;
        }
        cap3 = cz_shape_max(wave3, inc3 * top);
        cr1 = 1.0f / (1.0f - cap3); ck1 = cap3 * cr1; ck2 = cap3 / (1.0f + cap3);
    }
#endif
    const float *right = P.modr ? lfo_buf : B.noise;
    struct ctl last = v->ctl;
    int ramp = step > 1 && v->ctl_valid;

    for (int i = 0; i < N; i += step) {
        int e = i + step - 1;
        if (cv != target) {
            for (int j = 0; j < step; j++) cv += (target - cv) * glide;
            if (__builtin_fabsf(target - cv) < 1e-5f) cv = target;
        }
        float mod = 0.0f;
        if (depth != 0.0f) {
            float left = modl ? (e ? B.fc[e - 1] : v->fc_prev) : o3;
            mod = (left + (right[e] - left) * mix) * depth;
        }
        float pitch = cv + bend + mod * oscmod;
        float env = B.fc[e] + mod * fmod;
        float s = cut + env * contour;
        struct ctl now;
        now.mult = moving ? fexp2(pitch) : steady;
#ifndef MX_CZ
        now.shape = now.r1 = now.k1 = now.k2 = 0.0f;      /* CZ only; constant, so the compiler drops it */
#else
        now.shape = clampf(scut + env * scontour, 0.01f, 0.99f);
        now.r1 = 1.0f / (1.0f - now.shape);
        now.k1 = now.shape * now.r1;
        now.k2 = now.shape / (1.0f + now.shape);
#endif
        now.cut = clampf(s + pitch * kbdtr, 0.0f, 1.0f);

        struct ctl x = now, d = { 0, 0, 0, 0, 0, 0 };
        if (ramp) {
            const float w = 1.0f / (float)step;
            x = last;
            d.mult = (now.mult - last.mult) * w;    d.shape = (now.shape - last.shape) * w;
            d.r1 = (now.r1 - last.r1) * w;          d.k1 = (now.k1 - last.k1) * w;
            d.k2 = (now.k2 - last.k2) * w;          d.cut = (now.cut - last.cut) * w;
        }
#pragma GCC unroll 8
        for (int j = i; j <= e; j++) {
            if (step > 1) {
                if (moving) x.mult += d.mult;
#ifndef MX_CZ
                x.cut += d.cut;
#else
                x.shape += d.shape; x.r1 += d.r1; x.k1 += d.k1; x.k2 += d.k2; x.cut += d.cut;
#endif
            }
            if (moving) B.mult[j] = x.mult;
#ifdef MX_CZ
            B.w[0].shape[j] = x.shape; B.w[0].r1[j] = x.r1; B.w[0].k1[j] = x.k1; B.w[0].k2[j] = x.k2;
#endif
            B.cut[j] = x.cut;
#ifdef MOD_MOOG
            if (fb) {
                float inc = o3kbd ? inc3 * x.mult : inc3, level = l3, pw = pw3;
                if (own) {
                    if (dm & (1u << D_PIT3)) inc *= B.m[D_PIT3][j];
                    if (dm & (1u << D_LVL3)) level = B.m[D_LVL3][j];
                    if (dm & (1u << D_SHP3)) pw = clampf(pw + B.m[D_SHP3][j] * 0.5f, 0.02f, 0.98f);
                }
                o3 = maug_sample(&v->mo[2], wave3, &ph, clampf(inc, 1e-6f, 0.35f), pw);
                B.mix[j] += o3 * level;
            }
#elif defined(MOD_WAVE)
            if (fb) {
                float inc = o3kbd ? inc3 * x.mult : inc3, level = l3;
                if (own) {
                    if (dm & (1u << D_PIT3)) inc *= B.m[D_PIT3][j];
                    if (dm & (1u << D_LVL3)) level = B.m[D_LVL3][j];
                }
                o3 = mw_one(wave3, &v->wp[2], &ph, inc);
                B.mix[j] += o3 * level;
            }
#else
            if (fb) {
                float inc = o3kbd ? inc3 * x.mult : inc3, level = l3;
                float shape = x.shape, r1 = x.r1, k1 = x.k1, k2 = x.k2;
                if (own) {
                    if (dm & (1u << D_PIT3)) inc *= B.m[D_PIT3][j];
                    if (dm & (1u << D_LVL3)) level = B.m[D_LVL3][j];
                    if (dm & (1u << D_SHP3)) {
                        shape = clampf(shape + B.m[D_SHP3][j], 0.01f, 0.99f);
                        r1 = 1.0f / (1.0f - shape);
                        k1 = shape * r1;
                        k2 = shape / (1.0f + shape);
                    }
                }
                if (shape > cap3) { shape = cap3; r1 = cr1; k1 = ck1; k2 = ck2; }
                ph += clampf(inc, 1e-6f, 0.35f);
                if (ph >= 1.0f) ph -= 1.0f;
                o3 = cz_wave(wave3, ph, shape, r1, k1, k2);
                B.mix[j] += o3 * level;
            }
#endif
        }
        last = now;
        ramp = step > 1;
    }
    v->cv = cv; v->fc_prev = B.fc[N - 1];
    v->ctl = last;
    v->ctl_valid = 1;
    if (fb) { v->ph[2] = ph; v->o3 = o3; }
}

/* one copy of the loop per update rate, so the step is a constant in each */
#define MOD_PATH(name, step, fb, own) \
    static __attribute__((noinline)) void name(struct voice *v, int moving, float cut, float inc3) \
    { mod_loop(v, step, fb, own, moving, cut, inc3); }
MOD_PATH(mod_full, 1, 0, 0)             /* every sample: gliding, or noise as a source */
MOD_PATH(mod_full_fb, 1, 1, 0)          /* every sample, oscillator 3 as a source */
MOD_PATH(mod_full_fb_own, 1, 1, 1)      /* ... and modulated by the matrix itself */
MOD_PATH(mod_slow, STEP_SLOW, 0, 0)

/* ---------- modulation matrix ---------- */

/* Adds up the slots at the last sample of every MM_STEP samples and ramps each destination in between.
 * Leaves in B.m: shape and cutoff offsets, pitch factors, and the resulting levels and resonance. */
static __attribute__((noinline)) void matrix_block(struct voice *v)
{
    unsigned dm = P.mm.dst, sm = P.mm.src;
    float src[NSRC], sum[NDST];
    for (int k = 0; k < 3; k++)
        if (sm & (1u << (S_ENVA + k))) env_block(&v->x[k], &P.x[k], B.ex[k]);
    src[S_OFF] = 0.0f;
    src[S_VEL] = v->vel;
    src[S_WHEEL] = wheel;
    src[S_AFTER] = pressure;
    src[S_EXPR] = expression;
    src[S_KEY] = (v->note - 60) * (1.0f / 60);      /* -1 .. about +1, 0 at middle C */
    for (int i = 0; i < N; i += MM_STEP) {
        int e = i + MM_STEP - 1;
        for (int k = 0; k < 3; k++) src[S_ENVA + k] = sm & (1u << (S_ENVA + k)) ? B.ex[k][e] : 0.0f;
        src[S_FENV] = B.fc[e];
        src[S_LENV] = B.loud[e];
        src[S_LFO] = lfo_buf[e];
        for (int d = 0; d < NDST; d++) sum[d] = 0.0f;
        for (int n = 0; n < P.mm.n; n++) sum[P.mm.slot[n].dst] += P.mm.slot[n].amt * src[P.mm.slot[n].src];
        for (int d = 0; d < NDST; d++) {
            if (!(dm & (1u << d))) continue;
            float to = sum[d];
            if (d >= D_PIT1 && d <= D_PIT3) to = fexp2(to);
            else if (d >= D_LVL1 && d <= D_LVL3) to = clampf(P.level[d - D_LVL1] + to, 0.0f, 1.0f);
            else if (d == D_EMPH) to = 1.4f * clampf(P.emph + to, 0.0f, 1.0f);
            float x = v->mm_valid & (1u << d) ? v->mm_last[d] : to;
            float step = (to - x) * (1.0f / MM_STEP);
            for (int j = i; j <= e; j++) { x += step; B.m[d][j] = x; }
            v->mm_last[d] = to;
        }
        v->mm_valid = dm;
    }
}

#ifdef MOD_MOOG
/* one oscillator, with whatever the matrix does to its pulse width, pitch and level */
static void render_osc(struct voice *v, int j, int moving, float inc)
{
    unsigned dm = P.mm.dst;
    const float *mult = B.mult, *pwm = dm & (1u << (D_SHP1 + j)) ? B.m[D_SHP1 + j] : 0;
    float *out = B.mix, level = P.level[j], y;
    int i;
    if (dm & (1u << (D_PIT1 + j))) {
        const float *factor = B.m[D_PIT1 + j];
        if (moving) for (i = 0; i < N; i++) B.pm[i] = B.mult[i] * factor[i];
        else for (i = 0; i < N; i++) B.pm[i] = factor[i];
        mult = B.pm;
        moving = 1;
    }
    if (dm & (1u << (D_LVL1 + j))) {
        for (i = 0; i < N; i++) B.tmp[i] = 0.0f;
        out = B.tmp;
        level = 1.0f;
    }
    y = osc_add(wave_of(j), moving, &v->mo[j], &v->ph[j], inc, level, pwm, mult, out);
    if (out == B.tmp) for (i = 0; i < N; i++) B.mix[i] += B.tmp[i] * B.m[D_LVL1 + j][i];
    if (j == 2) v->o3 = y;
}

#elif defined(MOD_WAVE)
/* one oscillator, with whatever the matrix does to its pitch and level */
static void render_osc(struct voice *v, int j, int moving, float inc)
{
    unsigned dm = P.mm.dst;
    const float *mult = moving ? B.mult : 0;
    float *out = B.mix, level = P.level[j], y;
    int i;
    if (dm & (1u << (D_PIT1 + j))) {
        const float *factor = B.m[D_PIT1 + j];
        if (moving) for (i = 0; i < N; i++) B.pm[i] = B.mult[i] * factor[i];
        else for (i = 0; i < N; i++) B.pm[i] = factor[i];
        mult = B.pm;
    }
    if (dm & (1u << (D_LVL1 + j))) {
        for (i = 0; i < N; i++) B.tmp[i] = 0.0f;
        out = B.tmp;
        level = 1.0f;
    }
    y = mw_add(&mw_wave[P.wave[j]], &v->wp[j], &v->ph[j], inc, level, mult, out);
    if (out == B.tmp) for (i = 0; i < N; i++) B.mix[i] += B.tmp[i] * B.m[D_LVL1 + j][i];
    if (j == 2) v->o3 = y;
}

#else
/* the warp factors of an oscillator whose shape the matrix moves away from the shared one */
static __attribute__((noinline)) void own_warp(struct warp *w, const float *offset)
{
    /* the factors divide: computed exactly at every STEP_SLOW-th sample and ramped in between (see shape_loop) */
    float r1 = 0.0f, k1 = 0.0f, k2 = 0.0f, dr1 = 0.0f, dk1 = 0.0f, dk2 = 0.0f;
    for (int i = 0; i < N; i++) {
        float shape = clampf(B.w[0].shape[i] + offset[i], 0.01f, 0.99f);
        w->shape[i] = shape;
        if (STEP_SLOW == 1 || i == 0) {
            r1 = 1.0f / (1.0f - shape); k1 = shape * r1; k2 = shape / (1.0f + shape);
        }
        if (STEP_SLOW > 1) {
            if (!(i & (STEP_SLOW - 1))) {               /* the next end point, then the step towards it */
                int j = i + STEP_SLOW - 1;
                float e = clampf(B.w[0].shape[j] + offset[j], 0.01f, 0.99f), er1 = 1.0f / (1.0f - e);
                const float wt = i == 0 ? 1.0f / (STEP_SLOW - 1) : 1.0f / STEP_SLOW;
                dr1 = (er1 - r1) * wt; dk1 = (e * er1 - k1) * wt; dk2 = (e / (1.0f + e) - k2) * wt;
            }
            if (i) { r1 += dr1; k1 += dk1; k2 += dk2; }
        }
        w->r1[i] = r1; w->k1[i] = k1; w->k2[i] = k2;
    }
}

/* The warp factors limited to shape `cap` (see cz_shape_max); `w` itself when no sample goes above it. */
static __attribute__((noinline)) const struct warp *cap_warp(const struct warp *w, struct warp *dst, float cap)
{
    int i;
    for (i = 0; i < N && w->shape[i] <= cap; i++) ;
    if (i == N) return w;
    float r1 = 1.0f / (1.0f - cap), k1 = cap * r1, k2 = cap / (1.0f + cap);
    for (i = 0; i < N; i++) {
        if (w->shape[i] > cap) {
            dst->shape[i] = cap; dst->r1[i] = r1; dst->k1[i] = k1; dst->k2[i] = k2;
        } else if (dst != w) {
            dst->shape[i] = w->shape[i]; dst->r1[i] = w->r1[i]; dst->k1[i] = w->k1[i]; dst->k2[i] = w->k2[i];
        }
    }
    return dst;
}

/* one oscillator, with whatever the matrix does to its shape, pitch and level */
static void render_osc(struct voice *v, int j, int moving, float inc)
{
    unsigned dm = P.mm.dst;
    const struct warp *w = &B.w[0];
    const float *mult = B.mult;
    float *out = B.mix, level = P.level[j], y;
    int i;
    if (dm & (1u << (D_SHP1 + j))) {
        own_warp(&B.w[j + 1], B.m[D_SHP1 + j]);
        w = &B.w[j + 1];
    }
    if (dm & (1u << (D_PIT1 + j))) {
        const float *factor = B.m[D_PIT1 + j];
        if (moving) for (i = 0; i < N; i++) B.pm[i] = B.mult[i] * factor[i];
        else for (i = 0; i < N; i++) B.pm[i] = factor[i];
        mult = B.pm;
        moving = 1;
    }
    if (dm & (1u << (D_LVL1 + j))) {
        for (i = 0; i < N; i++) B.tmp[i] = 0.0f;
        out = B.tmp;
        level = 1.0f;
    }
    float top = moving ? mult[0] : 1.0f;                /* highest pitch factor in the block */
    if (moving)
        for (i = 1; i < N; i++) top = mult[i] > top ? mult[i] : top;
    float cap = cz_shape_max(P.wave[j], inc * top);
    if (cap < 0.99f) w = cap_warp(w, &B.w[j + 1], cap);
    y = osc_add(P.wave[j], moving, &v->ph[j], inc, level, w, mult, out);
    if (out == B.tmp) for (i = 0; i < N; i++) B.mix[i] += B.tmp[i] * B.m[D_LVL1 + j][i];
    if (j == 2) v->o3 = y;
}

#endif

/* The ladder's resonance gain against cutoff c: a divide, so the filter computes it only every RES_STEP samples
 * and ramps it in between (5 divides per block instead of 32). */
#ifdef MX_TEST_FULL_RATE                /* test/dsptest.c and ratecmp.py: every sample, as Model X */
#define RES_STEP 1
#else
#define RES_STEP 8
#endif
_Static_assert(N % RES_STEP == 0, "RES_STEP must divide the block");
static inline float res_factor(float c)
{
    float p = c * (1.8f - 0.8f * c);
    float t1 = (1.0f - p) * 1.386249f;
    float t2 = 12.0f + t1 * t1 * t1;
    return (t2 + 6.0f * t1) / (t2 - 6.0f * t1);
}

/* Model X ladder (_ModelVFilter) with coefficients per sample, then the loudness contour */
static inline __attribute__((always_inline)) void filter_loop(struct voice *v, float *out, int mode,
                                                              int resonant)     /* 2: from the matrix */
{
    float s0 = v->s0, s1 = v->s1, s2 = v->s2, s3 = v->s3, d0 = v->d0;
    float amp = 2.0f * v->gain * (1.0f - P.vel_l * (1.0f - v->vel));
    float emph = 1.4f * P.emph;
#ifdef MOD_MOOG
    float feedback = P.feedback, fb_in = v->fb_in, fb_out = v->fb_out;
#endif
    float r = resonant ? res_factor(B.cut[0]) : 0.0f, dr = 0.0f;
    (void)dr;
    for (int i = 0; i < N; i++) {
        float c = B.cut[i];
        if (RES_STEP == 1) {
            if (resonant) r = res_factor(c);
        } else {
            if (resonant && !(i & (RES_STEP - 1)))      /* the resonance factor every RES_STEP samples, ramped */
                dr = (res_factor(B.cut[i + RES_STEP - 1]) - r) * (1.0f / RES_STEP);
            r += dr;
        }
        float p = c * (1.8f - 0.8f * c);
        float k = 2.0f * c * (2.0f - c) - 1.0f;         /* 2 mmSin(c pi/2) - 1 */
#ifdef MOD_MOOG
        float in = clampf(B.mix[i] * 0.5f + feedback * fb_out, -1.0f, 1.0f);
#else
        float in = clampf(B.mix[i] * 0.5f, -1.0f, 1.0f);
#endif
        float x = in;
        if (resonant) {
            float e = resonant == 2 ? B.m[D_EMPH][i] : emph;
            x -= e * r * s3;
        }
        float n0 = (x + d0) * p - k * s0;
        float n1 = (n0 + s0) * p - k * s1;
        float n2 = (n1 + s1) * p - k * s2;
        float n3 = (n2 + s2) * p - k * s3;
        float cl = clampf(n3, -1.4f, 1.4f);
        n3 = clampf(n3 - cl * cl * cl * (1.0f / 6), -4.0f, 4.0f);
        s0 = n0; s1 = n1; s2 = n2; s3 = n3; d0 = x;
        float y = mode == 0 ? n3 : mode == 1 ? in - n3 : 3.0f * (n2 - n3);
        out[i] += y * amp * B.loud[i];
#ifdef MOD_MOOG                          /* the output, before velocity and volume, through a 20 Hz high-pass */
        float back = y * B.loud[i];
        fb_out = back - fb_in + 0.997f * fb_out;
        fb_in = back;
#endif
    }
#ifdef MOD_MOOG
    v->fb_in = fb_in; v->fb_out = fb_out;
#endif
    v->s0 = s0; v->s1 = s1; v->s2 = s2; v->s3 = s3; v->d0 = d0;
}

static __attribute__((noinline)) void filter_pass(struct voice *v, float *out)
{
    int resonant = P.mm.dst & (1u << D_EMPH) ? 2 : P.emph != 0.0f;
#define MODE(m) (resonant == 2 ? filter_loop(v, out, m, 2) : resonant ? filter_loop(v, out, m, 1) : filter_loop(v, out, m, 0))
    if (P.fmode == 0) MODE(0);
    else if (P.fmode == 1) MODE(1);
    else MODE(2);
#undef MODE
}

/* An envelope of a voice whose board runs `k` times as fast as it should */
static void env_tolerant(struct env *e, const struct envp *p, float k, float *out)
{
    struct envp q = *p;
#define SCALE(coef, base) if (q.coef > 0.0f) { float c = mx_clamp_pos(1.0f - (1.0f - q.coef) * k); \
        q.base *= (1.0f - c) / (1.0f - q.coef); q.coef = c; }
    SCALE(a_coef, a_base) SCALE(d_coef, d_base) SCALE(r_coef, r_base)
#undef SCALE
    env_block(e, &q, out);
}

static void render_voice(struct voice *v, float *out)
{
    float target = (float)(v->note - 60) * (1.0f / 12);
    int mod_on = P.depth != 0.0f && (P.oscmod != 0.0f || P.fmod != 0.0f);   /* modulation that is heard */
    int fb = mod_on && !P.modl && P.mix < 1.0f;         /* oscillator 3 modulates */
    int audio = fb || (mod_on && !P.modr && P.mix > 0.0f);      /* ... or noise does */
    int use_noise = P.noise != 0.0f || (mod_on && !P.modr);
    int moving = (mod_on && P.oscmod != 0.0f) || v->cv != target;
    float cut = P.cutoff + P.vel_f * v->vel;
    float inc[3];
    int i, j;
    for (j = 0; j < 3; j++)
        inc[j] = C4_INC * fexp2(P.oct[j] + P.tune) * (1.0f + v->det[j] * P.spread);
    if (v->upos != 0.0f) {                              /* unison detune */
        float d = fexp2(v->upos * P.udetune);
        for (j = 0; j < 3; j++) inc[j] *= d;
    }

    unsigned dm = P.mm.dst, playing = 0;
    for (j = 0; j < 3; j++)
        if (P.level[j] != 0.0f || dm & (1u << (D_LVL1 + j))) playing |= 1u << j;

    if (P.board == 0.0f) {
        env_block(&v->f, &P.f, B.fc);
        env_block(&v->l, &P.l, B.loud);
    } else {
        env_tolerant(&v->f, &P.f, 1.0f + v->tol_f * P.board * 0.3f, B.fc);
        env_tolerant(&v->l, &P.l, 1.0f + v->tol_l * P.board * 0.3f, B.loud);
    }
    if (dm) matrix_block(v);
    else v->mm_valid = 0;
    if (use_noise) noise_block(v);
    if (P.noise != 0.0f) {
        float level = P.noise;
        for (i = 0; i < N; i++) B.mix[i] = B.noise[i] * level;
    } else {
        for (i = 0; i < N; i++) B.mix[i] = 0.0f;
    }

    if (!mod_on && !moving) {                           /* the common case: pitch stands still */
        float mult = fexp2(v->cv + bend);
        shape_static(cut, (v->cv + bend) * P.kbdtr, playing);
        for (j = 0; j < 3; j++)
            if (j < 2 || P.o3kbd) inc[j] *= mult;
        v->fc_prev = B.fc[N - 1];
        v->ctl_valid = 0;
    } else {
        float steady = fexp2(v->cv + bend);
        if (fb && dm & (1u << D_SHP3 | 1u << D_PIT3 | 1u << D_LVL3)) mod_full_fb_own(v, moving, cut, inc[2]);
        else if (fb) mod_full_fb(v, moving, cut, inc[2]);
        else if (!mod_on || audio) mod_full(v, moving, cut, inc[2]);
        else mod_slow(v, moving, cut, inc[2]);
        if (!mod_on) v->ctl_valid = 0;                  /* gliding only: nothing to ramp from */
        if (!moving)
            for (j = 0; j < 3; j++)
                if (j < 2 || P.o3kbd) inc[j] *= steady;
    }

    if (dm & (1u << D_CUT))
        for (i = 0; i < N; i++) B.cut[i] = clampf(B.cut[i] + B.m[D_CUT][i], 0.0f, 1.0f);
    if (P.board != 0.0f) {                              /* this voice's filter is off tune */
        float off = v->tol_cut * P.board * 0.06f;
        for (i = 0; i < N; i++) B.cut[i] = clampf(B.cut[i] + off, 0.0f, 1.0f);
    }
    for (j = 0; j < 3; j++)
        if (playing & (1u << j) && !(j == 2 && fb)) render_osc(v, j, j == 2 ? moving && P.o3kbd : moving, inc[j]);

    filter_pass(v, out);
}

/* CPU display (LCD "About" and the PC program): the busiest block of the last half second, so it also
 * goes down again. A higher value shows at once. (modcz_ticks_peak keeps the peak since Panic.) */
static uint32_t load_peak, load_blocks;

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > mx_cpu_peak) mx_cpu_peak = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        mx_cpu_peak = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

/* ---------- SDK entry points ---------- */

void instrument_init(void)
{
    uint32_t r = 0x1234567u;
    for (int i = 0; i < MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        voice_kill(v);
        for (int j = 0; j < 3; j++) {
            r = r * 1664525u + 1013904223u;
            v->det[j] = (float)(int32_t)r * (0.002f / 4294967296.0f);   /* +-0.001, fixed per voice and oscillator */
            r = r * 1664525u + 1013904223u;
            v->ph[j] = (float)(r >> 8) * (1.0f / 16777216.0f);          /* free-running oscillators */
        }
        r = r * 1664525u + 1013904223u;
        v->noise = r;
        v->pink_frame = -1;
        v->gain = 1.0f;
    }
    r = 0x7654321u;                     /* its own sequence: the values above stay as they were */
    for (int i = 0; i < MAX_VOICES; i++) {
        float t[3];
        for (int j = 0; j < 3; j++) {
            r = r * 1664525u + 1013904223u;
            t[j] = (float)(int32_t)r * (1.0f / 2147483648.0f);
        }
        voices[i].tol_cut = t[0]; voices[i].tol_f = t[1]; voices[i].tol_l = t[2];
    }
    nkeys = 0;
    dc_in = dc_out = 0.0f;
    mx_params_init();
    apply_dirty();
    mx_panel_init();
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
#ifdef MOD_WAVE
    /* until the files are loaded the wave names are unknown: leave the PC program's requests unanswered */
    if (st == 0x01 && !mw_ready) { va_midi_consume = 1; return; }
#endif
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;        /* other system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    if (mx_channel && (st & 0x0F) != mx_channel - 1) return;
    apply_dirty();                              /* a patch change right before a note applies to it */
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1]; note_on(m[1], m[2]); break; }
        /* velocity 0 = note off */
    /* fall through */
    case 0x80: note_off(m[1]); break;
    case 0xB0: control(m[1], m[2]); break;
    case 0xC0: va_patch_program(bank_msb, m[1] & 127); break;
    case 0xD0: pressure = m[1] * (1.0f / 127); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / (8192 * 12)) * mx_bend; break;
    }
}

static void panel_requests(void)
{
    if (mx_panic) {                             /* also forgets the CPU guard's voice cuts and the peak */
        mx_panic = 0; preview_note = -1; all_off(1); bend = 0.0f; wheel = pressure = expression = 0.0f;
        voice_limit = voice_setting; modcz_ticks_peak = 0;
    }
    if (mx_voices != voice_setting) {
        voice_setting = voice_limit = mx_voices;
        for (int i = voice_limit; i < MAX_VOICES; i++) voice_kill(&voices[i]);
    }
    if (mx_preview && preview_note < 0) { preview_note = last_note; note_on(preview_note, PREVIEW_VEL); }
    else if (!mx_preview && preview_note >= 0) { note_off(preview_note); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    float out[N];
    int i;
    apply_dirty();
    panel_requests();

    float ph = lfo_phase;
    for (i = 0; i < N; i++) {
        ph += P.lfo_inc;
        if (ph >= 1.0f) ph -= 1.0f;
        float t = ph * 4.0f;
        t = t <= 2.0f ? t - 1.0f : 3.0f - t;
        lfo_buf[i] = P.lfo_sqr ? (t >= 0.0f ? 1.0f : -1.0f) : t;
        out[i] = 0.0f;
    }
    lfo_phase = ph;

    int active = 0;
#ifdef MOD_WAVE
    if (mw_ready)                       /* the wave table is being written until then */
#endif
    for (i = 0; i < MAX_VOICES; i++)
        if (voices[i].l.state != E_IDLE) { render_voice(&voices[i], out); active++; }
    mx_active = (uint8_t)active;

    /* every slot is overwritten: nothing of the Roland engine reaches the outputs or the effects */
    float gain = P.volume * GAIN;
    float chorus = P.chorus_type >= 2 ? P.chorus : 0.0f;       /* only into a chorus chosen here */
    /* into the multi-effect only once the effects task has it running */
    int left = P.mfx && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        float x = out[i] * gain;
        dc_out = x - dc_in + DC_POLE * dc_out;  /* FPSCR flushes denormals to zero */
        dc_in = x;
        float s = sat(dc_out) * OUT_SCALE;
        for (int c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][left] = s;                       /* main outputs, or the multi-effect's inputs */
        bus[i][left + 1] = s;
        bus[i][VA_SEND_REVERB] = s * P.reverb;
        bus[i][VA_SEND_CHORUS] = s * chorus;
    }

    /* CPU guard: if this block took too long, cut the oldest voice and lower the limit */
    uint32_t t = va_ticks_since(t0);
    modcz_ticks = t;
    if (t > modcz_ticks_peak) modcz_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > MIN_VOICES) {
        modcz_overloads++;
        voice_limit--;
        struct voice *old = 0;
        for (i = 0; i < MAX_VOICES; i++) {
            struct voice *c = &voices[i];
            if (c->l.state == E_IDLE) continue;
            if (i >= voice_limit || !old || c->age < old->age) { old = c; if (i >= voice_limit) break; }
        }
        if (old) voice_kill(old);
    }
    mx_voice_limit = (uint8_t)voice_limit;
}

/* installs the CHLD-task hook; the LCD is drawn by the panel code, not here */
int instrument_status(char *line) { (void)line; return 0; }
