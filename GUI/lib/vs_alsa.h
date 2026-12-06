/* MIDI to the unit through the ALSA sequencer, so other programs (DAW, keyboard) can use the port at the
 * same time. */
#ifndef VS_ALSA_H
#define VS_ALSA_H

#include <stdint.h>

struct vs_alsa;

/* match: part of the port name to connect to, e.g. "VariOS MIDI". sysex() receives complete messages from it.
 * The client also gets a port "midi in" for keyboards and sequencers (vs_alsa_from(), or aconnect): input()
 * receives their channel messages as status, data 1, data 2 (pitch bend: LSB, MSB). */
struct vs_alsa *vs_alsa_open(const char *client_name, const char *match,
                             void (*sysex)(void *user, const uint8_t *msg, int n),
                             void (*input)(void *user, int status, int d1, int d2), void *user);
/* connects "midi in" to this source, "24:0" or a client name ("Keystation", "Keystation:1"), now and whenever it
 * comes back (vs_alsa_check). Returns 0 when there are already too many. */
int vs_alsa_from(struct vs_alsa *a, const char *source);
/* prints the sources that can be passed to vs_alsa_from(); returns 0 when there is no ALSA sequencer */
int vs_alsa_list(void);
void vs_alsa_close(struct vs_alsa *a);
int vs_alsa_fd(const struct vs_alsa *a);            /* readable: call vs_alsa_read() */
void vs_alsa_read(struct vs_alsa *a);
/* Connects to the port (and the vs_alsa_from() sources) if needed, or notices that it disappeared. Call about
 * once a second.
 * Returns 1 while connected. */
int vs_alsa_check(struct vs_alsa *a);
void vs_alsa_send(struct vs_alsa *a, const uint8_t *sysex, int n);
/* note on/off, poly and channel pressure, control and program change, pitch bend (d1 = LSB, d2 = MSB) */
void vs_alsa_short(struct vs_alsa *a, int status, int d1, int d2);
/* the same, sent by ALSA at a time of the monotonic clock (g_get_monotonic_time(), microseconds): a sequencer's
 * notes keep their timing whatever the program is busy with. A time already past sends now. */
void vs_alsa_short_at(struct vs_alsa *a, uint64_t at, int status, int d1, int d2);
/* drops every message vs_alsa_short_at() scheduled and not yet sent */
void vs_alsa_drop(struct vs_alsa *a);

#endif
