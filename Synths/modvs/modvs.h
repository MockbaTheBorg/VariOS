/* Mod-VS: a Roland V-Synth 2.0 player on the VariOS. It plays the V-Synth's 512 factory patches and 224 preset
 * waves (VS.bin and PATCH.bin in B:\ROM\VS\, made by vsrom.py from the V-Synth 2.00 update) and V-Synth patch files
 * (.p00) in B:\VS\, through our own engine: no Roland synth code.
 *
 * engine.c          float: voices (2 OSC, MOD, 2 COSM, TVA, 13 envelopes, 5 LFOs), arpeggio, MIDI, render
 * dsp.c             float: oscillators, VariPhrase grains, COSM processors (render code)
 * store.c           integer: ROM file, factory bank, patch files, patch decoding, save (CHLD task, va_service)
 * menu.c            integer: front panel, effects, settings file, remote control
 * vsfields.h        generated (vsfields.py): where each patch parameter sits in the patch body
 *
 * Sources and checks: README.md. */
#ifndef MODVS_H
#define MODVS_H

#include <stdint.h>
#include "ui.h"
#define VA_FX_NAMES
#include "fxstd.h"
#include "vsfields.h"

#define VS_ROM_DIR      "B:\\ROM\\VS\\"
#define VS_USER_DIR     "B:\\VS\\"
#define VS_ROM_FILE     VS_ROM_DIR "VS.bin"
#define VS_BANK_FILE    VS_ROM_DIR "PATCH.bin"
#define VS_BODY         5370            /* patch body */
#define VS_P00_HEAD     32              /* .p00: "\0\x1eSVD0", "PATaKATE", u32 BE 0x20, u32 BE 0x14FA, then the body */
#define VS_BANK_HEAD    48
#define VS_FACTORY      512
#define VS_MAX_FILES    256
#define VS_NAME         64
#define VS_ZONES        16
#define VS_MAX_VOICES   24              /* the V-Synth's own count */
#define VS_DEF_VOICES   8
#define VS_MIN_VOICES   1

/* ---------- wave ROM (store.c -> engine) ---------- */
struct vsy_wave {
    char name[16];
    uint32_t first, len, loop_start, loop_end, tempo;   /* PCM word, samples; tempo * 10000 */
    uint16_t period;                    /* analysed pitch period in 1/16 samples, 0 = none */
    uint8_t key, loop_mode;             /* original key; 0 one shot, 1 forward, 2 alternate */
    uint32_t loop2_start, loop2_end;
};
struct vs_rom {
    const struct vsy_wave *wave;
    const int16_t *pcm;
    uint32_t pcm_words;
    int nwaves;
};
extern struct vs_rom vs_rom;

/* ---------- a decoded patch (values = raw - bias, as the V-Synth shows them) ---------- */
struct vsy_patch {
    char name[13];
    uint8_t nzones;
    uint8_t zone_top[VS_ZONES];         /* the highest key of each zone */
    int32_t c[VC_N];
    int32_t z[VS_ZONES][VZ_N];
};
void vs_decode(const uint8_t *body, struct vsy_patch *p);
int32_t vs_getbits(const uint8_t *body, uint32_t bit, int width);
void vs_putbits(uint8_t *body, uint32_t bit, int width, uint32_t v);
void vs_put_common(uint8_t *body, int field, int32_t value);     /* a VC_ field, clamped to its range */

/* ---------- the sound that plays (store.c writes it while vs_ready is 0) ---------- */
extern struct vsy_patch vs_cur;
extern uint8_t vs_cur_body[VS_BODY];   /* as loaded: Save writes it back with the effects block */
extern volatile int vs_ready;
extern volatile uint32_t vs_loads;
extern volatile uint32_t vs_blocks;

/* ---------- parameters (the player's own; the patch itself is not edited, apart from its effects) ---------- */
enum {
    P_PAD_X, P_PAD_Y,                           /* the Time Trip pad (CC16 / 17): 64 = centre = not touched */
    P_KNOB1, P_KNOB2,                           /* the C1 / C2 knobs (matrix sources KNOB1 / 2), CC18 / 19 */
    P_CUTOFF, P_RESO, P_ATTACK, P_RELEASE,      /* offsets on top of the patch */
    P_VOLUME, P_TRANSPOSE, P_TUNE, P_ARP,       /* P_ARP: 0 as the patch, 1 off, 2 on */
    P_FX,
    NPARAM = P_FX + VA_FXP_COUNT
};
#define NPAGES (7 + VA_FX_NPAGES)
extern volatile uint8_t vs_value[NPARAM];
extern volatile uint8_t vs_edited, vs_channel, vs_voices, vs_jump, vs_preview, vs_panic;
extern const struct va_param vs_params[NPARAM];
extern const struct va_page vs_pages[NPAGES];
void vs_set(int param, int value);
void vs_format(int param, int value, char *out);
void vs_params_init(void);
void vs_panel_init(void);

/* ---------- engine -> panel ---------- */
extern volatile uint32_t vs_cpu;
extern volatile uint8_t vs_voice_limit, vs_active, vs_beam_l, vs_beam_r;

/* ---------- store ---------- */
enum { VS_IDLE, VS_LOADING, VS_OK, VS_ERROR };
/* the list: the factory bank, then the .p00 files of B:\VS\ (sorted) */
struct vsy_entry { char file[VS_NAME]; };
extern volatile uint8_t vs_state;
extern const char *volatile vs_error;
extern struct vsy_entry vs_files[VS_MAX_FILES];
extern volatile int vs_nfiles, vs_sound;        /* sound: 0..511 factory, 512.. the files */
extern volatile uint32_t vs_listrev;
#define vs_nsounds (VS_FACTORY + vs_nfiles)

void vs_request_sound(int sound);
/* the current patch with the effects block into B:\VS\: over file (0..vs_nfiles-1), or -1 a new VSnnn.p00 */
void vs_request_save(const char *name12, int file);
void vs_request_rename(const char *name12);   /* the current patch; one of the files is written with the new name */
void vs_request_delete(int file);
void vs_sound_name(int sound, char *out);       /* "P:Da 'V' Code" / "U:My Patch"; 20 bytes */
void vs_file_name(int file, char *out);         /* the patch name in a file, 13 bytes */
void vs_service(void);                  /* CHLD task */
void vs_effects_to_body(uint8_t *body); /* menu.c: the effects block into a patch body */
extern volatile uint8_t vs_save_state;  /* VSR_SAVE_* */
extern const char *volatile vs_save_msg;

int vs_busy(void);                     /* a sound is loading or asked for */
#endif
