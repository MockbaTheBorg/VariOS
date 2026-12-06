/* Mod-JV80: Roland JV-80 patches and wave cards (.bin files in B:\ROM\JV\, made by jvcard.py).
 *
 * engine.c          float: voices, MIDI, render (interrupts masked, never calls the firmware)
 * store.c           integer: sample memory, files, loading (CHLD task through va_service)
 * params.c, menu.c  integer: front panel, effects, settings file */
#ifndef MODJV80_H
#define MODJV80_H

#include <stdint.h>
#include "mjpatch.h"
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define MJ_MAX_BANKS    40
#define MJ_NAME         64              /* file name, including NUL */
#define MJ_PATH         80
#define MJ_BANK_NAME    16
#define MJ_ZONES        16
#define MJ_FIRST_KEY    36              /* of a rhythm set */
#define MJ_MAX_SETS     16
#define MJ_MAX_VOICES   48              /* one voice per sounding tone */
#define MJ_DEF_VOICES   32
#define MJ_MIN_VOICES   4

/* ---------- loader -> engine ---------- */

struct mj_wave {
    const int16_t *data;                /* data[loop_end] repeats data[loop_start] */
    uint32_t start;                     /* first frame played; above loop_start on a few samples */
    uint32_t loop_start, loop_end;      /* loop_end is one past the last frame (also for one-shots) */
    int32_t tune, loop_tune;            /* 0.1 cent to add to the pitch; loop_tune only inside the loop */
    uint8_t looped, root, volume;
};

struct mj_zones {
    uint8_t n;                          /* 0 = the tone has no wave */
    uint8_t hikey[MJ_ZONES];
    const struct mj_wave *wave[MJ_ZONES];
};

struct mj_loaded {
    struct mj_patch patch;
    struct mj_zones tone[4];
    uint32_t rate;                      /* sample rate of tone's card */
    uint32_t tone_rate[4];
    /* a rhythm set in place of a patch: patch holds its common part, with all four tones off */
    uint8_t rhythm;
    struct mj_rset set;
    struct mj_zones key[MJ_RHYTHM_KEYS];        /* one zone: the wave at the key's source key */
    uint32_t key_rate[MJ_RHYTHM_KEYS];
};

extern struct mj_loaded mj_cur;
/* The edit buffer: the chosen patch with the changes made to it. mj_cur.patch is the copy that plays; a changed
 * parameter goes into both (params.c). */
extern struct mj_patch mj_edit;
extern volatile uint8_t mj_rhythm;      /* the chosen sound is a rhythm set: no tones to edit, no user patch */
extern volatile int mj_ready;           /* 0 while nothing is loaded: the engine then cuts all voices */
extern volatile uint32_t mj_blocks;     /* render counter */
void mj_fx_follow(void);                /* menu.c: the next loaded patch sets the effects block */
extern volatile uint32_t mj_patch_loads; /* patches loaded (store.c): the effects block follows a new one */
extern volatile uint32_t mj_loads;      /* counts the loads that took the sample memory */

/* ---------- parameters ---------- */
/* the player's own settings and the selectors; the patch parameters (params.c) follow from P_PATCH on */
enum {
    P_CUTOFF, P_RESO, P_ATTACK, P_RELEASE,      /* knobs on top of the patch: end with it */
    P_VOLUME, P_TRANSPOSE, P_TUNE,
    P_FX,                                       /* the standard effects block (sdk/fxstd.h): filled from the JV-80
                                                 * patch when one is chosen, kept in our user patches; the sends
                                                 * scale the tones' own (64 = as the patch) */
    P_TONE = P_FX + VA_FXP_COUNT, P_LFO, P_SOURCE,                    /* which tone (4 = all), LFO and modulation source are shown */
    P_PATCH
};
#define NPARAM  (P_PATCH + 97)

extern volatile uint8_t mj_value[NPARAM], mj_dirty;
extern volatile uint8_t mj_channel;     /* 0 = omni, 1..16 */
extern volatile uint8_t mj_voices;
extern volatile uint8_t mj_jump;
extern volatile uint8_t mj_preview, mj_panic;
extern volatile uint8_t mj_edited;

/* ---------- engine -> panel ---------- */
extern volatile uint32_t mj_cpu;        /* percent of a block, busiest of the last half second */
extern volatile uint8_t mj_voice_limit, mj_active;

/* ---------- loader (store.c) ---------- */
enum { MJ_IDLE, MJ_LOADING, MJ_OK, MJ_ERROR };

struct mj_bank_file { char file[MJ_NAME]; };

extern volatile uint8_t mj_state;
extern volatile uint8_t mj_percent;             /* of the running load */
extern volatile uint32_t mj_listrev;            /* counts changes of the bank or patch list */
extern const char *volatile mj_error;
extern struct mj_bank_file mj_banks[MJ_MAX_BANKS];
extern volatile int mj_nbanks, mj_bank, mj_npatches, mj_patchno;
extern char mj_bank_name[MJ_BANK_NAME + 1];
extern uint32_t mj_used_bytes, mj_total_bytes;

/* requests (panel, MIDI): carried out by mj_service(); the latest wins */
void mj_request_patch(int patch);
void mj_request_bank(int bank);                 /* loads its first patch */
void mj_request_program(int bank, int patch);   /* bank < 0 = the current one */
void mj_patch_name(int patch, char *out);       /* 13 bytes */
void mj_request_waves(void);                    /* the edit buffer's waves or tone switches changed */
void mj_request_revert(void);                   /* the chosen patch again, as stored */
int mj_loading(void);

/* patches of our bank (sdk/patch.h), kept in store.c */
extern char mj_name[13];                /* the current patch's name */
extern volatile uint8_t mj_named;       /* the sound is a user patch, not the file's patch mj_patchno */
void mj_factory_patch(int i, char *name, uint8_t *values, uint8_t *extra);
void mj_apply_patch(const uint8_t *values, const uint8_t *extra, int extra_len);
int mj_capture_patch(uint8_t *extra);
void mj_rename(void);
void mj_service(void);                          /* CHLD task */

uint32_t mj_udiv(uint32_t n, uint32_t d);
int mj_len(const char *s);

/* ---------- panel (menu.c, params.c) ---------- */
#define NPAGES (15 + VA_FX_NPAGES)
extern const struct va_param mj_params[NPARAM];
extern const struct va_page mj_pages[NPAGES];
void mj_format(int param, int value, char *out);
void mj_params_init(void);
void mj_params_view(void);                      /* the patch parameters, from the edit buffer */
void mj_params_patch(void);                     /* another patch: the knobs on its sound go back to neutral */
void mj_set(int param, int value);
void mj_panel_init(void);

int mj_busy(void);                     /* a sound is loading or asked for */
#endif
