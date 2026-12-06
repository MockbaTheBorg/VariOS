/* A synth's large display (look option "screen"), drawn from the lines the synth sends (remote_proto.h SHOW:
 * "key=value"). Drawn like the V-Synth's PATCH PLAY screen: the patch's number and name, its structure as blocks
 * (OSC1, OSC2, MOD, COSM1, COSM2, TVA joined as the structure type joins them), and the tempo, arpeggio and pad.
 * Keys it knows: name, bank, struct (1-3), osc1, osc2, mod, cosm1, cosm2 ("TYPE|detail"), tempo, arp, pad, zones.
 * Other lines are listed under the blocks. */
#ifndef VS_SCREEN_H
#define VS_SCREEN_H

#include <gtk/gtk.h>
#include "vs_client.h"

GtkWidget *vs_screen_new(void);
void vs_screen_set(GtkWidget *widget, const struct vs_show *show);

#endif
