/* PC harness: loads a patch and renders MIDI events to a WAV.
 *   VA_ROOT=<card folder> render <patch slot> <out.wav> <blocks> [key=value ...] < events
 * events: <block> <status hex> <data1> <data2>
 * */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "modphys.h"
#include "patch.h"
#include "keys.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: render patch out.wav blocks\n"); return 2; }
    long blocks = atol(argv[3]);
    instrument_init();
    va_patch_service();                         /* the bank of VA_ROOT, if any */
    va_patch_load(atoi(argv[1]));
    printf("patch %d \"%s\"\n", va_patch_slot, mp_name);
    va_bus_t bus;
    instrument_render(bus);                     /* takes the panic of the load */
    for (int i = 4; i < argc; i++) {
        char *eq = strchr(argv[i], '=');
        if (!eq) continue;
        *eq = 0;
        int p = 0;
        while (p < NPARAM && strcmp(mp_keys[p], argv[i])) p++;
        if (p == NPARAM) { printf("no key %s\n", argv[i]); return 2; }
        mp_set(p, atoi(eq + 1) + mp_offset(p));
    }
    FILE *f = fopen(argv[2], "wb");
    uint32_t data = (uint32_t)blocks * 32 * 4;
    uint32_t hdr[11] = { 0x46464952, 36 + data, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 44100 * 4, 0x00100004,
                         0x61746164, data };
    fwrite(hdr, 4, 11, f);
    long at = -1;
    unsigned st = 0, d1 = 0, d2 = 0;
    double peak = 0;
    int bad = 0, most = 0;
    if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
    for (long b = 0; b < blocks; b++) {
        while (at >= 0 && at <= b) {
            uint8_t m[4] = { (uint8_t)st, (uint8_t)d1, (uint8_t)d2, 0 };
            instrument_midi(m);
            if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
        }
        instrument_render(bus);
        if (mp_active > most) most = mp_active;
        for (int i = 0; i < 32; i++) {
            double l = bus[i][0] / 1073741824.0, r = bus[i][1] / 1073741824.0;   /* 1.0 = the clipper's ceiling */
            if (!isfinite(l) || !isfinite(r)) bad++, l = r = 0;
            if (fabs(l) > peak) peak = fabs(l);
            if (fabs(r) > peak) peak = fabs(r);
            short s[2] = { (short)lrint(l * 32767), (short)lrint(r * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f nonfinite %d most %d end %d\n", peak, bad, most, mp_active);
    return bad != 0;
}
