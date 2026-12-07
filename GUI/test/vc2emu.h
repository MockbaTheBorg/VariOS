/* A VC-2 as seen over USB MIDI, for tests: Roland exclusive (model 00 00 0D, device 10H) on the parts of its map
 * the GUI uses (Setup's bank select and program, the temporary patch, the 448 user patches), bank select and
 * program change on channel 1. Like the unit, a data request answers only the addresses that exist (the gaps of a
 * patch are left out) in DT1 messages of at most 256 bytes. */
#ifndef VC2EMU_H
#define VC2EMU_H

#include <stdint.h>

#define VC2_PATCH   (5 * 128 + 14)              /* 00 00 05 0E, packed */
#define VC2_USER    448
#define VC2_PRESET  64

struct vc2 {
    uint8_t setup[3];                           /* bank select MSB, LSB, program */
    uint8_t temp[VC2_PATCH];
    uint8_t user[VC2_USER][VC2_PATCH];
    uint8_t preset[VC2_PRESET][VC2_PATCH];
    int msb, lsb;                               /* received, not yet used by a program change */
    int writes, silent;
};

void vc2_init(struct vc2 *u);
/* one MIDI message from the computer; replies through out() */
void vc2_midi(struct vc2 *u, const uint8_t *m, int n, void (*out)(void *user, const uint8_t *m, int n), void *user);
/* whether a patch offset (packed) exists */
int vc2_exists(int offset);
void vc2_set_name(uint8_t *patch, const char *name);
void vc2_get_name(const uint8_t *patch, char *out);    /* 13 bytes, trailing spaces removed */

#endif
