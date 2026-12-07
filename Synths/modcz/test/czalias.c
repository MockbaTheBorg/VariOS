/* cz.h on the PC: each wave at full shape, uncapped and limited by cz_shape_max(), for test/czalias.py.
 * usage: czalias outdir */
#include <stdio.h>
#include "cz.h"

enum { N = 65536 };
static float out[N];

int main(int argc, char **argv)
{
    /* 2^16 samples hold an odd number of cycles, so aliases fall between the harmonics */
    const int cycles[6] = { 195, 389, 777, 1555, 3111, 6221 };     /* 131 .. 4186 Hz */
    for (int wave = 0; wave < 8; wave++)
        for (int c = 0; c < 6; c++)
            for (int capped = 0; capped < 2; capped++) {
                float inc = cycles[c] / (float)N;
                float s = capped ? cz_shape_max(wave, inc) : 0.99f;
                float r1 = 1.0f / (1.0f - s), k1 = s * r1, k2 = s / (1.0f + s);
                double ph = 0.1234567;          /* not 0: Square is 0 at exactly 0.5 */
                for (int i = 0; i < N; i++) {
                    out[i] = cz_wave(wave, (float)ph, s, r1, k1, k2);
                    ph += inc;
                    if (ph >= 1.0) ph -= 1.0;
                }
                char path[256];
                snprintf(path, sizeof path, "%s/w%d-%d-%d.raw", argv[1], wave, cycles[c], capped);
                FILE *f = fopen(path, "wb");
                fwrite(out, sizeof *out, N, f);
                fclose(f);
                if (capped) printf("%s%.2f", c ? " " : "", s);
            }
    return 0;
}
