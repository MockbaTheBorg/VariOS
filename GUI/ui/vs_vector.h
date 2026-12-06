/* A vector pad for synths that mix four sources by a joystick (MOD-WS, the Wavestation's vector): a diamond with
 * the sources at its corners (left, top, right, bottom), a dot where the two controls put the mix; drag to move it,
 * double click to centre it. Values 0..127, 64 = centre: x goes from the left corner to the right one, y from the
 * bottom to the top. */
#ifndef VS_VECTOR_H
#define VS_VECTOR_H

#include <gtk/gtk.h>

/* corners: the names at the left, top, right and bottom corner. changed() while dragging. */
GtkWidget *vs_vector_new(const char *const corners[4], void (*changed)(void *user, int x, int y), void *user);
int vs_vector_is(GtkWidget *widget);
void vs_vector_set(GtkWidget *widget, int x, int y);   /* does not call changed() */
int vs_vector_dragging(GtkWidget *widget);
/* an X-Y pad (a square, x left to right, y bottom to top) instead of the diamond; title: drawn in its corner */
void vs_vector_set_square(GtkWidget *widget, const char *title);

#endif
