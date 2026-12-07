/* The patches of an instrument: 16 factory patches built into the program and 128 user slots in one bank file,
 * the same in every Model-* synth. Panel menu items, MIDI program change and the remote protocol use it.
 * Integer code only. The file is read and written from va_patch_service() (task context).
 *
 * Bank file "B:\BNK\<Name>.bnk" (numbers are little-endian):
 *   "VBNK", version 1, 0, ids u16, slots u16, extra u16, patterns u8, steps u8       14 bytes
 *   ids x u16                                                the parameter ids stored, in the order of the values
 *   slots x { used, 0, extra length u16, name[12], ids x value, extra[extra], patterns x pattern }
 * The header's slots, patterns and steps say what the file holds. A file is written no longer than needed: up to the
 * last used slot, and as many patterns and steps as the longest pattern of the bank takes (0 and 0 without one).
 *   pattern (8 + steps x 4 bytes): length (0 = no pattern, else 1..steps), mode (0 mono, 1 poly), scale, root,
 *     swing 50..75, gate 10..100, velocity, accent velocity; then per step a u32: bits 0-24 degrees,
 *     25-27 octave + 2, 28 accent, 29 slide. Steps past the length are zero.
 * Values are matched by parameter id (controller, or VA_NRPN), so a version with other parameters still reads the
 * file: unknown ids are skipped, missing ones keep their defaults. "extra" is the instrument's own data (a source
 * file, a voice); a longer or shorter area than the program's is cut or filled with zeros, and so are patterns and
 * steps when the file has another number of them. Factory patches have no patterns. The instrument does not play
 * the patterns: the PC program does, and reads and writes them with PATGET / PATPUT (remote_proto.h). */
#ifndef VA_PATCH_H
#define VA_PATCH_H

#include "ui.h"
#include "nrpn.h"

#define VA_NFACTORY     16
#define VA_NUSER        128
#define VA_PATCH_NAME   12
#define VA_PATCH_PARAMS 256             /* most parameters a synth stores (the effects block alone is 80) */
#define VA_PATTERNS     8               /* per patch */
#define VA_STEPS        32              /* per pattern */
#define VA_PATTERN_HEAD 8
#define VA_PATTERN_SIZE (VA_PATTERN_HEAD + VA_STEPS * 4)
#define VA_PATTERN_BYTES (VA_PATTERNS * VA_PATTERN_SIZE)

/* Each patch also stores which parameters the Home knobs C1-C3 control (docs/ui.md): per knob the parameter's id in
 * two values (bits 7-13, bits 0-6), 0 = the synth's default. Ids VA_KNOB_VALUE_ID(0..5), NRPN MSB 126: an older bank
 * without them reads as all default. */
#define VA_KNOB_VALUES  6
#define VA_KNOB_VALUE_ID(i) VA_NRPN2(126, i)
/* ... and the tempo (tempo.h), BPM x 10 in two values the same way, ids NRPN MSB 126 after the knobs'; 0 = none stored */
#define VA_TEMPO_VALUES 2
#define VA_SLOT_SIZE(nparams, extra)    (4 + VA_PATCH_NAME + (nparams) + VA_KNOB_VALUES + VA_TEMPO_VALUES + (extra) + VA_PATTERN_BYTES)
/* bytes of the bank image an instrument provides */
#define VA_BANK_BYTES(nparams, extra)   (14 + 2 * ((nparams) + VA_KNOB_VALUES + VA_TEMPO_VALUES) + VA_NUSER * VA_SLOT_SIZE(nparams, extra))

struct va_patch_def {
    const char *path;                   /* "B:\\Mod-CZ.bnk": kept in the drive's BNK folder */
    const struct va_param *params;
    int nparams;                        /* values with a non-zero id are stored */
    int extra;                          /* bytes of the instrument's own data per patch, may be 0 */
    uint8_t *image;                     /* VA_BANK_BYTES(nparams, extra) */
    volatile uint8_t *value;            /* the current patch */
    char *name;                         /* its name: VA_PATCH_NAME characters and a NUL */
    volatile uint8_t *edited;
    /* factory patch i: values hold the defaults, extra zeros; fill in the name and what differs */
    void (*factory)(int i, char *name, uint8_t *values, uint8_t *extra);
    /* make this the current patch (values: nparams, clamped) */
    void (*apply)(const uint8_t *values, const uint8_t *extra, int extra_len);
    /* optional: the current patch's extra data, returns its length; < 0: it cannot be stored now */
    int (*capture)(uint8_t *extra);
    /* 1: the synth's own sounds are its sources (card banks, files), not factory patches: Load patch lists the user
     * slots only */
    uint8_t user_only;
};

void va_patch_init(const struct va_patch_def *def);    /* empties the user slots */
void va_patch_service(void);            /* from va_service(): reads the bank once, writes it when it changed */
void va_patch_reload(void);
void va_patch_erase(void);              /* deletes the bank file (factory reset) */             /* read the file again at the next service */

struct va_remote_patterns;
extern const struct va_remote_patterns va_patch_remote_patterns;

extern volatile uint8_t va_patch_slot;          /* of the current patch: 0..15 factory, 16..143 user */
extern volatile uint8_t va_patch_loaded;        /* set by va_patch_program(): the LCD shows the title */
extern volatile uint8_t va_patch_state;         /* VSR_SAVE_* */

void va_patch_load(int slot);                           /* 0..143 */
void va_patch_program(int bank, int program);           /* MIDI: bank 0 = factory, 1 = user */
void va_patch_store(int user);                          /* the current patch -> user slot, bank saved */
void va_patch_put(int user, const char *name, const uint8_t *values);   /* a patch -> user slot, bank saved */
/* any slot: name (VA_PATCH_NAME bytes) and values (nparams); either may be 0 */
void va_patch_get(int slot, char *name, uint8_t *values);
int va_patch_used(int user);
int va_patch_user_only(void);
/* The current patch's Home knob k (0..2): the parameter index it controls, -1 = the synth's default */
int va_patch_knob(int k);
void va_patch_set_knob(int k, int param);       /* param -1 = default; marks the patch edited */
void va_patch_knobs_clear(void);                /* a sound that is not one of the patches: the defaults */                    /* 1: Load lists the user slots only */
void va_patch_tempo_apply(void);                /* the current patch's stored tempo, again */
void va_patch_rename(const char *name);
void va_patch_on_rename(void (*hook)(void));    /* optional: called after a rename */
/* optional: Revert calls this instead of loading the current slot again (a synth whose sound may come from a
 * source file, not one of the slots: it reloads that sound when the patch is not one of ours); 0 = nothing to undo */
void va_patch_on_revert(int (*hook)(void));
void va_patch_title(char *row, int slot);               /* "U:Name", 16 characters, no number */
char *va_patch_number(char *p, int slot);               /* "U001": for the bottom row, returns the next position */
void va_patch_name_of(int slot, char *out);             /* its name, NUL terminated (the current one as it is now) */
void va_patch_home(char *row);                          /* the current patch: "U:Name", "*" in column 15 if edited */
void va_patch_rename_only(const char *name);            /* the current name, not marking the patch edited */

/* the patterns of a patch (slot -1: of the current one), VA_PATTERN_BYTES; 0 = no such patch or it has none */
const uint8_t *va_patch_pattern(int slot, int pattern);
/* the current patch's pattern, to write (VA_PATTERN_SIZE bytes); marks the patch edited */
uint8_t *va_patch_pattern_edit(int pattern);

/* The patch menu, the same in every instrument and in this order (docs/standard.md, "Patch management"):
 *   Load patch    VALUE picks any slot, ENTER loads it
 *   Save patch    VALUE picks a user slot; ENTER on a used one asks "Replace? ENTER"; then the name entry with the
 *                 current name: ENTER saves, EXIT gives up
 *   Rename        name entry for the current patch; a saved user patch gets the name in the bank at once
 *   Revert        back to the patch as stored, without the edits
 *   Delete        VALUE picks a user slot, ENTER, then ENTER again empties it
 *   Init patch    factory patch 1 */
void va_patch_load_show(char *r, int done);
void va_patch_load_turn(int d);
int  va_patch_load_enter(void);
void va_patch_save_show(char *r, int done);
void va_patch_save_turn(int d);
int  va_patch_save_enter(void);
void va_patch_name_show(char *r, int done);
int  va_patch_name_enter(void);
void va_patch_revert_show(char *r, int done);
int  va_patch_revert_enter(void);
void va_patch_delete_show(char *r, int done);
void va_patch_delete_turn(int d);
int  va_patch_delete_enter(void);
void va_patch_init_show(char *r, int done);
int  va_patch_init_enter(void);

#define VA_PATCH_ITEMS \
    { "Load patch",   va_patch_load_show,   va_patch_load_turn,   0,                  va_patch_load_enter }, \
    { "Save patch",   va_patch_save_show,   va_patch_save_turn,   0,                  va_patch_save_enter }, \
    { "Rename",       va_patch_name_show,   0,                    0,                  va_patch_name_enter }, \
    { "Revert",       va_patch_revert_show, 0,                    0,                  va_patch_revert_enter }, \
    { "Delete",       va_patch_delete_show, va_patch_delete_turn, 0,                  va_patch_delete_enter }, \
    { "Init patch",   va_patch_init_show,   0,                    "Init? ENTER/EXIT", va_patch_init_enter }

/* the same without Init patch: a synth whose sounds come from its sources (user_only) */
#define VA_PATCH_LOAD_SAVE_ITEMS \
    { "Load patch",   va_patch_load_show,   va_patch_load_turn,   0,                  va_patch_load_enter }, \
    { "Save patch",   va_patch_save_show,   va_patch_save_turn,   0,                  va_patch_save_enter }, \
    { "Rename",       va_patch_name_show,   0,                    0,                  va_patch_name_enter }, \
    { "Revert",       va_patch_revert_show, 0,                    0,                  va_patch_revert_enter }, \
    { "Delete",       va_patch_delete_show, va_patch_delete_turn, 0,                  va_patch_delete_enter }

#endif
