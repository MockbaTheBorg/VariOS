/* The JP-8000's control routines, written from its firmware 1.05: envelopes, cutoff, level and the note setup of
 * filter, amplifier and oscillators. A tick runs about every 10 ms per voice. Values and widths are the original's, so
 * that its tables (JP8000.DAT) give its numbers. A tick hands each new setting to jp_out(). */
#ifndef JP_CONTROL_H
#define JP_CONTROL_H

#include <stdint.h>
#include "control_tables.h"

static void jp_out(int helper, uint16_t addr, uint16_t value);
#define CTL_OUT jp_out

/* fixed-point products of the firmware (0x158A0-0x15ACE) */
static inline int32_t muls(int16_t a, int16_t b) { return (int32_t)a * b; }
static inline uint16_t mulu_sh(uint16_t a, uint16_t b, int sh) { return (uint16_t)(((uint32_t)a * b) >> sh); }

/* ---- amplifier envelope and level (0x1C68E) ---- */
struct ctl_amp {                    /* firmware voice record offsets */
    uint8_t stage;                  /* 32: 2 attack, 3 decay, 4 sustain, 5 release, else silent */
    uint8_t glide;                  /* 35: index of the last glide rate sent to the chip */
    int16_t lfo1_depth, lfo2_depth; /* 8C, 8E */
    uint16_t level;                 /* 90 */
    uint16_t attack, decay, sustain, release;   /* 92, 94, 96, 98: rates per tick, sustain level */
    uint16_t env;                   /* A2: 0 .. 0x4000 */
    int16_t lfo1, lfo2;             /* A4, A6 */
    uint8_t lfo1_off;               /* AE */
    uint8_t lfo2_amount;            /* AF */
    uint8_t fast;                   /* B3 */
    uint16_t addr_gain, addr_glide; /* C0, C2: chip addresses */
};

/* rates above 0x1300 are not stepped here: the stage ends at once and the chip's glide shapes it (this table) */
static inline int8_t amp_fast_index(uint16_t rate)
{
    if (rate == 0x2000) return 0;
    if (rate > 0x1E00) return 1;
    if (rate > 0x1C00) return 2;
    if (rate > 0x1A00) return 3;
    if (rate > 0x1900) return 4;
    if (rate > 0x1800) return 5;
    if (rate > 0x1600) return 6;
    if (rate > 0x1500) return 7;
    if (rate > 0x1400) return 8;
    return 9;
}
static inline uint16_t amp_step(uint16_t distance, uint16_t rate)
{
    const uint16_t s = mulu_sh(distance, rate, 13);
    return s ? s : 1;
}

/* glide_tab: ROM 0x6B8F6, 14 words. Returns 1 when the voice has just become free (firmware 0x7754). */
static int ctl_amp_tick(struct ctl_amp *v, const uint16_t *glide_tab)
{
    int freed = 0;
    int8_t glide = (int8_t)v->glide;
    int32_t level = v->level, mod = 0;
    uint16_t env;

    if (!v->lfo1_off && v->lfo1_depth) {
        mod = muls(v->lfo1, v->lfo1_depth) >> 14;
        if (v->fast) {
            if (glide > 2 && glide <= 11) glide = 2;
        } else if (glide == 11)
            glide = 10;
    }
    if (v->lfo2_depth && v->lfo2_amount) {
        mod += (int32_t)((int64_t)(int16_t)(muls(v->lfo2, v->lfo2_depth) >> 14) * v->lfo2_amount >> 7);
        if (glide == 11) glide = 10;
    }
    level += muls((int16_t)mod, (int16_t)level) >> 12;
    level = level < 0 ? 0 : level > 0x7FFF ? 0x7FFF : level;

    int8_t next = glide;
    switch (v->stage) {
    case 2:                                                 /* attack: toward 0x5000, stop at 0x4000 */
        env = v->env;
        if (v->attack > 0x1300) {
            env = 0x4000;
            next = amp_fast_index(v->attack);
        } else {
            env = (uint16_t)(env + amp_step((uint16_t)(0x5000 - env), v->attack));
            if (env > 0x4000) env = 0x4000;
            if (v->attack > 0x600) next = 10;
        }
        if (env == 0x4000) v->stage = 3;
        break;
    case 3:                                                 /* decay toward the sustain level */
        env = v->env;
        if (env <= v->sustain) {
            env = v->sustain;
            v->stage = 4;
        } else if (v->decay > 0x1300) {
            env = v->sustain;
            next = amp_fast_index(v->decay);
        } else {
            const uint16_t s = amp_step((uint16_t)(env - v->sustain), v->decay);
            env = env > s ? (uint16_t)(env - s) : 0;
            if (v->decay > 0x600) next = 10;
        }
        break;
    case 4:
        env = v->sustain;
        break;
    case 5:                                                 /* release */
        env = v->env;
        if (v->release > 0x1300) {
            env = 0;
            next = amp_fast_index(v->release);
        } else {
            const uint16_t s = amp_step(env, v->release);
            env = env > s ? (uint16_t)(env - s) : 0;
            if (v->release > 0x600) next = 10;
        }
        if (!env) {
            v->stage = 0;
            freed = 1;
        }
        break;
    default:
        env = 0;
        break;
    }
    v->env = env;
    const uint16_t gain = mulu_sh((uint16_t)level, env, 14);
    if (next < glide && glide < 12) glide = next;

    if (glide == 10) {
        CTL_OUT(1, v->addr_glide, 0x20);
        CTL_OUT(1, v->addr_gain, gain);
        glide = 11;
    } else if (v->stage == 2) {                             /* attack: the rate is held for two further ticks */
        if (glide < 12) {
            CTL_OUT(1, v->addr_glide, glide_tab[glide]);
            CTL_OUT(1, v->addr_gain, gain);
            if (glide == 0) glide = 11;
            else if (glide != 11) glide = 13;
        } else if (glide == 12)
            glide = 11;
        else if (glide == 13)
            glide = 12;
    } else {
        CTL_OUT(1, v->addr_glide, glide_tab[glide]);
        CTL_OUT(1, v->addr_gain, gain);
        glide = 11;
    }
    v->glide = (uint8_t)glide;
    return freed;
}

/* ---- LFOs of a part (in the main loop at 0x14E32), one step a tick ---- */
struct ctl_part_lfo {
    uint32_t phase1, inc1, phase2, inc2;    /* part record 9E, A2, A6, AA */
    uint8_t wave;                           /* 90: triangle, saw, square, sample and hold */
    uint8_t fast;                           /* 8F: LFO 1 has just jumped */
    int16_t lfo1, lfo2;                     /* 24, 26: -0x4000 .. 0x4000 */
    uint16_t random;
};
static inline int16_t lfo_triangle(uint32_t phase)
{
    const uint16_t x = (uint16_t)(phase >> 16);
    return (int16_t)(x <= 0x4000 || x >= 0xC000 ? x : 0x8000 - x);
}
/* the generator of sample and hold (0x1574C) */
static inline uint16_t lfo_random(uint16_t x)
{
    for (int i = 0; i < 8; i++) x = (uint16_t)(x << 1 | (((x >> 14) ^ x) & 1));
    return x;
}
static void ctl_part_lfo_tick(struct ctl_part_lfo *p)
{
    const uint32_t was = p->phase1, now = was + p->inc1;
    p->phase1 = now;
    switch (p->wave) {
    case 0:
        p->fast = 0;
        p->lfo1 = lfo_triangle(now);
        break;
    case 1:
        p->fast = (was & 0x80000000u) && !(now & 0x80000000u);
        p->lfo1 = (int16_t)-((int16_t)(uint16_t)((now >> 16) - 0x8000) / 2);
        break;
    case 2:
        p->fast = ((was ^ now) & 0x80000000u) != 0;
        p->lfo1 = now & 0x80000000u ? -0x4000 : 0x4000;
        break;
    case 3:
        p->fast = ((was ^ now) & 0x80000000u) != 0;
        if (p->fast) {
            p->random = lfo_random(p->random);
            p->lfo1 = (int16_t)(uint16_t)(p->random - 0x4000);
        }
        break;
    default:
        p->fast = 0;
        break;
    }
    p->phase2 += p->inc2;
    p->lfo2 = lfo_triangle(p->phase2);
}

/* ---- LFO fade-in per voice (0x17AF8) ---- */
struct ctl_lfo {
    uint16_t fade, fade_pos, fade_rate;     /* 9C, A8, AA */
    int16_t lfo1, lfo2;                     /* A4, A6 */
    uint8_t fast;                           /* B3 */
};
/* table read with 8-bit interpolation (0x159B0) */
static inline uint16_t interp8(const uint16_t *tab, uint16_t x)
{
    const uint16_t a = tab[x >> 8];
    return (uint16_t)(a + (uint16_t)((int32_t)(int16_t)(tab[(x >> 8) + 1] - a) * (x & 0xFF) >> 8));
}
static void ctl_lfo_tick(struct ctl_lfo *v, const struct ctl_part_lfo *p, const uint16_t *fade_tab)
{
    if (v->fade < 0x4000) {
        uint16_t f = 0x4000;
        if (v->fade_pos < 0x4000) {
            v->fade_pos = (uint16_t)(v->fade_pos + v->fade_rate);
            if (v->fade_pos > 0x4000) v->fade_pos = 0x4000;
            f = interp8(fade_tab, v->fade_pos);
        }
        v->fade = f;
        v->lfo1 = (int16_t)(muls(p->lfo1, (int16_t)f) >> 14);
    } else
        v->lfo1 = p->lfo1;
    v->lfo2 = p->lfo2;
    v->fast = p->fast;
}

/* ---- filter envelope, cutoff and resonance (0x1D3D4) ---- */
struct ctl_flt {
    uint8_t voice;                          /* 20 */
    uint8_t stage, glide;                   /* 31, 34 */
    int16_t bend, bend_up, bend_down;       /* B0, 3A, 3C */
    int16_t key, key_follow;                /* 72, AC */
    int32_t base;                           /* 78: cutoff in cents */
    uint16_t reso;                          /* 7C */
    int16_t lfo1_depth, lfo2_depth, env_depth;          /* 7E, 80, 82 */
    uint16_t attack, decay, sustain, release;           /* 84, 86, 88, 8A */
    uint16_t env;                           /* A0 */
    int16_t lfo1, lfo2;                     /* A4, A6 */
    uint8_t lfo2_amount, fast, mode_change; /* AF, B3, B5 */
    uint16_t addr_cut, addr_glide, addr_reso;           /* C4, C6, C8 */
};
static void ctl_flt_tick(struct ctl_flt *v, const struct jp_tables *t)
{
    if (v->mode_change == 1) CTL_OUT(0, t->mode_addr[v->voice], 0x40);
    else if (v->mode_change == 3) CTL_OUT(0, t->mode_addr[v->voice], 0x7000);

    int32_t cents;
    {
        const int32_t b = muls(v->bend, v->bend >= 0 ? v->bend_up : v->bend_down) >> 13;
        cents = muls((int16_t)(b + v->key), v->key_follow) >> 6;
    }
    int8_t glide = (int8_t)v->glide;
    if (v->lfo1_depth) {
        cents += muls(v->lfo1, v->lfo1_depth) >> 14;
        if (v->fast) {
            if (glide > 2 && glide <= 11) glide = 2;
        } else if (glide == 11)
            glide = 10;
    }
    if (v->lfo2_depth) {
        cents += muls((int16_t)(muls(v->lfo2, v->lfo2_depth) >> 14), v->lfo2_amount) >> 7;
        if (glide == 11) glide = 10;
    }

    int8_t next = glide;
    uint16_t env;
    switch (v->stage) {
    case 2:
        env = v->env;
        if (v->attack > 0x1300) {
            env = 0x4000;
            next = amp_fast_index(v->attack);
        } else {
            env = (uint16_t)(env + amp_step((uint16_t)(0x5000 - env), v->attack));
            if (env > 0x4000) env = 0x4000;
            if (v->attack > 0x600) next = 10;
        }
        if (env == 0x4000) v->stage = 3;
        break;
    case 3:
        if (v->sustain >= v->env)           /* (the amplifier's decay also moves to stage 4 here; the filter's not) */
            env = v->sustain;
        else {
            env = v->env;
            if (v->decay > 0x1300) {
                env = v->sustain;
                next = amp_fast_index(v->decay);
            } else {
                const uint16_t s = amp_step((uint16_t)(env - v->sustain), v->decay);
                env = env > s ? (uint16_t)(env - s) : 0;
                if (v->decay > 0x600) next = 10;
            }
            if (env == v->sustain) v->stage = 4;
        }
        break;
    case 4:
        env = v->sustain;
        break;
    case 5:
        env = v->env;
        if (v->release > 0x1300) {
            env = 0;
            next = amp_fast_index(v->release);
        } else {
            const uint16_t s = amp_step(env, v->release);
            env = env > s ? (uint16_t)(env - s) : 0;
            if (v->release > 0x600) next = 10;
        }
        if (!env) v->stage = 0;
        break;
    default:
        env = 0;
        break;
    }
    v->env = env;
    if (v->env_depth) {
        cents += muls((int16_t)env, v->env_depth) >> 14;
        if (next < glide && glide < 12) glide = next;
    }
    cents += v->base;

    /* cents to the chip's cutoff coefficient: 1200 to the octave, two tables inside it */
    int32_t octave = cents / 1200, rest = cents % 1200;
    if (rest < 0) {
        octave -= 1;
        rest += 1200;
    }
    const int32_t m = (int32_t)(((uint32_t)t->exp_hi[rest >> 8] * t->exp_lo[rest & 0xFF]) >> 12) >> 9;
    const int s = (int8_t)octave;
    int32_t cut = s >= 0 ? (int32_t)((uint32_t)m << s) : m >> -s;
    cut = cut > 0x7FFF ? 0x7FFF : cut < 0x21 ? 0x21 : cut;

    int32_t reso = v->reso;
    if (cut <= 0x3B3D) {                    /* low cutoffs: more damping */
        reso = muls((int16_t)((0x9496 - (cut >> 2)) >> 1), (int16_t)v->reso) >> 14;
        if (reso >= 0x4000) reso = 0x4000;
    }

    int write = 0;
    uint16_t rate = 0;
    if (glide == 10) {
        write = 1;
        rate = 0x20;
        glide = 11;
    } else if (v->stage == 2) {
        if (glide < 12) {
            write = 1;
            rate = t->glide_flt[glide];
            if (glide == 0) glide = 11;
            else if (glide != 11) glide = 13;
        } else if (glide == 12)
            glide = 11;
        else if (glide == 13)
            glide = 12;
    } else {
        write = 1;
        rate = t->glide_flt[glide];
        glide = 11;
    }
    if (write) {
        CTL_OUT(1, v->addr_glide, rate);
        CTL_OUT(1, v->addr_cut, (uint16_t)cut);
        CTL_OUT(1, v->addr_reso, (uint16_t)reso);
    }
    v->glide = (uint8_t)glide;
}

/* ---- note setup of amplifier and filter from the patch (0x1CA3E, 0x1CB48, 0x1DB86, 0x1DC60) ----
 * patch[] is the firmware's patch image, offsets as the SysEx patch addresses; its assignment depths lie above them. */
/* The patch value as the two controllers move it (0x65B0; 0x65F8 for the bipolar ones). vel: voice record 36 (38 for the
 * release times); ctl: the part's controller position (0x2063BE). The depths are bytes around 127 = none. */
struct ctl_mod { int16_t vel, vel_off, ctl; };
static inline int ctl_value(const uint8_t *patch, int p, int16_t vel, int16_t ctl, int bipolar)
{
    /* where the two depths of parameter p lie differs by group */
    const int d = p <= 0x13 ? 0x63 : p <= 0x17 ? 0x61 : p <= 0x1D ? 0x60 : p <= 0x20 ? 0x5F : p <= 0x26 ? 0x5D : 0x5B;
    /* portamento time has its own two places (0x656A) */
    const uint8_t a = p == 0x46 ? patch[0x9B] : patch[p + d], b = p == 0x46 ? patch[0x72] : patch[p + d - 0x2A];
    if (a == 0x7F && b == 0x7F) return patch[p];
    const int16_t sum = (int16_t)(muls((int8_t)(a + 0x81), vel) + muls((int8_t)(b + 0x81), ctl));
    const int r = (int16_t)((sum >> 7) + patch[p]);
    const int lo = bipolar && patch[p] >= 0x40 ? 0x40 : 0, hi = bipolar && patch[p] < 0x40 ? 0x40 : 0x7F;
    return r < lo ? lo : r > hi ? hi : r;
}

/* key_cents: voice record 40 */
static void ctl_flt_setup(struct ctl_flt *v, const uint8_t *patch, int16_t key_cents, const struct ctl_mod *m,
                          const struct jp_tables *t)
{
#define V(p) ctl_value(patch, p, m->vel, m->ctl, 0)
#define B(p) ctl_value(patch, p, m->vel, m->ctl, 1)
#define R(p) ctl_value(patch, p, m->vel_off, m->ctl, 0)
    v->key_follow = (int16_t)t->key_follow[V(0x2B)];
    v->base = (int16_t)t->cutoff[V(0x29)] + (muls(key_cents, v->key_follow) >> 6);
    v->reso = t->reso[V(0x2A)];
    v->lfo1_depth = (int16_t)t->flt_lfo[B(0x2C)];
    v->lfo2_depth = (int16_t)t->flt_lfo[B(0x2D)];
    v->env_depth = (int16_t)t->flt_depth[B(0x2E)];
    v->attack = t->time[V(0x2F)];
    v->decay = t->time[V(0x30)];
    v->sustain = t->flt_sustain[V(0x31)];
    v->release = t->time[R(0x32)];
}

/* volume: the product of the master and part levels (0x686E); run after ctl_flt_setup (it uses the resonance).
 * slope24: voice record B4, the slope switch (patch 28) as it was when the filter setup (0x1DB86) last ran */
static void ctl_amp_setup(struct ctl_amp *v, const uint8_t *patch, uint16_t reso, uint16_t volume, int slope24,
                          const struct ctl_mod *m, const struct jp_tables *t)
{
    v->lfo1_depth = (int16_t)t->amp_lfo[B(0x34)];
    v->lfo2_depth = (int16_t)t->amp_lfo[B(0x35)];
    uint32_t x = ((uint32_t)volume * t->level[V(0x33)]) >> 16;
    x = (uint16_t)((x * t->bal_gain[V(0x17)]) >> 13);
    const uint16_t comp = slope24 ? 0x2000 : t->reso_comp[reso / 0x80];     /* -12 dB slope: by resonance */
    v->level = (uint16_t)((x * comp) >> 13);
    v->attack = t->time[V(0x36)];
    v->decay = t->time[V(0x37)];
    v->sustain = t->level[V(0x38)] >> 1;
    v->release = t->time[R(0x39)];
}

#undef V
#undef B
#undef R

/* the level product of 0x686E: four 16-bit gains, each step (a x b x 2) >> 16 */
static inline uint16_t ctl_volume(uint16_t a, uint16_t b, uint16_t c, uint16_t d)
{
    uint16_t x = (uint16_t)(((uint32_t)a * b) >> 15);
    x = (uint16_t)(((uint32_t)x * c) >> 15);
    return (uint16_t)(((uint32_t)x * d) >> 15);
}

/* ---- oscillators, without portamento or tuning ---- */
/* cents -> octave and a mantissa 0x4000..0x7FFF from the two exponent tables (0x159DE) */
static inline int32_t ctl_exp(int32_t cents, int *octave, const uint16_t *hi, const uint16_t *lo)
{
    int32_t o = cents / 1200, r = cents % 1200;
    if (r < 0) {
        o -= 1;
        r += 1200;
    }
    *octave = o;
    return (int32_t)(((uint32_t)hi[r >> 8] * lo[r & 0xFF]) >> 12);
}
static inline int32_t ctl_shift(int32_t x, int s) { return s >= 0 ? (int32_t)((uint32_t)x << s) : x >> -s; }

struct ctl_osc {
    int32_t side, detune;   /* Super Saw mix and detune words */
    int32_t bal;            /* oscillator balance */
    int32_t cents2;         /* OSC 2 offset from OSC 1 (voice record 68) */
};

/* super_saw = 0: OSC 1 is another waveform; the Super Saw words are then those of both controls at 0.
 * The words are those of the sound chips, whose write drops bit 0. */
static void ctl_osc_setup(struct ctl_osc *c, const uint8_t *patch, int super_saw, const struct ctl_mod *m,
                          const struct jp_tables *t)
{
#define V(p) ctl_value(patch, p, m->vel, m->ctl, 0)
    c->detune = (int32_t)(((t->detune[super_saw ? V(0x1F) : 0] >> 1) + 2) & ~1) << 8;
    c->side = (int32_t)((super_saw ? V(0x20) : 0) * 0x40 + 0x190) << 8;
    /* the ends of RANGE are the WIDE settings */
    int range = V(0x23), fine = V(0x24);
    if (range > 50) range = 50;
    if (fine > 100) fine = 100;
    c->cents2 = range == 0 ? -(int16_t)t->wide[100 - fine] : range == 50 ? (int16_t)t->wide[fine]
                : (int16_t)((int16_t)t->range[range] + (int16_t)t->fine[fine]);
    c->bal = (int32_t)(t->balance[V(0x17)] & ~1) << 8;
#undef V
}

/* OSC 1 Triangle Mod's shape (0x18290): 127 - control 1, moved the other way by LFO 1 */
static inline uint16_t ctl_twm_shape(int ctl1, int ctl2, int16_t lfo1)
{
    const int32_t x = ((127 - ctl1) << 8) - (muls(lfo1, (int16_t)ctl2) >> 7);
    return (uint16_t)(x > 0x7200 ? 0x7200 : x < 0x2000 ? 0x2000 : x);
}

/* OSC 2 pulse width and OSC 1 shape (in 0x181C0): the setting, moved by LFO 1 */
static inline uint16_t ctl_pulse_width(int base, int depth, int16_t lfo1)
{
    const int32_t w = (base << 8) + (muls(lfo1, (int16_t)depth) >> 7);
    return (uint16_t)(w > 0x7C00 ? 0x7C00 : w < 0 ? 0 : w);
}

/* ---- pitch, pitch envelope and pitch modulation (0x181C0) ---- */
struct ctl_pitch {                          /* firmware voice record offsets */
    uint8_t stage;                          /* 30: 2 attack, 3 decay, 0 done */
    uint8_t dest;                           /* 2C: LFO 1 and envelope move 0 both, 1 OSC 2, 2 cross modulation */
    uint8_t lfo2_amount;                    /* AF: the modulation wheel */
    int16_t key;                            /* 40: the note in cents from C4 */
    int16_t bend, bend_up, bend_down;       /* B0, 3A, 3C */
    int32_t porta;                          /* 70 */
    int32_t cents2;                         /* 68 */
    int16_t lfo1_depth, lfo2_depth, env_depth;      /* 42, 44, 46 */
    uint16_t attack, decay, env;            /* 48, 4A, 9E */
    int16_t lfo1, lfo2;                     /* A4, A6 */
    uint16_t xmod;                          /* 4C: the cross modulation depth from the patch */
    uint8_t super_saw;                      /* 2A = 0: OSC 1 is the Super Saw */
    uint8_t noise;                          /* 2A = 2: OSC 1 is the noise */
    int32_t noise_cents;                    /* 50: its filter's offset from the note, cents */
    uint16_t noise_reso;                    /* 56: its filter's damping */
    uint16_t out_cut, out_damp;             /* the tick's words for the noise filter */
};

static inline void ctl_pitch_env(struct ctl_pitch *v)
{
    uint16_t env = v->env;
    if (v->stage == 2) {                    /* attack: toward 0x5000, stop at 0x4000 */
        if (v->attack > 0x1300) env = 0x4000;
        else {
            env = (uint16_t)(env + amp_step((uint16_t)(0x5000 - env), v->attack));
            if (env > 0x4000) env = 0x4000;
        }
        if (env == 0x4000) v->stage = 3;
    } else if (v->stage == 3) {             /* decay to nothing */
        if (v->decay > 0x1300) env = 0;
        else {
            const uint16_t s = amp_step(env, v->decay);
            env = env > s ? (uint16_t)(env - s) : 0;
        }
        if (!env) v->stage = 0;
    }
    v->env = env;
}

/* one tick: OSC 1's phase step per 88.2 kHz sample, OSC 2's ratio to it (0x80000 = unison) and the cross modulation
 * word */
static void ctl_pitch_tick(struct ctl_pitch *v, const struct jp_tables *t, int32_t *inc, int32_t *k2, uint16_t *xmod)
{
    int32_t cents = v->key + (muls(v->bend, v->bend >= 0 ? v->bend_up : v->bend_down) >> 13) + v->porta;
    const int32_t lfo1 = muls(v->lfo1, v->lfo1_depth) >> 14;
    cents += muls((int16_t)(muls(v->lfo2, v->lfo2_depth) >> 14), v->lfo2_amount) >> 7;
    ctl_pitch_env(v);
    const int32_t env = muls((int16_t)v->env, v->env_depth) >> 14;
    if (v->dest == 0) cents += lfo1 + env;
    /* destination X-MOD: the envelope (4800 cents = full) and LFO 1 move the cross modulation instead */
    int32_t x = v->xmod;
    if (v->dest == 2) x += env * 0x7FFF / 0x12C0 + lfo1 * 16;
    *xmod = (uint16_t)(x < 0 ? 0 : x > 0x7FFF ? 0x7FFF : x);

    int oct;
    int32_t mant = ctl_exp(cents, &oct, t->exp_hi, t->exp_lo);
    int32_t step = ctl_shift((int32_t)(((uint32_t)(uint16_t)mant * 0xC267u) >> 14), (int8_t)oct);
    if (v->super_saw && step > 0x146E40) step = 0x146E40;       /* the Super Saw's ceiling */
    *inc = step > 0x309C00 ? 0x309C00 : step;

    if (v->noise) {                         /* the noise filter follows the pitch */
        int32_t c = cents + v->noise_cents;
        c = c < 0 ? 0 : c > 0x319C ? 0x319C : c;
        mant = ctl_exp(c, &oct, t->exp_hi, t->exp_lo);
        int32_t cut = ctl_shift(mant, (int8_t)oct - 9) + 1;
        cut = cut > 0x7FFF ? 0x7FFF : cut < 0x21 ? 0x21 : cut;
        v->out_cut = (uint16_t)cut;
        v->out_damp = cut <= 0x3B3D ? (uint16_t)(muls((int16_t)((0x9496 - (cut >> 2)) >> 1), (int16_t)v->noise_reso) >> 14)
                                    : v->noise_reso;
    }

    mant = ctl_exp(v->cents2 + (v->dest == 1 ? env + lfo1 : 0), &oct, t->exp_hi, t->exp_lo);
    int32_t r = ctl_shift(mant, (int8_t)oct - 3) + 1;
    if (r > 0x7FFF) r = 0x4000;
    *k2 = ((r & ~1) << 8) + 0x100;
}

#endif
