/* The VariOS effects (ESP4 chip: they cost the SH-4 nothing). See docs/re/re_effects.md.
 *
 * Audio: add a mono send to bus slot VA_SEND_REVERB or VA_SEND_CHORUS in instrument_render().
 * Settings: describe what you want in struct va_fx and call va_fx_request() from a task (panel hook or
 * va_service; never from render or MIDI code). The change is made at once, in the task that asks, by our effects
 * library (bare/fxlib). A type change waits for the chip (about 60 ms per effect). Synths use it through the standard
 * effects block (fxstd.h). */
#ifndef VA_FX_H
#define VA_FX_H

#include <stdint.h>

#define VA_SEND_REVERB  2               /* confirmed on hardware (FXTEST) */
#define VA_SEND_CHORUS  3               /* from static analysis, not yet heard */

#define VA_REVERB_TYPES 11              /* 0 off, 1-3 room, 4-6 hall, 7 garage, 8 plate, 9 non-linear, 10 delay */
#define VA_CHORUS_TYPES 9               /* 0 off, 1-4 chorus, 5 feedback chorus, 6 flanger, 7-8 short delay */
#define VA_FX_KEEP      (-1)            /* leave that effect as it is */

/* Multi-effect (MFX), see docs/re/re_mfx.md. It processes bus slots 4 / 5: while va_fx_mfx_active is not -1 (and
 * the instrument wants the effect), send the sound THERE instead of slots 0 / 1. */
#define VA_MFX_LEFT     4
#define VA_MFX_RIGHT    5
#define VA_MFX_TYPES    46              /* 0 thru ... 41 (Roland), 42.. ours (fxlib/ours); names in va_mfx_choice[1..] */
#define VA_MFX_ROLAND   42              /* the types below it are Roland's (a V-Synth patch file has only these) */
#define VA_MFX_NONE     255             /* va_mfx_control, va_reverb_time: this type has no such parameter */

/* parameters per type, at most (each type has its own count, va_*_count) */
#define VA_REVERB_SLOTS 24
#define VA_CHORUS_SLOTS 10
#define VA_MFX_SLOTS    32

/* Every parameter of each effect, as its type defines it: 0..va_*_max[type][i], i < va_*_count[type]. */
struct va_fx {
    int8_t reverb_type;                 /* VA_FX_KEEP or 0..VA_REVERB_TYPES - 1 */
    uint8_t reverb_level;               /* 0..127 */
    uint8_t reverb_param[VA_REVERB_SLOTS];
    int8_t chorus_type;                 /* VA_FX_KEEP or 0..VA_CHORUS_TYPES - 1 */
    uint8_t chorus_level, chorus_to_reverb;                 /* 0..127 */
    uint8_t chorus_param[VA_CHORUS_SLOTS];
    int8_t mfx_type;                    /* -1 not used (switched off if it was on), 0..VA_MFX_TYPES - 1 */
    uint8_t mfx_level, mfx_to_chorus, mfx_to_reverb;        /* 0..127 */
    uint8_t mfx_param[VA_MFX_SLOTS];
};

/* The multi-effect type that is loaded and switched on, or -1. Written by the effects task. */
extern volatile int8_t va_fx_mfx_active;
extern uint32_t va_fx_mfx_failures;     /* multi-effect loads that did not take */

/* Asks for these settings; does nothing if they are what was asked last. */
void va_fx_request(const struct va_fx *want);

/* Pool patch of the effects task's unused event handler (FX_PATCHES): applies the latest request. */
void va_fx_service(void *efct);

/* A value of 0..127 around a factory setting: 64 = def, 0 = 0, 127 = max (for sound files whose effect settings are
 * offsets from the type's own, Mod-JV80). */
int va_fx_scaled(int knob, int def, int max);

/* the types' parameters: number, factory setting, maximum, names (5 characters; up to 15 for the LCD's top row) */
extern const uint8_t va_reverb_count[VA_REVERB_TYPES], va_reverb_def[VA_REVERB_TYPES][VA_REVERB_SLOTS],
                     va_reverb_max[VA_REVERB_TYPES][VA_REVERB_SLOTS];
extern const char *const va_reverb_pshort[VA_REVERB_TYPES][VA_REVERB_SLOTS], *const va_reverb_plong[VA_REVERB_TYPES][VA_REVERB_SLOTS];
extern const uint8_t va_reverb_time[VA_REVERB_TYPES];       /* the main time parameter (REVERB page), or VA_MFX_NONE */
extern const uint8_t va_chorus_count[VA_CHORUS_TYPES], va_chorus_def[VA_CHORUS_TYPES][VA_CHORUS_SLOTS],
                     va_chorus_max[VA_CHORUS_TYPES][VA_CHORUS_SLOTS];
extern const char *const va_chorus_pshort[VA_CHORUS_TYPES][VA_CHORUS_SLOTS], *const va_chorus_plong[VA_CHORUS_TYPES][VA_CHORUS_SLOTS];
extern const uint8_t va_mfx_count[VA_MFX_TYPES], va_mfx_def[VA_MFX_TYPES][VA_MFX_SLOTS], va_mfx_max[VA_MFX_TYPES][VA_MFX_SLOTS];
extern const char *const va_mfx_pshort[VA_MFX_TYPES][VA_MFX_SLOTS], *const va_mfx_plong[VA_MFX_TYPES][VA_MFX_SLOTS];
extern const uint8_t va_mfx_control[VA_MFX_TYPES][4];       /* C1-C3 of a new patch, then Balance (or VA_MFX_NONE) */
extern const char *const va_mfx_choice[VA_MFX_TYPES + 1];   /* "Off", then 5-character type names */

#endif
