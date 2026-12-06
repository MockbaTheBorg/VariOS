/* Mod-WS voice engine: Korg Wavestation performances of up to 8 parts, each a patch of 1, 2 or 4 oscillators
 * (A; A and C; A B C D) mixed by the vector: the patch's mix envelope, the joystick (CC16 / 17) and two mix
 * modulations. Every sounding oscillator of a note is one voice: a ROM wave or a wave sequence (two players that
 * crossfade from step to step) -> low pass -> amp envelope -> pan and effect sends. Envelopes, LFOs, the vector and
 * the filter are updated once per 32-frame block; levels are ramped in between. The effects are the VariOS's own
 * (menu.c maps the Wavestation types onto them).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument: every bus
 * slot is overwritten and all channel messages are consumed.
 *
 * No Wavestation was available to measure: every curve below marked "estimate" is a guess at the unit's behaviour
 * from its parameter ranges and the Reference Guide. README "Estimates" lists them. */
#include "varios.h"
#include "modws.h"
#include "fx.h"
#include "patch.h"
#include "tempo.h"

#define N            VA_BLOCK_FRAMES
#define BLOCK_RATE   (VA_SAMPLE_RATE / N)
#define OUT_SCALE    1073741824.0f       /* 2^30: soft clip keeps peaks at -6 dBFS */
#define GAIN         0.4f                /* voice sum -> clipper */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define PREVIEW_VEL  100
#define MAX_INC      8.0f                /* sample step limit */
#define MAX_CHAIN    255                 /* steps of one wave sequence a voice follows */

/* ---------- from Korg's plugin (WAVESTATION.dll, 2026-12-04; README "From the plugin") ---------- */
/* its engine runs at 31.25 kHz; envelopes and the pitch ramp step every 434 samples, LFOs every 1302 */
#define EG_TPB       ((float)N / (float)VA_SAMPLE_RATE / (434.0f / 31250.0f))     /* envelope ticks a block */
#define LFO_TICK_S   (1302.0f / 31250.0f)
#define LFO_TPB      ((float)N / (float)VA_SAMPLE_RATE / LFO_TICK_S)
#define PITCH_MOD_CENTS (127.0f * 127.0f / 8.0f / 128.0f * 100.0f)   /* (source x amount) >> 3, 128 a semitone */
#define PEG_CENTS    (63.0f / 4.0f / 128.0f * 100.0f)                /* pitch ramp: amount x 63 >> 2 */
/* Wave sequence durations / crossfades and mix envelope counts are ticks of the tempo clock, 24 a beat. Its own
 * tempo is the plugin's fixed clock (2500 ticks a minute: 104.17 BPM, 24 ms a tick); the framework's tempo setting
 * or incoming MIDI clock replaces it (tempo.h), as the plugin follows the host's tempo with Wave Sequence Sync on. */
#define WS_BPM       (2500.0f / 24.0f)
#define SEQ_GATE     500                 /* duration: until the key is let go */

#define DEF_BEND     2                   /* pitch bend range "global" (-1) */

/* mod sources (Wavestation numbering) */
enum { M_KEY, M_KEY_C, M_VEL, M_VEL_EXP, M_LFO1, M_LFO2, M_ENV1, M_AT, M_AT_MW, M_MW, M_MIDI1, M_MIDI2, M_PEDAL, M_N };

/* stages 0..2 run after the note starts (the level of the last one is the sustain), 3 is the release */
struct env { int stage; float level, from, diff, p, rate, lv[5], tk[4]; };

struct lfo { float phase, fade, fade_step, held; int wait; uint8_t shape; };

struct player { const struct ws_sample *s; const int16_t *pcm; uint32_t pos; float frac, ratio, level; };

struct mixenv { int seg, loops, back; float left, x, y, dx, dy; };   /* left: ticks; dx, dy: a tick */

struct voice {
    const struct ws_part *pt;           /* 0 = free */
    const uint8_t *o;                   /* oscillator block of the patch */
    uint8_t osc, key, note, vel, down, held, released, fading, started, nwaves;
    int delay;                          /* blocks until the oscillator starts */
    float pitch;                        /* in cents, of the note with key scaling, tuning, part transpose */
    /* the source */
    const uint8_t *seq;                 /* wave sequence bank, or 0: a ROM wave */
    uint8_t card;                       /* the oscillator's card (0 the ROM): its waves, its sequence's 0xC0 steps */
    uint16_t chain[MAX_CHAIN];
    int nchain, sp, sdir, sloops, ls, le, bf;
    float sleft;                        /* ticks left of the step; < 0: plays on (gated or the last) */
    struct player pl[2];
    int cur;
    float xf, xf_step;                  /* crossfade 0..1, its step a tick */
    /* modulation */
    struct env aeg, eg1;
    float eg1_amount, peg, peg_p, peg_step;
    struct lfo lfo[2];
    struct mixenv mix;
    float src[M_N];
    float flt[4];                       /* four one-pole low passes */
    float gain, pan;
    float amp[4];
    uint32_t age;
};

static struct voice voices[WS_MAX_VOICES];
static uint32_t age;
static int voice_limit = WS_DEF_VOICES, voice_setting = WS_DEF_VOICES;
static float bend, wheel, pressure, midi1, midi2, pedal, expression = 1.0f, ch_volume = 1.0f;
static int sustain_down, bank_msb, bank_lsb;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks;
static uint32_t rnd = 22222;
volatile uint32_t ws_cpu, ws_blocks;
volatile uint8_t ws_voice_limit = WS_DEF_VOICES, ws_active;
uint32_t ws_ticks, ws_ticks_peak, ws_overloads;
/* the vector of the last note started (for the panel and the PC program): 0..254, 127 = centre */
volatile uint8_t ws_vec_shown_x = 127, ws_vec_shown_y = 127;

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
static inline int be16(const uint8_t *p) { return p[0] << 8 | p[1]; }
static float frand(void) { rnd = rnd * 1664525u + 1013904223u; return (float)(rnd >> 8) * (2.0f / 16777216.0f) - 1.0f; }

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

/* the plugin's fall curve (0..1 as p goes 0..1: fast first, then slower), shared with the pitch ramp */
static float fall_curve(float p)
{
    float x = clampf(p, 0.0f, 1.0f) * 255.0f;
    int i = (int)x;
    if (i >= 255) return 1.0f;
    return ws_rom.fall[i] + (ws_rom.fall[i + 1] - ws_rom.fall[i]) * (x - (float)i);
}

static float eg_ticks(int t) { return ws_rom.eg_ticks[clampi(t, 0, 99)]; }

/* velocity sensitivity s (-127..127) as a factor 0..1: positive = soft notes get less, negative = hard notes */
static float vel_factor(float s, int vel)
{
    float x = (float)vel * (1.0f / 127.0f);
    s *= 1.0f / 127.0f;
    return clampf(s >= 0.0f ? 1.0f - s * (1.0f - x) : 1.0f + s * x, 0.0f, 1.0f);
}

/* ---------- envelopes ---------- */

static void env_go(struct env *e, int s)
{
    e->stage = s;
    e->p = 0.0f;
    if (s == 3 || s >= 5) { e->rate = 0.0f; return; }
    float tk = e->tk[s == 4 ? 3 : s];
    e->from = e->level;
    e->diff = (s == 4 ? e->lv[4] : e->lv[s + 1]) - e->level;
    e->rate = EG_TPB / (tk < 1.0f ? 1.0f : tk);
}

/* the note starts: an attack time of 0 starts at level 1, in the decay */
static void env_begin(struct env *e)
{
    if (e->tk[0] <= 0.0f) { e->level = e->lv[1]; env_go(e, 1); }
    else { e->level = e->lv[0]; env_go(e, 0); }
}

/* a block: stages 0-2 to levels 1-3, 3 the sustain, 4 the release, 5 done. A rise is linear, a fall follows
 * the curve (the plugin: the phase gains 1 / ticks a tick) */
static float env_step(struct env *e)
{
    if (e->stage == 3 || e->stage >= 5) return e->level;
    e->p += e->rate;
    if (e->p >= 1.0f) {
        e->level = e->from + e->diff;
        env_go(e, e->stage == 2 ? 3 : e->stage == 4 ? 5 : e->stage + 1);
        return e->level;
    }
    e->level = e->from + e->diff * (e->diff < 0.0f ? fall_curve(e->p) : e->p);
    return e->level;
}

/* the Wavestation's envelopes: level 0 at the start, times 1..3 to levels 1..3 (3 the sustain), time 4 to the
 * release level (0 for the amp envelope). Velocity takes (velocity x amount) / 128 off time 1, the key
 * ((2 key - 128) x amount) / 128 off times 2 and 4 (the plugin), within 0..99. */
static void env_setup(struct env *e, const uint8_t *rate, const uint8_t *level, int nlevels, int vel_att, int key_time,
                      int key, int vel)
{
    int kt = -((2 * key - 128) * key_time) >> 7;
    for (int s = 0; s < 4; s++) {
        int t = rate[s] + (s == 0 ? -(vel * vel_att) >> 7 : s == 2 ? 0 : kt);
        t = clampi(t, 0, 99);
        e->tk[s] = s == 0 && t == 0 ? 0.0f : eg_ticks(t);
    }
    for (int i = 0; i < 5; i++) e->lv[i] = i < nlevels ? (float)level[i] : 0.0f;
    e->level = e->lv[0];
    e->stage = 0;
    e->rate = 0.0f;
}

/* ---------- LFOs ---------- */

/* LFO rate r (0..99, fractions between): the phase (16 bits) gains rate[r] a tick of 1302 samples at 31.25 kHz */
static float lfo_hz(float r)
{
    r = clampf(r, 0.0f, 99.0f);
    int i = (int)r;
    float t = i >= 99 ? (float)ws_rom.lfo_rate[99]
                      : (float)ws_rom.lfo_rate[i] + (float)(ws_rom.lfo_rate[i + 1] - ws_rom.lfo_rate[i]) * (r - (float)i);
    return t * (1.0f / 65536.0f / LFO_TICK_S);
}

static void lfo_start(struct lfo *l, const uint8_t *q)
{
    /* q: rate, amount, delay, fade, shape, ... */
    l->shape = q[4];
    if (q[4] & 0x80) l->phase = 0.0f;                   /* key sync */
    else {                                              /* free running: the same phase for every note */
        float x = (float)(ws_blocks & 0xFFFFFu) * lfo_hz((float)q[0]) * (1.0f / BLOCK_RATE);
        l->phase = x - (float)(int)x;
    }
    /* delay and fade in LFO ticks (the plugin's table); the fade raises the amount, not its modulation */
    l->wait = q[2] ? (int)((float)ws_rom.lfo_ticks[q[2] > 99 ? 99 : q[2]] / LFO_TPB) : 0;
    l->fade = q[3] ? 0.0f : 1.0f;
    l->fade_step = q[3] ? LFO_TPB / (float)ws_rom.lfo_ticks[q[3] > 99 ? 99 : q[3]] : 1.0f;
    l->held = frand();
}

/* shapes: 0 triangle, 1 square, 2 saw (down), 3 ramp (up), 4 random; -1..1 */
static float lfo_step(struct lfo *l, float hz)
{
    if (l->wait > 0) { l->wait--; return 0.0f; }
    l->fade = clampf(l->fade + l->fade_step, 0.0f, 1.0f);
    float p = l->phase, v;
    switch (l->shape & 0x7F) {
    case 1: v = p < 0.5f ? 1.0f : -1.0f; break;
    case 2: v = 1.0f - 2.0f * p; break;
    case 3: v = 2.0f * p - 1.0f; break;
    case 4: v = l->held; break;
    default: v = p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
    }
    l->phase += hz * (1.0f / BLOCK_RATE);
    if (l->phase >= 1.0f) { l->phase -= (float)(int)l->phase; l->held = frand(); }
    return v;
}

/* ---------- sources ---------- */

static float src(const struct voice *v, int s) { return s >= 0 && s < M_N ? v->src[s] : 0.0f; }

/* a modulation: source s (record byte) times amount a (-127..127) / 127 */
static float mod(const struct voice *v, uint8_t s, uint8_t a) { return a ? src(v, s & 0x7F) * s8(a) * (1.0f / 127.0f) : 0.0f; }

/* ---------- the vector ---------- */

static int mix_count(const uint8_t *p, int k) { return be16(p + PA_MIX_COUNT + 2 * k); }
/* counts: 0 to 1, 1 to 2, 2 to 3, back 3 to 2, back 2 to 1, back 1 to 0, 3 to 4 (the release) */
enum { MC_1, MC_2, MC_3, MC_3B, MC_2B, MC_1B, MC_4 };

static float tpb;                       /* tempo clock ticks this block */
static int mix_ticks(int count) { return count; }       /* the counts are ticks */

static void mix_point(const uint8_t *p, int k, float *x, float *y)
{
    *x = (float)p[PA_MIX_X + k] * (1.0f / 127.0f) - 1.0f;
    *y = (float)p[PA_MIX_Y + k] * (1.0f / 127.0f) - 1.0f;
}

/* move to point `to` in `ticks` */
static void mix_go(struct mixenv *m, const uint8_t *p, int to, int ticks)
{
    float x, y;
    mix_point(p, to, &x, &y);
    m->seg = to;
    if (ticks <= 0) { m->x = x; m->y = y; m->left = 0.0f; m->dx = m->dy = 0.0f; return; }
    m->left = (float)ticks;
    m->dx = (x - m->x) / (float)ticks;
    m->dy = (y - m->y) / (float)ticks;
}

static void mix_start(struct mixenv *m, const uint8_t *p)
{
    mix_point(p, 0, &m->x, &m->y);
    m->back = 0;
    m->loops = p[PA_MIX_LOOP] && p[PA_MIX_REPEATS] ? (p[PA_MIX_REPEATS] >= 127 ? -1 : p[PA_MIX_REPEATS]) : 0;
    mix_go(m, p, 1, mix_ticks(mix_count(p, MC_1)));
}

/* loop modes: 1-3 from point 0 / 1 / 2 to 3, 4-6 back and forth between them */
static void mix_step(struct mixenv *m, const uint8_t *p, int released)
{
    if (released && m->seg != 4) { mix_go(m, p, 4, mix_ticks(mix_count(p, MC_4))); m->back = 0; }
    if (m->left > 0.0f) {
        float t = m->left < tpb ? m->left : tpb;
        m->x += m->dx * t; m->y += m->dy * t; m->left -= t;
        return;
    }
    if (m->seg == 4) return;
    int mode = p[PA_MIX_LOOP], from = mode ? (mode - 1) % 3 : 0;
    if (!m->back) {
        if (m->seg < 3) { mix_go(m, p, m->seg + 1, mix_ticks(mix_count(p, MC_1 + m->seg))); return; }
        if (!mode || !m->loops) return;                 /* at the sustain point */
        if (m->loops > 0) m->loops--;
        if (mode >= 4) { m->back = 1; mix_go(m, p, 2, mix_ticks(mix_count(p, MC_3B))); }
        else {
            float x, y;
            mix_point(p, from, &x, &y);
            m->x = x; m->y = y;
            mix_go(m, p, from + 1, mix_ticks(mix_count(p, MC_1 + from)));
        }
        return;
    }
    if (m->seg > from) { mix_go(m, p, m->seg - 1, mix_ticks(mix_count(p, MC_3B + (3 - m->seg)))); return; }
    m->back = 0;
    mix_go(m, p, m->seg + 1, mix_ticks(mix_count(p, MC_1 + m->seg)));
}

/* the oscillator's share of the vector mix */
static float mix_gain(struct voice *v)
{
    const uint8_t *p = v->pt->patch;
    float x = v->mix.x + (float)((int)ws_value[P_VEC_X] - 64) * (1.0f / 63.0f)
              + mod(v, p[PA_S1_AC], p[PA_S1_AC_AMT]) + mod(v, p[PA_S2_AC], p[PA_S2_AC_AMT]);
    float y = v->mix.y + (float)((int)ws_value[P_VEC_Y] - 64) * (1.0f / 63.0f)
              + mod(v, p[PA_S1_BD], p[PA_S1_BD_AMT]) + mod(v, p[PA_S2_BD], p[PA_S2_BD_AMT]);
    if (v->nwaves == 1) return 1.0f;
    if (v->nwaves == 2) {                               /* A and C on the AC axis */
        float c = clampf((1.0f + x) * 0.5f, 0.0f, 1.0f);
        return v->osc ? c : 1.0f - c;
    }
    float u = clampf((1.0f + x + y) * 0.5f, 0.0f, 1.0f), w = clampf((1.0f + x - y) * 0.5f, 0.0f, 1.0f);
    switch (v->osc) {
    case 0: return (1.0f - u) * (1.0f - w);
    case 1: return u * (1.0f - w);
    case 2: return u * w;
    default: return (1.0f - u) * w;
    }
}

/* ---------- waves ---------- */

/* a player on wave `wave` (patch wave number - 32) of set `card` (0 the ROM, 1-6 a card; past the card's last wave
   the last, as the plugin) for pitch `cents` (of the note, without modulation) */
static void player_start(struct player *pl, int card, int wave, float cents, float level)
{
    const struct ws_set *set = &ws_rom.set[card];
    pl->level = level;
    pl->s = 0;
    if (wave < 0 || !set->nwaves) return;
    if (wave >= set->nwaves) {
        if (!card) return;
        wave = set->nwaves - 1;
    }
    const struct ws_wave *w = &set->wave[wave];
    int note = clampi((int)(cents * 0.01f + 0.5f), 0, 127), k = 0;
    while (k < w->nzones - 1 && note > set->zone[w->first + k].top) k++;
    const struct ws_zone *z = &set->zone[w->first + k];
    pl->s = &set->sample[z->sample];
    pl->pcm = set->pcm;
    pl->pos = pl->s->start;
    pl->frac = 0.0f;
    if (z->fixed) cents = 0.0f;             /* a drum that does not follow the key */
    pl->ratio = (float)ws_rom.rate * (1.0f / VA_SAMPLE_RATE) * fexp2((cents - (float)z->pitch) * (1.0f / 1200.0f));
}

/* ---------- wave sequences ---------- */

static const uint8_t *step_rec(const struct voice *v, int pos) { return v->seq + WS_STEP_AT + 16 * v->chain[pos]; }

/* the step's wave: its number (10 bits) counts on from 32 (the wave sequences below), coarse 48 and up is the EX
   bank; a high byte with bit 6 set (0xC0) plays the card's wave (the plugin's cards) */
static void step_wave(const struct voice *v, const uint8_t *st, int *card, int *wave, float *cents)
{
    int c = (int8_t)st[ST_COARSE];
    int w = ((st[ST_WAVE_HI] & 3) << 8 | st[ST_WAVE]) - 32;
    *card = st[ST_WAVE_HI] & 0x40 ? v->card : 0;
    if (c >= 48 && !*card) { c -= 72; w += 365; }
    *wave = w;
    *cents = (float)c * 100.0f + s8(st[ST_FINE]);
}

static void seq_enter(struct voice *v, int pos, int fade)
{
    const uint8_t *st = step_rec(v, pos);
    int card, wave;
    float cents;
    step_wave(v, st, &card, &wave, &cents);
    v->sp = pos;
    int dur = be16(st + ST_DURATION);
    v->sleft = dur >= SEQ_GATE ? -1.0f : dur > 0 ? (float)dur : 1e-6f;
    v->cur ^= fade;
    player_start(&v->pl[v->cur], card, wave, v->pitch + cents, (float)st[ST_LEVEL] * (1.0f / 99.0f));
    float xf = fade ? (float)be16(st + ST_XFADE) : 0.0f;
    if (v->sleft > 0.0f && xf > v->sleft) xf = v->sleft;
    if (xf >= 1.0f) { v->xf = 0.0f; v->xf_step = 1.0f / xf; }
    else { v->xf = 1.0f; v->xf_step = 0.0f; v->pl[v->cur ^ 1].s = 0; }
}

/* the next step: forwards, round the loop, back and forth, or stay on the last */
static void seq_next(struct voice *v)
{
    int p = v->sp;
    if (v->sdir > 0) {
        if (p == v->le && v->sloops) {
            if (v->sloops > 0) v->sloops--;
            if (v->bf) { v->sdir = -1; p = p > v->ls ? p - 1 : p; }
            else p = v->ls;
        } else if (p + 1 < v->nchain) p++;
        else { v->sleft = -1.0f; return; }              /* the last step plays on */
    } else {
        if (p <= v->ls) { v->sdir = 1; p = p < v->le ? p + 1 : p; }
        else p--;
    }
    seq_enter(v, p, 1);
}

static void seq_start(struct voice *v, int s)
{
    const uint8_t *h = v->seq + 16 * s;
    int st = be16(h + SQ_LINK), n = 0;
    while (st > 0 && st < WS_NSTEP && n < MAX_CHAIN) {
        int seen = 0;
        for (int k = 0; k < n && !seen; k++) seen = v->chain[k] == st;
        if (seen) break;
        v->chain[n++] = (uint16_t)st;
        st = be16(v->seq + WS_STEP_AT + 16 * st + ST_FLINK);
    }
    v->nchain = n;
    if (!n) { v->pl[0].s = v->pl[1].s = 0; v->sleft = -1.0f; return; }
    v->ls = clampi(h[SQ_LOOP_START], 0, n - 1);
    v->le = clampi(h[SQ_LOOP_END], 0, n - 1);
    v->bf = (h[SQ_LOOP_COUNT] & 0x80) != 0;
    int count = h[SQ_LOOP_COUNT] & 0x7F;
    v->sloops = v->le > v->ls && count ? (count >= 127 ? -1 : count) : 0;
    v->sdir = 1;
    int start = h[SQ_START_STEP];
    /* start step modulation: the source moves the start over the steps */
    float m = mod(v, h[SQ_MOD_SRC] & 0x7F, h[SQ_MOD_AMT]);
    start += (int)(m * (float)(n - 1) + (m >= 0.0f ? 0.5f : -0.5f));
    v->cur = 0;
    v->pl[1].s = 0;
    seq_enter(v, clampi(start, 0, n - 1), 0);
}

/* ---------- voices ---------- */

static void voice_release(struct voice *v)
{
    if (!v->pt || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    if (!v->started) { v->pt = 0; return; }
    env_go(&v->aeg, 4);
    env_go(&v->eg1, 4);
}

static void all_off(int cut)
{
    for (int i = 0; i < WS_MAX_VOICES; i++) {
        if (cut) voices[i].pt = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
}

static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < WS_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->pt || v->fading) continue;
        float score = v->aeg.level * (1.0f / 99.0f) * v->gain + (v->released ? 0.0f : 4.0f);
        if (!best || score < best_score || (score == best_score && v->age < best->age)) best = v, best_score = score;
    }
    if (best) best->fading = 1;
}

static struct voice *new_voice(void)
{
    int active = 0;
    for (int i = 0; i < WS_MAX_VOICES; i++) active += voices[i].pt && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < WS_MAX_VOICES; i++) if (!voices[i].pt) return &voices[i];
    for (int i = 0; i < WS_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

/* the sources that stay as they are for the note, and those that change, for this block */
static void sources_note(struct voice *v)
{
    float x = (float)v->vel * (1.0f / 127.0f);
    v->src[M_KEY] = (float)v->key * (1.0f / 127.0f);
    v->src[M_KEY_C] = (float)(v->key - 60) * (1.0f / 64.0f);
    v->src[M_VEL] = x;
    v->src[M_VEL_EXP] = x * x;
}

static void sources_block(struct voice *v)
{
    v->src[M_AT] = pressure;
    v->src[M_AT_MW] = clampf(pressure + wheel, 0.0f, 1.0f);
    v->src[M_MW] = wheel;
    v->src[M_MIDI1] = midi1;
    v->src[M_MIDI2] = midi2;
    v->src[M_PEDAL] = pedal;
}

/* the bus routing of a part (output 0-100 pans A..B, 101 C, 102 D, 103 C+D) or of the oscillator (104): A left,
 * B right, C and D between (estimate: the SR's C / D outputs go to the main outputs here) */
static float pan_of(const struct ws_part *pt, const uint8_t *o)
{
    if (pt->output <= 100) return (float)pt->output * 0.01f;
    if (pt->output == 101) return 0.25f;
    if (pt->output == 102) return 0.75f;
    if (pt->output == 103) return 0.5f;
    static const float at[4] = { 0.0f, 1.0f, 0.25f, 0.75f };
    float sum = 0.0f;
    int n = 0;
    for (int b = 0; b < 4; b++) if (o[O_OUTPUT] >> b & 1) { sum += at[b]; n++; }
    return n ? sum / (float)n : 0.5f;
}

static void start(const struct ws_part *pt, int osc, int key, int note, int vel, int delay)
{
    const uint8_t *p = pt->patch;
    const uint8_t *o = p + PA_OSC + osc * O_SIZE;
    int wave = be16(o + O_WAVE) + (int8_t)o[O_WAVE_EXP];
    if (wave >= 32 && (!ws_rom.set[pt->card[osc]].nwaves || (!pt->card[osc] && wave - 32 >= ws_rom.set[0].nwaves))) return;
    if (wave < 32 && !pt->seq[osc]) return;
    struct voice *v = new_voice();
    v->pt = pt;
    v->o = o;
    v->osc = (uint8_t)osc;
    v->nwaves = (uint8_t)(1 << clampi(p[PA_NWAVES], 0, 2));
    v->key = (uint8_t)key;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->down = 1;
    v->held = v->released = v->fading = v->started = 0;
    sources_note(v);
    sources_block(v);
    v->src[M_LFO1] = v->src[M_LFO2] = v->src[M_ENV1] = 0.0f;

    /* pitch: key scaling (slope 50 = 1.0, 0 = the same pitch on every key) about the middle C */
    float slope = s8(o[O_SCALE]) * (1.0f / 50.0f);
    v->pitch = 6000.0f + (float)(note - 60) * 100.0f * slope + s8(o[O_COARSE]) * 100.0f + s8(o[O_FINE])
               + (float)pt->detune;

    env_setup(&v->aeg, o + O_AEG_RATE, o + O_AEG_LEVEL, 4, (int8_t)o[O_VEL_AEG_R], (int8_t)o[O_KEY_AEG_R], note, vel);
    env_setup(&v->eg1, o + O_EG_RATE, o + O_EG_LEVEL, 5, (int8_t)o[O_VEL_EG_R], (int8_t)o[O_KEY_EG_R], note, vel);
    /* the knobs scale attack and release */
    float ka = fexp2((float)((int)ws_value[P_ATTACK] - 64) * (1.0f / 16.0f));
    float kr = fexp2((float)((int)ws_value[P_RELEASE] - 64) * (1.0f / 16.0f));
    v->aeg.tk[0] *= ka;
    v->aeg.tk[3] *= kr;
    v->eg1_amount = vel_factor(s8(o[O_VEL_EG_A]), vel);

    /* pitch ramp: from its amount to the pitch over its time, along the fall curve; 100 = held, 0 = none */
    v->peg = s8(o[O_PEG_AMT]) * PEG_CENTS * vel_factor(s8(o[O_VEL_PEG_A]), vel);
    v->peg_p = 0.0f;
    v->peg_step = o[O_PEG_RATE] >= 100 ? 0.0f : o[O_PEG_RATE] == 0 ? 1.0f : EG_TPB / eg_ticks(o[O_PEG_RATE]);

    lfo_start(&v->lfo[0], o + O_LFO1_RATE);
    lfo_start(&v->lfo[1], o + O_LFO2_RATE);
    mix_start(&v->mix, p);

    float vx = (float)vel * (1.0f / 127.0f);
    v->gain = (float)o[O_LEVEL] * (1.0f / 99.0f) * (float)pt->level * (1.0f / 99.0f) *
              vel_factor(s8(o[O_VEL_AEG_A]), vel);
    v->pan = clampf(pan_of(pt, o) + s8(o[O_KEY_PAN]) * (1.0f / 127.0f) * (float)(note - 60) * (1.0f / 48.0f)
                    + s8(o[O_VEL_PAN]) * (1.0f / 127.0f) * (vx - 0.5f), 0.0f, 1.0f);
    for (int i = 0; i < 4; i++) v->flt[i] = 0.0f;
    for (int i = 0; i < 4; i++) v->amp[i] = 0.0f;
    v->age = ++age;

    v->card = pt->card[osc];
    if (wave < 32) { v->seq = pt->seq[osc]; seq_start(v, wave); }
    else {
        v->seq = 0;
        v->cur = 0;
        v->pl[1].s = 0;
        v->xf = 1.0f;
        v->xf_step = 0.0f;
        player_start(&v->pl[0], v->card, wave - 32, v->pitch, 1.0f);
    }
    v->delay = delay;
    if (!delay) {
        v->started = 1;
        env_begin(&v->aeg);
        env_begin(&v->eg1);
    }
    if (osc == 0) { ws_vec_shown_x = p[PA_MIX_X]; ws_vec_shown_y = p[PA_MIX_Y]; }
}

static int listens(int ch)
{
    if (!ws_channel) return 1;                          /* omni */
    return ch == ws_channel - 1;
}

/* cuts every voice when the sound has changed */
static void drop_stale(void)
{
    static uint32_t loads;
    if (!ws_ready || loads != ws_loads) {
        loads = ws_loads;
        for (int i = 0; i < WS_MAX_VOICES; i++) voices[i].pt = 0;
    }
}

static const uint8_t osc_slots[3][4] = { { 0 }, { 0, 2 }, { 0, 1, 2, 3 } };     /* A; A and C; A B C D */

static void note_on(int ch, int key, int vel)
{
    drop_stale();
    if (!ws_ready || !listens(ch)) return;
    for (int t = 0; t < ws_cur.nparts; t++) {
        const struct ws_part *pt = &ws_cur.p[t];
        if (key < pt->key_lo || key > pt->key_hi || vel < pt->vel_lo || vel > pt->vel_hi) continue;
        int k = clampi(key + pt->transpose, 0, 127);
        int mono = ((pt->mode >> 2) & 3) >= 2;
        for (int i = 0; i < WS_MAX_VOICES; i++) {       /* the same key again, or mono: let the old notes go */
            struct voice *v = &voices[i];
            if (v->pt != pt) continue;
            if (mono) v->fading = 1;
            else if (v->key == k) voice_release(v);
        }
        int nw = clampi(pt->patch[PA_NWAVES], 0, 2);
        int delay = (int)((float)pt->delay_ms * (BLOCK_RATE / 1000.0f));
        for (int o = 0; o < (1 << nw); o++) start(pt, osc_slots[nw][o], k, k, vel, delay);
    }
}

static void note_off(int ch, int key)
{
    if (!listens(ch)) return;
    for (int i = 0; i < WS_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->pt || !v->down) continue;
        if (v->key != clampi(key + v->pt->transpose, 0, 127)) continue;
        v->down = 0;
        if (sustain_down && v->pt->sustain) v->held = 1;
        else voice_release(v);
    }
}

/* ---------- MIDI ---------- */

static void sustain(int down)
{
    sustain_down = down;
    if (!down)
        for (int i = 0; i < WS_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
}

static float level_curve(int v) { float x = (float)v * (1.0f / 127.0f); return x * x; }

static struct va_nrpn nrpn;

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&ws_value[P_FX], cc, &value);          /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { ws_set(P_FX + fx, value); return; }
    float x = (float)value * (1.0f / 127.0f);
    switch (cc) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 1: wheel = x; return;
    case 4: pedal = x; return;
    case 18: midi1 = x; return;
    case 19: midi2 = x; return;
    case 7: ch_volume = level_curve(value); return;
    case 11: expression = level_curve(value); return;
    case 64: sustain(value >= 64); return;
    case 120: all_off(1); return;
    case 121: wheel = pressure = bend = midi1 = midi2 = pedal = 0.0f; expression = 1.0f; sustain(0); return;
    case 123: all_off(0); return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (ws_params[p].cc == cc && cc) ws_set(p, va_param_scale(&ws_params[p], value));
    }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;        /* system messages: leave to the firmware */
    va_midi_consume = 1;                        /* channel messages are ours: Roland stays idle */
    int ch = st & 0x0F;
    if (ws_channel && ch != ws_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(ch, last_note, m[2] & 127); break; }
        note_off(ch, m[1] & 127);
        break;
    case 0x80: note_off(ch, m[1] & 127); break;
    case 0xB0: control(m[1] & 127, m[2] & 127); break;
    case 0xC0:          /* CC0 = entry (0-10 the banks RAM1 ... ROM11, the cards there, then the files), CC32 = 0 patches, 1 performances */
        if (bank_lsb == 2) { va_patch_program(1, m[1] & 127); va_service_wake = 1; break; }      /* our user patches */
        ws_user = 0;
        ws_request_program(bank_msb, bank_lsb != 0, m[1] & 127);
        va_service_wake = 1;
        break;
    case 0xD0: pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

/* one block of samples of a player at step inc, added at gain g (ramped from g0) */
static int fetch(struct player *pl, float inc, float *x, float g0, float g1)
{
    const struct ws_sample *s = pl->s;
    if (!s) return 0;
    const int16_t *a = pl->pcm;
    uint32_t pos = pl->pos, ls = s->loop, le = s->end, len = le - ls;
    int looping = s->looped && len > 0, i;
    float frac = pl->frac, g = g0, dg = (g1 - g0) * (1.0f / N);
    for (i = 0; i < N; i++) {
        if (pos >= le && !looping) { pl->s = 0; break; }
        uint32_t next = pos + 1;
        float b;
        if (next >= le) b = looping ? (float)a[ls] : 0.0f;
        else b = (float)a[next];
        float s0 = (float)a[pos];
        g += dg;
        x[i] += (s0 + frac * (b - s0)) * (1.0f / 32768.0f) * g;
        frac += inc;
        int k = (int)frac;
        frac -= (float)k;
        pos += (uint32_t)k;
        if (looping) while (pos >= le) pos -= len;
    }
    pl->pos = pos;
    pl->frac = frac;
    return i;
}

/* the plugin's filter without the exciter: four one-pole low passes, y = a y + (1 - a) x, a = 1 - c at 31.25 kHz */
static void filter(struct voice *v, float *x, float a)
{
    float b = 1.0f - a, y0 = v->flt[0], y1 = v->flt[1], y2 = v->flt[2], y3 = v->flt[3];
    for (int i = 0; i < N; i++) {
        y0 = a * y0 + b * x[i];
        y1 = a * y1 + b * y0;
        y2 = a * y2 + b * y1;
        y3 = a * y3 + b * y2;
        x[i] = y3;
    }
    v->flt[0] = y0; v->flt[1] = y1; v->flt[2] = y2; v->flt[3] = y3;
}

struct blockp { float cents, cutoff, reverb, chorus; };

static void render_voice(struct voice *v, const struct blockp *P, float out[4][N])
{
    const uint8_t *o = v->o;
    if (!v->started) {
        if (v->fading) { v->pt = 0; return; }
        if (--v->delay > 0) return;
        v->started = 1;
        env_begin(&v->aeg);
        env_begin(&v->eg1);
    }
    sources_block(v);
    float ae = env_step(&v->aeg);
    v->src[M_ENV1] = env_step(&v->eg1) * (1.0f / 99.0f) * v->eg1_amount;
    for (int l = 0; l < 2; l++) {
        const uint8_t *q = o + O_LFO1_RATE + 9 * l;     /* rate, amount, delay, fade, shape, rate src, amt, amount src, amt */
        /* the plugin: rate + (source x amount) >> 7 within 0..99; amount (faded) + (source x amount) >> 7 */
        float hz = lfo_hz((float)q[0] + mod(v, q[5], q[6]) * 127.0f);
        float w = lfo_step(&v->lfo[l], hz);
        float depth = clampf((float)q[1] * v->lfo[l].fade * (1.0f / 127.0f) + mod(v, q[7], q[8]), -1.0f, 1.0f);
        v->src[M_LFO1 + l] = w * depth;
    }
    mix_step(&v->mix, v->pt->patch, v->released);

    /* pitch */
    int range = (int8_t)o[O_PW_RANGE];
    if (range < 0) range = DEF_BEND;
    v->peg_p = clampf(v->peg_p + v->peg_step, 0.0f, 1.0f);
    float cents = P->cents + v->peg * (1.0f - fall_curve(v->peg_p)) + bend * 100.0f * (float)range +
                  (mod(v, o[O_S1_PITCH], o[O_S1_PITCH_AMT]) + mod(v, o[O_S2_PITCH], o[O_S2_PITCH_AMT])) * PITCH_MOD_CENTS;
    float pm = fexp2(cents * (1.0f / 1200.0f));

    /* the source: one player, or two in a crossfade */
    static float x[N];
    for (int i = 0; i < N; i++) x[i] = 0.0f;
    int alive = 0;
    if (v->seq) {
        if (v->sleft > 0.0f && (v->sleft -= tpb) <= 0.0f) {
            float over = v->sleft;                      /* the next step starts that much early */
            seq_next(v);
            if (v->sleft > 0.0f) { v->sleft += over; if (v->sleft <= 0.0f) v->sleft = 1e-6f; }
        } else if (v->sleft < 0.0f && v->released && v->nchain && be16(step_rec(v, v->sp) + ST_DURATION) >= SEQ_GATE) {
            v->sleft = 1e-6f;                           /* a gated step ends with the key */
        }
        float xf0 = v->xf;
        v->xf = clampf(v->xf + v->xf_step * tpb, 0.0f, 1.0f);
        struct player *a = &v->pl[v->cur], *b = &v->pl[v->cur ^ 1];
        fetch(a, clampf(a->ratio * pm, 0.0f, MAX_INC), x, xf0 * a->level, v->xf * a->level);
        if (b->s) fetch(b, clampf(b->ratio * pm, 0.0f, MAX_INC), x, (1.0f - xf0) * b->level, (1.0f - v->xf) * b->level);
        if (v->xf >= 1.0f) b->s = 0;
        alive = 1;                                      /* a sequence lasts as long as the envelope */
    } else {
        struct player *a = &v->pl[0];
        alive = fetch(a, clampf(a->ratio * pm, 0.0f, MAX_INC), x, 1.0f, 1.0f) == N;
    }

    /* filter: c = cutoff / 99 + (2 key - 128) x key tracking / 16384 + (source x amount) / 16384, within 0..1 */
    float c = ((float)o[O_CUTOFF] + P->cutoff) * (1.0f / 99.0f)
              + (float)((2 * (int)v->note - 128) * (int8_t)o[O_KEY_FILTER]) * (1.0f / 16384.0f)
              + (mod(v, o[O_S1_FILTER], o[O_S1_FILTER_AMT]) + mod(v, o[O_S2_FILTER], o[O_S2_FILTER_AMT])) * (127.0f * 127.0f / 16384.0f);
    if (c < 0.99999f) {
        float a = c <= 1e-5f ? 1.0f : fexp2(flog2(1.0f - c) * (31250.0f / (float)VA_SAMPLE_RATE));
        filter(v, x, a);
    } else {
        for (int i = 0; i < 4; i++) v->flt[i] = x[N - 1];
    }

    /* amplitude modulation (the plugin): 127 - |amounts| + (sources x amounts) / 128, out of 127, squared */
    float am = 1.0f;
    for (int k = 0; k < 2; k++) {
        float a = s8(o[O_S1_AMP_AMT + 2 * k]) * (1.0f / 127.0f);
        if (a == 0.0f) continue;
        am += mod(v, o[O_S1_AMP + 2 * k], o[O_S1_AMP_AMT + 2 * k]) * (127.0f / 128.0f) - (a < 0.0f ? -a : a);
    }
    am = clampf(am, 0.0f, 1.0f);
    float level = v->gain * mix_gain(v) * ae * (1.0f / 99.0f) * ch_volume * expression * am * am;
    int dead = !alive || v->aeg.stage >= 5 || (v->aeg.stage >= 3 && v->aeg.level < 0.01f);
    if (v->fading) level = 0.0f, dead = 1;
    float pan = v->pan;
    float target[4] = {
        level * (1.0f - pan * pan), level * (1.0f - (1.0f - pan) * (1.0f - pan)),
        level * P->reverb, level * P->chorus,
    };
    if (v->aeg.tk[0] <= 0.0f && v->amp[0] == 0.0f && v->amp[1] == 0.0f)
        for (int c = 0; c < 4; c++) v->amp[c] = target[c];
    for (int c = 0; c < 4; c++) {
        float a = v->amp[c];
        float step = (target[c] - a) * (1.0f / N);
        if (a != 0.0f || step != 0.0f)
            for (int i = 0; i < N; i++) {
                a += step;
                out[c][i] += x[i] * a;
            }
        v->amp[c] = target[c];
    }
    if (dead) v->pt = 0;
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > ws_cpu) ws_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        ws_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void panel_requests(void)
{
    if (ws_panic) {
        ws_panic = 0; preview_note = -1; all_off(1); bend = wheel = pressure = 0.0f;
        voice_limit = voice_setting; ws_ticks_peak = 0;
    }
    if (ws_voices != voice_setting) voice_setting = voice_limit = clampi(ws_voices, WS_MIN_VOICES, WS_MAX_VOICES);
    int ch = ws_channel ? ws_channel - 1 : 0;
    if (ws_preview && preview_note < 0) { preview_note = last_note; note_on(ch, preview_note, PREVIEW_VEL); }
    else if (!ws_preview && preview_note >= 0) { note_off(ch, preview_note); preview_note = -1; }
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    ws_blocks++;
    drop_stale();
    panel_requests();

    tpb = va_tempo(WS_BPM) * (24.0f / 60.0f / BLOCK_RATE);
    struct blockp P;
    P.cents = (float)(((int)ws_value[P_TRANSPOSE] - 24) * 100 + (int)ws_value[P_TUNE] - 64);
    P.cutoff = (float)((int)ws_value[P_CUTOFF] - 64) * 0.5f;
    P.reverb = ws_value[P_RVTYPE] >= 2 ? (float)ws_value[P_RVSEND] * (1.0f / 64.0f) : 0.0f;  /* 64 = as the sound */
    P.chorus = ws_value[P_CHTYPE] >= 2 ? (float)ws_value[P_CHSEND] * (1.0f / 64.0f) : 0.0f;

    static float mix[4][N];
    int i, c, active = 0;
    for (c = 0; c < 4; c++) for (i = 0; i < N; i++) mix[c][i] = 0.0f;
    if (ws_ready)
        for (i = 0; i < WS_MAX_VOICES; i++)
            if (voices[i].pt) { render_voice(&voices[i], &P, mix); active++; }
    ws_active = (uint8_t)active;

    float vol = (float)ws_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    int out = ws_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        for (c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = sat(mix[0][i] * gain) * OUT_SCALE;
        bus[i][out + 1] = sat(mix[1][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_REVERB] = sat(mix[2][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_CHORUS] = sat(mix[3][i] * gain) * OUT_SCALE;
    }

    uint32_t t = va_ticks_since(t0);
    ws_ticks = t;
    if (t > ws_ticks_peak) ws_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > WS_MIN_VOICES) {
        ws_overloads++;
        if (voice_limit > active) voice_limit = active > WS_MIN_VOICES ? active : WS_MIN_VOICES;
        if (voice_limit > WS_MIN_VOICES) voice_limit--;
        steal();
    }
    ws_voice_limit = (uint8_t)voice_limit;
}

/* the menu's "Sound" tempo, x 10 */
static int own_tempo10(void) { return (int)(WS_BPM * 10.0f + 0.5f); }

void instrument_init(void)
{
    va_tempo_use(own_tempo10);
    for (int i = 0; i < WS_MAX_VOICES; i++) voices[i].pt = 0;
    ws_params_init();
    ws_panel_init();
    ws_patches_init();
}

/* installs the CHLD-task hook (va_service); the LCD is drawn by the panel code */
int instrument_status(char *line) { (void)line; return 0; }
