/* OS 1.07 ("VariOS mode") as seen over USB MIDI, for tests: Roland exclusive, model 00 1D, device 10H. System Common
 * (00 00 00 00), Performance Common (10 00 00 00), Parts 1-6 (11 00 n0 00), Samples 1-128 (20 nn 00 00) and Waves
 * (30 nn 00 00), as in the VariOS MIDI Implementation; the factory values are those of a dump of the unit
 * (docs/data/vsx_dump_os107.txt). A data request is answered from the block it starts in, cut at that block's end.
 * Names are read only (DT1 ignores them). A program change on a part's receive channel chooses its sample.
 * Block 60 (V-Producer's, vs_vpw.h): storage open/close, loading a file of `drive` (a directory) into a sample,
 * its progress. A file is loaded when it is a RIFF WAVE of 8/16-bit PCM, 1-2 channels, up to 48 kHz; the sample
 * takes the file's name. */
#ifndef OS107EMU_H
#define OS107EMU_H

#include <stdint.h>

#define OS_SYSTEM   0x23
#define OS_COMMON   0x78
#define OS_PART     0x71
#define OS_SAMPLE   0x3B
#define OS_WAVE     0x1D
#define OS_PARTS    6

struct os107 {
    uint8_t system[OS_SYSTEM], common[OS_COMMON], part[OS_PARTS][OS_PART];
    uint8_t sample[128][OS_SAMPLE], wave[128][OS_WAVE];
    int writes, requests, silent;
    const char *drive;                  /* block 60: the USB drive's files, or 0 */
    int storage_open, loads, progress;  /* progress: of the last load, 0-100 */
};

void os107_init(struct os107 *u);
void os107_midi(struct os107 *u, const uint8_t *m, int n, void (*out)(void *user, const uint8_t *m, int n), void *user);
/* the sample a part plays (its two 7-bit bytes) */
int os107_part_sample(const struct os107 *u, int part);

#endif
