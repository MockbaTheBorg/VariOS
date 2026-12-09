/* The standard effects block: the same effect parameters, pages and names in every synth, stored in each patch
 * (patch.h matches values by id, so the block travels between synths too). One place to change the effects for all
 * synths: add a type in ../fxlib and its names in tools/fxtables.py (fx_data.c) and every synth offers it.
 *
 * Every parameter of every type is in the block: each effect has its type, levels and sends, then the slots of its
 * type's parameters (va_*_count of them are used; the type's own names, ranges and factory values in fx_data.c).
 * Ids are NRPNs, one MSB per effect: 1 reverb, 2 chorus, 3 multi-effect; LSB 0.. the fixed parameters, 16.. the
 * slots. CC 91 and 93 (sends) and CC 36, 37, 39 (C1-C3) also reach the block (va_fx_cc).
 *
 * A synth reserves VA_FXP_COUNT consecutive parameter indices starting at its P_FX and puts the initializers in its
 * parameter table with VA_FX_PARAMS(P_FX, F_NUM, F_NAME) (its two formats: plain number, d->names[v]). Its pages
 * take VA_FX_PAGES(P_FX, P_VOLUME). Its set function stores the block's values with va_fx_set (a new type brings its
 * factory values) and its factory patches end with va_fx_factory. When its values change it calls
 * va_fx_values(&value[P_FX]). The synth's own sound code reads the sends at P_FX + VA_FXP_RVSEND and
 * P_FX + VA_FXP_CHSEND (bus slots VA_SEND_REVERB / CHORUS) and, while va_fx_mfx_active >= 0, plays into VA_MFX_LEFT /
 * RIGHT instead of the main outputs.
 *
 * The unit's pages show a few parameters: the reverb's main time, the chorus's rate, depth and feedback, the
 * multi-effect's balance and C1-C3, three of its parameters that each patch picks (Asg1-Asg3). The PC program shows
 * them all (gui/looks/mfx.json). */
#ifndef VA_FXSTD_H
#define VA_FXSTD_H

#include "fx.h"
#include "nrpn.h"
#include "ui.h"

enum {
    VA_FXP_RVTYPE, VA_FXP_RVSEND, VA_FXP_RVLEV, VA_FXP_RV,                  /* reverb: then its parameters */
    VA_FXP_CHTYPE = VA_FXP_RV + VA_REVERB_SLOTS, VA_FXP_CHSEND, VA_FXP_CHLEV, VA_FXP_CHRVS, VA_FXP_CH,
    VA_FXP_MFTYPE = VA_FXP_CH + VA_CHORUS_SLOTS, VA_FXP_MFLEV, VA_FXP_MFRV, VA_FXP_MFCH,
    VA_FXP_MFA1, VA_FXP_MFA2, VA_FXP_MFA3,  /* which parameter C1-C3 change (0..va_mfx_count - 1) */
    VA_FXP_MF,
    VA_FXP_COUNT = VA_FXP_MF + VA_MFX_SLOTS
};

/* parameter ids (keep tools/fxtables.py alike: it gives them to the PC program) */
#define VA_FX_FIRST         16          /* LSB of a type's parameter 0 */
#define VA_FX_ID_RV(lsb)    VA_NRPN2(1, lsb)
#define VA_FX_ID_CH(lsb)    VA_NRPN2(2, lsb)
#define VA_FX_ID_MF(lsb)    VA_NRPN2(3, lsb)

/* stored type values: reverb and chorus 0 = keep what is loaded, 1 = off, 2.. = type 1..; multi-effect 0 = off,
 * 1.. = type 0.. */
extern const char *const va_reverb_choice[VA_REVERB_TYPES + 1], *const va_reverb_long[VA_REVERB_TYPES + 1];
extern const char *const va_chorus_choice[VA_CHORUS_TYPES + 1], *const va_chorus_long[VA_CHORUS_TYPES + 1];
extern const char *const va_mfx_long[VA_MFX_TYPES + 1];

#define VA_FX_NUM_(label, id, def, fnum)  { label, id, 0, def, fnum, 0, 0 }
#define VA_FX_RV_(b, k, fnum)   [(b) + VA_FXP_RV + (k)] = VA_FX_NUM_("R" #k, VA_FX_ID_RV(VA_FX_FIRST + (k)), 0, fnum)
#define VA_FX_CH_(b, k, fnum)   [(b) + VA_FXP_CH + (k)] = VA_FX_NUM_("C" #k, VA_FX_ID_CH(VA_FX_FIRST + (k)), 0, fnum)
#define VA_FX_MF_(b, k, fnum)   [(b) + VA_FXP_MF + (k)] = VA_FX_NUM_("M" #k, VA_FX_ID_MF(VA_FX_FIRST + (k)), 0, fnum)
#define VA_FX_ASSIGN_(b, i, label, fnum) \
    [(b) + VA_FXP_MFA1 + (i)] = { label, VA_FX_ID_MF(4 + (i)), VA_MFX_SLOTS, 0, fnum, 0, 0 }
#define VA_FX_PARAMS(b, fnum, fname) \
    [(b) + VA_FXP_RVTYPE]  = { "Type", VA_FX_ID_RV(0), VA_REVERB_TYPES + 1, 0, fname, va_reverb_choice, va_reverb_long }, \
    [(b) + VA_FXP_RVSEND]  = VA_FX_NUM_("Send", VA_FX_ID_RV(1), 0, fnum), \
    [(b) + VA_FXP_RVLEV]   = VA_FX_NUM_("RvLvl", VA_FX_ID_RV(2), 127, fnum), \
    VA_FX_RV_(b, 0, fnum), VA_FX_RV_(b, 1, fnum), VA_FX_RV_(b, 2, fnum), VA_FX_RV_(b, 3, fnum), VA_FX_RV_(b, 4, fnum), \
    VA_FX_RV_(b, 5, fnum), VA_FX_RV_(b, 6, fnum), VA_FX_RV_(b, 7, fnum), VA_FX_RV_(b, 8, fnum), VA_FX_RV_(b, 9, fnum), \
    VA_FX_RV_(b, 10, fnum), VA_FX_RV_(b, 11, fnum), VA_FX_RV_(b, 12, fnum), VA_FX_RV_(b, 13, fnum), \
    VA_FX_RV_(b, 14, fnum), VA_FX_RV_(b, 15, fnum), VA_FX_RV_(b, 16, fnum), VA_FX_RV_(b, 17, fnum), \
    VA_FX_RV_(b, 18, fnum), VA_FX_RV_(b, 19, fnum), VA_FX_RV_(b, 20, fnum), VA_FX_RV_(b, 21, fnum), \
    VA_FX_RV_(b, 22, fnum), VA_FX_RV_(b, 23, fnum), \
    [(b) + VA_FXP_CHTYPE]  = { "Type", VA_FX_ID_CH(0), VA_CHORUS_TYPES + 1, 0, fname, va_chorus_choice, va_chorus_long }, \
    [(b) + VA_FXP_CHSEND]  = VA_FX_NUM_("Send", VA_FX_ID_CH(1), 80, fnum), \
    [(b) + VA_FXP_CHLEV]   = VA_FX_NUM_("Lvl", VA_FX_ID_CH(2), 127, fnum), \
    [(b) + VA_FXP_CHRVS]   = VA_FX_NUM_("ChoRv", VA_FX_ID_CH(3), 0, fnum), \
    VA_FX_CH_(b, 0, fnum), VA_FX_CH_(b, 1, fnum), VA_FX_CH_(b, 2, fnum), VA_FX_CH_(b, 3, fnum), VA_FX_CH_(b, 4, fnum), \
    VA_FX_CH_(b, 5, fnum), VA_FX_CH_(b, 6, fnum), VA_FX_CH_(b, 7, fnum), VA_FX_CH_(b, 8, fnum), VA_FX_CH_(b, 9, fnum), \
    [(b) + VA_FXP_MFTYPE]  = { "Type", VA_FX_ID_MF(0), VA_MFX_TYPES + 1, 0, fname, va_mfx_choice, va_mfx_long }, \
    [(b) + VA_FXP_MFLEV]   = VA_FX_NUM_("Lvl", VA_FX_ID_MF(1), 100, fnum), \
    [(b) + VA_FXP_MFRV]    = VA_FX_NUM_("ToRv", VA_FX_ID_MF(2), 0, fnum), \
    [(b) + VA_FXP_MFCH]    = VA_FX_NUM_("ToCh", VA_FX_ID_MF(3), 0, fnum), \
    VA_FX_ASSIGN_(b, 0, "Asg1", fnum), VA_FX_ASSIGN_(b, 1, "Asg2", fnum), VA_FX_ASSIGN_(b, 2, "Asg3", fnum), \
    VA_FX_MF_(b, 0, fnum), VA_FX_MF_(b, 1, fnum), VA_FX_MF_(b, 2, fnum), VA_FX_MF_(b, 3, fnum), VA_FX_MF_(b, 4, fnum), \
    VA_FX_MF_(b, 5, fnum), VA_FX_MF_(b, 6, fnum), VA_FX_MF_(b, 7, fnum), VA_FX_MF_(b, 8, fnum), VA_FX_MF_(b, 9, fnum), \
    VA_FX_MF_(b, 10, fnum), VA_FX_MF_(b, 11, fnum), VA_FX_MF_(b, 12, fnum), VA_FX_MF_(b, 13, fnum), \
    VA_FX_MF_(b, 14, fnum), VA_FX_MF_(b, 15, fnum), VA_FX_MF_(b, 16, fnum), VA_FX_MF_(b, 17, fnum), \
    VA_FX_MF_(b, 18, fnum), VA_FX_MF_(b, 19, fnum), VA_FX_MF_(b, 20, fnum), VA_FX_MF_(b, 21, fnum), \
    VA_FX_MF_(b, 22, fnum), VA_FX_MF_(b, 23, fnum), VA_FX_MF_(b, 24, fnum), VA_FX_MF_(b, 25, fnum), \
    VA_FX_MF_(b, 26, fnum), VA_FX_MF_(b, 27, fnum), VA_FX_MF_(b, 28, fnum), VA_FX_MF_(b, 29, fnum), \
    VA_FX_MF_(b, 30, fnum), VA_FX_MF_(b, 31, fnum)

/* VA_FX_PARAMS lists the slots one by one: it must be extended when the counts grow (NRPN LSB 16.. leaves room for 112) */
#ifdef __cplusplus
static_assert(VA_REVERB_SLOTS == 24 && VA_CHORUS_SLOTS == 10 && VA_MFX_SLOTS == 32, "extend VA_FX_PARAMS (fxstd.h)");
#else
_Static_assert(VA_REVERB_SLOTS == 24 && VA_CHORUS_SLOTS == 10 && VA_MFX_SLOTS == 32, "extend VA_FX_PARAMS (fxstd.h)");
#endif

/* Page entries that follow the patch (ui.c asks va_fx_page_param which parameter they show now). The PC program
 * sees them as unused (>= its parameter count) and shows every parameter instead. */
enum { VA_FXV_TIME = 250, VA_FXV_C1, VA_FXV_C2, VA_FXV_C3, VA_FXV_BAL };

/* one page an effect: the reverb, the chorus, the multi-effect (C1-C3: the values of the three parameters it picks
 * with C1-C3 Asgn). The volume argument is no longer used (the Tune page has the volume). */
#define VA_FX_NPAGES 3
#define VA_FX_PAGES(b, volume) \
    VA_PAGE("REVERB", (b) + VA_FXP_RVTYPE, (b) + VA_FXP_RVSEND, (b) + VA_FXP_RVLEV, VA_FXV_TIME), \
    VA_PAGE("CHORUS", (b) + VA_FXP_CHTYPE, (b) + VA_FXP_CHSEND, (b) + VA_FXP_CHLEV, (b) + VA_FXP_CHRVS, \
            (b) + VA_FXP_CH + 5, (b) + VA_FXP_CH + 6, (b) + VA_FXP_CH + 7), \
    VA_PAGE("MFX", (b) + VA_FXP_MFTYPE, VA_FXV_C1, VA_FXV_C2, VA_FXV_C3, VA_FXV_BAL, (b) + VA_FXP_MFLEV, \
            (b) + VA_FXP_MFRV, (b) + VA_FXP_MFCH, (b) + VA_FXP_MFA1, (b) + VA_FXP_MFA2, (b) + VA_FXP_MFA3)

/* the usual parameter names, for a synth that calls its block's first index P_FX and defines VA_FX_NAMES */
#ifdef VA_FX_NAMES
#define P_RVTYPE  (P_FX + VA_FXP_RVTYPE)
#define P_RVSEND  (P_FX + VA_FXP_RVSEND)
#define P_RVLEV   (P_FX + VA_FXP_RVLEV)
#define P_RV      (P_FX + VA_FXP_RV)
#define P_CHTYPE  (P_FX + VA_FXP_CHTYPE)
#define P_CHSEND  (P_FX + VA_FXP_CHSEND)
#define P_CHLEV   (P_FX + VA_FXP_CHLEV)
#define P_CHRVS   (P_FX + VA_FXP_CHRVS)
#define P_CH      (P_FX + VA_FXP_CH)
#define P_MFTYPE  (P_FX + VA_FXP_MFTYPE)
#define P_MFLEV   (P_FX + VA_FXP_MFLEV)
#define P_MFRV    (P_FX + VA_FXP_MFRV)
#define P_MFCH    (P_FX + VA_FXP_MFCH)
#define P_MFA1    (P_FX + VA_FXP_MFA1)
#define P_MF      (P_FX + VA_FXP_MF)
#endif

/* the block's factory values: the parameter table's defaults (no effect) */
void va_fx_defaults(volatile uint8_t *v);
/* the factory values of the types the block names (ends a factory patch that set types) */
void va_fx_factory(volatile uint8_t *v);
/* stores value x of the block's parameter i, within the range its type gives it; a new type brings its factory
 * values (and C1-C3 their first parameters). Returns 1 if more than value i changed. */
int va_fx_set(volatile uint8_t *v, int i, int x);
/* CC 91 / 93 (sends) and 36 / 37 / 39 (C1-C3): the block's parameter it sets (*x becomes its value), or -1. With the
 * panel UI (ui.c) CC 36 / 37 / 39 move the Home knobs C1-C3 instead (64 = as stored, docs/ui.md) and return -1. */
int va_fx_cc(const volatile uint8_t *v, int cc, int *x);
/* ask for the effects the block describes (does nothing if nothing changed); from a task, not from render or MIDI */
void va_fx_values(const volatile uint8_t *v);
/* the block from a struct va_fx (Mod-JV80 and Mod-M1 fill it from their sound files); a type of VA_FX_KEEP
 * leaves that effect's values */
void va_fx_to_values(const struct va_fx *f, volatile uint8_t *v);

/* for the unit's pages (ui.c): the block's parameter a VA_FXV_* entry shows now, or -1 */
int va_fx_page_param(const volatile uint8_t *v, int entry);
/* how the block's parameter i looks now: 0 = as its table entry; 1 = as *d (label, range, names; *title: its long
 * name, or 0); 2 = not used by the current type (shown empty, cannot be changed) */
int va_fx_describe(const volatile uint8_t *v, int i, struct va_param *d, const char **title);

#endif
