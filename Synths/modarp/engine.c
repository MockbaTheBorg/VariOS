/* MOD-ARP: polyphonic (or duophonic) voice after the ARP Odyssey: two VCOs with sync, ring modulator, noise,
 * sample and hold, the VCF of revision 1 (4023, 2-pole), 2 (4035, 4-pole ladder) or 3 (4075, 4-pole), a static
 * high-pass, ADSR and AR envelopes with LFO repeat. Control layout and ranges from the Odyssey owner's manual
 * and Korg's reissue specifications; the circuits are approximated, not modelled part by part (README.md).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument:
 * every bus slot is overwritten and all channel messages are consumed. */
#include "nrpn.h"
#include "mm_dsp.h"
#include "patch.h"
#include "varios.h"
#include "modarp.h"
#include "fx.h"
#include "odyosc.h"

#define N            VA_BLOCK_FRAMES
#define FS           VA_SAMPLE_RATE
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         4.0f                /* voice sum -> clipper */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define C4_INC       (261.6256f / VA_SAMPLE_RATE)
#define PI_FS        (3.14159265f / VA_SAMPLE_RATE)
#define PREVIEW_VEL  100
#define LOAD_BLOCKS  689                /* the CPU display covers about half a second */
#define STEP         8                  /* samples per control point (pitch, width, cutoff, VCA); ramped between */
#define DC_POLE      0.9993f            /* output DC blocker: narrow pulses are asymmetric */

void mo_panel_init(void);

/* ---------- math ---------- */

typedef union { float f; uint32_t u; } fbits;

/* 2^x, relative error < 2e-6, x clamped to +-60 */
static inline float fexp2(float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 60.0f) x = 60.0f;
    int i = (int)(x + 64.0f) - 64;
    float f = x - (float)i;
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    fbits b;
    b.u = (uint32_t)(i + 127) << 23;
    return p * b.f;
}

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}

/* tan(x) for 0 <= x <= 1.4 (cutoff up to about 19.6 kHz): Pade approximant, error < 0.5 % */
static inline float tanx(float x)
{
    float x2 = x * x;
    return x * (15.0f - x2) / (15.0f - 6.0f * x2);
}

static float log_pot(float x) { return x / (1.0f + (1.0f - x) * 6.0f); }

/* exp(-y) for y >= 0; a series for small y, where float resolution next to 1 matters */
static float exp_neg(float y)
{
    if (y < 0.1f) return 1.0f - y * (1.0f - y * 0.5f * (1.0f - y * 0.33333333f * (1.0f - y * 0.25f)));
    return fexp2(-y * 1.4426950f);
}

/* ---------- parameters ---------- */

/* envelope: out = base + out * coef (exponential with target ratios, as MOD-CZ) */
#define TR_A   0.3f
#define TR_DR  0.0001f
#define LN_A   1.4663371f               /* ln((1 + TR_A) / TR_A) */
#define LN_DR  9.2104404f               /* ln((1 + TR_DR) / TR_DR) */

struct envp { float a_coef, a_base, d_coef, d_base, r_coef, r_base, s; };

/* a time slider: lo + (hi - lo) * logPot, seconds (the same curve params.c shows) */
/* G of the high-pass at knob position u, 0..1 */
static float hpf_coef(float u) { return tanx(clampf(PI_FS * fexp2(4.0f + 10.0f * u), 0.0f, 1.4f)); }

static float slider_time(int p, float lo, float hi) { return lo + (hi - lo) * log_pot(mo_value[p] * (1.0f / 127)); }
static float env_coef(float seconds, float ln) { return exp_neg(ln / (seconds * FS)); }

static void env_params(struct envp *e, float a, float d, float s, float r)
{
    e->s = s;
    e->a_coef = env_coef(a, LN_A);
    e->a_base = (1.0f + TR_A) * (1.0f - e->a_coef);
    e->d_coef = d > 0.0f ? env_coef(d, LN_DR) : 0.0f;
    e->d_base = (s - TR_DR) * (1.0f - e->d_coef);
    e->r_coef = env_coef(r, LN_DR);
    e->r_base = -TR_DR * (1.0f - e->r_coef);
}

static struct {
    float coarse[2], fine[2], pw[2];    /* octaves, octaves, width 0.5..0.05 */
    float fma[2][2], pwm[2];            /* [vco][slider] */
    int fms[2][2], pwms[2];
    int lf, sync;
    float lf_oct;                       /* VCO 1 in LF mode, octaves from C4 */
    float mx[3]; int mxs[3];            /* noise or ring, VCO 1, VCO 2 */
    float sh[2]; int shs[2], shtrig;
    float lag;                          /* S/H lag coefficient per sample */
    float lc, res; int rev;             /* cutoff, log2 Hz; resonance 0..1 */
    float vf[3]; int vfs[3];
    int hpf; float hp_g;                /* high-pass on; its one-pole G */
    float gain; int vcas;
    struct envp ad, ar;
    int artrig, adtrig, autog;
    float lfo_inc; int pink;
    float port;                         /* glide coefficient per control point (1 = none) */
    float trans; int vmode;
    float vib, vela, velf;
    float volume, reverb, chorus;
    int chorus_type, mfx;
    struct mm_set mm;                   /* modulation matrix */
} P;

static void voice_mode_changed(void);

static void apply(int p)
{
    int v = mo_value[p];
    float u = v * (1.0f / 127);
    if (p >= P_MM) {
        mm_params(&P.mm, mo_value + P_MM, 1u << D_PIT1 | 1u << D_PIT2, STEP, FS);
        return;
    }
    switch (p) {
    case P_C1: case P_LF1:
        P.coarse[0] = (float)(mo_value[P_C1] - COARSE_MID) * (1.0f / 12);
        P.lf = mo_value[P_LF1];
        /* 0.2 Hz * 100^(v/96), octaves from C4 */
        P.lf_oct = -10.353743f + (float)mo_value[P_C1] * (6.6438562f / (2 * COARSE_MID));
        break;
    case P_C2:     P.coarse[1] = (float)(v - COARSE_MID) * (1.0f / 12); break;
    case P_F1:     P.fine[0] = clampf((v - 64) * (1.0f / 63), -1.0f, 1.0f) * (1.0f / 12); break;
    case P_F2:     P.fine[1] = clampf((v - 64) * (1.0f / 63), -1.0f, 1.0f) * (1.0f / 12); break;
    case P_PW1:    P.pw[0] = 0.5f - 0.45f * u; break;
    case P_PW2:    P.pw[1] = 0.5f - 0.45f * u; break;
    case P_FM1A1:  P.fma[0][0] = u; break;
    case P_FM1A2:  P.fma[0][1] = u; break;
    case P_FM2A1:  P.fma[1][0] = u; break;
    case P_FM2A2:  P.fma[1][1] = u; break;
    case P_PWM1:   P.pwm[0] = u; break;
    case P_PWM2:   P.pwm[1] = u; break;
    case P_FM1S1:  P.fms[0][0] = v; break;
    case P_FM1S2:  P.fms[0][1] = v; break;
    case P_FM2S1:  P.fms[1][0] = v; break;
    case P_FM2S2:  P.fms[1][1] = v; break;
    case P_PWM1S:  P.pwms[0] = v; break;
    case P_PWM2S:  P.pwms[1] = v; break;
    case P_SYNC:   P.sync = v; break;
    case P_MXA:    P.mx[0] = u * u; break;
    case P_MX1:    P.mx[1] = u * u; break;
    case P_MX2:    P.mx[2] = u * u; break;
    case P_MXAS:   P.mxs[0] = v; break;
    case P_MX1S:   P.mxs[1] = v; break;
    case P_MX2S:   P.mxs[2] = v; break;
    case P_SH1:    P.sh[0] = u; break;
    case P_SH2:    P.sh[1] = u; break;
    case P_SH1S:   P.shs[0] = v; break;
    case P_SH2S:   P.shs[1] = v; break;
    case P_SHTRIG: P.shtrig = v; break;
    case P_LAG: {
        float t = slider_time(P_LAG, 0.0f, 1.0f);
        P.lag = t <= 0.0f ? 1.0f : 1.0f - exp_neg(1.0f / (t * FS));
        break;
    }
    case P_CUT:    P.lc = 4.0f + 10.0f * u; break;          /* 16 Hz .. 16 kHz */
    case P_RES:    P.res = u; break;
    case P_REV:    P.rev = v; break;
    case P_VF1:    P.vf[0] = u; break;
    case P_VF2:    P.vf[1] = u; break;
    case P_VF3:    P.vf[2] = u; break;
    case P_VF1S:   P.vfs[0] = v; break;
    case P_VF2S:   P.vfs[1] = v; break;
    case P_VF3S:   P.vfs[2] = v; break;
    case P_HPF: {
        float g = hpf_coef(u);
        P.hpf = v != 0;
        P.hp_g = g / (1.0f + g);
        break;
    }
    case P_GAIN:   P.gain = u; break;
    case P_VCAS:   P.vcas = v; break;
    case P_A: case P_D: case P_S: case P_R:
        env_params(&P.ad, slider_time(P_A, 0.005f, 5.0f), slider_time(P_D, 0.010f, 8.0f),
                   mo_value[P_S] * (1.0f / 127), slider_time(P_R, 0.015f, 10.0f));
        break;
    case P_ARA: case P_ARR:
        env_params(&P.ar, slider_time(P_ARA, 0.005f, 5.0f), 0.0f, 1.0f, slider_time(P_ARR, 0.010f, 8.0f));
        break;
    case P_ARTRIG: P.artrig = v; break;
    case P_ADTRIG: P.adtrig = v; break;
    case P_GATE:   P.autog = v; break;
    case P_LFO:    P.lfo_inc = (0.2f + 19.8f * log_pot(u)) * (1.0f / FS); break;
    case P_NTYPE:  P.pink = v; break;
    case P_PORT: {
        float t = slider_time(P_PORT, 0.0f, 1.5f);
        P.port = t <= 0.0f ? 1.0f : 1.0f - exp_neg((float)STEP / (t * FS));
        break;
    }
    case P_TRANS:  P.trans = (float)(2 * v - 2); break;
    case P_VMODE:
        if (v != P.vmode) { P.vmode = v; voice_mode_changed(); }
        break;
    case P_VIB:    P.vib = u * (1.0f / 12); break;
    case P_VELA:   P.vela = u; break;
    case P_VELF:   P.velf = u * 4.0f; break;
    case P_VOLUME: P.volume = log_pot(u); break;
    case P_REVERB: P.reverb = u * u; break;
    case P_CHTYPE: P.chorus_type = v; break;
    case P_CHSEND: P.chorus = u * u; break;
    case P_MFTYPE: P.mfx = v != 0; break;
    }
}

static void apply_dirty(void)
{
    if (!mo_any) return;
    mo_any = 0;
    for (int p = 0; p < NPARAM; p++)
        if (mo_dirty[p]) { mo_dirty[p] = 0; apply(p); }
}

/* ---------- voices ---------- */

enum { E_IDLE, E_ATTACK, E_DECAY, E_SUSTAIN, E_RELEASE };

struct env { int state; float v; };

struct voice {
    int note, gate, held;               /* held = released while the sustain pedal is down */
    int used;                           /* mono modes: played since the mode was chosen (drone, auto gate) */
    uint32_t age;
    float vel;
    int key[2];                         /* VCO 1, VCO 2 (duophonic: lowest and highest key) */
    float cv[2];                        /* gliding key voltages, octaves from C4 */
    struct ovco o[2];
    struct env ad, ar;
    struct mm_voice mm;                 /* matrix envelopes */
    int sh_req;                         /* keyboard trigger of the S/H */
    float sh_hold, sh_out, sm_prev;     /* held sample, after the lag; S/H mixer, previous sample */
    float z1, z2, z3, z4, hz;           /* VCF, HPF */
    struct ctl { float inc1, inc2, pw1, pw2, g, x, amp; } last;
    int last_valid;
    uint32_t noise;
    int pink_frame;
    float pink[8], pink_sum;
};

static struct voice voices[MAX_VOICES];
static int voice_limit = DEF_VOICES, voice_setting = DEF_VOICES;
static uint32_t age_counter;
static float last_cv[2], bend, wheel, pressure, lfo_phase;
static float expression;                 /* matrix source, 0 until CC 11 moves */
static int sustain_pedal, preview_note = -1, last_note = 60;
static int lfo_high, lfo_rise_at = -1, lfo_fall_at = -1;   /* LFO square: state, edges in this block */

/* CPU statistics (tools/vmon.py read modarp_ticks_peak 4 -w4 --map build/instrument.map) */
uint32_t modarp_ticks, modarp_ticks_peak, modarp_overloads;

static inline int mono_mode(void) { return P.vmode != VM_POLY; }

/* the envelopes' gate: a key down (or held by the pedal); with Auto in the mono modes, always */
static inline int voice_gate(const struct voice *v) { return v->gate || v->held || (P.autog && mono_mode() && v->used); }

/* A voice renders while its VCA envelope runs or a key holds it (envelopes on LFO repeat may wait for the
 * LFO). In the mono modes, VCA gain (a drone) and the Auto gate keep voice 0 going once it was played. */
static int voice_active(const struct voice *v)
{
    const struct env *vca = P.vcas ? &v->ad : &v->ar;
    if (vca->state != E_IDLE || v->gate || v->held) return 1;
    return mono_mode() && v->used && (P.gain > 0.0f || P.autog);
}

static void env_attack(struct env *e) { e->state = E_ATTACK; }
static void env_release(struct env *e) { if (e->state != E_IDLE && e->state != E_RELEASE) e->state = E_RELEASE; }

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
        default:                        /* sustain follows the slider; idle is 0 */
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
    v->ad.state = v->ar.state = E_IDLE;
    v->ad.v = v->ar.v = 0.0f;
    v->z1 = v->z2 = v->z3 = v->z4 = v->hz = 0.0f;
    v->z1 = 0.001f;                     /* a kick, as circuit noise: a filter set to self-oscillate starts */
    v->sh_hold = v->sh_out = v->sm_prev = 0.0f;
    v->sh_req = 0;
    v->last_valid = 0;
    for (int k = 0; k < 2; k++) ovco_reset(&v->o[k], v->o[k].ph);
    v->gate = v->held = v->used = 0;
    v->note = -1;
    mm_kill(&v->mm);
}

/* Starts the envelopes the keyboard triggers; those on LFO repeat start now only while the LFO is high */
static void trigger(struct voice *v, int vel)
{
    v->vel = vel * (1.0f / 127);
    if (!P.adtrig || lfo_high) env_attack(&v->ad);
    if (!P.artrig || lfo_high) env_attack(&v->ar);
    v->sh_req = 1;
    mm_trigger(&v->mm);
}

static void voice_start(struct voice *v, int k1, int k2, int vel, int trig)
{
    if (!voice_active(v)) {
        voice_kill(v);                                  /* clean filter and envelopes */
        v->cv[0] = P.port < 1.0f ? last_cv[0] : (float)(k1 - 60) * (1.0f / 12);
        v->cv[1] = P.port < 1.0f ? last_cv[1] : (float)(k2 - 60) * (1.0f / 12);
        trig = 1;
    }
    v->key[0] = k1;
    v->key[1] = k2;
    v->note = k2;
    v->gate = 1;
    v->held = 0;
    v->used = 1;
    v->age = ++age_counter;
    if (trig) trigger(v, vel);
    last_cv[0] = (float)(k1 - 60) * (1.0f / 12);
    last_cv[1] = (float)(k2 - 60) * (1.0f / 12);
}

/* mono modes: the keys held, newest last; voice 0 plays them */
static uint8_t keys[128];
static int nkeys;

static void key_remove(int note)
{
    int n = 0;
    for (int i = 0; i < nkeys; i++)
        if (keys[i] != note) keys[n++] = keys[i];
    nkeys = n;
}

/* Mono and Legato: both VCOs play the newest key. Duo: VCO 1 the lowest, VCO 2 the highest (the Odyssey's
 * keyboard). */
static void mono_play(int vel, int trig)
{
    int lo = keys[nkeys - 1], hi = lo;
    if (P.vmode == VM_DUO)
        for (int i = 0; i < nkeys; i++) {
            if (keys[i] < lo) lo = keys[i];
            if (keys[i] > hi) hi = keys[i];
        }
    voice_start(&voices[0], lo, hi, vel, trig);
}

static void note_on(int note, int vel)
{
    struct voice *v = 0;
    int i;
    if (mono_mode()) {
        key_remove(note);
        int first = nkeys == 0;
        keys[nkeys++] = (uint8_t)note;
        mono_play(vel, P.vmode != VM_LEGATO || first);  /* Mono and Duo trigger on every new key */
        return;
    }
    for (i = 0; i < voice_limit; i++)                   /* same note still sounding: retrigger it */
        if (voices[i].note == note && voice_active(&voices[i])) { v = &voices[i]; break; }
    if (!v)
        for (i = 0; i < voice_limit; i++)
            if (!voice_active(&voices[i])) { v = &voices[i]; break; }
    if (!v) {                                           /* steal: oldest released voice, else oldest */
        struct voice *rel = 0, *old = 0;
        for (i = 0; i < voice_limit; i++) {
            struct voice *c = &voices[i];
            if (!c->gate && !c->held && (!rel || c->age < rel->age)) rel = c;
            if (!old || c->age < old->age) old = c;
        }
        v = rel ? rel : old;
    }
    voice_start(v, note, note, vel, 1);
}

/* releases go through voice_gate() at the next block */
static void key_up(struct voice *v)
{
    if (sustain_pedal) { v->gate = 0; v->held = 1; }
    else v->gate = v->held = 0;
}

static void note_off(int note)
{
    if (mono_mode()) {
        if (!nkeys) return;
        int sounding = keys[nkeys - 1] == note;
        key_remove(note);
        if (nkeys) {
            /* Mono: back to the newest key still down, triggered again; Duo: the other key, no trigger */
            if (P.vmode == VM_DUO || sounding) mono_play((int)(voices[0].vel * 127.0f + 0.5f), P.vmode == VM_MONO);
            return;
        }
        key_up(&voices[0]);
        return;
    }
    for (int i = 0; i < MAX_VOICES; i++)
        if (voices[i].note == note && voices[i].gate) key_up(&voices[i]);
}

static void pedal(int down)
{
    sustain_pedal = down;
    if (down) return;
    for (int i = 0; i < MAX_VOICES; i++) voices[i].held = 0;
}

static void all_off(int hard)
{
    sustain_pedal = 0;
    nkeys = 0;
    for (int i = 0; i < MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        v->used = 0;
        if (hard) voice_kill(v);
        else { v->gate = v->held = 0; env_release(&v->ad); env_release(&v->ar); }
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
    int fx = va_fx_cc(&mo_value[P_FX], cc, &v);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { mo_set(P_FX + fx, v); return; }
    switch (cc) {
    case 1:   wheel = v * (1.0f / 127); return;         /* PPC: vibrato */
    case 0:   bank_msb = (uint8_t)v; return;
    case 64:  pedal(v >= 64); return;
    case 120: all_off(1); return;
    case 11:  expression = v * (1.0f / 127); return;
    case 121: bend = 0.0f; wheel = pressure = expression = 0.0f; pedal(0); return;
    case 123: all_off(0); return;
    }
    for (int p = 0; p < NPARAM; p++)
        if (mo_params[p].cc == cc) { mo_set(p, va_param_scale(&mo_params[p], v)); return; }
}

/* ---------- audio ---------- */

/* per-block scratch, one voice at a time (static: keeps the TGEN stack small) */
static struct { float ad[N], ar[N], noise[N]; } B;
static float lfo_sin[N], lfo_sq[N];
static float dc_in, dc_out;

static __attribute__((noinline)) void noise_block(struct voice *v)
{
    uint32_t r = v->noise;
    if (!P.pink) {                      /* sum of 4 uniforms, RMS 0.5 */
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
            unsigned diff = (unsigned)(last ^ frame) & 255u;
            for (float *row = v->pink; diff; row++, diff >>= 1) {
                r = r * 1664525u + 1013904223u;
                float n = (float)(int32_t)r * (1.0f / 4294967296.0f);
                sum += n - *row;
                *row = n;
            }
            B.noise[i] = sum * 0.125f;
        }
        if (!(frame & 224)) {           /* recompute the running sum now and then: no rounding pile-up */
            sum = 0.0f;
            for (int j = 0; j < 8; j++) sum += v->pink[j];
        }
        v->pink_frame = frame;
        v->pink_sum = sum;
    }
    v->noise = r;
}

/* the LFO edges reach the envelopes once per block (within 0.73 ms) */
static void voice_gates(struct voice *v)
{
    int g = voice_gate(v);
    if (P.adtrig) {
        if (lfo_rise_at >= 0 && g) env_attack(&v->ad);
        if (lfo_fall_at >= 0 && !(lfo_rise_at > lfo_fall_at)) env_release(&v->ad);
    }
    if (P.artrig) {
        if (lfo_rise_at >= 0 && g) env_attack(&v->ar);
        if (lfo_fall_at >= 0 && !(lfo_rise_at > lfo_fall_at)) env_release(&v->ar);
    }
    if (!g) { env_release(&v->ad); env_release(&v->ar); }
}

/* VCF, one sample. Revision 1: 2-pole state-variable (4023, 12 dB/oct). Revisions 2 and 3: 4-pole, solved
 * without a delay in the feedback, input stage saturating. 4035 (Moog-type ladder): the bass thins as the
 * resonance rises. 4075: part of the input is added back, so it keeps more bass, and it clips more softly. */
static inline __attribute__((always_inline)) float vcf(struct voice *v, int rev, float in, float g, float res)
{
    if (rev == REV_1) {
        float r = (1.0f - res) * (1.0f - res) - 0.03f * res;        /* damping 1 (Q 0.5) .. self-oscillation */
        float hp = (in * 0.8f - (2.0f * r + g) * v->z1 - v->z2) / (1.0f + g * (2.0f * r + g));
        float v1 = g * hp;
        float bp = sat(v1 + v->z1);
        v->z1 = bp + v1;
        float v2 = g * bp, lp = v2 + v->z2;
        v->z2 = lp + v2;
        return lp;
    }
    float G = g / (1.0f + g), H = 1.0f - G;
    float k = res * (rev == REV_2 ? 4.2f : 4.4f);
    float S = H * (((G * v->z1 + v->z2) * G + v->z3) * G + v->z4);
    float G2 = G * G;
    float x = rev == REV_2 ? in : in * (1.0f + 0.5f * k);
    float u = (x - k * S) / (1.0f + k * G2 * G2);
    u = rev == REV_2 ? sat(u) : 1.25f * sat(u * 0.8f);
    float t, y;
    t = (u - v->z1) * G; y = t + v->z1; v->z1 = y + t;
    t = (y - v->z2) * G; y = t + v->z2; v->z2 = y + t;
    t = (y - v->z3) * G; y = t + v->z3; v->z3 = y + t;
    t = (y - v->z4) * G; y = t + v->z4; v->z4 = y + t;
    return y;
}

/* the matrix at one control point (sample e of the block) */
static __attribute__((noinline)) void matrix_point(struct voice *v, int e, float *sum)
{
    float src[MM_NSRC];
    src[MM_S_OFF] = 0.0f;
    mm_voice_step(&P.mm, &v->mm, voice_gate(v), src);
    src[MM_S_FENV] = B.ad[e];
    src[MM_S_LENV] = P.vcas ? B.ad[e] : B.ar[e];
    src[MM_S_LFO] = lfo_sin[e];
    src[MM_S_VEL] = v->vel;
    src[MM_S_WHEEL] = wheel;
    src[MM_S_AFTER] = pressure;
    src[MM_S_EXPR] = expression;
    src[MM_S_KEY] = (v->note - 60) * (1.0f / 60);
    mm_sum(&P.mm, src, sum, NDST);
}

/* The voice at one control point (sample e of the block) */
static inline __attribute__((always_inline)) struct ctl control_point(struct voice *v, int e, float base1,
                                                                      float base2, float vib, float amp_scale,
                                                                      float velf, const float *mm)
{
    struct ctl c;
    float sn = lfo_sin[e], sq = lfo_sq[e], ad = B.ad[e], ar = B.ar[e], sh = v->sh_out;
    for (int k = 0; k < 2; k++) {
        float target = (float)(v->key[k] - 60) * (1.0f / 12);
        if (v->cv[k] != target) {
            v->cv[k] += (target - v->cv[k]) * P.port;
            if (__builtin_fabsf(target - v->cv[k]) < 1e-5f) v->cv[k] = target;
        }
    }
    float vibr = vib * sn;
    float o1 = base1 + (P.lf ? 0.0f : v->cv[0]) + vibr
             + P.fma[0][0] * (P.fms[0][0] ? sq * 1.5f : sn * 0.5f)    /* LFO square +-1.5, sine +-0.5 octave */
             + P.fma[0][1] * (P.fms[0][1] ? ad * 9.0f : sh * 2.0f);   /* ADSR +9, S/H +-2 octaves */
    float o2 = base2 + v->cv[1] + vibr
             + (P.fms[1][0] ? 0.0f : P.fma[1][0] * sn * 0.5f)          /* S/H mixer: every sample */
             + P.fma[1][1] * (P.fms[1][1] ? ad * 9.0f : sh * 2.0f);
    if (mm) { o1 += mm[D_PIT1]; o2 += mm[D_PIT2]; }
    c.inc1 = clampf(C4_INC * fexp2(o1), 1e-7f, 0.35f);
    c.inc2 = clampf(C4_INC * fexp2(o2), 1e-7f, 0.35f);
    c.pw1 = clampf(P.pw[0] - P.pwm[0] * (P.pwms[0] ? ad * 0.45f : sn * 0.15f), 0.02f, 0.98f);
    c.pw2 = clampf(P.pw[1] - P.pwm[1] * (P.pwms[1] ? ad * 0.45f : sn * 0.15f), 0.02f, 0.98f);
    float lc = P.lc + velf
             + (P.vfs[0] ? 0.0f : P.vf[0] * (v->cv[0] + P.trans))    /* keyboard 1:1 at full; S/H mixer: every sample */
             + P.vf[1] * (P.vfs[1] ? sn * 2.0f : sh * 3.0f)
             + P.vf[2] * 10.0f * (P.vfs[2] ? ar : ad);
    if (mm) {
        lc += mm[D_CUT] * 5.0f;
        c.pw1 = clampf(c.pw1 - mm[D_PW1] * 0.45f, 0.02f, 0.98f);
        c.pw2 = clampf(c.pw2 - mm[D_PW2] * 0.45f, 0.02f, 0.98f);
    }
    c.x = clampf(PI_FS * fexp2(lc), 1e-4f, 1.4f);
    c.g = tanx(c.x);
    c.amp = ((P.vcas ? ad : ar) * amp_scale + P.gain) * 0.5f;
    return c;
}

/* One voice, one block. Specialised for the filter revision, audio-rate modulation from the S/H mixer
 * (afm) and sync. */
static inline __attribute__((always_inline)) void voice_loop(struct voice *v, float *out, int rev, int afm, int sync)
{
    unsigned dm = P.mm.dstmask;                 /* levels the matrix may raise from zero count as used */
    int on1 = P.mx[1] > 0.0f || (dm & 1u << D_LVL1), on2 = P.mx[2] > 0.0f || (dm & 1u << D_LVL2);
    int saw1 = (on1 && !P.mxs[1]) || (P.sh[0] > 0.0f && !P.shs[0]);
    int pls1 = (on1 && P.mxs[1]) || (P.sh[0] > 0.0f && P.shs[0]) || (P.mx[0] > 0.0f && P.mxs[0]);
    int saw2 = on2 && !P.mxs[2];
    int pls2 = (on2 && P.mxs[2]) || (P.sh[1] > 0.0f && P.shs[1]) || (P.mx[0] > 0.0f && P.mxs[0]);
    float bendt = bend + P.trans;
    float base1 = P.lf ? P.lf_oct + P.fine[0] : P.coarse[0] + P.fine[0] + bendt;
    float base2 = P.coarse[1] + P.fine[1] + bendt;
    float vib = (wheel > pressure ? wheel : pressure) * P.vib;
    float amp_scale = 1.0f - P.vela * (1.0f - v->vel);
    float velf = P.velf * v->vel;
    float la = P.mx[0], l1 = P.mx[1], l2 = P.mx[2], s1 = P.sh[0], s2 = P.sh[1];
    int ring = P.mxs[0], p1m = P.mxs[1], p2m = P.mxs[2], p1s = P.shs[0], p2s = P.shs[1];
    float res = P.res, lag = P.lag, hpg = P.hp_g;
    int hpf = P.hpf || (dm & 1u << D_HPF);
    float fm2 = afm && P.fms[1][0] ? P.fma[1][0] * 2.0f : 0.0f;    /* S/H mixer into VCO 2: +-2 octaves */
    float vf1 = afm && P.vfs[0] ? P.vf[0] * 3.0f : 0.0f;           /* ... into the VCF: +-3 octaves */
    float sh_hold = v->sh_hold, sh_out = v->sh_out, sm = v->sm_prev;
    int sh_at = -1;
    if (P.shtrig) { if (v->sh_req) sh_at = 0; }
    else sh_at = lfo_rise_at;
    v->sh_req = 0;

    struct ctl last = v->last;
    int ramp = v->last_valid;
    for (int i = 0; i < N; i += STEP) {
        v->sh_out = sh_out;
        float sum[NDST];
        if (P.mm.n) {
            matrix_point(v, i + STEP - 1, sum);
            la = clampf(P.mx[0] + sum[D_NOISE], 0.0f, 1.0f);
            l1 = clampf(P.mx[1] + sum[D_LVL1], 0.0f, 1.0f);
            l2 = clampf(P.mx[2] + sum[D_LVL2], 0.0f, 1.0f);
            res = clampf(P.res + sum[D_RES], 0.0f, 1.0f);
            if (dm & 1u << D_HPF) {             /* the knob's law, as in apply() */
                float g = hpf_coef(clampf(mo_value[P_HPF] * (1.0f / 127) + sum[D_HPF], 0.0f, 1.0f));
                hpg = g / (1.0f + g);
            }
        }
        struct ctl now = control_point(v, i + STEP - 1, base1, base2, vib, amp_scale, velf, P.mm.n ? sum : 0);
        struct ctl x = now, d = { 0, 0, 0, 0, 0, 0, 0 };
        if (ramp) {
            const float w = 1.0f / STEP;
            x = last;
            d.inc1 = (now.inc1 - last.inc1) * w; d.inc2 = (now.inc2 - last.inc2) * w;
            d.pw1 = (now.pw1 - last.pw1) * w;    d.pw2 = (now.pw2 - last.pw2) * w;
            d.g = (now.g - last.g) * w;          d.x = (now.x - last.x) * w;
            d.amp = (now.amp - last.amp) * w;
        }
        for (int j = i; j < i + STEP; j++) {
            if (ramp) {
                x.inc1 += d.inc1; x.inc2 += d.inc2; x.pw1 += d.pw1; x.pw2 += d.pw2;
                x.g += d.g; x.x += d.x; x.amp += d.amp;
            }
            float inc2 = x.inc2, g = x.g;
            if (afm) {
                if (fm2 != 0.0f) inc2 = clampf(inc2 * fexp2(fm2 * sm), 1e-7f, 0.35f);
                if (vf1 != 0.0f) g = tanx(clampf(x.x * fexp2(vf1 * sm), 1e-4f, 1.4f));
            }
            /* VCO 1, then VCO 2 (restarted where VCO 1 wrapped, with sync on) */
            float w = ovco_advance(&v->o[0], x.inc1, 0.0f, x.inc1, x.pw1, saw1, pls1);
            if (sync && w >= 0.0f) {
                ovco_advance(&v->o[1], inc2 * (1.0f - w), w, inc2, x.pw2, saw2, pls2);
                ovco_sync(&v->o[1], w, saw2, pls2);
                ovco_advance(&v->o[1], inc2 * w, 0.0f, inc2, x.pw2, saw2, pls2);
            } else {
                ovco_advance(&v->o[1], inc2, 0.0f, inc2, x.pw2, saw2, pls2);
            }
            float sw1, pl1, sw2, pl2, rm = ring ? ovco_ring(&v->o[0], &v->o[1]) : 0.0f;
            ovco_out(&v->o[0], &sw1, &pl1);
            ovco_out(&v->o[1], &sw2, &pl2);
            float n = B.noise[j];
            float mix = la * (ring ? rm : n) + l1 * (p1m ? pl1 : sw1) + l2 * (p2m ? pl2 : sw2);
            sm = s1 * (p1s ? pl1 : sw1) + s2 * (p2s ? pl2 : n);
            if (j == sh_at) sh_hold = sm;
            sh_out += (sh_hold - sh_out) * lag;
            float y = vcf(v, rev, mix * 0.5f, g, res);
            if (hpf) {
                float t = (y - v->hz) * hpg, lp = t + v->hz;
                v->hz = lp + t;
                y -= lp;
            }
            out[j] += y * x.amp;
        }
        last = now;
        ramp = 1;
    }
    v->last = last;
    v->last_valid = 1;
    v->sh_hold = sh_hold; v->sh_out = sh_out; v->sm_prev = sm;
}

#define LOOP(name, rev, afm, sync) \
    static __attribute__((noinline)) void name(struct voice *v, float *out) { voice_loop(v, out, rev, afm, sync); }
LOOP(loop1, REV_1, 0, 0) LOOP(loop1s, REV_1, 0, 1) LOOP(loop1a, REV_1, 1, 0) LOOP(loop1as, REV_1, 1, 1)
LOOP(loop2, REV_2, 0, 0) LOOP(loop2s, REV_2, 0, 1) LOOP(loop2a, REV_2, 1, 0) LOOP(loop2as, REV_2, 1, 1)
LOOP(loop3, REV_3, 0, 0) LOOP(loop3s, REV_3, 0, 1) LOOP(loop3a, REV_3, 1, 0) LOOP(loop3as, REV_3, 1, 1)
static void (*const loops[3][4])(struct voice *, float *) = {
    { loop1, loop1s, loop1a, loop1as }, { loop2, loop2s, loop2a, loop2as }, { loop3, loop3s, loop3a, loop3as },
};

static void render_voice(struct voice *v, float *out)
{
    int noise = ((P.mx[0] > 0.0f || (P.mm.dstmask & 1u << D_NOISE)) && !P.mxs[0]) || (P.sh[1] > 0.0f && !P.shs[1]);
    int afm = (P.fms[1][0] && P.fma[1][0] > 0.0f) || (P.vfs[0] && P.vf[0] > 0.0f);
    voice_gates(v);
    env_block(&v->ad, &P.ad, B.ad);
    env_block(&v->ar, &P.ar, B.ar);
    if (noise) noise_block(v);
    else for (int i = 0; i < N; i++) B.noise[i] = 0.0f;
    loops[P.rev][afm * 2 + P.sync](v, out);
}

/* CPU display (LCD "About" and the PC program): the busiest block of the last half second */
static uint32_t load_peak, load_blocks;

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > mo_cpu_peak) mo_cpu_peak = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        mo_cpu_peak = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

/* ---------- SDK entry points ---------- */

void instrument_init(void)
{
    uint32_t r = 0x1234567u;
    for (int i = 0; i < MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        for (int j = 0; j < 2; j++) {
            r = r * 1664525u + 1013904223u;
            v->o[j].ph = (float)(r >> 8) * (1.0f / 16777216.0f);        /* free-running oscillators */
        }
        voice_kill(v);
        r = r * 1664525u + 1013904223u;
        v->noise = r;
        v->pink_frame = -1;
    }
    nkeys = 0;
    lfo_phase = 0.0f;
    lfo_high = 1;                       /* the square is high in the first half of the cycle */
    dc_in = dc_out = 0.0f;
    mo_params_init();
    apply_dirty();
    mo_panel_init();
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;        /* other system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    if (mo_channel && (st & 0x0F) != mo_channel - 1) return;
    apply_dirty();                              /* a patch change right before a note applies to it */
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1]; note_on(m[1], m[2]); break; }
        /* velocity 0 = note off */
        /* fall through */
    case 0x80: note_off(m[1]); break;
    case 0xB0: control(m[1], m[2]); break;
    case 0xC0: va_patch_program(bank_msb, m[1] & 127); break;
    case 0xD0: pressure = m[1] * (1.0f / 127); break;   /* PPC: vibrato, as CC 1 */
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / (8192 * 12)) * mo_bend; break;
    }
}

static void panel_requests(void)
{
    if (mo_panic) {                             /* also forgets the CPU guard's voice cuts and the peak */
        mo_panic = 0; preview_note = -1; all_off(1); bend = 0.0f; wheel = pressure = expression = 0.0f;
        voice_limit = voice_setting; modarp_ticks_peak = 0;
    }
    if (mo_voices != voice_setting) {
        voice_setting = voice_limit = mo_voices;
        for (int i = voice_limit; i < MAX_VOICES; i++) voice_kill(&voices[i]);
    }
    if (mo_preview && preview_note < 0) { preview_note = last_note; note_on(preview_note, PREVIEW_VEL); }
    else if (!mo_preview && preview_note >= 0) { note_off(preview_note); preview_note = -1; }
}

/* the LFO, shared by all voices: sine (a smoothed triangle) and square, and where the square changed */
static void lfo_block(void)
{
    float ph = lfo_phase;
    lfo_rise_at = lfo_fall_at = -1;
    for (int i = 0; i < N; i++) {
        float prev = ph;
        ph += P.lfo_inc;
        if (ph >= 1.0f) { ph -= 1.0f; if (lfo_rise_at < 0) lfo_rise_at = i; }
        if (prev < 0.5f && ph >= 0.5f && lfo_fall_at < 0) lfo_fall_at = i;
        float t = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
        lfo_sin[i] = t * (1.5f - 0.5f * t * t);
        lfo_sq[i] = ph < 0.5f ? 1.0f : -1.0f;
    }
    lfo_phase = ph;
    lfo_high = ph < 0.5f;
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    float out[N];
    int i;
    apply_dirty();
    panel_requests();
    lfo_block();
    for (i = 0; i < N; i++) out[i] = 0.0f;

    int active = 0;
    for (i = 0; i < MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!voice_active(v)) continue;
        render_voice(v, out);
        active++;
    }
    mo_active = (uint8_t)active;

    /* every slot is overwritten: nothing of the Roland engine reaches the outputs or the effects */
    float gain = P.volume * GAIN;
    float chorus = P.chorus_type >= 2 ? P.chorus : 0.0f;       /* only into a chorus chosen here */
    int left = P.mfx && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        float x = out[i] * gain;
        dc_out = x - dc_in + DC_POLE * dc_out;  /* FPSCR flushes denormals to zero */
        dc_in = x;
        float s = sat(dc_out) * OUT_SCALE;
        for (int c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][left] = s;
        bus[i][left + 1] = s;
        bus[i][VA_SEND_REVERB] = s * P.reverb;
        bus[i][VA_SEND_CHORUS] = s * chorus;
    }

    /* CPU guard: if this block took too long, cut the oldest voice and lower the limit */
    uint32_t t = va_ticks_since(t0);
    modarp_ticks = t;
    if (t > modarp_ticks_peak) modarp_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > MIN_VOICES) {
        modarp_overloads++;
        voice_limit--;
        struct voice *old = 0;
        for (i = 0; i < MAX_VOICES; i++) {
            struct voice *c = &voices[i];
            if (!voice_active(c)) continue;
            if (i >= voice_limit || !old || c->age < old->age) { old = c; if (i >= voice_limit) break; }
        }
        if (old) voice_kill(old);
    }
    mo_voice_limit = (uint8_t)voice_limit;
}

/* installs the CHLD-task hook; the LCD is drawn by the panel code, not here */
int instrument_status(char *line) { (void)line; return 0; }
