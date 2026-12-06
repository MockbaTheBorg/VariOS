/* The VariOS front panel, drawn after the real unit: knobs C1-C3, LEDs, the 16x2 LCD, MENU, EXIT, CURSOR, VALUE
 * (push = ENTER) and VOLUME (push = PREVIEW). Shows what it is given and reports what is done to it; it knows
 * nothing about synths or MIDI, so every synth program uses it unchanged.
 *   knobs  drag up/down or scroll; positions are this panel's own, like the unit's pots (the unit catches)
 *   VALUE  scroll to turn; press = ENTER (held while the mouse button is down)
 *   VOLUME scroll to turn (Vemu output gain; the unit's volume is analog); press = PREVIEW */
#ifndef VS_FRONT_H
#define VS_FRONT_H

#include <gtk/gtk.h>

enum { VS_LED_MIDI, VS_LED_TEMPO, VS_LED_PC, VS_LED_USB, VS_LED_MENU /* the MENU key's own red LED */ };

struct vs_front_io {
    void (*key)(void *user, int key, int down);         /* key: VSR_KEY_* (remote_proto.h) */
    void (*knob)(void *user, int knob, int pos);        /* knob 0..2 = C1..C3, pos 0..127 */
    void (*turn)(void *user, int steps);                /* VALUE, + = clockwise */
    void (*volume)(void *user, double gain);            /* Vemu: the VOLUME knob was turned: output gain 0..4 (the unit's is analog); may be null */
    void (*power)(void *user);                          /* the POWER rocker was pressed (Vemu: switch off and on); may be null */
    void (*power_off)(void *user);                      /* Vemu: POWER held for a while: the unit is switched off (the panel goes dark); may be null */
    void (*power_on)(void *user, const int *keys, int n);   /* Vemu: POWER pressed while off: switch on with these keys (VSR_KEY_*) held; may be null */
    void *user;
};

GtkWidget *vs_front_new(const struct vs_front_io *io);
/* the LCD: two rows of up to 16 characters (shorter ones are padded), cursor VSR_CURSOR_* at col, row */
/* a cursor mode of the PC program only (the unit's are VSR_CURSOR_*): a blinking underline, as Roland's programs show */
#define VS_CURSOR_LINE_BLINK 3
void vs_front_lcd(GtkWidget *front, const char *row0, const char *row1, int cursor, int col, int row);
/* the LCD with row 0 as text and row 1 as 16 level bars, 0..8 dots high (a waiting animation) */
void vs_front_bars(GtkWidget *front, const char *row0, const int heights[16]);
/* Vemu: the LCD's user characters (codes 0-7, 8-15 the same), 8 rows of 5 dots each */
void vs_front_glyphs(GtkWidget *front, const unsigned char glyphs[8][8]);
void vs_front_set_volume(GtkWidget *front, double gain);   /* Vemu: move the VOLUME knob to a gain 0..4 without a callback */
void vs_front_led(GtkWidget *front, int led, int on);
void vs_front_flash(GtkWidget *front, int led);         /* lights the LED briefly */
/* the LED as the unit's panel packet "97 row column value" sets it: 0 off, 1 on, 2 or 3 blinking (about 2 Hz) */
void vs_front_led_value(GtkWidget *front, int led, int value);
/* Vemu: the unit is off: no LCD backlight, no LEDs. MENU, EXIT, CURSOR, VALUE and VOLUME toggle a ring (a key to hold at
 * power-on) and POWER switches on with them (power_on); the rings go. vs_front_off(front, 0) = on again. */
void vs_front_off(GtkWidget *front, int off);

#endif
