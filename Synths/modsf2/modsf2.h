/* Mod-SF2: sample player for SoundFont 2 (.sf2) and SFZ (.sfz) files.
 *
 * engine.c          float: voices, MIDI, render (interrupts masked, never calls the firmware)
 * store.c           integer: sample memory, files, loading (CHLD task through va_service)
 * sf2.c, sfz.c      integer: the two file formats -> struct ms_region
 * params.c, menu.c  integer: front panel
 * Everything the loader produces is in SoundFont units (timecents, centibels, cents); the engine converts. */
#ifndef MODSF2_H
#define MODSF2_H

#include <stdint.h>
#include "ui.h"
#include "mm.h"
#define VA_FX_NAMES
#include "fxstd.h"

#define MS_MAX_REGIONS  1024            /* regions of one loaded preset */
#define MS_MAX_PRESETS  2048            /* presets in one .sf2 */
#define MS_MAX_FILES    256             /* entries shown from one folder */
#define MS_MAX_SAMPLES  768             /* sample blocks / .wav files of one preset */
#define MS_PATH         200
#define MS_NAME         64              /* file name, including NUL */
#define MS_PRESET_NAME  21
#define MS_MAX_VOICES   48
#define MS_DEF_VOICES   32
#define MS_MIN_VOICES   4

/* SoundFont generator numbers used */
enum {
    G_START = 0, G_END, G_STARTLOOP, G_ENDLOOP, G_START_C, G_MODLFO_PITCH, G_VIBLFO_PITCH, G_MODENV_PITCH, G_FC, G_Q,
    G_MODLFO_FC, G_MODENV_FC, G_END_C, G_MODLFO_VOL, G_CHORUS = 15, G_REVERB, G_PAN, G_MODLFO_DELAY = 21,
    G_MODLFO_FREQ, G_VIBLFO_DELAY, G_VIBLFO_FREQ, G_MOD_DELAY, G_MOD_ATTACK, G_MOD_HOLD, G_MOD_DECAY, G_MOD_SUSTAIN,
    G_MOD_RELEASE, G_MOD_KEYHOLD, G_MOD_KEYDECAY, G_VOL_DELAY, G_VOL_ATTACK, G_VOL_HOLD, G_VOL_DECAY, G_VOL_SUSTAIN,
    G_VOL_RELEASE, G_VOL_KEYHOLD, G_VOL_KEYDECAY, G_INSTRUMENT, G_KEYRANGE = 43, G_VELRANGE, G_STARTLOOP_C, G_KEYNUM,
    G_VELOCITY, G_ATTEN, G_ENDLOOP_C = 50, G_COARSE, G_FINE, G_SAMPLEID, G_SAMPLEMODES, G_SCALE = 56, G_EXCLUSIVE,
    G_ROOT, G_COUNT = 61
};

enum { MS_LOOP_NONE = 0, MS_LOOP_ALWAYS = 1, MS_LOOP_RELEASE = 3, MS_ONESHOT = 4 };
enum { MS_FILTER_LP, MS_FILTER_HP, MS_FILTER_BP };
#define MS_R_SF2        1               /* SoundFont conventions: attenuation * 0.4, velocity closes the filter */

struct ms_region {
    const int16_t *data, *data_r;       /* frame 0; data_r = 0 for mono */
    uint32_t end;                       /* frames to play */
    uint32_t loop_start, loop_end;      /* loop_end is one past the loop; data[end..end+3] is readable */
    uint32_t rate;
    int16_t gen[G_COUNT];
    uint8_t lokey, hikey, lovel, hivel;
    uint8_t root, loop_mode, filter, veltrack;      /* veltrack: percent */
    int8_t corr;                        /* cents */
    uint8_t flags;
    uint8_t seq_len, seq_pos;           /* round robin: plays when (count % seq_len) == seq_pos */
    uint8_t lorand, hirand;             /* 0..255: plays when lorand <= r <= hirand */
    uint16_t group, off_by;             /* exclusive: starting a region cuts voices with off_by == its group */
};

/* ---------- loader -> engine ---------- */
extern struct ms_region ms_regions[MS_MAX_REGIONS];
extern volatile int ms_nregions;        /* 0 while nothing is loaded: the engine then cuts all voices */
extern volatile uint32_t ms_blocks;     /* render counter */

/* ---------- parameters ---------- */
enum {
    P_CUTOFF, P_RESO, P_VELFC,
    P_ATTACK, P_DECAY, P_RELEASE,
    P_VOLUME, P_TRANSPOSE, P_TUNE,
    P_VIBRATE, P_VIBDEPTH, P_WHEEL,
    P_BEND,
    P_LFORATE, P_LFOWAVE,               /* the matrix's LFO */
    P_FX,                               /* the standard effects block (sdk/fxstd.h) */
    P_MM = P_FX + VA_FXP_COUNT,         /* the modulation matrix (sdk/mm.h), MM_COUNT parameters */
    NPARAM = P_MM + MM_COUNT
};
#define P_REVERB    P_RVSEND
enum { D_PIT, D_LVL, D_CUT, D_RES, D_PAN, NDST };       /* matrix destinations */

extern volatile uint8_t ms_value[NPARAM], ms_dirty;     /* written by panel / MIDI, read at block start */
extern volatile uint8_t ms_channel;     /* 0 = omni, 1..16 */
extern volatile uint8_t ms_voices;      /* 4..48 */
extern volatile uint8_t ms_jump;
extern volatile uint8_t ms_preview, ms_panic;
extern volatile uint8_t ms_edited;
extern char ms_name[17];                  /* of the current patch (sdk/patch.h) */
extern volatile uint8_t ms_named;       /* the sound is that patch: the preset screen shows its name */

/* ---------- engine -> panel ---------- */
extern volatile uint32_t ms_cpu;        /* percent of a block, busiest of the last half second */
extern volatile uint8_t ms_voice_limit, ms_active;

/* ---------- loader (store.c) ---------- */
enum { MS_IDLE, MS_LOADING, MS_OK, MS_ERROR };

struct ms_entry { char name[MS_NAME]; uint8_t is_dir; };

extern volatile uint8_t ms_state;       /* of the last load */
extern volatile uint8_t ms_percent;
extern const char *volatile ms_error;
extern const char *volatile ms_dir_error;       /* why ms_dir could not be opened, else "" */
extern char ms_dir[MS_PATH];            /* folder shown, ends with a backslash */
extern char ms_file[MS_PATH];           /* open file, "" = none */
extern struct ms_entry ms_entries[MS_MAX_FILES];
extern volatile int ms_nentries;
extern volatile int ms_npresets, ms_preset;     /* of the open file; ms_preset = loaded or loading */
extern volatile uint32_t ms_listrev;            /* counts changes of the folder or preset list */
extern uint32_t ms_used_bytes, ms_total_bytes;  /* sample memory */

/* requests (panel, MIDI): carried out by ms_service(); the latest wins and cancels a running load */
void ms_request_preset(int preset);
void ms_request_entry(int entry);               /* open folder / file of ms_entries[] */
void ms_request_dir(const char *dir);
void ms_request_program(int bank, int program); /* MIDI */
void ms_request_file(const char *path, int preset);  /* a patch's source: full path */
void ms_preset_name(int preset, char *out);     /* MS_PRESET_NAME bytes */
void ms_preset_number(int preset, int *bank, int *program);
void ms_service(void);                          /* CHLD task */
void ms_set_progress_hook(void (*hook)(void));  /* redraw while loading */

/* ---------- panel (menu.c, params.c) ---------- */
#define NPAGES (6 + VA_FX_NPAGES + MM_NPAGES)
extern const struct va_param ms_params[NPARAM];
extern const struct va_page ms_pages[NPAGES];
void ms_format(int param, int value, char *out);
void ms_params_init(void);
void ms_set(int param, int value);
void ms_panel_init(void);

int ms_busy(void);                     /* a sound is loading or asked for */
#endif
