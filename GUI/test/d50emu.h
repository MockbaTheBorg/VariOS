/* A D-50 as the VC-1 card shows it over MIDI (VC-1 manual, MIDI implementation): the edit area (temporary
 * area), 14 banks of 64 patches of which the selected one is the work area, RQ1 / DT1 (model 14H), bank select
 * (MSB 87, LSB 0-13) and program change. For testing the PC program without the unit. */
#ifndef D50EMU_H
#define D50EMU_H

#include <stdint.h>

#define D50_PATCH   448             /* 00-03-40 */
#define D50_BANKS   14
#define D50_SLOTS   64
#define D50_WORK    (2 << 14)       /* 02-00-00 */

struct d50 {
    int device;                     /* basic channel - 1 */
    uint8_t edit[D50_PATCH];
    uint8_t bank[D50_BANKS][D50_SLOTS][D50_PATCH];
    int current, lsb;               /* bank shown in the work area; LSB waiting for a program change */
    int silent;                     /* 1: answers nothing (the unit switched off) */
    int requests, writes;           /* counters for tests */
};

void d50_init(struct d50 *d);
/* one whole message from the PC: SysEx, control change or program change. Replies go to out(). */
void d50_midi(struct d50 *d, const uint8_t *m, int n, void (*out)(void *user, const uint8_t *m, int n), void *user);
/* names in the D-50 character set */
void d50_set_name(uint8_t *p, int len, const char *name);
void d50_get_name(const uint8_t *p, int len, char *out);

#endif
