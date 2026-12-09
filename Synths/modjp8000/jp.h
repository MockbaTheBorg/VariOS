/* Mod-JP8000: a Roland JP-8000 on the VariOS, native SH-4 code written from the original's firmware and sound chip
 * programs, with its tables and preset patches read from the card.
 *
 * engine.c   voices, MIDI, render (control.h: the control code, dsp.h: the voice)
 * store.c    integer: B:\ROM\JP8000\JP8000.DAT (jp8000rom.py), patch selection
 * menu.c     integer: front panel, settings file, remote control
 * effects.c  integer: the patch's effects on the effects chip
 */
#ifndef MODJP8000_H
#define MODJP8000_H

#include <stdint.h>
#include "ui.h"

#define JP_DATA_FILE    "B:\\ROM\\JP8000\\JP8000.DAT"
#define JP_NPATCHES     128
#define JP_PATCH        0xA0            /* a preset patch as the firmware holds it */
#define JP_NAME         16
#define JP_MAX_VOICES   6
#define JP_MIN_VOICES   1
#define JP_BANK_BASE    512             /* sound numbers of the patches of the bank file that is loaded */
#define JP_MAX_BANKS    16
#define JP_NPERF        65              /* the performances: 64 and the initial one */
#define JP_PERF         0x180           /* a performance as the firmware holds it: name, 48 bytes, upper and lower patch */
#define JP_PERF_BYTES   0x30            /* bytes 0x10..0x3F of it, the SysEx addresses of the common block and the part blocks */

/* bytes of a patch: the SysEx patch addresses */
enum {
    J_BALANCE = 0x17, J_XMOD = 0x16, J_RING = 0x15, J_WAVE1 = 0x1E, J_CTL1 = 0x1F, J_CTL2 = 0x20, J_WAVE2 = 0x21,
    J_SYNC = 0x22, J_RANGE = 0x23, J_FINE = 0x24, J_FTYPE = 0x27, J_SLOPE = 0x28, J_CUTOFF = 0x29, J_RESO = 0x2A,
    J_KEYFOL = 0x2B, J_FENV = 0x2E, J_FATK = 0x2F, J_FDEC = 0x30, J_FSUS = 0x31, J_FREL = 0x32, J_LEVEL = 0x33,
    J_AATK = 0x36, J_ADEC = 0x37, J_ASUS = 0x38, J_AREL = 0x39, J_PAN = 0x3A, J_BENDUP = 0x43, J_BENDDN = 0x44,
    J_SHIFT = 0x49, J_L1WAVE = 0x10, J_L1RATE = 0x11, J_L1FADE = 0x12, J_L2RATE = 0x13, J_DEST = 0x18, J_OSCL1 = 0x19,
    J_PITL2 = 0x1A, J_PENV = 0x1B, J_PATK = 0x1C, J_PDEC = 0x1D, J_FLTL1 = 0x2C, J_FLTL2 = 0x2D, J_AMPL1 = 0x34,
    J_AMPL2 = 0x35, J_VELSW = 0x73, J_O2CTL1 = 0x25, J_O2CTL2 = 0x26,
    J_BASS = 0x3B, J_TREBLE = 0x3C, J_PORTASW = 0x45, J_PORTA = 0x46, J_MONO = 0x47, J_LEGATO = 0x48,
    J_MFXTYPE = 0x3D, J_MFXLEV = 0x3E, J_DLYTYPE = 0x3F, J_DLYTIME = 0x40, J_DLYFB = 0x41, J_DLYLEV = 0x42
};

/* the performance bytes, by SysEx address (index jp_perf[a - 0x10]) */
enum { PF_MODE = 0x10, PF_SPLIT = 0x11, PF_DETUNE = 0x13, PF_ARPDEST = 0x15, PF_VASSIGN = 0x16, PF_UCH = 0x32, PF_UTRANS = 0x33, PF_LCH = 0x3A, PF_LTRANS = 0x3B };
enum { MODE_SINGLE, MODE_DUAL, MODE_SPLIT };

/* ---------- data from the card (store.c) ---------- */
struct jp_tables;
extern const struct jp_tables *jp_tab;
extern volatile int jp_ready;           /* the data is loaded */
enum { JP_IDLE, JP_LOADING, JP_OK, JP_ERROR };
extern volatile uint8_t jp_state;
extern const char *volatile jp_error;

/* ---------- the arpeggiator's data and engine (arp.c) ---------- */
#define JP_NPATTERNS    90
#define JP_PATTERN_NAME 13
#define JP_MAX_EVENTS   2048
extern const uint16_t *jp_arp_first;
extern const uint8_t *jp_arp_events, *jp_arp_names;
void jp_arp_key(int key, int velocity);         /* from the MIDI input while the arpeggiator is on; 0 = released */
void jp_arp_block(void);                        /* once per render block */
void jp_arp_reset(void);                        /* forget the keys; the notes are silenced by the caller */
/* what the arpeggiator plays (engine.c); from: the key to glide from, -1 none */
void jp_play(int key, int velocity, int from);
void jp_stop(int key);

/* ---------- the patch that plays ---------- */
extern volatile uint8_t jp_patch[JP_PATCH];
extern volatile int jp_sound;           /* preset 0..127, user patch 128..255, -1 none */
extern volatile uint8_t jp_patch_lo[JP_PATCH];  /* the lower part's patch: a performance's */
extern volatile uint8_t jp_perf[JP_PERF_BYTES];
extern volatile int jp_perf_no;         /* the performance that plays, -1 a patch alone */
extern volatile uint8_t jp_edit_part;   /* the part the panel, the controllers and SysEx edit: 0 upper, 1 lower */
void jp_select_perf(int n);             /* any context */
void jp_perf_name(int n, char *out);    /* JP_NAME + 1 */
volatile uint8_t *jp_edited_patch(void);
extern volatile uint32_t jp_loads;      /* counts new patches */
extern volatile uint32_t jp_edits;      /* counts changed bytes */
void jp_select(int sound);              /* any context */
void jp_service(void);                  /* loads the data and user files, saves, sends; from va_service only */
int jp_sound_used(int sound);           /* there is a patch under this number */

/* ---------- user patches and SysEx (sysex.c) ---------- */
#define JP_NUSER        128
#define JP_SX_PATCH     240             /* a patch as SysEx carries it */
#define JP_SX_MESSAGE   (12 + JP_SX_PATCH)
extern uint8_t *jp_user;                /* JP_NUSER patches of JP_PATCH bytes */
extern volatile uint8_t jp_used[JP_NUSER];
extern volatile uint32_t jp_user_rev;   /* counts changes of the user bank */
/* bank files: the other .syx files of B:\SYX\JP8000\ (data sets to the user patch addresses), read-only, one loaded at a time */
extern char jp_bank_file[JP_MAX_BANKS][32];
extern volatile int jp_nbanks, jp_bank_cur;     /* files found; the one loaded, -1 none */
extern uint8_t *jp_bank_img;
extern volatile uint8_t jp_bank_used[JP_NUSER];
void jp_bank_request(int i);            /* any context: loads it and plays its first patch */
int jp_bank_loading(void);
extern volatile uint8_t jp_store_state; /* VSR_SAVE_* of the last store */
extern volatile uint32_t jp_stored;     /* counts stores */
void jp_user_load(const uint8_t *init);         /* init: the patch an empty slot starts from */
void jp_user_service(void);
void jp_user_store(int user, const char *name); /* the patch that plays -> a user slot; name may be 0; any context */
void jp_sysex(const uint8_t *m, uint32_t n);    /* one message from the MIDI input */
void jp_sound_name(int sound, char *out);       /* JP_NAME + 2 bytes; "~" marks a patch using what is not written yet */
int jp_busy(void);

/* ---------- panel parameters ---------- */
enum {
    P_BALANCE, P_CTL1, P_CTL2, P_RANGE, P_FINE, P_SHIFT,
    P_FTYPE, P_SLOPE, P_CUTOFF, P_RESO, P_KEYFOL, P_FENV, P_FATK, P_FDEC, P_FSUS, P_FREL,
    P_LEVEL, P_AATK, P_ADEC, P_ASUS, P_AREL, P_BENDUP, P_BENDDN,
    P_L1WAVE, P_L1RATE, P_L1FADE, P_L2RATE, P_DEST, P_OSCL1, P_PITL2, P_PENV, P_PATK, P_PDEC, P_FLTL1, P_FLTL2,
    P_AMPL1, P_AMPL2,
    P_WAVE2, P_PW, P_PWM, P_WAVE1,
    P_MFXTYPE, P_MFXLEV, P_DLYTYPE, P_DLYTIME, P_DLYFB, P_DLYLEV, P_XMOD, P_RING, P_SYNC, P_BASS, P_TREBLE,
    P_MONO, P_LEGATO, P_PORTASW, P_PORTA, P_PAN,
    P_NPATCHBYTES,
    P_VOLUME = P_NPATCHBYTES, P_TRANSPOSE,
    P_ARP, P_ARPMODE, P_ARPPAT, P_ARPRANGE, P_ARPHOLD,
    P_KEYMODE, P_SPLIT, P_DETUNE, P_ARPDEST, P_VASSIGN, P_UTRANS, P_LTRANS, P_PART,       /* the performance: from jp_perf; P_PART picks the part the panel edits */
    NPARAM
};
extern volatile uint8_t jp_value[NPARAM];
extern volatile uint8_t jp_edited, jp_channel, jp_voices, jp_jump, jp_preview, jp_panic;
extern const struct va_param jp_params[NPARAM];
void jp_set(int param, int value);
void jp_from_patch(void);               /* panel values follow the patch (the part's that is edited) and the performance */
void jp_patch_byte(int offset, int value);      /* CC: out of range values are ignored */
void jp_panel_init(void);

/* ---------- effects (effects.c) ---------- */
/* send gains at a level of 127 */
#define JP_DELAY_SEND   0x09E0          /* echo level as measured on the original: -1.6 dB at 127 */
extern volatile uint16_t jp_send_chorus, jp_send_delay[2];     /* the delay send of each part */
extern volatile int8_t jp_mfx_wanted;
extern volatile uint8_t jp_fx_try[37];
extern volatile float jp_dry_gain, jp_mfx_gain;
void jp_fx_poll(void);                  /* asks for the patch's effects; from a task */

/* ---------- engine -> panel ---------- */
extern volatile uint32_t jp_cpu;
extern volatile uint8_t jp_voice_limit, jp_active;

#endif
