/* Roland's mixer words of the base program (VariOS-8 1.20; Roland-derived, private like fxlib/roland/): the levels and
 * sends of the multi-effect, chorus and reverb, and the chorus output switch. A level 0..127 becomes a 16-bit
 * coefficient through Roland's table (sub_8C02BE40, table 0x8C1F3874), written with host command 0x35 as
 * sub_8C029490(word, coefficient, shift) does. Writers: sub_8C029EE0 (multi-effect level), sub_8C029FA0 / 29FD0
 * (multi-effect to chorus / reverb), 29FE0 (chorus to reverb), 29FF0 (chorus level), 2A010 (reverb level),
 * 2A090 (chorus switch). Integer code. */
#include "fxlib.h"

static const uint16_t level_coef[128] = {
        0,   179,   359,   540,   723,   906,  1090,  1276,  1462,  1649,  1838,  2027,  2217,  2409,  2601,  2795,
     2990,  3185,  3382,  3580,  3779,  3979,  4180,  4382,  4586,  4790,  4996,  5202,  5410,  5619,  5829,  6040,
     6253,  6466,  6681,  6897,  7114,  7332,  7552,  7772,  7994,  8217,  8442,  8667,  8894,  9122,  9351,  9582,
     9813, 10046, 10281, 10516, 10753, 10991, 11231, 11472, 11714, 11957, 12202, 12448, 12696, 12944, 13195, 13446,
    13699, 13953, 14209, 14466, 14725, 14985, 15246, 15509, 15773, 16039, 16306, 16574, 16844, 17116, 17389, 17663,
    17939, 18217, 18496, 18776, 19059, 19342, 19627, 19914, 20202, 20492, 20784, 21077, 21372, 21668, 21966, 22265,
    22567, 22869, 23174, 23480, 23788, 24097, 24409, 24722, 25036, 25352, 25671, 25990, 26312, 26635, 26960, 27287,
    27616, 27946, 28279, 28613, 28949, 29287, 29626, 29968, 30311, 30656, 31003, 31352, 31703, 32056, 32411, 32767
};

/* sub_8C029490: the coefficient's high byte and its low byte >> 1, each with the shift, in two 10-bit fields */
static void coef(int address, unsigned c, unsigned shift)
{
    fxl_send(0x35, address, (shift << 8 | c >> 8) | (shift << 8 | (c & 0xFFu) >> 1) << 10);
}

void fxl_level(int which, int level)
{
    const unsigned c = level_coef[level < 0 ? 0 : level > 127 ? 127 : level];
    switch (which) {
    case FXL_MIX_MFX:           /* sub_8C029EE0 in output mode 2 (byte 0x8C33BF48), the mode the base program is in */
        coef(0x0BE, 0x4000, 1);
        coef(0x0C6, 0x4000, 1);
        coef(0x0E9, c, 0);
        coef(0x0EB, c, 0);
        break;
    case FXL_MIX_MFX_TO_CHORUS: coef(0x0F7, c, 0); break;
    case FXL_MIX_MFX_TO_REVERB: coef(0x115, c, 0); break;
    case FXL_MIX_CHORUS_TO_REVERB: coef(0x118, c, 0); break;
    case FXL_MIX_CHORUS: coef(0x146, c, 0); coef(0x148, c, 0); break;
    case FXL_MIX_REVERB: coef(0x14C, c, 0); coef(0x14A, c, 0); break;
    }
}

void fxl_chorus_switch(int on) { fxl_low10(0x0EF, on ? 0x001u : 0x0FFu); }   /* sub_8C02A090: +-1/128, shift 0 */
