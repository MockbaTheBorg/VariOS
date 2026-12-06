/* The VariOS front panel, drawn after the real unit: knobs C1-C3, LEDs, the 16x2 LCD, MENU, EXIT, CURSOR, VALUE
 * (push = ENTER) and VOLUME (push = PREVIEW). Shows what it is given and reports what is done to it; it knows
 * nothing about synths or MIDI, so every synth program uses it unchanged.
 *   knobs  drag up/down or scroll; positions are this panel's own, like the unit's pots (the unit catches)
 *   VALUE  scroll to turn; press = ENTER (held while the mouse button is down)
 *   VOLUME the unit's volume is analog; press = PREVIEW */
#ifndef VS_FRONT_H
#define VS_FRONT_H

#include <gtk/gtk.h>

enum { VS_LED_MIDI, VS_LED_TEMPO, VS_LED_PC, VS_LED_USB, VS_LED_MENU /* the MENU key's own red LED */ };

struct vs_front_io {
    void (*key)(void *user, int key, int down);         /* key: VSR_KEY_* (remote_proto.h) */
    void (*knob)(void *user, int knob, int pos);        /* knob 0..2 = C1..C3, pos 0..127 */
    void (*turn)(void *user, int steps);                /* VALUE, + = clockwise */
    void *user;
};

GtkWidget *vs_front_new(const struct vs_front_io *io);
/* the LCD: two rows of up to 16 characters (shorter ones are padded), cursor VSR_CURSOR_* at col, row */
/* a cursor mode of the PC program only (the unit's are VSR_CURSOR_*): a blinking underline, as Roland's programs show */
#define VS_CURSOR_LINE_BLINK 3
void vs_front_lcd(GtkWidget *front, const char *row0, const char *row1, int cursor, int col, int row);
/* the LCD with row 0 as text and row 1 as 16 level bars, 0..8 dots high (a waiting animation) */
void vs_front_bars(GtkWidget *front, const char *row0, const int heights[16]);
/* the unit's custom characters: slot 0-7 rows top first, 5 dots (bit 4 = left); codes 0-7 and 8-15 show them */
void vs_front_glyphs(GtkWidget *front, const unsigned char glyph[8][8]);
void vs_front_led(GtkWidget *front, int led, int on);
void vs_front_flash(GtkWidget *front, int led);         /* lights the LED briefly */
/* the LED as the unit's panel packet "97 row column value" sets it: 0 off, 1 on, 2 or 3 blinking (about 2 Hz) */
void vs_front_led_value(GtkWidget *front, int led, int value);

#endif
