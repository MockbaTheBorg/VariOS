/* MOD-ARP shared state: engine.c (float: render and MIDI), params.c and menu.c (integer only; panel tasks and
 * the remote protocol). */
#ifndef MODARP_H
#define MODARP_H

#include <stdint.h>
#include "ui.h"
#include "mm.h"
#define VA_FX_NAMES
#include "fxstd.h"

/* Patch parameters: patch / bank file order. Pages are listed in params.c. Sliders are 0..127, switches are
 * stored as the index of their position. */
enum {
    /* VCO 1 */
    P_C1, P_F1, P_PW1,                  /* coarse (semitones), fine, pulse width */
    P_FM1A1, P_FM1A2, P_PWM1,           /* FM slider 1, FM slider 2, PWM slider */
    P_FM1S1, P_FM1S2, P_PWM1S,          /* their switches: Sine/Square, S/H/ADSR, Sine/ADSR */
    P_LF1,                              /* keyboard / low frequency */
    /* VCO 2 */
    P_C2, P_F2, P_PW2,
    P_FM2A1, P_FM2A2, P_PWM2,
    P_FM2S1, P_FM2S2, P_PWM2S,          /* Sine/S/H mixer, S/H/ADSR, Sine/ADSR */
    P_SYNC,
    /* audio mixer */
    P_MXA, P_MX1, P_MX2,                /* noise or ring, VCO 1, VCO 2 */
    P_MXAS, P_MX1S, P_MX2S,             /* Noise/Ring, Saw/Pulse, Saw/Pulse */
    /* sample and hold */
    P_SH1, P_SH2, P_LAG,                /* S/H mixer sliders, output lag */
    P_SH1S, P_SH2S, P_SHTRIG,           /* VCO 1 Saw/Pulse, Noise/VCO 2 Pulse, LFO/Keyboard */
    /* VCF, HPF, VCA */
    P_CUT, P_RES, P_REV,                /* cutoff, resonance, filter revision */
    P_VF1, P_VF2, P_VF3,                /* FM sliders */
    P_VF1S, P_VF2S, P_VF3S,             /* Keyboard/S/H mixer, S/H/Sine, ADSR/AR */
    P_HPF, P_GAIN, P_VCAS,              /* high-pass cutoff, VCA gain, VCA envelope AR/ADSR */
    /* envelopes */
    P_A, P_D, P_S, P_R,                 /* ADSR */
    P_ARA, P_ARR,                       /* AR */
    P_ARTRIG, P_ADTRIG, P_GATE,         /* AR and ADSR trigger Keyboard/LFO; gate Keyboard/Auto */
    /* controllers */
    P_LFO, P_NTYPE, P_PORT,             /* LFO rate, noise White/Pink, portamento */
    P_TRANS, P_VMODE, P_VIB,            /* transpose -2/0/+2 octaves, voice mode, vibrato depth of PPC (CC 1) */
    P_VELA, P_VELF,                     /* velocity to VCA, to VCF (0 = as the Odyssey: none) */
    P_VOLUME,
    P_FX,                               /* the standard effects block (sdk/fxstd.h) */
    P_MM = P_FX + VA_FXP_COUNT,                               /* the modulation matrix (sdk/mm.h), MM_COUNT parameters */
    NPARAM = P_MM + MM_COUNT
};
#define P_REVERB    P_RVSEND
enum { VM_POLY, VM_MONO, VM_LEGATO, VM_DUO };
enum { D_PW1, D_PW2, D_PIT1, D_PIT2, D_LVL1, D_LVL2, D_NOISE, D_CUT, D_RES, D_HPF, NDST };     /* matrix */
enum { REV_1, REV_2, REV_3 };           /* filter: 4023 (2-pole), 4035 (4-pole ladder), 4075 (4-pole) */
#define COARSE_MID  48                  /* stored coarse value of 0 semitones (0..96 = -48..+48) */

#define NPAGES      (11 + VA_FX_NPAGES + MM_NPAGES)
#define SYNTH_NAME  "MOD-ARP"
#define NAME_LEN    16              /* VA_PATCH_NAME */
#define MAX_VOICES  12
#define MIN_VOICES  4
#define DEF_VOICES  8

extern const struct va_param mo_params[NPARAM];
extern const struct va_page mo_pages[NPAGES];

/* current patch: written by panel and MIDI code, converted to floats by the render at block start */
extern volatile uint8_t mo_value[NPARAM], mo_dirty[NPARAM], mo_any, mo_edited;
extern char mo_name[NAME_LEN + 1];

/* utility settings (not stored in patches) */
extern volatile uint8_t mo_channel;             /* 0 = omni, 1..16 */
extern volatile uint8_t mo_voices;              /* 4..12 */
extern volatile uint8_t mo_bend;                /* semitones 0..12 */
extern volatile uint8_t mo_jump;                /* knob mode */

/* panel -> engine */
extern volatile uint8_t mo_preview, mo_panic;
/* engine -> panel */
extern volatile uint32_t mo_cpu_peak;           /* percent of one block, busiest of the last half second */
extern volatile uint8_t mo_voice_limit;
extern volatile uint8_t mo_active;              /* voices sounding */

void mo_params_init(void);                      /* the user bank empty, factory patch 1 */
void mo_set(int param, int value);
void mo_format(int param, int value, char *out);
void mo_fx_poll(void);                          /* panel and CHLD tasks: hands effect changes to sdk/fx.c */

#endif
