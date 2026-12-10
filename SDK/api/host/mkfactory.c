/* Writes an instrument's built-in factory patches into its Factory bank file (patch.h): runs the instrument on the PC
 * for a few service rounds (it reads what its factory patches need, e.g. the names of a card bank), then exports.
 *   VA_ROOT=<folder> mkfactory        -> <folder>/BNK/<KEY>/Factory.bnk */
#include <stdio.h>
#include <stdint.h>
#include "varios.h"
#include "patch.h"

uint32_t va_midi_queue __attribute__((weak)), va_midi_consume __attribute__((weak)), va_midi_ext __attribute__((weak));
volatile uint32_t va_service_wake __attribute__((weak));
struct va_tx va_tx_midi __attribute__((weak)), va_tx_status __attribute__((weak));
extern uint32_t now_ms;
void va_service(void);

int main(void)
{
    instrument_init();
    for (int i = 0; i < 8; i++) {           /* Mod-Phys waits 4 s before it reads its files */
        now_ms += 1000;
        va_service();
    }
    if (va_patch_export_factory(0)) {
        fprintf(stderr, "mkfactory: no factory patches, or the file could not be written\n");
        return 1;
    }
    return 0;
}
