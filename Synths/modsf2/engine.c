/* Mod-SF2 voice engine: SoundFont-style voices over the regions the loader built.
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument:
 * every bus slot is overwritten and all channel messages are consumed. Envelopes, LFOs, pitch and filter
 * coefficients are updated once per 32-frame block; levels are ramped in between. */
#include "nrpn.h"
#include "mm_dsp.h"
#include "patch.h"
#include "varios.h"
#include "modsf2.h"
#include "ui.h"
#include "fx.h"

#define N            VA_BLOCK_FRAMES
#define BLOCK_RATE   (VA_SAMPLE_RATE / N)
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         1.4f             /* voice sum -> clipper */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define SILENT       1e-5f              /* -100 dB */
#define PREVIEW_VEL  100

enum { E_DELAY, E_ATTACK, E_HOLD, E_DECAY, E_SUSTAIN, E_RELEASE, E_DONE };

struct env { int stage; float level; int count; float a_step, d_coef, r_coef, sustain; int hold; };
struct lfo { int delay; float phase; };

struct voice {
    const struct ms_region *r;          /* 0 = free */
    uint8_t key, down, held, released, fading, looping, filtered, stereo;
    uint32_t pos, loop_start, loop_end, end;
    float frac;
    float cents, ratio;                 /* pitch relative to the sample's own rate */
    float gain, left, right;            /* velocity and attenuation; pan */
    float vel_cents;                    /* velocity -> filter */
    struct env vol, mod;
    struct lfo vib, lfo;
    float amp_l, amp_r;                 /* levels reached at the end of the last block */
    float ic1[2], ic2[2];
    uint32_t age, note;
    struct mm_voice mm;                 /* matrix envelopes */
    float hit;                          /* velocity as played, 0..1 */
};

static struct voice voices[MS_MAX_VOICES];
static uint32_t age, note_serial;
static int voice_limit = MS_DEF_VOICES, voice_setting = MS_DEF_VOICES;
static float bend, wheel, ch_expr = 1.0f, ch_pan;
static float pressure, expression;      /* matrix sources, 0 until the controller moves */
static struct mm_set matrix;
static float mm_phase, mm_out;          /* the matrix's LFO */
static int bend_range = 2, sustain_down, bank_msb, bank_lsb, rpn_msb = 127, rpn_lsb = 127;
static uint8_t cc_expr = 127;
static uint8_t seq_count[128];
static uint32_t rnd = 0x1234567u;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks;
volatile uint32_t ms_cpu;
volatile uint8_t ms_voice_limit = MS_DEF_VOICES, ms_active;
uint32_t ms_ticks, ms_ticks_peak, ms_overloads;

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
static inline int clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float cb_gain(float cb) { return fexp2(cb * (-1.0f / 60.206f)); }       /* attenuation */
static inline float tc_blocks(float tc) { return fexp2(tc * (1.0f / 1200.0f)) * BLOCK_RATE; }

static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}

/* ---------- envelopes ---------- */

/* a time parameter moved by a knob: 64 = as in the file, 0 = shortest, 127 = 16 s */
static float knob_time(float tc, int knob)
{
    if (knob > 64) return tc + (4800.0f - tc) * (float)(knob - 64) * (1.0f / 63.0f);
    if (knob < 64) return tc - (tc + 12000.0f) * (float)(64 - knob) * (1.0f / 64.0f);
    return tc;
}

static void env_init(struct env *e, float delay, float attack, float hold)
{
    e->stage = E_DELAY;
    e->level = 0.0f;
    e->count = delay <= -12000.0f ? 0 : (int)tc_blocks(delay);
    float a = attack <= -12000.0f ? 0.0f : tc_blocks(attack);
    e->a_step = a > 1.0f ? 1.0f / a : 1.0f;
    e->hold = hold <= -12000.0f ? 0 : (int)tc_blocks(hold);
}

/* volume envelope: linear attack, then decay and release exponential (the time is for 100 dB) */
static float vol_step(struct env *e)
{
    switch (e->stage) {
    case E_DELAY:
        if (e->count-- > 0) return 0.0f;
        e->stage = E_ATTACK;
    /* fall through */
    case E_ATTACK:
        e->level += e->a_step;
        if (e->level < 1.0f) break;
        e->level = 1.0f;
        e->stage = E_HOLD;
        e->count = e->hold;
        break;
    case E_HOLD:
        if (e->count-- > 0) break;
        e->stage = E_DECAY;
    /* fall through */
    case E_DECAY:
        e->level *= e->d_coef;
        if (e->level > e->sustain) break;
        e->level = e->sustain;
        e->stage = E_SUSTAIN;
    /* fall through */
    case E_SUSTAIN:
        if (e->level < SILENT) e->stage = E_DONE;
        break;
    case E_RELEASE:
        e->level *= e->r_coef;
        if (e->level < SILENT) e->level = 0.0f, e->stage = E_DONE;
        break;
    default:
        return 0.0f;
    }
    return e->level;
}

/* modulation envelope: all stages linear */
static float mod_step(struct env *e)
{
    switch (e->stage) {
    case E_DELAY:
        if (e->count-- > 0) break;
        e->stage = E_ATTACK;
    /* fall through */
    case E_ATTACK:
        e->level += e->a_step;
        if (e->level < 1.0f) break;
        e->level = 1.0f;
        e->stage = E_HOLD;
        e->count = e->hold;
        break;
    case E_HOLD:
        if (e->count-- > 0) break;
        e->stage = E_DECAY;
    /* fall through */
    case E_DECAY:
        e->level -= e->d_coef;
        if (e->level > e->sustain) break;
        e->level = e->sustain;
        e->stage = E_SUSTAIN;
        break;
    case E_RELEASE:
        e->level -= e->r_coef;
        if (e->level < 0.0f) e->level = 0.0f;
        break;
    }
    return e->level;
}

static float lfo_step(struct lfo *l, float inc)
{
    if (l->delay > 0) { l->delay--; return 0.0f; }
    float t = l->phase * 4.0f;
    float v = t < 1.0f ? t : t < 3.0f ? 2.0f - t : t - 4.0f;
    l->phase += inc;
    if (l->phase >= 1.0f) l->phase -= 1.0f;
    return v;
}

/* ---------- voices ---------- */

static void voice_release(struct voice *v)
{
    if (!v->r || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    if (v->r->loop_mode == MS_LOOP_RELEASE) v->looping = 0;
    if (v->vol.stage != E_DONE) v->vol.stage = E_RELEASE;
    v->mod.stage = E_RELEASE;
}

static void all_off(int cut)
{
    for (int i = 0; i < MS_MAX_VOICES; i++) {
        if (cut) voices[i].r = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
}

/* a stolen or cut voice fades out over one block */
static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < MS_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->r || v->fading) continue;
        float score = v->vol.level * v->gain + (v->released ? 0.0f : 4.0f) + (v->vol.stage <= E_ATTACK ? 4.0f : 0.0f);
        if (!best || score < best_score || (score == best_score && v->age < best->age)) best = v, best_score = score;
    }
    if (best) best->fading = 1;
}

static struct voice *new_voice(void)
{
    int active = 0;
    for (int i = 0; i < MS_MAX_VOICES; i++) active += voices[i].r && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < MS_MAX_VOICES; i++) if (!voices[i].r) return &voices[i];
    for (int i = 0; i < MS_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

static void start(const struct ms_region *r, int key, int vel)
{
    struct voice *v = new_voice();
    const int16_t *g = r->gen;
    int ekey = g[G_KEYNUM] >= 0 ? g[G_KEYNUM] & 127 : key;
    int evel = g[G_VELOCITY] > 0 ? g[G_VELOCITY] & 127 : vel;
    v->r = r;
    v->key = (uint8_t)key;
    v->down = 1;
    v->held = v->released = v->fading = 0;
    v->stereo = r->data_r != 0;
    v->looping = r->loop_mode == MS_LOOP_ALWAYS || r->loop_mode == MS_LOOP_RELEASE;
    v->pos = 0;
    v->frac = 0.0f;
    v->loop_start = r->loop_start;
    v->loop_end = r->loop_end;
    v->end = r->end;
    v->cents = (float)((ekey - r->root) * g[G_SCALE] + g[G_COARSE] * 100 + g[G_FINE] + r->corr);
    v->ratio = (float)r->rate * (1.0f / VA_SAMPLE_RATE);

    float x = (float)evel * (1.0f / 127.0f);
    float track = (float)r->veltrack * 0.01f;
    float atten = (float)g[G_ATTEN] * (r->flags & MS_R_SF2 ? 0.4f : 1.0f);
    v->gain = (1.0f - track + track * x * x) * cb_gain(atten);

    float p = clampf(0.5f + (float)g[G_PAN] * 0.001f + ch_pan, 0.0f, 1.0f);
    if (v->stereo) {                    /* balance */
        v->left = p < 0.5f ? 1.0f : 2.0f - 2.0f * p;
        v->right = p > 0.5f ? 1.0f : 2.0f * p;
    } else {                            /* equal power */
        v->left = __builtin_sqrtf(1.0f - p);
        v->right = __builtin_sqrtf(p);
    }
    v->vel_cents = r->flags & MS_R_SF2 ? -2400.0f * (1.0f - x) * ((float)ms_value[P_VELFC] * (1.0f / 64.0f))
                                       : 0.0f;

    int up = 60 - ekey;
    env_init(&v->vol, g[G_VOL_DELAY], knob_time(g[G_VOL_ATTACK], ms_value[P_ATTACK]),
             (float)(g[G_VOL_HOLD] + up * g[G_VOL_KEYHOLD]));
    float d = tc_blocks(knob_time((float)(g[G_VOL_DECAY] + up * g[G_VOL_KEYDECAY]), ms_value[P_DECAY]));
    v->vol.d_coef = fexp2(-16.6096f / (d > 1.0f ? d : 1.0f));
    v->vol.sustain = cb_gain((float)clampi(g[G_VOL_SUSTAIN], 0, 1440));
    env_init(&v->mod, g[G_MOD_DELAY], g[G_MOD_ATTACK], (float)(g[G_MOD_HOLD] + up * g[G_MOD_KEYHOLD]));
    float md = tc_blocks((float)(g[G_MOD_DECAY] + up * g[G_MOD_KEYDECAY]));
    v->mod.d_coef = md > 1.0f ? 1.0f / md : 1.0f;
    v->mod.sustain = 1.0f - (float)clampi(g[G_MOD_SUSTAIN], 0, 1000) * 0.001f;
    float mr = tc_blocks((float)g[G_MOD_RELEASE]);
    v->mod.r_coef = mr > 1.0f ? 1.0f / mr : 1.0f;

    v->vib.delay = (int)tc_blocks((float)g[G_VIBLFO_DELAY]);
    v->lfo.delay = (int)tc_blocks((float)g[G_MODLFO_DELAY]);
    v->vib.phase = v->lfo.phase = 0.0f;

    v->filtered = g[G_FC] < 13500 || g[G_Q] > 0 || g[G_MODENV_FC] || g[G_MODLFO_FC] ||
                  ms_value[P_CUTOFF] < 64 || ms_value[P_RESO] > 64;
    v->ic1[0] = v->ic1[1] = v->ic2[0] = v->ic2[1] = 0.0f;
    v->amp_l = v->amp_r = 0.0f;
    v->age = ++age;
    v->note = note_serial;
    v->hit = (float)vel * (1.0f / 127.0f);
    mm_kill(&v->mm);
    mm_trigger(&v->mm);
}

static void note_off(int key)
{
    for (int i = 0; i < MS_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->r || v->key != key || !v->down) continue;
        v->down = 0;
        if (v->r->loop_mode == MS_ONESHOT) continue;
        if (sustain_down) v->held = 1;
        else voice_release(v);
    }
}

static void note_on(int key, int vel)
{
    int n = ms_nregions;
    if (!n) return;
    note_serial++;
    for (int i = 0; i < MS_MAX_VOICES; i++)     /* the same key again: let the old note go */
        if (voices[i].r && voices[i].key == key && voices[i].r->loop_mode != MS_ONESHOT) voice_release(&voices[i]);
    int count = seq_count[key]++;
    rnd = rnd * 1664525u + 1013904223u;
    int roll = (int)(rnd >> 24);
    for (int i = 0; i < n; i++) {
        const struct ms_region *r = &ms_regions[i];
        if (key < r->lokey || key > r->hikey || vel < r->lovel || vel > r->hivel) continue;
        if (r->seq_len > 1) {
            int k = count;
            while (k >= r->seq_len) k -= r->seq_len;
            if (k != r->seq_pos) continue;
        }
        if (roll < r->lorand || roll > r->hirand) continue;
        if (r->group)                           /* exclusive: cut what this group switches off */
            for (int j = 0; j < MS_MAX_VOICES; j++) {
                struct voice *v = &voices[j];
                if (v->r && v->r->off_by == r->group && v->note != note_serial) v->fading = 1;
            }
        start(r, key, vel);
    }
}

/* ---------- MIDI ---------- */

static struct va_nrpn nrpn;

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&ms_value[P_FX], cc, &value);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { ms_set(P_FX + fx, value); return; }
    switch (cc) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 1: wheel = (float)value * (1.0f / 127.0f); return;
    case 6:
        if (rpn_msb == 0 && rpn_lsb == 0) bend_range = clampi(value, 0, 24), ms_set(P_BEND, bend_range);
        return;
    case 11: cc_expr = (uint8_t)value; expression = (float)value * (1.0f / 127.0f); break;
    case 10: ch_pan = (float)(value - 64) * (1.0f / 128.0f); return;
    case 64:
        sustain_down = value >= 64;
        if (!sustain_down)
            for (int i = 0; i < MS_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
        return;
    case 98: case 99: rpn_msb = rpn_lsb = 127; return;
    case 100: rpn_lsb = value; return;
    case 101: rpn_msb = value; return;
    case 120: all_off(1); return;
    case 121: wheel = bend = pressure = expression = 0.0f; cc_expr = 127; ch_expr = 1.0f; sustain_down = 0;
        for (int i = 0; i < MS_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
        return;
    case 123: all_off(0); return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (ms_params[p].cc == cc && cc) ms_set(p, va_param_scale(&ms_params[p], value));
        return;
    }
    ch_expr = (float)cc_expr * (1.0f / 127.0f);
    ch_expr *= ch_expr;
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;        /* other system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    if (ms_channel && (st & 0x0F) != ms_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(last_note, m[2] & 127); break; }
        /* velocity 0 = note off */
    /* fall through */
    case 0x80: note_off(m[1] & 127); break;
    case 0xB0: control(m[1] & 127, m[2] & 127); break;
    case 0xC0: {
        if (bank_msb >= 126) {                  /* our patches: CC 0 = 126 factory, 127 user */
            va_patch_program(bank_msb - 126, m[1] & 127);
            va_service_wake = 1;
            break;
        }
        ms_named = 0;
        int bank = bank_msb ? bank_msb : bank_lsb;
        if ((st & 0x0F) == 9 || bank == 120) bank = 128;        /* drum kits */
        ms_request_program(bank, m[1] & 127);
        va_service_wake = 1;
        break;
    }
    case 0xD0: pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

struct blockp { float cutoff, reso, vib_rate, vib_depth, bend; };

/* one block of a voice into x (and y when stereo); returns the frames produced */
static int fetch(struct voice *v, float inc, float *x, float *y)
{
    const int16_t *a = v->r->data, *b = v->r->data_r;
    uint32_t pos = v->pos, ls = v->loop_start, le = v->loop_end, end = v->end;
    float frac = v->frac;
    int looping = v->looping, i;
    uint32_t len = le - ls;
    for (i = 0; i < N; i++) {
        uint32_t next = pos + 1;
        if (looping) {
            if (next >= le) next = ls;
        } else if (pos >= end) {
            break;
        }
        float s = (float)a[pos];
        x[i] = (s + frac * ((float)a[next] - s)) * (1.0f / 32768.0f);
        if (b) {
            float t = (float)b[pos];
            y[i] = (t + frac * ((float)b[next] - t)) * (1.0f / 32768.0f);
        }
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

/* zero-delay state variable filter, 12 dB */
static void filter(struct voice *v, int ch, float *x, int n, float g, float k, int type)
{
    float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    float c1 = v->ic1[ch], c2 = v->ic2[ch];
    for (int i = 0; i < n; i++) {
        float v3 = x[i] - c2;
        float band = a1 * c1 + a2 * v3;
        float low = c2 + a2 * c1 + a3 * v3;
        c1 = 2.0f * band - c1;
        c2 = 2.0f * low - c2;
        x[i] = type == MS_FILTER_LP ? low : type == MS_FILTER_HP ? x[i] - k * band - low : band;
    }
    v->ic1[ch] = c1;
    v->ic2[ch] = c2;
}

static void render_voice(struct voice *v, const struct blockp *P, float *left, float *right)
{
    const struct ms_region *r = v->r;
    const int16_t *g = r->gen;
    if (v->released) {                  /* the release time follows the knob while the note rings */
        float rel = tc_blocks(knob_time(g[G_VOL_RELEASE], ms_value[P_RELEASE]));
        v->vol.r_coef = fexp2(-16.6096f / (rel > 5.0f ? rel : 5.0f));
    }
    float env = vol_step(&v->vol);
    float m = mod_step(&v->mod);
    float vib = lfo_step(&v->vib, clampf(8.176f * fexp2(((float)g[G_VIBLFO_FREQ] + P->vib_rate) * (1.0f / 1200.0f))
                                         * (1.0f / BLOCK_RATE), 0.0f, 0.5f));
    float mod = lfo_step(&v->lfo, clampf(8.176f * fexp2((float)g[G_MODLFO_FREQ] * (1.0f / 1200.0f))
                                         * (1.0f / BLOCK_RATE), 0.0f, 0.5f));

    float sum[NDST];
    for (int d = 0; d < NDST; d++) sum[d] = 0.0f;
    if (matrix.n) {
        float src[MM_NSRC];
        src[MM_S_OFF] = 0.0f;
        mm_voice_step(&matrix, &v->mm, !v->released, src);
        src[MM_S_FENV] = m;
        src[MM_S_LENV] = env;
        src[MM_S_LFO] = mm_out;
        src[MM_S_VEL] = v->hit;
        src[MM_S_WHEEL] = wheel;
        src[MM_S_AFTER] = pressure;
        src[MM_S_EXPR] = expression;
        src[MM_S_KEY] = ((float)v->key - 60.0f) * (1.0f / 60.0f);
        mm_sum(&matrix, src, sum, NDST);
    }
    float cents = v->cents + P->bend + m * (float)g[G_MODENV_PITCH] + vib * ((float)g[G_VIBLFO_PITCH] + P->vib_depth) +
                  mod * (float)g[G_MODLFO_PITCH] + sum[D_PIT] * 1200.0f;
    float inc = clampf(v->ratio * fexp2(cents * (1.0f / 1200.0f)), 0.0f, 16.0f);

    static float x[N], y[N];
    int n = fetch(v, inc, x, y);
    for (int i = n; i < N; i++) x[i] = y[i] = 0.0f;

    float level = v->gain * env;
    if (g[G_MODLFO_VOL]) level *= cb_gain(mod * (float)g[G_MODLFO_VOL]);

    if (v->filtered || (matrix.dstmask & (1u << D_CUT | 1u << D_RES))) {
        float fc = (float)g[G_FC] + m * (float)g[G_MODENV_FC] + mod * (float)g[G_MODLFO_FC] + P->cutoff + v->vel_cents +
                   sum[D_CUT] * 6000.0f;
        float q = clampf((float)g[G_Q] + P->reso + sum[D_RES] * 240.0f, 0.0f, 400.0f);
        float hz = clampf(8.176f * fexp2(clampf(fc, 1500.0f, 13500.0f) * (1.0f / 1200.0f)), 20.0f,
                          0.4f * VA_SAMPLE_RATE);
        float w = hz * (3.14159265f / VA_SAMPLE_RATE);
        float w2 = w * w;
        float tg = w * (15.0f - w2) / (15.0f - 6.0f * w2);                /* tan(w) */
        float k = 1.41421356f * cb_gain(q);                             /* 1 / resonance */
        filter(v, 0, x, N, tg, k, r->filter);
        if (v->stereo) filter(v, 1, y, N, tg, k, r->filter);
        level *= cb_gain(q * 0.5f);
    }

    int dead = n < N || v->vol.stage == E_DONE;
    if (v->fading) level = 0.0f, dead = 1;
    level *= clampf(1.0f + sum[D_LVL], 0.0f, 2.0f);
    float pan = clampf(sum[D_PAN], -1.0f, 1.0f);
    float tl = level * v->left * (pan > 0.0f ? 1.0f - pan : 1.0f), tr = level * v->right * (pan < 0.0f ? 1.0f + pan : 1.0f);
    float al = v->amp_l, ar = v->amp_r;
    if (v->vol.stage <= E_ATTACK && al == 0.0f && v->vol.a_step >= 1.0f) al = tl, ar = tr;      /* keep the attack */
    float dl = (tl - al) * (1.0f / N), dr = (tr - ar) * (1.0f / N);
    if (n < N) dl = dr = 0.0f;                          /* sample ran out: no ramp */
    const float *src_r = v->stereo ? y : x;
    for (int i = 0; i < N; i++) {
        al += dl;
        ar += dr;
        left[i] += x[i] * al;
        right[i] += src_r[i] * ar;
    }
    v->amp_l = tl;
    v->amp_r = tr;
    if (dead) v->r = 0;
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > ms_cpu) ms_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        ms_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

/* the matrix's parameters, when they change; its LFO, once per block */
static void matrix_poll(void)
{
    static uint8_t seen[MM_COUNT];
    static int ready;
    int changed = !ready;
    for (int k = 0; k < MM_COUNT; k++)
        if (seen[k] != ms_value[P_MM + k]) seen[k] = ms_value[P_MM + k], changed = 1;
    if (changed) { mm_params(&matrix, seen, 1u << D_PIT, N, VA_SAMPLE_RATE); ready = 1; }
    if (matrix.srcmask & 1u << MM_S_LFO)
        mm_out = mm_lfo(&mm_phase, 0.1f * fexp2((float)ms_value[P_LFORATE] * (7.64f / 127.0f)) * (1.0f / BLOCK_RATE),
                        ms_value[P_LFOWAVE]);
}

static void panel_requests(void)
{
    if (ms_panic) {
        ms_panic = 0; preview_note = -1; all_off(1); bend = wheel = pressure = expression = 0.0f;
        voice_limit = voice_setting; ms_ticks_peak = 0;
    }
    if (ms_voices != voice_setting) voice_setting = voice_limit = clampi(ms_voices, MS_MIN_VOICES, MS_MAX_VOICES);
    if (ms_preview && preview_note < 0) { preview_note = last_note; note_on(preview_note, PREVIEW_VEL); }
    else if (!ms_preview && preview_note >= 0) { note_off(preview_note); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    ms_blocks++;
    if (!ms_nregions) all_off(1);       /* the loader is about to reuse the sample memory */
    panel_requests();
    matrix_poll();
    bend_range = ms_value[P_BEND];

    struct blockp P;
    P.cutoff = (float)((int)ms_value[P_CUTOFF] - 64) * 100.0f;
    P.reso = (float)((int)ms_value[P_RESO] - 64) * 4.0f;
    P.vib_rate = (float)((int)ms_value[P_VIBRATE] - 64) * 30.0f;
    P.vib_depth = (float)ms_value[P_VIBDEPTH] + wheel * (float)ms_value[P_WHEEL];
    P.bend = bend * (float)(bend_range * 100) + (float)(((int)ms_value[P_TRANSPOSE] - 24) * 100) +
             (float)((int)ms_value[P_TUNE] - 64);

    static float left[N], right[N];
    int i, active = 0;
    for (i = 0; i < N; i++) left[i] = right[i] = 0.0f;
    for (i = 0; i < MS_MAX_VOICES; i++)
        if (voices[i].r) { render_voice(&voices[i], &P, left, right); active++; }
    ms_active = (uint8_t)active;

    float vol = (float)ms_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * ch_expr * GAIN;
    float reverb = (float)ms_value[P_REVERB] * (1.0f / 127.0f);
    float chorus = ms_value[P_CHTYPE] >= 2 ? (float)ms_value[P_CHSEND] * (1.0f / 127.0f) : 0.0f;
    /* into the multi-effect only once the effects task has it running */
    int out = ms_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        float l = sat(left[i] * gain) * OUT_SCALE, rr = sat(right[i] * gain) * OUT_SCALE;
        float mono = (l + rr) * 0.5f;
        for (int c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = l;                        /* main outputs, or the multi-effect's inputs */
        bus[i][out + 1] = rr;
        bus[i][VA_SEND_REVERB] = mono * reverb;
        bus[i][VA_SEND_CHORUS] = mono * chorus;
    }

    /* CPU guard: if this block took too long, drop a voice and lower the limit */
    uint32_t t = va_ticks_since(t0);
    ms_ticks = t;
    if (t > ms_ticks_peak) ms_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > MS_MIN_VOICES) {
        ms_overloads++;
        if (voice_limit > active) voice_limit = active > MS_MIN_VOICES ? active : MS_MIN_VOICES;
        if (voice_limit > MS_MIN_VOICES) voice_limit--;
        steal();
    }
    ms_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < MS_MAX_VOICES; i++) voices[i].r = 0;
    ms_params_init();
    ms_panel_init();
}

/* installs the CHLD-task hook (va_service); the LCD is drawn by the panel code */
int instrument_status(char *line) { (void)line; return 0; }
