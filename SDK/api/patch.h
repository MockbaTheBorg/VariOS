/* The patches of an instrument, the same in every Mod-* synth: a Factory bank and a user bank of 128 slots each, read
 * from the instrument's bank folder. Panel menu items, MIDI program change and the remote protocol use it.
 * Integer code only. The files are read and written from va_patch_service() (task context).
 *
 * Bank folder "B:\BNK\<KEY>\" (key: "CZ", "DX7", "JV" ...):
 *   Factory.bnk     the factory patches (slots 0..127). The program holds none: without the file, slot 0 is Init
 *                   (every parameter at its default) and va_patch_error() says "No Factory bank". A synth whose
 *                   sources (card banks, files) are its factory sounds (user_only) has none.
 *   User0.bnk .. User9.bnk   the user banks; one of them is open (slots 128..255), User0 unless another was chosen.
 *                   MIDI bank select CC 0 = 100..109 picks them (VA_USER_BANK_CC), CC 0 = 0 the Factory bank.
 * A bank of an older version ("B:\Mod-CZ.bnk", "B:\BNK\Mod-CZ.bnk" or "B:\BNK\<KEY>\User.bnk") becomes User0.bnk at
 * the first start.
 *
 * Bank file (numbers are little-endian):
 *   "VBNK", version 2, flags, ids u16, slots u16, extra u16, patterns u8, steps u8       14 bytes
 *   ids x u16                                                the parameter ids stored, in the order of the values
 *   slots x { used, 0, extra length u16, name[16], ids x value, extra[extra], patterns x pattern }
 * Version 1 (read, not written) has names of 12 characters. A name is padded with spaces.
 * flags: bit 0 protected (nothing is saved into the bank; the PC program sets and clears it). A Factory bank is
 * protected as made. The header's slots, patterns and steps say what the file holds. A file is written no longer than
 * needed: up to the last used slot, and as many patterns and steps as the longest pattern of the bank takes (0 and 0
 * without one).
 *   pattern (8 + steps x 4 bytes): length (0 = no pattern, else 1..steps), mode (0 mono, 1 poly), scale, root,
 *     swing 50..75, gate 10..100, velocity, accent velocity; then per step a u32: bits 0-24 degrees,
 *     25-27 octave + 2, 28 accent, 29 slide. Steps past the length are zero.
 * Values are matched by parameter id (controller, or VA_NRPN), so a version with other parameters still reads the
 * file: unknown ids are skipped, missing ones keep their defaults. "extra" is the instrument's own data (a source
 * file, a voice); a longer or shorter area than the program's is cut or filled with zeros, and so are patterns and
 * steps when the file has another number of them. The instrument does not play the patterns: the PC program does, and
 * reads and writes them with PATGET / PATPUT (remote_proto.h). */
#ifndef VA_PATCH_H
#define VA_PATCH_H

#include "ui.h"
#include "nrpn.h"

#define VA_NFACTORY     128             /* slots of the Factory bank: 0..127 */
#define VA_NUSER        128             /* slots of the open user bank: 128..255 */
#define VA_NSLOTS       (VA_NFACTORY + VA_NUSER)
#define VA_USER_BANKS   10              /* User0.bnk .. User9.bnk */
#define VA_USER_BANK_CC 100             /* MIDI CC 0 of User0; User9 is 109 */
#define VA_FACTORY_BUILTIN 16           /* factory patches a program may still hold, for va_patch_export_factory() */
#define VA_PATCH_NAME   16              /* a patch name: the bank file (version 2), the remote protocol (7) */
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
/* bytes of one bank in memory, and of the image an instrument provides: the Factory bank and the open user bank */
#define VA_BANK_ONE(nparams, extra)     (14 + 2 * ((nparams) + VA_KNOB_VALUES + VA_TEMPO_VALUES) + VA_NUSER * VA_SLOT_SIZE(nparams, extra))
#define VA_BANK_BYTES(nparams, extra)   (2 * VA_BANK_ONE(nparams, extra))

struct va_patch_def {
    const char *path;                   /* the bank file of older versions, "B:\\Mod-CZ.bnk": it becomes User0.bnk */
    const struct va_param *params;
    int nparams;                        /* values with a non-zero id are stored */
    int extra;                          /* bytes of the instrument's own data per patch, may be 0 */
    uint8_t *image;                     /* VA_BANK_BYTES(nparams, extra) */
    volatile uint8_t *value;            /* the current patch */
    char *name;                         /* its name: VA_PATCH_NAME + 1 bytes; patch.c writes it without the spaces at
                                         * the end, NULs after it */
    volatile uint8_t *edited;
    /* optional, for va_patch_export_factory() only (the PC tool that writes Factory.bnk): factory patch i, values hold
     * the defaults, extra zeros; fill in the name and what differs. The synth itself reads Factory.bnk. */
    void (*factory)(int i, char *name, uint8_t *values, uint8_t *extra);
    /* make this the current patch (values: nparams, clamped) */
    void (*apply)(const uint8_t *values, const uint8_t *extra, int extra_len);
    /* optional: the current patch's extra data, returns its length; < 0: it cannot be stored now */
    int (*capture)(uint8_t *extra);
    /* 1: the synth's own sounds are its sources (card banks, files), not factory patches: Load patch lists the user
     * slots only */
    uint8_t user_only;
    /* the bank folder's name; 0: from path, "B:\\Mod-CZ.bnk" -> "CZ" */
    const char *key;
    /* optional: the Init sound (Init patch, and slot 0 while there is no Factory bank). values hold the defaults,
     * extra zeros; change what differs, e.g. the effect types' own settings (va_fx_factory) */
    void (*init)(uint8_t *values, uint8_t *extra);
    /* optional (a synth with sources): 0 while the sound playing is one of the sources, not the slot va_patch_slot
     * names (Rename then renames the sound only, Save starts at the first free slot) */
    int (*is_slot)(void);
};

void va_patch_init(const struct va_patch_def *def);    /* empties both banks */
void va_patch_service(void);            /* from va_service(): reads the banks once, writes the one that changed */
void va_patch_reload(void);             /* read the files again at the next service */
void va_patch_erase(void);              /* deletes the user banks that are not protected (System > Erase banks), at the
                                         * next va_patch_service() */
int va_patch_erased(void);              /* 1: done since va_patch_erase() */
const char *va_patch_error(void);       /* "No Factory bank" while it is missing and a Factory slot plays, else 0 */

/* The user banks User0..User9. Opening one saves the open bank first if it changed, reads the other and plays its
 * first used slot. */
int va_patch_banks(void);                               /* VA_USER_BANKS */
const char *va_patch_bank(int i);                       /* its name, "User3" (the file without ".bnk") */
int va_patch_bank_there(int i);                         /* 1: its file is on the card (checked again after a change) */
int va_patch_bank_open(void);                           /* the open one */
const char *va_patch_bank_name(void);                   /* the open one's name */
void va_patch_bank_select(int i);                       /* open it (at the next service) */
int va_patch_protected(int slot);                       /* 1: the slot's bank is protected */
/* For settings.c (weak there): the open user bank's name into the settings file, and back (another name: User0).
 * Also tells settings written since slots were numbered 0..255 from those that numbered them 0..143. */
int va_patch_settings(char *out, int max);
void va_patch_settings_load(const char *name);
/* a slot number remembered in a settings file of an older version (16..143 = user) as it is numbered now */
int va_patch_slot_upgrade(int slot);
int va_patch_bank_rev(void);                            /* changes when another user bank opens */
int va_patch_factory_rev(void);                         /* changes when the Factory bank is read or changes (remote.c) */

/* For the PC tool that writes Factory.bnk: the def's factory patches into the file (protected; path 0: the bank
 * folder's Factory.bnk). 0 = written */
int va_patch_export_factory(const char *path);

struct va_remote_patterns;
extern const struct va_remote_patterns va_patch_remote_patterns;

extern volatile uint8_t va_patch_slot;          /* of the current patch: 0..127 factory, 128..255 user */
extern volatile uint8_t va_patch_loaded;        /* set by va_patch_program(): the LCD shows the title */
extern volatile uint8_t va_patch_state;         /* VSR_SAVE_* */

void va_patch_load(int slot);                           /* 0..255 */
void va_patch_init_sound(void);                         /* the Init sound (Init patch), without a title */
void va_patch_program(int bank, int program);           /* MIDI: bank = CC 0: 0 factory, 100..109 the user banks */
void va_patch_store(int user);                          /* the current patch -> user slot, bank saved */
void va_patch_put(int user, const char *name, const uint8_t *values);   /* a patch -> user slot, bank saved */
/* any slot: name (VA_PATCH_NAME bytes) and values (nparams); either may be 0 */
void va_patch_get(int slot, char *name, uint8_t *values);
int va_patch_used(int user);                            /* a user slot (0..127) holds a patch */
int va_patch_slot_used(int slot);                       /* any slot (0..255): it holds a patch, or is Init (no Factory bank) */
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
int va_patch_factory_open(int on);      /* the PC program (VSR_FACTORY): 1 lets saves into the Factory bank */
void va_patch_store_factory(int slot, const char *name);        /* VSR_FSTORE: the current sound into slot 0..127 */

/* the patterns of a patch (slot -1: of the current one), VA_PATTERN_BYTES; 0 = no such patch or it has none */
const uint8_t *va_patch_pattern(int slot, int pattern);
/* the current patch's pattern, to write (VA_PATTERN_SIZE bytes); marks the patch edited */
uint8_t *va_patch_pattern_edit(int pattern);

/* The patch menu, the same in every instrument and in this order (docs/standard.md, "Patch management"):
 *   User bank     VALUE picks User0..User9 ("User3 (empty)": no file yet), ENTER opens it
 *   Load patch    VALUE picks any used slot, ENTER loads it
 *   Save patch    VALUE picks a slot of a bank that is not protected (the user bank's; the Factory bank's too when
 *                 it is not protected); ENTER on a used one asks "Replace? ENTER"; then the name entry with the
 *                 current name: ENTER saves, EXIT gives up
 *   Rename        name entry for the current patch, all VA_PATCH_NAME places; the spaces at the end are dropped; a
 *                 saved patch gets the name in its bank at once
 *   Revert        back to the patch as stored, without the edits
 *   Delete        VALUE picks a used slot of a bank that is not protected, ENTER, then ENTER again empties it
 *   Init patch    every parameter at its default */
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
void va_patch_bank_show(char *r, int done);
void va_patch_bank_turn(int d);
int  va_patch_bank_enter(void);

#define VA_PATCH_ITEMS \
    { "User bank",    va_patch_bank_show,   va_patch_bank_turn,   0,                  va_patch_bank_enter }, \
    { "Load patch",   va_patch_load_show,   va_patch_load_turn,   0,                  va_patch_load_enter }, \
    { "Save patch",   va_patch_save_show,   va_patch_save_turn,   0,                  va_patch_save_enter }, \
    { "Rename",       va_patch_name_show,   0,                    0,                  va_patch_name_enter }, \
    { "Revert",       va_patch_revert_show, 0,                    0,                  va_patch_revert_enter }, \
    { "Delete",       va_patch_delete_show, va_patch_delete_turn, 0,                  va_patch_delete_enter }, \
    { "Init patch",   va_patch_init_show,   0,                    "Init? ENTER/EXIT", va_patch_init_enter }

#endif
