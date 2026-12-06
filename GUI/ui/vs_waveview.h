/* A wave chooser for synths that play waves (MOD-WAVE): the chosen wave drawn as the synth describes it (WAVE,
 * lib/vs_client.h vs_client_wave), its kind (single cycle, loop, one-shot) and ◀ ▶ to step through the list. */
#ifndef VS_WAVEVIEW_H
#define VS_WAVEVIEW_H

#include <gtk/gtk.h>
#include "vs_client.h"

/* names: the synth's choice names (index = value). picture() returns the wave's picture or 0 while it is asked
 * for (call vs_wave_redraw when it comes); changed() when the user picks another. */
GtkWidget *vs_wave_new(int nchoices, const char (*names)[VS_TEXT],
                       const struct vs_wave *(*picture)(void *user, int value),
                       void (*changed)(void *user, int value), void *user);
int vs_wave_is(GtkWidget *widget);
void vs_wave_set(GtkWidget *widget, int value);        /* does not call changed() */
void vs_wave_redraw(GtkWidget *widget);

#endif
