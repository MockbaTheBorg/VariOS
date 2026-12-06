/* Front panel for the synth: raw panel events in, the LCD out (docs/hardware.md "Panel map"). The runtime's main loop
 * calls the synth's panel handlers and va_service one at a time. The UI code (ui.c, panel.c) is kept integer-only. */
#ifndef VA_PANEL_H
#define VA_PANEL_H

#include <stdint.h>

/* raw H8 packet: c<<24 | b<<16 | a<<8 | cmd */
#define VA_CMD(r)      ((r) & 255u)
#define VA_CMD_RELEASE 0x90u
#define VA_CMD_PRESS   0x91u
#define VA_CMD_KNOB    0x94u
#define VA_CMD_ENC     0x95u
#define VA_A(r)        (((r) >> 8) & 255u)
#define VA_B(r)        (((r) >> 16) & 255u)
#define VA_C(r)        (((r) >> 24) & 255u)
#define VA_KEY(r)      ((VA_A(r) << 4) | VA_B(r))
#define VA_KEY_MENU    0x00u
#define VA_KEY_EXIT    0x01u
#define VA_KEY_ENTER   0x03u
#define VA_KEY_PREVIEW 0x04u
#define VA_KEY_LEFT    0x10u
#define VA_KEY_RIGHT   0x11u
#define VA_ENC(r)      ((int)(int8_t)((VA_C(r) << 4) | (VA_B(r) & 15u)))    /* signed, accelerated step */
#define VA_KNOB(r)     ((int)(((VA_C(r) & 1u) << 6) | (VA_B(r) & 63u)))    /* 0..127 */
#define VA_KNOB_ID(r)  (VA_A(r) >> 3)                                      /* 2 = C1, 3 = C2, 4 = C3 */
#define VA_KNOB_SUB(r) (VA_A(r) & 7u)                                      /* use sub-channel 0 only */

enum { VA_CURSOR_OFF, VA_CURSOR_LINE, VA_CURSOR_BLINK };

/* Implemented by the synth. */
void instrument_panel(uint32_t raw);        /* one raw packet */
void instrument_panel_flush(void);          /* after the last packet of a batch: update the LCD */

/* Optional, implemented by the synth: about twice a second, and soon after va_service_wake = 1. Files, LCD, effects. */
void va_service(void);

/* 1: the synth UI owns the LCD (always, on the bare runtime). */
extern volatile uint32_t va_lcd_owned;

/* Write the rows that changed, then set the cursor. Not reentrant: guard with va_trylock(). */
void va_lcd_draw(char row[2][16], int cursor_mode, int col, int line);

/* What the LCD shows now, for the remote protocol. */
void va_lcd_read(char row[2][16], int *cursor_mode, int *col, int *line);

int va_trylock(volatile uint8_t *lock);     /* 1 = acquired */
static inline void va_unlock(volatile uint8_t *lock) { *lock = 0; }

uint32_t va_ms(void);                       /* milliseconds since start */

#endif
