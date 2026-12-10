/* Mod-JV80 voice engine: a JV-80 patch has up to four tones; every sounding tone of a note is one voice
 * (wave -> TVF -> TVA -> pan and effect sends). Envelopes, LFOs, pitch and filter coefficients are updated
 * once per 32-frame block; levels are ramped in between. The effects are the VariOS's own (sdk/fx.c).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument: every
 * bus slot is overwritten and all channel messages are consumed.
 *
 * A rhythm set takes the place of the patch: each key plays its own tone, one voice, with a mute group.
 * Parameter curves: mjcurves.h. */
#include "nrpn.h"
#include "patch.h"
#include "varios.h"
#include "modjv80.h"
#include "mjcurves.h"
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
#define CHOKE_BLOCKS ((int)(MJ_CHOKE_SEC * BLOCK_RATE))
/* the FXM square wave as a 32-bit phase: the top bit is its half */
#define FXM_INC      ((uint32_t)(((uint64_t)MJ_FXM_HZ << 32) / VA_SAMPLE_RATE))

enum { MOD_OFF, MOD_PITCH, MOD_CUTOFF, MOD_RESO, MOD_LEVEL, MOD_PLFO1, MOD_PLFO2, MOD_FLFO1, MOD_FLFO2,
       MOD_ALFO1, MOD_ALFO2, MOD_RATE1, MOD_RATE2, MOD_DESTS };

/* four stages: 0..2 run after the note starts (the level of 2 is the sustain), 3 is the release */
struct env { int stage, left; float level, step, to[4]; int time[4]; };
struct lfo { int delay; float phase, fade, fade_step, from, next; };

struct voice {
    const struct mj_tone *t;            /* 0 = free */
    const struct mj_wave *w;
    const struct mj_rkey *drum;         /* the rhythm key that plays, 0 = a tone of a patch */
    uint8_t choke;                      /* blocks until a muted note is gone, 0 = not muted */
    uint8_t hold;                       /* blocks a one-shot key still waits before its release */
    uint8_t key, vel, off_vel, down, held, released, fading, looping, started, auto_release;
    int8_t fxm_start;                   /* half of the FXM wave the voice started in, -1 = not yet known */
    uint32_t pos;
    float frac, ratio;                  /* sample rate / output rate */
    float base;                         /* cents from the sample's own pitch, without the wave tuning */
    float porta, porta_step;
    int delay;                          /* blocks until the tone starts, -1 = at key off */
    int shift, off_wait;                /* a delayed tone also takes the key release that much later */
    struct env pitch, tvf, tva;
    struct lfo lfo[2];
    float gain;                         /* wave and patch level, velocity */
    float level_step;                   /* key follow, added to the tone level */
    float vel_pitch, vel_tvf;           /* velocity scaling of the envelope depths */
    float pan;                          /* 0..127 */
    float ic1, ic2;
    float amp[4];                       /* left, right, reverb, chorus reached at the end of the last block */
    uint32_t age;
};

static struct voice voices[MJ_MAX_VOICES];
static uint32_t age, last_note_block;
static int had_note;
static int voice_limit = MJ_DEF_VOICES, voice_setting = MJ_DEF_VOICES;
/* The three modulation sources rest at 0, so a patch sounds as programmed until a controller arrives. The
 * patches rely on it: many fade a tone in from level 0, or out, with mod wheel and expression. */
static float bend, wheel, pressure, expression, ch_volume, ch_pan;
static int sustain_down, bank_msb = -1, bank_lsb;
static uint8_t held[HELD_KEYS], held_vel[HELD_KEYS];
static int nheld, last_key = 60;
static uint32_t rnd = 0x1234567u;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks;
volatile uint32_t mj_cpu;
volatile uint8_t mj_voice_limit = MJ_DEF_VOICES, mj_active;
uint32_t mj_ticks, mj_ticks_peak, mj_overloads;

/* ---------- math ---------- */

typedef union { float f; uint32_t u; } fbits;

/* 2^x, relative error < 4e-6, x clamped to +-60 */
static inline float fexp2(float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 60.0f) x = 60.0f;
    int i = (int)(x + 64.5f) - 64;              /* nearest: the series is only used from -0.5 to 0.5 */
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

/* linear interpolation in a table; x in table steps, clamped to 0..n-1 */
static float lookup(const float *t, int n, float x)
{
    if (x <= 0.0f) return t[0];
    int i = (int)x;
    if (i >= n - 1) return t[n - 1];
    return t[i] + (x - (float)i) * (t[i + 1] - t[i]);
}

/* the two level tables, with fractions: 0..127 -> 0..1 */
static float step_amp(const uint8_t *t, float x, float scale)
{
    x = clampf(x, 0.0f, 127.0f);
    int i = (int)x;
    if (i >= 127) return (float)t[127] * scale;
    return ((float)t[i] + (x - (float)i) * (float)(t[i + 1] - t[i])) * scale;
}

static float level_amp(float x) { return step_amp(mj_level, x, 1.0f / 237.0f); }
static float env_amp(float x) { return step_amp(mj_env_level, x, 1.0f / 255.0f); }

/* the envelope level that gives this amplitude */
static float env_units(float amp)
{
    int lo = 0, hi = 127;
    while (lo < hi) {
        int mid = (lo + hi) >> 1;
        if ((float)mj_env_level[mid] * (1.0f / 255.0f) < amp) lo = mid + 1;
        else hi = mid;
    }
    return (float)lo;
}

/* envelope, LFO delay and fade times 0..127 -> blocks */
static float time_blocks(int v)
{
    if (v <= 0) return 0.0f;
    float x = v < 120 ? (float)v * 0.125f : 15.0f + (float)(v - 120) * (1.0f / 7.0f);
    return lookup(mj_time, 17, x) * BLOCK_RATE;
}

static float kf15(int v) { return mj_kf15[clampi(v, 0, 14)] * 0.01f; }

/* the level step (0..127) a velocity stands for. sense -63..63: 0 = no effect (127), positive = soft is lower,
 * negative = hard is lower; full effect from 32 on */
static float velocity_step(int sense, int curve, int vel)
{
    float c = (float)mj_velocity[clampi(curve, 0, 6)][vel & 127];
    float s = (float)sense * (1.0f / 32.0f);
    return clampf(s >= 0.0f ? 127.0f - (127.0f - c) * s : 127.0f + c * s, 0.0f, 127.0f);
}

/* time factor of a velocity time sense (values 0..14) */
static float time_sense(int value, int vel)
{
    return clampf(1.0f + kf15(value) * (float)(vel - 64) * MJ_TIME_SENSE, 0.05f, 2.0f);
}

/* ---------- envelopes ---------- */

/* Levels are 0..127 steps (the pitch envelope -63..63) and move linearly. Only the first stage of the amplitude
 * envelope (amp = 1) is linear in amplitude instead; level then holds the amplitude. */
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

/* the amplitude of the amplitude envelope */
static float env_value(const struct env *e) { return e->stage == 0 ? e->level : env_amp(e->level); }

static void env_set(struct env *e, const uint8_t *times, const float *to, float first, float follow)
{
    e->stage = 0;
    e->left = 0;
    e->level = 0.0f;
    for (int i = 0; i < 4; i++) {
        float t = time_blocks(times[i]) * (i == 0 ? first : follow);
        e->time[i] = (int)clampf(t, 0.0f, 1.0e6f);
        e->to[i] = to[i];
    }
}

/* ---------- LFOs ---------- */

static float lfo_inc(int rate) { return MJ_LFO_A * fexp2((float)clampi(rate, 0, 127) * (MJ_LFO_B / 127.0f)) / BLOCK_RATE; }

static void lfo_start(struct lfo *l, int sync, int rate, int delay, int fade_time, int fade_out)
{
    l->delay = delay >= 128 ? -1 : (int)time_blocks(delay);
    float f = time_blocks(fade_time);
    l->fade = fade_out ? 1.0f : 0.0f;
    l->fade_step = f > 1.0f ? 1.0f / f : 1.0f;
    if (fade_out) l->fade_step = f > 1.0f ? -1.0f / f : 0.0f;          /* no fade time: stays on */
    l->phase = 0.0f;
    if (!sync) {                                        /* free running: the same phase for every note */
        float p = (float)(mj_blocks & 0xFFFFFu) * lfo_inc(rate);
        l->phase = p - (float)(int)p;
    }
    l->from = noise();
    l->next = noise();
}

static float lfo_step(struct lfo *l, int form, int offset, float inc)
{
    if (l->delay) {
        if (l->delay > 0) l->delay--;
        if (l->fade == 0.0f) return 0.0f;               /* fade in: silent until the delay has passed */
    } else {
        l->fade = clampf(l->fade + l->fade_step, 0.0f, 1.0f);
    }
    float p = l->phase, v;
    float tri = p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
    switch (form) {
    case 0: v = tri; break;
    case 1: v = tri * (1.5707963f - tri * tri * (0.6459641f - 0.0751678f * tri * tri)); break;
    case 2: v = p < 0.5f ? 2.0f * p : 2.0f * p - 2.0f; break;        /* rising saw */
    case 3: v = p < 0.5f ? 1.0f : -1.0f; break;
    case 4: v = l->from; break;
    default: v = l->from + (l->next - l->from) * p; break;
    }
    l->phase += inc;
    if (l->phase >= 1.0f) {
        l->phase -= (float)(int)l->phase;
        l->from = l->next;
        l->next = noise();
    }
    return (v + (float)(offset - 2) * 0.5f) * l->fade;
}

/* ---------- voices ---------- */

static void begin(struct voice *v)
{
    v->started = 1;
    env_stage(&v->pitch, 0, 0);
    env_stage(&v->tvf, 0, 0);
    env_stage(&v->tva, 0, 1);
}

static void voice_release(struct voice *v)
{
    if (!v->t || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    for (int i = 0; i < 2; i++) if (v->lfo[i].delay < 0) v->lfo[i].delay = 0;
    if (!v->started) {
        if (v->delay < 0) { v->delay = 0; v->auto_release = 1; v->released = 0; }   /* key off tone: now */
        else if (v->t->delay_mode == 1) v->t = 0;       /* hold: released before it sounded */
        return;                                         /* normal: still sounds, then releases */
    }
    const struct mj_tone *t = v->t;
    /* off_vel stays at the neutral 64 for a rhythm key, whose release times are set at the strike */
    v->pitch.time[3] = (int)((float)v->pitch.time[3] * time_sense(t->penv_velocity_off, v->off_vel));
    v->tvf.time[3] = (int)((float)v->tvf.time[3] * time_sense(t->tvf_velocity_off, v->off_vel));
    v->tva.time[3] = (int)((float)v->tva.time[3] * time_sense(t->tva_velocity_off, v->off_vel));
    env_stage(&v->pitch, 3, 0);
    env_stage(&v->tvf, 3, 0);
    env_stage(&v->tva, 3, 1);
}

/* the key (or the pedal) lets go. Measured: a delayed tone releases as much later as it started, except in the
 * "hold" delay mode, where a tone that has not started is dropped */
static void key_released(struct voice *v)
{
    if (!v->t || v->released || v->off_wait) return;
    if (v->shift > 0 && v->t->delay_mode != 1) {
        v->down = v->held = 0;
        v->off_wait = v->shift;
    } else {
        voice_release(v);
    }
}

static void all_off(int cut)
{
    for (int i = 0; i < MJ_MAX_VOICES; i++) {
        if (cut) voices[i].t = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
    nheld = 0;
}

/* a stolen or cut voice fades out over one block */
static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < MJ_MAX_VOICES; i++) {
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
    for (int i = 0; i < MJ_MAX_VOICES; i++) active += voices[i].t && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < MJ_MAX_VOICES; i++) if (!voices[i].t) return &voices[i];
    for (int i = 0; i < MJ_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

/* the pitch a key asks of a tone, in cents above MIDI note 0 */
static float key_cents(const struct mj_tone *t, int key)
{
    return 6000.0f + (float)(key - 60) * mj_kf16[t->pitch_keyfollow & 15];
}

/* a voice of tone t for the key played; `note` is the key that sets pitch, zone and key follow */
static struct voice *start(const struct mj_tone *t, const struct mj_zones *z, uint32_t rate, int key, int note,
                           int vel, float porta, int porta_blocks, int playmate)
{
    if (!z->n) return 0;
    /* measured: a playmate tone is silent unless another note preceded it within the longest delay */
    int mate = t->delay_mode == 2 && t->delay_time && t->delay_time < 128;
    if (mate && playmate < 0) return 0;
    float cents = key_cents(t, note);
    /* the zone follows the sounding note, coarse tune included */
    int zone_key = clampi((int)(cents * 0.01f + 128.5f) - 128 + t->coarse, 0, 127), k = 0;
    while (k < z->n - 1 && zone_key > z->hikey[k]) k++;

    struct voice *v = new_voice();
    v->t = t;
    v->w = z->wave[k];
    v->drum = 0;
    v->choke = 0;
    v->key = (uint8_t)key;
    v->vel = (uint8_t)vel;
    v->down = 1;
    v->held = v->released = v->fading = v->started = v->auto_release = 0;
    v->looping = v->w->looped;
    v->pos = v->w->start;
    v->fxm_start = -1;
    v->frac = 0.0f;
    v->ratio = (float)rate * (1.0f / VA_SAMPLE_RATE);
    v->base = cents - (float)v->w->root * 100.0f + (float)(t->coarse * 100 + t->fine) +
              noise() * 0.5f * mj_random_pitch[t->random_pitch & 15] +
              noise() * (float)mj_cur.patch.c.analog_feel * (MJ_ANALOG_CENTS / 127.0f);
    v->porta = porta_blocks > 0 ? porta : 0.0f;
    v->porta_step = porta_blocks > 0 ? porta / (float)porta_blocks : 0.0f;

    float octaves = (float)(note - 60) * (1.0f / 12.0f);
    v->off_vel = 64;
    v->vel_pitch = velocity_step(t->penv_velocity_level, 0, vel) * (1.0f / 127.0f);
    v->vel_tvf = velocity_step(t->tvf_velocity_level, t->tvf_curve, vel) * (1.0f / 127.0f);
    v->gain = (float)v->w->volume * (1.0f / 127.0f) * level_amp((float)mj_cur.patch.c.patch_level) *
              level_amp(velocity_step(t->tva_velocity_level, t->tva_curve, vel));
    v->level_step = kf15(t->level_keyfollow) * octaves * MJ_KF_STEPS;

    float pan = t->pan >= 128 ? noise() * 63.5f + 63.5f : (float)t->pan;
    v->pan = pan + kf15(t->pan_keyfollow) * octaves * MJ_KF_STEPS + (float)(mj_cur.patch.c.patch_pan - 64);

    float knob_a = fexp2((float)((int)mj_value[P_ATTACK] - 64) * (1.0f / 16.0f));
    float knob_r = fexp2((float)((int)mj_value[P_RELEASE] - 64) * (1.0f / 16.0f));
    uint8_t times[4];
    float to[4];

    times[0] = t->penv_time1; times[1] = t->penv_time2; times[2] = t->penv_time3; times[3] = t->penv_time4;
    to[0] = t->penv_level1; to[1] = t->penv_level2; to[2] = t->penv_level3; to[3] = t->penv_level4;
    env_set(&v->pitch, times, to, time_sense(t->penv_velocity_on, vel),
            fexp2(-kf15(t->penv_time_keyfollow) * octaves));

    times[0] = t->tvf_time1; times[1] = t->tvf_time2; times[2] = t->tvf_time3; times[3] = t->tvf_time4;
    to[0] = t->tvf_level1; to[1] = t->tvf_level2; to[2] = t->tvf_level3; to[3] = t->tvf_level4;
    env_set(&v->tvf, times, to, time_sense(t->tvf_velocity_on, vel), fexp2(-kf15(t->tvf_time_keyfollow) * octaves));

    times[0] = t->tva_time1; times[1] = t->tva_time2; times[2] = t->tva_time3; times[3] = t->tva_time4;
    to[0] = t->tva_level1; to[1] = t->tva_level2; to[2] = t->tva_level3; to[3] = 0.0f;
    env_set(&v->tva, times, to, time_sense(t->tva_velocity_on, vel) * knob_a,
            fexp2(-kf15(t->tva_time_keyfollow) * octaves));
    v->tva.time[3] = (int)((float)v->tva.time[3] * knob_r);

    lfo_start(&v->lfo[0], t->lfo1_sync, t->lfo1_rate, t->lfo1_delay, t->lfo1_fade_time, t->lfo1_fade_out);
    lfo_start(&v->lfo[1], t->lfo2_sync, t->lfo2_rate, t->lfo2_delay, t->lfo2_fade_time, t->lfo2_fade_out);

    v->ic1 = v->ic2 = 0.0f;
    for (int i = 0; i < 4; i++) v->amp[i] = 0.0f;
    v->age = ++age;
    if (t->delay_time >= 128) v->delay = -1;
    else if (mate) v->delay = playmate;
    else v->delay = (int)((float)t->delay_time * (MJ_DELAY_SEC * BLOCK_RATE));
    v->shift = v->delay > 0 ? v->delay : 0;
    v->off_wait = 0;
    if (!v->delay) begin(v);
    return v;
}

/* one key of a rhythm set */
static void strike(int key, int vel)
{
    int i = key - MJ_FIRST_KEY;
    if (i < 0 || i >= MJ_RHYTHM_KEYS) return;
    const struct mj_rkey *k = &mj_cur.set.key[i];
    if (!k->t.tone_switch || !mj_cur.key[i].n) return;
    if (k->mute_group)                      /* the same key too; without a group, strikes pile up */
        for (int n = 0; n < MJ_MAX_VOICES; n++) {
            struct voice *v = &voices[n];
            if (v->t && v->drum && !v->choke && v->drum->mute_group == k->mute_group) {
                v->choke = CHOKE_BLOCKS + 1;
                v->down = v->held = 0;
            }
        }
    struct voice *v = start(&k->t, &mj_cur.key[i], mj_cur.key_rate[i], key, k->source_key, vel, 0.0f, 0, -1);
    if (!v) return;
    v->drum = k;
    v->hold = (uint8_t)(MJ_ONESHOT_SEC * BLOCK_RATE);
    /* measured: the release time too goes by the velocity of the strike */
    v->pitch.time[3] = (int)((float)v->pitch.time[3] * time_sense(k->t.penv_velocity_off, vel));
    v->tvf.time[3] = (int)((float)v->tvf.time[3] * time_sense(k->t.tvf_velocity_off, vel));
    v->tva.time[3] = (int)((float)v->tva.time[3] * time_sense(k->t.tva_velocity_off, vel));
}

static void play(int key, int vel, float porta, int porta_blocks, int playmate)
{
    for (int t = 0; t < 4; t++) {
        const struct mj_tone *tone = &mj_cur.patch.t[t];
        if (!tone->tone_switch) continue;
        if (mj_cur.patch.c.velocity_switch && (vel < tone->velocity_low || vel > tone->velocity_high)) continue;
        start(tone, &mj_cur.tone[t], mj_cur.tone_rate[t], key, key, vel, porta, porta_blocks, playmate);
    }
}

/* blocks of a glide over this many keys */
static int glide_blocks(int keys)
{
    int v = mj_cur.patch.c.porta_time;
    float t = v ? MJ_PORTA_A * fexp2((float)(v - 64) * (1.0f / MJ_PORTA_B)) * BLOCK_RATE : 0.0f;
    if (mj_cur.patch.c.porta_type) t *= (float)(keys < 0 ? -keys : keys) * (1.0f / 12.0f);
    return (int)t;
}

/* solo legato: the sounding voices move to another key without starting again */
static int retune(int key)
{
    int moved = 0;
    const struct mj_common *c = &mj_cur.patch.c;
    for (int i = 0; i < MJ_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t || v->released || v->fading) continue;
        float step = key_cents(v->t, key) - key_cents(v->t, v->key);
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

/* cuts every voice when the loader reuses, or has reused, the sample memory; the pedal stays as it is */
static void drop_stale(void)
{
    static uint32_t loads;
    if (!mj_ready || loads != mj_loads) {
        loads = mj_loads;
        for (int i = 0; i < MJ_MAX_VOICES; i++) voices[i].t = 0;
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
    if (!mj_ready) return;
    if (mj_cur.rhythm) { strike(key, vel); return; }
    const struct mj_common *c = &mj_cur.patch.c;
    uint32_t since = mj_blocks - last_note_block;
    last_note_block = mj_blocks;
    int playmate = !had_note || since > (uint32_t)(127.0f * MJ_DELAY_SEC * BLOCK_RATE) ? -1 : (int)since;
    had_note = 1;
    forget(key);
    int fingered = nheld > 0;
    if (nheld == HELD_KEYS) forget(held[0]);
    held[nheld] = (uint8_t)key;
    held_vel[nheld++] = (uint8_t)vel;

    float porta = 0.0f;
    int blocks = 0;
    if (c->porta_switch && (c->porta_mode || fingered)) {      /* mode 1 = always, 0 = legato only */
        porta = (float)(last_key - key) * 100.0f;
        blocks = glide_blocks(last_key - key);
    }
    last_key = key;
    if (c->key_assign) {                                        /* solo */
        if (c->solo_legato && fingered && retune(key)) return;
        for (int i = 0; i < MJ_MAX_VOICES; i++) if (voices[i].t) voices[i].fading = 1;
    } else {                                                    /* the same key again: let the old note go */
        for (int i = 0; i < MJ_MAX_VOICES; i++)
            if (voices[i].t && voices[i].key == key) key_released(&voices[i]);
    }
    play(key, vel, porta, blocks, playmate);
}

static void note_off(int key, int vel)
{
    int top = nheld > 0 && held[nheld - 1] == key;
    forget(key);
    if (mj_ready && !mj_cur.rhythm && mj_cur.patch.c.key_assign && top && nheld) {        /* solo: back to the key below */
        int back = held[nheld - 1];
        last_key = back;
        if (mj_cur.patch.c.solo_legato && retune(back)) return;
        for (int i = 0; i < MJ_MAX_VOICES; i++) if (voices[i].t) voices[i].fading = 1;
        play(back, held_vel[nheld - 1], 0.0f, 0, -1);
        return;
    }
    for (int i = 0; i < MJ_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->t || v->key != key || !v->down) continue;
        if (v->drum && !v->drum->sustain) continue;     /* a one-shot key does not hear the key let go */
        v->down = 0;
        if (!v->drum) v->off_vel = (uint8_t)vel;
        if (sustain_down && v->t->hold_switch) v->held = 1;
        else key_released(v);
    }
}

/* ---------- MIDI ---------- */

static void sustain(int down)
{
    sustain_down = down;
    if (!down)
        for (int i = 0; i < MJ_MAX_VOICES; i++) if (voices[i].held) key_released(&voices[i]);
}

static void volume(int v) { ch_volume = level_amp((float)v); }

static struct va_nrpn nrpn;

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&mj_value[P_FX], cc, &value);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { mj_set(P_FX + fx, value); return; }
    float x = (float)value * (1.0f / 127.0f);
    switch (cc) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 1: wheel = x; return;
    case 7: volume(value); return;
    case 11: expression = x; return;
    case 10: ch_pan = (float)(value - 64); return;
    case 64: sustain(value >= 64); return;
    case 120: all_off(1); return;
    case 121: wheel = pressure = expression = bend = 0.0f; sustain(0); return;
    case 123: all_off(0); return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (mj_params[p].cc == cc && cc) mj_set(p, va_param_scale(&mj_params[p], value));
    }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;        /* other system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    if (mj_channel && (st & 0x0F) != mj_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(last_note, m[2] & 127); break; }
        note_off(m[1] & 127, 64);               /* velocity 0 = note off */
        break;
    case 0x80: note_off(m[1] & 127, m[2] & 127); break;
    case 0xB0: control(m[1] & 127, m[2] & 127); break;
    case 0xC0:                                  /* CC0 = bank file, CC32 = 1..3: patch 129, 257, 385 and up */
        if (bank_msb >= VA_USER_BANK_CC) va_patch_program(bank_msb, m[1] & 127);        /* our user banks */
        else mj_request_program(bank_msb, (m[1] & 127) + (bank_lsb > 0 && bank_lsb < 4 ? bank_lsb * 128 : 0));
        va_service_wake = 1;
        break;
    case 0xD0: pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

/* LFO pitch depth -63..63 -> cents at the LFO's peak */
static float lfo_cents(int depth)
{
    float a = (float)(depth < 0 ? -depth : depth);
    float c = lookup(mj_lfo_pitch, 17, a <= 60.0f ? a * 0.25f : 15.0f + (a - 60.0f) * (1.0f / 3.0f));
    return depth < 0 ? -c : c;
}

/* amplitude LFO: it only takes level away, nothing at its upper peak (the lower one with a negative depth) */
static float lfo_amp(float l, float depth)
{
    if (depth == 0.0f) return 1.0f;
    float down = 0.5f - 0.5f * clampf(depth < 0.0f ? -l : l, -1.0f, 1.0f);
    return level_amp(127.0f - MJ_LFO_TVA * absf(depth) * down);
}


struct blockp { float cents, cutoff, reso, reverb, chorus; };
struct matrix { float to[MOD_DESTS]; };

static void modulate(const struct mj_tone *t, struct matrix *m)
{
    for (int i = 0; i < MOD_DESTS; i++) m->to[i] = 0.0f;
    const uint8_t *dest[3] = { &t->mod_dest1, &t->aftertouch_dest1, &t->expression_dest1 };
    const int8_t *sense[3] = { &t->mod_sense1, &t->aftertouch_sense1, &t->expression_sense1 };
    float x[3] = { wheel, pressure, expression };
    for (int s = 0; s < 3; s++)
        for (int i = 0; i < 4; i++) {                   /* four destinations, then four depths */
            int d = dest[s][i];
            if (d <= MOD_OFF || d >= MOD_DESTS) continue;
            m->to[d] += (float)sense[s][i] * (1.0f / 63.0f) * x[s];
        }
}

_Static_assert(__builtin_offsetof(struct mj_tone, mod_sense1) == __builtin_offsetof(struct mj_tone, mod_dest1) + 4 &&
               __builtin_offsetof(struct mj_tone, aftertouch_sense4) ==
               __builtin_offsetof(struct mj_tone, aftertouch_dest1) + 7 &&
               __builtin_offsetof(struct mj_tone, expression_sense4) ==
               __builtin_offsetof(struct mj_tone, expression_dest1) + 7, "modulation fields are not in a row");

/* one block of a voice at the sample step inc, from frame `turn` on at inc2; returns the frames produced */
static int fetch(struct voice *v, float inc, float inc2, int turn, float *x)
{
    const int16_t *a = v->w->data;
    uint32_t pos = v->pos, ls = v->w->loop_start, le = v->w->loop_end;
    float frac = v->frac;
    int looping = v->looping, i;
    uint32_t len = le - ls;
    for (i = 0; i < N; i++) {
        uint32_t next = pos + 1;
        if (i == turn) inc = inc2;
        if (looping) {
            if (next >= le) next = ls;
        } else if (pos >= le) {
            break;
        }
        float s = (float)a[pos];
        x[i] = (s + frac * ((float)a[next] - s)) * (1.0f / 32768.0f);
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
static void filter(struct voice *v, float *x, float g, float k, int highpass)
{
    float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    float c1 = v->ic1, c2 = v->ic2;
    for (int i = 0; i < N; i++) {
        float v3 = x[i] - c2;
        float band = a1 * c1 + a2 * v3;
        float low = c2 + a2 * c1 + a3 * v3;
        c1 = 2.0f * band - c1;
        c2 = 2.0f * low - c2;
        x[i] = highpass ? x[i] - k * band - low : low;
    }
    v->ic1 = c1;
    v->ic2 = c2;
}

static void render_voice(struct voice *v, const struct blockp *P, float out[4][N])
{
    const struct mj_tone *t = v->t;
    if (v->off_wait && !--v->off_wait) {
        voice_release(v);
        if (!v->t) return;
    }
    if (!v->started) {
        if (v->fading) { v->t = 0; return; }
        if (v->delay < 0 || --v->delay > 0) return;
        begin(v);
        if (v->released) { v->released = 0; v->auto_release = 1; }     /* let go while it waited */
    }
    struct matrix m;
    modulate(t, &m);

    float l1 = lfo_step(&v->lfo[0], t->lfo1_form, t->lfo1_offset,
                        lfo_inc(t->lfo1_rate + (int)(m.to[MOD_RATE1] * 64.0f)));
    float l2 = lfo_step(&v->lfo[1], t->lfo2_form, t->lfo2_offset,
                        lfo_inc(t->lfo2_rate + (int)(m.to[MOD_RATE2] * 64.0f)));
    float penv = env_step(&v->pitch, 0);
    float fenv = env_step(&v->tvf, 0);
    env_step(&v->tva, 1);
    float aenv = env_value(&v->tva);
    /* a one-shot rhythm key: each envelope goes on from its third stage straight into the release */
    if (v->drum && !v->drum->sustain && !v->released) {
        if (v->pitch.stage == 2 && !v->pitch.left) env_stage(&v->pitch, 3, 0);
        if (v->tvf.stage == 2 && !v->tvf.left) env_stage(&v->tvf, 3, 0);
        if (v->tva.stage == 2 && !v->tva.left) {
            if (v->hold) v->hold--;
            else env_stage(&v->tva, 3, 1);
        }
    }
    /* a tone that started after its key was let go: a looped wave releases at the sustain, a one-shot plays out */
    if (v->auto_release && v->looping && v->tva.stage == 2 && !v->tva.left) voice_release(v);

    float cents = v->base + (float)v->w->tune * 0.1f + v->porta + P->cents +
                  penv * (float)t->penv_depth * (100.0f / 63.0f) * v->vel_pitch +
                  l1 * (lfo_cents(t->lfo1_pitch) + m.to[MOD_PLFO1] * MJ_MOD_LFO_CENTS) +
                  l2 * (lfo_cents(t->lfo2_pitch) + m.to[MOD_PLFO2] * MJ_MOD_LFO_CENTS) +
                  m.to[MOD_PITCH] * MJ_MOD_CENTS +
                  bend * (float)((v->drum ? v->drum->bend_range
                                  : bend >= 0.0f ? mj_cur.patch.c.bend_up : -mj_cur.patch.c.bend_down) * 100);
    if (v->looping && v->pos >= v->w->loop_start) cents += (float)v->w->loop_tune * 0.1f;
    float inc = clampf(v->ratio * fexp2(cents * (1.0f / 1200.0f)), 0.0f, MJ_MAX_RATE / VA_SAMPLE_RATE);
    if (v->porta != 0.0f) {
        float p = v->porta - v->porta_step;
        v->porta = p * v->porta <= 0.0f ? 0.0f : p;
    }

    float inc2 = inc;
    int turn = N;
    if (t->fxm_switch) {
        uint32_t phase = mj_blocks * (N * FXM_INC);         /* wraps as the phase does */
        int half = (int)(phase >> 31);
        if (v->fxm_start < 0) v->fxm_start = (int8_t)half;
        float swing = (float)((t->fxm_depth & 15) + 1) * MJ_FXM_STEP;
        if (half == v->fxm_start) swing = -swing;
        uint32_t left = 0x80000000u - (phase & 0x7FFFFFFFu);    /* to the next edge */
        if (left <= (N - 1) * FXM_INC) turn = (int)((left + FXM_INC - 1) / FXM_INC);
        inc2 = inc * (1.0f - swing);
        inc = clampf(inc * (1.0f + swing), 0.0f, MJ_MAX_RATE / VA_SAMPLE_RATE);
        inc2 = clampf(inc2, 0.0f, MJ_MAX_RATE / VA_SAMPLE_RATE);
    }

    static float x[N];
    int n = fetch(v, inc, inc2, turn, x);
    for (int i = n; i < N; i++) x[i] = 0.0f;

    float tone = clampf(level_amp(clampf((float)t->level + v->level_step, 0.0f, 127.0f)) + m.to[MOD_LEVEL],
                        0.0f, 1.0f);
    float level = v->gain * aenv * tone * (t->volume_switch ? ch_volume : 1.0f) *
                  lfo_amp(l1, (float)t->lfo1_tva + m.to[MOD_ALFO1] * 63.0f) *
                  lfo_amp(l2, (float)t->lfo2_tva + m.to[MOD_ALFO2] * 63.0f);

    if (t->filter_mode) {
        float depth = fenv * (float)t->tvf_depth * (1.0f / 127.0f) * v->vel_tvf;
        float octaves = depth * (1.0f / MJ_TVF_ENV_OCT) +
                        (l1 * ((float)t->lfo1_tvf + m.to[MOD_FLFO1] * 63.0f) +
                         l2 * ((float)t->lfo2_tvf + m.to[MOD_FLFO2] * 63.0f)) * (1.0f / MJ_LFO_CUT_OCT) +
                        m.to[MOD_CUTOFF] * (63.0f / MJ_MOD_CUT_OCT);
        float res = clampf((float)t->resonance + P->reso + m.to[MOD_RESO] * MJ_MOD_RESO, 0.0f, 127.0f);
        float follow = mj_kf16[t->cutoff_keyfollow & 15] * 0.01f * (float)(v->key - 60) * (1.0f / 12.0f);
        float hz = lookup(mj_cutoff, 27, ((float)t->cutoff + P->cutoff) * 0.25f);
        if (octaves != 0.0f) hz = clampf(clampf(hz, MJ_CUT_LOW, MJ_CUT_HIGH) * fexp2(octaves), 0.0f, MJ_CUT_HIGH);
        hz *= fexp2(follow);
        int highpass = t->filter_mode == 2;
        if (highpass || hz < 6200.0f || res >= 1.0f) {                 /* an open low pass is left out */
            float open = 1.0f - res * (1.0f / 127.0f);
            /* without resonance the low pass reaches higher, the more so near the top */
            if (!highpass) hz *= 1.0f + open * (0.3f + clampf((hz - 3234.0f) * (1.25f / 4704.0f), 0.0f, 1.25f));
            hz = clampf(hz, 20.0f, 0.4f * VA_SAMPLE_RATE);
            float w = hz * (3.14159265f / VA_SAMPLE_RATE);
            float w2 = w * w;
            float g = w * (15.0f - w2) / (15.0f - 6.0f * w2);          /* tan(w) */
            float peak_db = res * (t->resonance_hard ? MJ_RES_HARD_DB : MJ_RES_SOFT_DB);
            filter(v, x, g, fexp2(-peak_db * 0.1660964f) * (1.0f + 0.25f * open), highpass);
        } else {
            /* left out: keep its memory where an open filter would have it, so that it can start without a pop
             * (a filter envelope with release time 0 switches it on at key release) */
            v->ic1 = 0.0f;
            v->ic2 = x[N - 1];
        }
    }

    int dead = n < N || (v->tva.stage == 3 && (!v->tva.left || v->tva.level < SILENT)) ||
               (v->tva.stage == 2 && v->tva.to[2] == 0.0f && v->tva.level < SILENT);   /* decayed away */
    if (v->fading) level = 0.0f, dead = 1;
    if (v->choke) {
        level *= (float)--v->choke * (1.0f / (CHOKE_BLOCKS + 1));
        if (!v->choke) dead = 1;
    }
    float pan = v->pan + ch_pan;
    float dry = level * (float)t->dry_level * (1.0f / 127.0f);
    float target[4] = {
        dry * clampf((127.0f - pan) * (1.0f / MJ_PAN_S), 0.0f, 1.0f), dry * clampf(pan * (1.0f / MJ_PAN_S), 0.0f, 1.0f),
        level * (float)t->reverb_send * (0.7f / 127.0f) * P->reverb,
        level * (float)t->chorus_send * (0.7f / 127.0f) * P->chorus,
    };
    /* a zero attack time must not be smoothed away */
    if (v->tva.stage == 0 && v->tva.time[0] == 0 && v->amp[0] == 0.0f && v->amp[1] == 0.0f)
        for (int c = 0; c < 4; c++) v->amp[c] = target[c];
    for (int c = 0; c < 4; c++) {
        float a = v->amp[c];
        float step = n < N ? 0.0f : (target[c] - a) * (1.0f / N);       /* sample ran out: no ramp */
        if (a != 0.0f || step != 0.0f)
            for (int i = 0; i < N; i++) {
                a += step;
                out[c][i] += x[i] * a;
            }
        v->amp[c] = target[c];
    }
    if (dead) v->t = 0;
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > mj_cpu) mj_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        mj_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void panel_requests(void)
{
    if (mj_panic) {
        mj_panic = 0; preview_note = -1; all_off(1); bend = wheel = pressure = expression = 0.0f;
        voice_limit = voice_setting; mj_ticks_peak = 0;
    }
    if (mj_voices != voice_setting) voice_setting = voice_limit = clampi(mj_voices, MJ_MIN_VOICES, MJ_MAX_VOICES);
    if (mj_preview && preview_note < 0) { preview_note = last_note; note_on(preview_note, PREVIEW_VEL); }
    else if (!mj_preview && preview_note >= 0) { note_off(preview_note, 64); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    mj_blocks++;
    drop_stale();
    panel_requests();

    struct blockp P;
    P.cents = (float)(((int)mj_value[P_TRANSPOSE] - 24) * 100 + (int)mj_value[P_TUNE] - 64);
    P.cutoff = (float)((int)mj_value[P_CUTOFF] - 64);
    P.reso = (float)((int)mj_value[P_RESO] - 64);
    P.reverb = (float)mj_value[P_RVSEND] * (1.0f / 64.0f);      /* 64 = as the patch */
    P.chorus = (float)mj_value[P_CHSEND] * (1.0f / 64.0f);

    static float mix[4][N];
    int i, c, active = 0;
    for (c = 0; c < 4; c++) for (i = 0; i < N; i++) mix[c][i] = 0.0f;
    for (i = 0; i < MJ_MAX_VOICES; i++)
        if (voices[i].t) { render_voice(&voices[i], &P, mix); active++; }
    mj_active = (uint8_t)active;

    float vol = (float)mj_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    /* into the multi-effect only once the effects task has it running */
    int out = mj_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        for (c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = sat(mix[0][i] * gain) * OUT_SCALE;        /* main outputs, or the multi-effect's inputs */
        bus[i][out + 1] = sat(mix[1][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_REVERB] = sat(mix[2][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_CHORUS] = sat(mix[3][i] * gain) * OUT_SCALE;
    }

    /* CPU guard: if this block took too long, drop a voice and lower the limit */
    uint32_t t = va_ticks_since(t0);
    mj_ticks = t;
    if (t > mj_ticks_peak) mj_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > MJ_MIN_VOICES) {
        mj_overloads++;
        if (voice_limit > active) voice_limit = active > MJ_MIN_VOICES ? active : MJ_MIN_VOICES;
        if (voice_limit > MJ_MIN_VOICES) voice_limit--;
        steal();
    }
    mj_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < MJ_MAX_VOICES; i++) voices[i].t = 0;
    volume(127);
    mj_params_init();
    mj_panel_init();
}

/* installs the CHLD-task hook (va_service); the LCD is drawn by the panel code */
int instrument_status(char *line) { (void)line; return 0; }
