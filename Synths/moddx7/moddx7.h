/* Mod-DX7: DX7-compatible six-operator FM synth.
 *
 * dx_core.c, dx_tables.c  integer: Dexed's engine (dx.h)
 * synth.c                 voices, MIDI (also DX7 SysEx), render (interrupts masked, never calls the firmware)
 * carts.c                 integer: the voice bank, .syx files, storing (CHLD task through va_service)
 * params.c, menu.c        integer: front panel and PC remote */
#ifndef MODDX7_H
#define MODDX7_H

#include <stdint.h>
#include "dx.h"
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define DY_MAX_VOICES   24
#define DY_DEF_VOICES   16              /* as the DX7 */
#define DY_MIN_VOICES   2
#define DY_MAX_PRESETS  1024            /* voices of one file: 32 banks */
#define DY_MAX_FILES    256
#define DY_PATH         200
#define DY_NAME         64

/* ---------- the edit buffers: one per part ---------- */
#define DY_PARTS 2                      /* A and B; they share the voices of the polyphony */
extern uint8_t dy_voice[DY_PARTS][DX_SIZE];
extern volatile uint32_t dy_voice_rev[DY_PARTS];    /* a value changed: playing notes are updated */
extern volatile uint32_t dy_voice_new[DY_PARTS];    /* another voice: the part's notes are cut, as in Dexed */
extern volatile uint8_t dy_part_edited[DY_PARTS];
enum { DY_SINGLE, DY_DUAL, DY_SPLIT, DY_MULTI };
#define DY_EDIT ((int)dy_value[P_EDIT])             /* the part that panel, PC and SysEx work on */

void dy_voice_init(uint8_t *v);                         /* "INIT VOICE" */
void dy_voice_unpack(uint8_t *v, const uint8_t *packed);        /* values are limited to their ranges */
void dy_voice_pack(uint8_t *packed, const uint8_t *v);
void dy_voice_clamp(uint8_t *v);
void dy_voice_name(const uint8_t *name, char *out);     /* DX_NAME_LEN + 1 bytes, printable */

/* ---------- parameters ---------- */
enum {
    /* the voice (in dy_voice) */
    P_ALG, P_FEEDBACK, P_TRANSPOSE,
    P_LFO_SPEED, P_LFO_DELAY, P_LFO_WAVE, P_LFO_PMD, P_LFO_AMD, P_PMS, P_LFO_SYNC, P_OSC_SYNC,
    P_PR1, P_PR2, P_PR3, P_PR4, P_PL1, P_PL2, P_PL3, P_PL4,
    /* the selected operator */
    P_OP, P_OP_ON, P_OL, P_MODE, P_COARSE, P_FINE, P_DETUNE, P_KVS, P_AMS,
    P_R1, P_R2, P_R3, P_R4, P_L1, P_L2, P_L3, P_L4,
    P_BP, P_LD, P_RD, P_LC, P_RC, P_RS,
    /* the instrument (kept when the voice changes) */
    P_MONO, P_BEND, P_STEP, P_PORTA, P_PORTA_TIME, P_GLISS,
    P_WHEEL_RANGE, P_WHEEL_ASSIGN, P_AT_RANGE, P_AT_ASSIGN, P_BREATH_RANGE, P_BREATH_ASSIGN,
    P_FOOT_RANGE, P_FOOT_ASSIGN,
    P_VOLUME, P_ENGINE, P_TUNE,
    P_FX,                               /* the standard effects block (sdk/fxstd.h) */
    /* the two parts */
    P_PLAYMODE = P_FX + VA_FXP_COUNT, P_EDIT, P_SPLIT, P_B_CHANNEL,
    P_A_LEVEL, P_A_PAN, P_A_OCTAVE, P_B_LEVEL, P_B_PAN, P_B_OCTAVE, P_B_DETUNE,
    NPARAM
};
#define P_REVERB        P_RVSEND
#define P_VOICE_FIRST   P_ALG
#define P_VOICE_END     P_MONO          /* parameters below this are part of the voice */

extern volatile uint8_t dy_value[NPARAM];       /* voice parameters mirror dy_voice and the selected operator */
extern volatile uint8_t dy_channel;     /* 0 = omni, 1..16 */
extern volatile uint8_t dy_voices;
extern volatile uint8_t dy_jump, dy_cc_edit;
extern volatile uint8_t dy_preview, dy_panic;
extern volatile uint8_t dy_edited;       /* of the edit part */

#define NPAGES (14 + VA_FX_NPAGES)
extern const struct va_param dy_params[NPARAM];
extern const struct va_page dy_pages[NPAGES];
void dy_params_init(void);              /* the instrument settings to their defaults, the patch bank empty */
void dy_settings_reset(void);           /* the settings only */
void dy_set(int param, int value);
void dy_refresh_values(void);           /* mirrors from dy_voice */
void dy_format(int param, int value, char *out);

/* patches (sdk/patch.h): both parts' voices and the play settings */
#define VA_FACTORY_VOICES 16            /* test/factory.c: the voices of B:\\SYX\\DX7\\Factory.syx (test/mksyx.c) */
extern char dy_name[17];                  /* of the current patch */
extern volatile uint8_t dy_user;        /* the voices come from one of our user patches (U:), not a cartridge (P:) */
void dy_factory_voice(int i, char *name, uint8_t *voice);     /* test/factory.c, for test/mksyx.c only */
void dy_patch_name_from_voice(void);    /* a voice was chosen from the bank: the patch takes its name */

/* ---------- engine -> panel ---------- */
extern volatile uint32_t dy_cpu;        /* percent of a block, busiest of the last half second */
extern volatile uint8_t dy_voice_limit, dy_active;

/* ---------- carts.c ---------- */
enum { DY_IDLE, DY_LOADING, DY_OK, DY_ERROR };
struct dy_entry { char name[DY_NAME]; uint8_t is_dir; };

extern volatile uint8_t dy_state;
extern const char *volatile dy_error;
extern const char *volatile dy_dir_error;
extern char dy_dir[DY_PATH];            /* folder shown, ends with a backslash */
extern char dy_file[DY_PATH];           /* file of the bank, "" = none, "MIDI" = received */
extern struct dy_entry dy_entries[DY_MAX_FILES];
extern volatile int dy_nentries;
extern volatile int dy_npresets;
extern volatile int dy_preset[DY_PARTS];
extern volatile uint8_t dy_cart;       /* the edit part plays a voice of the file (dy_preset), not a patch */
extern volatile uint32_t dy_listrev;
extern uint32_t dy_bank_bytes;

void dy_select(int preset);                     /* any task: bank -> edit buffer of the edit part */
void dy_select_part(int part, int preset);
void dy_voice_loaded(int part, int edited);     /* dy_voice[part] was replaced */
void dy_preset_name(int preset, char *out);     /* DX_NAME_LEN + 1 bytes */
void dy_request_entry(int entry);               /* open folder / file of dy_entries[] */
void dy_request_dir(const char *dir);
void dy_request_store(int slot);                /* edit buffer -> slot 0..31 of B:\SYX\DX7\USER.syx */
extern volatile uint8_t dy_store_state;         /* VSR_SAVE_* */
void dy_service(void);                          /* CHLD task */
void dy_bank_from_sysex(const uint8_t *packed, int n);  /* received over MIDI */
void dy_sysex(const uint8_t *d, int n);                 /* synth.c: a DX7 message F0 43 .. F7 */

/* ---------- panel ---------- */
void dy_panel_init(void);
int dy_len(const char *s);
void dy_copy(char *to, const char *from, int size);

#endif
