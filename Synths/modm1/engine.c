/* Mod-M1 voice engine: Korg M1 programs (single, double, drums) and combinations of up to 8 timbres. Every
 * sounding oscillator of a note is one voice: multisound zone -> VDF (low pass) -> VDA -> pan and effect sends.
 * Envelopes, MGs and the filter are updated once per 32-frame block; levels are ramped in between. The effects are
 * the VariOS's own (menu.c maps the M1 types onto them).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument: every bus
 * slot is overwritten and all channel messages are consumed.
 *
 * No M1 was available to measure: every curve below marked "estimate" is a guess at the M1's behaviour from its
 * parameter ranges and manuals. README "Estimates" lists them. */
#include "varios.h"
#include "modm1.h"
#include "fx.h"
#include "patch.h"
#include "vdf.h"

#define N            VA_BLOCK_FRAMES
#define BLOCK_RATE   (VA_SAMPLE_RATE / N)
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         1.0f                /* voice sum -> clipper: Korg's M1 plugin level (A/B of 100 combinations, 2026-12-12) */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define SILENT       1e-4f
#define PREVIEW_VEL  100
#define MAX_INC      8.0f                /* sample step limit */

/* ---------- estimates (no M1 measured) ---------- */
#define EG_TIME_A    0.008f              /* MG delay and OSC2 delay v = A * 2^(v / B) seconds (the EGs use the M1's tables) */
#define EG_TIME_B    8.5f
#define PITCH_EG_CENTS 1200.0f           /* pitch EG level 99 */
/* pitch MG: the M1's depth table (8191 at 99) x 12387 / 65536 in pitch units of 128 a semitone (Korg's plugin) */
#define PMG_CENTS    (12387.0f / 65536.0f * 100.0f / 128.0f)
/* VDF, from Korg's M1 plugin (M1.dll sub_180088910 / sub_180082C70 / sub_180084D50, 2026-12-04): a cutoff sum in
 * units of 768 an octave (440 Hz at 4416), 0..8191: cutoff x 82.75, 64 a semitone above C1, the zone's offset x 82,
 * keyboard track, EG, aftertouch, joystick and MG; four equal one-pole low passes (24 dB) whose pole comes from
 * vdf.h (vdfpoles.py), changed smoothly. No resonance: the plugin's added resonance is off on every M1 program. */
#define CUT_STEP     (21183.0f / 256.0f) /* a cutoff step in units */
#define CUT_MAX      8191.0f
/* VDA, from Korg's M1 plugin (M1.dll sub_180088910 / sub_180082C70, 2026-12-04): the oscillator level, the keyboard
 * track and the aftertouch add up in one linear amount (0..8191, level 99 = 8167), velocity scales it. In level
 * units (82.5 each): keyboard 4 * (note - key) * floor(329 * track / 256) clamped to +-8192, aftertouch
 * 42112 * pressure(0..127) * amount / 65536. Velocity: see vel_gain(). */
#define AMP_UNIT     82.5f
#define AMP_MAX      (8191.0f / AMP_UNIT)
/* the M1's control tick (Korg's plugin: every 660 samples of its 31.25 kHz engine): EG and MG steps */
#define EG_TICK      (660.0f / 31250.0f)
#define EG_TPB       ((float)N / (float)VA_SAMPLE_RATE / EG_TICK)          /* ticks a block */
#define DRUM_TUNE_CENTS 10.0f            /* per step of a drum key's tune */

/* stages 0..2 run after the note starts (the level of the last one is the sustain), 3 is the release */
/* an EG as the M1 runs it (tables from its OS, use from Korg's plugin): per stage a target level and a time index
 * 0..255; a rise is linear, a fall exponential; linear: every segment linear (the pitch EG) */
struct env { int stage, left, nstages, linear, idx[4]; float level, to[4], from, diff, p, rate, end, factor[4]; };

struct voice {
    const struct mm_timbre *tb;         /* 0 = free */
    const uint8_t *o;                   /* oscillator block of the program */
    const struct mm_sample *s;
    uint8_t key, vel, down, held, released, fading, started, hold;
    uint8_t mg_pitch, mg_filter;        /* the MGs reach this oscillator */
    int8_t channel;
    uint32_t pos;
    float frac, ratio;                  /* ROM rate / output rate, with the zone's tuning and the key */
    int delay;                          /* blocks until the oscillator starts */
    struct env pitch, vdf, vda;
    float pitch_scale, egint;           /* velocity scaling of pitch EG levels, VDF EG: units a level step */
    float cut;                          /* VDF cutoff sum of the cutoff, key and zone (units, 0..8191) */
    float gain, pan;                    /* gain: velocity and timbre level; pan 0..1 */
    float amp_units;                    /* VDA level + keyboard track, in level units (0..99 = 0..8167 in the plugin) */
    float mgp_phase, mgf_phase;
    int mgp_wait, mgf_wait;
    float mgp_fade, mgf_fade, mgp_step, mgf_step;
    float lp[4], pole;                  /* VDF state; pole < 0: not yet set */
    float amp[4];
    uint32_t age;
};

static struct voice voices[MM_MAX_VOICES];
static uint32_t age;
static int voice_limit = MM_DEF_VOICES, voice_setting = MM_DEF_VOICES;
static float bend, wheel, cc2, pressure, expression = 1.0f, ch_volume = 1.0f;
static int sustain_down, bank_msb, bank_lsb;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks;
volatile uint32_t mm_cpu, mm_blocks;
volatile uint8_t mm_voice_limit = MM_DEF_VOICES, mm_active;
/* effect sends and the MFX switch, set by menu.c from the sound's effects (0..127) */
uint32_t mm_ticks, mm_ticks_peak, mm_overloads;

/* ---------- math ---------- */

typedef union { float f; uint32_t u; } fbits;

/* 2^x, relative error < 4e-6 */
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
static inline float sat(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - 0.14814815f * x * x * x;
}
static inline float s8(uint8_t v) { return (float)(int8_t)v; }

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

static float eg_blocks(int v)
{
    if (v <= 0) return 0.0f;
    return EG_TIME_A * fexp2((float)v * (1.0f / EG_TIME_B)) * BLOCK_RATE;
}

/* velocity sensitivity s (-99..99) as a factor 0..1: positive = soft notes get less, negative = hard notes */
static float vel_factor(float s, int vel)
{
    float x = (float)vel * (1.0f / 127.0f);
    s *= 1.0f / 99.0f;
    return clampf(s >= 0.0f ? 1.0f - s * (1.0f - x) : 1.0f + s * x, 0.0f, 1.0f);
}

/* the M1's velocity table (its OS; Korg's plugin has it too, word_1801B4770: about 60 + 15569 (i / 252)^3), over its
 * value at i = 252 (full velocity, or no sensitivity); i from the velocity and the sensitivity as in the plugin */
static float vel_gain(int sens, int vel)
{
    int k = (329 * sens) >> 8, x;               /* arithmetic shift: floor, as in the plugin */
    if (k < -127) x = -127 * vel;
    else x = k >= 0 ? (vel - 127) * k : vel * k;
    return (float)mm_rom.vel_curve[((x - 255) >> 6) & 0xFF] / (float)mm_rom.vel_curve[252];
}

/* ---------- envelopes ---------- */

static void env_stage(struct env *e, int stage)
{
    e->stage = stage;
    float to = e->to[stage];
    int i = e->idx[stage];
    if (i <= 0) { e->level = to; e->left = 0; return; }       /* a stage to the same level still takes its time */
    e->left = 1;
    if (e->linear || to > e->level) {                   /* rise: a 16-bit phase gains rise[i] a tick, to 65500 */
        e->from = e->level;
        e->diff = to - e->level;
        e->p = 0.0f;
        e->rate = (float)mm_rom.eg_rise[i] * (1.0f / 65500.0f) * EG_TPB;
        e->end = -1.0f;
    } else {                                            /* fall: the phase loses fall[i] * phase / 65536 a tick */
        e->from = to;
        e->diff = e->level - to;
        e->p = 1.0f;
        e->rate = 1.0f - fexp2(EG_TPB * flog2(1.0f - (float)mm_rom.eg_fall[i] * (1.0f / 65536.0f)));
        e->end = to != 0.0f ? 255.0f / 65536.0f : 0.0f;     /* at least one step of 1 a tick */
    }
}

static float env_step(struct env *e)
{
    while (!e->left && e->stage < e->nstages - 1) env_stage(e, e->stage + 1);
    if (e->left) {
        if (e->end < 0.0f) {
            e->p += e->rate;
            if (e->p >= 1.0f) { e->p = 1.0f; e->left = 0; }
        } else {
            float d = e->p * e->rate;
            e->p -= d > EG_TPB * (1.0f / 65536.0f) ? d : EG_TPB * (1.0f / 65536.0f);
            if (e->p <= e->end) { e->p = 0.0f; e->left = 0; }
        }
        e->level = e->left ? e->from + e->diff * e->p : e->to[e->stage];
    }
    return e->level;
}

/* the time index of an EG stage: 330 * time * (32768 + modulation) >> 22, times other factors, at most 255 */
static int eg_index(int t, int mod, float factor)
{
    float x = (float)(330 * t) * (float)(mod + 32768) * (1.0f / 65536.0f) * factor;
    int i = (int)x >> 6;
    return i < 0 ? 0 : i > 255 ? 255 : i;
}

/* EG time modulation by key and velocity, as in Korg's plugin: the switch bits 0-3 pick the stages (attack,
 * decay, slope, release), bits 4-7 their direction (set: higher keys / harder notes give longer times) */
static int time_mod(int stage, int key_amount, int key_sw, int vel_amount, int vel_sw, int key, int center, int vel)
{
    int m = 0;
    if (key_sw >> stage & 1) {
        int t = clampi((((329 * key_amount) >> 7) & ~1) * (key - center), -16384, 16383);
        m += key_sw & (16 << stage) ? t : -t;
    }
    if (vel_sw >> stage & 1) {
        int t = clampi((vel - 64) * (((329 * vel_amount) >> 6) & ~3), -16384, 16383);
        m += vel_sw & (16 << stage) ? t : -t;
    }
    return clampi(2 * m, -32768, 32767);
}

/* ---------- voices ---------- */

static void voice_release(struct voice *v)
{
    if (!v->tb || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    if (!v->started) { v->tb = 0; return; }
    env_stage(&v->pitch, 3);
    env_stage(&v->vdf, 3);
    env_stage(&v->vda, 3);
}

static void all_off(int cut)
{
    for (int i = 0; i < MM_MAX_VOICES; i++) {
        if (cut) voices[i].tb = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
}

static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < MM_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->tb || v->fading) continue;
        float score = v->vda.level * (1.0f / 99.0f) * v->gain * v->amp_units * (1.0f / 99.0f) + (v->released ? 0.0f : 4.0f);
        if (!best || score < best_score || (score == best_score && v->age < best->age)) best = v, best_score = score;
    }
    if (best) best->fading = 1;
}

static struct voice *new_voice(void)
{
    int active = 0;
    for (int i = 0; i < MM_MAX_VOICES; i++) active += voices[i].tb && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < MM_MAX_VOICES; i++) if (!voices[i].tb) return &voices[i];
    for (int i = 0; i < MM_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

/* MG frequency: the M1's rate table (its OS) adds rate[f] to a 16-bit phase each tick */
static float mg_hz(int f) { return (float)mm_rom.mg_rate[f > 99 ? 99 : f] * (1.0f / 65536.0f / EG_TICK); }

static void mg_start(const uint8_t *p, int form, int delay, float *phase, int *wait, float *fade, float *step)
{
    float hz = mg_hz(p[form + 1]);
    if (p[form] & 0x80) *phase = 0.0f;                  /* key sync */
    else {                                              /* free running: the same phase for every note */
        float x = (float)(mm_blocks & 0xFFFFFu) * hz * (1.0f / BLOCK_RATE);
        *phase = x - (float)(int)x;
    }
    /* delay (Korg's plugin, the M1's table): a counter gains delay[v] a tick up to 65535; the MG is off for the
     * first half and fades in linearly over the second */
    float d = p[delay] ? 65535.0f / (float)mm_rom.mg_delay[p[delay] > 99 ? 99 : p[delay]] / EG_TPB : 0.0f;  /* blocks */
    *wait = (int)(d * 0.5f);
    *fade = d > 1.0f ? 0.0f : 1.0f;
    *step = d > 2.0f ? 2.0f / d : 1.0f;
}

/* one oscillator voice. note: the key that picks the zone and sets the pitch; cents: offset from it */
static struct voice *start(const struct mm_timbre *tb, int osc, const struct mm_sample *s, float root_cents,
                           int key, int note, int vel, float cents, float level, float pan, int delay, float decay,
                           float amp_scale, int cut_steps)
{
    const uint8_t *p = tb->prog;
    const uint8_t *o = p + (osc ? M_OSC_BLOCK2 : M_OSC_BLOCK1);
    struct voice *v = new_voice();
    v->tb = tb;
    v->o = o;
    v->s = s;
    v->key = (uint8_t)key;
    v->vel = (uint8_t)vel;
    v->down = 1;
    v->held = v->released = v->fading = v->started = 0;
    v->hold = (p[M_ASSIGN] & 2) != 0;
    v->mg_pitch = (p[M_PMG_FORM] >> (5 + osc)) & 1;
    v->mg_filter = (p[M_FMG_FORM] >> (5 + osc)) & 1;
    v->pos = s->start;
    v->frac = 0.0f;
    v->ratio = (float)mm_rom.rate * (1.0f / VA_SAMPLE_RATE) *
               fexp2(((float)note * 100.0f + cents - root_cents) * (1.0f / 1200.0f));

    /* pitch EG: start level, attack, decay to 0 (the sustain), release to the release level; every move linear,
     * times shortened by velocity (Korg's plugin: modulation (1316 * (64 - velocity) * velocity time) >> 8) */
    struct env *e = &v->pitch;
    int pm = clampi((1316 * (64 - vel) * (int)s8(o[O_P_VEL_TIME])) >> 8, -32768, 32767);
    e->nstages = 2;
    e->linear = 1;
    e->level = s8(o[O_P_START]);
    e->to[0] = s8(o[O_P_ALEVEL]); e->idx[0] = eg_index(o[O_P_ATIME], pm, 1.0f);
    e->to[1] = 0.0f;              e->idx[1] = eg_index(o[O_P_DTIME], pm, 1.0f);
    e->to[3] = s8(o[O_P_RLEVEL]); e->idx[3] = eg_index(o[O_P_RTIME], pm, 1.0f);
    v->pitch_scale = vel_factor(s8(o[O_P_VEL_LEVEL]), vel) * (PITCH_EG_CENTS / 99.0f);

    /* VDF EG */
    int fk = o[O_F_KBD_TIME], fks = o[O_F_KBD_SW], fv = o[O_F_VEL_TIME], fvs = o[O_F_VEL_SW], fc = o[O_F_KEY];
    e = &v->vdf;
    e->nstages = 3;
    e->linear = 0;
    e->level = 0.0f;
    e->to[0] = s8(o[O_F_ALEVEL]);  e->idx[0] = eg_index(o[O_F_ATIME], time_mod(0, fk, fks, fv, fvs, note, fc, vel), 1.0f);
    e->to[1] = s8(o[O_F_BREAK]);   e->idx[1] = eg_index(o[O_F_DTIME], time_mod(1, fk, fks, fv, fvs, note, fc, vel), 1.0f);
    e->to[2] = s8(o[O_F_SUSTAIN]); e->idx[2] = eg_index(o[O_F_STIME], time_mod(2, fk, fks, fv, fvs, note, fc, vel), 1.0f);
    e->to[3] = s8(o[O_F_RLEVEL]);  e->idx[3] = eg_index(o[O_F_RTIME], time_mod(3, fk, fks, fv, fvs, note, fc, vel), 1.0f);
    /* the plugin's VDF sums (units): EG intensity 660 * int * (16383 + velocity term) >> 16 a 330th of a level step;
     * the velocity term lowers it for soft notes (intensity + ) or for hard ones (-); key: 64 a semitone above C1
     * (the key with the timbre's transpose, not the oscillator's octave), keyboard track floor(329 * kbd / 256) a
     * semitone from the VDF key, zone 82 a step, within +-8192; the cutoff, 82.75 a step, brings it into 0..8191 */
    int fvi = (329 * (int)s8(o[O_F_VEL_INT])) >> 8;
    int fvt = fvi >= 0 ? (vel - 127) * fvi : vel * fvi;
    v->egint = (float)((660 * (int)o[O_F_EG_INT] * (fvt + 0x3FFF)) >> 16) * (330.0f / 65536.0f);
    int ck = clampi((key >= 24 ? (key - 24) * 64 : 0) + 82 * cut_steps +
                    (key - (int)o[O_F_KEY]) * ((329 * (int)s8(o[O_F_KBD])) >> 8), -8192, 8191);
    v->cut = (float)clampi(((21183 * (int)o[O_F_CUTOFF]) >> 8) + ck, 0, 8191);

    /* VDA EG; the knobs scale attack and release; decay: a drum key's decay (the decay stage only, as the plugin) */
    int ak = o[O_A_KBD_TIME], aks = o[O_A_KBD_SW], av = o[O_A_VEL_TIME], avs = o[O_A_VEL_SW], ac = o[O_A_KEY];
    float knob_a = fexp2((float)((int)mm_value[P_ATTACK] - 64) * (1.0f / 16.0f));
    float knob_r = fexp2((float)((int)mm_value[P_RELEASE] - 64) * (1.0f / 16.0f));
    e = &v->vda;
    e->nstages = 3;
    e->linear = 0;
    e->level = 0.0f;
    e->to[0] = (float)o[O_A_ALEVEL];  e->idx[0] = eg_index(o[O_A_ATIME], time_mod(0, ak, aks, av, avs, note, ac, vel), knob_a);
    e->to[1] = (float)o[O_A_BREAK];   e->idx[1] = eg_index(o[O_A_DTIME], time_mod(1, ak, aks, av, avs, note, ac, vel), decay);
    e->to[2] = (float)o[O_A_SUSTAIN]; e->idx[2] = eg_index(o[O_A_STIME], time_mod(2, ak, aks, av, avs, note, ac, vel), 1.0f);
    e->to[3] = 0.0f;                  e->idx[3] = eg_index(o[O_A_RTIME], time_mod(3, ak, aks, av, avs, note, ac, vel), knob_r);

    /* the plugin's VDA: level and keyboard track in level units (aftertouch is added per block), velocity a gain */
    int kt = (note - (int)o[O_A_KEY]) * ((329 * (int)(int8_t)o[O_A_KBD]) >> 8);
    kt = kt < -2048 ? -2048 : kt > 2047 ? 2047 : kt;
    v->amp_units = (float)o[O_A_LEVEL] * amp_scale * (165.0f * 32768.0f / 65536.0f / AMP_UNIT) + (float)(4 * kt) * (1.0f / AMP_UNIT);
    v->gain = vel_gain(s8(o[O_A_VEL]), vel) * level;
    v->pan = pan;

    mg_start(p, M_PMG_FORM, M_PMG_DELAY, &v->mgp_phase, &v->mgp_wait, &v->mgp_fade, &v->mgp_step);
    mg_start(p, M_FMG_FORM, M_FMG_DELAY, &v->mgf_phase, &v->mgf_wait, &v->mgf_fade, &v->mgf_step);
    for (int i = 0; i < 4; i++) v->lp[i] = 0.0f;
    v->pole = -1.0f;
    for (int i = 0; i < 4; i++) v->amp[i] = 0.0f;
    v->age = ++age;
    v->delay = delay;
    if (!delay) {
        v->started = 1;
        env_stage(&v->pitch, 0);
        env_stage(&v->vdf, 0);
        env_stage(&v->vda, 0);
    }
    return v;
}

/* the zone of a multisound for a note */
static const struct mm_zone *zone_for(int multi, int note)
{
    if (multi >= MM_CARD_MULTI) {                       /* the bank's card, or the Plus+1 board */
        if (multi - MM_CARD_MULTI >= mm_rom.ncard) return 0;
        multi += mm_rom.card_first - MM_CARD_MULTI;
    }
    if (multi < 0 || multi >= mm_rom.nmulti) return 0;
    const struct mm_multi *m = &mm_rom.multi[multi];
    if (!m->nzones) return 0;
    int k = 0;
    while (k < m->nzones - 1 && note > mm_rom.zone[m->first + k].top) k++;
    return &mm_rom.zone[m->first + k];
}

static float timbre_pan(const struct mm_timbre *tb) { return tb->pan <= 10 ? (float)tb->pan * 0.1f : 0.5f; }

static void play_osc(const struct mm_timbre *tb, int osc, int key, int vel, float level)
{
    const uint8_t *p = tb->prog;
    /* byte 11 bit 4 / 6: OSC1 / OSC2 plays a card multisound, 100 and up (the Plus+1 sounds on an M1 Plus+1) */
    int multi = p[osc ? M_OSC2 : M_OSC1] + ((p[M_ASSIGN] & (osc ? 0x40 : 0x10)) ? MM_CARD_MULTI : 0);
    int note = key + 12 * (int8_t)p[osc ? M_OCT2 : M_OCT1] + (osc ? (int8_t)p[M_INTERVAL] : 0);
    note = clampi(note, 0, 127);
    const struct mm_zone *z = zone_for(multi, note);
    if (!z) return;                                     /* a card multisound the ROM does not have */
    float cents = (float)tb->detune + (osc ? s8(p[M_DETUNE]) : 0.0f);
    int delay = osc ? (int)eg_blocks(p[M_DELAY]) : 0;
    /* root key + 128: an NT ("no transpose") multisound, at its own pitch on every key */
    int root = z->root;
    if (root & 0x80) note = root = root & 0x7F;
    /* the zone's level and cutoff offsets (Korg's plugin: amp level x (1 + v * 330 / 32768), cutoff + 82 v) */
    start(tb, osc, &mm_rom.sample[z->sample], (float)root * 100.0f - (float)z->cents, key, note, vel, cents,
          level, timbre_pan(tb), delay, 1.0f, 1.0f + (float)z->level * (330.0f / 32768.0f), z->cutoff);
}

/* drum program: the kit (OSC1's multisound number) says which drum sound a key plays */
static void play_drum(const struct mm_timbre *tb, int key, int vel, float level)
{
    int kit = tb->prog[M_OSC1] & 3;
    const uint8_t *k = mm_cur.kits[kit];
    for (int i = 0; i < MM_KIT_KEYS; i++, k += K_SIZE) {
        if (k[K_KEY] != key || !k[K_SOUND] || k[K_SOUND] > mm_rom.ndrums) continue;
        const struct mm_sample *s = &mm_rom.sample[mm_rom.drum[k[K_SOUND] - 1]];
        /* Korg's plugin: level and decay scale by 1 + v * 330 / 32768 (the amp level; the decay stage's time) */
        float pan = k[K_PAN] <= 10 ? (float)k[K_PAN] * 0.1f : 0.5f;
        /* the drum plays at its own pitch: "note" 60 with a root of 60 */
        start(tb, 0, s, 6000.0f, key, 60, vel, s8(k[K_TUNE]) * DRUM_TUNE_CENTS, level, pan, 0,
              clampf(1.0f + s8(k[K_DECAY]) * (330.0f / 32768.0f), 0.0f, 2.0f),
              clampf(1.0f + s8(k[K_LEVEL]) * (330.0f / 32768.0f), 0.0f, 2.0f), 0);
        return;
    }
}

static int listens(const struct mm_timbre *tb, int ch)
{
    if (!mm_channel) return 1;                          /* omni */
    int base = mm_channel - 1;
    if (mm_cur.combi && mm_cur.type == 4) return ((base + tb->channel) & 15) == ch;    /* multi */
    return ch == base;
}

/* cuts every voice when the sound has changed */
static void drop_stale(void)
{
    static uint32_t loads;
    if (!mm_ready || loads != mm_loads) {
        loads = mm_loads;
        for (int i = 0; i < MM_MAX_VOICES; i++) voices[i].tb = 0;
    }
}

static void note_on(int ch, int key, int vel)
{
    drop_stale();
    if (!mm_ready) return;
    for (int t = 0; t < mm_cur.ntimbres; t++) {
        const struct mm_timbre *tb = &mm_cur.t[t];
        if (!listens(tb, ch) || key < tb->key_low || key > tb->key_high || vel < tb->vel_low || vel > tb->vel_high)
            continue;
        const uint8_t *p = tb->prog;
        int k = clampi(key + tb->transpose, 0, 127);
        float level = mm_cur.combi ? (float)tb->level * (1.0f / 99.0f) : 1.0f;    /* estimate: linear */
        for (int i = 0; i < MM_MAX_VOICES; i++) {       /* the same key again, or mono: let the old notes go */
            struct voice *v = &voices[i];
            if (v->tb != tb) continue;
            if (p[M_ASSIGN] & 1) v->fading = 1;
            else if (v->key == k) voice_release(v);
        }
        if (p[M_MODE] == 2) { play_drum(tb, k, vel, level); continue; }
        play_osc(tb, 0, k, vel, level);
        if (p[M_MODE] == 1) play_osc(tb, 1, k, vel, level);
    }
}

static void note_off(int ch, int key)
{
    for (int i = 0; i < MM_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->tb || !v->down || v->hold || !listens(v->tb, ch)) continue;
        if (v->key != clampi(key + v->tb->transpose, 0, 127)) continue;
        v->down = 0;
        if (sustain_down) v->held = 1;
        else voice_release(v);
    }
}

/* ---------- MIDI ---------- */

static void sustain(int down)
{
    sustain_down = down;
    if (!down)
        for (int i = 0; i < MM_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
}

static float level_curve(int v) { float x = (float)v * (1.0f / 127.0f); return x * x; }

static struct va_nrpn nrpn;

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&mm_value[P_FX], cc, &value);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { mm_set(P_FX + fx, value); return; }
    float x = (float)value * (1.0f / 127.0f);
    switch (cc) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 1: wheel = x; return;                          /* joystick +Y */
    case 2: cc2 = x; return;                            /* joystick -Y */
    case 7: ch_volume = level_curve(value); return;
    case 11: expression = level_curve(value); return;
    case 64: sustain(value >= 64); return;
    case 120: all_off(1); return;
    case 121: wheel = cc2 = pressure = bend = 0.0f; expression = 1.0f; sustain(0); return;
    case 123: all_off(0); return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (mm_params[p].cc == cc && cc) mm_set(p, va_param_scale(&mm_params[p], value));
    }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;        /* system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    int ch = st & 0x0F;
    if (mm_channel && mm_cur.type != 4 && ch != mm_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(ch, last_note, m[2] & 127); break; }
        note_off(ch, m[1] & 127);
        break;
    case 0x80: note_off(ch, m[1] & 127); break;
    case 0xB0: control(m[1] & 127, m[2] & 127); break;
    case 0xC0:          /* CC0 = bank file, CC32 = 0 programs, 1 combinations; CC0 100..109 our user banks */
        if (bank_msb >= VA_USER_BANK_CC) { va_patch_program(bank_msb, m[1] & 127); va_service_wake = 1; break; }
        mm_user = 0;
        mm_request_program(bank_msb, bank_lsb != 0, m[1] & 127);
        va_service_wake = 1;
        break;
    case 0xD0: pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

/* MG waveforms: 0 triangle, 1 saw up, 2 saw down, 3 square */
static float mg_wave(int form, float p)
{
    switch (form & 15) {
    case 1: return 2.0f * p - 1.0f;
    case 2: return 1.0f - 2.0f * p;
    case 3: return p < 0.5f ? 1.0f : -1.0f;
    default: return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
    }
}

/* the wave, -1..1; *fade: 0 while the delay lasts, then rising to 1 (it scales the MG intensity only) */
static float mg_step(int form, float hz, float *phase, int *wait, float *fade, float step)
{
    if (*wait > 0) (*wait)--;
    else *fade = clampf(*fade + step, 0.0f, 1.0f);
    float v = mg_wave(form, *phase);
    *phase += hz * (1.0f / BLOCK_RATE);
    if (*phase >= 1.0f) *phase -= (float)(int)*phase;
    return v;
}

/* one block of samples at step inc; returns the frames produced */
static int fetch(struct voice *v, float inc, float *x)
{
    const int16_t *a = mm_rom.pcm;
    const struct mm_sample *s = v->s;
    uint32_t pos = v->pos, ls = s->loop, le = s->end, len = le - ls;
    int looping = s->looped && len > 0, i;
    float frac = v->frac;
    for (i = 0; i < N; i++) {
        if (pos >= le && !looping) break;
        uint32_t next = pos + 1;
        float b;
        if (next >= le) b = looping ? (float)a[ls] : 0.0f;
        else b = (float)a[next];
        float s0 = (float)a[pos];
        x[i] = (s0 + frac * (b - s0)) * (1.0f / 32768.0f);
        frac += inc;
        int k = (int)frac;
        frac -= (float)k;
        pos += (uint32_t)k;
        if (looping) while (pos >= le) pos -= len;
    }
    v->pos = pos;
    v->frac = frac;
    return i;
}

/* the VDF: four one-pole low passes, y += (1 - p)(x - y), the pole moving to the cutoff sum's in a block */
static void filter(struct voice *v, float *x, float units)
{
    int k = (int)(units * 0.125f);
    k = k > 1023 ? 1023 : k;
    float p = vdf_pole[k] + (vdf_pole[k + 1] - vdf_pole[k]) * clampf(units * 0.125f - (float)k, 0.0f, 1.0f);
    float a = v->pole < 0.0f ? p : v->pole, da = (p - a) * (1.0f / N);
    float y0 = v->lp[0], y1 = v->lp[1], y2 = v->lp[2], y3 = v->lp[3];
    for (int i = 0; i < N; i++) {
        a += da;
        float g = 1.0f - a;
        y0 += g * (x[i] - y0);
        y1 += g * (y0 - y1);
        y2 += g * (y1 - y2);
        y3 += g * (y2 - y3);
        x[i] = y3;
    }
    v->lp[0] = y0; v->lp[1] = y1; v->lp[2] = y2; v->lp[3] = y3;
    v->pole = p;
}

/* the plugin's scale of the aftertouch / joystick amounts that reach an MG: 0..99 -> 0..127 */
static inline float mg_amount(int a) { return a > 98 ? 127.0f : (float)((a * 128 + 49) / 99); }
/* an MG's frequency index with the joystick's amount (plugin: freq + (js * amount) >> 3; 0 stops the MG) */
static inline int mg_freq(int f, int amount, float js) { return clampi(f + (((int)(js * 127.0f) * amount) >> 3), 0, 99); }

struct blockp { float cents, cutoff, reverb, chorus; };

static void render_voice(struct voice *v, const struct blockp *P, float out[4][N])
{
    const uint8_t *p = v->tb->prog;
    if (!v->started) {
        if (v->fading) { v->tb = 0; return; }
        if (--v->delay > 0) return;
        v->started = 1;
        env_stage(&v->pitch, 0);
        env_stage(&v->vdf, 0);
        env_stage(&v->vda, 0);
    }
    float pe = env_step(&v->pitch), fe = env_step(&v->vdf), ae = env_step(&v->vda);

    /* MGs as in the plugin: the depth (+-8192) is the joystick's and the aftertouch's part,
     * 42112 * (js(0..127) * amount + pressure(0..127) * amount) >> 16 with the amounts scaled to 0..127, plus
     * the intensity's table value (the M1 OS's) times the delay's fade-in; a frequency index of 0 stops the MG */
    int pf = mg_freq(p[M_PMG_FREQ], p[M_JS_PMG_FREQ], wheel), ff = mg_freq(p[M_FMG_FREQ], p[M_JS_FMG_FREQ], cc2);
    float pmg = mg_step(p[M_PMG_FORM], mg_hz(pf), &v->mgp_phase, &v->mgp_wait, &v->mgp_fade, v->mgp_step);
    float fmg = mg_step(p[M_FMG_FORM], mg_hz(ff), &v->mgf_phase, &v->mgf_wait, &v->mgf_fade, v->mgf_step);
    float pmg_depth = clampf((wheel * mg_amount(p[M_JS_PMG]) + pressure * mg_amount(p[M_AT_PMG])) *
                             (42112.0f * 127.0f / 65536.0f) +
                             v->mgp_fade * (float)mm_rom.pmg_depth[p[M_PMG_INT] > 99 ? 99 : p[M_PMG_INT]], 0.0f, CUT_MAX);
    float fmg_depth = clampf((cc2 * mg_amount(p[M_JS_FMG]) + pressure * mg_amount(p[M_AT_FMG])) *
                             (42112.0f * 127.0f / 65536.0f) +
                             v->mgf_fade * (float)mm_rom.fmg_depth[p[M_FMG_INT] > 99 ? 99 : p[M_FMG_INT]], 0.0f, CUT_MAX);

    float cents = P->cents + pe * v->pitch_scale + s8(p[M_JS_PITCH]) * 100.0f * bend +
                  s8(p[M_AT_PITCH]) * 100.0f * pressure;
    if (v->mg_pitch && pf) cents += pmg * PMG_CENTS * pmg_depth;
    float inc = clampf(v->ratio * fexp2(cents * (1.0f / 1200.0f)), 0.0f, MAX_INC);

    static float x[N];
    int n = fetch(v, inc, x);
    for (int i = n; i < N; i++) x[i] = 0.0f;

    /* the VDF's sum: aftertouch and joystick 21056 * (pressure(0..127) * amount + 128 * bend * sweep) >> 16 */
    float units = v->cut + P->cutoff * CUT_STEP + fe * v->egint +
                  (pressure * 127.0f * s8(p[M_AT_CUTOFF]) + bend * 128.0f * s8(p[M_JS_SWEEP])) * (21056.0f / 65536.0f);
    if (v->mg_filter && ff) units += fmg * fmg_depth;
    filter(v, x, clampf(units, 0.0f, CUT_MAX));

    float au = clampf(v->amp_units + (float)s8(p[M_AT_AMP]) * pressure * (42112.0f * 127.0f / 65536.0f / AMP_UNIT),
                         0.0f, AMP_MAX);
    float level = v->gain * au * (1.0f / 99.0f) * ae * (1.0f / 99.0f) * ch_volume * expression;
    int dead = n < N || (v->vda.stage == 3 && (!v->vda.left || v->vda.level < 0.01f)) ||
               (v->vda.stage == 2 && !v->vda.left && v->vda.level < 0.01f);
    if (v->fading) level = 0.0f, dead = 1;
    float pan = v->pan;
    float target[4] = {
        level * (1.0f - pan * pan), level * (1.0f - (1.0f - pan) * (1.0f - pan)),
        level * P->reverb, level * P->chorus,
    };
    if (v->vda.stage == 0 && v->vda.idx[0] == 0 && v->amp[0] == 0.0f && v->amp[1] == 0.0f)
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
    if (dead) v->tb = 0;
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > mm_cpu) mm_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        mm_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void panel_requests(void)
{
    if (mm_panic) {
        mm_panic = 0; preview_note = -1; all_off(1); bend = wheel = cc2 = pressure = 0.0f;
        voice_limit = voice_setting; mm_ticks_peak = 0;
    }
    if (mm_voices != voice_setting) voice_setting = voice_limit = clampi(mm_voices, MM_MIN_VOICES, MM_MAX_VOICES);
    int ch = mm_channel ? mm_channel - 1 : 0;
    if (mm_preview && preview_note < 0) { preview_note = last_note; note_on(ch, preview_note, PREVIEW_VEL); }
    else if (!mm_preview && preview_note >= 0) { note_off(ch, preview_note); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    mm_blocks++;
    drop_stale();
    panel_requests();

    struct blockp P;
    P.cents = (float)(((int)mm_value[P_TRANSPOSE] - 24) * 100 + (int)mm_value[P_TUNE] - 64);
    P.cutoff = (float)((int)mm_value[P_CUTOFF] - 64) * 0.5f;
    P.reverb = mm_value[P_RVTYPE] >= 2 ? (float)mm_value[P_RVSEND] * (1.0f / 64.0f) : 0.0f;  /* 64 = as the sound */
    P.chorus = mm_value[P_CHTYPE] >= 2 ? (float)mm_value[P_CHSEND] * (1.0f / 64.0f) : 0.0f;

    static float mix[4][N];
    int i, c, active = 0;
    for (c = 0; c < 4; c++) for (i = 0; i < N; i++) mix[c][i] = 0.0f;
    if (mm_ready)
        for (i = 0; i < MM_MAX_VOICES; i++)
            if (voices[i].tb) { render_voice(&voices[i], &P, mix); active++; }
    mm_active = (uint8_t)active;

    float vol = (float)mm_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    int out = mm_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        for (c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = sat(mix[0][i] * gain) * OUT_SCALE;
        bus[i][out + 1] = sat(mix[1][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_REVERB] = sat(mix[2][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_CHORUS] = sat(mix[3][i] * gain) * OUT_SCALE;
    }

    uint32_t t = va_ticks_since(t0);
    mm_ticks = t;
    if (t > mm_ticks_peak) mm_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > MM_MIN_VOICES) {
        mm_overloads++;
        if (voice_limit > active) voice_limit = active > MM_MIN_VOICES ? active : MM_MIN_VOICES;
        if (voice_limit > MM_MIN_VOICES) voice_limit--;
        steal();
    }
    mm_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < MM_MAX_VOICES; i++) voices[i].tb = 0;
    mm_params_init();
    mm_panel_init();
    mm_patches_init();
}

/* installs the CHLD-task hook (va_service); the LCD is drawn by the panel code */
int instrument_status(char *line) { (void)line; return 0; }
