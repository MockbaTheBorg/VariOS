#ifndef FXLIB_H
#define FXLIB_H
/* Effects library loader (fxlib/README.md). The tables (fxl_entries) come from fxlib/tools/build.py c; the program
 * supplies the three chip functions below. Integer code only; call from one task (nothing else may talk to the
 * chip meanwhile). */
#include <stdint.h>

enum { FXL_BASE, FXL_REVERB, FXL_MFX, FXL_CHORUS, FXL_SYSTEM };

typedef struct {
    const char *name;
    uint8_t kind, type;
    uint16_t samples;                   /* system clear programs: samples to run */
    uint16_t nrun, nwrite;
    const uint16_t (*run)[2];           /* { first word address, count } */
    const uint32_t *word;               /* the words of all runs in order */
    const uint16_t *write;              /* words holding a delay RAM write command (loaded as reads first) */
} fxl_entry;

extern const fxl_entry fxl_entries[];
extern const unsigned fxl_count;

/* supplied by the program */
void fxl_reg(int n, uint8_t v);         /* configuration register 0x2000 + n */
void fxl_word(int address, uint32_t w); /* one program word (host command 0x34) */
void fxl_wait(int samples);             /* let the chip run that many samples (serve audio meanwhile) */

const fxl_entry *fxl_find(int kind, int type);   /* 0 if none */
void fxl_start(void);                   /* bring-up: registers, chip cleared, base program, reverb 0, MFX Thru, chorus 0 */
int  fxl_reverb(int type);              /* 0 = off (muted); returns -1 if the type does not exist */
int  fxl_mfx(int type);                 /* switched on after the load */
int  fxl_chorus(int type);
void fxl_mfx_switch(int on);
void fxl_reverb_switch(int on);         /* the reverb output; on only while a type other than 0 is loaded */
/* For a chip that already runs Roland's base program (VariOS-8, which brought it up itself): take its words into
 * fxl_prog without writing them, instead of fxl_start */
void fxl_assume_base(void);

/* Roland's mixer words of the base program (fxmix.c): level 0..127 through Roland's level table */
enum { FXL_MIX_MFX, FXL_MIX_MFX_TO_CHORUS, FXL_MIX_MFX_TO_REVERB, FXL_MIX_CHORUS, FXL_MIX_CHORUS_TO_REVERB, FXL_MIX_REVERB };
void fxl_level(int which, int level);
void fxl_chorus_switch(int on);         /* chorus output word 0xEF (Roland: on only with a chorus type other than 0) */

/* Effect parameters (fxparam.c, tables from fxlib/tools/gen_params.py). Multi-effect: Roland's parameter numbers and
 * value ranges (docs/re/mfx_params.md); fxl_mfx() sets them to factory values. The program supplies fxl_host. */
enum { FXL_P_TABLE, FXL_P_LOW_SHELF, FXL_P_HIGH_SHELF, FXL_P_PEAK, FXL_P_JOINT, FXL_P_NONE, FXL_P_CODE, FXL_P_LINEAR, FXL_P_SELECT };
struct fxl_part;
#define FXL_NO_WRITE 0xFFFFFFFFu
/* a part computed by code (fxcode.c): value = the type's current values, changed = the parameter that changed
 * (-1: all, after a load or a tempo change) */
typedef void (*fxl_code)(const struct fxl_part *p, const uint8_t *value, int changed);
typedef struct fxl_part {
    uint8_t kind, nparam, param[3];     /* param: in order, for kinds with at most three */
    uint32_t mask;                      /* every parameter of the part (bit = index) */
    int8_t gain_offset;                 /* shelves: parameter value = dB + offset; linear: the weight w of param[0] */
    uint16_t nunit;
    const uint16_t *unit;               /* host transactions: command << 12 | word address (0x34/0x35/0x36 -> 0/1/2;
                                         * 3: the low 10 bits of the column's payload, read-modify-write) */
    const uint32_t *const *column;      /* FXL_NO_WRITE in a column: Roland writes nothing there. table, joint: payloads per unit, indexed by the value (joint: combined,
                                         * first parameter most significant) */
    const uint8_t *slot;                /* shelves, peak: the coefficient each unit takes; joint: the parameters (bits
                                         * by position in param[]) its column is indexed by */
    fxl_code code;                      /* FXL_P_CODE: units and columns hold the words that depend on param[0] only */
    uint8_t sync;                       /* table, select: first tempo-synced value of the driving parameter (0 = none) */
    const uint8_t *form;                /* then per unit: how fxl_synced makes the payload (0 = from the column) */
} fxl_part;
uint32_t fxl_synced(int form, int note, uint32_t base);   /* fxcode.c: payload of a tempo-synced value at the current tempo */
typedef struct {
    uint8_t count, npart;
    const uint8_t *factory, *max;
    const fxl_part *part;
    uint16_t nfix;                      /* transactions that turn the program image into Roland's state after its load */
    const uint16_t *fix_unit;           /* (the images were recorded at some tempo; Roland's load at tempo 0) */
    const uint32_t *fix;
} fxl_mfx_type;
extern const fxl_mfx_type fxl_mfx_types[], fxl_rev_types[], fxl_cho_types[];  /* the reverb and chorus use the same */
extern const unsigned fxl_mfx_type_count, fxl_rev_type_count, fxl_cho_type_count;

void fxl_host(int cmd, int address, uint32_t payload);   /* supplied: host command 0x34, 0x35 or 0x36 */
/* fxlib's own: the program words as loaded and written (fxl_prog), a host command that keeps them (call this, not
 * fxl_host), and Roland's read-modify-write of a word's low 10 bits (sub_8C029770: shift << 8 | byte) */
extern uint32_t fxl_prog[0x800];
void fxl_send(int cmd, int address, uint32_t payload);
void fxl_low10(int address, uint32_t bits);
/* 0 = done; -1 = no such parameter, or no multi-effect loaded; -2 = not supported yet (coupled parameters
 * without a routine: the value is kept, nothing is written) */
int  fxl_mfx_param(int index, int value);
int  fxl_mfx_params(const int *value, int n);   /* values 0..n-1 as one commit: the number of unsupported ones, -1
                                                 * without a type (also fxl_rev_params, fxl_cho_params) */
int  fxl_rev_params(const int *value, int n);
int  fxl_cho_params(const int *value, int n);
int  fxl_mfx_value(int index);          /* current value, -1 if none */
void fxl_mfx_tempo(int bpm100);         /* tempo for tempo-synced times, in 0.01 BPM; 0 (default) = unknown: Roland
                                         * then uses each time's maximum. Sets all three families */
void fxl_tempos(int mfx, int reverb, int chorus);   /* each family its own, as Roland's modules keep them */
int  fxl_tempo(void);
void fxl_part_table(const fxl_part *p, int v);   /* send a part's units from their columns at index v */
void fxl_mfx_loaded(int type);          /* called by fxl_mfx: factory values (weak in fxlib.c) */
/* reverb and chorus: the same (Roland's parameter numbers of the type, docs/re/rev_cho_params.md); fxl_reverb() and
 * fxl_chorus() set the factory values, fxl_mfx_tempo() is the tempo of all three */
int  fxl_rev_param(int index, int value);
int  fxl_rev_value(int index);
void fxl_rev_loaded(int type);          /* called by fxl_reverb (weak in fxlib.c) */
int  fxl_cho_param(int index, int value);
int  fxl_cho_value(int index);
void fxl_cho_loaded(int type);          /* called by fxl_chorus (weak in fxlib.c) */

/* Our own multi-effects (fxours.c): types FXL_OURS_FIRST.., every parameter 0..127. fxl_mfx() loads their factory
 * values; fxl_mfx_params() sets them as it does Roland's. */
#define FXL_OURS_FIRST 42
#define FXL_OURS       4
typedef struct { uint8_t count; const uint8_t *factory, *max; } fxl_ours_type;
extern const fxl_ours_type fxl_ours_types[FXL_OURS];
void fxl_ours_loaded(int type);         /* called by fxl_mfx (weak in fxlib.c) */
int  fxl_ours_active(void);             /* one of ours is loaded */
int  fxl_ours_params(const int *value, int n);
#endif
