/* Offline renderer: runs an instrument on the PC and writes a 16-bit stereo WAV.
 * usage: [VA_ROOT=<card folder>] render out.wav blocks, events  <block> <status> <d1> <d2>  per line on stdin.
 * Bus values are scaled by 1/2^31 (assumed full scale) for the WAV; peak level is printed. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "varios.h"
uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;
void va_service(void) __attribute__((weak));

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: render out.wav blocks < events\n"); return 1; }
    long nblocks = atol(argv[2]);
    FILE *f = fopen(argv[1], "wb");
    long nframes = nblocks * VA_BLOCK_FRAMES;
    uint32_t data = nframes * 4;
    uint32_t hdr[11] = { 0x46464952, 36 + data, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 44100 * 4, 0x00100004, 0x61746164, data };
    fwrite(hdr, 4, 11, f);
    instrument_init();
    if (va_service) va_service();           /* the banks of VA_ROOT (patch.h): the factory patches */
    long ev_block = -1; unsigned st = 0, d1 = 0, d2 = 0;
    double peak = 0, sum2 = 0; int bad = 0;
    if (scanf("%ld %x %u %u", &ev_block, &st, &d1, &d2) != 4) ev_block = -1;
    for (long b = 0; b < nblocks; b++) {
        while (ev_block == b) {
            uint8_t m[4] = { st, d1, d2, 0 };
            instrument_midi(m);
            if (scanf("%ld %x %u %u", &ev_block, &st, &d1, &d2) != 4) ev_block = -1;
        }
        va_bus_t bus = { { 0 } };
        instrument_render(bus);
        for (int i = 0; i < VA_BLOCK_FRAMES; i++) {
            double l = bus[i][0] / 2147483648.0, r = bus[i][1] / 2147483648.0;
            if (!isfinite(l) || !isfinite(r)) bad++;
            if (fabs(l) > peak) peak = fabs(l);
            sum2 += l * l;
            short s[2] = { (short)lrint(l * 32767), (short)lrint(r * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f (%.1f dBFS of 2^31), rms %.1f dBFS, non-finite %d\n", peak, 20 * log10(peak + 1e-12),
           10 * log10(sum2 / nframes + 1e-24), bad);
    return bad != 0;
}
