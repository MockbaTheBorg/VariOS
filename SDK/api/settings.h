/* The settings file: one format for every synth (decided 2026-12-03). It holds what a synth remembers outside its
 * patches: MIDI channel, voices, knob mode, the patch or sound that was playing, the folder and file it came from,
 * the synth's own setting parameters.
 *
 * File: "VSET", format byte, 0, 16-bit file length, then records (tag, 16-bit length, data), then tag 0. Unknown tags are skipped, so new
 * records can be added without a new format. Parameters are stored as (16-bit id, value) pairs with the id the bank
 * files use (struct va_param .cc), so a synth may reorder or add parameters and its old settings still load.
 * Parameters without an id (or with the id of an earlier one) are stored by index (0xF000 | index), which only holds
 * while the order is kept.
 *
 * Use, from a task (va_service), never from render or MIDI code:
 *   save: va_settings_begin(); va_settings_put8(VA_SET_CHANNEL, ch); ...; va_settings_write(path);
 *   load: if (va_settings_read(path) == 0) { ch = va_settings_get8(VA_SET_CHANNEL, 0); ... }
 * Integer code only. */
#ifndef VA_SETTINGS_H
#define VA_SETTINGS_H

#include <stdint.h>
#include "ui.h"

enum {                                  /* common records; 0x80.. are the synth's own */
    VA_SET_END = 0,
    VA_SET_CHANNEL = 1,                 /* u8: 0 = omni, 1..16 */
    VA_SET_VOICES = 2,                  /* u8: voice limit */
    VA_SET_KNOB = 3,                    /* u8: 0 = catch, 1 = jump */
    VA_SET_CC_EDIT = 4,                 /* u8 */
    VA_SET_SLOT = 5,                    /* u16 per part: the patch, preset or sound that was playing */
    VA_SET_FOLDER = 6,                  /* text: the folder it came from */
    VA_SET_FILE = 7,                    /* text: the file it came from */
    VA_SET_BANK = 8,                    /* text: the sound bank's name */
    VA_SET_PARAMS = 9,                  /* (u16 id, u8 value) pairs */
    VA_SET_BEND = 10,                   /* u8: pitch bend range, semitones */
    VA_SET_TEMPO = 11,                  /* u8 source (0 internal, 1 MIDI clock), u16 tempo x 10;
                                         * written and read by settings.c itself (tempo.h) */
    VA_SET_USER_BANK = 12,              /* text: the open user bank (patch.h); written and read by settings.c itself.
                                         * A file without it is of a version that numbered the patches 0..143 */
    VA_SET_OWN = 0x80
};

void va_settings_begin(void);
void va_settings_put(int tag, const void *data, int len);
void va_settings_put8(int tag, int v);
void va_settings_put16(int tag, int v);
void va_settings_put_text(int tag, const char *s);
/* parameters from..to-1 of the table, with their values */
void va_settings_put_params(const struct va_param *p, const volatile uint8_t *v, int from, int to);
int va_settings_write(const char *path);                /* 0 = ok */

int va_settings_read(const char *path);                 /* 0 = ok, the records are kept for the gets */
int va_settings_get(int tag, void *out, int max);       /* the record's length (copied up to max), -1 = none */
int va_settings_get8(int tag, int def);
int va_settings_get16(int tag, int index, int def);     /* the index-th u16 of the record */
int va_settings_get_text(int tag, char *out, int max);  /* -1 = none; out is 0-terminated */
/* parameters from..to-1 that the file holds get their stored value (clamped to the parameter's range) */
void va_settings_get_params(const struct va_param *p, volatile uint8_t *v, int from, int to);

/* Saving by itself, for a synth without a save item: call from va_service with its settings state (up to 32 bytes:
 * channel, voices ...). 1 = write the file now: the state differs from the one last written and has not changed since
 * the call before (so turning a value writes once, at the end). The first call takes the state as it is, loaded or
 * default: call it first after the settings were loaded. */
int va_settings_due(const void *state, int n);

/* deletes the file last read or written (menu "Reset settings") */
void va_settings_erase(void);

#endif
