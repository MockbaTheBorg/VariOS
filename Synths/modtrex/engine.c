/* Mod-TRex voice engine: TRITON Extreme programs (single, double, drums), combinations of up to 8 timbres and the
 * arpeggiator (A and B). Every sounding oscillator of a note is one voice: multisample zone -> filter (24 dB low pass
 * with resonance, or 12 dB low pass + 12 dB high pass) -> amplifier -> pan and the two effect sends. Envelopes, LFOs
 * and the alternate modulation (AMS) are updated once per 32-frame block; levels are ramped in between. The effects
 * are the VariOS's own (store.c maps the TRITON types onto them).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument: every bus
 * slot is overwritten and all channel messages are consumed.
 *
 * Pitch is from the ROM itself (README "Checks"). No TRITON was available to measure the rest: every curve marked
 * "estimate" is a guess from the parameter ranges and Korg's manuals; README "Estimates" lists them. */
#include "varios.h"
#include "modtrex.h"
#include "fx.h"
#include "patch.h"
#include "tempo.h"

#define N            VA_BLOCK_FRAMES
#define BLOCK_RATE   (VA_SAMPLE_RATE / N)
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         0.58f               /* voice sum -> clipper: Korg's TRITON Extreme plugin level (2026-12-12) */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define PREVIEW_VEL  100
#define MAX_INC      16.0f               /* sample step limit */
#define ROM_RATE     48000.0f            /* the pitch words count from here */

/* ---------- the filter, from Korg's TRITON Extreme plugin (TRITON_Extreme.dll, 2026-12-04) ----------
 * sub_18013C290 / sub_18013C880 (cutoff, resonance, gain: every 768 samples), sub_18013C4D0 / sub_18013DD10 (note-on),
 * sub_180143B90 (per sample). A cutoff sum in frequency steps (0..99 = 0..32767 * 99): the frequency, 56 * (note - 25)
 * x 198 (the cutoff always follows the note, 0.338 steps a semitone), the keyboard track ramp x intensity x 330 x 258
 * >> 14, EG level x (63 x intensity + velocity x velocity intensity / 2 + AMS) / 64, the two AMS (intensity 99 at a
 * full source = 99 steps); index = sum x 41.37 (0..4095, above: open) into the pole table of INT.bin. */
#define FLT_INDEX    (32767.0f * 331.0f / 4.0f / 65536.0f)   /* cutoff steps -> table index */
#define FLT_KEY      (198.0f * 56.0f / 32767.0f)             /* steps a semitone of the note above 25 */
#define FLT_KBD      (330.0f * 258.0f / 16384.0f / 32767.0f) /* steps a keyboard track unit (ramp x semitones x intensity) */
#define FLT_EG       (330.0f / 64.0f / 32767.0f)             /* steps an EG level unit and (63 x intensity) unit */
#define FLT_RATE     (48000.0f / VA_SAMPLE_RATE)             /* the plugin's poles are at 48 kHz */

/* ---------- estimates (no TRITON measured) ---------- */
#define EG_TIME_A    0.01f               /* EG time v (1..99) = A * 2^(v / B) s: 50 -> 0.32 s, 90 -> 5 s, 99 -> 9.4 s */
#define EG_TIME_B    10.0f
#define LFO_HZ_A     0.0586f             /* LFO frequency v = A * 2^(v / B) Hz: 68 -> 4.3 Hz, 99 -> 30 Hz */
#define LFO_HZ_B     11.0f
#define LFO_AMS_OCT  4.0f                /* LFO frequency AMS intensity 99: octaves */
#define LFO_UNITS    40.0f               /* filter LFO intensity 99: cutoff units */
#define AMP_RAMP_DB  12.0f               /* amp keyboard track ramp 99: dB an octave */
#define AMP_LFO      1.0f                /* amp LFO intensity 99: full depth */
#define VEL_DB       36.0f               /* amp velocity intensity 99: range in dB */
#define TIME_AMS_OCT 3.0f                /* EG time AMS intensity 99 at full source: octaves of time */
#define DRUM_LEVEL_B 33.0f               /* drum key level +-99: gain 2^(v / B) */
#define DRUM_TIME_B  32.0f               /* drum attack / decay +-64: times scale 2^(v / B) */
#define FLAM_MS      0.5f                /* arpeggio flam 1: ms between tones */
#define ZONE_DB      0.25f               /* zone level step: dB (0 = as is, factory -95..+11) */
#define PORTA_S      3.0f                /* portamento time 127: seconds (quadratic) */

/* stages 0..2 run after the note starts (the level of the last one holds), 3 is the release */
struct env { int stage, left, nstages; float level, step, to[4]; int time[4]; };
/* the filter EG as Korg's plugin runs it: levels x 330, a segment from base over span by pos (0..65535), a tick every
 * 768 samples at 48 kHz; stage 0 attack, 2 decay, 4 slope, 8 release (+1: falling), 6 stopped */
struct keg { int level, prev, base, span, pos, rate, stage; float tick; };
struct lfo { float phase, fade, fade_step, hz; int wait, wave; float offset, held, last; uint32_t rnd; };

struct voice {
    const struct tx_timbre *tb;         /* 0 = free */
    const uint8_t *o;                   /* oscillator block of the program */
    const int16_t *pcm;
    const struct tx_sample *s;
    const uint8_t *dk;                  /* drum key, or 0 */
    uint8_t key, vel, down, held, released, fading, started, src, mono, group, keyoff_start;
    int8_t osc;
    uint32_t pos, loop, end;
    int dir;                            /* 1 forward, -1 reverse */
    uint8_t looping;
    float frac, ratio;                  /* base step at the note */
    float glide, glide_step;            /* portamento: cents still to go */
    int delay;
    struct env peg, feg, aeg;           /* feg: only its level, for the AMS source (keg runs it) */
    struct keg keg;
    struct lfo lfo[2];
    float note_cents;                   /* key and pitch slope, for AMS note number */
    float cut_a, cut_b, reso;           /* filter A / B cutoff sum at the note (steps); resonance x 332 */
    float eg_a, eg_b;                   /* filter EG: steps a level step, with velocity */
    float gain, pan, send1, send2;
    float f[6], pa, pb, fgain, fk;      /* filter: 4 low pass stages, 2 high pass; poles (< 0: unset), input gain, feedback */
    float amp[4];
    uint32_t age;
};

static struct voice voices[TX_MAX_VOICES];
static uint32_t age;
static int voice_limit = TX_DEF_VOICES, voice_setting = TX_DEF_VOICES;
static float bend, pressure, expression = 1.0f, ch_volume = 1.0f;
static float cc[128];                   /* controllers 0..1 */
static float poly_at[128];
static int sustain_down, bank_msb, bank_lsb;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks, rnd_state = 0x12345678u;
volatile uint32_t tx_cpu, tx_blocks;
volatile uint8_t tx_voice_limit = TX_DEF_VOICES, tx_active;
uint32_t tx_ticks, tx_ticks_peak, tx_overloads;

/* ---------- math ---------- */

typedef union { float f; uint32_t u; } fbits;

static inline float fexp2(float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 60.0f) x = 60.0f;
    int i = (int)(x + 64.5f) - 64;
    float f = x - (float)i;
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    fbits b;
    b.u = (uint32_t)(i + 127) << 23;
    return p * b.f;
}

static inline float db(float d) { return fexp2(d * 0.16609640f); }
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float absf(float x) { return x < 0.0f ? -x : x; }
static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}
static inline float s8(uint8_t v) { return (float)(int8_t)v; }
static uint32_t rnd(void) { rnd_state = rnd_state * 1664525u + 1013904223u; return rnd_state >> 8; }
static float rnd1(void) { return (float)(rnd() & 0xFFFF) * (1.0f / 32768.0f) - 1.0f; }

static float eg_blocks(int v)
{
    if (v <= 0) return 0.0f;
    return EG_TIME_A * fexp2((float)v * (1.0f / EG_TIME_B)) * BLOCK_RATE;
}

/* TABLE 1 **1-7: an intensity byte as semitones (-12.00..+12.00, finer near 0) */
static float semis(uint8_t b)
{
    int v = (int8_t)b;
    if (v <= -61) return -1.2f - (float)(-61 - v) * 0.2f;
    if (v <= -51) return -0.55f - (float)(-51 - v) * 0.05f;
    if (v <= 50) return (float)v * 0.01f;
    if (v <= 60) return 0.55f + (float)(v - 51) * 0.05f;
    return 1.2f + (float)(v - 61) * 0.2f;
}

/* TABLE 1 **1-5: key-on delay in blocks; -1 = key off */
static int delay_blocks(int d)
{
    int ms;
    if (d >= 0x61) return -1;
    if (d <= 0x19) ms = d * 2;
    else if (d <= 0x28) ms = 60 + (d - 0x1A) * 10;
    else if (d <= 0x38) ms = 250 + (d - 0x29) * 50;
    else ms = 1100 + (d - 0x39) * 100;
    return (int)((float)ms * (BLOCK_RATE / 1000.0f));
}

/* ---------- alternate modulation sources (TABLE 1 **1-4) ---------- */

static float kbd_track(const uint8_t *o, int at, int note);
static float amp_track(const uint8_t *o, int note);

static float ams(const struct voice *v, int src)
{
    switch (src) {
    case 0: return 0.0f;
    case 1: return v->peg.level * (1.0f / 99.0f);
    case 2: return v->feg.level * (1.0f / 99.0f);
    case 3: return v->aeg.level * (1.0f / 99.0f);
    case 4: return v->lfo[0].last;
    case 5: return v->lfo[1].last;
    case 6: case 7: case 8: case 9: {                   /* filter keyboard track: +/+, +/-, 0/+, +/0 */
        float k = kbd_track(v->o, O_FKEY_LOW, v->key) * (1.0f / 2.0f);
        if (src == 7) return absf(k);
        if (src == 8) return k > 0.0f ? k : 0.0f;
        if (src == 9) return k < 0.0f ? -k : 0.0f;
        return k;
    }
    case 10: case 11: case 12: case 13: {
        float k = amp_track(v->o, v->key) * (1.0f / AMP_RAMP_DB);
        if (src == 11) return absf(k);
        if (src == 12) return k > 0.0f ? k : 0.0f;
        if (src == 13) return k < 0.0f ? -k : 0.0f;
        return k;
    }
    case 14: return (float)(v->key - 60) * (1.0f / 64.0f);
    case 15: return (float)v->vel * (1.0f / 127.0f);
    case 16: return poly_at[v->key & 127];
    case 17: return pressure;
    case 18: return bend;
    case 19: return cc[1];
    case 20: return cc[2];
    case 21: return clampf(cc[1] + 0.5f * pressure, 0.0f, 1.0f);
    case 22: return clampf(cc[2] + 0.5f * pressure, 0.0f, 1.0f);
    case 23: return cc[4];
    case 24: return cc[16] * 2.0f - 1.0f;
    case 25: return cc[18];
    case 26: return cc[17] * 2.0f - 1.0f;
    case 27: return cc[19] * 2.0f - 1.0f;
    case 28: return cc[20] * 2.0f - 1.0f;
    case 29: return cc[21] * 2.0f - 1.0f;
    case 30: return cc[17];
    case 31: return cc[19];
    case 32: return cc[20];
    case 33: return cc[21];
    case 34: return cc[64] >= 0.5f ? 1.0f : 0.0f;
    case 35: return cc[65] >= 0.5f ? 1.0f : 0.0f;
    case 36: return cc[66] >= 0.5f ? 1.0f : 0.0f;
    case 37: return cc[67] >= 0.5f ? 1.0f : 0.0f;
    case 38: return cc[80] >= 0.5f ? 1.0f : 0.0f;
    case 39: return cc[81] >= 0.5f ? 1.0f : 0.0f;
    case 40: return cc[82] >= 0.5f ? 1.0f : 0.0f;
    case 41: return cc[83];
    case 42: return va_tempo() * (1.0f / 240.0f);
    }
    return 0.0f;
}

/* AMS source byte and intensity byte (-99..99) -> -1..1 */
static float ams_int(const struct voice *v, uint8_t src, uint8_t amt) { return src ? ams(v, src) * s8(amt) * (1.0f / 99.0f) : 0.0f; }

/* EG level modulation (the plugin's sub_18013A110 amp, sub_18013B980 filter): added to the level, intensity x source
 * x 667 >> 14 in 330 a level step, a full source 12288: amount (ams_int) 1 = 150 level steps. Switch bits: 0 off,
 * 1 plus, 2 or 3 minus */
static float eg_lmod(int sw, float amount)
{
    sw &= 3;
    return sw == 0 ? 0.0f : (sw & 2 ? -amount : amount) * (99.0f * 667.0f * 12288.0f / 16384.0f / 330.0f);
}

/* keyboard track (Parameter Guide 3-2a, 4-2a). Filter: cutoff octaves (positive = up) at intensity +50. Ramp low +43 /
 * high -43 leave the cutoff alone, low -62 / high +62 follow the pitch: one octave of cutoff an octave of keys.
 * Amplifier: dB; a positive ramp raises the volume away from the keys between key low and key high. */
/* log2(x), x > 0, absolute error below 4e-5 */
static inline float flog2(float x)
{
    fbits b;
    b.f = x;
    float e = (float)((int)((b.u >> 23) & 255) - 127);
    b.u = (b.u & 0x7FFFFFu) | 0x3F800000u;
    float m = b.f;
    return e + (-2.78681295f + (5.04687604f + (-3.49249428f + (1.59390136f + (-0.404867174f + 0.0434289078f * m) * m) * m) * m) * m);
}

/* the plugin's keyboard track ramp (sub_18013DD10): key low, ramp low, key high, ramp high; ramp x semitones */
static int flt_ramp(const uint8_t *a, int note)
{
    int lo = a[0], rl = (int8_t)a[1], hi = a[2], rh = (int8_t)a[3];
    if (lo > hi) return note < lo && note > hi ? rh * (note - hi) + rl * (lo - note) : 0;
    if (note < lo) return rl * (lo - note);
    if (note > hi) return rh * (note - hi);
    return 0;
}

/* a table of 33 (the resonance's), linear between its entries, at x 0..32767 */
static float flt_lerp(const uint16_t *t, float x)
{
    int k = clampi((int)x >> 10, 0, 31);
    return (float)t[k] + (float)(t[k + 1] - t[k]) * (x - (float)(k << 10)) * (1.0f / 1024.0f);
}

/* cutoff sum (steps) -> the plugin's pole x 32768 at 48 kHz (0: open) */
static float flt_pole48(float steps)
{
    float i = steps * FLT_INDEX;
    if (i < 0.0f) i = 0.0f;
    if (i > 4095.0f) return 0.0f;
    int k = (int)i >> 3;
    const uint16_t *t = tx_flt;
    return (float)t[k] - (float)(t[k] - t[k + 1]) * (i - (float)(k << 3)) * 0.125f;
}

/* that pole at our rate, for the same time constant */
static float flt_pole(float p48) { return p48 > 0.0f ? fexp2(FLT_RATE * flog2(p48 * (1.0f / 32768.0f))) : 0.0f; }

static float kbd_track(const uint8_t *o, int at, int note)
{
    int lo = o[at], hi = o[at + 2];
    if (note < lo) return (s8(o[at + 1]) - 43.0f) * (1.0f / 105.0f) * (float)(lo - note) * (1.0f / 12.0f);
    if (note > hi) return (s8(o[at + 3]) + 43.0f) * (1.0f / 105.0f) * (float)(note - hi) * (1.0f / 12.0f);
    return 0.0f;
}

static float amp_track(const uint8_t *o, int note)
{
    int lo = o[O_AKEY_LOW], hi = o[O_AKEY_HIGH];
    if (note < lo) return s8(o[O_ARAMP_LOW]) * (AMP_RAMP_DB / 99.0f) * (float)(lo - note) * (1.0f / 12.0f);
    if (note > hi) return s8(o[O_ARAMP_HIGH]) * (AMP_RAMP_DB / 99.0f) * (float)(note - hi) * (1.0f / 12.0f);
    return 0.0f;
}

/* ---------- envelopes ---------- */

static void env_stage(struct env *e, int stage)
{
    e->stage = stage;
    e->left = e->time[stage];
    if (!e->left) { e->level = e->to[stage]; e->step = 0.0f; return; }
    e->step = (e->to[stage] - e->level) / (float)e->left;
}

static float env_step(struct env *e)
{
    while (!e->left && e->stage < e->nstages - 1) env_stage(e, e->stage + 1);
    if (e->left) {
        e->level += e->step;
        if (!--e->left) e->level = e->to[e->stage];
    }
    return e->level;
}

/* EG time AMS: switch bits per segment (2 bits each: 1 +, 3 -), shift: segment 0 attack, 1 decay, 2 slope, 3 release */
static float time_mod(const struct voice *v, uint8_t sw1, uint8_t sw2, uint8_t s1, uint8_t a1, uint8_t s2, uint8_t a2, int seg, int high_first)
{
    int sh = high_first ? 6 - 2 * seg : 2 * seg;
    float oct = 0.0f;
    int b1 = (sw1 >> sh) & 3, b2 = (sw2 >> sh) & 3;
    if (b1 == 1) oct -= ams_int(v, s1, a1) * TIME_AMS_OCT;
    else if (b1 == 3) oct += ams_int(v, s1, a1) * TIME_AMS_OCT;
    if (b2 == 1) oct -= ams_int(v, s2, a2) * TIME_AMS_OCT;
    else if (b2 == 3) oct += ams_int(v, s2, a2) * TIME_AMS_OCT;
    return fexp2(oct);
}

/* ---------- the filter EG (Korg's plugin: sub_18013C4D0 note-on, sub_18013BF30 attack, sub_18013BCE0 next segment,
 * sub_18013C100 release, sub_18013B980 a segment, sub_18013B870 a tick; tables in INT.bin's FLT1) ---------- */

#define KEG_TICK     (768.0f * VA_SAMPLE_RATE / 48000.0f)    /* samples a tick */

static int ams_src(const struct voice *v, uint8_t src) { return src ? (int)(ams(v, src) * 12288.0f) : 0; }

/* a time knob (sub_18013B740): below 64 shorter, above 64 towards top */
static int keg_knob(int t, int k, int top)
{
    if (k < 64) return t - ((t * (64 - k)) >> 6);
    if (k > 64 && t < top) return t + ((261 * (top - t) * (k - 64)) >> 14);
    return t;
}

/* start a segment towards level lv (-99..99) in time t (0..99); lsw: level modulation switch, shift: of the time
 * modulation switches (0 attack, 2 decay, 4 slope, 6 release) */
static void keg_segment(struct voice *v, int stage, int t, int lv, int lsw, int shift)
{
    const uint8_t *o = v->o;
    const uint16_t *rise = tx_flt + TX_FLT_EG, *fall = rise + 100, *mod = fall + 800;
    struct keg *g = &v->keg;
    int to = 330 * lv, li = (int8_t)o[O_FEG_AMS_L_INT];
    lsw &= 3;
    if (lsw && li) to += (667 * (lsw & 2 ? -li : li) * ams_src(v, o[O_FEG_AMS_L])) >> 14;
    to = clampi(to, -32767, 32767);
    if (to > g->level) { g->stage = stage; g->base = g->level; g->span = to - g->level; g->pos = 0; }
    else { g->stage = stage + 1; g->base = to; g->span = g->level - to; g->pos = 0xFFFF; }
    int m = 0;
    const uint8_t sw[2] = { o[O_FEG_SW1], o[O_FEG_SW2] }, src[2] = { o[O_FEG_AMS_T1], o[O_FEG_AMS_T2] };
    const int8_t in[2] = { (int8_t)o[O_FEG_AMS_T1_INT], (int8_t)o[O_FEG_AMS_T2_INT] };
    for (int k = 0; k < 2; k++) {
        int b = (sw[k] >> shift) & 3;
        if (b && in[k]) m += (331 * (b & 2 ? in[k] : -in[k]) * ams_src(v, src[k])) >> 14;
    }
    m *= 2;
    t = clampi(t, 0, 99);
    if (g->stage & 1) {
        int c = m + 12288;
        const uint16_t *r = fall + 8 * t;
        int rt = c < 0 ? r[0] : c > 28672 ? r[7] : r[c >> 12] + ((((c & 0xFFF) >> 4) * (r[(c >> 12) + 1] - r[c >> 12])) >> 8);
        g->rate = rt < 1 ? 1 : rt;
    } else {
        int c = clampi((m + 32768) >> 8, 0, 255);
        uint32_t r = (uint32_t)rise[t] * mod[c];
        g->rate = r > 0xFFFF00u ? 0xFFFF : r < 0x100u ? 1 : (int)(r >> 8);
    }
}

/* one tick; 1 when the segment is done */
static int keg_step(struct keg *g)
{
    int done;
    if (g->stage & 1) {
        uint32_t p = ((uint32_t)g->pos * (uint32_t)g->rate) >> 16;
        g->pos = p > 0x400u ? (int)p : 0;
        int out = g->pos ? ((g->pos - 1024) >> 6) + g->pos - 1024 : 0;
        g->level = g->base + (int)(((int64_t)out * g->span) >> 16);
        done = g->pos == 0;
    } else {
        int p = g->pos + g->rate;
        if (p > 0xFFDC) p = 0xFFFF;
        g->pos = p;
        g->level = g->base + (int)(((uint32_t)p * (uint32_t)g->span) >> 16);
        done = p == 0xFFFF;
    }
    return done;
}

static void keg_release(struct voice *v)
{
    const uint8_t *fe = v->o + O_FEG;
    keg_segment(v, 8, keg_knob(fe[7], tx_value[P_RELEASE], 90), (int8_t)fe[8], 0, 6);
}

static void keg_next(struct voice *v)
{
    const uint8_t *o = v->o, *fe = o + O_FEG;
    int t;
    switch (v->keg.stage) {
    case 0: case 1:                                     /* decay; a drum key's decay */
        t = keg_knob(fe[3], tx_value[P_DECAY], 99) + (v->dk ? s8(v->dk[DS_DECAY]) : 0);
        keg_segment(v, 2, t, (int8_t)fe[4], o[O_FEG_SWL] >> 4, 2);
        break;
    case 2: case 3:
        keg_segment(v, 4, keg_knob(fe[5], tx_value[P_DECAY], 99), (int8_t)fe[6], 0, 4);
        break;
    case 4: case 5:
        if (!v->released) { v->keg.stage = 6; break; }
        keg_release(v);
        break;
    default:
        v->keg.stage = 6;
    }
}

static void keg_start(struct voice *v)
{
    const uint8_t *o = v->o, *fe = o + O_FEG;
    struct keg *g = &v->keg;
    int lv = 330 * (int8_t)fe[0], li = (int8_t)o[O_FEG_AMS_L_INT], sw = o[O_FEG_SWL] & 3;
    if (sw && li) lv += (667 * (sw & 2 ? -li : li) * ams_src(v, o[O_FEG_AMS_L])) >> 14;
    g->level = clampi(lv, -32767, 32767);
    int t = fe[1], k = tx_value[P_ATTACK];
    if (k < 64) t -= (t * (64 - k)) >> 6;
    if (v->dk) t += s8(v->dk[DS_ATTACK]);
    keg_segment(v, 0, t, (int8_t)fe[2], o[O_FEG_SWL] >> 2, 0);
    keg_step(g);
    g->prev = g->level;
    g->tick = KEG_TICK;
}

/* the level (-99..99) for this block, moving linearly over each tick as the plugin's filter does */
static float keg_block(struct voice *v)
{
    struct keg *g = &v->keg;
    g->tick -= (float)N;
    while (g->tick <= 0.0f) {
        g->prev = g->level;
        if (g->stage != 6 && keg_step(g)) keg_next(v);
        g->tick += KEG_TICK;
    }
    float l = (float)g->level + (float)(g->prev - g->level) * (g->tick * (1.0f / KEG_TICK));
    return l * (1.0f / 330.0f);
}

/* ---------- voices ---------- */

static void voice_release(struct voice *v)
{
    if (!v->tb || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    if (!v->started) {
        if (v->keyoff_start) { v->delay = 1; v->released = 0; return; }   /* key-off oscillator: starts now */
        v->tb = 0;
        return;
    }
    env_stage(&v->peg, 3);
    keg_release(v);
    env_stage(&v->aeg, 3);
}

static void all_off(int cut)
{
    for (int i = 0; i < TX_MAX_VOICES; i++) {
        if (cut) voices[i].tb = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
}

static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < TX_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->tb || v->fading) continue;
        float score = v->aeg.level * (1.0f / 99.0f) * v->gain + (v->released ? 0.0f : 4.0f);
        if (!best || score < best_score || (score == best_score && v->age < best->age)) best = v, best_score = score;
    }
    if (best) best->fading = 1;
}

static struct voice *new_voice(void)
{
    int active = 0;
    for (int i = 0; i < TX_MAX_VOICES; i++) active += voices[i].tb && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < TX_MAX_VOICES; i++) if (!voices[i].tb) return &voices[i];
    for (int i = 0; i < TX_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

/* the framework's tempo (tempo.h): a sound writes its own there when it loads (menu.c) */
static float tempo(void) { return va_tempo(); }

static void lfo_start(struct voice *v, int k)
{
    const uint8_t *l = v->o + (k ? O_LFO2 : O_LFO1);
    struct lfo *f = &v->lfo[k];
    f->wave = l[L_WAVE] & 31;
    if (l[L_SYNC] & 0x80) {                             /* tempo sync: base note x times */
        static const float beats[8] = { 0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f, 4.0f / 3.0f, 2.0f, 4.0f };
        float b = beats[(l[L_SYNC] >> 4) & 7] * (float)((l[L_SYNC] & 15) + 1);
        f->hz = tempo() * (1.0f / 60.0f) / b;
    } else f->hz = LFO_HZ_A * fexp2((float)l[L_FREQ] * (1.0f / LFO_HZ_B));
    f->hz *= fexp2((ams_int(v, l[L_AMS1], l[L_AMS1_INT]) + ams_int(v, l[L_AMS2], l[L_AMS2_INT])) * LFO_AMS_OCT);
    if (l[L_WAVE] & 0x80) f->phase = 0.0f;              /* key sync */
    else {
        float x = (float)(tx_blocks & 0xFFFFFu) * f->hz * (1.0f / BLOCK_RATE);
        f->phase = x - (float)(int)x;
    }
    f->offset = s8(l[L_OFFSET]) * (1.0f / 99.0f);
    float d = eg_blocks(l[L_DELAY]), fd = eg_blocks(l[L_FADE]);
    f->wait = (int)d;
    f->fade = fd > 1.0f ? 0.0f : 1.0f;
    f->fade_step = fd > 1.0f ? 1.0f / fd : 1.0f;
    f->held = rnd1();
    f->rnd = rnd();
    f->last = 0.0f;
}

/* TABLE 1 **1-6 waveforms, phase 0..1 -> -1..1 */
static float lfo_wave(struct lfo *f, float p, int wrapped)
{
    float tri = p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
    switch (f->wave) {
    case 1: { float q = p + 0.25f; if (q >= 1.0f) q -= 1.0f; return q < 0.25f ? 4.0f * q : q < 0.75f ? 2.0f - 4.0f * q : 4.0f * q - 4.0f; }
    case 2: if (wrapped) f->held = 0.5f + 0.5f * rnd1(); return tri * f->held;          /* triangle, random depth */
    case 3: return 2.0f * p - 1.0f;
    case 4: return 1.0f - 2.0f * p;
    case 5: return p < 0.5f ? 1.0f : -1.0f;
    case 6: { float x = p < 0.5f ? p * 2.0f - 0.5f : 1.5f - p * 2.0f; return x * (3.0f - 4.0f * x * x); }   /* sine (cubic) */
    case 7: return p < 0.5f ? tri : tri * 0.5f;                                           /* guitar: estimate */
    case 8: return tri * absf(tri);
    case 9: { float x = 1.0f - p; return 2.0f * x * x - 1.0f; }
    case 10: return 2.0f * p * p - 1.0f;
    case 11: return (float)(int)(tri * 2.0f + 2.0f) * 0.5f - 1.0f;                     /* step triangle 4 */
    case 12: return (float)(int)(tri * 3.0f + 3.0f) * (1.0f / 3.0f) - 1.0f;
    case 13: return (float)(int)(p * 4.0f) * (2.0f / 3.0f) - 1.0f;                     /* step saw 4 */
    case 14: return (float)(int)(p * 6.0f) * 0.4f - 1.0f;
    case 15: case 16: case 17: if (wrapped) f->held = rnd1(); return f->held;           /* sample and hold */
    case 18: case 19: case 20: if (wrapped) f->held = rnd1(); return f->held;           /* vector: estimate */
    default: return tri;
    }
}

static float lfo_step(struct lfo *f)
{
    if (f->wait > 0) { f->wait--; f->last = 0.0f; return 0.0f; }
    f->fade = clampf(f->fade + f->fade_step, 0.0f, 1.0f);
    float p = f->phase;
    f->phase += f->hz * (1.0f / BLOCK_RATE);
    int wrapped = f->phase >= 1.0f;
    if (wrapped) f->phase -= (float)(int)f->phase;
    float w = lfo_wave(f, p, wrapped);
    w = (w + f->offset) / (1.0f + absf(f->offset));
    f->last = w * f->fade;
    return f->last;
}

/* the zone of multisample (bank, number) for a note; also its region */
static const struct tx_zone *zone_for(int bank, int number, int note, const struct tx_region **reg)
{
    int r = tx_region_of(bank);
    if (r < 0 || !tx_rom[r].present || number >= tx_rom[r].nms) return 0;
    const struct tx_region *g = &tx_rom[r];
    const struct tx_ms *m = &g->ms[number];
    const struct tx_zone *z = 0;
    for (int k = 0; k < m->nzones; k++) {
        const struct tx_zone *q = &g->zone[m->first + k];
        if (q->sample == 0x7FFF) continue;
        z = q;
        if (q->top >= note) break;
    }
    if (z && (z->sample & 0x8000)) *reg = &tx_rom[0];
    else *reg = g;
    return z;
}

static float timbre_pan(const struct tx_timbre *tb, int pan)
{
    if (!pan) return 0.5f + 0.4f * rnd1();
    if (tb->pan != 255) {
        if (!tb->pan) return 0.5f + 0.4f * rnd1();
        pan += tb->pan - 64;
    }
    return clampf((float)(clampi(pan, 1, 127) - 1) * (1.0f / 126.0f), 0.0f, 1.0f);
}

/* one oscillator voice. key: the played key (after transpose); s: the sample; cents: its pitch at the note */
static struct voice *start(const struct tx_timbre *tb, int osc, const struct tx_region *g, int sample, float cents,
                           int key, int vel, float level, const uint8_t *dk, int src, int reverse, int offset)
{
    if (sample < 0 || sample >= g->nsamples || !g->loc[sample]) return 0;
    const uint8_t *p = tb->prog;
    const uint8_t *o = p + (osc ? PR_OSC2 : PR_OSC1);
    struct voice *v = new_voice();
    const struct tx_sample *s = &g->sample[sample];
    v->tb = tb;
    v->o = o;
    v->osc = (int8_t)osc;
    v->s = s;
    v->pcm = tx_cache + g->loc[sample] - 1u;
    v->dk = dk;
    v->key = (uint8_t)key;
    v->vel = (uint8_t)vel;
    v->src = (uint8_t)src;
    v->down = 1;
    v->held = v->released = v->fading = v->started = v->keyoff_start = 0;
    v->mono = 0;
    v->group = dk ? dk[DK_GROUP] : 0;
    if (reverse) {
        v->pos = s->rstart; v->end = s->rend; v->loop = s->rend; v->dir = -1; v->looping = 0;
    } else {
        v->pos = offset && !(s->flags & 4) ? s->ostart : s->start;
        v->loop = s->loop; v->end = s->end; v->dir = 1;
        v->looping = !(s->flags & 0x80) && s->end > s->loop;
    }
    v->frac = 0.0f;
    v->ratio = ROM_RATE * (1.0f / VA_SAMPLE_RATE) * fexp2((cents + (float)s->pitch * (100.0f / 128.0f)) * (1.0f / 1200.0f));
    v->glide = v->glide_step = 0.0f;
    v->note_cents = cents;
    for (int k = 0; k < 2; k++) lfo_start(v, k);
    v->peg.level = v->feg.level = v->aeg.level = 0.0f;
    v->lfo[0].last = v->lfo[1].last = 0.0f;

    /* pitch EG (common): start, attack to attack level, decay to 0; release to the release level */
    const uint8_t *pe = p + PR_PEG;
    float pt = fexp2(-ams_int(v, p[PR_PEG_AMST], p[PR_PEG_AMST_INT]) * TIME_AMS_OCT);
    struct env *e = &v->peg;
    e->nstages = 2;
    e->level = s8(pe[0]) + s8(pe[0]) * ams_int(v, p[PR_PEG_AMS1], p[PR_PEG_AMS1_INT]);
    e->to[0] = s8(pe[2]) + s8(pe[2]) * ams_int(v, p[PR_PEG_AMS2], p[PR_PEG_AMS2_INT]);
    e->time[0] = (int)(eg_blocks(pe[1]) * pt);
    e->to[1] = 0.0f; e->time[1] = (int)(eg_blocks(pe[3]) * pt);
    e->to[2] = 0.0f; e->time[2] = 0;
    e->to[3] = s8(pe[5]); e->time[3] = (int)eg_blocks(pe[4]);

    /* amp EG */
    float lv;
    int swl;
    float knob_a = fexp2((float)((int)tx_value[P_ATTACK] - 64) * (1.0f / 16.0f));
    float knob_d = fexp2((float)((int)tx_value[P_DECAY] - 64) * (1.0f / 16.0f));
    float knob_r = fexp2((float)((int)tx_value[P_RELEASE] - 64) * (1.0f / 16.0f));
    float da = dk ? fexp2(s8(dk[DS_ATTACK]) * (1.0f / DRUM_TIME_B)) : 1.0f;
    float dd = dk ? fexp2(s8(dk[DS_DECAY]) * (1.0f / DRUM_TIME_B)) : 1.0f;

    const uint8_t *ae = o + O_AEG;
    lv = ams_int(v, o[O_AEG_AMS_L], o[O_AEG_AMS_L_INT]);
    swl = o[O_AEG_SWL];
    e = &v->aeg;
    e->nstages = 3;
    e->level = clampf((float)ae[0] + eg_lmod(swl, lv), 0.0f, 99.3f);
    e->to[0] = clampf((float)ae[2] + eg_lmod(swl >> 2, lv), 0.0f, 99.3f);
    e->to[1] = clampf((float)ae[4] + eg_lmod(swl >> 4, lv), 0.0f, 99.3f);
    e->to[2] = (float)ae[6];
    e->to[3] = 0.0f;
    const uint8_t t1 = o[O_AEG_AMS_T1], b1 = o[O_AEG_AMS_T1_INT], t2 = o[O_AEG_AMS_T2], b2 = o[O_AEG_AMS_T2_INT];
    e->time[0] = (int)(eg_blocks(ae[1]) * knob_a * da * time_mod(v, o[O_AEG_SW1], o[O_AEG_SW2], t1, b1, t2, b2, 0, 0));
    e->time[1] = (int)(eg_blocks(ae[3]) * knob_d * dd * time_mod(v, o[O_AEG_SW1], o[O_AEG_SW2], t1, b1, t2, b2, 1, 0));
    e->time[2] = (int)(eg_blocks(ae[5]) * dd * time_mod(v, o[O_AEG_SW1], o[O_AEG_SW2], t1, b1, t2, b2, 2, 0));
    e->time[3] = (int)(eg_blocks(ae[7]) * knob_r * time_mod(v, o[O_AEG_SW1], o[O_AEG_SW2], t1, b1, t2, b2, 3, 0));

    /* filter: base cutoffs with keyboard tracking, EG intensity with velocity */
    const uint8_t *fa = o + O_FILTER_A, *fb = o + O_FILTER_B;
    /* the note with the oscillator's octave and transpose; a drum key's cutoff offset 5243 / 64 x 198 a step */
    int note = clampi(key + 12 * (int8_t)o[O_OCTAVE] + (int8_t)o[O_TRANSPOSE], 0, 127);
    float kt = (float)flt_ramp(o + O_FKEY_LOW, note);
    float cut_knob = (float)((int)tx_value[P_CUTOFF] - 64) * 0.5f + (dk ? s8(dk[DS_CUTOFF]) * (5243.0f / 64.0f * 198.0f / 32767.0f) : 0.0f);
    float follow = (float)(note - 25) * FLT_KEY;
    v->cut_a = (float)fa[F_FREQ] + follow + kt * s8(fa[F_KBD]) * FLT_KBD + cut_knob;
    v->cut_b = (float)fb[F_FREQ] + follow + kt * s8(fb[F_KBD]) * FLT_KBD + (o[O_FILTER_TYPE] ? 0.0f : cut_knob);
    float egk = fexp2((float)((int)tx_value[P_EGINT] - 64) * (1.0f / 32.0f));
    v->eg_a = (63.0f * s8(fa[F_EG_INT]) + 0.5f * (float)vel * s8(fa[F_EG_VEL])) * FLT_EG * egk;
    v->eg_b = (63.0f * s8(fb[F_EG_INT]) + 0.5f * (float)vel * s8(fb[F_EG_VEL])) * FLT_EG * egk;
    v->reso = 332.0f * ((float)o[O_RESO] + (float)((int)tx_value[P_RESO] - 64) + (dk ? s8(dk[DS_RESO]) : 0.0f));

    /* amplifier: level, velocity, keyboard track, trim (estimates) */
    float x = (float)vel * (1.0f / 127.0f), vs = s8(o[O_AMP_VEL]) * (1.0f / 99.0f);
    float d = -VEL_DB * (vs >= 0.0f ? vs * (1.0f - x) : -vs * x);
    d += amp_track(o, key);
    float al = (float)o[O_AMP_LEVEL] * (1.0f / 127.0f);
    v->gain = db(d) * level * al * al;                  /* the trim is the filter's input gain */
    int pan = o[O_PAN] & 0x7F;
    if (dk && (o[O_PAN] & 0x80)) pan = dk[DK_PAN];
    v->pan = timbre_pan(tb, pan);
    float t1s = tb->send1 == 255 ? 1.0f : (float)tb->send1 * (1.0f / 127.0f);
    float t2s = tb->send2 == 255 ? 1.0f : (float)tb->send2 * (1.0f / 127.0f);
    v->send1 = (float)(dk && (o[O_PAN] & 0x80) ? dk[DK_SEND1] : o[O_SEND1]) * (1.0f / 127.0f) * t1s;
    v->send2 = (float)(dk && (o[O_PAN] & 0x80) ? dk[DK_SEND2] : o[O_SEND2]) * (1.0f / 127.0f) * t2s;

    for (int k = 0; k < 6; k++) v->f[k] = 0.0f;
    for (int k = 0; k < 4; k++) v->amp[k] = 0.0f;
    v->pa = v->pb = -1.0f;
    v->age = ++age;
    int dl = delay_blocks(o[O_DELAY]);
    int tdl = delay_blocks(tb->delay);
    if (dl < 0 || tdl < 0) { v->keyoff_start = 1; v->delay = 1 << 30; }
    else v->delay = dl + tdl;
    if (!v->delay) {
        v->started = 1;
        env_stage(&v->peg, 0);
        keg_start(v);
        env_stage(&v->aeg, 0);
    }
    return v;
}

/* the oscillator's pitch at a key, in cents against the sample's root */
static float osc_cents(const struct tx_timbre *tb, const uint8_t *o, int key, int root, int tune)
{
    float slope = s8(o[O_SLOPE]) * 0.1f;
    float semi = 60.0f + (float)(key - 60) * slope + 12.0f * s8(o[O_OCTAVE]) + s8(o[O_TRANSPOSE]) - (float)root;
    int16_t t = (int16_t)(o[O_TUNE] << 8 | o[O_TUNE + 1]);
    return semi * 100.0f + (float)t + (float)tune + (float)tb->detune;
}

static int vel_in(int vel, int lo, int hi) { return lo <= hi ? vel >= lo && vel <= hi : vel >= hi && vel <= lo; }

static void play_osc(const struct tx_timbre *tb, int osc, int key, int vel, float level, int src)
{
    const uint8_t *o = tb->prog + (osc ? PR_OSC2 : PR_OSC1);
    if (!vel_in(vel, o[O_VEL_BOTTOM], o[O_VEL_TOP])) return;
    int hi = vel >= o[O_VEL_SW];
    const uint8_t *m = o + (hi ? O_HI_MS : O_LO_MS);
    int bank = o[hi ? O_HI_BANK : O_LO_BANK], number = (m[0] & 0x3F) << 8 | m[1];
    int zkey = clampi(key + 12 * (int8_t)o[O_OCTAVE] + (int8_t)o[O_TRANSPOSE], 0, 127);
    const struct tx_region *g;
    const struct tx_zone *z = zone_for(bank, number, zkey, &g);
    if (!z) return;
    int sample = z->sample & 0x7FFF;
    float zl = (float)o[hi ? O_HI_LEVEL : O_LO_LEVEL] * (1.0f / 127.0f) * db((float)z->level * ZONE_DB);
    int r = tx_region_of(bank);
    int noff = r >= 0 && (tx_rom[r].ms[number].flags & 1);
    start(tb, osc, g, sample, osc_cents(tb, o, key, z->root, z->tune), key, vel, level * zl, 0, src, (m[0] & 0x40) != 0,
          (m[0] & 0x80) && !noff);
}

/* a drum program: the kit's key plays its drum sample at the sample's own pitch */
static void play_drum(const struct tx_timbre *tb, int key, int vel, float level, int src)
{
    if (tb->kit < 0) return;
    const uint8_t *k = tx_cur.kits[(int)tb->kit] + 16 + key * DK_KEY;
    if (!(k[DK_FLAGS] & 4)) return;                     /* receive note on: disabled */
    const uint8_t *d = k + (vel >= k[DK_VEL_SW] ? DK_HI : DK_LO);
    int r = tx_region_of(d[DS_BANK]), n = (d[DS_MSB] & 0x3F) << 8 | d[DS_LSB];
    if (r < 0 || !tx_rom[r].present || n >= tx_rom[r].ndrums) return;
    if (k[DK_GROUP])                                    /* exclusive group: the others of the group stop */
        for (int i = 0; i < TX_MAX_VOICES; i++)
            if (voices[i].tb == tb && voices[i].group == k[DK_GROUP]) voices[i].fading = 1;
    const uint8_t *o = tb->prog + PR_OSC1;
    int16_t t = (int16_t)(o[O_TUNE] << 8 | o[O_TUNE + 1]);
    float cents = s8(d[DS_TRANSPOSE]) * 100.0f + s8(d[DS_TUNE]) + (float)t + (float)tb->detune;
    float l = level * clampf(fexp2(s8(d[DS_LEVEL]) * (1.0f / DRUM_LEVEL_B)), 0.0f, 4.0f) * (float)o[O_HI_LEVEL] * (1.0f / 127.0f);
    struct voice *v = start(tb, 0, &tx_rom[r], tx_rom[r].drum[n], cents, key, vel, l, k, src, (d[DS_FLAGS] & 2) != 0,
                            (d[DS_FLAGS] & 1) != 0);
    if (v) v->group = k[DK_GROUP];
}

static int listens(const struct tx_timbre *tb, int ch)
{
    if (!tx_channel) return 1;                          /* omni */
    int base = tx_channel - 1;
    if (tb->channel < 16) return tb->channel == ch;
    return ch == base;
}

/* cuts every voice when the sound has changed */
static void arp_reset(void);
static void drop_stale(void)
{
    static uint32_t loads;
    if (!tx_ready || loads != tx_loads) {
        loads = tx_loads;
        for (int i = 0; i < TX_MAX_VOICES; i++) voices[i].tb = 0;
        arp_reset();
    }
}

static int mode_of(const struct tx_timbre *tb) { return tb->prog[PR_MODE] & 3; }
static int mono_of(const struct tx_timbre *tb) { return tb->force_mode ? tb->force_mode >= 2 : (tb->prog[PR_MODE] & 4) != 0; }
static int legato_of(const struct tx_timbre *tb) { return tb->force_mode ? tb->force_mode == 3 : (tb->prog[PR_MODE] & 8) != 0; }

static float porta_blocks(const struct tx_timbre *tb, const uint8_t *o)
{
    int t = tb->porta != 255 ? tb->porta : (o[O_PORTA] & 1) ? o[O_PORTA_TIME] : 0;
    float x = (float)t * (1.0f / 127.0f);
    return PORTA_S * x * x * BLOCK_RATE;
}

/* a note to one timbre, from the keys (src 0) or arpeggiator A / B (1 / 2) */
static void timbre_note_on(const struct tx_timbre *tb, int key, int vel, int src)
{
    int k = clampi(key + tb->transpose, 0, 127);
    float level = (float)tb->volume * (1.0f / 127.0f);
    level *= level;
    int mono = mono_of(tb), legato = legato_of(tb), mode = mode_of(tb);
    struct voice *old[2] = { 0, 0 };
    for (int i = 0; i < TX_MAX_VOICES; i++) {           /* the same key again, or mono: let the old notes go */
        struct voice *v = &voices[i];
        if (v->tb != tb || v->src != src) continue;
        if (mono && mode != 2) {
            if (legato && v->down && !v->released && v->osc >= 0 && v->osc < 2 && !old[v->osc]) { old[v->osc] = v; continue; }
            v->fading = 1;
        } else if (v->key == k && mode != 2) voice_release(v);
    }
    if (mode == 2) { play_drum(tb, k, vel, level, src); return; }
    for (int osc = 0; osc < (mode == 1 ? 2 : 1); osc++) {
        if ((tb->osc_select == 1 && osc == 1) || (tb->osc_select == 2 && osc == 0 && mode == 1)) continue;
        const uint8_t *o = tb->prog + (osc ? PR_OSC2 : PR_OSC1);
        struct voice *v = old[osc];
        if (v) {                                        /* legato: the playing voice glides to the new key */
            float from = v->note_cents;
            const struct tx_region *g;
            int hi = v->vel >= o[O_VEL_SW];
            const uint8_t *m = o + (hi ? O_HI_MS : O_LO_MS);
            const struct tx_zone *z = zone_for(o[hi ? O_HI_BANK : O_LO_BANK], (m[0] & 0x3F) << 8 | m[1],
                                               clampi(k + 12 * (int8_t)o[O_OCTAVE] + (int8_t)o[O_TRANSPOSE], 0, 127), &g);
            float to = z ? osc_cents(tb, o, k, z->root, z->tune) : from + (float)(k - v->key) * 100.0f;
            v->note_cents = to;
            v->ratio *= fexp2((to - from) * (1.0f / 1200.0f));
            float pb = porta_blocks(tb, o);
            v->glide += from - to;
            v->glide_step = pb > 1.0f ? v->glide / pb : v->glide;
            v->key = (uint8_t)k;
            continue;
        }
        int before = 0;
        struct voice *last = 0;
        for (int i = 0; i < TX_MAX_VOICES; i++)         /* portamento from the last note of this oscillator */
            if (voices[i].tb == tb && voices[i].osc == osc && (!last || voices[i].age > last->age)) last = &voices[i];
        if (last) before = 1;
        float from = last ? last->note_cents : 0.0f;
        play_osc(tb, osc, k, vel, level, src);
        struct voice *nv = 0;
        for (int i = 0; i < TX_MAX_VOICES; i++)
            if (voices[i].tb == tb && voices[i].osc == osc && (!nv || voices[i].age > nv->age)) nv = &voices[i];
        float pb = porta_blocks(tb, o);
        if (nv && nv != last && before && pb > 1.0f) {
            nv->glide = from - nv->note_cents;
            nv->glide_step = nv->glide / pb;
        }
        if (nv) nv->mono = (uint8_t)mono;
    }
}

static void timbre_note_off(const struct tx_timbre *tb, int key, int src)
{
    int k = clampi(key + tb->transpose, 0, 127);
    if (tb->prog[PR_MODE] & 0x80) return;               /* hold */
    for (int i = 0; i < TX_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (v->tb != tb || v->src != src || v->key != k || (!v->down && !v->keyoff_start)) continue;
        if (v->dk && !(v->dk[DK_FLAGS] & 8)) continue;  /* receive note off: disabled */
        v->down = 0;
        if (sustain_down && !v->keyoff_start) v->held = 1;
        else voice_release(v);
    }
}

static int in_zone(const struct tx_timbre *tb, int key, int vel)
{
    int kt = tb->key_top, kb = tb->key_bottom;
    if (kb <= kt ? key < kb || key > kt : key > kb && key < kt) return 0;
    return vel_in(vel, tb->vel_bottom, tb->vel_top);
}

/* ---------- arpeggiator ---------- */

struct arp_note { uint8_t key, vel; };
struct arp_state {
    struct arp_note held[TX_MAX_HELD];
    int nheld, ndown;                   /* ndown: keys really down (latch keeps the rest) */
    int running, step, cycle, octave, dir;
    float clock;                        /* blocks to the next step */
    int swing_wait;
    struct { uint8_t key, on; int blocks, delay, vel; } out[TX_MAX_HELD * 4];
    int nout;
};
static struct arp_state arps[2];

static void arp_reset(void)
{
    for (int a = 0; a < 2; a++) {
        struct arp_state *s = &arps[a];
        s->nheld = s->ndown = s->running = s->nout = 0;
    }
}

static int arp_on(int a)
{
    int p = tx_value[P_ARP];
    if (p == 1) return 0;
    if (p == 2) return a == 0 || tx_cur.arp[1].on;
    return tx_cur.arp[a].on;
}

static int timbre_arp(const struct tx_timbre *tb) { return tx_cur.combi ? tb->arp : 1; }

static void arp_send(int a, int key, int vel, int on)
{
    for (int t = 0; t < tx_cur.ntimbres; t++) {
        const struct tx_timbre *tb = &tx_cur.t[t];
        if (timbre_arp(tb) != a + 1) continue;
        if (on) { if (in_zone(tb, key, vel)) timbre_note_on(tb, key, vel, a + 1); }
        else timbre_note_off(tb, key, a + 1);
    }
}

static void arp_flush(int a)
{
    struct arp_state *s = &arps[a];
    for (int i = 0; i < s->nout; i++) if (s->out[i].on) arp_send(a, s->out[i].key, 0, 0);
    s->nout = 0;
}

static float step_blocks(int a)
{
    static const float res[6] = { 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f };
    int r = (tx_cur.arp[a].set[AR_OCT_RES] >> 2) & 7;
    return res[r > 5 ? 5 : r] * 60.0f / tempo() * BLOCK_RATE;
}

static void arp_key(int a, int key, int vel, int on)
{
    struct arp_state *s = &arps[a];
    const uint8_t *set = tx_cur.arp[a].set;
    if (on) {
        if (!s->ndown && (set[AR_FLAGS] & 2)) s->nheld = 0;           /* latch: a new chord replaces the old */
        if (s->nheld < TX_MAX_HELD) {
            int i = s->nheld;
            if (set[AR_FLAGS] & 1)                      /* sort */
                while (i > 0 && s->held[i - 1].key > key) { s->held[i] = s->held[i - 1]; i--; }
            s->held[i].key = (uint8_t)key; s->held[i].vel = (uint8_t)vel;
            s->nheld++;
        }
        s->ndown++;
        if (!s->running) {
            s->running = 1;
            s->step = 0; s->cycle = 0; s->octave = 0; s->dir = 1; s->clock = 0.0f;     /* (key sync or not) */
        }
    } else {
        if (s->ndown > 0) s->ndown--;
        if (!(set[AR_FLAGS] & 2)) {
            for (int i = 0; i < s->nheld; i++)
                if (s->held[i].key == key) {
                    for (int j = i; j + 1 < s->nheld; j++) s->held[j] = s->held[j + 1];
                    s->nheld--;
                    break;
                }
            if (!s->nheld) { s->running = 0; arp_flush(a); }
        }
    }
}

static void arp_emit(int a, int key, int vel, float gate_blocks, int delay)
{
    struct arp_state *s = &arps[a];
    if (key < 0 || key > 127 || s->nout >= (int)(sizeof s->out / sizeof s->out[0])) return;
    int i = s->nout++;
    s->out[i].key = (uint8_t)key;
    s->out[i].on = 0;
    s->out[i].vel = clampi(vel, 1, 127);
    s->out[i].delay = delay;
    s->out[i].blocks = (int)gate_blocks + delay;
    if (s->out[i].blocks < delay + 1) s->out[i].blocks = delay + 1;
}

/* the notes of one step */
static void arp_step(int a)
{
    struct arp_state *s = &arps[a];
    const struct tx_arp *ar = &tx_cur.arp[a];
    const uint8_t *set = ar->set;
    int octaves = (set[AR_OCT_RES] & 3) + 1, n = s->nheld;
    if (!n) return;
    float len = step_blocks(a);
    int gate = tx_value[P_GATE] != 64 && set[AR_GATE] <= 100 ? clampi(set[AR_GATE] + (int)tx_value[P_GATE] - 64, 0, 100) : set[AR_GATE];
    int vset = set[AR_VEL];
    if (ar->number < 5) {                               /* preset patterns: up, down, alt 1, alt 2, random */
        int total = n * octaves, idx = s->step, k;
        int pat = ar->number;
        if (pat == 0) k = idx % total;
        else if (pat == 1) k = total - 1 - idx % total;
        else if (pat == 2) { int p = total > 1 ? 2 * total - 2 : 1; int q = idx % p; k = q < total ? q : p - q; }
        else if (pat == 3) { int p = 2 * total; int q = idx % p; k = q < total ? q : p - 1 - q; }
        else k = (int)(rnd() % (uint32_t)total);
        const struct arp_note *h = &s->held[k % n];
        int key = h->key + 12 * (k / n);
        int vel = vset >= 128 ? h->vel : vset;
        arp_emit(a, key, vel, len * (float)(gate > 100 ? 100 : gate) * 0.01f, 0);
        s->step++;
        return;
    }
    /* user pattern: TABLE 8 */
    const uint8_t *p = ar->pattern;
    int length = clampi(p[AP_LENGTH], 1, 48), type = (p[AP_MODE] >> 2) & 3, motion = p[AP_MODE] & 3;
    int fixed = (p[AP_MODE] & 0x10) != 0, all = (p[AP_MODE] & 0x20) != 0;
    int st = s->step % length;
    if (st == 0 && s->step) {                           /* a new cycle: octave motion */
        s->cycle++;
        if (motion == 0) s->octave = s->cycle % octaves;
        else if (motion == 1) s->octave = octaves - 1 - s->cycle % octaves;
        else if (motion == 2) { int q = octaves > 1 ? s->cycle % (2 * octaves - 2) : 0; s->octave = q < octaves ? q : 2 * octaves - 2 - q; }
    }
    const uint8_t *q = p + AP_STEPS + st * 6;
    int mask = q[5] | (q[4] & 15) << 8;
    int sg = q[1];
    float g = gate == 101 ? (sg == 0 ? -1.0f : sg > 100 ? 1.0f : (float)sg * 0.01f) : (float)(gate > 100 ? 100 : gate) * 0.01f;
    if (gate == 101 && sg == 0) { s->step++; return; }
    int flam = (int8_t)q[3], nt = 0;
    for (int t = 0; t < 12; t++) {
        if (!(mask >> t & 1)) continue;
        int key, vel;
        const struct arp_note *h;
        if (fixed) {
            if (!all && t >= n) continue;
            key = p[AP_TONES + t];
            h = &s->held[0];
        } else {
            int idx = t;
            if (type == 0 && t >= n) continue;                      /* as played */
            if (type == 2) idx = t + s->cycle;                      /* running up */
            else if (type == 3) { int per = n > 1 ? 2 * n - 2 : 1; int c = (t + s->cycle) % per; idx = c < n ? c : per - c; }
            h = &s->held[idx % n];
            key = h->key + 12 * (idx / n) * (type == 1 ? 1 : 0);
        }
        key += (int8_t)q[0];
        int sv = q[2];
        vel = vset == 128 ? h->vel : vset == 129 ? (sv >= 128 ? h->vel : sv) : vset;
        int delay = (int)((float)(flam >= 0 ? nt : 11 - nt) * absf((float)flam) * FLAM_MS * (BLOCK_RATE / 1000.0f));
        if (motion == 3)
            for (int o = 0; o < octaves; o++) arp_emit(a, key + 12 * o, vel, len * g, delay);
        else arp_emit(a, key + 12 * s->octave, vel, len * g, delay);
        nt++;
    }
    s->step++;
}

static void arp_block(void)
{
    for (int a = 0; a < 2; a++) {
        struct arp_state *s = &arps[a];
        /* the notes in flight */
        int k = 0;
        for (int i = 0; i < s->nout; i++) {
            if (!s->out[i].on && s->out[i].delay <= 0) { arp_send(a, s->out[i].key, s->out[i].vel, 1); s->out[i].on = 1; }
            s->out[i].delay--;
            if (--s->out[i].blocks <= 0) { if (s->out[i].on) arp_send(a, s->out[i].key, 0, 0); continue; }
            s->out[k++] = s->out[i];
        }
        s->nout = k;
        if (!s->running || !arp_on(a)) continue;
        s->clock -= 1.0f;
        if (s->clock > 0.0f) continue;
        float len = step_blocks(a);
        int swing = (int8_t)tx_cur.arp[a].set[AR_SWING];
        s->clock += len;
        if (s->step & 1) s->clock -= len * (float)swing * 0.005f;
        else s->clock += len * (float)swing * 0.005f;
        arp_step(a);
    }
}

/* which arpeggiator a key goes to (-1: none); also tells whether the key plays the timbres itself */
static int arp_for(const struct tx_timbre *tb, int key, int vel)
{
    int a = timbre_arp(tb) - 1;
    if (a < 0 || !arp_on(a)) return -1;
    const uint8_t *set = tx_cur.arp[a].set;
    if (!in_zone(tb, key, vel)) return -1;
    if (key > set[AR_TOP_KEY] || key < set[AR_BOTTOM_KEY] || vel > set[AR_TOP_VEL] || vel < set[AR_BOTTOM_VEL]) return -1;
    return a;
}

/* ---------- notes from the keys ---------- */

static void note_on(int ch, int key, int vel)
{
    drop_stale();
    if (!tx_ready) return;
    int to_arp[2] = { 0, 0 };
    for (int t = 0; t < tx_cur.ntimbres; t++) {
        const struct tx_timbre *tb = &tx_cur.t[t];
        if (!listens(tb, ch)) continue;
        int a = arp_for(tb, key, vel);
        if (a >= 0) {
            to_arp[a] = 1;
            if (!(tx_cur.arp[a].set[AR_FLAGS] & 8)) continue;       /* keyboard: the key also plays */
        }
        if (in_zone(tb, key, vel)) timbre_note_on(tb, key, vel, 0);
    }
    for (int a = 0; a < 2; a++) if (to_arp[a]) arp_key(a, key, vel, 1);
}

static void note_off(int ch, int key)
{
    int to_arp[2] = { 0, 0 };
    for (int t = 0; t < tx_cur.ntimbres; t++) {
        const struct tx_timbre *tb = &tx_cur.t[t];
        if (!listens(tb, ch)) continue;
        int a = timbre_arp(tb) - 1;
        if (a >= 0 && arp_on(a)) to_arp[a] = 1;
        timbre_note_off(tb, key, 0);
    }
    for (int a = 0; a < 2; a++) if (to_arp[a]) arp_key(a, key, 0, 0);
}

/* ---------- MIDI ---------- */

static void sustain(int down)
{
    sustain_down = down;
    if (!down)
        for (int i = 0; i < TX_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
}

static float level_curve(int v) { float x = (float)v * (1.0f / 127.0f); return x * x; }

static struct va_nrpn nrpn;

static void control(int c, int value)
{
    int id = va_nrpn(&nrpn, c, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) c = id;
    int fx = va_fx_cc(&tx_value[P_FX], c, &value);
    if (fx >= 0) { tx_set(P_FX + fx, value); return; }
    if (c >= 0 && c < 128) cc[c] = (float)value * (1.0f / 127.0f);
    switch (c) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 7: ch_volume = level_curve(value); return;
    case 11: expression = level_curve(value); return;
    case 64: sustain(value >= 64); return;
    case 120: all_off(1); arp_reset(); return;
    case 121:
        for (int i = 0; i < 128; i++) cc[i] = 0.0f;
        cc[16] = cc[17] = cc[19] = cc[20] = cc[21] = 0.5f;
        pressure = bend = 0.0f; expression = 1.0f; sustain(0);
        return;
    case 123: all_off(0); for (int a = 0; a < 2; a++) { arps[a].nheld = arps[a].ndown = 0; arps[a].running = 0; arp_flush(a); } return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (tx_params[p].cc == c && c) tx_set(p, va_param_scale(&tx_params[p], value));
    }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;
    va_midi_consume = 1;
    int ch = st & 0x0F;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(ch, last_note, m[2] & 127); break; }
        note_off(ch, m[1] & 127);
        break;
    case 0x80: note_off(ch, m[1] & 127); break;
    case 0xA0: poly_at[m[1] & 127] = (float)(m[2] & 127) * (1.0f / 127.0f); break;
    case 0xB0: if (!tx_channel || ch == tx_channel - 1) control(m[1] & 127, m[2] & 127); break;
    case 0xC0:          /* CC0 = list entry, CC32 = 0 programs, 1 combinations; CC0 100..109 our user banks */
        if (tx_channel && ch != tx_channel - 1) break;
        if (bank_msb >= VA_USER_BANK_CC) { va_patch_program(bank_msb, m[1] & 127); va_service_wake = 1; break; }
        tx_user = 0;
        tx_request_program(bank_msb, bank_lsb != 0, m[1] & 127);
        va_service_wake = 1;
        break;
    case 0xD0: if (!tx_channel || ch == tx_channel - 1) pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: if (!tx_channel || ch == tx_channel - 1) bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

/* one block of samples at step inc; returns the frames produced */
static int fetch(struct voice *v, float inc, float *x)
{
    const int16_t *a = v->pcm;
    uint32_t pos = v->pos;
    float frac = v->frac;
    int i;
    if (v->dir < 0) {
        for (i = 0; i < N; i++) {
            if (pos <= v->end) break;
            float s0 = (float)a[pos], b = (float)a[pos - 1];
            x[i] = (s0 + frac * (b - s0)) * (1.0f / 32768.0f);
            frac += inc;
            int k = (int)frac;
            frac -= (float)k;
            pos = (uint32_t)k >= pos ? 0 : pos - (uint32_t)k;
        }
    } else {
        uint32_t ls = v->loop, le = v->end, len = le - ls;
        int looping = v->looping;
        for (i = 0; i < N; i++) {
            if (pos >= le && !looping) break;
            uint32_t next = pos + 1;
            float b = next >= le ? (looping ? (float)a[ls] : 0.0f) : (float)a[next];
            float s0 = (float)a[pos];
            x[i] = (s0 + frac * (b - s0)) * (1.0f / 32768.0f);
            frac += inc;
            int k = (int)frac;
            frac -= (float)k;
            pos += (uint32_t)k;
            if (looping) while (pos >= le) pos -= len;
        }
    }
    v->pos = pos;
    v->frac = frac;
    return i;
}

static inline float clip1(float x) { return x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x; }

/* the plugin's voice filter (sub_180143B90), samples in -1..1 (its +-32767): input x gain; low pass: four one-pole
 * stages y = u - (u - y) p, the first two outputs doubled, the resonance taken from the last (u = in - k y4); low +
 * high pass: two such low pass stages (doubled), then two one-pole high passes h = u - s, s = u - h pb. Pole, gain
 * and feedback move linearly over the block (the plugin: over its 768-sample tick). Every stage is clipped to -1..1,
 * as the plugin's are; a low pass stage whose input is already within -1..1 needs no clip of its own: with the pole
 * in 0..1 its output lies between its input and its last output. */
static void filter(struct voice *v, float *x, int lphp, float pa, float pb, float gain, float fk)
{
    pa = clampf(pa, 0.0f, 1.0f);
    float a0 = v->pa < 0.0f ? pa : v->pa, b0 = v->pb < 0.0f ? pb : v->pb, g0 = v->pa < 0.0f ? gain : v->fgain;
    float k0 = v->pa < 0.0f ? fk : v->fk;
    float da = (pa - a0) * (1.0f / N), db_ = (pb - b0) * (1.0f / N), dg = (gain - g0) * (1.0f / N), dk = (fk - k0) * (1.0f / N);
    float y1 = v->f[0], y2 = v->f[1], y3 = v->f[2], y4 = v->f[3], h1 = v->f[4], h2 = v->f[5];
    for (int i = 0; i < N; i++) {
        a0 += da; b0 += db_; g0 += dg; k0 += dk;
        float u = x[i] * g0, w;
        if (!lphp) {
            u = clip1(u - k0 * y4);
            y1 = u - (u - y1) * a0;
            w = clip1(y1 + y1);
            y2 = w - (w - y2) * a0;
            w = clip1(y2 + y2);
            y3 = w - (w - y3) * a0;
            y4 = y3 - (y3 - y4) * a0;
            x[i] = y4;
        } else {
            y1 = clip1(u - (u - y1) * a0);
            w = clip1(y1 + y1);
            y2 = w - (w - y2) * a0;
            w = clip1(y2 + y2);
            float hp = clip1(w - h1);
            h1 = clip1(w - hp * b0);
            float out = clip1(hp - h2);
            h2 = clip1(hp - out * b0);
            x[i] = out;
        }
    }
    v->f[0] = y1; v->f[1] = y2; v->f[2] = y3; v->f[3] = y4; v->f[4] = h1; v->f[5] = h2;
    v->pa = pa; v->pb = pb; v->fgain = gain; v->fk = fk;
}

struct blockp { float cents, ext_bend; };

static void render_voice(struct voice *v, const struct blockp *P, float out[4][N])
{
    const struct tx_timbre *tb = v->tb;
    const uint8_t *p = tb->prog, *o = v->o;
    if (!v->started) {
        if (v->fading) { v->tb = 0; return; }
        if (--v->delay > 0) return;
        v->started = 1;
        env_stage(&v->peg, 0);
        keg_start(v);
        env_stage(&v->aeg, 0);
    }
    float pe = env_step(&v->peg), fe = v->feg.level = keg_block(v), ae = env_step(&v->aeg);
    float l1 = lfo_step(&v->lfo[0]), l2 = lfo_step(&v->lfo[1]);
    if (v->keyoff_start && !v->released && v->aeg.stage == 2 && !v->aeg.left) voice_release(v);

    /* pitch */
    float jsy = cc[1];
    float lfo1_int = semis(o[O_LFO1_PITCH]) + semis(o[O_LFO1_JSY]) * jsy + semis(o[O_LFO1_AMS_INT]) * (o[O_LFO1_AMS] ? ams(v, o[O_LFO1_AMS]) : 0.0f);
    float lfo2_int = semis(o[O_LFO2_PITCH]) + semis(o[O_LFO2_JSY]) * jsy + semis(o[O_LFO2_AMS_INT]) * (o[O_LFO2_AMS] ? ams(v, o[O_LFO2_AMS]) : 0.0f);
    float peg_int = semis(o[O_PEG_INT]) + semis(o[O_PEG_AMS_INT]) * (o[O_PEG_AMS] ? ams(v, o[O_PEG_AMS]) : 0.0f);
    float b;
    if (tb->bend != 127) b = bend * (float)tb->bend;
    else b = bend >= 0.0f ? bend * s8(o[O_JS_X_UP]) : -bend * s8(o[O_JS_X_DOWN]);
    float semi = pe * (1.0f / 99.0f) * peg_int + l1 * lfo1_int + l2 * lfo2_int + b +
                 (cc[16] * 2.0f - 1.0f) * s8(o[O_RIBBON]) + semis(o[O_PITCH_AMS_INT]) * (o[O_PITCH_AMS] ? ams(v, o[O_PITCH_AMS]) : 0.0f);
    if (v->glide != 0.0f) {
        v->glide -= v->glide_step;
        if ((v->glide_step > 0.0f && v->glide < 0.0f) || (v->glide_step < 0.0f && v->glide > 0.0f)) v->glide = 0.0f;
    }
    float inc = clampf(v->ratio * fexp2((semi * 100.0f + v->glide + P->cents) * (1.0f / 1200.0f)), 0.0f, MAX_INC);

    static float x[N];
    int n = fetch(v, inc, x);
    for (int i = n; i < N; i++) x[i] = 0.0f;

    /* filter (the plugin's; LFO amounts are estimates): cutoff sums in steps, the poles from INT.bin's table */
    const uint8_t *fa = o + O_FILTER_A, *fb = o + O_FILTER_B;
    float fl1 = ams_int(v, o[O_FLFO1_AMS], fa[F_LFO1_AMS_INT]), fl2 = ams_int(v, o[O_FLFO2_AMS], fa[F_LFO2_AMS_INT]);
    float ega = v->eg_a + ams_int(v, o[O_FEG_AMS], fa[F_EG_AMS_INT]) * (99.0f * 63.0f * FLT_EG);
    float ua = v->cut_a + fe * ega
             + l1 * (s8(fa[F_LFO1]) + s8(fa[F_LFO1_JSY]) * cc[2] + fl1 * 99.0f) * (LFO_UNITS / 99.0f)
             + l2 * (s8(fa[F_LFO2]) + s8(fa[F_LFO2_JSY]) * cc[2] + fl2 * 99.0f) * (LFO_UNITS / 99.0f)
             + (ams_int(v, fa[F_AMS1], fa[F_AMS1_INT]) + ams_int(v, fa[F_AMS2], fa[F_AMS2_INT])) * 99.0f;
    float pa48 = flt_pole48(ua), pa = flt_pole(pa48), pb = 0.0f, gain, fk = 0.0f;
    int trim = o[O_TRIM] > 99 ? 99 : o[O_TRIM];
    if (o[O_FILTER_TYPE] == 0) {
        /* resonance: 332 a step plus its AMS, limited by the pole (reso_max) and the input gain lowered for it
         * (reso_gain): gain = trim x (reso_gain x (k / 2 + 2048) >> 15) >> 11, feedback k / 16384 */
        const uint16_t *rmax = tx_flt + TX_FLT_CUTOFF, *rgain = rmax + TX_FLT_RESO;
        float r = clampf(v->reso + ams_int(v, o[O_RESO_AMS], o[O_RESO_AMS_INT]) * 32670.0f, 0.0f, 32767.0f);
        float lim = flt_lerp(rmax, pa48);
        float k = pa48 <= 16384.0f ? (r < lim ? r : lim) : lim >= 32767.0f ? r : lim * r * (1.0f / 32768.0f);
        float tv = trim == 99 ? 32767.0f : 331.0f * (float)trim;
        gain = clampf(tv * (flt_lerp(rgain, r) * (k * 0.5f + 2048.0f) * (1.0f / 32768.0f)) * (1.0f / 2048.0f), 0.0f, 32767.0f);
        fk = k * (1.0f / 16384.0f);
    } else {
        float egb = v->eg_b + ams_int(v, o[O_FEG_AMS], fb[F_EG_AMS_INT]) * (99.0f * 63.0f * FLT_EG);
        float ub = v->cut_b + fe * egb
                 + l1 * (s8(fb[F_LFO1]) + s8(fb[F_LFO1_JSY]) * cc[2]) * (LFO_UNITS / 99.0f)
                 + l2 * (s8(fb[F_LFO2]) + s8(fb[F_LFO2_JSY]) * cc[2]) * (LFO_UNITS / 99.0f)
                 + (ams_int(v, fb[F_AMS1], fb[F_AMS1_INT]) + ams_int(v, fb[F_AMS2], fb[F_AMS2_INT])) * 99.0f;
        pb = flt_pole(flt_pole48(ub));
        gain = trim == 99 ? 13107.0f : (float)((265 * trim) >> 1);
    }
    filter(v, x, o[O_FILTER_TYPE] != 0, pa, pb, gain * (1.0f / 65536.0f), fk);

    /* amplifier */
    float am = 1.0f + ams_int(v, o[O_AMP_AMS], o[O_AMP_AMS_INT]);
    float t1 = (s8(o[O_AMP_LFO1]) * (1.0f / 99.0f) + ams_int(v, o[O_AMP_LFO1_AMS], o[O_AMP_LFO1_AMS_INT])) * AMP_LFO;
    float t2 = (s8(o[O_AMP_LFO2]) * (1.0f / 99.0f) + ams_int(v, o[O_AMP_LFO2_AMS], o[O_AMP_LFO2_AMS_INT])) * AMP_LFO;
    am *= clampf(1.0f - absf(t1) * 0.5f + t1 * 0.5f * l1, 0.0f, 2.0f) * clampf(1.0f - absf(t2) * 0.5f + t2 * 0.5f * l2, 0.0f, 2.0f);
    float level = v->gain * ae * (1.0f / 99.0f) * clampf(am, 0.0f, 2.0f) * ch_volume * expression;
    int dead = n < N || (v->aeg.stage == 3 && (!v->aeg.left || v->aeg.level < 0.01f)) ||
               (v->aeg.stage == 2 && !v->aeg.left && v->aeg.level < 0.01f);
    if (v->fading) level = 0.0f, dead = 1;
    float pan = clampf(v->pan + ams_int(v, o[O_PAN_AMS], o[O_PAN_AMS_INT]) * 0.5f, 0.0f, 1.0f);
    float sr = tx_cur.send_rv == 1 ? v->send1 : tx_cur.send_rv == 2 ? v->send2 : 0.0f;
    float sc = tx_cur.send_ch == 1 ? v->send1 : tx_cur.send_ch == 2 ? v->send2 : 0.0f;
    float target[4] = {
        level * (1.0f - pan * pan), level * (1.0f - (1.0f - pan) * (1.0f - pan)),
        level * sr * (float)tx_value[P_RVSEND] * (1.0f / 64.0f), level * sc * (float)tx_value[P_CHSEND] * (1.0f / 64.0f),
    };
    if (tx_value[P_RVTYPE] == 1) target[2] = 0.0f;
    if (tx_value[P_CHTYPE] == 1) target[3] = 0.0f;
    if (v->aeg.stage == 0 && v->aeg.time[0] == 0 && v->amp[0] == 0.0f && v->amp[1] == 0.0f)
        for (int c = 0; c < 4; c++) v->amp[c] = target[c];
    for (int c = 0; c < 4; c++) {
        float a = v->amp[c];
        float step = n < N ? 0.0f : (target[c] - a) * (1.0f / N);
        if (a != 0.0f || step != 0.0f)
            for (int i = 0; i < N; i++) {
                a += step;
                out[c][i] += x[i] * a;
            }
        v->amp[c] = target[c];
    }
    (void)p;
    if (dead) v->tb = 0;
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > tx_cpu) tx_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        tx_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void panel_requests(void)
{
    if (tx_panic) {
        tx_panic = 0; preview_note = -1; all_off(1); arp_reset(); bend = pressure = 0.0f;
        voice_limit = voice_setting; tx_ticks_peak = 0;
    }
    if (tx_voices != voice_setting) voice_setting = voice_limit = clampi(tx_voices, TX_MIN_VOICES, TX_MAX_VOICES);
    int ch = tx_channel ? tx_channel - 1 : 0;
    if (tx_preview && preview_note < 0) { preview_note = last_note; note_on(ch, preview_note, PREVIEW_VEL); }
    else if (!tx_preview && preview_note >= 0) { note_off(ch, preview_note); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    tx_blocks++;
    drop_stale();
    panel_requests();
    if (tx_ready) arp_block();

    struct blockp P;
    P.cents = (float)(((int)tx_value[P_TRANSPOSE] - 24) * 100 + (int)tx_value[P_TUNE] - 64);
    P.ext_bend = 0.0f;

    static float mix[4][N];
    int i, c, active = 0;
    for (c = 0; c < 4; c++) for (i = 0; i < N; i++) mix[c][i] = 0.0f;
    if (tx_ready)
        for (i = 0; i < TX_MAX_VOICES; i++)
            if (voices[i].tb) { render_voice(&voices[i], &P, mix); active++; }
    tx_active = (uint8_t)active;

    float vol = (float)tx_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    int out = tx_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        for (c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = sat(mix[0][i] * gain) * OUT_SCALE;
        bus[i][out + 1] = sat(mix[1][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_REVERB] = sat(mix[2][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_CHORUS] = sat(mix[3][i] * gain) * OUT_SCALE;
    }

    uint32_t t = va_ticks_since(t0);
    tx_ticks = t;
    if (t > tx_ticks_peak) tx_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > TX_MIN_VOICES) {
        tx_overloads++;
        if (voice_limit > active) voice_limit = active > TX_MIN_VOICES ? active : TX_MIN_VOICES;
        if (voice_limit > TX_MIN_VOICES) voice_limit--;
        steal();
    }
    tx_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < TX_MAX_VOICES; i++) voices[i].tb = 0;
    for (int i = 0; i < 128; i++) cc[i] = 0.0f;
    cc[16] = cc[17] = cc[19] = cc[20] = cc[21] = 0.5f;  /* ribbon and the knobs: centred */
    tx_params_init();
    tx_panel_init();
    tx_patches_init();
    va_tempo_use();
}

int instrument_status(char *line) { (void)line; return 0; }
