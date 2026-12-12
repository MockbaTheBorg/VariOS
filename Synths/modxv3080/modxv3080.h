/* Mod-XV3080: Roland XV-3080 patches with the XV-3080 internal waves and the SRX cards (.bin files in B:\ROM\XV\,
 * made by Tools/rom/modxv3080/xvcard.py).
 *
 * engine.c          float: voices, MIDI, render (interrupts masked, never calls the firmware)
 * store.c           integer: sample memory, files, loading (CHLD task through va_service)
 * params.c, menu.c  integer: front panel, effects, settings file */
#ifndef MODXV3080_H
#define MODXV3080_H

#include <stdint.h>
#include "xvpatch.h"
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define XV_MAX_BANKS    40
#define XV_NAME         64              /* file name, including NUL */
#define XV_PATH         80
#define XV_BANK_NAME    16
#define XV_ZONES        128             /* zones of one multisample, at most one per key */
#define XV_MAX_VOICES   48              /* one voice per sounding wave: a stereo tone takes two */
#define XV_DEF_VOICES   32
#define XV_MIN_VOICES   4
#define XV_RKEY_LO      21              /* the note of a rhythm set's first key */

/* ---------- loader -> engine ---------- */

struct xv_wave {
    const int16_t *data;                /* data[loop_end] repeats data[loop_start] */
    uint32_t start;                     /* first frame played; above loop_start on a few samples */
    uint32_t loop_start, loop_end;      /* loop_end is one past the last frame (also for one-shots) */
    int32_t tune, loop_tune;            /* 0.1 cent to add to the pitch; loop_tune only inside the loop */
    uint32_t rate;                      /* sample rate, Hz */
    uint8_t looped, root, volume;
};

struct xv_zones {
    uint16_t n;                         /* 0 = no wave */
    uint8_t hikey[XV_ZONES];
    const struct xv_wave *wave[XV_ZONES];
};

struct xv_loaded {
    struct xv_patch patch;
    struct xv_zones wave[4][2];         /* per tone: left (or mono) and right wave */
    const struct xv_rkey *keys;         /* a rhythm set: its keys (notes 21..108); 0 = a patch */
    const struct xv_wave *kwave[XV_RKEYS][4][2];        /* the wave of each key's layers, left and right */
};

extern struct xv_loaded xv_cur;
/* The edit buffer: the chosen patch with the changes made to it. xv_cur.patch is the copy that plays; a changed
 * parameter goes into both (params.c). */
extern struct xv_patch xv_edit;
extern volatile int xv_ready;           /* 0 while nothing is loaded: the engine then cuts all voices */
extern volatile uint32_t xv_blocks;     /* render counter */
void xv_fx_follow(void);                /* menu.c: the next loaded patch sets the effects block */
extern volatile uint32_t xv_patch_loads; /* patches loaded (store.c): the effects block follows a new one */
extern volatile uint32_t xv_loads;      /* counts the loads that took the sample memory */

/* ---------- parameters ---------- */
/* the player's own settings and the selectors; the patch parameters (params.c) follow from P_PATCH on */
enum {
    P_CUTOFF, P_RESO, P_ATTACK, P_RELEASE,      /* knobs on top of the patch: end with it */
    P_VOLUME, P_TRANSPOSE, P_TUNE,
    P_FX,                                       /* the standard effects block (sdk/fxstd.h): filled from the XV
                                                 * patch when one is chosen, kept in our user patches; the sends
                                                 * scale the tones' own (64 = as the patch) */
    P_TONE = P_FX + VA_FXP_COUNT, P_LFO, P_CTRL,                  /* which tone (4 = all), LFO, matrix control */
    P_PATCH
};
#define NPARAM  (P_PATCH + 129)

extern volatile uint8_t xv_value[NPARAM], xv_dirty;
extern volatile uint8_t xv_channel;     /* 0 = omni, 1..16 */
extern volatile uint8_t xv_voices;
extern volatile uint8_t xv_jump;
extern volatile uint8_t xv_preview, xv_panic;
extern volatile uint8_t xv_edited;

/* ---------- engine -> panel ---------- */
extern volatile uint32_t xv_cpu;        /* percent of a block, busiest of the last half second */
extern volatile uint8_t xv_voice_limit, xv_active;

/* ---------- loader (store.c) ---------- */
enum { XV_IDLE, XV_LOADING, XV_OK, XV_ERROR };

struct xv_bank_file { char file[XV_NAME]; };

extern volatile uint8_t xv_state;
extern volatile uint8_t xv_percent;             /* of the running load */
extern volatile uint32_t xv_listrev;            /* counts changes of the bank or patch list */
extern const char *volatile xv_error;
extern struct xv_bank_file xv_banks[XV_MAX_BANKS];
extern volatile int xv_nbanks, xv_bank, xv_npatches, xv_patchno;
extern char xv_bank_name[XV_BANK_NAME + 1];
extern uint32_t xv_used_bytes, xv_total_bytes;

/* requests (panel, MIDI): carried out by xv_service(); the latest wins */
void xv_request_patch(int patch);
void xv_request_bank(int bank);                 /* loads its first patch */
void xv_request_program(int bank, int patch);   /* bank < 0 = the current one */
void xv_patch_name(int patch, char *out);       /* 13 bytes */
void xv_request_waves(void);                    /* the edit buffer's waves or tone switches changed */
void xv_request_revert(void);                   /* the chosen patch again, as stored */
int xv_loading(void);

/* patches of our bank (sdk/patch.h), kept in store.c */
extern char xv_name[17];                  /* the current patch's name */
extern volatile uint8_t xv_named;       /* the sound is a user patch, not the file's patch xv_patchno */
void xv_apply_patch(const uint8_t *values, const uint8_t *extra, int extra_len);
int xv_capture_patch(uint8_t *extra);
void xv_rename(void);
void xv_service(void);                          /* CHLD task */

uint32_t xv_udiv(uint32_t n, uint32_t d);
int xv_len(const char *s);

/* ---------- panel (menu.c, params.c) ---------- */
#define NPAGES (16 + VA_FX_NPAGES)
extern const struct va_param xv_params[NPARAM];
extern const struct va_page xv_pages[NPAGES];
void xv_format(int param, int value, char *out);
void xv_params_init(void);
void xv_params_view(void);                      /* the patch parameters, from the edit buffer */
void xv_params_patch(void);                     /* another patch: the knobs on its sound go back to neutral */
void xv_set(int param, int value);
void xv_panel_init(void);

int xv_busy(void);                     /* a sound is loading or asked for */
#endif
