/* On-screen keyboard: mouse (the nearer the front edge of a key, the louder) and the computer keyboard
 * (rows Z.. and Q.., one velocity that the program sets). */
#ifndef VS_KEYS_H
#define VS_KEYS_H

#include <gtk/gtk.h>

#define VS_KEYS_VELOCITY 100            /* computer keyboard, until set otherwise */
#define VS_KEYS_LOW      48             /* note of the computer key Z, until set otherwise (C3) */
#define VS_KEYS_LOW_MIN  0              /* C-1, MIDI note 0 */
#define VS_KEYS_LOW_MAX  96             /* C7: the Q row then ends at G9, note 124 */

GtkWidget *vs_keys_new(void (*note)(void *user, int note, int on, int velocity), void *user);
/* computer keyboard; returns 1 if the key plays a note or shifts the octave (Page Up / Down) */
int vs_keys_key(GtkWidget *keys, guint keyval, guint keycode, int down);
void vs_keys_release(GtkWidget *keys);                  /* all notes off */
/* shows a note played elsewhere (a MIDI keyboard) as pressed or not; does not call note() */
void vs_keys_show(GtkWidget *keys, int note, int on);
void vs_keys_set_velocity(GtkWidget *keys, int velocity);       /* computer keyboard, 1..127 */
/* computer keyboard transposition: the note of Z, a C (rounded down) from VS_KEYS_LOW_MIN to _MAX */
void vs_keys_set_low(GtkWidget *keys, int low);
int vs_keys_low(GtkWidget *keys);
/* mouse velocity at height y of a key `length` pixels long: 20 at the back, 127 at the front edge */
int vs_keys_mouse_velocity(double y, double length);

#endif
