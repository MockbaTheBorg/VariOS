/* Mod-VS voice engine: a V-Synth patch per note. A voice is two oscillators (analog, or PCM with VariPhrase), the
 * modulator (MIX, RING, FM, ENV RING, OSC SYNC), two COSM processors in the patch's structure (TYPE1: OSC -> MOD
 * -> COSM1 -> COSM2; TYPE2: OSC1 -> COSM1 -> MOD with OSC2 -> COSM2; TYPE3: OSC1 -> COSM1 and OSC2 -> COSM2 into
 * MOD), then the TVA. Each voice has the patch's 13 envelopes and 5 LFOs (OSC1, OSC2, COSM1, COSM2, TVA) and its 8
 * matrix controls. Zones (key ranges) pick their own set of these. Envelopes, LFOs and the matrix run once per
 * 32-frame block; levels are ramped in between. The arpeggiator, portamento and mono / legato follow the patch.
 * The effects are the VariOS's own: the V-Synth's MFX, chorus and reverb are the same sets (menu.c).
 *
 * Render and MIDI code (float; interrupts masked, never calls the firmware). Independent instrument: every bus slot
 * is overwritten and all channel messages are consumed.
 *
 * No V-Synth was measured: curves marked "estimate" are guesses from the parameter ranges and the owner's manual
 * (README "Estimates"). */
#include "vsdsp.h"
#include "fx.h"
#include "vsmeasured.h"
#include "tempo.h"

#define OUT_SCALE    1073741824.0f       /* 2^30: the soft clip keeps peaks at -6 dBFS */
#define GAIN         0.095f              /* voice sum -> clipper: a full saw matches VariOS-8 output (measured) */
#define CPU_HIGH     (VA_BLOCK_TICKS * 8 / 10)
#define LOAD_BLOCKS  689
#define PREVIEW_VEL  100
#define MAX_HELD     16                  /* keys the arpeggiator and mono mode remember */

/* ---------- estimates (no V-Synth measured) ---------- */
#define ENV_T0       0.002f              /* envelope / LFO delay / fade time t (0..127) = T0 * 2^(t / TB) s: 127 -> 28 s */
#define ENV_TB       9.2f
#define TIME_UNIT    (1.0f / 32.0f)      /* VariPhrase Time: speed change a unit */
#define FORMANT_OCT  (1.0f / 63.0f)      /* Formant 63 = an octave up */
#define PORTA_T0     0.002f              /* portamento time t = T0 * 2^(t / 11) s */
#define MATRIX_UNIT  1.0f                /* a matrix control at sens 63 and full source moves its parameter 63 units */

/* matrix destinations (the V-Synth's list, OSC2's are OSC1's + 21) */
enum {
    D_OFF, D_PITCH, D_TIMEPW, D_FMTFAT, D_LVL, D_PENV_A, D_PENV_D, D_PENV_R, D_TENV_A, D_TENV_D, D_TENV_R,
    D_FENV_A, D_FENV_D, D_FENV_R, D_AENV_A, D_AENV_D, D_AENV_R, D_LFO_RATE, D_LFO_PCH, D_LFO_TMPW, D_LFO_FRFT,
    D_LFO_LVL, D_OSC2 = 21, D_CSM1 = 43, /* P1, P2, ENV1 ADR, ENV2 ADR, LFO RATE, LFO P1, LFO P2: 11 each */
    D_TVA_LVL = 65, D_TVA_ENV_A, D_TVA_ENV_D, D_TVA_ENV_R, D_TVA_LFO_RATE, D_TVA_LFO_LVL, D_TVA_LFO_PAN, D_MFX_SEND,
    D_CHO_SEND, D_REV_SEND, D_MFX_P1, D_MFX_P2, D_MFX_P3, D_TVA_PAN, D_N
};
/* matrix sources: 1..95 = CC1..95, then these */
enum { S_BEND = 96, S_AFT, S_PPAD_X, S_PPAD_Y, S_PAD_X, S_PAD_Y, S_TRIP_R, S_BEAM_L, S_BEAM_R, S_KNOB1, S_KNOB2,
       S_VELO, S_KEYF };

struct env { int stage, kstage, hold; float level, k, kadd; };     /* k: the stage's coefficient, for kstage / kadd */                 /* stage 0 attack, 1 decay, 2 sustain, 3 release, 4 done */
struct lfo { float phase, value, target, fade, sh, hz, hz_add, fstep; int wait; };

struct voice {
    const int32_t *z;                   /* 0 = free; the zone's values */
    uint8_t key, vel, down, held, released, fading, legato;
    int note;                           /* the key after transpose and octave shift */
    float pitch, pitch_to, glide;       /* semitones (portamento) */
    float rnd[2];                       /* random pitch, semitones */
    float velo, keyf;                   /* matrix sources */
    float vmul[13];                     /* velocity depth of each envelope */
    float tmul[13][3];                  /* attack / decay / release time factors (velocity, key) */
    struct env env[13];
    struct lfo lfo[5];
    struct aosc ao[2];
    struct posc po[2];
    struct cosm cs[2];
    float olev[2], amp[4];              /* ramped levels */
    float mod_env;                      /* ENV RING follower */
    float impact[2];
    float md[D_N];                      /* matrix offsets this block */
    uint32_t age;
    int live;                           /* blocks since the start */
    uint16_t env_used;                  /* envelopes and LFOs with somewhere to go (the others are not run) */
    uint8_t lfo_used;
};

#ifdef VS_PC_TEST
int host_cosm_off;                      /* PC tests: COSM1 (1) / COSM2 (2) off, to find what makes a patch quiet */
int host_osc_off;                       /* PC tests: OSC1 (1) / OSC2 (2) muted */
#endif

static struct voice voices[VS_MAX_VOICES];
static float comb_mem[VS_MAX_VOICES][2][2][COMB_LEN];
static uint32_t age;
static int voice_limit = VS_DEF_VOICES, voice_setting = VS_DEF_VOICES;
static float cc_val[128], bend, pressure, expression = 1.0f, ch_volume = 1.0f;
static int sustain_down, bank_msb, bank_lsb;
static int preview_note = -1, last_note = 60;
static uint32_t load_peak, load_blocks, rnd_state = 12345u;
static float last_pitch = -1.0f;        /* portamento: the last note's pitch */
volatile uint32_t vs_cpu, vs_blocks;
volatile uint8_t vs_voice_limit = VS_DEF_VOICES, vs_active, vs_beam_l, vs_beam_r;
uint32_t vs_ticks, vs_ticks_peak, vs_overloads;
static float tt_angle, tt_speed;        /* Time Trip: the pad's angle and how fast it turns */
static int tt_on;

/* ---------- held keys (mono, arpeggio) ---------- */
static uint8_t held_key[MAX_HELD], held_vel[MAX_HELD];
static int nheld;
static struct {
    float clock, gate;
    int step, idx, nsound;
    uint8_t latch[MAX_HELD], nlatch;
    uint8_t sound[VS_ZONES], row[VS_ZONES];     /* sounding keys and the step row each came from */
} arp;
static int in_arp;                      /* play_off from the arpeggiator: no mono fallback to held keys */

static void held_add(int k, int v)
{
    for (int i = 0; i < nheld; i++) if (held_key[i] == k) { held_vel[i] = (uint8_t)v; return; }
    if (nheld == MAX_HELD) { for (int i = 1; i < MAX_HELD; i++) { held_key[i - 1] = held_key[i]; held_vel[i - 1] = held_vel[i]; } nheld--; }
    held_key[nheld] = (uint8_t)k;
    held_vel[nheld++] = (uint8_t)v;
}
static void held_del(int k)
{
    for (int i = 0; i < nheld; i++)
        if (held_key[i] == k) {
            for (int j = i + 1; j < nheld; j++) { held_key[j - 1] = held_key[j]; held_vel[j - 1] = held_vel[j]; }
            nheld--;
            return;
        }
}

/* ---------- curves ---------- */

static float env_secs(float t) { return ENV_T0 * fexp2(clampf(t, 0.0f, 127.0f) * (1.0f / ENV_TB)); }

/* a time value 0..127 or a note value 128..144 (at the patch tempo), in seconds */
static const float note_beats[17] = { 0.125f, 0.25f, 0.33333f, 0.375f, 0.5f, 0.66667f, 0.75f, 1.0f, 1.33333f, 1.5f,
                                      2.0f, 2.66667f, 3.0f, 4.0f, 5.33333f, 6.0f, 8.0f };
/* the patch tempo, or the framework's set tempo or incoming MIDI clock (tempo.h) */
static float patch_bpm(void) { float t = (float)vs_cur.c[VC_PATCH_TEMPO] * 0.1f; return t < 20.0f ? 120.0f : t; }
static float tempo_bpm(void) { return va_tempo(patch_bpm()); }
static int own_tempo10(void) { int t = vs_cur.c[VC_PATCH_TEMPO]; return t < 200 ? 1200 : t; }
/* envelope times: seconds for 60 dB of decay / release (0 = no decay) from the tables measured on Roland's engine */
static float tab_t60(const float *tb, int t, float add)
{
    if (t >= 128) return note_beats[clampi(t - 128, 0, 16)] * 60.0f / tempo_bpm() * (1.0f / VS_ATTACK_K);
    float x = clampf((float)t + add, 0.0f, 127.0f);
    int i = (int)x;
    float f = x - (float)i, a = tb[i], b = tb[i < 127 ? i + 1 : 127];
    if (a == 0.0f || b == 0.0f) return f < 0.5f ? a : b;
    return a + (b - a) * f;
}
static float time_secs(int t, float add)
{
    if (t >= 128) return note_beats[clampi(t - 128, 0, 16)] * 60.0f / tempo_bpm();
    return env_secs((float)t + add);
}

static inline float sq(float x) { return x * x; }   /* levels 0..127 are amplitude (v/127)^2 (measured) */
static inline int Z(const struct voice *v, int f) { return (int)v->z[f]; }

/* ---------- envelopes (V-Synth ADSR; times may be note values) ---------- */

static void env_start(struct voice *v, int e)
{
    v->env[e].stage = 0;
    v->env[e].kstage = -1;
    v->env[e].level = 0.0f;
    v->env[e].hold = 0;
}

/* one block of envelope e with the matrix offsets of its attack / decay / release (time units) */
static float env_step(struct voice *v, int e, float ma, float md, float mr)
{
    struct env *n = &v->env[e];
    const int32_t *z = v->z;
    int st = n->stage;
    if (st >= 4) return 0.0f;
    float add = st == 0 ? ma : st == 3 ? mr : md;
    if (st != n->kstage || add != n->kadd) {           /* the coefficient, only when the stage or offset changes */
        n->kstage = st;
        n->kadd = add;
        if (st == 0) {
            /* attack: a linear ramp (measured) */
            int ta = z[VS_ENV(e, ATTACK_TIME)];
            float t = (ta >= 128 ? tab_t60(vs_t60_release, ta, add) * VS_ATTACK_K : tab_t60(vs_attack, ta, add)) * v->tmul[e][0];
            n->k = t > 0.001f ? 1.0f / (t * BLOCK_RATE) : 1.0f;
        } else if (st == 3) {                           /* release / decay: exponential, t = 60 dB (measured) */
            float t = tab_t60(vs_t60_release, z[VS_ENV(e, RELEASE_TIME)], add) * v->tmul[e][2];
            n->k = t > 0.001f ? fexp2(-9.966f / (t * BLOCK_RATE)) : 0.0f;
        } else {
            float t = tab_t60(vs_t60_decay, z[VS_ENV(e, DECAY_TIME)], add) * v->tmul[e][1];
            n->k = t == 0.0f ? 1.0f : t > 0.001f ? fexp2(-9.966f / (t * BLOCK_RATE)) : 0.0f;
        }
    }
    switch (st) {
    case 0:
        n->level += n->k;
        if (n->level >= 1.0f) { n->level = 1.0f; n->stage = 1; n->hold = (int)(0.012f * BLOCK_RATE); }  /* 10..20 ms at the peak (measured) */
        break;
    case 3:
        n->level *= n->k;
        if (n->level < 0.0003f) { n->level = 0.0f; n->stage = 4; }
        break;
    default: {
        if (n->hold > 0) { n->hold--; break; }
        float sus = (float)z[VS_ENV(e, SUSTAIN)] * (1.0f / 127.0f);
        if (e == 3 || e == 7 || e == 12) sus *= sus;        /* level envelopes: amplitude (S/127)^2 (measured on VariOS-8) */
        n->level = sus + (n->level - sus) * n->k;
    }
    }
    return n->level;
}

static void env_release(struct voice *v)
{
    for (int e = 0; e < 13; e++) if (v->env[e].stage < 3) v->env[e].stage = 3;
}

/* ---------- LFOs ---------- */

/* a pitch depth -63..63 (OSC Pitch, envelope or LFO depth) in semitones: the measured curve */
static float pitch_semis(float d)
{
    float a = fabsf_(d), c;
    if (a >= 63.0f) c = vs_pitch_cents[63];
    else { int i = (int)a; c = vs_pitch_cents[i] + (vs_pitch_cents[i + 1] - vs_pitch_cents[i]) * (a - (float)i); }
    return (d < 0.0f ? -c : c) * 0.01f;
}
/* LFO delay / fade time 0..127 in seconds (measured) */
static float lfo_secs(int t) { return vs_lfo_time[clampi(t, 0, 127)]; }

static float lfo_hz(int r, float add)
{
    if (r >= 128) return 1.0f / time_secs(r, 0.0f);
    float x = clampf((float)r + add, 0.0f, 127.0f);
    int i = (int)x;
    return i >= 127 ? vs_lfo_hz[127] : vs_lfo_hz[i] + (vs_lfo_hz[i + 1] - vs_lfo_hz[i]) * (x - (float)i);
}

static void lfo_start(struct voice *v, int l)
{
    struct lfo *o = &v->lfo[l];
    const int32_t *z = v->z;
    if (z[VS_LFO(l, KEY_SYNC)]) o->phase = 0.0f;           /* phase 0 at the note (measured) */
    else {                                              /* free running: the same phase for every note */
        float x = (float)(vs_blocks & 0xFFFFFu) * lfo_hz(z[VS_LFO(l, RATE)], 0.0f) * (1.0f / BLOCK_RATE);
        o->phase = x - (float)(int)x;
    }
    o->wait = (int)(lfo_secs(z[VS_LFO(l, DELAY_TIME)]) * BLOCK_RATE) - 1;
    if (!z[VS_LFO(l, DELAY_TIME)]) o->wait = 0;
    int mode = z[VS_LFO(l, FADE_MODE)];                 /* ON-IN, ON-OUT, OFF-IN, OFF-OUT */
    o->fade = mode == 0 && z[VS_LFO(l, FADE_TIME)] ? 0.0f : mode == 2 ? 0.0f : 1.0f;
    o->sh = frand(&rnd_state);
    o->hz = lfo_hz(z[VS_LFO(l, RATE)], 0.0f);
    o->hz_add = 0.0f;
    o->fstep = z[VS_LFO(l, FADE_TIME)] ? 1.0f / (lfo_secs(z[VS_LFO(l, FADE_TIME)]) * BLOCK_RATE + 1.0f) : 1.0f;
    o->value = z[VS_LFO(l, WAVEFORM)] == 7 ? 0.37f : 0.0f;
    o->target = 0.0f;
}

static float lfo_step(struct voice *v, int l, float rate_add)
{
    struct lfo *o = &v->lfo[l];
    const int32_t *z = v->z;
    static const float offs[5] = { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f };
    int mode = z[VS_LFO(l, FADE_MODE)];
    float fstep = o->fstep;
    if (o->wait > 0) { o->wait--; return 0.0f; }
    switch (mode) {
    case 0: o->fade += fstep; break;
    case 1: o->fade -= fstep; break;
    case 2: if (v->released) o->fade += fstep; break;
    default: if (v->released) o->fade -= fstep; break;
    }
    o->fade = clampf(o->fade, 0.0f, 1.0f);
    float p = o->phase, y;
    switch (z[VS_LFO(l, WAVEFORM)]) {
    case 0: y = fsin1(p); break;
    case 1: y = p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f; break;
    case 2: y = 2.0f * p - 1.0f; break;
    case 3: y = p < 0.5f ? 1.0f : -1.0f; break;
    case 4: o->value += (o->target - o->value) * 0.15f; y = o->value; break;     /* RND: smooth random */
    case 5: y = p < 0.125f ? 8.0f * p : p < 0.375f ? 1.0f : p < 0.5f ? 1.0f - 8.0f * (p - 0.375f) :
                p < 0.625f ? -8.0f * (p - 0.5f) : p < 0.875f ? -1.0f : -1.0f + 8.0f * (p - 0.875f); break;   /* TRP */
    case 6: y = o->sh; break;                           /* S&H */
    default: o->value = clampf(3.7f * o->value * (1.0f - o->value), 0.01f, 0.99f); y = 2.0f * o->value - 1.0f; break;
    }
    if (rate_add != o->hz_add) { o->hz_add = rate_add; o->hz = lfo_hz(z[VS_LFO(l, RATE)], rate_add); }
    float hz = o->hz;
    o->phase += hz * (1.0f / BLOCK_RATE);
    if (o->phase >= 1.0f) {
        o->phase -= (float)(int)o->phase;
        o->sh = frand(&rnd_state);
        o->target = frand(&rnd_state);
    }
    return (y + offs[clampi(z[VS_LFO(l, OFFSET)], 0, 4)]) * o->fade;
}

/* ---------- matrix ---------- */

static float source(const struct voice *v, int s)
{
    if (s >= 1 && s <= 95) return cc_val[s];
    float px = ((float)vs_value[P_PAD_X] - 64.0f) * (1.0f / 63.0f), py = ((float)vs_value[P_PAD_Y] - 64.0f) * (1.0f / 63.0f);
    int touched = vs_value[P_PAD_X] != 64 || vs_value[P_PAD_Y] != 64;
    switch (s) {
    case S_BEND: return bend;
    case S_AFT: return pressure;
    case S_PPAD_X: return touched ? (float)vs_value[P_PAD_X] * (1.0f / 127.0f) : 0.0f;
    case S_PPAD_Y: return touched ? (float)vs_value[P_PAD_Y] * (1.0f / 127.0f) : 0.0f;
    case S_PAD_X: return clampf(px, -1.0f, 1.0f);
    case S_PAD_Y: return clampf(py, -1.0f, 1.0f);
    case S_TRIP_R: { float r = px * px + py * py; return r > 1.0f ? 1.0f : r; }
    case S_BEAM_L: return (float)vs_beam_l * (1.0f / 127.0f);
    case S_BEAM_R: return (float)vs_beam_r * (1.0f / 127.0f);
    case S_KNOB1: return (float)vs_value[P_KNOB1] * (1.0f / 127.0f);
    case S_KNOB2: return (float)vs_value[P_KNOB2] * (1.0f / 127.0f);
    case S_VELO: return v->velo;
    case S_KEYF: return v->keyf;
    default: return 0.0f;
    }
}

static void matrix(struct voice *v)
{
    for (int d = 0; d < D_N; d++) v->md[d] = 0.0f;
    for (int k = 0; k < 8; k++) {
        const int32_t *c = &vs_cur.c[VC_MATRIX_CONTROL_1_SOURCE + 5 * k];
        if (!c[0]) continue;
        float s = source(v, c[0]);
        if (s == 0.0f) continue;
        for (int j = 0; j < 2; j++) {
            int d = c[1 + 2 * j];
            if (d > 0 && d < D_N) v->md[d] += s * (float)c[2 + 2 * j] * MATRIX_UNIT;
        }
    }
}

/* ---------- voices ---------- */

static void voice_release(struct voice *v)
{
    if (!v->z || v->released) return;
    v->released = 1;
    v->down = v->held = 0;
    env_release(v);
}

static void all_off(int cut)
{
    for (int i = 0; i < VS_MAX_VOICES; i++) {
        if (cut) voices[i].z = 0;
        else voice_release(&voices[i]);
    }
    sustain_down = 0;
    nheld = 0;
}

static void steal(void)
{
    struct voice *best = 0;
    float best_score = 0.0f;
    for (int i = 0; i < VS_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->z || v->fading) continue;
        float score = v->env[12].level + (v->released ? 0.0f : 4.0f);
        if (!best || score < best_score || (score == best_score && v->age < best->age)) best = v, best_score = score;
    }
    if (best) best->fading = 1;
}

static struct voice *new_voice(void)
{
    int active = 0;
    for (int i = 0; i < VS_MAX_VOICES; i++) active += voices[i].z && !voices[i].fading;
    if (active >= voice_limit) steal();
    for (int i = 0; i < voice_limit && i < VS_MAX_VOICES; i++) if (!voices[i].z) return &voices[i];
    for (int i = 0; i < VS_MAX_VOICES; i++) if (!voices[i].z) return &voices[i];
    for (int i = 0; i < VS_MAX_VOICES; i++) if (voices[i].fading) return &voices[i];
    return &voices[0];
}

static int zone_of(int key)
{
    int z = 0;
    while (z < vs_cur.nzones - 1 && key > vs_cur.zone_top[z]) z++;
    return z;
}

static const float rnd_cents[31] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 200,
                                      300, 400, 500, 600, 700, 800, 900, 1000, 1100, 1200 };

static float pitch_of(int note)
{
    return (float)note + (float)vs_cur.c[VC_PATCH_COARSE_TUNE] + (float)vs_cur.c[VC_PATCH_FINE_TUNE] * 0.01f
           + (vs_cur.c[VC_SCALE_TUNE_SWITCH] ? (float)vs_cur.c[VC_PATCH_SCALE_TUNE_FOR_C + (note % 12)] * 0.01f : 0.0f);
}

static float porta_secs(int vel)
{
    float t = (float)vs_cur.c[VC_PORTAMENTO_TIME]
              - (float)vs_cur.c[VC_PORTAMENTO_TIME_VELOCITY_SENS] * ((float)vel - 64.0f) * (1.0f / 64.0f);
    return PORTA_T0 * fexp2(clampf(t, 0.0f, 127.0f) * (1.0f / 11.0f));
}

/* starts a voice for key (as played) at velocity vel; legato: keep the envelopes of voice `from` */
/* Playback Mode LEGATO: a note played while others are held does not start the wave again; it joins the newest held
 * voice playing the same wave at its playback point (manual: "the playback point will be synchronized with the
 * currently playing sound"). RETRIGGER (0) starts every note at the beginning; STEP and EVENT play as RETRIGGER. */
static void legato_join(struct voice *v, int o)
{
    const struct voice *from = 0;
    for (int i = 0; i < VS_MAX_VOICES; i++) {
        const struct voice *u = &voices[i];
        if (u == v || !u->z || u->released || !(u->down || u->held) || u->po[o].w != v->po[o].w || u->po[o].done) continue;
        if (!from || u->age > from->age) from = u;
    }
    if (!from) return;
    v->po[o].ipos = from->po[o].ipos;
    v->po[o].frac = from->po[o].frac;
    v->po[o].dir = from->po[o].dir;
}

static void start(int key, int vel, struct voice *from)
{
    int note = clampi(key + (int)vs_cur.c[VC_OCTAVE_SHIFT] * 12 + ((int)vs_value[P_TRANSPOSE] - 24), 0, 127);
    struct voice *v = from ? from : new_voice();
    int zone = zone_of(note);
    const int32_t *z = vs_cur.z[zone];
    float target = pitch_of(note);
    int porta = vs_cur.c[VC_PORTAMENTO_SWITCH] && last_pitch >= 0.0f
                && (!vs_cur.c[VC_PORTAMENTO_MODE] || from || nheld > 1);
    last_pitch = target;
    if (from) {                                         /* legato: the same voice glides on */
        v->key = (uint8_t)key;
        v->note = note;
        v->pitch_to = target;
        if (!porta) v->pitch = target;
        else v->glide = 1.0f / (porta_secs(vel) * BLOCK_RATE);
        v->down = 1;
        v->released = v->held = 0;
        return;
    }
    v->z = z;
    v->key = (uint8_t)key;
    v->note = note;
    v->vel = (uint8_t)vel;
    v->down = 1;
    v->held = v->released = v->fading = 0;
    v->pitch_to = target;
    v->pitch = porta ? (v->pitch > 0.0f && v->pitch != target ? v->pitch : target) : target;
    v->glide = porta ? 1.0f / (porta_secs(vel) * BLOCK_RATE) : 0.0f;
    v->velo = (float)vel * (1.0f / 127.0f);
    v->keyf = (float)(note - 60) * (1.0f / 64.0f);
    for (int o = 0; o < 2; o++) {
        int r = clampi(Z(v, VS_OSC(o, RANDOM_PITCH_DEPTH)), 0, 30);
        v->rnd[o] = frand(&rnd_state) * rnd_cents[r] * 0.01f;
    }
    for (int e = 0; e < 13; e++) {
        int sens = Z(v, VS_ENV(e, VELOCITY_SENS)), curve = Z(v, VS_ENV(e, VELOCITY_CURVE));
        /* measured: u = 1 - (s / 32)(1 - c) (s >= 0) or 1 + (s / 32) c, c = the curve's value; a level envelope
         * scales by u^2 (as a level), the others by u (not measured) */
        float c = curve ? vs_vel_curve[clampi(curve, 1, 7) - 1][clampi(vel, 0, 127)] : 1.0f;
        float s = (float)sens * (1.0f / 32.0f);
        float u = curve == 0 ? 1.0f : clampf(s >= 0.0f ? 1.0f - s * (1.0f - c) : 1.0f + s * c, 0.0f, 1.0f);
        v->vmul[e] = e == 3 || e == 7 || e == 12 ? u * u : u;
        float dv = (float)(vel - 64) * (1.0f / 64.0f), dk = (float)(note - 60) * (1.0f / 12.0f);
        float kf = (float)Z(v, VS_ENV(e, TIME_KF)) * 0.1f;
        float kt = fexp2(-kf * dk);
        v->tmul[e][0] = fexp2(-(float)Z(v, VS_ENV(e, ATTACK_VELOCITY_SENS)) * (2.0f / 63.0f) * dv) * kt;
        v->tmul[e][1] = fexp2(-(float)Z(v, VS_ENV(e, DECAY_VELOCITY_SENS)) * (2.0f / 63.0f) * dv) * kt;
        v->tmul[e][2] = fexp2(-(float)Z(v, VS_ENV(e, RELEASE_VELOCITY_SENS)) * (2.0f / 63.0f) * dv) * kt;
        env_start(v, e);
    }
    for (int l = 0; l < 5; l++) lfo_start(v, l);
    /* which envelopes and LFOs reach something: depths, the matrix's LFO destinations, the COSMs that are on */
    int mdest[D_N] = { 0 };
    for (int k = 0; k < 8; k++) {
        const int32_t *mc = &vs_cur.c[VC_MATRIX_CONTROL_1_SOURCE + 5 * k];
        if (!mc[0]) continue;
        for (int j = 0; j < 2; j++) if (mc[1 + 2 * j] > 0 && mc[1 + 2 * j] < D_N && mc[2 + 2 * j]) mdest[mc[1 + 2 * j]] = 1;
    }
    v->env_used = 1u << 12;
    v->lfo_used = 0;
    for (int o = 0; o < 2; o++) {
        if (!Z(v, VS_OSC(o, SWITCH))) continue;
        int pcm = Z(v, VS_OSC(o, TYPE)) == 1, d0 = o ? D_OSC2 : 0;
        int e1 = pcm ? Z(v, VS_OSC(o, TIME_ENVELOPE_DEPTH)) : Z(v, VS_OSC(o, PULSE_WIDTH_ENVELOPE_DEPTH));
        int e2 = pcm ? Z(v, VS_OSC(o, FORMANT_ENVELOPE_DEPTH)) : Z(v, VS_OSC(o, FAT_ENVELOPE_DEPTH));
        v->env_used |= (uint16_t)(((Z(v, VS_OSC(o, PITCH_ENVELOPE_DEPTH)) != 0) | (e1 != 0) << 1 | (e2 != 0) << 2 | 8) << (4 * o));
        int l1 = pcm ? Z(v, VS_OSC(o, TIME_LFO_DEPTH)) : Z(v, VS_OSC(o, PULSE_WIDTH_LFO_DEPTH));
        int l2 = pcm ? Z(v, VS_OSC(o, FORMANT_LFO_DEPTH)) : Z(v, VS_OSC(o, FAT_LFO_DEPTH));
        if (Z(v, VS_OSC(o, PITCH_LFO_DEPTH)) || l1 || l2 || Z(v, VS_OSC(o, LEVEL_LFO_DEPTH))
            || mdest[d0 + D_LFO_PCH] || mdest[d0 + D_LFO_TMPW] || mdest[d0 + D_LFO_FRFT] || mdest[d0 + D_LFO_LVL])
            v->lfo_used |= (uint8_t)(1u << o);
    }
    for (int c = 0; c < 2; c++)
        if (Z(v, VS_COSM(c, SWITCH))) { v->env_used |= (uint16_t)(3u << (8 + 2 * c)); v->lfo_used |= (uint8_t)(4u << c); }
    if (Z(v, VZ_TVA_LEVEL_LFO_DEPTH) || Z(v, VZ_TVA_PAN_LFO_DEPTH) || mdest[D_TVA_LFO_LVL] || mdest[D_TVA_LFO_PAN])
        v->lfo_used |= 16u;
    for (int o = 0; o < 2; o++) {
        aosc_reset(&v->ao[o], rnd_state = rnd_state * 1664525u + 1013904223u, Z(v, VS_OSC(o, ANALOG_WAVEFORM)) == 8);
        v->ao[o].ph = 0.0f;
        int w = Z(v, VS_OSC(o, WAVE_NUMBER));
        if (Z(v, VS_OSC(o, TYPE)) == 1 && w >= 1 && w <= vs_rom.nwaves) {
            int fwd = Z(v, VS_OSC(o, TIME_OFFSET));
            posc_start(&v->po[o], &vs_rom.wave[w - 1], Z(v, VS_OSC(o, LOOP_SW)), (uint32_t)v->z[VS_OSC(o, START_OFFSET)],
                       Z(v, VS_OSC(o, VARI_SW)) && fwd == 0);
            if (Z(v, VS_OSC(o, PLAYBACK_MODE)) == 1) legato_join(v, o);
        } else v->po[o].w = 0;
        v->olev[o] = 0.0f;
        v->impact[o] = (float)Z(v, VS_OSC(o, IMPACT)) * 0.1f;
    }
    for (int c = 0; c < 2; c++) {
        struct cosm *cs = &v->cs[c];
        int i = (int)(v - voices);
        cs->line = comb_mem[i][c][0];
        cs->line2 = comb_mem[i][c][1];
        cs->type = Z(v, VS_COSM(c, SWITCH)) ? clampi(Z(v, VS_COSM(c, TYPE)), 0, 16) : 0;
#ifdef VS_PC_TEST
        { if (host_cosm_off & (1 << c)) cs->type = 0; }
#endif
        for (int k = 0; k < 16; k++) cs->p[k] = (float)v->z[VS_COSM(c, PARAMETER_1) + k];
        cosm_reset(cs);
    }
    for (int i = 0; i < 4; i++) v->amp[i] = 0.0f;
    v->mod_env = 0.0f;
    v->age = ++age;
    v->live = 0;
}

static int listens(int ch) { return !vs_channel || ch == vs_channel - 1; }

/* cuts every voice when the sound has changed */
static void drop_stale(void)
{
    static uint32_t loads;
    if (!vs_ready || loads != vs_loads) {
        loads = vs_loads;
        for (int i = 0; i < VS_MAX_VOICES; i++) voices[i].z = 0;
        nheld = 0;
        last_pitch = -1.0f;
        arp.nsound = arp.nlatch = 0;
    }
}

static int mono(void) { return !vs_cur.c[VC_MONO_POLY]; }

static struct voice *mono_voice(void)
{
    struct voice *best = 0;
    for (int i = 0; i < VS_MAX_VOICES; i++)
        if (voices[i].z && !voices[i].fading && !voices[i].released && (!best || voices[i].age > best->age)) best = &voices[i];
    return best;
}

static void play_on(int key, int vel)
{
    if (mono()) {
        struct voice *v = mono_voice();
        if (v && vs_cur.c[VC_LEGATO_SWITCH] && v->down) { start(key, vel, v); return; }
        for (int i = 0; i < VS_MAX_VOICES; i++) if (voices[i].z && !voices[i].fading) voices[i].fading = 1;
    } else
        for (int i = 0; i < VS_MAX_VOICES; i++)         /* the same key again: let the old note go */
            if (voices[i].z && voices[i].key == key && !voices[i].released) voice_release(&voices[i]);
    start(key, vel, 0);
}

static void play_off(int key)
{
    for (int i = 0; i < VS_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->z || !v->down || v->key != key) continue;
        if (mono() && nheld && !in_arp) {               /* mono: back to the last key still held */
            int k = held_key[nheld - 1];
            if (vs_cur.c[VC_LEGATO_SWITCH]) start(k, held_vel[nheld - 1], v);
            else { v->fading = 1; start(k, held_vel[nheld - 1], 0); }
            continue;
        }
        v->down = 0;
        if (sustain_down) v->held = 1;
        else voice_release(v);
    }
}

/* ---------- arpeggiator ---------- */

static int arp_on(void)
{
    int p = vs_value[P_ARP];
    return p == 2 || (p == 0 && vs_cur.c[VC_ARPEGGIO_SWITCH]);
}


/* grid: QUARTER, 8TH, 8TH-T, 16TH, 16TH-T, 32TH (beats a step) */
static const float grid_beats[6] = { 1.0f, 0.5f, 0.33333f, 0.25f, 0.16667f, 0.125f };
enum { M_UP, M_DOWN, M_UPDOWN, M_RANDOM, M_ORDER, M_RHYTHM, M_PHRASE, M_AUTO };
#define STEP_TIE 128                    /* a step: 0 REST, 1..127 velocity, 128 TIE */

/* the step value of row r (the 16 rows are kept in the zone copies of the patch body) */
static int step_value(int r, int step) { return (int)vs_cur.z[r][VZ_STEP_1_VELOCITY + step]; }

static void arp_release(int i)
{
    in_arp = 1;
    play_off(arp.sound[i]);
    in_arp = 0;
    arp.sound[i] = arp.sound[--arp.nsound];
    arp.row[i] = arp.row[arp.nsound];
}

static void arp_note_off(void) { while (arp.nsound) arp_release(arp.nsound - 1); }

static int arp_steps(void) { return clampi(vs_cur.c[VC_ARPEGGIO_END_POINT], 0, 31) + 1; }

static void arp_play(int key, int row, int sv)
{
    int fixed = vs_cur.c[VC_ARPEGGIO_KEYBOARD_VELOCITY];
    key = clampi(key, 0, 127);
    for (int i = 0; i < arp.nsound; i++) if (arp.sound[i] == key) arp_release(i);
    if (arp.nsound >= VS_ZONES) return;
    play_on(key, clampi(fixed ? fixed : sv == STEP_TIE ? 100 : sv, 1, 127));
    arp.sound[arp.nsound] = (uint8_t)key;
    arp.row[arp.nsound++] = (uint8_t)row;
}

/* The V-Synth's arpeggio (owner's manual): a pattern of 32 steps x 16 lines; each line is a NOTE line (its note
 * number) or a CTRL line (a control change). RHYTHM plays the lines' own notes whatever the keys; PHRASE plays them
 * moved by the last key pressed (from C4: estimate); UP .. NOTE ORDER give each line's note to the next held key in
 * the motif's order, AUTO gives line r to held key r from the lowest (estimates). A TIE step holds the note on. */
static int last_held(void) { return held_key[nheld ? nheld - 1 : 0]; }

static void arp_tick(void)
{
    const int32_t *c = vs_cur.c;
    int hold = c[VC_ARPEGGIO_HOLD];
    const uint8_t *keys = hold ? arp.latch : held_key;
    int n = hold ? arp.nlatch : nheld;
    if (!n) { arp_note_off(); arp.step = 0; arp.idx = 0; return; }
    float step_s = grid_beats[clampi(c[VC_ARPEGGIO_GRID], 0, 5)] * 60.0f / tempo_bpm();
    float sh = ((float)c[VC_ARPEGGIO_SHUFFLE_RATE] - 50.0f) * (1.0f / 50.0f);   /* 50 = even */
    float len = step_s * (arp.step & 1 ? 1.0f - sh * 0.5f : 1.0f + sh * 0.5f);
    int steps = arp_steps(), step = arp.step % steps, next = (step + 1) % steps;
    arp.clock -= 1.0f / BLOCK_RATE;
    arp.gate -= 1.0f / BLOCK_RATE;
    if (arp.gate <= 0.0f)                               /* gate end: off, unless the next step ties */
        for (int i = arp.nsound - 1; i >= 0; i--) if (step_value(arp.row[i], step) != STEP_TIE) arp_release(i);
    if (arp.clock > 0.0f) return;
    arp.clock += len;
    arp.step = next;
    /* the notes still on: kept where this step is a TIE on their line */
    for (int i = arp.nsound - 1; i >= 0; i--) if (step_value(arp.row[i], step) != STEP_TIE) arp_release(i);
    uint8_t s[MAX_HELD];
    int motif = c[VC_ARPEGGIO_MOTIF];
    for (int i = 0; i < n; i++) s[i] = keys[i];
    if (motif != M_ORDER)
        for (int i = 1; i < n; i++) for (int j = i; j > 0 && s[j] < s[j - 1]; j--) { uint8_t t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; }
    int oct = c[VC_ARPEGGIO_OCTAVE_RANGE], noct = (oct < 0 ? -oct : oct) + 1, total = n * noct;
    for (int r = 0; r < VS_ZONES; r++) {
        int sv = step_value(r, step);
        if (!sv || sv == STEP_TIE) continue;
        int line = (int)vs_cur.z[r][VZ_CONTROL_NUMBER];
        if (vs_cur.z[r][VZ_CONTROL_SWITCH]) { cc_val[line & 127] = (float)(sv & 127) * (1.0f / 127.0f); continue; }
        int key, k;
        switch (motif) {
        case M_RHYTHM: key = line; break;
        case M_PHRASE: key = line + (hold ? s[n - 1] : last_held()) - 60; break;
        case M_AUTO: key = s[r % n] + 12 * (r / n); break;
        default:
            switch (motif) {
            case M_DOWN: k = total - 1 - (arp.idx % total); break;
            case M_UPDOWN: { int per = total > 1 ? 2 * total - 2 : 1, q = arp.idx % per; k = q < total ? q : per - q; break; }
            case M_RANDOM: k = (int)((xrand(&rnd_state) >> 8) % (uint32_t)total); break;
            default: k = arp.idx % total; break;
            }
            arp.idx++;
            key = s[k % n] + 12 * (oct < 0 ? -(k / n) : k / n);
        }
        arp_play(key, r, sv);
    }
    arp.gate = len * clampf((float)c[VC_ARPEGGIO_DURATION] * 0.01f, 0.02f, 1.0f);
}

/* ---------- note on / off ---------- */

static void note_on(int ch, int key, int vel)
{
    drop_stale();
    if (!vs_ready || !listens(ch)) return;
    if (arp_on()) {
        if (vs_cur.c[VC_ARPEGGIO_HOLD]) {
            if (!nheld) arp.nlatch = 0;                 /* a new chord replaces the latched one */
            if (arp.nlatch < MAX_HELD) arp.latch[arp.nlatch++] = (uint8_t)key;
        }
        if (!nheld && !(vs_cur.c[VC_ARPEGGIO_HOLD] && arp.nlatch > 1)) { arp.clock = 0.0f; arp.idx = 0; arp.step = 0; }
        held_add(key, vel);
        return;
    }
    held_add(key, vel);
    play_on(key, vel);
}

static void note_off(int ch, int key)
{
    if (!listens(ch)) return;
    held_del(key);
    if (arp_on()) return;
    play_off(key);
}

/* ---------- MIDI ---------- */

static void sustain(int down)
{
    sustain_down = down;
    if (!down)
        for (int i = 0; i < VS_MAX_VOICES; i++) if (voices[i].held) voice_release(&voices[i]);
}

static float level_curve(int v) { float x = (float)v * (1.0f / 127.0f); return x * x; }

static struct va_nrpn nrpn;

static void control(int cc, int value)
{
    int id = va_nrpn(&nrpn, cc, value);
    if (id == VA_NRPN_EATEN) return;
    if (id != VA_NRPN_NONE) cc = id;
    int fx = va_fx_cc(&vs_value[P_FX], cc, &value);           /* CC 91 / 93 sends, 36 / 37 / 39 C1-C3 */
    if (fx >= 0) { vs_set(P_FX + fx, value); return; }
    if (cc < 128) cc_val[cc] = (float)value * (1.0f / 127.0f);
    switch (cc) {
    case 0: bank_msb = value; return;
    case 32: bank_lsb = value; return;
    case 22: vs_beam_l = (uint8_t)value; return;
    case 23: vs_beam_r = (uint8_t)value; return;
    case 7: ch_volume = level_curve(value); return;
    case 11: expression = level_curve(value); return;
    case 64: sustain(value >= 64); return;
    case 120: all_off(1); return;
    case 121:
        pressure = bend = 0.0f; expression = 1.0f; sustain(0);
        for (int i = 1; i < 96; i++) cc_val[i] = 0.0f;
        return;
    case 123: all_off(0); return;
    default:
        for (int p = 0; p < NPARAM; p++)
            if (vs_params[p].cc == cc && cc) vs_set(p, va_param_scale(&vs_params[p], value));
    }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01 && va_remote_midi(m)) { va_midi_consume = 1; return; }       /* remote control (PC) */
    if (st < 0x80 || st >= 0xF0) return;
    va_midi_consume = 1;
    int ch = st & 0x0F;
    if (vs_channel && ch != vs_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        if (m[2]) { last_note = m[1] & 127; note_on(ch, last_note, m[2] & 127); break; }
        note_off(ch, m[1] & 127);
        break;
    case 0x80: note_off(ch, m[1] & 127); break;
    case 0xB0: control(m[1] & 127, m[2] & 127); break;
    case 0xC0:          /* CC32 picks a group of 128 sounds: 0-3 the factory patches 1-512, 4.. the files */
        vs_request_sound(bank_lsb * 128 + (m[1] & 127));
        va_service_wake = 1;
        break;
    case 0xD0: pressure = (float)(m[1] & 127) * (1.0f / 127.0f); break;
    case 0xE0: bend = (float)(((int)m[2] << 7 | m[1]) - 8192) * (1.0f / 8192.0f); break;
    }
}

/* ---------- render ---------- */

struct blockp { float cents, cutoff, reso, reverb, chorus, attack, release; };

/* the oscillator's sound for this block into x (level applied); 0 if it is silent */
static int osc_block(struct voice *v, int o, const struct blockp *P, const float *lfo, const float *env, float *x,
                     const float *fm, float fm_depth, int fm_xmod, const float *sync, float *wrap)
{
    const float *md = v->md + (o ? D_OSC2 : 0);
    if (!Z(v, VS_OSC(o, SWITCH))) return 0;
    int type = Z(v, VS_OSC(o, TYPE));
    float l = lfo[o];
    /* pitch */
    float kf = (float)Z(v, VS_OSC(o, PITCH_KF)) * 0.1f;
    float semis = 60.0f + (v->pitch - 60.0f) * kf + (float)Z(v, VS_OSC(o, COARSE_TUNE)) + (float)Z(v, VS_OSC(o, FINE_TUNE)) * 0.01f
                  + pitch_semis((float)Z(v, VS_OSC(o, PITCH)) + md[D_PITCH])
                  + pitch_semis((float)Z(v, VS_OSC(o, PITCH_ENVELOPE_DEPTH))) * env[o * 4 + 0]
                  + pitch_semis((float)Z(v, VS_OSC(o, PITCH_LFO_DEPTH)) + md[D_LFO_PCH]) * l
                  + v->rnd[o] + P->cents
                  + bend * (float)(bend >= 0.0f ? vs_cur.c[VC_PITCH_BEND_RANGE_UP] : vs_cur.c[VC_PITCH_BEND_RANGE_DOWN]);
    float dk = (float)(v->note - 60) * (1.0f / 12.0f);
    /* level: OSC level, its key follow and LFO, envelope 4 / 8, wave gain */
    float lvl = sq(clampf(((float)Z(v, VS_OSC(o, LEVEL)) + md[D_LVL]) * (1.0f / 127.0f), 0.0f, 1.0f))
                * env[o * 4 + 3] * db((float)Z(v, VS_OSC(o, WAVE_GAIN)))
                * db((float)Z(v, VS_OSC(o, LEVEL_KF)) * 0.1f * dk * 6.0f)
                * clampf(1.0f + ((float)Z(v, VS_OSC(o, LEVEL_LFO_DEPTH)) + md[D_LFO_LVL]) * (1.0f / 63.0f) * 0.5f * l, 0.0f, 2.0f);
    if (type == 0) {
        struct aosc_in in;
        in.wave = clampi(Z(v, VS_OSC(o, ANALOG_WAVEFORM)), 0, 13);
        in.inc = 440.0f * fexp2((semis - 69.0f) * (1.0f / 12.0f)) * (1.0f / SR);
        float pw = (float)Z(v, VS_OSC(o, PULSE_WIDTH)) + md[D_TIMEPW]
                   + (float)Z(v, VS_OSC(o, PULSE_WIDTH_KF)) * 0.1f * dk * 12.0f
                   + (float)Z(v, VS_OSC(o, PULSE_WIDTH_ENVELOPE_DEPTH)) * env[o * 4 + 1]
                   + ((float)Z(v, VS_OSC(o, PULSE_WIDTH_LFO_DEPTH)) + md[D_LFO_TMPW]) * l;
        in.pw = clampf(pw * (1.0f / 63.0f), -1.0f, 1.0f);
        float fat = (float)Z(v, VS_OSC(o, FAT)) + md[D_FMTFAT] + (float)Z(v, VS_OSC(o, FAT_KF)) * 0.1f * dk * 12.0f
                    + (float)Z(v, VS_OSC(o, FAT_ENVELOPE_DEPTH)) * 2.0f * env[o * 4 + 2]
                    + ((float)Z(v, VS_OSC(o, FAT_LFO_DEPTH)) + md[D_LFO_FRFT]) * l;
        in.fat = clampf(fat * (1.0f / 127.0f), 0.0f, 1.0f);
        int sub = Z(v, VS_OSCX(o, SUB_OSCILLATOR_OCTAVE));
        if (sub > 0) {
            in.sub_level = (float)Z(v, VS_OSCX(o, SUB_OSCILLATOR_LEVEL)) * (1.0f / 127.0f) * 0.8f;
            in.sub_inc = in.inc * fexp2((float)(sub - 3) + (float)Z(v, VS_OSCX(o, DETUNE)) * (1.0f / 1200.0f));
        } else in.sub_level = in.sub_inc = 0.0f;
        in.fm = fm_xmod || fm ? fm : 0;
        in.fm_depth = fm_depth;
        if (in.wave == 13 && !in.fm) in.fm = 0;
        in.sync = sync;
        in.wrap = wrap;
        aosc_run(&v->ao[o], &in, x);
    } else if (type == 1 && v->po[o].w) {
        struct posc *po = &v->po[o];
        struct posc_in in;
        in.ratio = fexp2((semis - (float)po->w->key) * (1.0f / 12.0f));
        in.vari = Z(v, VS_OSC(o, VARI_SW));
        if (Z(v, VS_OSC(o, ROBOT_VOICE_SW)) && in.vari) in.ratio = fexp2(((float)v->note - (float)po->w->key) * (1.0f / 12.0f));
        float t = (float)Z(v, VS_OSC(o, TIME)) + md[D_TIMEPW] + (float)Z(v, VS_OSC(o, TIME_KF)) * 0.1f * dk * 12.0f
                  + (float)Z(v, VS_OSC(o, TIME_ENVELOPE_DEPTH)) * env[o * 4 + 1]
                  + ((float)Z(v, VS_OSC(o, TIME_LFO_DEPTH)) + md[D_LFO_TMPW]) * l;
        float base = (float)(Z(v, VS_OSC(o, TIME_OFFSET)) - 1);     /* BWD -1, ZERO 0, FWD +1 */
        float speed = base + t * TIME_UNIT;
        if (Z(v, VS_OSC(o, TEMPO_SYNC_SW))) speed *= tempo_bpm() * 10000.0f / (float)po->w->tempo;
        if (tt_on && Z(v, VS_OSC(o, TIME_TRIP_SW))) speed = tt_speed * tempo_bpm() * 10000.0f / (float)po->w->tempo;
        in.speed = clampf(speed, -8.0f, 8.0f);
        float f = (float)Z(v, VS_OSC(o, FORMANT)) + md[D_FMTFAT] + (float)Z(v, VS_OSC(o, FORMANT_KF)) * 0.1f * dk * 12.0f
                  + (float)Z(v, VS_OSC(o, FORMANT_ENVELOPE_DEPTH)) * env[o * 4 + 2]
                  + ((float)Z(v, VS_OSC(o, FORMANT_LFO_DEPTH)) + md[D_LFO_FRFT]) * l;
        in.formant = fexp2(f * FORMANT_OCT);
        posc_run(po, &in, x);
    } else return 0;
    /* impact: a short boost at the start (analog; estimate) */
    float g0 = v->olev[o], g1 = lvl;
    if (type == 0 && v->impact[o] > 0.0f && v->live < 40) {
        float b = 1.0f + v->impact[o] * 0.5f * fexp2(-(float)v->live * 0.25f);
        g1 *= b;
    }
    v->olev[o] = g1;
    float dg = (g1 - g0) * (1.0f / N);
    for (int i = 0; i < N; i++) { g0 += dg; x[i] *= g0; }
    return 1;
}

#ifdef VS_PROFILE
uint32_t vs_prof[7], vs_prof2[4];       /* per block: before the voices, voices, after; blocks */                    /* ticks: control, OSC2, OSC1, COSM setup, COSM, rest; voice blocks */
#define PROF(k) do { uint32_t t_ = va_timer(); vs_prof[k] += pt - t_; pt = t_; } while (0)
#else
#define PROF(k) do { } while (0)
#endif

static void render_voice(struct voice *v, const struct blockp *P, float out[4][N])
{
#ifdef VS_PROFILE
    uint32_t pt = va_timer();
    vs_prof[6]++;
#endif
    if (v->glide > 0.0f) {
        float d = v->pitch_to - v->pitch, s = v->glide * 12.0f;
        if (d > s) v->pitch += s; else if (d < -s) v->pitch -= s; else { v->pitch = v->pitch_to; v->glide = 0.0f; }
    } else v->pitch = v->pitch_to;
    matrix(v);
    const float *md = v->md;
    /* envelopes: 1-4 OSC1 pitch, time / PW, formant / fat, level; 5-8 OSC2; 9 / 10 COSM1; 11 / 12 COSM2; 13 TVA */
    float env[13];
    for (int e = 0; e < 13; e++) {
        int d = e < 4 ? D_PENV_A + 3 * e : e < 8 ? D_OSC2 + D_PENV_A + 3 * (e - 4) :
                e < 10 ? D_CSM1 + 2 + 3 * (e - 8) : e < 12 ? D_CSM1 + 11 + 2 + 3 * (e - 10) : D_TVA_ENV_A;
        float ma = md[d], mdc = md[d + 1], mr = md[d + 2];
        if (e == 12) { ma += P->attack; mr += P->release; }
        env[e] = v->env_used >> e & 1 ? env_step(v, e, ma, mdc, mr) * v->vmul[e] : 0.0f;
    }
    /* LFOs: 1 OSC1, 2 OSC2, 3 COSM1, 4 COSM2, 5 TVA */
    float lfo[5];
    static const uint8_t rate_dest[5] = { D_LFO_RATE, D_OSC2 + D_LFO_RATE, D_CSM1 + 8, D_CSM1 + 19, D_TVA_LFO_RATE };
    for (int l = 0; l < 5; l++) lfo[l] = v->lfo_used >> l & 1 ? lfo_step(v, l, md[rate_dest[l]]) : 0.0f;
    v->live++;
    PROF(0);

    /* oscillators: OSC2 first (FM, sync and X-MOD read it) */
    static float a[N], b[N], wrap[N];
    int mod_on = Z(v, VZ_MOD_SWITCH), mt = mod_on ? Z(v, VZ_MOD_TYPE) : 0;
    int sync = mt == 4 && Z(v, VS_OSC(1, TYPE)) == 0;
    if (sync) for (int i = 0; i < N; i++) wrap[i] = 0.0f;
    int hb = osc_block(v, 1, P, lfo, env, b, 0, 0.0f, 0, 0, sync ? wrap : 0);
    if (!hb) for (int i = 0; i < N; i++) b[i] = 0.0f;
    PROF(1);
    int xmod = Z(v, VS_OSC(0, ANALOG_WAVEFORM)) == 13;
    const float *fm = (mt == 2 || xmod) && hb ? b : 0;
    float fmd = xmod ? 1.5f * (0.5f + ((float)Z(v, VS_OSC(0, PULSE_WIDTH)) + 63.0f) * (1.0f / 126.0f)) : 0.6f;
    int ha = osc_block(v, 0, P, lfo, env, a, fm, fmd, xmod, sync && hb ? wrap : 0, 0);
    if (!ha) for (int i = 0; i < N; i++) a[i] = 0.0f;
#ifdef VS_PC_TEST
    if (host_osc_off & 1) for (int i = 0; i < N; i++) a[i] = 0.0f;
    if (host_osc_off & 2) for (int i = 0; i < N; i++) b[i] = 0.0f;
#endif
    PROF(2);

    /* COSM blocks: #1 / #2 envelopes 9-12, LFO 3 / 4, matrix */
    float hz = 440.0f * fexp2((v->pitch - 69.0f) * (1.0f / 12.0f));
    for (int c = 0; c < 2; c++) {
        struct cosm *cs = &v->cs[c];
        if (!cs->type) continue;
        float mx[4] = { md[D_CSM1 + 11 * c], md[D_CSM1 + 11 * c + 1], md[D_CSM1 + 11 * c + 9], md[D_CSM1 + 11 * c + 10] };
        if (cs->type == 10 || cs->type == 11 || cs->type == 16) { mx[0] += P->cutoff; mx[1] += P->reso; }
        cosm_block(cs, env[8 + 2 * c], env[9 + 2 * c], lfo[2 + c], mx, v->note, hz);
    }
    PROF(3);
    int st = Z(v, VZ_STRUCTURE_TYPE);
    if (st == 1 && v->cs[0].type) cosm_run(&v->cs[0], a);
    if (st == 2) {
        if (v->cs[0].type) cosm_run(&v->cs[0], a);
        if (v->cs[1].type) cosm_run(&v->cs[1], b);
    }
    /* the modulator */
    float orig = (float)Z(v, VZ_MOD_ORIGINAL_LEVEL) * (1.0f / 127.0f);
    orig *= orig;                                       /* (v/127)^2: the OS's table at 0x8C3B2528 */
    switch (mt) {
    case 1:                                             /* RING (V-Synth OS 0x8C241AE0 / 0x8C1E4690): a * b / 2^31 in
                                                         * Roland's units (a saw at level 127 = +-6.42e8, ours +-1),
                                                         * plus OSC1 at the original level */
        for (int i = 0; i < N; i++) a[i] = 0.299f * a[i] * b[i] + orig * a[i];
        break;
    case 2: case 4: break;                              /* FM, OSC SYNC: OSC1 as modulated */
    case 3: {                                           /* ENV RING: OSC2's envelope sets OSC1's level */
        float at = 1.0f - fexp2(-1.4427f / (env_secs((float)Z(v, VZ_MOD_ATTACK_TIME)) * SR * 0.2f + 1.0f));
        float rl = 1.0f - fexp2(-1.4427f / (env_secs((float)Z(v, VZ_MOD_RELEASE_TIME)) * SR * 0.2f + 1.0f));
        float e = v->mod_env;
        for (int i = 0; i < N; i++) {
            float s = fabsf_(b[i]);
            e += (s > e ? at : rl) * (s - e);
            a[i] *= 2.0f * e;
        }
        v->mod_env = e;
        break;
    }
    default:
        for (int i = 0; i < N; i++) a[i] += b[i];
        break;
    }
    if (st == 0) {
        if (v->cs[0].type) cosm_run(&v->cs[0], a);
        if (v->cs[1].type) cosm_run(&v->cs[1], a);
    } else if (st == 1 && v->cs[1].type) cosm_run(&v->cs[1], a);
    PROF(4);

    /* TVA */
    float dk = (float)(v->note - 60) * (1.0f / 12.0f);
    float tva = Z(v, VZ_TVA_SWITCH) ? env[12] : (v->released ? 0.0f : 1.0f);
    float level = sq(clampf(((float)Z(v, VZ_TVA_LEVEL) + md[D_TVA_LVL]) * (1.0f / 127.0f), 0.0f, 1.0f)) * tva
                  * db((float)Z(v, VZ_TVA_LEVEL_KF) * 0.1f * dk * 6.0f)
                  * clampf(1.0f + ((float)Z(v, VZ_TVA_LEVEL_LFO_DEPTH) + md[D_TVA_LFO_LVL]) * (1.0f / 63.0f) * 0.5f * lfo[4], 0.0f, 2.0f)
                  * ch_volume * expression;
    float pan = ((float)Z(v, VZ_TVA_PAN) - 64.0f + md[D_TVA_PAN] + (float)Z(v, VZ_TVA_PAN_KF) * 0.1f * dk * 16.0f
                 + ((float)Z(v, VZ_TVA_PAN_LFO_DEPTH) + md[D_TVA_LFO_PAN]) * lfo[4]) * (1.0f / 127.0f) + 0.5f;
    pan = clampf(pan, 0.0f, 1.0f);
    int dead = (Z(v, VZ_TVA_SWITCH) ? v->env[12].stage == 4 : v->released)
               || (v->live > 4 && v->env[12].stage >= 2 && v->env[12].level < 0.0003f && Z(v, VZ_TVA_SWITCH));
    if (v->fading) level = 0.0f, dead = 1;
    float rev = clampf(((float)Z(v, VZ_REVERB_SEND_LEVEL) + md[D_REV_SEND]) * (1.0f / 127.0f), 0.0f, 1.0f) * P->reverb;
    float cho = clampf(((float)Z(v, VZ_CHORUS_SEND_LEVEL) + md[D_CHO_SEND]) * (1.0f / 127.0f), 0.0f, 1.0f) * P->chorus;
    float target[4] = { level * (1.0f - pan * pan), level * (1.0f - (1.0f - pan) * (1.0f - pan)), level * rev, level * cho };
    for (int c = 0; c < 4; c++) {
        float g = v->amp[c], step = (target[c] - g) * (1.0f / N);
        if (g != 0.0f || step != 0.0f)
            for (int i = 0; i < N; i++) { g += step; out[c][i] += a[i] * g; }
        v->amp[c] = target[c];
    }
    PROF(5);
    if (dead) v->z = 0;
}

static void load_meter(uint32_t ticks)
{
    if (ticks > load_peak) load_peak = ticks;
    uint32_t now = ticks * 100u / VA_BLOCK_TICKS;
    if (now > vs_cpu) vs_cpu = now;
    if (++load_blocks >= LOAD_BLOCKS) {
        vs_cpu = load_peak * 100u / VA_BLOCK_TICKS;
        load_peak = load_blocks = 0;
    }
}

static void panel_requests(void)
{
    if (vs_panic) {
        vs_panic = 0; preview_note = -1; all_off(1); bend = pressure = 0.0f;
        voice_limit = voice_setting; vs_ticks_peak = 0;
    }
    if (vs_voices != voice_setting) voice_setting = voice_limit = clampi(vs_voices, VS_MIN_VOICES, VS_MAX_VOICES);
    int ch = vs_channel ? vs_channel - 1 : 0;
    if (vs_preview && preview_note < 0) { preview_note = last_note; note_on(ch, preview_note, PREVIEW_VEL); }
    else if (!vs_preview && preview_note >= 0) { note_off(ch, preview_note); preview_note = -1; }
}

/* Time Trip: in TT pad mode, turning round the pad moves the waves (a turn = a beat; estimate) */
static void time_trip(void)
{
    int touched = vs_value[P_PAD_X] != 64 || vs_value[P_PAD_Y] != 64;
    tt_on = 0;
    if (!vs_ready || !vs_cur.c[VC_PAD_MODE] || !touched) { tt_speed = 0.0f; return; }
    float x = ((float)vs_value[P_PAD_X] - 64.0f) * (1.0f / 63.0f), y = ((float)vs_value[P_PAD_Y] - 64.0f) * (1.0f / 63.0f);
    /* the angle in turns, from an octant approximation of atan2 */
    float ax = fabsf_(x), ay = fabsf_(y), t = ax > ay ? ay / (ax + 1e-6f) : ax / (ay + 1e-6f);
    float an = 0.125f * t * (1.0f + 0.27f * (1.0f - t)) * 0.9f;
    if (ay > ax) an = 0.25f - an;
    if (x < 0.0f) an = 0.5f - an;
    if (y < 0.0f) an = 1.0f - an;
    float d = an - tt_angle;
    if (d > 0.5f) d -= 1.0f;
    if (d < -0.5f) d += 1.0f;
    tt_angle = an;
    /* a turn per beat = normal speed: turns per second * seconds per beat */
    float spd = d * BLOCK_RATE * 60.0f / tempo_bpm();
    tt_speed += (spd - tt_speed) * 0.1f;
    tt_on = 1;
}

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    vs_blocks++;
    drop_stale();
    panel_requests();
    time_trip();
    if (vs_ready && arp_on()) arp_tick();
#ifdef VS_PROFILE
    { extern volatile int vs_bench_state; void vs_bench_run(void);
      if (vs_ready && !vs_bench_state && vs_blocks > 1400) vs_bench_run(); }
    uint32_t q0 = va_timer();
    vs_prof2[0] += t0 - q0;
    vs_prof2[3]++;
#endif

    struct blockp P;
    P.cents = (float)((int)vs_value[P_TUNE] - 64) * 0.01f;     /* semitones; the transpose moves the key (start) */
    P.cutoff = (float)((int)vs_value[P_CUTOFF] - 64);
    P.reso = (float)((int)vs_value[P_RESO] - 64);
    P.attack = (float)((int)vs_value[P_ATTACK] - 64);
    P.release = (float)((int)vs_value[P_RELEASE] - 64);
    P.reverb = vs_value[P_RVTYPE] >= 2 ? (float)vs_value[P_RVSEND] * (1.0f / 64.0f) : 0.0f;
    P.chorus = vs_value[P_CHTYPE] >= 2 ? (float)vs_value[P_CHSEND] * (1.0f / 64.0f) : 0.0f;

    static float mix[4][N];
    int i, c, active = 0;
    for (c = 0; c < 4; c++) for (i = 0; i < N; i++) mix[c][i] = 0.0f;
    if (vs_ready)
        for (i = 0; i < VS_MAX_VOICES; i++)
            if (voices[i].z) { render_voice(&voices[i], &P, mix); active++; }
    vs_active = (uint8_t)active;
#ifdef VS_PROFILE
    uint32_t q1 = va_timer();
    vs_prof2[1] += q0 - q1;
#endif

    float vol = (float)vs_value[P_VOLUME] * (1.0f / 100.0f);
    float gain = vol * vol * GAIN;
    int out = vs_value[P_MFTYPE] && va_fx_mfx_active >= 0 ? VA_MFX_LEFT : VA_OUT_L;
    for (i = 0; i < N; i++) {
        for (c = 0; c < VA_BUS_CHANNELS; c++) bus[i][c] = 0.0f;
        bus[i][out] = sat(mix[0][i] * gain) * OUT_SCALE;
        bus[i][out + 1] = sat(mix[1][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_REVERB] = sat(mix[2][i] * gain) * OUT_SCALE;
        bus[i][VA_SEND_CHORUS] = sat(mix[3][i] * gain) * OUT_SCALE;
    }

    uint32_t t = va_ticks_since(t0);
#ifdef VS_PROFILE
    vs_prof2[2] += q1 - va_timer();
#endif
    vs_ticks = t;
    if (t > vs_ticks_peak) vs_ticks_peak = t;
    load_meter(t);
    if (t > CPU_HIGH && voice_limit > VS_MIN_VOICES) {
        vs_overloads++;
        if (voice_limit > active) voice_limit = active > VS_MIN_VOICES ? active : VS_MIN_VOICES;
        if (voice_limit > VS_MIN_VOICES) voice_limit--;
        steal();
    }
    vs_voice_limit = (uint8_t)voice_limit;
}

void instrument_init(void)
{
    for (int i = 0; i < VS_MAX_VOICES; i++) voices[i].z = 0;
    vs_params_init();
    vs_panel_init();
    va_tempo_use(own_tempo10);
}

int instrument_status(char *line) { (void)line; return 0; }
