/* The file manager shown when the unit runs PROXY: browse the unit's drives, copy files both ways, make folders,
 * delete, and sync the card with a folder on the computer (lib/vs_sync.h). Requests run on a worker thread; MIDI
 * stays with the caller. */
#ifndef VS_FILESVIEW_H
#define VS_FILESVIEW_H

#include <gtk/gtk.h>
#include <stdint.h>

struct vs_filesview_io {
    void (*send)(void *user, const uint8_t *msg, int n);    /* called on the main thread */
    void (*lost)(void *user);                               /* the unit stopped answering */
    void (*say)(void *user, const char *text);              /* a line for the status bar */
    void (*lcd)(void *user, const char *row0, const char *row1);    /* the unit's LCD, polled while idle */
    void *user;
};

/* local: the folder to sync with when none was chosen before (the card image) */
GtkWidget *vs_filesview_new(const struct vs_filesview_io *io, const char *local);
/* the unit was found: read its card */
void vs_filesview_start(GtkWidget *view);
/* stop: cancel what runs (the unit went away) */
void vs_filesview_stop(GtkWidget *view);
/* a SysEx from the unit (main thread) */
void vs_filesview_input(GtkWidget *view, const uint8_t *msg, int n);

#endif
