/* Remote control and patch librarian over SysEx (protocol: remote_proto.h), built on the instrument's UI
 * description (ui.h). Integer code only. Runs in the MIDI task.
 * Makefile: SRCS += ../../sdk/remote.c; call va_remote_midi() from instrument_midi() for msg[0] == 1. */
#ifndef VA_REMOTE_H
#define VA_REMOTE_H

#include "ui.h"
#include "remote_proto.h"

struct va_remote_status {
    uint32_t cpu;                   /* percent of one block */
    uint8_t voice_limit, voices, channel, save;
    uint8_t active;                 /* sounding now; VSR_NOT_COUNTED unless status() sets it */
};

struct va_remote_browse {
    uint32_t rev, used_kb, total_kb;
    int nentries, npresets, preset, state, percent;
    const char *dir, *file, *error;
};

/* optional, for instruments that play files (see remote_proto.h). Runs in the MIDI task: only report and
 * leave requests. */
struct va_remote_browser {
    void (*status)(struct va_remote_browse *b);
    const char *(*entry)(int i, int *is_dir);       /* 0 = none */
    void (*preset)(int i, char *name, int *bank, int *program);     /* name: 21 bytes */
    void (*open)(int entry);
    void (*select)(int preset);
    void (*drive)(int drive);
    void (*save)(void);
    void (*write)(int slot, const char *name);      /* optional; name: VSR_NAME_LEN bytes */
};

/* optional: sequencer patterns (patch.h provides them: va_patch_remote_patterns) */
struct va_remote_patterns {
    int count, steps;
    const uint8_t *(*get)(int slot, int pattern);   /* slot -1 = current; 0 = none there */
    uint8_t *(*edit)(int pattern);                  /* of the current patch */
};

struct va_remote_def {
    const char *synth, *version;
    const struct va_ui_def *ui;     /* params, pages, value, set, format */
    int nparams, nfactory, nuser;
    /* slot 0..nfactory-1 = factory, then user. name: VSR_NAME_LEN bytes, values: nparams bytes; either may be 0 */
    void (*get_patch)(int slot, char *name, uint8_t *values);
    void (*current)(char *name, int *slot);         /* name of the edit buffer */
    void (*rename)(const char *name);
    void (*load)(int slot);
    void (*put_patch)(int user, const char *name, const uint8_t *values);   /* write a user slot and save */
    void (*store)(int user, const char *name);                              /* current patch -> slot, save */
    void (*status)(struct va_remote_status *s);
    const struct va_remote_browser *browser;        /* may be 0 */
    /* optional (WAVE): a picture of the wave a choice of param plays. kind VSR_WAVE_*, the loop in points,
     * points: VSR_WAVE_POINTS x (low, high), 0..127. 0 = no wave there (refused) */
    int (*wave)(int param, int value, uint8_t *kind, uint8_t *loop_from, uint8_t *loop_to, uint8_t *points);
    const struct va_remote_patterns *patterns;     /* may be 0 */
    /* optional (SHOW): the lines of the PC program's large display, "key=value"; returns how many */
    int (*show)(char lines[VSR_SHOW_LINES][VSR_SHOW_LEN]);
};

#define VA_REMOTE_MAX_PARAMS 256

void va_remote_init(const struct va_remote_def *def);

/* One complete SysEx message (F0 .. F7). Returns the reply length written to out (VSR_MAX_REPLY bytes),
 * or 0 if the message is not for this protocol. */
int va_remote_handle(const uint8_t *in, int n, uint8_t *out);

#endif
