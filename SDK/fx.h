#ifndef BARE_FX_H
#define BARE_FX_H
/* Effects on the ESP4, from recorded host sequences of the VariOS-8 effects (fxdata.c, tools/espcap.py, docs/bare/effects.md). */
void fx_start(void);                    /* the chip's bring-up: base program, default reverb; call before audio is unmuted */
void fx_reverb(int type);               /* 0 off, 1.. the types of api/fx.h (room, hall, garage, plate, non-linear, delay; factory settings) */
void fx_chorus(int type);               /* 0 off, 1.. the types of api/fx.h (chorus, flanger, short delay; factory settings) */
void fx_mfx(int type);                  /* multi-effect 0 thru ... VA_MFX_TYPES - 1 (names: sdk/fx_data.c va_mfx_choice); input is bus slots 4 and 5 */
#endif
