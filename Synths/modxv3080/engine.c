/* Mod-XV3080 voice engine: an XV-3080 patch has up to four tones; each tone plays one wave, or a stereo pair of waves
 * (two voices). A voice is wave -> TVF -> TVA -> pan and effect sends; the tone structures join the voices of a tone
 * pair (render_pair). A rhythm set plays each key's layers as tones of fixed pitch. Envelopes, LFOs, pitch and filter
 * coefficients are updated once per 32-frame block; levels are ramped in between. The effects are the VariOS's own
 * (sdk/fx.c).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument: every bus slot
 * is overwritten and all channel messages are consumed.
 *
 * Not played yet: MFX of the patch, the matrix control's envelope time and effect destinations. Parameter curves
 * (measured on the Roland Cloud XV-5080 plugin): xvcurves.h. */
#include "nrpn.h"
#include "patch.h"
#include "varios.h"
#include "modxv3080.h"
#include "xvcurves.h"
#include "fx.h"

#define N            VA_BLOCK_FRAMES
#define BLOCK_RATE   (VA_SAMPLE_RATE / N)
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         0.9f                /* voice sum -> clipper */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define SILENT       1e-4f               /* -80 dB */
#define PREVIEW_VEL  100
#define HELD_KEYS    16
#define FXM_INC      ((uint32_t)(((uint64_t)XV_FXM_HZ << 32) / VA_SAMPLE_RATE))
#define TEMPO_BPM    120.0f              /* tempo of the note-length LFO rates and delays */

/* matrix control destinations (XV-5080 order) */
enum { D_OFF, D_PITCH, D_CUTOFF, D_RESO, D_LEVEL, D_PAN, D_DRY, D_CHORUS, D_REVERB, D_PLFO1, D_PLFO2, D_FLFO1,
       D_FLFO2, D_ALFO1, D_ALFO2, D_PANLFO1, D_PANLFO2, D_RATE1, D_RATE2, D_PATK, D_PDCY, D_PREL, D_FATK, D_FDCY,
       D_FREL, D_AATK, D_ADCY, D_AREL, D_DESTS };
/* matrix control sources, as the patches number them (0..109; the factory patches set slots 1-4 to 98..101,
 * system controls 1-4): the controllers, then bend, aftertouch, system controls, velocity, key, tempo, LFOs and
 * envelopes */
enum { S_OFF, S_CC_HIGH = 32, S_BEND = 96, S_AFTER, S_SYS1, S_SYS4 = 101, S_VELOCITY, S_KEY, S_TEMPO,
       S_LFO1, S_LFO2, S_PENV, S_FENV, S_AENV };

/* four stages from note on (the level of 2 is the sustain), 3 is the release. `start` is where the first stage
 * starts from (pitch and filter envelope L0; 0 for the amplitude). */
struct env { int stage, left; float level, step, to[4]; int time[4]; };
struct lfo { int delay; float phase, fade, fade_step, from, next, rate; uint8_t mode, step; };

struct voice {
    const struct xv_tone *t;            /* 0 = free */
    const struct xv_wave *w;
    uint8_t tone, side;                 /* side: 0 mono, 1 left, 2 right of a stereo pair */
    uint8_t key, vel, off_vel, down, held, released, fading, looping, started, auto_release, sustain;
    int8_t fxm_start;
    uint32_t pos;
    float frac, ratio;                  /* sample rate / output rate */
    float base;                         /* cents from the sample's own pitch, without the wave tuning */
    float porta, porta_step;
    int delay;                          /* blocks until the tone starts, -1 = at key off */
    uint32_t on_block;                  /* xv_blocks at the note on */
    int off_delay;                      /* the delay of a key off tone, from the key off */
    struct env pitch, tvf, tva;
    struct lfo lfo[2];
    float gain;                         /* wave and patch level, velocity, TMT fades */
    float wave_gain;                    /* the part of gain that is the wave's own (its volume and gain setting) */
    float level_mul;                    /* bias: the tone level times this */
    float vel_pitch, vel_tvf, cut_vel;  /* velocity scaling of the envelope depths, cutoff offset (steps) */
    float res_vel;                      /* resonance offset by velocity */
    float pan;                          /* 0..127 */
    float ic1, ic2;
    float amp[4];                       /* left, right, reverb, chorus reached at the end of the last block */
    float amp_in;                       /* structure, first tone: its level reached at the end of the last block */
    struct voice *pair;                 /* structure: the other tone of the pair (valid while pair->pair == this) */
    uint8_t stype, role;                /* structure type 1..9 (XV types 2..10); role 1 = first tone, 2 = second */
    uint32_t age;
};

static struct voice voices[XV_MAX_VOICES];
static uint32_t age;
static int voice_limit = XV_DEF_VOICES, voice_setting = XV_DEF_VOICES;
/* controllers: the matrix control reads any of them; they rest at 0, so a patch sounds as programmed */
static float cc[128], bend, pressure, ch_volume, ch_pan, expression = 1.0f;
static int sustain_down, bank_msb = -1, bank_lsb;
static uint8_t held[HELD_KEYS], held_vel[HELD_KEYS];
static int nheld, last_key = 60, alt_side;
static uint32_t rnd = 0x1234567u;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks;
volatile uint32_t xv_cpu;
volatile uint8_t xv_voice_limit = XV_DEF_VOICES, xv_active;
uint32_t xv_ticks, xv_ticks_peak, xv_overloads;

/* ---------- math ---------- */

typedef union { float f; uint32_t u; } fbits;

/* 2^x, relative error < 4e-6, x clamped to +-60 */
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

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float absf(float x) { return x < 0.0f ? -x : x; }

static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}

/* -1..1 */
static float noise(void)
{
    rnd = rnd * 1664525u + 1013904223u;
    return (float)(int32_t)rnd * (1.0f / 2147483648.0f);
}

static float lookup(const float *t, int n, float x)
{
    if (x <= 0.0f) return t[0];
    int i = (int)x;
    if (i >= n - 1) return t[n - 1];
    return t[i] + (x - (float)i) * (t[i + 1] - t[i]);
}


/* tone level, patch level and velocity (0..127) -> amplitude: measured on the XV-5080 plugin, the square law */
static float level_amp(float x)
{
    x = clampf(x, 0.0f, 127.0f) * (1.0f / 127.0f);
    return x * x;
}
static float env_amp(float x) { return lookup(xv_env_level, 128, x); }

static float env_units(float amp)
{
    int lo = 0, hi = 127;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if (xv_env_level[mid] < amp) lo = mid + 1;
        else hi = mid;
    }
    return (float)lo;
}

/* envelope, LFO delay and fade times 0..127 -> blocks */
static float time_blocks(int v)
{
    if (v <= 0) return 0.0f;
    float x = v < 120 ? (float)v * 0.125f : 15.0f + (float)(v - 120) * (1.0f / 7.0f);
    return lookup(xv_time, 17, x) * BLOCK_RATE;
}

/* note lengths of the values 128.. of LFO rates, in quarter notes */
static const float note_quarters[22] = { 64, 48, 32, 16, 8, 6, 4, 3, 8.0f / 3, 2, 1.5f, 4.0f / 3, 1, 0.75f,
                                         2.0f / 3, 0.5f, 0.375f, 1.0f / 3, 0.25f, 0.1875f, 1.0f / 6, 0.125f };
/* tone delays run the other way, from the shortest: 1/64 triplet .. double whole (measured on the plugin) */
static const float delay_quarters[22] = { 1.0f / 24, 0.0625f, 1.0f / 12, 0.125f, 1.0f / 6, 0.1875f, 0.25f, 1.0f / 3,
                                          0.375f, 0.5f, 2.0f / 3, 0.75f, 1, 4.0f / 3, 1.5f, 2, 8.0f / 3, 3, 4,
                                          16.0f / 3, 6, 8 };
static float note_blocks(int v) { return delay_quarters[clampi(v - 128, 0, 21)] * (60.0f / TEMPO_BPM) * BLOCK_RATE; }

/* raw signed values */
static inline int s64(int v) { return v - 64; }
static inline float pct16(int v) { return (float)(v - 16) * 0.1f; }          /* 6..26 -> -1..1 */
static inline float pct32(int v) { return (float)(v - 32) * 0.1f; }          /* 12..52 -> -2..2 */

/* the level step (0..127) a velocity stands for. curve 0 = fixed (no velocity), 1..7; sense -63..63: positive =
 * soft is lower, negative = hard is lower; full effect from 32 on */
static float velocity_step(int sense, int curve, int vel)
{
    if (!curve) return 127.0f;
    float c = (float)xv_velocity[clampi(curve - 1, 0, 6)][vel & 127];
    float s = (float)sense * (1.0f / 32.0f);
    return clampf(s >= 0.0f ? 127.0f - (127.0f - c) * s : 127.0f + c * s, 0.0f, 127.0f);
}

/* time factor of a T1 / T4 velocity sense (-63..63: positive = harder is faster) */
/* measured: an envelope time's velocity sense adds a time (or takes it) whatever the time is: `seconds` at 100 %
 * and velocity 0. T1 follows the note-on velocity, T4 the key-off one. */
static int sense_time(int blocks, int sense, int vel, float seconds)
{
    float add = (float)sense * (1.0f / 63.0f) * (float)(64 - vel) * (seconds * BLOCK_RATE / 64.0f);
    return (int)clampf((float)blocks + add, 0.0f, 1.0e6f);
}

/* ---------- envelopes ---------- */

static void env_stage(struct env *e, int stage, int amp)
{
    if (amp && e->stage == 0 && stage > 0) e->level = e->left ? env_units(e->level) : e->to[0];
    e->stage = stage;
    e->left = e->time[stage];
    float to = amp && stage == 0 ? env_amp(e->to[0]) : e->to[stage];
    if (!e->left) { e->level = to; e->step = 0.0f; return; }
    e->step = (to - e->level) / (float)e->left;
}

static float env_step(struct env *e, int amp)
{
    while (!e->left && e->stage < 2) env_stage(e, e->stage + 1, amp);
    if (e->left) {
        e->level += e->step;
        if (!--e->left) e->level = amp && e->stage == 0 ? env_amp(e->to[0]) : e->to[e->stage];
    }
    return e->level;
}

static float env_value(const struct env *e) { return e->stage == 0 ? e->level : env_amp(e->level); }

static void env_set(struct env *e, const uint8_t *times, const float *to, float start, float first, float last,
                    float follow)
{
    e->stage = 0;
    e->left = 0;
    e->level = start;
    for (int i = 0; i < 4; i++) {
        float t = time_blocks(times[i]) * (XV_ENV_TIME * follow) * (i == 0 ? first : i == 3 ? last : 1.0f);
        e->time[i] = (int)clampf(t, 0.0f, 1.0e6f);
        e->to[i] = to[i];
    }
}

/* an envelope's time key follow (6..26 = -100..+100 %) as a time factor, octaves from the key follow's key */
static float env_follow(int value, float octaves)
{
    int p = clampi(value - 16, -10, 10);
    float e = xv_env_kf[p < 0 ? -p : p];
    return fexp2((p < 0 ? e : -e) * octaves);
}

/* ---------- LFOs ---------- */

static float lfo_hz(int rate)
{
    if (rate >= 128) return 1.0f / (note_quarters[clampi(rate - 128, 0, 21)] * (60.0f / TEMPO_BPM));
    return XV_LFO_A * fexp2((float)clampi(rate, 0, 127) * (XV_LFO_B / 127.0f));
}

/* fade modes: 0 on-in, 1 on-out (from note on), 2 off-in, 3 off-out (from key off) */
static void lfo_start(struct lfo *l, const uint8_t *p, float octaves)
{
    /* p: waveform, rate, offset, rate detune, delay, delay key follow, fade mode, fade time, key trigger */
    l->mode = p[6] & 3;
    float d = time_blocks(p[4]) * XV_ENV_TIME * env_follow(p[5], octaves);     /* measured as the envelopes */
    l->delay = l->mode >= 2 ? -1 : (int)d;
    float f = time_blocks(p[7]) * XV_ENV_TIME;
    l->fade_step = f > 1.0f ? 1.0f / f : 1.0f;
    l->fade = l->mode & 1 ? 1.0f : 0.0f;
    if (l->mode & 1) l->fade_step = f > 1.0f ? -1.0f / f : -1.0f;
    l->rate = lfo_hz(p[1]) * fexp2(noise() * (float)p[3] * (0.5f / 127.0f)) / BLOCK_RATE;
    l->phase = 0.0f;
    if (!p[8]) {                                        /* free running: the same phase for every note */
        float ph = (float)(xv_blocks & 0xFFFFFu) * l->rate;
        l->phase = ph - (float)(int)ph;
    }
    l->step = 0;
    l->from = noise();
    l->next = noise();
}

/* key off: the off modes start their delay now */
static void lfo_release(struct lfo *l, const uint8_t *p)
{
    if (l->mode >= 2 && l->delay < 0) l->delay = (int)(time_blocks(p[4]) * XV_ENV_TIME);
}

static float lfo_step(struct lfo *l, const uint8_t *p, float rate_mod, const uint8_t *steps, int smooth)
{
    int on = l->mode == 3;                              /* off-out sounds fully until key off */
    if (l->delay) {
        if (l->delay > 0) l->delay--;
        if (!(l->mode & 1)) return 0.0f;                /* fade in: silent until the delay has passed */
        if (!on && l->mode == 1) on = 1;
    } else {
        l->fade = clampf(l->fade + l->fade_step, 0.0f, 1.0f);
    }
    float ph = l->phase, v;
    float tri = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
    switch (p[0]) {
    case 0: case 11: v = tri * (1.5707963f - tri * tri * (0.6459641f - 0.0751678f * tri * tri)); break;
    case 1: v = tri; break;
    case 2: v = 2.0f * ph - 1.0f; break;                                 /* saw up */
    case 3: v = 1.0f - 2.0f * ph; break;                                 /* saw down */
    case 4: v = ph < 0.5f ? 1.0f : -1.0f; break;
    case 5: v = l->from + (l->next - l->from) * ph; break;               /* random */
    case 6: v = clampf(2.0f * ph - 1.0f, -1.0f, 1.0f); break;            /* bend up (once, see below) */
    case 7: v = clampf(1.0f - 2.0f * ph, -1.0f, 1.0f); break;
    case 8: v = clampf(tri * 2.0f, -1.0f, 1.0f); break;                  /* trapezoid */
    case 9: case 10: v = l->from; break;                                 /* sample and hold, chaos */
    default: {                                                           /* step */
        int k = (int)(ph * 16.0f) & 15;
        float a = (float)(steps[k] - 64) * (1.0f / 36.0f);
        v = smooth ? a + ((float)(steps[(k + 1) & 15] - 64) * (1.0f / 36.0f) - a) * (ph * 16.0f - (float)k) : a;
        break;
    }
    }
    l->phase += l->rate * fexp2(rate_mod);
    if (l->phase >= 1.0f) {
        if (p[0] == 6 || p[0] == 7) l->phase = 1.0f;    /* the bends rise once and stay */
        else l->phase -= (float)(int)l->phase;
        l->from = l->next;
        l->next = noise();
    }
    static const float offset[5] = { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f };
    return (v + offset[p[2] % 5]) * (on ? 1.0f : l->fade);
}

/* ---------- matrix control ---------- */

struct matrix { float to[D_DESTS]; };

static float source(int s, const struct voice *v, float l1, float l2, float penv, float fenv, float aenv)
{
    if (s > S_OFF && s < S_CC_HIGH) return cc[s];               /* CC1..31 */
    if (s >= S_CC_HIGH && s < S_BEND) return cc[s + 1];         /* CC33..96 */
    switch (s) {
    case S_BEND: return bend;
    case S_AFTER: return pressure;
    case S_SYS1: return cc[1];                                  /* system controls 1-4, as the XV-5080 ships: */
    case S_SYS1 + 1: return cc[2];                              /* modulation, breath, foot, expression */
    case S_SYS1 + 2: return cc[4];
    case S_SYS4: return cc[11];
    case S_VELOCITY: return (float)v->vel * (1.0f / 127.0f);
    case S_KEY: return (float)(v->key - 64) * (1.0f / 64.0f);
    case S_LFO1: return l1;
    case S_LFO2: return l2;
    case S_PENV: return penv * (1.0f / 63.0f);
    case S_FENV: return fenv * (1.0f / 127.0f);
    case S_AENV: return aenv;
    default: return 0.0f;
    }
}

static void modulate(const struct voice *v, struct matrix *m, float l1, float l2, float penv, float fenv, float aenv)
{
    for (int i = 0; i < D_DESTS; i++) m->to[i] = 0.0f;
    const struct xv_common *c = &xv_cur.patch.c;
    for (int k = 0; k < 4; k++) {
        if (!c->ctrl_source[k]) continue;
        float x = source(c->ctrl_source[k], v, l1, l2, penv, fenv, aenv);
        if (x == 0.0f) continue;
        for (int j = 0; j < 4; j++) {
            int d = c->ctrl_dest[4 * k + j], sw = v->t->ctrl_switch[4 * k + j];
            if (d <= D_OFF || d >= D_PATK || !sw) continue;
            m->to[d] += (float)s64(c->ctrl_sens[4 * k + j]) * (1.0f / 63.0f) * x * (sw == 2 ? -1.0f : 1.0f);
        }
    }
}

/* ---------- voices ---------- */

static void begin(struct voice *v)
{
    v->started = 1;
    env_stage(&v->pitch, 0, 0);
    env_stage(&v->tvf, 0, 0);
    env_stage(&v->tva, 0, 1);
}

/* an envelope as it would be after n more blocks (stops once it holds its sustain) */
static void env_skip(struct env *e, int amp, uint32_t n)
{
    while (n-- && (e->left || e->stage < 2)) env_step(e, amp);
}

static void voice_release(struct voice *v)
{
    if (!v->t || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    lfo_release(&v->lfo[0], &v->t->lfo1_waveform);
    lfo_release(&v->lfo[1], &v->t->lfo2_waveform);
    if (!v->started) {
        if (v->delay < 0) { v->delay = v->off_delay + 1; v->auto_release = 1; v->released = 0; }  /* key off tone */
        else if (v->t->delay_mode == 1) v->t = 0;       /* hold: released before it sounded */
        return;
    }
    const struct xv_tone *t = v->t;
    v->pitch.time[3] = sense_time(v->pitch.time[3], s64(t->penv_t4_velocity), v->off_vel, XV_RELEASE_SENSE);
    v->tvf.time[3] = sense_time(v->tvf.time[3], s64(t->fenv_t4_velocity), v->off_vel, XV_RELEASE_SENSE);
    v->tva.time[3] = sense_time(v->tva.time[3], s64(t->aenv_t4_velocity), v->off_vel, XV_RELEASE_SENSE);
    env_stage(&v->pitch, 3, 0);
    env_stage(&v->tvf, 3, 0);
    env_stage(&v->tva, 3, 1);
}

static void all_off(int cut)
{
    for (int i = 0; i < XV_MAX_VOICES; i++) {
        if (cut) voices[i].t = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
    nheld = 0;
}

static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < XV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t || v->fading) continue;
        float score = env_value(&v->tva) * v->gain + (v->released ? 0.0f : 4.0f) +
                      (!v->started || v->tva.stage == 0 ? 4.0f : 0.0f);
        if (!best || score < best_score || (score == best_score && v->age < best->age)) best = v, best_score = score;
    }
    if (best) best->fading = 1;
}

static struct voice *new_voice(void)
{
    int active = 0;
    for (int i = 0; i < XV_MAX_VOICES; i++) active += voices[i].t && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < XV_MAX_VOICES; i++) if (!voices[i].t) return &voices[i];
    for (int i = 0; i < XV_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

/* the key the patch's octave shift makes of a played one: the key follows of pitch, cutoff, pan, envelope times and
 * LFO delays turn around its key 60 (measured) */
static int shifted(int key) { return key + 12 * (xv_cur.patch.c.octave - 4); }

/* the pitch of a (shifted) key before the tuning */
static float key_cents(const struct xv_tone *t, int key)
{
    return 6000.0f + (float)(key - XV_KF_REF) * pct32(t->pitch_keyfollow) * 100.0f;
}

/* the level a TMT key or velocity fade leaves: 1 inside the range, falling to 0 over `fade` steps outside */
static float fade_in(int x, int lo, int hi, int fade_lo, int fade_hi)
{
    if (x < lo) return fade_lo ? clampf(1.0f - (float)(lo - x) / (float)(fade_lo + 1), 0.0f, 1.0f) : 0.0f;
    if (x > hi) return fade_hi ? clampf(1.0f - (float)(x - hi) / (float)(fade_hi + 1), 0.0f, 1.0f) : 0.0f;
    return 1.0f;
}

static struct voice *start_wave(const struct xv_tone *t, const struct xv_wave *w, int tn, int side, int key, int vel,
                                float porta, int porta_blocks, float tmt);

/* the voice (or voices: side 1 and 2 of a stereo pair) of tone `tn` for the key played */
static struct voice *start(int tn, int side, int key, int vel, float porta, int porta_blocks, float tmt)
{
    const struct xv_tone *t = &xv_cur.patch.t[tn];
    const struct xv_common *c = &xv_cur.patch.c;
    const struct xv_zones *z = &xv_cur.wave[tn][side == 2];
    if (!z->n) return 0;
    int coarse = s64(t->coarse) + s64(c->coarse);
    int zone_key = clampi((int)(key_cents(t, shifted(key)) * 0.01f + 128.5f) - 128 + coarse, 0, 127), k = 0;
    while (k < z->n - 1 && zone_key > z->hikey[k]) k++;
    return start_wave(t, z->wave[k], tn, side, key, vel, porta, porta_blocks, tmt);
}

/* a voice of tone t (of the patch, or a rhythm key's layer) playing wave w */
static struct voice *start_wave(const struct xv_tone *t, const struct xv_wave *w, int tn, int side, int key, int vel,
                                float porta, int porta_blocks, float tmt)
{
    const struct xv_common *c = &xv_cur.patch.c;
    /* a patch tone's octave shift is in the key; a rhythm key's layer (key follow 0 %) takes it as a tuning */
    float cents = key_cents(t, shifted(key));
    int coarse = s64(t->coarse) + s64(c->coarse) + (tn >= 4 ? 12 * (c->octave - 4) : 0);
    struct voice *v = new_voice();
    v->t = t;
    v->tone = (uint8_t)tn;
    v->side = (uint8_t)side;
    v->w = w;
    v->key = (uint8_t)key;
    v->vel = (uint8_t)vel;
    v->down = 1;
    v->held = v->released = v->fading = v->started = v->auto_release = 0;
    v->sustain = t->env_mode != 0;
    v->looping = v->w->looped;
    v->pos = v->w->start;
    v->fxm_start = -1;
    v->frac = 0.0f;
    v->ratio = (float)v->w->rate * (1.0f / VA_SAMPLE_RATE);
    v->base = cents - (float)v->w->root * 100.0f + (float)(coarse * 100 + s64(t->fine) + s64(c->fine)) +
              noise() * 0.5f * xv_random_pitch[clampi(t->random_pitch, 0, 30)] +
              noise() * (float)c->analog_feel * (XV_ANALOG_CENTS / 127.0f);
    v->porta = porta_blocks > 0 ? porta : 0.0f;
    v->porta_step = porta_blocks > 0 ? porta / (float)porta_blocks : 0.0f;

    float octaves = (float)(shifted(key) - XV_KF_REF) * (1.0f / 12.0f);   /* key follows of pan, times, LFO delays */
    v->off_vel = 64;
    int velc = clampi(vel + s64(c->velocity_offset), 1, 127);
    v->vel_pitch = velocity_step(s64(t->penv_velocity), 1, velc) * (1.0f / 127.0f);
    v->vel_tvf = velocity_step(s64(t->fenv_velocity), t->fenv_vel_curve, velc) * (1.0f / 127.0f);
    v->cut_vel = t->cutoff_vel_curve ? (float)(s64(t->cutoff_velocity) *
                 xv_velocity[clampi(t->cutoff_vel_curve - 1, 0, 6)][velc & 127]) * XV_CUT_VEL_STEPS : 0.0f;
    v->res_vel = velocity_step(s64(t->resonance_velocity), 1, velc) - 127.0f;   /* measured: linear, any curve */
    static const float wave_gain[4] = { 0.25f, 0.5f, 1.0f, 2.0f };         /* -6, 0, +6, +12 dB */
    v->wave_gain = (float)v->w->volume * (1.0f / 127.0f) * wave_gain[t->wave_gain & 3];
    v->gain = v->wave_gain * level_amp((float)c->level) *
              level_amp(velocity_step(s64(t->tva_velocity), t->tva_vel_curve, velc)) * tmt;

    /* bias: the level steps away from a key, below it, above it, both sides, or all along */
    float from = (float)(key + 12 * (c->octave - 4) - t->bias_position), bias = 0.0f;    /* keys, with the octave */
    switch (t->bias_direction & 3) {
    case 0: bias = from < 0.0f ? -from : 0.0f; break;
    case 1: bias = from > 0.0f ? from : 0.0f; break;
    case 2: bias = absf(from); break;
    default: bias = from; break;
    }
    v->level_mul = clampf(1.0f + pct16(t->bias_level) * bias * XV_BIAS_KEY, 0.0f, 4.0f);

    float pan = (float)t->pan + noise() * (float)t->random_pan +
                pct16(t->pan_keyfollow) * octaves * XV_KF_STEPS + (float)s64(c->pan);
    if (t->alt_pan != 64) pan += (float)s64(t->alt_pan) * (alt_side ? 1.0f : -1.0f);
    if (side) pan += side == 1 ? -63.0f : 63.0f;                            /* the pair spreads around the pan */
    v->pan = clampf(pan, 0.0f, 127.0f);

    float knob_a = fexp2((float)((int)xv_value[P_ATTACK] - 64 + s64(c->attack_offset)) * (1.0f / 16.0f));
    float knob_r = fexp2((float)((int)xv_value[P_RELEASE] - 64 + s64(c->release_offset)) * (1.0f / 16.0f));
    float to[4];

    for (int i = 0; i < 4; i++) to[i] = (float)s64(t->penv_level[i + 1]);
    env_set(&v->pitch, t->penv_time, to, (float)s64(t->penv_level[0]), 1.0f, 1.0f,
            env_follow(t->penv_time_keyfollow, octaves));
    v->pitch.time[0] = sense_time(v->pitch.time[0], s64(t->penv_t1_velocity), velc, XV_ATTACK_SENSE);
    for (int i = 0; i < 4; i++) to[i] = (float)t->fenv_level[i + 1];
    env_set(&v->tvf, t->fenv_time, to, (float)t->fenv_level[0], 1.0f, 1.0f,
            env_follow(t->fenv_time_keyfollow, octaves));
    v->tvf.time[0] = sense_time(v->tvf.time[0], s64(t->fenv_t1_velocity), velc, XV_ATTACK_SENSE);
    for (int i = 0; i < 3; i++) to[i] = (float)t->aenv_level[i];
    to[3] = 0.0f;
    env_set(&v->tva, t->aenv_time, to, 0.0f, knob_a * XV_ATTACK_TIME,
            knob_r, env_follow(t->aenv_time_keyfollow, octaves));
    v->tva.time[0] = sense_time(v->tva.time[0], s64(t->aenv_t1_velocity), velc, XV_ATTACK_SENSE);

    lfo_start(&v->lfo[0], &t->lfo1_waveform, octaves);
    lfo_start(&v->lfo[1], &t->lfo2_waveform, octaves);

    v->ic1 = v->ic2 = 0.0f;
    for (int i = 0; i < 4; i++) v->amp[i] = 0.0f;
    v->age = ++age;
    v->on_block = xv_blocks;
    int dt = t->delay_time;
    v->off_delay = (int)(dt >= 128 ? note_blocks(dt) : (float)dt * (XV_DELAY_SEC * BLOCK_RATE));
    v->delay = t->delay_mode >= 2 ? -1 : v->off_delay;          /* normal, hold; key off normal, key off decay */
    v->pair = 0;
    v->stype = v->role = 0;
    v->amp_in = 0.0f;
    if (!v->delay) begin(v);
    return v;
}

static void play(int key, int vel, float porta, int porta_blocks)
{
    const struct xv_tmt *m = &xv_cur.patch.tmt;
    int velocity = m->velocity_control == 1 && xv_cur.patch.c.tmt_control_switch == 0;
    alt_side = !alt_side;
    struct voice *made[4][3] = { { 0 } };                       /* by tone and side (0 mono, 1 left, 2 right) */
    for (int t = 0; t < 4; t++) {
        if (!m->tone_switch[t]) continue;
        float level = fade_in(key, m->key_lo[t], m->key_hi[t], m->key_fade_lo[t], m->key_fade_hi[t]);
        if (velocity) level *= fade_in(vel, m->vel_lo[t], m->vel_hi[t], m->vel_fade_lo[t], m->vel_fade_hi[t]);
        if (level <= 0.0f) continue;
        if (xv_cur.wave[t][1].n) {
            made[t][1] = start(t, 1, key, vel, porta, porta_blocks, level);
            made[t][2] = start(t, 2, key, vel, porta, porta_blocks, level);
        } else {
            made[t][0] = start(t, 0, key, vel, porta, porta_blocks, level);
        }
    }
    /* the tone structures: tone 1 (3) goes into tone 2 (4), side by side; a mono tone joins the left side. Without
     * the other tone (off, or out of its key or velocity range) a tone plays alone, as in structure 1. */
    for (int p = 0; p < 2; p++) {
        int type = p ? m->structure34 : m->structure12;
        if (type < 1 || type > 9) continue;
        for (int side = 0; side < 3; side++) {
            struct voice *b = made[2 * p + 1][side], *a = made[2 * p][side];
            if (!b) continue;
            if (!a && side == 1) a = made[2 * p][0];
            if (!a && side == 0) a = made[2 * p][1];
            if (!a || a->role) continue;                    /* measured: a tone alone plays as it is */
            a->stype = b->stype = (uint8_t)type;
            a->role = 1;
            b->role = 2;
            a->pair = b;
            b->pair = a;
        }
    }
}

/* a rhythm set: the key's layers its velocity picks, at the key's own pitch; tn = 4 + layer */
static void play_key(int key, int vel)
{
    const struct xv_rkey *r = &xv_cur.keys[key - XV_RKEY_LO];
    int pick = -1, on = 0;
    if (r->velocity_control == 2) {                             /* random: one of the layers */
        for (int l = 0; l < 4; l++) on += r->wave_switch[l] != 0;
        if (!on) return;
        rnd = rnd * 1664525u + 1013904223u;
        pick = (int)((rnd >> 16) * (uint32_t)on >> 16);
    }
    /* the same key again: a SINGLE key cuts what it still plays; a mute group cuts the others in it */
    for (int i = 0; i < XV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t || v->tone < 4) continue;
        const struct xv_rkey *o = &xv_cur.keys[v->key - XV_RKEY_LO];
        if ((v->key == key && r->assign_type == 1) || (v->key != key && r->mute_group && o->mute_group == r->mute_group))
            v->fading = 1;
    }
    alt_side = !alt_side;
    float level = level_amp((float)r->level);
    for (int l = 0; l < 4; l++) {
        if (!r->wave_switch[l]) continue;
        if (pick >= 0 && pick-- != 0) continue;
        float f = r->velocity_control == 1 ?
                  fade_in(vel, r->vel_lo[l], r->vel_hi[l], r->vel_fade_lo[l], r->vel_fade_hi[l]) : 1.0f;
        if (f <= 0.0f) continue;
        const struct xv_wave *const *w = xv_cur.kwave[key - XV_RKEY_LO][l];
        if (w[1]) {
            if (w[0]) start_wave(&r->t[l], w[0], 4 + l, 1, key, vel, 0.0f, 0, f * level);
            start_wave(&r->t[l], w[1], 4 + l, 2, key, vel, 0.0f, 0, f * level);
        } else if (w[0]) {
            start_wave(&r->t[l], w[0], 4 + l, 0, key, vel, 0.0f, 0, f * level);
        }
    }
}

/* blocks of a glide over this many keys */
static int glide_blocks(int keys)
{
    int v = xv_cur.patch.c.porta_time;
    float t = v ? XV_PORTA_A * fexp2((float)(v - 64) * (1.0f / XV_PORTA_B)) * BLOCK_RATE : 0.0f;
    if (!xv_cur.patch.c.porta_type) t *= (float)(keys < 0 ? -keys : keys) * (1.0f / 12.0f);  /* rate */
    return (int)t;
}

/* legato: the sounding voices move to another key without starting again */
static int retune(int key)
{
    int moved = 0;
    const struct xv_common *c = &xv_cur.patch.c;
    for (int i = 0; i < XV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t || v->released || v->fading) continue;
        float step = key_cents(v->t, shifted(key)) - key_cents(v->t, shifted(v->key));
        v->base += step;
        v->key = (uint8_t)key;
        v->down = 1;
        int n = c->porta_switch ? glide_blocks((int)(step * 0.01f)) : 0;
        v->porta = n > 0 ? v->porta - step : 0.0f;
        v->porta_step = n > 0 ? v->porta / (float)n : 0.0f;
        moved = 1;
    }
    return moved;
}

static void drop_stale(void)
{
    static uint32_t loads;
    if (!xv_ready || loads != xv_loads) {
        loads = xv_loads;
        for (int i = 0; i < XV_MAX_VOICES; i++) voices[i].t = 0;
        nheld = 0;
    }
}

static void forget(int key)
{
    int j = 0;
    for (int i = 0; i < nheld; i++)
        if (held[i] != key) held[j] = held[i], held_vel[j] = held_vel[i], j++;
    nheld = j;
}

static void note_on(int key, int vel)
{
    drop_stale();
    if (!xv_ready) return;
    const struct xv_common *c = &xv_cur.patch.c;
    if (xv_cur.keys) {
        if (key >= XV_RKEY_LO && key < XV_RKEY_LO + XV_RKEYS) play_key(key, vel);
        return;
    }
    forget(key);
    int fingered = nheld > 0;
    if (nheld == HELD_KEYS) forget(held[0]);
    held[nheld] = (uint8_t)key;
    held_vel[nheld++] = (uint8_t)vel;

    float porta = 0.0f;
    int blocks = 0;
    if (c->porta_switch && (c->porta_mode == 0 || fingered)) {         /* mode 0 = normal, 1 = legato only */
        porta = (float)(last_key - key) * 100.0f;
        blocks = glide_blocks(last_key - key);
    }
    last_key = key;
    if (!c->mono_poly) {                                        /* mono */
        if (c->legato_switch && fingered && retune(key)) return;
        for (int i = 0; i < XV_MAX_VOICES; i++) if (voices[i].t) voices[i].fading = 1;
    } else {                                                    /* the same key again: let the old note go */
        for (int i = 0; i < XV_MAX_VOICES; i++)
            if (voices[i].t && voices[i].key == key) voice_release(&voices[i]);
    }
    play(key, vel, porta, blocks);
}

static void note_off(int key, int vel)
{
    int top = nheld > 0 && held[nheld - 1] == key;
    forget(key);
    if (xv_ready && !xv_cur.patch.c.mono_poly && top && nheld) {         /* mono: back to the key below */
        int back = held[nheld - 1];
        last_key = back;
        if (xv_cur.patch.c.legato_switch && retune(back)) return;
        for (int i = 0; i < XV_MAX_VOICES; i++) if (voices[i].t) voices[i].fading = 1;
        play(back, held_vel[nheld - 1], 0.0f, 0);
        return;
    }
    for (int i = 0; i < XV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t || v->key != key || !v->down) continue;
        /* no sustain (measured: a patch tone's too) or a one-shot rhythm key: the key off changes nothing */
        if (!v->sustain || (v->tone >= 4 && xv_cur.keys[key - XV_RKEY_LO].one_shot)) continue;
        v->down = 0;
        v->off_vel = (uint8_t)vel;
        if (sustain_down && v->t->rx_hold) v->held = 1;
        else voice_release(v);
    }
}

/* ---------- MIDI ---------- */

static void sustain(int down)
{
    sustain_down = down;
    if (!down)
        for (int i = 0; i < XV_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
}

static void volume(int v) { ch_volume = level_amp((float)v); }

static struct va_nrpn nrpn;

static void control(int number, int value)
{
    int id = va_nrpn(&nrpn, number, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) number = id;
    int fx = va_fx_cc(&xv_value[P_FX], number, &value);
    if (fx >= 0) { xv_set(P_FX + fx, value); return; }
    if (number < 128) cc[number] = (float)value * (1.0f / 127.0f);
    switch (number) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 7: volume(value); return;
    case 11: expression = level_amp((float)value); return;
    case 10: ch_pan = (float)(value - 64); return;
    case 64: sustain(value >= 64); return;
    case 120: all_off(1); return;
    case 121: for (int i = 0; i < 128; i++) cc[i] = 0.0f; pressure = bend = 0.0f; expression = 1.0f; sustain(0); return;
    case 123: all_off(0); return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (xv_params[p].cc == number && number) xv_set(p, va_param_scale(&xv_params[p], value));
    }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }
    if (st < 0x80 || st >= 0xF0) return;
    va_midi_consume = 1;
    if (xv_channel && (st & 0x0F) != xv_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(last_note, m[2] & 127); break; }
        note_off(m[1] & 127, 64);
        break;
    case 0x80: note_off(m[1] & 127, m[2] & 127); break;
    case 0xB0: control(m[1] & 127, m[2] & 127); break;
    case 0xC0:                                  /* CC0 = bank file, CC32 = patch 129, 257 .. */
        if (bank_msb >= VA_USER_BANK_CC) va_patch_program(bank_msb, m[1] & 127);
        else xv_request_program(bank_msb, (m[1] & 127) + (bank_lsb > 0 && bank_lsb < 16 ? bank_lsb * 128 : 0));
        va_service_wake = 1;
        break;
    case 0xD0: pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

/* cents of an LFO depth -63..63 (and beyond, with a controller) from a table for 0, 4 .. 60, 63 */
static float depth_cents(const float *table, float depth)
{
    float a = absf(depth);
    float c = lookup(table, 17, a <= 60.0f ? a * 0.25f : 15.0f + (a - 60.0f) * (1.0f / 3.0f));
    if (a > 63.0f) c *= a * (1.0f / 63.0f);
    return depth < 0.0f ? -c : c;
}

static float lfo_cents(float depth) { return depth_cents(xv_lfo_pitch, depth); }

/* the amplitude LFO only takes level away: none at the top of its swing (the bottom, for a negative depth) */
static float lfo_amp(float l, float depth)
{
    if (depth == 0.0f) return 1.0f;
    float down = 0.5f - 0.5f * clampf(depth < 0.0f ? -l : l, -1.0f, 1.0f);
    return clampf(1.0f - XV_LFO_TVA * absf(depth) * down, 0.0f, 1.0f);
}

struct blockp { float cents, cutoff, reso, reverb, chorus; };

static int fetch(struct voice *v, float inc, float inc2, int turn, float *x)
{
    const int16_t *a = v->w->data;
    uint32_t pos = v->pos, ls = v->w->loop_start, le = v->w->loop_end;
    float frac = v->frac;
    int looping = v->looping, i;
    uint32_t len = le - ls;
    for (i = 0; i < N; i++) {
        uint32_t next = pos + 1, prev = pos ? pos - 1 : 0, after;
        if (i == turn) inc = inc2;
        if (looping) {
            if (next >= le) next = ls;
            if (pos == ls) prev = le - 1;
            after = next + 1 >= le ? ls : next + 1;
        } else if (pos >= le) {
            break;
        } else {
            after = next < le ? next + 1 : le;
        }
        /* a cubic B-spline, as the plugin: its response falls as sinc^4 of the sample's own frequency */
        float t = frac, t2 = t * t, t3 = t2 * t, u = 1.0f - t;
        float w0 = u * u * u, w3 = t3;
        float w1 = 3.0f * t3 - 6.0f * t2 + 4.0f, w2 = 6.0f - w0 - w1 - w3;
        x[i] = (w0 * (float)a[prev] + w1 * (float)a[pos] + w2 * (float)a[next] + w3 * (float)a[after]) *
               (1.0f / (6.0f * 32768.0f));
        frac += inc;
        int k = (int)frac;
        frac -= (float)k;
        pos += (uint32_t)k;
        if (looping)
            while (pos >= le) pos -= len;
    }
    v->pos = pos;
    v->frac = frac;
    return i;
}

/* the XV's Chamberlin state variable filter, 12 dB (xvcurves.h): 0 low, 1 band, 2 high, 3 peaking. f frequency,
 * d damping; ic1 holds the band, ic2 the low output. */
static void filter(struct voice *v, float *x, float f, float d, int mode, float peak)
{
    float band = v->ic1, low = v->ic2;
    for (int i = 0; i < N; i++) {
        low += f * band;
        float high = x[i] - low - d * band;
        band += f * high;
        switch (mode) {
        case 0: x[i] = low; break;
        case 1: x[i] = band; break;
        case 2: x[i] = high; break;
        default: x[i] += band * peak; break;
        }
    }
    v->ic1 = band;
    v->ic2 = low;
}

/* one block of a voice, between the stages: its wave, its level, its filter */
struct block {
    float x[N];
    int n;
    float level;                        /* TVA, without the channel's volume and expression */
    float g, k, peak;                   /* the filter, when `filt` */
    int filt, mode;
    float l1, l2;
    float reverb, chorus;               /* the player's send knobs */
    struct matrix m;
};

/* the voice's wave and settings for this block; 0 = it does not sound yet */
static int prepare(struct voice *v, const struct blockp *P, struct block *b)
{
    const struct xv_tone *t = v->t;
    float *x = b->x;
    if (!v->started) {
        if (v->fading) { v->t = 0; return 0; }
        if (v->delay < 0 || --v->delay > 0) return 0;
        begin(v);
        if (v->released) { v->released = 0; v->auto_release = 1; }
        /* key off decay (measured): the envelopes ran unheard from the note on, the tone sounds from where they
         * are, in its release. Key off normal plays its whole envelope. */
        if (v->auto_release && t->delay_mode == 3) {
            uint32_t n = xv_blocks - v->on_block;
            env_skip(&v->pitch, 0, n);
            env_skip(&v->tvf, 0, n);
            env_skip(&v->tva, 1, n);
            voice_release(v);
        }
    }
    float penv = env_step(&v->pitch, 0);
    float fenv = env_step(&v->tvf, 0);
    env_step(&v->tva, 1);
    float aenv = env_value(&v->tva);
    /* no sustain: the envelopes go on from their third stage straight into the release */
    if (!v->sustain && !v->released && v->tva.stage == 2 && !v->tva.left) voice_release(v);
    if (v->auto_release && v->looping && v->tva.stage == 2 && !v->tva.left) voice_release(v);

    struct matrix m;
    float l1 = 0.0f, l2 = 0.0f;
    b->filt = 0;
    modulate(v, &m, 0.0f, 0.0f, penv, fenv, aenv);
    int smooth = t->lfo_step_type != 0;
    l1 = lfo_step(&v->lfo[0], &t->lfo1_waveform, m.to[D_RATE1] * 2.0f, t->lfo_step, smooth);
    l2 = lfo_step(&v->lfo[1], &t->lfo2_waveform, m.to[D_RATE2] * 2.0f, t->lfo_step, smooth);
    const struct xv_common *c = &xv_cur.patch.c;
    if (c->ctrl_source[0] >= S_LFO1 || c->ctrl_source[1] >= S_LFO1 || c->ctrl_source[2] >= S_LFO1 ||
        c->ctrl_source[3] >= S_LFO1)
        modulate(v, &m, l1, l2, penv, fenv, aenv);              /* the LFOs as sources too */

    float cents = v->base + (float)v->w->tune * 0.1f + v->porta + P->cents +              /* depth 4..28: +-12 */
                  penv * (float)(t->penv_depth - 16) * (100.0f / 63.0f) * v->vel_pitch +
                  l1 * lfo_cents((float)s64(t->lfo1_pitch) + m.to[D_PLFO1] * 63.0f) +
                  l2 * lfo_cents((float)s64(t->lfo2_pitch) + m.to[D_PLFO2] * 63.0f) +
                  m.to[D_PITCH] * XV_MOD_CENTS +
                  (t->rx_bender ? bend * (float)((bend >= 0.0f ? c->bend_up : -c->bend_down) * 100) : 0.0f);
    if (v->looping && v->pos >= v->w->loop_start) cents += (float)v->w->loop_tune * 0.1f;
    float inc = clampf(v->ratio * fexp2(cents * (1.0f / 1200.0f)), 0.0f, XV_MAX_RATE / VA_SAMPLE_RATE);
    if (v->porta != 0.0f) {
        float p = v->porta - v->porta_step;
        v->porta = p * v->porta <= 0.0f ? 0.0f : p;
    }

    float inc2 = inc;
    int turn = N;
    if (t->fxm_switch && t->fxm_depth) {
        uint32_t phase = xv_blocks * (N * FXM_INC);
        int half = (int)(phase >> 31);
        if (v->fxm_start < 0) v->fxm_start = (int8_t)half;
        float swing = (float)t->fxm_depth * XV_FXM_STEP;
        if (half == v->fxm_start) swing = -swing;
        uint32_t left = 0x80000000u - (phase & 0x7FFFFFFFu);
        if (left <= (N - 1) * FXM_INC) turn = (int)((left + FXM_INC - 1) / FXM_INC);
        inc2 = clampf(inc * (1.0f - swing), 0.0f, XV_MAX_RATE / VA_SAMPLE_RATE);
        inc = clampf(inc * (1.0f + swing), 0.0f, XV_MAX_RATE / VA_SAMPLE_RATE);
    }

    int n = fetch(v, inc, inc2, turn, x);
    for (int i = n; i < N; i++) x[i] = 0.0f;

    float tone = clampf(level_amp(clampf((float)t->level * v->level_mul, 0.0f, 127.0f)) + m.to[D_LEVEL],
                        0.0f, 2.0f);
    float level = v->gain * aenv * tone *
                  lfo_amp(l1, (float)s64(t->lfo1_tva) + m.to[D_ALFO1] * 63.0f) *
                  lfo_amp(l2, (float)s64(t->lfo2_tva) + m.to[D_ALFO2] * 63.0f);

    if (t->tvf_type) {
        float depth_f = fenv * (float)s64(t->fenv_depth) * (1.0f / 127.0f) * v->vel_tvf;
        float octaves = (l1 * depth_cents(xv_lfo_cut, (float)s64(t->lfo1_tvf) + m.to[D_FLFO1] * 63.0f) +
                         l2 * depth_cents(xv_lfo_cut, (float)s64(t->lfo2_tvf) + m.to[D_FLFO2] * 63.0f)) * (1.0f / 1200.0f) +
                        m.to[D_CUTOFF] * (63.0f / XV_MOD_CUT_OCT);
        float res = clampf((float)t->resonance + P->reso + (float)s64(c->resonance_offset) + v->res_vel +
                           m.to[D_RESO] * XV_MOD_RESO, 0.0f, 127.0f);
        float follow = pct32(t->cutoff_keyfollow) * (float)(shifted(v->key) - XV_KF_REF) * XV_CUT_KEY_STEPS;
        float steps = (float)t->cutoff + P->cutoff + (float)s64(c->cutoff_offset) + v->cut_vel +
                      depth_f * XV_TVF_ENV_STEPS + follow;
        float w = XV_FC64 * (3.14159265f / VA_SAMPLE_RATE) *
                  fexp2((steps - 64.0f) * (1.0f / XV_FC_STEPS) + octaves);
        w = clampf(w, 0.0f, 1.5707963f);
        float w2 = w * w;
        float f = 2.0f * w * (1.0f - w2 * (1.0f / 6.0f) * (1.0f - w2 * (1.0f / 20.0f) * (1.0f - w2 * (1.0f / 42.0f))));
        static const uint8_t mode_of[7] = { 0, 0, 1, 2, 3, 0, 0 };     /* off, LPF, BPF, HPF, PKG, LPF2, LPF3 */
        int mode = mode_of[t->tvf_type % 7];
        /* measured on the plugin: LPF2 and LPF3 have no resonance */
        float d = t->tvf_type == 5 ? XV_LPF2_D : t->tvf_type == 6 ? XV_LPF3_D : lookup(xv_res_d, 17, res * 0.125f);
        if (t->tvf_type < 5 && res < 8.0f) {                          /* 0..8: through the measured 4 */
            float d0 = 1.0f + clampf(XV_D0_ADD(f), 0.0f, 1.0f);
            d = res < 4.0f ? d0 + (XV_D4 - d0) * res * 0.25f : XV_D4 + (xv_res_d[1] - XV_D4) * (res - 4.0f) * 0.25f;
        }
        int open = 0;
        if (2.0f - f * d - f * f < 0.0f) {          /* the poles at a quarter of the sample rate: f^2 + d f = 2 */
            f = 1.4142136f - 0.5f * d;
            f -= (f * f + d * f - 2.0f) / (2.0f * f + d);
            f -= (f * f + d * f - 2.0f) / (2.0f * f + d);
            open = 1;
        }
        if (mode || !open || res >= 1.0f) {
            b->filt = 1;
            b->g = f;
            b->k = d;
            b->mode = mode;
            b->peak = 2.0f - d;                     /* PKG: the input and the band (gain 1 / d at the centre) */
        }
    }
    b->n = n;
    b->level = level;
    b->reverb = P->reverb;
    b->chorus = P->chorus;
    b->l1 = l1;
    b->l2 = l2;
    b->m = m;
    return 1;
}

static void apply_filter(struct voice *v, const struct block *b, float *x)
{
    if (b->filt) {
        filter(v, x, b->g, b->k, b->mode, b->peak);
    } else {
        v->ic1 = 0.0f;
        v->ic2 = x[N - 1];
    }
}

/* the voice's output of signal x at its level, pan and sends (out 0: none, the voice only moves on) */
static void finish(struct voice *v, const struct block *b, const float *x, float out[4][N])
{
    const struct xv_tone *t = v->t;
    const struct matrix m = b->m;
    float l1 = b->l1, l2 = b->l2, level = b->level * ch_volume * (t->rx_expression ? expression : 1.0f);
    int n = b->n;

    int dead = n < N || (v->tva.stage == 3 && (!v->tva.left || v->tva.level < SILENT)) ||
               (v->tva.stage == 2 && v->tva.to[2] == 0.0f && v->tva.level < SILENT);
    if (v->fading) level = 0.0f, dead = 1;
    float pan = clampf(v->pan + ch_pan + m.to[D_PAN] * 63.0f +
                       l1 * (float)s64(t->lfo1_pan) + l2 * (float)s64(t->lfo2_pan) +
                       (l1 * m.to[D_PANLFO1] + l2 * m.to[D_PANLFO2]) * 63.0f, 0.0f, 127.0f);
    float dry = level * clampf((float)t->dry_send * (1.0f / 127.0f) + m.to[D_DRY], 0.0f, 1.0f);
    float target[4] = {
        dry * clampf((127.0f - pan) * (1.0f / XV_PAN_S), 0.0f, 1.0f), dry * clampf(pan * (1.0f / XV_PAN_S), 0.0f, 1.0f),
        level * clampf((float)t->reverb_send * (1.0f / 127.0f) + m.to[D_REVERB], 0.0f, 1.0f) * 0.7f * b->reverb,
        level * clampf((float)t->chorus_send * (1.0f / 127.0f) + m.to[D_CHORUS], 0.0f, 1.0f) * 0.7f * b->chorus,
    };
    if (v->tva.stage == 0 && v->tva.time[0] == 0 && v->amp[0] == 0.0f && v->amp[1] == 0.0f)
        for (int k = 0; k < 4; k++) v->amp[k] = target[k];
    for (int k = 0; k < 4; k++) {
        float a = v->amp[k];
        float step = n < N ? 0.0f : (target[k] - a) * (1.0f / N);
        if (out && (a != 0.0f || step != 0.0f))
            for (int i = 0; i < N; i++) {
                a += step;
                out[k][i] += x[i] * a;
            }
        v->amp[k] = target[k];
    }
    if (dead) v->t = 0;
}

static void render_voice(struct voice *v, const struct blockp *P, float out[4][N])
{
    static struct block b;
    if (!prepare(v, P, &b)) return;
    apply_filter(v, &b, b.x);
    finish(v, &b, b.x, out);
}

/* a tone structure: tone a (may be gone) into tone b, which plays the result (measured on the plugin; W wave, A
 * TVA, F TVF, B booster, x ring):
 *   2 (A1 W1 + W2) F1 F2 A2      3 (A1 W1 + W2) F1 B F2 A2   4 (A1 W1 + W2) B F1 F2 A2
 *   5 (A1 W1 x W2) F1 F2 A2      6 (A1 W1 x W2 + W2) F1 F2 A2
 *   7 (F1 A1 W1 x W2) F2 A2      8 (F1 A1 W1 x W2 + W2) F2 A2
 *   9 (F1 A1 W1 x F2 W2) A2     10 (F1 A1 W1 x F2 W2 + F2 W2) A2 */
static void render_pair(struct voice *a, struct voice *bv, const struct blockp *P, float out[4][N])
{
    static struct block A, B;
    static float a1[N], y[N];
    int ra = a && prepare(a, P, &A);
    if (!prepare(bv, P, &B)) {
        if (ra) finish(a, &A, A.x, 0);
        return;
    }
    if (ra) {
        float lv = a->amp_in, step = (A.level - lv) * (1.0f / N);
        for (int i = 0; i < N; i++) a1[i] = A.x[i] * (lv += step);
        a->amp_in = A.level;
    } else {
        for (int i = 0; i < N; i++) a1[i] = 0.0f;
    }
    /* the second wave enters with its own gain; the second TVA has the rest */
    float wg = bv->wave_gain > 1e-6f ? bv->wave_gain : 1e-6f;
    for (int i = 0; i < N; i++) B.x[i] *= wg;
    B.level *= 1.0f / wg;
    const float *w2 = B.x;
    int type = bv->stype + 1;
    int bst = (bv->tone == 1 ? xv_cur.patch.tmt.booster12 : xv_cur.patch.tmt.booster34) & 3;
    float boost = XV_BOOST[bst];
    switch (type) {
    case 2: case 3: case 4:
        for (int i = 0; i < N; i++) y[i] = a1[i] + w2[i];
        if (type == 4) for (int i = 0; i < N; i++) y[i] = clampf(y[i] * boost, -1.0f, 1.0f) * XV_BOOST_OUT[bst];
        if (ra) apply_filter(a, &A, y);
        if (type == 3) for (int i = 0; i < N; i++) y[i] = clampf(y[i] * boost, -1.0f, 1.0f) * XV_BOOST_OUT[bst];
        apply_filter(bv, &B, y);
        break;
    case 5: case 6:
        for (int i = 0; i < N; i++) y[i] = a1[i] * w2[i] * XV_RING + (type == 6 ? w2[i] : 0.0f);
        if (ra) apply_filter(a, &A, y);
        apply_filter(bv, &B, y);
        break;
    case 7: case 8:
        if (ra) apply_filter(a, &A, a1);
        for (int i = 0; i < N; i++) y[i] = a1[i] * w2[i] * XV_RING + (type == 8 ? w2[i] : 0.0f);
        apply_filter(bv, &B, y);
        break;
    default:                                                    /* 9, 10 */
        if (ra) apply_filter(a, &A, a1);
        apply_filter(bv, &B, B.x);
        for (int i = 0; i < N; i++) y[i] = a1[i] * w2[i] * XV_RING + (type == 10 ? w2[i] : 0.0f);
        break;
    }
    finish(bv, &B, y, out);
    if (ra) finish(a, &A, A.x, 0);
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > xv_cpu) xv_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        xv_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void panel_requests(void)
{
    if (xv_panic) {
        xv_panic = 0; preview_note = -1; all_off(1); bend = pressure = 0.0f;
        for (int i = 0; i < 128; i++) cc[i] = 0.0f;
        voice_limit = voice_setting; xv_ticks_peak = 0;
    }
    if (xv_voices != voice_setting) voice_setting = voice_limit = clampi(xv_voices, XV_MIN_VOICES, XV_MAX_VOICES);
    if (xv_preview && preview_note < 0) { preview_note = last_note; note_on(preview_note, PREVIEW_VEL); }
    else if (!xv_preview && preview_note >= 0) { note_off(preview_note, 64); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    xv_blocks++;
    drop_stale();
    panel_requests();

    struct blockp P;
    P.cents = (float)(((int)xv_value[P_TRANSPOSE] - 24) * 100 + (int)xv_value[P_TUNE] - 64);
    P.cutoff = (float)((int)xv_value[P_CUTOFF] - 64);
    P.reso = (float)((int)xv_value[P_RESO] - 64);
    P.reverb = (float)xv_value[P_RVSEND] * (1.0f / 64.0f);
    P.chorus = (float)xv_value[P_CHSEND] * (1.0f / 64.0f);

    static float mix[4][N];
    int i, k, active = 0;
    for (k = 0; k < 4; k++) for (i = 0; i < N; i++) mix[k][i] = 0.0f;
    for (i = 0; i < XV_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t) continue;
        active++;
        int paired = v->pair && v->pair->t && v->pair->pair == v;
        if (v->role == 1 && paired) render_pair(v, v->pair, &P, mix);
        else if (v->role == 1) v->t = 0;                    /* its pair's second tone is gone: so is its sound */
        else if (v->role == 2 && !paired) render_pair(0, v, &P, mix);
        else if (v->role != 2) render_voice(v, &P, mix);
    }
    xv_active = (uint8_t)active;

    float vol = (float)xv_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    int out = xv_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        for (k = 0; k < VA_BUS_CHANNELS; k++) bus[i][k] = 0.0f;
        bus[i][out] = sat(mix[0][i] * gain) * OUT_SCALE;
        bus[i][out + 1] = sat(mix[1][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_REVERB] = sat(mix[2][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_CHORUS] = sat(mix[3][i] * gain) * OUT_SCALE;
    }

    uint32_t t = va_ticks_since(t0);
    xv_ticks = t;
    if (t > xv_ticks_peak) xv_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > XV_MIN_VOICES) {
        xv_overloads++;
        if (voice_limit > active) voice_limit = active > XV_MIN_VOICES ? active : XV_MIN_VOICES;
        if (voice_limit > XV_MIN_VOICES) voice_limit--;
        steal();
    }
    xv_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < XV_MAX_VOICES; i++) voices[i].t = 0;
    volume(127);
    xv_params_init();
    xv_panel_init();
}

int instrument_status(char *line) { (void)line; return 0; }
