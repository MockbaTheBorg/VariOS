/* A rotary control for values 0..max: drag up/down (Shift = fine), scroll, arrow keys, double click for the
 * default. Drawn in the widget's CSS color. */
#ifndef VS_KNOB_H
#define VS_KNOB_H

#include <gtk/gtk.h>

GtkWidget *vs_knob_new(int def, int max, void (*changed)(void *user, int value), void *user);
void vs_knob_set(GtkWidget *knob, int value);          /* does not call changed() */
void vs_knob_set_default(GtkWidget *knob, int def);    /* what a double click goes back to; < 0: nothing */
void vs_knob_set_max(GtkWidget *knob, int max);        /* another range (the value is kept within it) */
int vs_knob_get(GtkWidget *knob);
int vs_knob_dragging(GtkWidget *knob);

#endif
