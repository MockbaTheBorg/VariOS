/* MOD-CZ (and MOD-MOOG, ../modmoog, built with -DMOD_MOOG) shared state: engine.c (float: render and MIDI), params.c and menu.c (integer only; panel tasks
 * and the remote protocol). */
#ifndef MODCZ_H
#define MODCZ_H

#include <stdint.h>
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

/* Patch parameters. Bank files match them by controller number (sdk/patch.h), so the order is free. */
enum {
    P_CUTOFF, P_EMPH, P_CONTOUR,
    P_W1, P_R1, P_L1,
    P_W2, P_R2, P_T2,
    P_W3, P_R3, P_T3,
    P_L2, P_L3, P_NOISE,
    P_NTYPE, P_O3KBD, P_SPREAD,
    P_FMODE, P_KBDTR, P_FMOD,
    P_FA, P_FD, P_FS,
    P_LA, P_LD, P_LS,
    P_FDSW, P_LDSW, P_VELL,
    P_MIX, P_DEPTH, P_OSCMOD,
    P_MODL, P_MODR, P_LFOW,
    P_LFOR, P_GLIDE, P_VELF,
    P_TUNE, P_VOLUME,
    P_SPLIT, P_SHAPE, P_SCONT,          /* added in 0.4: at the end, so older bank files stay readable */
    P_EA_A, P_EA_D, P_EA_S,             /* 0.6: matrix envelopes A, B, C */
    P_EB_A, P_EB_D, P_EB_S,
    P_EC_A, P_EC_D, P_EC_S,
    P_SLOT1,                            /* 0.6: matrix slots: source, destination, amount */
    P_VMODE = P_SLOT1 + 3 * 6,          /* 0.7: poly / mono / legato, unison voices, unison detune */
    P_UNI, P_UDET,
    P_BOARD,                            /* 0.11: voice board tolerance */
    P_FX,                               /* the standard effects block (sdk/fxstd.h) */
    NPARAM = P_FX + VA_FXP_COUNT
};
#define P_REVERB    P_RVSEND
#define NSLOTS      6
enum { VM_POLY, VM_MONO, VM_LEGATO };

/* modulation matrix choices (P_SLOT1 + 3 * slot, + 1) */
enum { S_OFF, S_ENVA, S_ENVB, S_ENVC, S_FENV, S_LENV, S_LFO, S_VEL, S_WHEEL, S_AFTER, S_EXPR, S_KEY, NSRC };
enum { D_SHP1, D_SHP2, D_SHP3, D_PIT1, D_PIT2, D_PIT3, D_LVL1, D_LVL2, D_LVL3, D_CUT, D_EMPH, NDST };
#define NPAGES      (13 + VA_FX_NPAGES + 9)
#ifdef MOD_MOOG
#define SYNTH_NAME  "MOD-MOOG"
#elif defined(MOD_WAVE)
#define SYNTH_NAME  "MOD-WAVE"
#else
#define SYNTH_NAME  "MOD-CZ"
#endif
#define NAME_LEN    16              /* VA_PATCH_NAME */
#define MAX_VOICES  12
#define MIN_VOICES  4
#define DEF_VOICES  8

extern const struct va_param mx_params[NPARAM];
extern const struct va_page mx_pages[NPAGES];

/* current patch: written by panel and MIDI code, converted to floats by the render at block start */
extern volatile uint8_t mx_value[NPARAM], mx_dirty[NPARAM], mx_any, mx_edited;
extern char mx_name[NAME_LEN + 1];

/* utility settings (not stored in patches) */
extern volatile uint8_t mx_channel;             /* 0 = omni, 1..16 */
extern volatile uint8_t mx_voices;              /* 4..12 */
extern volatile uint8_t mx_bend;                /* semitones 0..12 */
extern volatile uint8_t mx_jump;                /* knob mode */

/* panel -> engine */
extern volatile uint8_t mx_preview, mx_panic;
/* engine -> panel */
extern volatile uint32_t mx_cpu_peak;           /* percent of one block, busiest of the last half second */
extern volatile uint8_t mx_voice_limit;
extern volatile uint8_t mx_active;               /* voices sounding */

void mx_params_init(void);                      /* the user bank empty, factory patch 1 */
void mx_set(int param, int value);
void mx_format(int param, int value, char *out);
void mx_fx_poll(void);                          /* panel and CHLD tasks: hands effect changes to sdk/fx.c */

#endif
