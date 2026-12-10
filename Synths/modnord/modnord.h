/* Mod-Nord: a Nord Lead 2x on the VariOS, our own engine fitted to renders of the original.
 *
 * engine.c   float: voices, modulation, arpeggiator, MIDI, render
 * store.c    integer: B:\ROM\NORD\NORD.DAT (nordrom.py), sound selection
 * menu.c     integer: front panel, settings file, remote control
 */
#ifndef MODNORD_H
#define MODNORD_H

#include <stdint.h>
#define VA_FX_NAMES
#include "fxstd.h"
#include "ui.h"
#include "patch.h"

#define MN_DATA_FILE    "B:\\ROM\\NORD\\NORD.DAT"
#define MN_PATCH        66              /* a Nord Lead sound, as its SysEx dump carries it */
#define MN_NBANKS       4               /* the factory banks; NORD.DAT may add more */
#define MN_MAX_BANKS    8
#define MN_PER_BANK     99
#define MN_NPATCHES     (MN_NBANKS * MN_PER_BANK)
#define MN_MAX_VOICES   20              /* as many as the original */
#define MN_DEF_VOICES   16
#define MN_MIN_VOICES   1

/* bytes of a sound */
enum {
    N_O2SEMI, N_O2FINE, N_MIX, N_CUTOFF, N_RESO, N_FENVAMT, N_PW, N_FM, N_FATK, N_FDEC, N_FSUS, N_FREL, N_AATK, N_ADEC,
    N_ASUS, N_AREL, N_PORTA, N_GAIN, N_MATK, N_MDEC, N_MAMT, N_L1RATE, N_L1AMT, N_L2RATE, N_L2AMT,
    N_CONT,                             /* 25: the continuous ones; their morph amounts (signed) follow */
    N_O1WAVE = 2 * N_CONT, N_O2WAVE, N_FLAGS, N_FTYPE, N_O2KBD, N_FKBD, N_L1WAVE, N_L1DEST, N_VOICEMODE, N_WHEELDEST,
    N_UNISON, N_MDEST, N_AUTO, N_FVEL, N_OCTAVE, N_L2MODE
};
#define MN_SYNC     0x01                /* bits of N_FLAGS */
#define MN_RING     0x02
#define MN_DIST     0x10

/* ---------- data from the card (store.c) ---------- */
extern const uint8_t *mn_patches;       /* mn_npatches * MN_PATCH */
extern volatile int mn_npatches;        /* from the file: MN_NPATCHES, plus banks of 99 added after the factory ones */
extern volatile int mn_ready;           /* the data is loaded */
enum { MN_IDLE, MN_LOADING, MN_OK, MN_ERROR };
extern volatile uint8_t mn_state;
extern const char *volatile mn_error;

/* ---------- the sound that plays ---------- */
extern volatile uint8_t mn_patch[MN_PATCH];
extern volatile int mn_sound;           /* factory sound, -1 none or received by SysEx */
extern volatile uint32_t mn_loads;      /* counts new sounds */
void mn_select(int sound);              /* any context */
void mn_receive(const uint8_t *patch);  /* a whole sound, from SysEx */
void mn_service(void);                  /* loads the data file; from va_service only */
void mn_sound_name(int sound, char *out);       /* 11 bytes */
int mn_busy(void);

/* ---------- panel parameters ---------- */
/* the continuous bytes in order, the switches (the three flags apart), the morph amounts, then the settings */
enum {
    P_SWITCH = N_CONT,
    P_O1WAVE = P_SWITCH, P_O2WAVE, P_SYNC, P_RING, P_DIST, P_FTYPE, P_O2KBD, P_FKBD, P_L1WAVE, P_L1DEST, P_VOICEMODE,
    P_WHEELDEST, P_UNISON, P_MDEST, P_AUTO, P_FVEL, P_OCTAVE, P_L2MODE,
    P_MORPH,
    P_NPATCHBYTES = P_MORPH + N_CONT,
    P_VOLUME = P_NPATCHBYTES, P_TRANSPOSE, P_BEND,
    P_FX,                               /* the standard effects block (sdk/fxstd.h); kept in the settings file */
    NPARAM = P_FX + VA_FXP_COUNT
};
extern volatile uint8_t mn_value[NPARAM];
extern volatile uint8_t mn_edited, mn_channel, mn_voices, mn_jump, mn_preview, mn_panic, mn_hold;
extern const struct va_param mn_params[NPARAM];
void mn_set(int param, int value);
void mn_from_patch(void);               /* panel values follow the sound */
void mn_patch_byte(int index, int value);       /* CC */
void mn_panel_init(void);
extern volatile uint8_t mn_user;        /* the sound is one of our user patches (patch.c), not a factory sound */

/* ---------- engine -> panel ---------- */
extern volatile uint32_t mn_cpu;
extern volatile uint8_t mn_voice_limit, mn_active;

#endif
