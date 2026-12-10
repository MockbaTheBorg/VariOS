/* Mod-Virus: an Access Virus C on the VariOS, our own engine fitted to renders of the original.
 *
 * engine.c   float: voices, modulation, effects, MIDI, render
 * store.c    integer: B:\ROM\VIRUS\VIRUS.DAT (virusrom.py), patch selection
 * menu.c     integer: front panel, reverb, settings file, remote control
 * curves.h   what each parameter value means (measured)
 */
#ifndef MODVIRUS_H
#define MODVIRUS_H

#include <stdint.h>
#include "ui.h"
#include "patch.h"

#define MV_DATA_FILE    "B:\\ROM\\VIRUS\\VIRUS.DAT"
#define MV_PATCH        256
#define MV_NPATCHES     768             /* the factory banks; VIRUS.DAT may add more */
#define MV_MAX_PATCHES  1024
#define MV_NWAVES       65              /* 0 sine, 1 triangle, 2..63 spectral, 64 saw */
#define MV_SAW          64
#define MV_LEVELS       10
#define MV_TSIZE        1024
#define MV_NSHAPERS     40              /* saturation curves 1..5 at three drives, distortion 1..5 at five */
#define MV_DIST_TABLES  15              /* where the distortion tables start */
#define MV_SHAPE_SIZE   513
#define MV_NPATTERNS    64              /* arpeggiator: period, 0, 32 * (velocity, length) each */
#define MV_PATTERN      66
#define MV_MAX_VOICES   24
#define MV_DEF_VOICES   12
#define MV_MIN_VOICES   1

/* parameter numbers of a patch: page A 0..127, page B 128.. */
enum {
    A_PORTA = 5, A_PAN = 10,
    A_O1SHAPE = 17, A_O1PW, A_O1WAVE, A_O1SEMI, A_O1KEY, A_O2SHAPE, A_O2PW, A_O2WAVE, A_O2SEMI, A_O2DETUNE,
    A_FMAMT, A_SYNC, A_O2ENVAMT, A_FMENVAMT, A_O2KEY,
    A_BALANCE = 33, A_SUBVOL, A_SUBSHAPE, A_MAINVOL, A_NOISEVOL, A_RINGVOL, A_NOISECOL,
    A_CUT1 = 40, A_CUT2, A_RES1, A_RES2, A_ENVAMT1, A_ENVAMT2, A_KEYF1, A_KEYF2, A_FILTBAL, A_SATCURVE,
    A_F1MODE = 51, A_F2MODE, A_ROUTING,
    A_FATK = 54, A_FDEC, A_FSUS, A_FSUST, A_FREL, A_AATK, A_ADEC, A_ASUS, A_ASUST, A_AREL,
    A_LFO1RATE = 67, A_LFO1SHAPE, A_LFO1ENV, A_LFO1MODE, A_LFO1SYM, A_LFO1KEYF, A_LFO1TRIG,
    A_L1OSC1 = 74, A_L1OSC2, A_L1PW, A_L1RESO, A_L1GAIN,
    A_LFO2RATE = 79, A_LFO2SHAPE, A_LFO2ENV, A_LFO2MODE, A_LFO2SYM, A_LFO2KEYF, A_LFO2TRIG,
    A_L2SHAPE = 86, A_L2FM, A_L2CUT1, A_L2CUT2, A_L2PAN,
    A_PVOL = 91, A_TRANSPOSE = 93, A_KEYMODE,
    A_UNIMODE = 97, A_UNIDET, A_UNISPREAD, A_UNIPHASE,
    A_CHMIX = 105, A_CHRATE, A_CHDEPTH, A_CHDELAY, A_CHFB, A_CHSHAPE,
    A_DLYMODE = 112, A_SEND, A_DLYTIME, A_DLYFB, A_DLYRATE, A_DLYDEPTH, A_DLYSHAPE, A_DLYCOLOR,

    B_ = 128,
    B_ARPMODE = B_ + 1, B_ARPPATTERN, B_ARPRANGE, B_ARPHOLD, B_ARPLEN, B_ARPSWING,
    B_LFO3RATE = B_ + 7, B_LFO3SHAPE, B_LFO3MODE, B_LFO3KEYF, B_LFO3DEST, B_LFO3AMT, B_LFO3FADE,
    B_TEMPO = B_ + 16, B_ARPCLOCK, B_LFO1CLOCK, B_LFO2CLOCK, B_DLYCLOCK, B_LFO3CLOCK,
    B_BENDUP = B_ + 26, B_BENDDOWN,
    B_F1POL = B_ + 30, B_F2POL, B_F2LINK, B_KEYBASE, B_FMMODE, B_INITPHASE, B_PUNCH,
    B_OSC3MODE = B_ + 41, B_OSC3VOL, B_OSC3SEMI, B_OSC3DETUNE,
    B_VEL_O1SHAPE = B_ + 47, B_VEL_O2SHAPE, B_VEL_PW, B_VEL_FM,
    B_LOWEQFREQ = B_ + 45, B_HIGHEQFREQ,
    B_VEL_ENV1 = B_ + 54, B_VEL_ENV2, B_VEL_RES1, B_VEL_RES2,
    B_SECOND = B_ + 58, B_VEL_AMP = B_ + 60, B_VEL_PAN,
    B_PHMODE = B_ + 84, B_PHMIX, B_PHRATE, B_PHDEPTH, B_PHFREQ, B_PHFB, B_PHSPREAD,
    B_MIDEQGAIN = B_ + 92, B_MIDEQFREQ, B_MIDEQQ, B_LOWEQGAIN, B_HIGHEQGAIN,
    B_BASS = B_ + 97, B_BASSTUNE,
    B_DISTCURVE = B_ + 100, B_DISTINT,
    B_NAME = B_ + 112
};

/* ---------- data from the card (store.c) ---------- */
extern const int16_t *mv_waves;         /* MV_NWAVES * MV_LEVELS * MV_TSIZE, 16383 = 1.0 */
extern const int16_t *mv_shapers;       /* MV_NSHAPERS * MV_SHAPE_SIZE over -2..+2 */
extern const uint8_t *mv_patches;       /* mv_npatches * 256 */
extern volatile int mv_npatches;        /* from the file: MV_NPATCHES, plus banks of 128 added after the factory ones */
extern const uint8_t *mv_patterns;      /* MV_NPATTERNS * MV_PATTERN */
extern volatile int mv_ready;           /* the data is loaded */
enum { MV_IDLE, MV_LOADING, MV_OK, MV_ERROR };
extern volatile uint8_t mv_state;
extern const char *volatile mv_error;

/* ---------- the sound that plays ---------- */
extern volatile uint8_t mv_patch[MV_PATCH];
extern volatile int mv_sound;           /* factory patch, -1 none or received by SysEx */
extern volatile uint32_t mv_loads;      /* counts new sounds */
void mv_select(int sound);              /* any context */
void mv_receive(const uint8_t *patch);  /* a whole patch, from SysEx */
void mv_service(void);                  /* loads the data file; from va_service only */
void mv_sound_name(int sound, char *out);       /* 11 bytes */
void mv_patch_name(const volatile uint8_t *p, char *out);
int mv_busy(void);

/* parameters of the panel: most are bytes of the patch (mv_where in menu.c) */
enum {
    P_CUTOFF, P_RESO, P_ENVAMT, P_CUT2, P_RESO2, P_FILTBAL, P_ROUTING, P_SATCURVE, P_FATK, P_FDEC, P_FSUS, P_FREL,
    P_AATK, P_ADEC, P_ASUS, P_AREL, P_O1SHAPE, P_O1PW, P_O1WAVE, P_O1SEMI, P_O2SHAPE, P_O2PW, P_O2SEMI, P_O2DETUNE,
    P_BALANCE, P_SUBVOL, P_NOISEVOL, P_RINGVOL, P_MAINVOL, P_FMAMT, P_SYNC, P_PORTA, P_LFO1RATE, P_L1OSC1, P_LFO2RATE,
    P_L2CUT1, P_UNIMODE, P_UNIDET, P_KEYMODE, P_PVOL, P_CHMIX, P_SEND, P_DLYTIME, P_DLYFB, P_DISTINT, P_PHMIX,
    P_O1KEY, P_O2WAVE, P_O2KEY, P_O2ENVAMT, P_FMENVAMT, P_FMMODE, P_INITPHASE, P_OSC3MODE, P_OSC3VOL, P_OSC3SEMI,
    P_OSC3DETUNE, P_SUBSHAPE, P_NOISECOL, P_ENVAMT2, P_KEYF1, P_KEYF2, P_F1MODE, P_F2MODE, P_F1POL, P_F2POL, P_F2LINK,
    P_KEYBASE, P_FSUST, P_ASUST, P_LFO1SHAPE, P_LFO1ENV, P_LFO1SYM, P_LFO1TRIG, P_LFO2SHAPE, P_LFO2ENV, P_LFO2SYM,
    P_LFO2TRIG, P_L1OSC2, P_L1PW, P_L1RESO, P_L1GAIN, P_L2SHAPE, P_L2FM, P_L2CUT2, P_L2PAN, P_LFO1CLOCK, P_LFO2CLOCK,
    P_LFO3RATE, P_LFO3SHAPE, P_LFO3MODE, P_LFO3DEST, P_LFO3AMT, P_LFO3FADE, P_LFO3CLOCK, P_UNISPREAD, P_PAN, P_XPOSE,
    P_BENDUP, P_BENDDOWN, P_PUNCH, P_VEL_O1SHAPE, P_VEL_O2SHAPE, P_VEL_PW, P_VEL_FM, P_VEL_ENV1, P_VEL_ENV2,
    P_VEL_RES1, P_VEL_RES2, P_VEL_AMP, P_VEL_PAN, P_DLYMODE, P_DLYRATE, P_DLYDEPTH, P_DLYCOLOR, P_DLYCLOCK, P_CHRATE,
    P_CHDEPTH, P_CHDELAY, P_CHFB, P_CHSHAPE, P_PHMODE, P_PHRATE, P_PHDEPTH, P_PHFREQ, P_PHFB, P_PHSPREAD, P_DISTCURVE,
    P_BASS, P_BASSTUNE, P_LOWEQGAIN, P_LOWEQFREQ, P_MIDEQGAIN, P_MIDEQFREQ, P_MIDEQQ, P_HIGHEQGAIN, P_HIGHEQFREQ,
    P_SECOND, P_ARPMODE, P_ARPPATTERN, P_ARPRANGE, P_ARPHOLD, P_ARPLEN, P_ARPSWING, P_ARPCLOCK, P_M1_SRC,
    P_M1_DST1, P_M1_AMT1, P_M2_SRC, P_M2_DST1, P_M2_AMT1, P_M2_DST2, P_M2_AMT2, P_M3_SRC, P_M3_DST1, P_M3_AMT1,
    P_M3_DST2, P_M3_AMT2, P_M3_DST3, P_M3_AMT3, P_M4_SRC, P_M4_DST1, P_M4_AMT1, P_M5_SRC, P_M5_DST1, P_M5_AMT1,
    P_M6_SRC, P_M6_DST1, P_M6_AMT1, P_LA1_DST, P_LA1_AMT, P_LA2_DST, P_LA2_AMT,
    P_NPATCHBYTES,
    P_VOLUME = P_NPATCHBYTES, P_TRANSPOSE,
    NPARAM
};
extern volatile uint8_t mv_value[NPARAM];
extern volatile uint8_t mv_edited, mv_channel, mv_voices, mv_jump, mv_preview, mv_panic;
extern const struct va_param mv_params[NPARAM];
extern const uint8_t mv_where[P_NPATCHBYTES];
void mv_set(int param, int value);
void mv_from_patch(void);               /* panel values follow the patch */
extern volatile uint8_t mv_user;        /* the sound is one of our user patches (patch.c), not a factory patch */
void mv_patch_byte(int index, int value);       /* CC / SysEx parameter change */
void mv_panel_init(void);

/* ---------- engine -> panel ---------- */
extern volatile uint32_t mv_cpu;
extern volatile uint8_t mv_voice_limit, mv_active;

#endif
