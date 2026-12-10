/* Mod-M1: Korg M1 programs and combinations on the VariOS, from the M1's own wave ROM (INT M1.bin and PLUS1.bin in
 * B:\ROM\M1\, made by m1rom.py) and M1 SysEx files (.syx) in B:\SYX\M1\.
 *
 * engine.c          float: voices, MIDI, render (interrupts masked, never calls the firmware)
 * store.c           integer: ROM file, SysEx banks, sound selection (CHLD task through va_service)
 * menu.c            integer: front panel, effects, settings file
 *
 * Programs and combinations are kept as the M1's own bytes (143 and 124), unpacked from the SysEx; the offsets are
 * the M_* and C_* below. Sources and checks: README.md. */
#ifndef MODM1_H
#define MODM1_H

#include <stdint.h>
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define MM_ROM_DIR      "B:\\ROM\\M1\\"      /* the wave ROMs and the cards' PCM */
#define MM_SYX_DIR      "B:\\SYX\\M1\\"      /* the banks */
#define MM_ROM_FILE     MM_ROM_DIR "INT M1.bin"      /* the M1 */
#define MM_PLUS_FILE    MM_ROM_DIR "INT PLUS1.bin"   /* the Plus+1 board, if there */
#define MM_CARD_MULTI   100             /* the first card (Plus+1) multisound */
#define MM_M1_DRUMS     44
#define MM_MAX_BANKS    128
#define MM_NAME         64
#define MM_PROGS        100
#define MM_COMBIS       100
#define MM_PROG_SIZE    143
#define MM_COMBI_SIZE   124
#define MM_HW_KIT       210             /* the M1's kit: 30 drum keys of 7 bytes (SysEx, M1.bin) */
#define MM_KIT_KEYS     64              /* a card's kits (m1cards.py) have up to 64 keys */
#define MM_KIT_SIZE     (MM_KIT_KEYS * 7)
#define MM_KITS         4
#define MM_TIMBRES      8
#define MM_MAX_VOICES   48              /* one voice per sounding oscillator */
#define MM_DEF_VOICES   32
#define MM_MIN_VOICES   4

/* ---------- program bytes (M1 SysEx, after unpacking) ---------- */
enum {
    M_NAME = 0, M_MODE = 10,            /* 0 single, 1 double, 2 drums */
    M_ASSIGN = 11,                      /* bit 0 mono, bit 1 hold, bit 4 / 6 OSC1 / OSC2 card multisound (+100) */
    M_OSC1 = 12, M_OCT1 = 13,           /* multisound (drums: kit 0-3), octave -1 0 1 (16' 8' 4') */
    M_OSC2 = 14, M_OCT2 = 15, M_INTERVAL = 16, M_DETUNE = 17, M_DELAY = 18,
    M_PMG_FORM = 19, M_PMG_FREQ = 20, M_PMG_DELAY = 21, M_PMG_INT = 22,     /* form: bits 0-3 wave, 5/6 osc, 7 sync */
    M_FMG_FORM = 23, M_FMG_FREQ = 24, M_FMG_DELAY = 25, M_FMG_INT = 26,
    M_AT_PITCH = 27, M_AT_PMG = 28, M_AT_CUTOFF = 29, M_AT_FMG = 30, M_AT_AMP = 31,
    M_JS_PITCH = 32, M_JS_SWEEP = 33, M_JS_PMG = 34, M_JS_PMG_FREQ = 35, M_JS_FMG = 36, M_JS_FMG_FREQ = 37,
    M_FX = 38,                          /* 25 bytes of effects, as C_FX */
    M_OSC_BLOCK1 = 63, M_OSC_BLOCK2 = 103,
};
/* oscillator block (40 bytes), offsets from M_OSC_BLOCK1 / 2 */
enum {
    O_P_START, O_P_ATIME, O_P_ALEVEL, O_P_DTIME, O_P_RTIME, O_P_RLEVEL, O_P_VEL_TIME, O_P_VEL_LEVEL,
    O_F_CUTOFF, O_F_KEY, O_F_KBD, O_F_EG_INT, O_F_KBD_TIME, O_F_VEL_TIME, O_F_VEL_INT,
    O_F_ATIME, O_F_ALEVEL, O_F_DTIME, O_F_BREAK, O_F_STIME, O_F_SUSTAIN, O_F_RTIME, O_F_RLEVEL,
    O_A_LEVEL, O_A_KEY, O_A_KBD, O_A_VEL, O_A_KBD_TIME, O_A_VEL_TIME,
    O_A_ATIME, O_A_ALEVEL, O_A_DTIME, O_A_BREAK, O_A_STIME, O_A_SUSTAIN, O_A_RTIME,
    O_F_KBD_SW, O_F_VEL_SW, O_A_KBD_SW, O_A_VEL_SW,         /* bits 0-3 attack, decay, slope, release; 4 minus */
};
/* effects block (25 bytes), from M_FX or C_FX */
enum { E_TYPE1, E_TYPE2, E_BAL1L, E_BAL1R, E_BAL2L, E_BAL2R, E_OUT3, E_OUT4, E_ROUTE, E_PARAM1 = 9, E_PARAM2 = 17 };
#define MM_FX_TYPES 33                  /* 33 = no effect */

/* combination bytes */
enum { C_NAME = 0, C_TYPE = 10, C_FX = 11, C_TIMBRE = 36 };     /* type: 0 single 1 layer 2 split 3 vel sw 4 multi */
enum { T_PROG, T_LEVEL, T_TRANSPOSE, T_DETUNE, T_PAN, T_KEY_TOP, T_KEY_BOTTOM, T_VEL_TOP, T_VEL_BOTTOM, T_FLAGS,
       T_CHANNEL, T_SIZE };             /* T_CHANNEL: bits 0-3 channel, bit 4 off */

/* drum kit key (7 bytes): sound 1..44, Plus+1 or card 45.. (0 = none), key, pan 0..10, tune, level, decay (signed), 0.
 * Level before decay: Korg's plugin scales the level by the key's 5th byte and the decay time by its 6th, and its M1
 * kits hold the factory kits' bytes in that order (2026-12-04; once taken the other way round). */
enum { K_SOUND, K_KEY, K_PAN, K_TUNE, K_LEVEL, K_DECAY, K_SIZE = 7 };

/* ---------- wave ROM (store.c -> engine) ---------- */
struct mm_multi { char name[10]; uint8_t kind, nzones; uint16_t first, pad; };
/* level, cutoff: the zone's offsets (M1 zone bytes 6-7): level 1 + v * 330 / 32768 of the amp level, cutoff in steps */
struct mm_zone { uint8_t top, root; int8_t cents; uint8_t pad; uint16_t sample; int8_t level, cutoff; };
struct mm_sample { uint32_t start, loop, end; uint8_t looped, pad[3]; };

struct mm_rom {
    const struct mm_multi *multi;
    const struct mm_zone *zone;
    const struct mm_sample *sample;
    const uint16_t *drum;
    const uint16_t *eg_rise, *eg_fall, *vel_curve, *mg_rate, *mg_delay, *pmg_depth, *fmg_depth;   /* the M1 OS's (INT M1.bin "CRV2") */
    const int16_t *pcm;
    uint32_t pcm_words, rate;
    int nmulti, nzones, nsamples, ndrums;
    int card_first, ncard;              /* card multisounds 100.. are multi[card_first..]: the bank's card, else the Plus+1 */
};
extern struct mm_rom mm_rom;
extern int mm_plus1;                    /* PLUS1.bin loaded */

/* ---------- the sound that plays (store.c writes it while mm_ready is 0) ---------- */
struct mm_timbre {
    uint8_t prog[MM_PROG_SIZE];
    int8_t transpose, detune;
    uint8_t level, pan;                 /* level 0..99, pan 0..12 (11 / 12 = outputs 3 / 4: centre here) */
    uint8_t key_low, key_high, vel_low, vel_high, channel;
};
struct mm_sound {
    uint8_t combi, type, ntimbres;      /* a program is one timbre, type 0 */
    struct mm_timbre t[MM_TIMBRES];
    uint8_t fx[25];
    uint8_t kits[MM_KITS][MM_KIT_SIZE];
    char name[11];
};
extern struct mm_sound mm_cur;
extern volatile int mm_ready;           /* 0 while nothing is loaded: the engine then cuts all voices */
extern volatile uint32_t mm_loads;      /* counts the sound changes */
extern volatile uint32_t mm_blocks;

/* ---------- parameters (the player's own; the sound is not edited in 0.1) ---------- */
enum {
    P_CUTOFF, P_ATTACK, P_RELEASE,              /* knobs on top of the sound */
    P_VOLUME, P_TRANSPOSE, P_TUNE,
    P_FX,                                       /* the standard effects block (sdk/fxstd.h): filled from the M1
                                                 * program when a sound loads; the sends scale the sound's (64 = as
                                                 * the sound) */
    NPARAM = P_FX + VA_FXP_COUNT
};
#define NPAGES (3 + VA_FX_NPAGES)
extern volatile uint8_t mm_value[NPARAM];
extern volatile uint8_t mm_edited, mm_channel, mm_voices, mm_jump, mm_preview, mm_panic;
/* our user patches (sdk/patch.h, B:\BNK\Mod-M1.bnk): a bank file and one of its sounds, with the parameters above;
 * MIDI CC32 = 2 selects them */
extern volatile uint8_t mm_user;        /* the sound playing is one of them (U:), else a sound of the bank (P: / C:) */
extern char mm_uname[17];                 /* its name */
extern const struct va_param mm_params[NPARAM];
extern const struct va_page mm_pages[NPAGES];
void mm_set(int param, int value);
void mm_format(int param, int value, char *out);
void mm_params_init(void);
void mm_patches_init(void);             /* the user patches (menu.c) */
void mm_panel_init(void);

/* ---------- engine -> panel ---------- */
extern volatile uint32_t mm_cpu;
extern volatile uint8_t mm_voice_limit, mm_active;

/* ---------- store ---------- */
enum { MM_IDLE, MM_LOADING, MM_OK, MM_ERROR };
struct mm_bank_file { char file[MM_NAME]; uint8_t card; };  /* in MM_SYX_DIR; card: a .bin of the same name in MM_ROM_DIR */
extern volatile uint8_t mm_state;
extern const char *volatile mm_error;
extern struct mm_bank_file mm_banks[MM_MAX_BANKS];
extern volatile int mm_nbanks, mm_bank, mm_nsounds, mm_sound;
extern int mm_nprogs, mm_ncombis;       /* of the loaded bank: sounds 0.. are its programs, then its combinations */
extern char mm_bank_name[17];
extern volatile uint32_t mm_listrev;

void mm_request_sound(int sound);
void mm_request_bank(int bank);         /* and its first sound */
void mm_request_program(int bank, int combi, int number);  /* bank < 0 = the current one; combi 0 = program */
void mm_sound_name(int sound, char *out);       /* "P:Universe", "C:FilmScore": 13 bytes with the NUL */
void mm_service(void);                  /* CHLD task */
int mm_len(const char *s);

/* SysEx parsing, also used by the PC tests: adds the dumps found in buf to the bank; returns the number of dumps */
struct mm_bankdata {
    uint8_t prog[MM_PROGS][MM_PROG_SIZE];
    uint8_t combi[MM_COMBIS][MM_COMBI_SIZE];
    uint8_t kits[MM_KITS][MM_KIT_SIZE];
    int nprogs, ncombis, have_kits;
};
int mm_parse_syx(const uint8_t *buf, uint32_t len, struct mm_bankdata *b);

int mm_busy(void);                     /* a sound is loading or asked for */
#endif
