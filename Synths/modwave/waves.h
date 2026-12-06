/* MOD-WAVE wave set: the .wav files of B:\WAV\waveforms, loops and oneshots, in that order and by name inside each
 * (waves.c). Loaded once by va_service(); the render reads it only after mw_ready is set. waves.c is integer code only. */
#ifndef MODWAVE_WAV_H
#define MODWAVE_WAV_H

#include <stdint.h>

#define MW_SLOTS    64              /* = VSR_MAX_CHOICE_NAMES: the PC program gets every name */
#define MW_NAME     6               /* 5 characters and NUL, as va_param names */
#define MW_BITS     10              /* single cycles are resampled to 1 << MW_BITS points */
#define MW_MIPS     8               /* 1024 .. 8 points, one octave apart */
#define MW_CYCLE_MAX 4096           /* longest cycle in waveforms */
#define MW_SMIPS    6               /* loops and one-shots: the data and 5 octaves down (pitch is limited to 32x) */

/* frames of octave k of a sample of len frames: sample j of it is at frame j << k of the data */
#define mw_frames(len, k) ((((len) - 1) >> (k)) + 1)

enum { MW_EMPTY, MW_CYCLE, MW_LOOP, MW_ONESHOT };

struct mw_wave {
    uint8_t kind;
    const int16_t *data;            /* LOOP, ONESHOT: len frames and one guard frame */
    const int16_t *mip[MW_MIPS];    /* CYCLE: (1024 >> level) points and one guard. LOOP, ONESHOT: mip[0] = data,
                                       mip[k] the octave k down (mw_frames(len, k) frames and one guard) */
    uint8_t levels;                 /* LOOP, ONESHOT: octave copies there are, 1..MW_SMIPS */
    uint32_t len;                   /* frames played; for LOOP also the loop end */
    uint32_t loop;                  /* LOOP: first frame of the loop */
    uint32_t rate;
    uint32_t period;                /* frames per cycle of the root pitch; 0 = use note */
    int32_t note_q8;                /* root MIDI note * 256 */
};

extern struct mw_wave mw_wave[MW_SLOTS];
extern const char *const mw_names[MW_SLOTS];
extern volatile uint8_t mw_ready;       /* loading is over (also when nothing was found) */
extern volatile uint8_t mw_count;       /* waves loaded */
extern volatile uint8_t mw_skipped;     /* .wav files that could not be used */

void mw_load(void);                     /* CHLD task, once */
/* the PC program's picture of a wave (remote_proto.h WAVE); 0 = no wave there */
int mw_picture(int wave, uint8_t *kind, uint8_t *from, uint8_t *to, uint8_t *points);

#endif
