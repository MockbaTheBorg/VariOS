#ifndef BARE_FX_H
#define BARE_FX_H
/* Effects on the ESP4, from recorded host sequences of the VariOS-8 effects (fxdata.c, tools/espcap.py, docs/bare/effects.md). */
void fx_start(void);                    /* the chip's bring-up: base program, default reverb; call before audio is unmuted */
void fx_reverb(int type);               /* 0 off, 1-3 room, 4-6 hall, 7 garage, 8 plate, 9 non-linear, 10 delay (factory settings) */
void fx_chorus(int type);               /* 0 off, 1-4 chorus, 5 feedback chorus, 6 flanger, 7 short delay, 8 feedback short delay */
void fx_mfx(int type);                  /* multi-effect 0 thru ... 41 pseudo stereo (names: sdk/fx_data.c va_mfx_choice); input is bus slots 4 and 5 */
#endif
