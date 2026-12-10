/* Writes Mod-DX7's factory voices (test/factory.c) as a 32-voice SysEx dump, the rest of the 32 INIT VOICE:
 *   mksyx OUT.syx */
#include <stdio.h>
#include <stdint.h>
#include "varios.h"
#include "moddx7.h"

uint32_t va_midi_queue __attribute__((weak)), va_midi_consume __attribute__((weak)), va_midi_ext __attribute__((weak));
volatile uint32_t va_service_wake __attribute__((weak));
struct va_tx va_tx_midi __attribute__((weak)), va_tx_status __attribute__((weak));

int main(int argc, char **argv)
{
    static uint8_t dump[6 + DX_BANK * DX_PACKED + 2] = { 0xF0, 0x43, 0x00, 0x09, 0x20, 0x00 };
    uint8_t v[DX_SIZE];
    char name[16];
    if (argc != 2) { fprintf(stderr, "usage: mksyx OUT.syx\n"); return 2; }
    int sum = 0;
    for (int i = 0; i < DX_BANK; i++) {
        if (i < VA_FACTORY_VOICES) dy_factory_voice(i, name, v);
        else dy_voice_init(v);
        dy_voice_pack(dump + 6 + i * DX_PACKED, v);
    }
    for (int i = 0; i < DX_BANK * DX_PACKED; i++) sum += dump[6 + i];
    dump[6 + DX_BANK * DX_PACKED] = (uint8_t)(-sum & 127);
    dump[sizeof dump - 1] = 0xF7;
    FILE *f = fopen(argv[1], "wb");
    if (!f || fwrite(dump, 1, sizeof dump, f) != sizeof dump || fclose(f)) { perror(argv[1]); return 1; }
    return 0;
}
