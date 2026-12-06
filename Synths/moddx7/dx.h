/* Dexed's FM engine in C, for 44.1 kHz and blocks of 64 samples.
 *
 * Ported from dexed/msfa (Copyright 2012 Google Inc., 2016-2025 Pascal Gauthier and others, Apache 2.0) and
 * dexed/engine/EngineMkI.cpp (Copyright 2015-2017 Pascal Gauthier, GPL v3 or later). This port is therefore
 * GPL v3 or later; see dexed/LICENSE. Left out: microtuning, MTS-ESP, MPE and the OPL engine.
 * test/run.py checks that the output equals Dexed's sample for sample. */
#ifndef MODDX7_DX_H
#define MODDX7_DX_H

#include <stdint.h>

#define DX_LG_N 6
#define DX_N    (1 << DX_LG_N)

/* the unpacked DX7 voice: 6 x 21 operator bytes (OP6 first), then the common part */
#define DX_OP_SIZE  21
enum { DXO_R1, DXO_R2, DXO_R3, DXO_R4, DXO_L1, DXO_L2, DXO_L3, DXO_L4, DXO_BP, DXO_LD, DXO_RD, DXO_LC, DXO_RC,
       DXO_RS, DXO_AMS, DXO_KVS, DXO_OL, DXO_MODE, DXO_COARSE, DXO_FINE, DXO_DETUNE };
enum { DXV_PR1 = 126, DXV_PL1 = 130, DXV_ALG = 134, DXV_FEEDBACK, DXV_OSC_SYNC, DXV_LFO_SPEED, DXV_LFO_DELAY,
       DXV_LFO_PMD, DXV_LFO_AMD, DXV_LFO_SYNC, DXV_LFO_WAVE, DXV_PMS, DXV_TRANSPOSE, DXV_NAME,
       DXV_OP_ON = 155, DX_SIZE = 156 };
#define DX_NAME_LEN  10
#define DX_PACKED    128
#define DX_BANK      32

enum { DX_ENGINE_MARKI, DX_ENGINE_MSFA };

struct dx_env {
    uint8_t rates[4], levels[4];
    int outlevel, rate_scaling, targetlevel, ix, inc, staticcount;
    int32_t level;
    uint8_t rising, down, initialised;
};

struct dx_pitchenv {
    uint8_t rates[4], levels[4];
    int32_t level, inc;
    int targetlevel, ix;
    uint8_t rising, down;
};

struct dx_lfo {
    uint32_t phase, delta, delaystate, delayinc, delayinc2;
    uint8_t waveform, sync, randstate;
};

struct dx_op { int32_t level_in, gain_out, freq, phase; };

struct dx_note {
    struct dx_env env[6];
    struct dx_op op[6];
    struct dx_pitchenv pitchenv;
    int32_t basepitch[6], porta_curpitch[6], ampmodsens[6];
    int32_t fb_buf[2];
    int fb_shift, ampmoddepth, pitchmoddepth, pitchmodsens, algorithm;
    uint8_t opmode[6], opswitch, initialised;
};

/* controllers shared by all notes. range 0..99, assign: bit 0 pitch, bit 1 amp, bit 2 EG bias */
struct dx_mod { uint8_t range, assign; };
enum { DX_ASSIGN_PITCH = 1, DX_ASSIGN_AMP = 2, DX_ASSIGN_EG = 4 };

struct dx_controllers {
    int pitch_cc;                       /* 0..16383 */
    int pitch_up, pitch_down, pitch_step;
    int master_tune;                    /* log frequency units: 1 << 24 = one octave */
    int amp_mod, pitch_mod, eg_mod;     /* from dx_refresh() */
    int modwheel_cc, breath_cc, foot_cc, aftertouch_cc;
    struct dx_mod wheel, foot, breath, at;
    uint8_t porta_on, porta_cc, porta_gliss;
    uint8_t engine;
};

void dx_refresh(struct dx_controllers *c);

void dx_note_reset(struct dx_note *n);
void dx_note_init(struct dx_note *n, const uint8_t *voice, int midinote, int velocity);
void dx_note_update(struct dx_note *n, const uint8_t *voice, int midinote, int velocity);
void dx_note_keyup(struct dx_note *n);
int  dx_note_playing(const struct dx_note *n);
/* adds one block of DX_N samples to buf (full scale 1 << 28) */
void dx_note_compute(struct dx_note *n, int32_t *buf, int32_t lfo_val, int32_t lfo_delay,
                     const struct dx_controllers *c);
void dx_note_porta_from(struct dx_note *n, const struct dx_note *from);
void dx_note_transfer_state(struct dx_note *n, const struct dx_note *from);
void dx_note_transfer_signal(struct dx_note *n, const struct dx_note *from);
void dx_note_transfer_phase(struct dx_note *n, const struct dx_note *from);
void dx_note_osc_sync(struct dx_note *n);

void dx_lfo_reset(struct dx_lfo *l, const uint8_t *params);     /* params = voice + DXV_LFO_SPEED */
void dx_lfo_keydown(struct dx_lfo *l);
int32_t dx_lfo_sample(struct dx_lfo *l);
int32_t dx_lfo_delay(struct dx_lfo *l);

extern const int32_t dx_sintab[2048], dx_exp2tab[2048], dx_freqlut[1025];
extern const uint16_t dx_mksin[4096], dx_mkexp[1024];
extern const uint32_t dx_lfo_delta[100], dx_lfo_unit;
extern const int32_t dx_fine[100], dx_coarse[32], dx_detune[128 * 15], dx_porta[128], dx_porta_gliss[128];
extern const int32_t dx_pitchenv_unit;
extern const float dx_modrange[100];

#endif
