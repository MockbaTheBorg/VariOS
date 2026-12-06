/* Card sync over USB: the same rules and the same record (.mycard.json on the card) as the project's ./mycard,
 * so either can be used. The card's files are compared by the SHA-256 the unit computes itself: only files that
 * differ cross the cable.
 *
 *   sync (PC -> card): copy what changed in the local folder; files the unit made or changed are kept and named
 *   pull (card -> PC): copy back what the unit changed since the last sync
 *
 * Quick (the default): each file is checked by what it is (vs_sync.c kind_of): files that never change by their
 * size alone (Roland's programs, card images, samples, SysEx banks), our programs by their first and last 64 KB,
 * what the synths save into (patches, banks, projects) and small files by a whole hash. Recorded on the card in
 * .mycard-quick.json.
 * Full: whole-file SHA-256 (.mycard.json), as ./mycard does. Both records are kept up to date either way.
 *
 * Runs on a worker thread (it uses vs_files). say() reports steps as text; it is called on that thread. */
#ifndef VS_SYNC_H
#define VS_SYNC_H

#include "vs_files.h"

enum { VS_SYNC_ADD, VS_SYNC_UPDATE, VS_SYNC_DELETE, VS_SYNC_RENAME };

struct vs_sync_action { int verb; char *key; };
struct vs_sync_note { char *text, *key; };

struct vs_plan {
    int pull, quick;
    char *local;                        /* the local folder */
    GHashTable *mine, *card;            /* key (casefolded "SF2/x.sf2") -> struct vs_sync_file */
    GHashTable *last;                   /* key -> hash text at the last sync, of the kind compared */
    GHashTable *full, *sample;          /* the card's two records */
    GArray *actions;                    /* struct vs_sync_action */
    GArray *notes;                      /* struct vs_sync_note */
    uint64_t bytes;                     /* to copy */
};

struct vs_sync_file { char *rel; char hash[72]; uint32_t size; };   /* hash: of the kind compared */

/* compare the local folder with the card (drive B:). 0 and *out, or an error (vs_files_error) */
int vs_sync_plan(struct vs_files *f, const char *local, int pull, int quick, struct vs_plan **out,
                 void (*say)(void *user, const char *text), void *user);
/* do it, then write the card's record. 0, or the first error (what was done stays done) */
int vs_sync_apply(struct vs_files *f, struct vs_plan *p, void (*say)(void *user, const char *text), void *user);
void vs_plan_free(struct vs_plan *p);
/* "update  SF2/x.sf2" */
char *vs_sync_line(const struct vs_plan *p, const struct vs_sync_action *a);
/* the name of key as the files have it */
const char *vs_sync_name(const struct vs_plan *p, const char *key);

#endif
