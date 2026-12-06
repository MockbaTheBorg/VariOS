/* Patch files on the PC: text, one [patch] section per patch, parameters keyed by their MIDI CC number (so
 * files survive new or reordered parameters). Used for single patches and bank backups. */
#ifndef VS_PATCHFILE_H
#define VS_PATCHFILE_H

#include "vs_client.h"

struct vs_file_patch {
    struct vs_patch patch;
    int user;                       /* user slot 0.. it was saved from, or -1 */
};

/* 0 = ok, -1 = file error (errno) */
int vs_patchfile_save(const char *path, const struct vs_synth *s, const struct vs_file_patch *p, int n);

/* Returns the number of patches read (parameters missing in the file take the synth's defaults), -1 = file
 * error, -2 = a different synth, -3 = not a patch file */
int vs_patchfile_load(const char *path, const struct vs_synth *s, struct vs_file_patch *p, int max);

#endif
