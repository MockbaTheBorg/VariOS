/* Samples for OS 1.07 (VariOS mode), without V-Producer.
 *
 * The unit reads a sample from a file on its USB drive (the RAM disk, mounted on the PC as VARIOS_DRV). The file is
 * a ".vpw": a RIFF WAVE whose "fmt " and "data" chunks are 16-bit PCM at 44.1 kHz, mono or stereo, with V-Producer's
 * VariPhrase analysis in the chunks vpfl, vpsc, vplp, vpno, vpdt, rdmd (docs/re/vpenc.md). A plain WAV loads but plays
 * silent (no events, NO ENCODE). vs_vpw_convert makes the analysis with V-Producer's encoder, ported to C (lib/vpenc,
 * the same bytes as VpEnc.dll). The transfer, as V-Producer does it (docs/re/vproducer3.md):
 *   DT1 60 00 01 00 [0, 0]               open the storage (the RAM disk): the PC may write
 *   copy NAME.vpw to the drive
 *   DT1 60 00 01 00 [0, 1]               close it: the unit reads the drive again
 *   DT1 60 00 02 00 [nH, nL, "NAME.vpw"] load the file into sample n (0-127); the name is the file's whole name
 *   RQ1 60 00 02 01, 5 bytes             progress: the last byte reaches 100
 * Each DT1 is acknowledged: F0 41 10 00 1D 12 60 00 c 00 rr cs F7, rr 0 = done (4 = no such file). The sample is
 * named after the file. Afterwards the file is removed from the drive the same way (open, delete, close). */
#ifndef VS_VPW_H
#define VS_VPW_H

#include <stddef.h>
#include <stdint.h>
#include <glib.h>

#define VS_VPW_NAME 12                  /* a sample's name, from its file's */
#define VS_VPW_RATE 44100
#define VS_VPW_MIN_FRAMES 2205          /* the encoder's minimum (50 ms): shorter samples get silence after */
#define VS_VPW_MAX_FRAMES (600 * VS_VPW_RATE)

/* encode types (the sample's Encode Type on the unit) */
#define VS_VPW_SOLO     1               /* one voice or instrument, one note at a time */
#define VS_VPW_BACKING  3               /* rhythm, loops, mixes */
#define VS_VPW_ENSEMBLE 5               /* chords, several instruments */

/* a WAV (PCM 8/16/24/32 bits or float, any channels, any rate) as the unit plays it: 16-bit PCM at 44.1 kHz, the first
 * two channels, analysed as encode type `type` with original key `key` (a MIDI note, 60 = C4). 0 and *error when it is
 * not a WAV the unit can take or the encoder fails. Takes about a second per minute of sound (ENSEMBLE: more); it
 * may run in another thread (one encode at a time). */
GBytes *vs_vpw_convert(const uint8_t *wav, size_t n, int type, int key, char **error);
/* the tempo of a loop in wav (from vs_vpw_convert), BPM x 10000 as the unit keeps it (Original Tempo), or 0 when
 * it finds none: a beat in the sound's onsets (60-180 BPM), made exact when the sample is whole bars of 4/4 */
int vs_vpw_tempo(GBytes *wav);
/* a sample name from a file's path: its base name, upper case, A-Z 0-9 _ -, at most VS_VPW_NAME */
void vs_vpw_name(const char *path, char out[VS_VPW_NAME + 1]);
/* the mounted drive of a VariOS (it holds a file "VariOS-<serial>"), or 0; g_free it */
char *vs_vpw_drive(void);

struct vs_vpw_io {
    void (*send)(void *user, const uint8_t *m, int n);
    void (*progress)(void *user, int percent, const char *text);        /* may be 0 */
    void (*done)(void *user, int ok, const char *text);
    void *user;
};

struct vs_vpw;
struct vs_vpw *vs_vpw_new(const struct vs_vpw_io *io);
void vs_vpw_free(struct vs_vpw *v);
/* send wav (from vs_vpw_convert) as sample slot (0-127) named name through the drive mounted at drive; 0 if busy */
int vs_vpw_start(struct vs_vpw *v, const char *drive, const char *name, GBytes *wav, int slot, uint64_t now_ms);
int vs_vpw_busy(const struct vs_vpw *v);
/* every message from the unit: 1 if it was the transfer's */
int vs_vpw_input(struct vs_vpw *v, const uint8_t *m, int n, uint64_t now_ms);
void vs_vpw_tick(struct vs_vpw *v, uint64_t now_ms);   /* every few ms */
/* the Original Tempo of sample slot (0-127), BPM x 10000 (200000-2500000): DT1 to its Wave block (30 nn 00 00);
 * the encoder's analysis does not depend on it */
void vs_vpw_set_tempo(struct vs_vpw *v, int slot, int tempo);

#endif
