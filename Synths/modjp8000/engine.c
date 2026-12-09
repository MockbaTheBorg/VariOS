/* Mod-JP8000 engine: voice allocation, MIDI and render. One voice runs at 88.2 kHz (dsp.h), its envelopes and
 * settings about every 10 ms (control.h), and the sum of the voices goes to 44.1 kHz through a half-band low pass. */
#include "jp.h"
#include "tempo.h"
#include "varios.h"
#include "remote.h"
#include "fx.h"
#include "dsp.h"
#include "control.h"

#define MFX_IN  1.0f            /* the multi-effect with its own dry (level 0) is at the level of the plain output (measured) */

#define TICK    441                     /* output frames: the original's control period, 10 ms */
/* A note's first settings are written at once, the first envelope step follows at the original's next 10 ms tick:
 * 1.4 to 7.6 ms later as measured. Here each voice has its own clock. */
#define FIRST   192
#define VOLUME  0x8000                  /* master x part level as the original has them */
#define LEVEL   128.0f                  /* output scale, fitted against a reference render */
#define SILENT  (1 << 18)               /* amplifier gain below which a finished voice stops */

volatile uint32_t jp_cpu;
volatile uint8_t jp_voice_limit = JP_MAX_VOICES, jp_active;

static struct voice {
    struct jp_dsp dsp;
    struct ctl_amp amp;
    struct ctl_flt flt;
    struct ctl_lfo lfo;
    struct ctl_pitch pitch;
    struct ctl_osc osc;
    int32_t inc, k2;                    /* the pitch last sent to the oscillators */
    uint8_t pw_base, pw_depth;          /* OSC 2 pulse width and its modulation */
    uint8_t shape_base, shape_depth;    /* the same for the shape of OSC 1 pulse, saw and triangle */
    uint8_t on, held, sustained, used, key, vel, vel_off, part;
    int32_t slide;                      /* portamento: the interval in cents at the note's start */
    uint16_t slide_left;                /* how much of it is left, 0x2000 = all */
    int8_t transposed;
    int due;                            /* output frames to the next control step */
    uint32_t age;
} voices[JP_MAX_VOICES], *cur;

static struct { int16_t bend; uint8_t sustain, wheel; } ctl;
static int part_due;
static uint32_t stamp, seen_loads, seen_edits;
static uint8_t previewing, bank, bank_lsb;
/* the two parts: the upper's patch is jp_patch, the lower's jp_patch_lo (a performance's) */
#define NHELD 16
static struct part_state {
    struct ctl_part_lfo lfo;
    struct voice *newest;               /* the voice last started: portamento begins at its pitch */
    struct { uint8_t key, vel; } keys[NHELD];    /* mono mode: the keys held down, the latest last */
    int nkeys;
} ps[2] = { { .lfo = { .random = 0xACE1 } }, { .lfo = { .random = 0x1CAE } } };
static const uint8_t *patch_of(int part) { return (const uint8_t *)(part ? jp_patch_lo : jp_patch); }
/* a performance's key mode decides what a key plays */
static int perf_mode(void) { return jp_perf[PF_MODE - 0x10]; }
/* Part detune (dual mode only): +-25 cents, the upper part one way and the lower the other */
static int detune_cents(int part)
{
    if (perf_mode() != MODE_DUAL) return 0;
    int d = jp_perf[PF_DETUNE - 0x10];
    d = d > 100 ? 100 : d;
    return part ? (51 - d) >> 1 : (d - 49) >> 1;
}
/* voices of a part: the original has 8, 2 to 6 of them in the upper part (voice assign); these are of up to 6 */
static int part_limit(int part)
{
    int total = jp_voice_limit < jp_voices ? jp_voice_limit : jp_voices;
    if (total < 1) total = 1;
    if (perf_mode() == MODE_SINGLE) return part ? 0 : total;
    int a = jp_perf[PF_VASSIGN - 0x10];
    a = a > 4 ? 4 : a;
    int lower = (total * (6 - a) + 3) >> 3;
    lower = lower < 1 ? 1 : lower > total - 1 ? total - 1 : lower;
    if (total < 2) return 1;
    return part ? lower : total - lower;
}

/* where the control code writes: a tag per setting (the original has sound chip addresses here) */
enum { AT_GAIN = 1, AT_GAIN_RATE, AT_CUT, AT_CUT_RATE, AT_RESO };

/* a setting of the control code: the target is value x 256, a glide rate is value / 16384 per sample */
static void jp_out(int helper, uint16_t addr, uint16_t value)
{
    if (helper != 1) return;
    struct jp_dsp *d = &cur->dsp;
    const int32_t word = (int32_t)(value & ~1) << 16;       /* the original's chip write drops bit 0 */
    if (addr == AT_GAIN) d->g_to = word;
    else if (addr == AT_GAIN_RATE) d->g_k = (int32_t)value << 18;
    else if (addr == AT_CUT) d->f_to = word;
    else if (addr == AT_CUT_RATE) d->f_k = (int32_t)value << 18;
    else if (addr == AT_RESO) d->q_to = word;
}

/* the part's LFOs from the patch; their phases run on. The patch is read as the control code does (an edit may change a byte while it does) */
static void lfo_setup(void)
{
    const struct ctl_mod m = { 0, 0, 0 };
    for (int p = 0; p < 2; p++) {
        const uint8_t *const PATCH = patch_of(p);
        struct ctl_part_lfo *l = &ps[p].lfo;
        l->wave = PATCH[J_L1WAVE] & 3;
        const uint16_t r1 = jp_tab->lfo1_rate[ctl_value(PATCH, J_L1RATE, m.vel, m.ctl, 0)];
        const uint16_t r2 = jp_tab->lfo2_rate[ctl_value(PATCH, J_L2RATE, m.vel, m.ctl, 0)];
        l->inc1 = (uint32_t)r1 << 16;
        l->inc2 = (uint32_t)r2 << 16;
        if (r1 == 0x8000) l->phase1 = l->wave ? 0 : 0x40000000u;
        if (r2 == 0x8000) l->phase2 = 0x40000000u;
    }
}

/* oscillators, filter and amplifier of a voice from the patch: at note on, and again when the patch changes */
static void voice_setup(struct voice *v)
{
    const uint8_t *const PATCH = patch_of(v->part);
    const int32_t key = v->key + v->transposed;
    const int32_t shift = PATCH[J_SHIFT] <= 4 ? PATCH[J_SHIFT] - 2 : 0;
    const int16_t cents = (int16_t)((key - 60) * 100 + shift * 1200 + detune_cents(v->part));
    const int sens = PATCH[J_VELSW];            /* the patch's velocity assignments are switched on */
    const struct ctl_mod m = { sens ? (int16_t)jp_tab->velocity[v->vel] : 0, sens ? (int16_t)jp_tab->velocity[v->vel_off] : 0, 0 };

    /* waveforms not written yet play as the Super Saw with both controls at 0 */
    const int wave1 = PATCH[J_WAVE1];
    v->dsp.wave1 = wave1 == JP1_TWM || wave1 == JP1_NOISE || wave1 == JP1_FEEDBACK || wave1 == JP1_PULSE || wave1 == JP1_SAW || wave1 == JP1_TRI ? (uint8_t)wave1 : JP1_SUPERSAW;
    ctl_osc_setup(&v->osc, PATCH, wave1 == JP1_SUPERSAW, &m, jp_tab);
    v->shape_base = (uint8_t)ctl_value(PATCH, J_CTL1, m.vel, m.ctl, 0);
    v->shape_depth = (uint8_t)ctl_value(PATCH, J_CTL2, m.vel, m.ctl, 0);
    v->inc = 0;                                 /* the next tick sends the oscillators their settings */
    v->dsp.wave2 = PATCH[J_WAVE2] <= JP_TRI ? PATCH[J_WAVE2] : JP_TRI;
    v->dsp.ring = PATCH[J_RING] != 0;
    if (PATCH[J_SYNC] && !v->dsp.sync) v->dsp.phm = v->dsp.ph[0];       /* the master phase runs with OSC 1 */
    v->dsp.sync = PATCH[J_SYNC] != 0;
    v->pw_base = (uint8_t)ctl_value(PATCH, J_O2CTL1, m.vel, m.ctl, 0);
    v->pw_depth = (uint8_t)ctl_value(PATCH, J_O2CTL2, m.vel, m.ctl, 0);

    struct ctl_pitch *p = &v->pitch;
    p->key = cents;
    p->dest = PATCH[J_DEST] <= 2 ? PATCH[J_DEST] : 0;
    p->cents2 = v->osc.cents2;
    p->lfo1_depth = (int16_t)jp_tab->plfo_depth[ctl_value(PATCH, J_OSCL1, m.vel, m.ctl, 1)];
    p->lfo2_depth = (int16_t)jp_tab->plfo_depth[ctl_value(PATCH, J_PITL2, m.vel, m.ctl, 1)];
    p->env_depth = (int16_t)jp_tab->penv_depth[ctl_value(PATCH, J_PENV, m.vel, m.ctl, 1)];
    p->attack = jp_tab->time[ctl_value(PATCH, J_PATK, m.vel, m.ctl, 0)];
    p->decay = jp_tab->time[ctl_value(PATCH, J_PDEC, m.vel, m.ctl, 0)];
    p->bend_up = (int16_t)(PATCH[J_BENDUP] * 100);
    p->xmod = jp_tab->xmod[ctl_value(PATCH, J_XMOD, m.vel, m.ctl, 0)];
    p->super_saw = v->dsp.wave1 == JP1_SUPERSAW;
    p->noise = v->dsp.wave1 == JP1_NOISE;
    /* the noise's filter: control 1 sets its offset from the note, control 2 its resonance */
    p->noise_cents = (int32_t)jp_tab->cutoff[v->shape_base] - 0x50C;
    p->noise_reso = jp_tab->reso[v->shape_depth];
    p->bend_down = (int16_t)(PATCH[J_BENDDN] * 100);
    v->lfo.fade_rate = jp_tab->fade_rate[ctl_value(PATCH, J_L1FADE, m.vel, m.ctl, 0)];

    v->flt.bend_up = (int16_t)(PATCH[J_BENDUP] * 100);
    v->flt.bend_down = (int16_t)(PATCH[J_BENDDN] * 100);
    ctl_flt_setup(&v->flt, PATCH, cents, &m, jp_tab);
    ctl_amp_setup(&v->amp, PATCH, v->flt.reso, VOLUME, PATCH[J_SLOPE], &m, jp_tab);
    v->amp.lfo1_off = PATCH[J_PAN];
    v->dsp.type = PATCH[J_FTYPE] <= 2 ? PATCH[J_FTYPE] : JP_LP;
    v->dsp.slope24 = PATCH[J_SLOPE] != 0;
}

static void tick(struct voice *v)
{
    cur = v;
    ctl_lfo_tick(&v->lfo, &ps[v->part].lfo, jp_tab->fade_curve);
    v->amp.lfo1 = v->flt.lfo1 = v->pitch.lfo1 = v->lfo.lfo1;
    v->amp.lfo2 = v->flt.lfo2 = v->pitch.lfo2 = v->lfo.lfo2;
    v->amp.fast = v->flt.fast = v->lfo.fast;
    v->amp.lfo2_amount = v->flt.lfo2_amount = v->pitch.lfo2_amount = ctl.wheel;
    v->flt.bend = v->pitch.bend = ctl.bend;
    ctl_amp_tick(&v->amp, jp_tab->glide_amp);
    ctl_flt_tick(&v->flt, jp_tab);
    int32_t inc, k2;
    uint16_t xmod;
    ctl_pitch_tick(&v->pitch, jp_tab, &inc, &k2, &xmod);
    v->dsp.xd_to = (int32_t)(xmod & ~1) << 8;
    if (v->pitch.noise) {
        v->dsp.nf_to = (int32_t)(v->pitch.out_cut & ~1) << 8;
        v->dsp.nd_to = (int32_t)(v->pitch.out_damp & ~1) << 8;
    }
    if (inc != v->inc || k2 != v->k2) {
        v->inc = inc;
        v->k2 = k2;
        jp_dsp_osc(&v->dsp, inc, v->osc.side, v->osc.detune, k2, v->osc.bal);
    }
    v->dsp.pw_to = (int32_t)(ctl_pulse_width(v->pw_base, v->pw_depth, v->lfo.lfo1) & ~1) << 8;
    const uint16_t shape = v->dsp.wave1 == JP1_TWM ? ctl_twm_shape(v->shape_base, v->shape_depth, v->lfo.lfo1)
                                                   : ctl_pulse_width(v->shape_base, v->shape_depth, v->lfo.lfo1);
    v->dsp.shape1_to = (int32_t)(shape & ~1) << 8;
    if (v->dsp.wave1 == JP1_FEEDBACK) {         /* delay of one period, the second tap and the feedback from the two controls (measured: words 0x4A, 0x73, 0x68) */
        const uint32_t x = inc > 0 ? ((0x80000000u / (uint32_t)inc) << 2) + (((0x80000000u % (uint32_t)inc) << 2) / (uint32_t)inc) : 0x7FFFFF;   /* 2^33 / step */
        v->dsp.fb_x_to = x > 0x7FFFFF ? 0x7FFFFF : (int32_t)x;
        const int c1 = v->shape_base, c2 = v->shape_depth;
        v->dsp.fb_c1_to = c1 == 127 ? 0x400000 : (c1 >> 1) * 66048 + (c1 & 1) * 32768;
        v->dsp.fb_e_to = c2 ? (int32_t)((((uint32_t)(c2 * (254 - c2)) * 33285u + 16384) >> 15) * 512) : -512;
    }
}

/* portamento, as the original: the interval to the old pitch runs out linearly, at a rate from the patch */
static void glide_set(struct voice *v, int32_t cents)
{
    v->slide = cents;
    v->slide_left = cents ? 0x2000 : 0;
    v->pitch.porta = cents;
    v->flt.key = (int16_t)cents;                /* the filter's key follow glides too */
}

static void glide_step(struct voice *v)
{
    if (!v->slide_left) return;
    const uint8_t *const PATCH = patch_of(v->part);
    const int sens = PATCH[J_VELSW];
    const struct ctl_mod m = { sens ? (int16_t)jp_tab->velocity[v->vel] : 0, sens ? (int16_t)jp_tab->velocity[v->vel_off] : 0, 0 };
    const int32_t left = v->slide_left - jp_tab->porta_rate[ctl_value(PATCH, J_PORTA, m.vel, m.ctl, 0) & 127];
    v->slide_left = (uint16_t)(left > 0 ? left : 0);
    v->pitch.porta = (v->slide * (int32_t)v->slide_left) >> 13;
    v->flt.key = (int16_t)v->pitch.porta;
}

/* the cents from the note a voice is at now to a new one */
static int32_t glide_from(const struct voice *old, int key)
{
    return (old->key - key) * 100 + old->pitch.porta;
}

/* The part's pan (0x14F90): a left and a right gain, 22784 each in the middle. Switch 1 = auto pan, LFO 1 moves it by the
 * amplifier's LFO 1 depth; 2 = manual pan, that knob places it. */
static void pan_gains(int p, float *left, float *right)
{
    const uint8_t *const PATCH = patch_of(p);
    const struct ctl_part_lfo *const part = &ps[p].lfo;
    int l = 64, r = 64;
    const int mode = PATCH[J_PAN];
    if (mode == 2) {
        l = r = ctl_value(PATCH, J_AMPL1, 0, 0, 0) & 127;
        if (l == 127) r = 127;
    }
    uint32_t a = jp_tab->pan_l[l], b = jp_tab->pan_r[r];
    if (mode == 1) {
        const int depth = (int16_t)jp_tab->amp_lfo[ctl_value(PATCH, J_AMPL1, 0, 0, 1) & 127];
        int32_t x = ((int32_t)part->lfo1 * depth >> 12) + 0x4000;
        x = x < 0 ? 0 : x > 0x8000 ? 0x8000 : x;
        const int i = x >> 8, f = x & 255;
        a = jp_tab->pan_l[i];
        b = jp_tab->pan_r[i];
        if (i < 128) {
            a += (uint32_t)(((int32_t)jp_tab->pan_l[i + 1] - (int32_t)a) * f >> 8);
            b += (uint32_t)(((int32_t)jp_tab->pan_r[i + 1] - (int32_t)b) * f >> 8);
        }
    }
    *left = (float)a * (1.0f / 22784.0f);
    *right = (float)b * (1.0f / 22784.0f);
}

static void release(struct voice *v)
{
    v->held = v->sustained = 0;
    if (v->amp.stage) v->amp.stage = 5;
    if (v->flt.stage) v->flt.stage = 5;
}

static void start(struct voice *v, int key, int velocity, int32_t cents);
static int glide_key = -1;              /* the arpeggiator: the next note glides from this key */
static void change(struct voice *v, int key);

static void forget(int p, int key)
{
    struct part_state *s = &ps[p];
    int n = 0;
    for (int i = 0; i < s->nkeys; i++)
        if (s->keys[i].key != key) s->keys[n++] = s->keys[i];
    s->nkeys = n;
}

/* the voice a part plays mono on: the first for the upper part, the last for the lower */
static struct voice *mono_voice(int p) { return &voices[p ? JP_MAX_VOICES - 1 : 0]; }

static void part_note_off(int p, int key, int velocity)
{
    const uint8_t *const PATCH = patch_of(p);
    struct part_state *s = &ps[p];
    if (PATCH[J_MONO]) {
        struct voice *v = mono_voice(p);
        forget(p, key);
        if (!v->on || !v->held || v->part != p || v->key != key) return;
        if (s->nkeys) {                         /* back to the key held before: legato slides there, else a new note */
            const int k = s->keys[s->nkeys - 1].key, vel = s->keys[s->nkeys - 1].vel;
            if (PATCH[J_LEGATO]) change(v, k);
            else start(v, k, vel, PATCH[J_PORTASW] ? glide_from(v, k) : 0);
            return;
        }
    }
    for (int i = 0; i < JP_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on || !v->held || v->part != p || v->key != key) continue;
        v->vel_off = (uint8_t)velocity;         /* the release times take the release velocity */
        voice_setup(v);
        if (ctl.sustain) { v->held = 0; v->sustained = 1; }
        else release(v);
    }
}

static void note_off(int key, int velocity)
{
    part_note_off(0, key, velocity);
    part_note_off(1, key, velocity);
}

/* a new note on a voice */
static void start(struct voice *v, int key, int velocity, int32_t cents)
{
    v->key = (uint8_t)key;
    v->vel = v->vel_off = (uint8_t)velocity;
    int t = (int)jp_value[P_TRANSPOSE] - 24 + (int)jp_perf[(v->part ? PF_LTRANS : PF_UTRANS) - 0x10] - 24;
    if (key + t < 0 || key + t > 127) t = 0;
    v->transposed = (int8_t)t;
    v->flt = (struct ctl_flt){ .stage = 2, .glide = 11, .addr_cut = AT_CUT, .addr_glide = AT_CUT_RATE, .addr_reso = AT_RESO };
    v->amp = (struct ctl_amp){ .stage = 2, .glide = 11, .addr_gain = AT_GAIN, .addr_glide = AT_GAIN_RATE };
    v->lfo = (struct ctl_lfo){ 0 };
    v->pitch = (struct ctl_pitch){ .stage = 2 };
    voice_setup(v);
    glide_set(v, cents);
    v->held = v->on = 1;
    v->sustained = 0;
    v->age = ++stamp;
    ps[v->part].newest = v;
    v->due = FIRST;
    tick(v);                                /* the first write */
    if (!v->used) {                         /* a voice never used has no filter history */
        v->dsp.f = v->dsp.f_to;
        v->dsp.q = v->dsp.q_to;
        v->used = 1;
    }
}

/* legato: the sounding note moves to another key, envelopes and LFOs running on */
static void change(struct voice *v, int key)
{
    const uint8_t *const PATCH = patch_of(v->part);
    const int32_t cents = PATCH[J_PORTASW] ? glide_from(v, key) : 0;
    v->key = (uint8_t)key;
    voice_setup(v);
    glide_set(v, cents);
}

static void part_note_on(int p, int key, int velocity)
{
    const uint8_t *const PATCH = patch_of(p);
    struct part_state *s = &ps[p];
    if (PATCH[J_MONO]) {
        struct voice *v = mono_voice(p);
        forget(p, key);
        const int overlap = s->nkeys > 0 && v->on && v->held && v->part == p;
        if (s->nkeys == NHELD) forget(p, s->keys[0].key);
        s->keys[s->nkeys].key = (uint8_t)key;
        s->keys[s->nkeys++].vel = (uint8_t)velocity;
        if (PATCH[J_LEGATO] && overlap) { change(v, key); return; }
        v->part = (uint8_t)p;
        /* legato slides between overlapping notes only */
        start(v, key, velocity, glide_key >= 0 ? (glide_key - key) * 100 : PATCH[J_PORTASW] && !PATCH[J_LEGATO] && s->newest ? glide_from(s->newest, key) : 0);
        return;
    }
    const int limit = part_limit(p);
    if (limit < 1) return;
    int busy = 0;
    for (int i = 0; i < JP_MAX_VOICES; i++) busy += voices[i].on && voices[i].part == p;
    /* a silent voice while the part's share allows one, else the part's oldest released one, else its oldest */
    const int own = busy >= limit;
    struct voice *v = 0;
    for (int pass = own ? 1 : 0; pass < 3 && !v; pass++)
        for (int i = 0; i < JP_MAX_VOICES; i++) {
            struct voice *c = &voices[i];
            if (own && c->part != p) continue;
            if (pass == 0 ? c->on : !c->on) continue;
            if (pass == 1 && (c->held || c->sustained)) continue;
            if (!v || c->age < v->age) v = c;
        }
    if (!v) return;
    v->part = (uint8_t)p;
    start(v, key, velocity, glide_key >= 0 ? (glide_key - key) * 100 : PATCH[J_PORTASW] && s->newest ? glide_from(s->newest, key) : 0);
}

/* a key of the keyboard: single plays the upper part, dual both, split the lower part below the split point */
static void note_on(int key, int velocity)
{
    if (!jp_ready) return;
    const int mode = perf_mode();
    if (mode == MODE_SPLIT) { part_note_on(key >= jp_perf[PF_SPLIT - 0x10] ? 0 : 1, key, velocity); return; }
    part_note_on(0, key, velocity);
    if (mode == MODE_DUAL) part_note_on(1, key, velocity);
}

/* The arpeggiator plays the parts of arp_mask (bit 0 upper, 1 lower); 4 = as the keys go (split: by the key). Single mode:
 * the upper part. Dual: the part the destination names, both for "Both". Split: the keys of the destination's side feed it
 * and the others play on, the original's left-hand arpeggio with the right hand free. */
static uint8_t arp_mask = 4;
static uint8_t via_arp[128];            /* the keys that went to the arpeggiator */

void jp_play(int key, int velocity, int from)
{
    glide_key = from;
    if (arp_mask == 4) note_on(key, velocity);
    else
        for (int p = 0; p < 2; p++)
            if (arp_mask >> p & 1) part_note_on(p, key, velocity);
    glide_key = -1;
}

void jp_stop(int key)
{
    if (arp_mask == 4) note_off(key, 64);
    else
        for (int p = 0; p < 2; p++)
            if (arp_mask >> p & 1) part_note_off(p, key, 64);
}

/* a key of the keyboard */
static void key_event(int key, int velocity, int on)
{
    if (!jp_value[P_ARP] && !via_arp[key]) {
        if (on) note_on(key, velocity); else note_off(key, velocity);
        return;
    }
    const int mode = perf_mode(), dest = jp_perf[PF_ARPDEST - 0x10] > 2 ? 2 : jp_perf[PF_ARPDEST - 0x10];
    int feed = 1;
    if (on) {
        if (mode == MODE_SPLIT) {
            const int p = key >= jp_perf[PF_SPLIT - 0x10] ? 0 : 1;
            feed = dest == 2 || dest == p;
            arp_mask = dest == 2 ? 4 : (uint8_t)(1 << dest);
        } else arp_mask = mode == MODE_DUAL ? (dest == 2 ? 3 : (uint8_t)(1 << dest)) : 1;
        via_arp[key] = (uint8_t)feed;
    } else feed = via_arp[key];
    if (feed) {
        jp_arp_key(key, on ? velocity : 0);
        if (!on) via_arp[key] = 0;
    } else if (on) note_on(key, velocity);
    else note_off(key, velocity);
}

static void all_off(int cut)
{
    for (int i = 0; i < JP_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on) continue;
        if (cut) { v->on = v->held = v->sustained = 0; v->dsp.g = v->dsp.g_to = 0; }
        else release(v);
    }
    for (int p = 0; p < 2; p++) ps[p].nkeys = 0;
    jp_arp_reset();
    if (cut) { ctl.sustain = 0; ps[0].newest = ps[1].newest = 0; }
}

static void refresh(void)
{
    lfo_setup();
    for (int i = 0; i < JP_MAX_VOICES; i++)
        if (voices[i].on) voice_setup(&voices[i]);
}

/* the patch byte each controller writes, with the value as it is (measured on the original) */
static const uint8_t cc_byte[][2] = {
    { 4, 0x1F }, { 5, 0x46 }, { 7, 0x33 }, { 8, 0x17 }, { 12, 0x40 }, { 13, 0x41 }, { 16, 0x11 }, { 17, 0x13 },
    { 18, 0x19 }, { 19, 0x2C }, { 20, 0x12 }, { 21, 0x23 }, { 22, 0x1A }, { 23, 0x2D }, { 24, 0x35 }, { 25, 0x1B },
    { 26, 0x1C }, { 27, 0x1D }, { 28, 0x31 }, { 29, 0x32 }, { 30, 0x2B }, { 31, 0x38 }, { 70, 0x16 }, { 71, 0x2A },
    { 72, 0x39 }, { 73, 0x36 }, { 74, 0x29 }, { 75, 0x37 }, { 76, 0x20 }, { 77, 0x24 }, { 78, 0x25 }, { 79, 0x26 },
    { 80, 0x34 }, { 81, 0x2E }, { 82, 0x2F }, { 83, 0x30 }, { 92, 0x3B }, { 93, 0x3E }, { 94, 0x42 }, { 95, 0x3C },
};

static void control(int cc, int v)
{
    switch (cc) {
    case 0: bank = (uint8_t)v; return;
    case 32: bank_lsb = (uint8_t)v; return;
    case 1: ctl.wheel = (uint8_t)(v == 127 ? 128 : v); return;
    case 64:
        ctl.sustain = v >= 64;
        if (!ctl.sustain)
            for (int i = 0; i < JP_MAX_VOICES; i++)
                if (voices[i].on && voices[i].sustained) release(&voices[i]);
        return;
    case 120: all_off(1); return;
    case 123: all_off(0); return;
    }
    if (cc == 65) { jp_patch_byte(J_PORTASW, v >= 64); return; }
    for (unsigned i = 0; i < sizeof cc_byte / sizeof cc_byte[0]; i++)
        if (cc_byte[i][0] == cc) { jp_patch_byte(cc_byte[i][1], v); return; }
}

void instrument_midi(const uint8_t *m)
{
    uint8_t st = m[0];
    if (st == 0x01) {
        if (va_remote_midi(m)) va_midi_consume = 1;
        else {
            const struct va_sysex *s = (const struct va_sysex *)(uintptr_t)va_midi_ext;
            jp_sysex(s->data, s->len);
        }
        return;
    }
    if (st < 0x80 || st >= 0xF0) return;
    va_midi_consume = 1;
    if (jp_channel && (st & 15) != jp_channel - 1) return;
    switch (st & 0xF0) {
    case 0x90:
        key_event(m[1], m[2], m[2] != 0);
        return;
    case 0x80:
        key_event(m[1], m[2], 0);
        return;
    case 0xB0: control(m[1], m[2]); return;
    case 0xC0: {                            /* bank select MSB 80: the user patches; else the presets */
        if (bank_lsb == 1) {                    /* CC 32: 0 presets, 1 performances, 2 user patches, 3 the bank file loaded (as the other synths); MSB 80 is the original's user bank */
            if (m[1] >= JP_NPERF) return;
            jp_panic = 1;
            jp_select_perf(m[1]);
            return;
        }
        if (bank_lsb == 3 && jp_bank_cur < 0) { jp_bank_request(0); return; }       /* no bank file loaded yet: the first, which plays its first patch */
        const int s = (bank_lsb == 3 ? JP_BANK_BASE : bank == 80 || bank_lsb == 2 ? JP_NPATCHES : 0) + m[1];
        if (jp_ready && !jp_sound_used(s)) return;
        jp_panic = 1;
        jp_select(s);
        return;
    }
    case 0xE0: {
        const int raw = (m[1] | m[2] << 7) - 8192;
        ctl.bend = (int16_t)(raw == 8191 ? 8192 : raw);     /* the top of the travel counts as the full range */
        return;
    }
    }
}

/* half-band low pass, 31 taps (Kaiser 6): the odd offsets in Q31; the centre is 1/2 */
static const int32_t half_band[8] = { 675221660, -204000237, 100049234, -52078813, 25746314, -11185672, 3796148, -677723 };
static int32_t mix[2][JP_BLOCK], dec[2][30 + JP_BLOCK];
static uint32_t peak_ticks, peak_ms;

void instrument_render(va_bus_t bus)
{
    uint32_t t0 = va_timer();
    if (!jp_ready) return;
    if (jp_panic || jp_loads != seen_loads) {
        jp_panic = 0;
        seen_loads = jp_loads;
        all_off(1);
        lfo_setup();
    }
    if (jp_edits != seen_edits) {
        seen_edits = jp_edits;
        refresh();
    }
    if (jp_preview != previewing) {
        previewing = jp_preview;
        if (previewing) note_on(60, 100); else note_off(60, 64);
    }

    static uint8_t arp_on;
    if (arp_on != jp_value[P_ARP]) {            /* switching it ends what plays */
        arp_on = jp_value[P_ARP];
        all_off(0);
    }
    jp_arp_block();

    if ((part_due -= VA_BLOCK_FRAMES) <= 0) {
        part_due += TICK;
        ctl_part_lfo_tick(&ps[0].lfo);
        ctl_part_lfo_tick(&ps[1].lfo);
    }

    int active = 0, part_active[2] = { 0, 0 };
    for (int p = 0; p < 2; p++)
        for (int i = 0; i < JP_BLOCK; i++) mix[p][i] = 0;
    for (int i = 0; i < JP_MAX_VOICES; i++) {
        struct voice *v = &voices[i];
        if (!v->on) continue;
        if ((v->due -= VA_BLOCK_FRAMES) <= 0) {
            v->due += TICK;
            glide_step(v);
            tick(v);
            if (!v->amp.stage && v->dsp.g < SILENT) { v->on = v->held = v->sustained = 0; continue; }
        }
        active++;
        part_active[v->part]++;
        jp_dsp_block(&v->dsp, mix[v->part]);
    }
    jp_active = (uint8_t)active;

    /* each part has its own tone control, pan and filter to 44.1 kHz; the effects take the sum */
    static uint32_t tail[2];
    static struct jp_tone tone[2];
    static int bass[2] = { 64, 64 }, treble[2] = { 64, 64 };
    static float left[2] = { 1.0f, 1.0f }, right[2] = { 1.0f, 1.0f };
    for (int p = 0; p < 2; p++) {
        if (part_active[p]) tail[p] = 32;       /* the tone control rings on a little */
        if (!tail[p]) continue;
        tail[p]--;
        const volatile uint8_t *const pat = p ? jp_patch_lo : jp_patch;
        if (bass[p] != pat[J_BASS] || treble[p] != pat[J_TREBLE]) {
            if (bass[p] == 64 && treble[p] == 64) tone[p].x1 = tone[p].y1 = tone[p].u1 = tone[p].u2 = tone[p].y2 = 0;
            bass[p] = pat[J_BASS];
            treble[p] = pat[J_TREBLE];
            jp_tone_set(&tone[p], bass[p] & 127, treble[p] & 127);
        }
        if (bass[p] != 64 || treble[p] != 64) jp_tone_block(&tone[p], mix[p]);
        else for (int i = 0; i < JP_BLOCK; i++) mix[p][i] = jp_bus(mix[p][i]);
        int32_t *const d = dec[p];
        for (int i = 0; i < JP_BLOCK; i++) d[30 + i] = mix[p][i];
        const float gain = LEVEL * (float)jp_value[P_VOLUME] * (1.0f / 100.0f);
        const float chorus = (float)jp_send_chorus * (1.0f / 4096.0f), delay = (float)jp_send_delay[p] * (1.0f / 4096.0f);
        float left_to, right_to;
        pan_gains(p, &left_to, &right_to);
        for (int i = 0; i < VA_BLOCK_FRAMES; i++) {
            const int32_t *x = &d[2 * i + 15];
            int32_t y = 0;
            for (int k = 0; k < 8; k++) y += jp_mh(x[2 * k + 1] + x[-2 * k - 1], half_band[k]);
            float out = (float)((x[0] >> 1) + (y << 1)) * gain;
            out = out > VA_LEVEL_MAX ? VA_LEVEL_MAX : out < -VA_LEVEL_MAX ? -VA_LEVEL_MAX : out;
            left[p] += (left_to - left[p]) * (1.0f / 256.0f);         /* the chip's glide, 1/512 a sample at 88.2 kHz */
            right[p] += (right_to - right[p]) * (1.0f / 256.0f);
            const float l = out * left[p], r = out * right[p];       /* a side is up to 1.44 times the middle */
            const float cl = l > VA_LEVEL_MAX ? VA_LEVEL_MAX : l < -VA_LEVEL_MAX ? -VA_LEVEL_MAX : l;
            const float cr = r > VA_LEVEL_MAX ? VA_LEVEL_MAX : r < -VA_LEVEL_MAX ? -VA_LEVEL_MAX : r;
            if (jp_mfx_wanted >= 0 && va_fx_mfx_active >= 0) {  /* through the multi-effect, which ends in the outputs */
                bus[i][VA_MFX_LEFT] += cl * MFX_IN * jp_mfx_gain;
                bus[i][VA_MFX_RIGHT] += cr * MFX_IN * jp_mfx_gain;
                bus[i][VA_OUT_L] += cl * jp_dry_gain;
                bus[i][VA_OUT_R] += cr * jp_dry_gain;
            } else {
                bus[i][VA_OUT_L] += cl;
                bus[i][VA_OUT_R] += cr;
            }
            bus[i][VA_SEND_CHORUS] += out * chorus;
            bus[i][VA_SEND_REVERB] += out * delay;
        }
        for (int i = 0; i < 30; i++) d[i] = d[JP_BLOCK + i];
    }

    /* voices the CPU can carry: down when a block takes too long, up again slowly */
    uint32_t t = va_ticks_since(t0);
    if (t > peak_ticks) peak_ticks = t;
    if (t > VA_BLOCK_TICKS * 85u / 100u && active > 1) {
        jp_voice_limit = (uint8_t)(active - 1);
        struct voice *q = 0;
        for (int i = 0; i < JP_MAX_VOICES; i++) {
            struct voice *v = &voices[i];
            if (v->on && (!q || (v->held < q->held) || (v->held == q->held && v->age < q->age))) q = v;
        }
        if (q) q->on = q->held = q->sustained = 0;
    }
    uint32_t now = va_ms();
    if (now - peak_ms >= 500) {
        peak_ms = now;
        jp_cpu = peak_ticks * 100u / VA_BLOCK_TICKS;
        if (jp_cpu < 60 && jp_voice_limit < jp_voices) jp_voice_limit++;
        if (jp_voice_limit > jp_voices) jp_voice_limit = jp_voices;
        peak_ticks = 0;
    }
}

void instrument_init(void)
{
    va_tempo_use();
    jp_voice_limit = jp_voices = JP_MAX_VOICES;
    for (int v = 0; v < JP_MAX_VOICES; v++) {               /* Super Saw phases and noise sequences start apart */
        for (int i = 0; i < 7; i++) voices[v].dsp.ph[i] = (uint32_t)(i + 7 * v + 1) * 0x9E3779B9u;
        voices[v].dsp.nx = (int32_t)((uint32_t)(v + 1) * 0x9E3779B9u) >> 9;
    }
    jp_panel_init();
}
