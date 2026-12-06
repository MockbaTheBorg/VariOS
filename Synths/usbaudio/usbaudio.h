/* USBAudio on the bare framework: the unit as a USB sound card (bare/uac.c), the PC's stream through the standard
 * effects block. No voices, no patches. See README.md. */
#ifndef USBAUDIO_H
#define USBAUDIO_H

#include <stdint.h>
#define VA_FX_NAMES                     /* P_RVTYPE ... P_MFBAL */
#include "fxstd.h"

enum {
    P_LEVEL, P_BYPASS,
    P_FX,                               /* the standard effects block (sdk/fxstd.h) */
    NPARAM = P_FX + VA_FXP_COUNT
};
#define NPAGES (3 + VA_FX_NPAGES)

#define UA_EQ_TYPE 1                    /* multi-effect 1: parametric equaliser; controls 1-3 = low, mid, high gain */

extern volatile uint8_t ua_value[NPARAM];
extern volatile uint32_t ua_cpu;        /* render load, percent of one block (peak of the last half second) */

void ua_panel_init(void);

#endif
