/* Client of the unit's file service (sdk/files_proto.h, PROXY): list, hash, copy to and from the unit, make and
 * remove folders. No GTK, no MIDI: the caller sends the requests and hands in the replies.
 *
 * The operations block until the unit answers, so run them on a worker thread. send() is called from that thread;
 * vs_files_input() may be called from any thread (the one that reads MIDI). Paths are the unit's: "B:\SF2\x.sf2",
 * folders with a trailing backslash where noted. Names are bytes as the card holds them (ASCII in practice). */
#ifndef VS_FILES_H
#define VS_FILES_H

#include <stdint.h>
#include <glib.h>

/* results: 0 = done, > 0 = the unit's VSF_E_* code, < 0 = one of these */
#define VS_FILES_LOST       (-1)        /* no reply */
#define VS_FILES_LOCAL      (-2)        /* the local file could not be read or written */
#define VS_FILES_CANCELLED  (-3)
#define VS_FILES_MISMATCH   (-4)        /* copied, but the hash differs */

struct vs_files;

struct vs_entry {
    char *name;                         /* g_free */
    int dir;
    uint32_t size;
};

struct vs_files *vs_files_new(void (*send)(void *user, const uint8_t *msg, int n), void *user);
void vs_files_free(struct vs_files *f);
/* bytes of file data per request the transport carries: USB MIDI (default) VSF_MAX_READ / 384, the USB bulk
 * transport (vs_usb.h) VSF_USB_MAX each. The unit's HELLO may lower them. */
void vs_files_set_limits(struct vs_files *f, int max_read, int max_write);
/* a SysEx from the unit; not ours is ignored */
void vs_files_input(struct vs_files *f, const uint8_t *msg, int n);
/* set from any thread to stop the operation running (it returns VS_FILES_CANCELLED) */
void vs_files_cancel(struct vs_files *f, int on);
/* bytes moved so far by the operation running, and its total: for a progress bar, from any thread */
void vs_files_progress(struct vs_files *f, uint64_t *done, uint64_t *total);

int vs_files_hello(struct vs_files *f, int *version);
/* folder ends with "\": its entries, folders first (GArray of struct vs_entry; free with vs_files_entries_free) */
int vs_files_list(struct vs_files *f, const char *folder, GArray **out);
void vs_files_entries_free(GArray *a);
/* sample = 0: SHA-256 of the whole file; 1: of its size and first and last 64 KB (VSF_SAMPLE), a quick check */
int vs_files_hash(struct vs_files *f, const char *path, int sample, uint32_t *size, uint8_t digest[32]);
/* the same sample hash of a local file, as the unit makes it; 0 = cannot be read */
int vs_files_sample_local(const char *path, uint8_t digest[32], uint32_t *size);
/* the unit's file into a local one (replaced), then compared with the unit's hash */
int vs_files_get(struct vs_files *f, const char *path, const char *local);
/* a local file onto the unit (replaced), then compared with the unit's hash */
int vs_files_put(struct vs_files *f, const char *local, const char *path);
int vs_files_delete(struct vs_files *f, const char *path);
int vs_files_mkdir(struct vs_files *f, const char *path);     /* no trailing "\" */
int vs_files_rmdir(struct vs_files *f, const char *path);
/* 1: let drive A: (the unit's internal flash) be written until 0 or the unit restarts */
int vs_files_internal(struct vs_files *f, int on);
/* a result as words */
const char *vs_files_error(int r);

#endif
