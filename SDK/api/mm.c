/* Modulation matrix, integer side (mm.h). Integer code only: runs in panel tasks. */
#include "mm.h"

const char *const va_mm_src_names[MM_NSRC] = {
    "Off", "EnvA", "EnvB", "EnvC", "FEnv", "LEnv", "LFO", "Vel", "Wheel", "After", "Expr", "Key",
};

/* envelope time of knob v, ms: 15 s * u / (1 + 6 (1 - u)), as mm_dsp.h computes it */
static const uint16_t env_ms[128] = {
    0, 17, 34, 52, 69, 87, 106, 124, 143, 162, 181, 200, 220, 240, 261, 282,
    303, 324, 346, 368, 390, 413, 436, 459, 483, 507, 532, 557, 583, 608, 635, 661,
    689, 716, 745, 773, 802, 832, 862, 893, 924, 956, 989, 1022, 1056, 1090, 1126, 1161,
    1198, 1235, 1273, 1312, 1352, 1392, 1434, 1476, 1519, 1563, 1608, 1654, 1701, 1750, 1799, 1849,
    1901, 1954, 2008, 2064, 2121, 2179, 2239, 2300, 2363, 2428, 2494, 2563, 2633, 2705, 2779, 2855,
    2934, 3015, 3098, 3184, 3273, 3364, 3458, 3556, 3657, 3761, 3868, 3980, 4095, 4215, 4338, 4467,
    4601, 4739, 4884, 5034, 5190, 5353, 5523, 5701, 5887, 6081, 6285, 6498, 6722, 6957, 7205, 7466,
    7742, 8033, 8341, 8668, 9016, 9385, 9779, 10200, 10651, 11135, 11656, 12219, 12828, 13489, 14211, 15000
};

void va_mm_format(int offset, int value, char *out)
{
    char *p = out;
    if (offset >= MM_SLOT) {                            /* amount: -64 .. +63 */
        int x = value - 64;
        if (x) *p++ = x < 0 ? '-' : '+';
        p = va_dec(p, (uint32_t)(x < 0 ? -x : x));
    } else if (offset % 3 == 2) {                       /* sustain */
        p = va_dec(p, (uint32_t)value);
    } else {
        uint32_t ms = env_ms[value];
        if (ms < 1000) {
            p = va_dec(p, ms);
            *p++ = 'm';
        } else if (ms < 10000) {
            p = va_dec(p, ms / 1000u);
            *p++ = '.';
            *p++ = (char)('0' + ms / 100u % 10u);
            *p++ = 's';
        } else {
            p = va_dec(p, ms / 1000u);
            *p++ = 's';
        }
    }
    *p = 0;
}
