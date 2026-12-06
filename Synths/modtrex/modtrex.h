/* Mod-TRex: Korg TRITON Extreme programs, combinations, drum kits and arpeggiator on the VariOS, from the
 * TRITON Extreme's own ROM (B:\ROM\TRITON\, made by trexrom.py) and Korg PCG files (B:\PCG\TRITON\).
 *
 * engine.c          float: voices, arpeggiator, MIDI, render (interrupts masked, never calls the firmware)
 * store.c           integer: ROM tables, the sample cache, PCG files, sound selection (CHLD task via va_service)
 * menu.c            integer: front panel, effects, settings file
 *
 * Programs, combinations, drum kits and arpeggio patterns are kept as the TRITON's own bytes: the record layouts of
 * the TRITON Extreme MIDI Implementation (TABLE 1, 3, 7, 8), which the PCG banks hold as they are. The offsets are
 * the PR_, CB_, DK_ and AP_ below. Sources and checks: README.md. */
#ifndef MODTREX_H
#define MODTREX_H

#include <stdint.h>
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define TX_ROM_DIR      "B:\\ROM\\TRITON\\"
#define TX_PCG_DIR      "B:\\PCG\\TRITON\\"
#define TX_FACTORY      "FACTORY.PCG"
#define TX_NAME         64
#define TX_MAX_FILES    120
#define TX_REGIONS      9               /* 0 internal, 1..8 = PCG bank codes 6..13 (EXB-PCM regions) */
#define TX_PROG_SIZE    540
#define TX_COMBI_SIZE   448
#define TX_KIT_SIZE     4112
#define TX_PAT_SIZE     320
#define TX_BANKS        12              /* A-E, H-N (the PCG's EXB A-G): programs and combinations */
#define TX_KITS         144             /* 0-143 from the PCG; 144-152 are the GM kits of the ROM */
#define TX_GM_KITS      9
#define TX_PATTERNS     507             /* user patterns U000-U506 (pattern numbers 5-511) */
#define TX_TIMBRES      8
#define TX_MAX_VOICES   64              /* one voice per sounding oscillator */
#define TX_DEF_VOICES   40
#define TX_MIN_VOICES   4
#define TX_MAX_HELD     16              /* arpeggiator notes */

/* ---------- program record (TABLE 1, 540 bytes) ---------- */
enum {
    PR_NAME = 0,
    PR_IFX = 16,                        /* 5 x 24: 16 parameter bytes, type, on/chain, 2, pan, bus, send 1, send 2 */
    PR_MFX1 = 136, PR_MFX1_TYPE = 152, PR_MFX1_ON = 153, PR_MFX2 = 156, PR_MFX2_TYPE = 172, PR_MFX2_ON = 173,
    PR_MFX1_RET = 176, PR_MFX2_RET = 177,
    PR_ARP_TEMPO = 192, PR_ARP_SW = 193, PR_ARP = 194, /* 10 bytes, AR_ below */
    PR_MODE = 204,                      /* b0-1 0 single 1 double 2 drums, b2 mono, b3 legato, b4-5 priority, b6 single trigger, b7 hold */
    PR_BUS = 205, PR_CATEGORY = 206, PR_SCALE = 207,
    PR_PEG = 216,                       /* pitch EG: start, attack time, attack level, decay time, release time, release level */
    PR_PEG_AMS1 = 222, PR_PEG_AMS1_INT, PR_PEG_AMS2, PR_PEG_AMS2_INT, PR_PEG_AMST, PR_PEG_AMST_INT,
    PR_OSC1 = 230, PR_OSC2 = 384,       /* 154 bytes each, O_ below */
};
#define IFX_SIZE 24
/* arpeggiator settings (10 bytes; program 194, combination 194 / 204) */
enum { AR_PATTERN, AR_OCT_RES /* b0-1 octave-1, b2-4 resolution, b5 pattern bit 8 */, AR_GATE, AR_VEL, AR_SWING,
       AR_FLAGS /* sort, latch, key sync, keyboard */, AR_TOP_KEY, AR_BOTTOM_KEY, AR_TOP_VEL, AR_BOTTOM_VEL };

/* oscillator block (154 bytes) from PR_OSC1 / PR_OSC2 */
enum {
    O_HI_MS = 0,                        /* b7 start offset, b6 reverse, b0-6 multisample MSB; then LSB; drums: the kit */
    O_HI_BANK = 2, O_HI_LEVEL = 3, O_LO_MS = 4, O_LO_BANK = 6, O_LO_LEVEL = 7,
    O_DELAY = 8, O_VEL_SW = 9, O_VEL_BOTTOM = 10, O_VEL_TOP = 11,
    O_LFO1 = 12, O_LFO2 = 22,           /* 10 bytes each, L_ below */
    O_OCTAVE = 32, O_TRANSPOSE, O_TUNE /* BE int16 cents */, O_PITCH_AMS = 36, O_PITCH_AMS_INT, O_SLOPE,
    O_PEG_INT, O_PEG_AMS, O_PEG_AMS_INT, O_LFO1_PITCH, O_LFO2_PITCH, O_PORTA, O_PORTA_TIME,
    O_JS_X_UP, O_JS_X_DOWN, O_RIBBON, O_LFO1_JSY = 50, O_LFO2_JSY, O_LFO1_AMS, O_LFO1_AMS_INT, O_LFO2_AMS, O_LFO2_AMS_INT,
    O_FILTER_TYPE = 56, O_TRIM, O_RESO, O_RESO_AMS, O_RESO_AMS_INT, O_FEG_AMS, O_FLFO1_AMS, O_FLFO2_AMS,
    O_FILTER_A = 64, O_FILTER_B = 79,   /* 15 bytes each, F_ below */
    O_FEG = 94,                         /* start, attack t, attack l, decay t, break l, slope t, sustain l, release t, release l */
    O_FEG_SW1 = 103, O_FEG_SW2, O_FEG_SWL, O_FEG_AMS_T1, O_FEG_AMS_T1_INT, O_FEG_AMS_T2, O_FEG_AMS_T2_INT,
    O_FEG_AMS_L, O_FEG_AMS_L_INT,
    O_FKEY_LOW = 112, O_FRAMP_LOW, O_FKEY_HIGH, O_FRAMP_HIGH,
    O_AMP_LEVEL = 116, O_AMP_VEL, O_AMP_AMS, O_AMP_AMS_INT, O_AMP_LFO1, O_AMP_LFO2, O_AMP_LFO1_AMS, O_AMP_LFO1_AMS_INT,
    O_AMP_LFO2_AMS, O_AMP_LFO2_AMS_INT,
    O_AEG = 126,                        /* start, attack t, attack l, decay t, break l, slope t, sustain l, release t */
    O_AEG_AMS_T1 = 134, O_AEG_AMS_T1_INT, O_AEG_AMS_T2, O_AEG_AMS_T2_INT, O_AEG_AMS_L, O_AEG_AMS_L_INT,
    O_AEG_SW1 = 140, O_AEG_SW2, O_AEG_SWL,
    O_AKEY_LOW = 144, O_ARAMP_LOW, O_AKEY_HIGH, O_ARAMP_HIGH,
    O_PAN = 149 /* 0 random, 1..127; b7 use the kit's */, O_PAN_AMS, O_PAN_AMS_INT, O_SEND1, O_SEND2,
};
/* LFO (10 bytes) */
enum { L_WAVE /* b0-4 wave, b7 key sync */, L_FREQ, L_OFFSET, L_DELAY, L_FADE, L_SYNC, L_AMS1, L_AMS1_INT, L_AMS2, L_AMS2_INT };
/* filter A / B (15 bytes) */
enum { F_FREQ, F_KBD, F_AMS1, F_AMS1_INT, F_AMS2, F_AMS2_INT, F_EG_INT, F_EG_VEL, F_LFO1, F_LFO2, F_LFO1_JSY, F_LFO2_JSY,
       F_EG_AMS_INT, F_LFO1_AMS_INT, F_LFO2_AMS_INT };

/* ---------- combination record (TABLE 3, 448 bytes) ---------- */
enum { CB_ARP_TEMPO = 192, CB_ARP_SW = 193 /* b0 switch, b1 run A, b2 run B */, CB_ARP_A = 194, CB_ARP_B = 204,
       CB_CATEGORY = 214, CB_TIMBRE = 224 };
enum { T_PROG, T_BANK, T_CHANNEL /* b0-4 channel (16 global), b5-7 status 0 INT */, T_BSMSB, T_BSLSB, T_VOLUME,
       T_BEND /* 0xE7 = the program's */, T_TRANSPOSE, T_DETUNE /* BE int16 */, T_DELAY = 10, T_PAN, T_SEND1, T_SEND2,
       T_IFX45, T_IFX12, T_BUS, T_FILT1, T_FILT2, T_MODE /* b0-1 force mode, b2-3 osc select, b4-5 arp */, T_PORTA,
       T_KEY_TOP, T_KEY_BOTTOM, T_KEY_SLOPE, T_VEL_TOP, T_VEL_BOTTOM, T_VEL_SLOPE, T_MOSS, T_SIZE };

/* ---------- drum kit (TABLE 7: 16 name bytes, then 128 keys of 32) ---------- */
enum { DK_HI = 0, DK_LO = 12,           /* 12 bytes each: bank, flags, sample MSB, LSB, level, transpose, tune,
                                         * attack, decay, cutoff, resonance, - */
       DK_PAN = 24, DK_BUS, DK_SEND1, DK_SEND2, DK_GROUP, DK_FLAGS /* b0 voice assign, b2 / b3 note on / off */,
       DK_VEL_SW, DK_KEY = 32 };
enum { DS_BANK, DS_FLAGS, DS_MSB, DS_LSB, DS_LEVEL, DS_TRANSPOSE, DS_TUNE, DS_ATTACK, DS_DECAY, DS_CUTOFF, DS_RESO };

/* ---------- arpeggio pattern (TABLE 8, 320 bytes) ---------- */
enum { AP_MODE = 16 /* b0-1 octave motion, b2-3 type, b4 fixed note, b5 all tones */, AP_LENGTH = 17,
       AP_TONES = 20, AP_STEPS = 32 /* 48 x 6: pitch, gate, velocity, flam, tones 8-11, tones 0-7 */ };

/* ---------- ROM (store.c -> engine) ---------- */
struct tx_ms { char name[16]; uint16_t first; uint8_t nzones, flags; };
struct tx_zone { uint16_t sample; uint8_t top, root; int8_t tune, level; uint8_t group, pad; };  /* sample bit 15: internal; level 0 = as is */
struct tx_sample {
    uint32_t start, ostart, loop, end, rstart, rend;   /* words, relative to lo */
    uint32_t lo, words;                 /* the span in the ROM file */
    int16_t pitch;                      /* 1/128 semitone against 48 kHz */
    uint8_t flags, pad;                 /* bit 7 one-shot, 0x20 reverse loop, 0x04 no start offset */
};
struct tx_region {
    uint8_t present, code;
    uint16_t nms, nzones, nsamples, ndrums;
    const struct tx_ms *ms;
    const struct tx_zone *zone;
    const struct tx_sample *sample;
    const uint16_t *drum;
    uint32_t *loc;                      /* per sample: its words in the cache + 1, 0 = not loaded */
    uint32_t *stamp;
    uint32_t pcm_at;                    /* file offset of the PCM */
    char file[16], label[17];
};
extern const char *volatile tx_missing;   /* a ROM file the sound needs that is not on the card, or 0 */
extern struct tx_region tx_rom[TX_REGIONS];
/* the filter's tables (INT.bin "FLT1", from Korg's TRITON Extreme engine; trexrom.py filter_block): the pole x 32768
 * at 48 kHz for a cutoff index 0, 8, .. 4096, then the most resonance a pole allows and the input gain for a
 * resonance (by pole >> 10, resonance >> 10); the filter EG's rates (engine.c keg_*) */
#define TX_FLT_CUTOFF   514
#define TX_FLT_RESO     33
#define TX_FLT_EG       (TX_FLT_CUTOFF + 2 * TX_FLT_RESO)   /* then the EG rates: rise[100], fall[800], mod[256] */
#define TX_FLT_WORDS    (TX_FLT_EG + 100 + 800 + 256)
extern const uint16_t *tx_flt;
extern int16_t *tx_cache;               /* the sample cache */
int tx_region_of(int code);             /* PCG bank code -> region, or -1 */

/* ---------- the sound that plays (store.c writes it while tx_ready is 0) ---------- */
struct tx_timbre {
    uint8_t prog[TX_PROG_SIZE];
    int8_t kit;                         /* drum program: index into tx_cur.kits, else -1 */
    uint8_t channel;                    /* 0-15, 16 = the global channel */
    uint8_t volume, pan;                /* pan 0 random, 1..127, 255 = the program's */
    uint8_t key_top, key_bottom, vel_top, vel_bottom;
    int8_t transpose, bend;             /* bend: semitones, 127 = the program's */
    int16_t detune;                     /* cents */
    uint8_t delay;                      /* key-on delay, the MIDI Implementation's *1-5 code */
    uint8_t osc_select, force_mode, arp; /* osc 0 both 1 OSC1 2 OSC2; force 0 program 1 poly 2 mono 3 mono legato; arp 0 off 1 A 2 B */
    uint8_t send1, send2, porta;        /* 255 = the program's */
    uint8_t ifx;                        /* the IFX the timbre plays through (0 none, 1-5) */
};
struct tx_arp {
    uint8_t on, set[10];                /* AR_ */
    uint8_t pattern[TX_PAT_SIZE];       /* user patterns; presets P0-P4 have none */
    uint16_t number;                    /* 0-4 presets, 5.. user */
};
struct tx_sound {
    uint8_t combi, ntimbres;
    struct tx_timbre t[TX_TIMBRES];
    uint8_t nkits;
    uint8_t kits[TX_TIMBRES][TX_KIT_SIZE];
    uint8_t tempo;                      /* 40..240 */
    struct tx_arp arp[2];
    uint8_t send_rv, send_ch;           /* which send feeds the VariOS reverb / chorus: 0 none, 1 send 1, 2 send 2 */
    uint8_t rv_type, ch_type, mfx_type, rv_wet, ch_wet, mfx_wet; /* VariOS types (menu.c puts them in the block); mfx 0xFF none */
    char name[17];
};
extern struct tx_sound tx_cur;
extern volatile int tx_ready;           /* 0 while nothing is loaded: the engine then cuts all voices */
extern volatile uint32_t tx_loads;      /* counts the sound changes */
extern volatile uint32_t tx_blocks;

/* ---------- parameters (the player's own; the sound is not edited) ---------- */
enum {
    P_CUTOFF, P_RESO, P_EGINT,                  /* knobs on top of the sound (64 = as the sound) */
    P_ATTACK, P_DECAY, P_RELEASE,
    P_ARP, P_TEMPO, P_GATE,                     /* arpeggiator: 0 as the sound, 1 off, 2 on; tempo 0 = the sound's */
    P_VOLUME, P_TRANSPOSE, P_TUNE,
    P_FX,                                       /* the standard effects block (sdk/fxstd.h) */
    NPARAM = P_FX + VA_FXP_COUNT
};
#define NPAGES (5 + VA_FX_NPAGES)
extern volatile uint8_t tx_value[NPARAM];
extern volatile uint8_t tx_edited, tx_channel, tx_voices, tx_jump, tx_preview, tx_panic;
/* our user patches (sdk/patch.h, B:\BNK\Mod-TRex.bnk): a list entry (bank / PCG file) and one of its sounds, with
 * the parameters above; MIDI CC32 = 2 selects them */
extern volatile uint8_t tx_user;        /* the sound playing is one of them (U:), else a sound of the entry (P: / C:) */
extern char tx_uname[13];               /* its name */
extern const struct va_param tx_params[NPARAM];
extern const struct va_page tx_pages[NPAGES];
int tx_own_tempo10(void);                /* menu.c: the sound's tempo x 10, for the framework's menu */
void tx_set(int param, int value);
void tx_format(int param, int value, char *out);
void tx_params_init(void);
void tx_patches_init(void);             /* the user patches (menu.c) */
void tx_panel_init(void);

/* ---------- engine -> panel ---------- */
extern volatile uint32_t tx_cpu;
extern volatile uint8_t tx_voice_limit, tx_active;

/* ---------- store ---------- */
enum { TX_IDLE, TX_LOADING, TX_OK, TX_ERROR };
/* the list: the factory banks (A-D, G, g(d), H-N; factory bank E holds only init programs, so it is not listed),
 * then the PCG files of B:\PCG\TRITON\ */
#define TX_LIST_BANKS   13
struct tx_entry { char file[TX_NAME]; };
extern volatile uint8_t tx_state, tx_percent;
extern const char *volatile tx_error;
extern struct tx_entry tx_entries[TX_LIST_BANKS + TX_MAX_FILES];
extern volatile int tx_nentries, tx_entry, tx_nsounds, tx_sound;
extern int tx_nprogs, tx_ncombis;       /* of the entry: sounds 0.. are its programs, then its combinations */
extern char tx_entry_name[17];
extern volatile uint32_t tx_listrev;
extern uint32_t tx_cache_words, tx_cache_used;

void tx_request_sound(int sound);
void tx_request_entry(int entry);       /* and its first sound */
void tx_request_program(int entry, int combi, int number);    /* entry < 0 = the current one */
void tx_sound_name(int sound, char *out);       /* "P:Name" program, "C:Name" combination; 19 bytes */
void tx_service(void);                  /* CHLD task */
int tx_len(const char *s);

/* PCG banks (store.c; the PC tests read them too) */
struct tx_banks {
    uint8_t prog[TX_BANKS][128][TX_PROG_SIZE];
    uint8_t combi[TX_BANKS][128][TX_COMBI_SIZE];
    uint8_t kit[TX_KITS][TX_KIT_SIZE];
    uint8_t pattern[TX_PATTERNS][TX_PAT_SIZE];
};
extern struct tx_banks *tx_banks;
/* reads a PCG file into banks; sets bit b of *progs / *combis for each bank b it wrote. 0 or a message */
const char *tx_read_pcg(const char *path, struct tx_banks *b, uint32_t *progs, uint32_t *combis);

int tx_busy(void);                     /* a sound is loading or asked for */
#endif
