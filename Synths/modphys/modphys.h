/* Mod-Phys: physical modelling synth. Waveguide strings, bowed string, reed, flute, modal (struck bar, bell,
 * drum) and pipe organ voices, one shared body resonator, patches as in every Model-* synth (sdk/patch.h).
 *
 * engine.c          float: voices, MIDI, render (interrupts masked, never calls the firmware)
 * params.c, menu.c  integer: front panel, patches, settings */
#ifndef MODPHYS_H
#define MODPHYS_H

#include <stdint.h>
#include "ui.h"
#include "mm.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define MP_MAX_VOICES   24
#define MP_NAME         17              /* patch name, including NUL (VA_PATCH_NAME + 1) */

enum { X_PLUCK, X_HAMMER, X_BOW, X_REED, X_FLUTE, X_MALLET, X_ORGAN, X_COUNT };
enum { S_BAR, S_MARIMBA, S_VIBES, S_BELL, S_GLASS, S_DRUM, S_PLATE, S_COUNT };
enum { B_OFF, B_GUITAR, B_VIOLIN, B_WOOD, B_METAL, B_COUNT };
enum { M_POLY, M_MONO };
enum { O_PRINCIPAL, O_FLUTE, O_STOPPED, O_STRING, O_REED, O_COUNT };

enum {
    P_EXCITER, P_POSITION, P_HARDNESS,
    P_FORCE, P_NOISE, P_VELSENS,
    P_ATTACK, P_DECAY, P_RELEASE,
    P_BRIGHT, P_STIFF, P_DETUNE,
    P_STRUCT, P_MODES,
    P_BODY, P_BODYMIX, P_BODYSIZE,
    P_VOICES, P_MODE, P_GLIDE,
    P_VIBRATE, P_VIBDEPTH, P_VIBDELAY,
    P_VOLUME, P_SPREAD, P_TRANSPOSE,
    P_TUNE, P_BEND,
    P_PIPE,                                     /* organ */
    P_STOP16, P_STOP8, P_STOP4, P_STOP223, P_STOP2, P_MIXTURE,
    P_SAG,
    P_LFORATE, P_LFOWAVE,                       /* the matrix's LFO */
    P_FX,                                       /* the standard effects block (sdk/fxstd.h) */
    P_MM = P_FX + VA_FXP_COUNT,                 /* the modulation matrix (sdk/mm.h), MM_COUNT parameters */
    NPARAM = P_MM + MM_COUNT
};
enum { D_PIT, D_LVL, D_BRIGHT, D_FORCE, D_POS, D_NOISE, NDST };         /* matrix destinations */

/* value shown = stored value - offset */
#define MP_VOICES_OFFSET    (-1)
#define MP_MODES_OFFSET     (-1)
#define MP_TRANSPOSE_OFFSET 24
#define MP_TUNE_OFFSET      64

/* ---------- parameters (params.c) ---------- */
extern volatile uint8_t mp_value[NPARAM];       /* written by panel / MIDI / loader, read at block start */
extern volatile uint8_t mp_edited;
extern volatile uint8_t mp_channel;             /* 0 = omni, 1..16 */
extern volatile uint8_t mp_jump;
extern volatile uint8_t mp_preview;
extern volatile uint8_t mp_panic;               /* 1 = cut all notes and restore the voice limit */

extern const struct va_param mp_params[NPARAM];
int mp_offset(int param);
#define NPAGES (13 + VA_FX_NPAGES + MM_NPAGES)
extern const struct va_page mp_pages[NPAGES];
void mp_format(int param, int value, char *out);
void mp_params_init(void);                      /* the user bank empty, factory patch 1 */
void mp_set(int param, int value);

extern char mp_name[MP_NAME];                   /* of the current patch */

/* ---------- engine -> panel ---------- */
extern volatile uint32_t mp_cpu;                /* percent of a block, busiest of the last half second */
extern volatile uint8_t mp_active, mp_limit;

void mp_panel_init(void);

#endif
