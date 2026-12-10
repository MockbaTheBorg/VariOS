/* Mod-WS: Korg Wavestation SR performances, patches and wave sequences on the VariOS, from the Wavestation's own wave
 * ROM (WS.bin in B:\ROM\WS\, made by wsrom.py), its factory banks (FACTORY.syx there, made by wsfactory.py),
 * Korg's plugin's six cards (CARD1.bin ... CARD6.bin there, optional: waves and one bank each, wsrom.py --cards) and
 * Wavestation SysEx files (.syx) in B:\SYX\WS\.
 *
 * engine.c          float: voices, vector mix, wave sequences, MIDI, render (interrupts masked, never calls the firmware)
 * store.c           integer: ROM file, banks, SysEx parser, sound selection (CHLD task through va_service)
 * menu.c            integer: front panel, effects, settings file
 *
 * The Wavestation keeps twelve banks (RAM1, RAM2, RAM3, ROM4 ... ROM11, CARD) of 50 performances, 35 patches and 32
 * wave sequences, and so does Mod-WS, with the plugin's CARD1 ... CARD6 after them: the factory banks fill them at
 * start, a SysEx file loads into the banks it names
 * (as sending it to the instrument would), and a performance's parts and a patch's oscillators find their patches
 * and wave sequences in those banks. Records are kept as the Wavestation's own bytes (the offsets below; Korg
 * Reference Guide appendix A3). Sources and checks: README.md. */
#ifndef MODWS_H
#define MODWS_H

#include <stdint.h>
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define WS_ROM_DIR      "B:\\ROM\\WS\\"
#define WS_SYX_DIR      "B:\\SYX\\WS\\"
#define WS_ROM_FILE     WS_ROM_DIR "WS.bin"
#define WS_FACTORY_FILE WS_ROM_DIR "FACTORY.syx"
#define WS_MAX_FILES    128
#define WS_NAME         64
#define WS_BANKS        18              /* RAM1, RAM2, RAM3, ROM4 ... ROM11, CARD, CARD1 ... CARD6 */
#define WS_FACTORY_BANKS 11             /* RAM1 ... ROM11 */
#define WS_CARD         11              /* the Wavestation's card slot (SysEx files only) */
#define WS_CARD1        12              /* the plugin's cards: banks 12-17 */
#define WS_CARDS        6
#define WS_NPERF        50
#define WS_NPATCH       35
#define WS_NSEQ         32
#define WS_NSTEP        501
#define WS_PERF_SIZE    181
#define WS_PATCH_SIZE   426
#define WS_SEQ_SIZE     8784
#define WS_PARTS        8
#define WS_WAVES        484             /* the SR's ROM waves */
#define WS_MAX_VOICES   48              /* one voice per sounding oscillator */
#define WS_DEF_VOICES   32
#define WS_MIN_VOICES   4

/* ---------- performance (181 bytes) ---------- */
enum { PF_NAME = 0, PF_FX = 16, PF_PART = 37 };
/* part (18 bytes), from PF_PART + 18 * k */
enum { PT_BANK, PT_PATCH, PT_LEVEL, PT_OUTPUT, PT_MODE, PT_KEY_LO, PT_KEY_HI, PT_VEL_LO, PT_VEL_HI, PT_TRANS,
       PT_DETUNE, PT_TUNETAB, PT_MICRO_KEY, PT_MIDI_OUT, PT_MIDI_PROG, PT_SUSTAIN, PT_DELAY /* u16 ms */, PT_SIZE = 18 };
/* PT_MODE: bits 7-6 bank expansion, 5-4 play mode (1 local, 2 MIDI, 3 both), 3-2 voice (1 poly, 2 unison retrigger,
 * 3 unison legato), 1-0 priority (0 low, 1 high, 2 last). PT_OUTPUT: 0-100 pan A..B, 101 C, 102 D, 103 C+D, 104 the
 * patch's own buses */

/* ---------- patch (426 bytes) ---------- */
enum {
    PA_NAME = 0, PA_MIX_RATE = 16 /* 4 */, PA_MIX_COUNT = 20 /* 7 x u16: 1, 2, 3, 3B, 2B, 1B, 4 */,
    PA_MIX_X = 66 /* 5 points, 0..254, 127 = centre */, PA_MIX_Y = 71, PA_MIX_REPEATS = 76, PA_MIX_LOOP = 77,
    PA_S1_AC = 78, PA_S1_AC_AMT, PA_S2_AC, PA_S2_AC_AMT, PA_S1_BD, PA_S1_BD_AMT, PA_S2_BD, PA_S2_BD_AMT,
    PA_NWAVES = 86 /* 0: A, 1: A and C, 2: A B C D */, PA_SYNC = 87, PA_BANK_EXP = 88, PA_OSC = 90,
};
/* oscillator (84 bytes), from PA_OSC + 84 * k */
enum {
    O_COARSE, O_FINE, O_WAVE_BANK, O_WAVE /* u16 */, O_SCALE = 5,
    O_LFO1_RATE, O_LFO1_AMT, O_LFO1_DELAY, O_LFO1_FADE, O_LFO1_SHAPE, O_LFO1_S_R, O_LFO1_S_R_AMT, O_LFO1_S_A, O_LFO1_S_A_AMT,
    O_LFO2_RATE, O_LFO2_AMT, O_LFO2_DELAY, O_LFO2_FADE, O_LFO2_SHAPE, O_LFO2_S_R, O_LFO2_S_R_AMT, O_LFO2_S_A, O_LFO2_S_A_AMT,
    O_EG_RATE /* 4 */ = 24, O_EG_LEVEL /* 5 */ = 28, O_VEL_EG_A = 33 /* velocity -> env 1 amount */,
    O_AEG_RATE /* 4 */ = 34, O_AEG_LEVEL /* 4 */ = 38,
    O_PW_RANGE = 47, O_S1_PITCH, O_S1_PITCH_AMT, O_S2_PITCH, O_S2_PITCH_AMT,
    O_KEY_FILTER, O_S1_FILTER, O_S1_FILTER_AMT, O_S2_FILTER, O_S2_FILTER_AMT,
    O_VEL_AEG_A /* velocity -> amp env amount */, O_VEL_AEG_R /* velocity -> attack */, O_KEY_AEG_R /* key -> decay, release */, O_S1_AMP, O_S1_AMP_AMT, O_S2_AMP, O_S2_AMP_AMT,
    O_KEY_PAN, O_VEL_PAN, O_CUTOFF, O_EXCITER, O_VEL_EG_R /* velocity -> env 1 attack */, O_KEY_EG_R,
    O_PEG_AMT, O_PEG_RATE /* 100 = held */, O_VEL_PEG_A, O_LEVEL,
    O_OUTPUT = 82 /* bus bits A B C D */, O_WAVE_EXP = 83, O_SIZE = 84,
};

/* ---------- wave sequences (8784 bytes per bank) ---------- */
#define WS_STEP_AT      512
#define WS_SEQNAME_AT   (512 + WS_NSTEP * 16)
enum { SQ_LINK = 0, SQ_SLINK = 2, SQ_LOOP_START = 4, SQ_LOOP_END, SQ_LOOP_COUNT, SQ_START_STEP, SQ_MOD_SRC, SQ_MOD_AMT,
       SQ_DYNO = 10, SQ_START_TIME = 12, SQ_TIME = 14 };
enum { ST_FLINK = 0, ST_BLINK = 2, ST_LLINK = 4, ST_WAVE_HI = 6, ST_WAVE, ST_COARSE, ST_FINE, ST_XFADE = 10,
       ST_DURATION = 12, ST_LEVEL = 14, ST_MOD_INDEX };

/* ---------- wave ROM (store.c -> engine) ---------- */
struct ws_wave { char name[10]; uint8_t kind, nzones; uint16_t first, pad; };
/* pitch: of the sample, in cents; fixed: the sample plays at that pitch whatever the key */
struct ws_zone { uint8_t top, fixed; int16_t pitch; uint16_t sample, pad2; };
struct ws_sample { uint32_t start, loop, end; uint8_t looped, pad[3]; };

/* a set of waves: the ROM (0) or a card (1-6); wave 0 here is patch wave number 32 */
struct ws_set {
    const struct ws_wave *wave;
    const struct ws_zone *zone;
    const struct ws_sample *sample;
    const int16_t *pcm;
    int nwaves;                         /* 0: not loaded */
};

struct ws_rom {
    struct ws_set set[1 + WS_CARDS];
    uint32_t rate, pcm_words;           /* pcm_words: of the ROM and the cards */
    /* from Korg's plugin (WS.bin "CRV1"): envelope ticks per time, fall curve, LFO rate, LFO delay / fade ticks */
    const float *eg_ticks, *fall;
    const uint16_t *lfo_rate, *lfo_ticks;
};
extern struct ws_rom ws_rom;

/* ---------- the banks ---------- */
struct ws_bank {
    uint8_t perf[WS_NPERF * WS_PERF_SIZE];
    uint8_t patch[WS_NPATCH * WS_PATCH_SIZE];
    uint8_t seq[WS_SEQ_SIZE];
};
extern struct ws_bank *ws_banks;        /* [WS_BANKS]: what plays */

/* ---------- the sound that plays (store.c writes it while ws_ready is 0) ---------- */
struct ws_part {
    uint8_t patch[WS_PATCH_SIZE];
    const uint8_t *seq[4];              /* each oscillator's wave sequence bank, or 0 */
    uint8_t card[4];                    /* each oscillator's card (0 the ROM): its waves and its sequence's 0xC0 steps */
    uint8_t level, output, mode, key_lo, key_hi, vel_lo, vel_hi, sustain;
    int8_t transpose, detune;
    uint16_t delay_ms;
};
struct ws_sound {
    uint8_t patch_only, nparts;
    struct ws_part p[WS_PARTS];
    uint8_t fx[21];
    char name[17];
};
extern struct ws_sound ws_cur;
extern volatile int ws_ready;           /* 0 while nothing is loaded: the engine then cuts all voices */
extern volatile uint32_t ws_loads;      /* counts the sound changes */
extern volatile uint32_t ws_blocks;

/* ---------- parameters (the player's own; the sound is not edited) ---------- */
enum {
    P_VEC_X, P_VEC_Y,                           /* the joystick (CC16 / 17): 64 = centre */
    P_CUTOFF, P_ATTACK, P_RELEASE,              /* knobs on top of the sound */
    P_VOLUME, P_TRANSPOSE, P_TUNE,
    P_FX,                                       /* the standard effects block (sdk/fxstd.h): filled from the
                                                 * performance when a sound loads */
    NPARAM = P_FX + VA_FXP_COUNT
};
#define NPAGES (4 + VA_FX_NPAGES)
extern volatile uint8_t ws_value[NPARAM];
extern volatile uint8_t ws_edited, ws_channel, ws_voices, ws_jump, ws_preview, ws_panic;
/* our user patches (sdk/patch.h, B:\BNK\Mod-WS.bnk): a list entry (bank, card or file) and one of its sounds, with
 * the parameters above; MIDI CC32 = 2 selects them */
extern volatile uint8_t ws_user;        /* the sound playing is one of them (U:), else a sound of the entry (P: / C:) */
extern char ws_uname[17];                 /* its name */
extern const struct va_param ws_params[NPARAM];
extern const struct va_page ws_pages[NPAGES];
void ws_set(int param, int value);
void ws_format(int param, int value, char *out);
void ws_params_init(void);
void ws_patches_init(void);             /* the user patches (menu.c) */
void ws_panel_init(void);

/* ---------- engine -> panel ---------- */
extern volatile uint32_t ws_cpu;
extern volatile uint8_t ws_voice_limit, ws_active;

/* ---------- store ---------- */
enum { WS_IDLE, WS_LOADING, WS_OK, WS_ERROR };
/* the list: the factory banks first (RAM1 ... ROM11, then the cards whose file is there), then the files of
 * B:\SYX\WS\ */
struct ws_entry { char file[WS_NAME]; };
extern volatile uint8_t ws_state;
extern const char *volatile ws_error;
extern struct ws_entry ws_entries[WS_FACTORY_BANKS + WS_CARDS + WS_MAX_FILES];
extern volatile int ws_nentries, ws_entry, ws_nsounds, ws_sound;
extern int ws_nperfs, ws_npatches;     /* of the entry: sounds 0.. are its patches, then its performances */
extern char ws_entry_name[17];
extern volatile uint32_t ws_listrev;
extern const char *const ws_bank_names[WS_BANKS];

void ws_request_sound(int sound);
void ws_request_entry(int entry);       /* and its first sound */
void ws_request_program(int entry, int multi, int number);    /* entry < 0 = the current one; multi 0 = patch, 1 = performance */
void ws_sound_name(int sound, char *out);       /* "P:Wave Dance" patch, "C:Ski Jam" performance; 19 bytes */
void ws_sound_place(int sound, char *out);      /* "RAM1 perf 00", 17 bytes */
void ws_service(void);                  /* CHLD task */
int ws_len(const char *s);

/* SysEx parsing, also used by the PC tests: loads the dumps found in buf into banks[]; sets bit b of *which for each
 * bank b it wrote; returns the number of dumps */
int ws_parse_syx(const uint8_t *buf, uint32_t len, struct ws_bank *banks, uint32_t *which);

int ws_busy(void);                     /* a sound is loading or asked for */
#endif
