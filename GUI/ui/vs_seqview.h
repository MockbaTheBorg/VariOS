/* The Sequencer tab, the same for every synth: transport, 8 patterns a patch (lib/vs_seq.h) edited on a grid of
 * steps and scale degrees, kept in ~/.config/varios-gui/patterns/<synth>.ini (tempo and keyboard mode in
 * sequencer.ini). A synth that keeps patterns itself (VariOS-303) copies them both ways. MIDI stays with the caller. */
#ifndef VS_SEQVIEW_H
#define VS_SEQVIEW_H

#include <gtk/gtk.h>
#include <stdint.h>
#include "vs_seq.h"

/* where a synth keeps patterns besides the computer */
enum { VS_SEQVIEW_LOCAL, VS_SEQVIEW_TB303, VS_SEQVIEW_PATCH };

struct vs_seqview_io {
    /* a channel message due at a monotonic time (microseconds); status 0 = drop everything scheduled */
    void (*emit)(void *user, uint64_t at, int status, int d1, int d2);
    void (*step)(void *user);                   /* a step began: blink a light */
    /* synths that keep patterns (vs_seqview_set_unit): read them all (answer with vs_seqview_unit_data), write one
     * (index 0..; -1 = the tempo, two nibbles) */
    void (*unit_read)(void *user);
    void (*unit_write)(void *user, int index, const uint8_t *data, int n);
    /* VS_SEQVIEW_PATCH: a pattern edited here, for the unit's current patch */
    void (*pattern_write)(void *user, int index, const struct vs_pattern *p);
    void *user;
};

GtkWidget *vs_seqview_new(const struct vs_seqview_io *io);
/* a key from the keyboard (on screen, computer, MIDI in): 1 = the sequencer took it, 0 = play it as usual */
int vs_seqview_key(GtkWidget *view, int note, int on);
/* whose patterns are shown: each synth's patch has its own 8 (title: "U001 SawBs 1") */
void vs_seqview_set_patch(GtkWidget *view, const char *synth, const char *patch, const char *title);
/* where the synth keeps patterns: LOCAL (only here), TB303 (VariOS-303: count of steps steps, From unit / To unit
 * buttons; unit_data with its bytes), PATCH (our synths: with the patch, read at each patch change through
 * unit_read and pattern_data, edits written at once through pattern_write) */
void vs_seqview_set_unit(GtkWidget *view, int kind, int count, int steps);
void vs_seqview_unit_data(GtkWidget *view, int index, const uint8_t *data, int n);
/* PATCH: the unit's pattern index of the current patch; 0 = it has none there */
void vs_seqview_pattern_data(GtkWidget *view, int index, const struct vs_pattern *p);
/* stop playing (the synth went away, Panic) */
void vs_seqview_stop(GtkWidget *view);

#endif
