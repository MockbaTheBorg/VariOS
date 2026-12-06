#ifndef BARE_PANEL_H
#define BARE_PANEL_H
#include <stdint.h>

/* Front panel (H8 on SCIF2). Packets are 4 bytes both ways; sequences from the Roland traces: docs/bare/rolandboot.md. */
void panel_open(void);                  /* SCIF2 at 31,250 baud, "FC 02" baud switch, 208,333 baud, OS 1.07-style init */
void panel_send(uint8_t a, uint8_t b, uint8_t c, uint8_t d);
int  panel_poll(uint8_t packet[4]);     /* 1 = a whole packet came in; call often (the FIFO is 16 bytes) */
void panel_led(uint8_t row, uint8_t column, uint8_t on);    /* "97 row column value" */
uint8_t panel_led_value(uint8_t row, uint8_t column);       /* the last value panel_led() sent */

#define PK_KEY_DOWN 0x91                /* 91 row column 00 */
#define PK_KEY_UP   0x90
#define PK_ENCODER  0x95                /* 95 00 lo hi: signed step (int8)(hi << 4 | lo & 15) */
#define PK_KNOB     0x94                /* 94 id lo hi: value = (lo & 63) | (hi & 1) << 6; id from the F4 table (0, 1, 2 here) */

#endif
