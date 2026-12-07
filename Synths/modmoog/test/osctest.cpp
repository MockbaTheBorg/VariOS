/* maug.h against Model V's wave functions, then sample files for test/alias.py. usage: osctest outdir */
#include <math.h>
#include <stdio.h>
typedef float float_4;
namespace simd {
static inline float trunc(float x) { return ::truncf(x); }
static inline float fmod(float a, float b) { return ::fmodf(a, b); }
static inline float ifelse(bool c, float a, float b) { return c ? a : b; }
}
#include "modelv_dsp.h"
static inline float mx_min(float a, float b) { return a < b ? a : b; }
#include "maug.h"

int main(int argc, char **argv)
{
    int failures = 0;
    const char *name[3] = { "tri", "shark", "saw" };
    for (int w = 0; w < 3; w++) {
        double worst = 0;
        for (int i = 0; i < 100000; i++) {
            float p = i / 100000.0f;
            float a = w == 0 ? maug_tri(p) : w == 1 ? maug_shark(p) : maug_saw(p);
            float b = w == 0 ? tri(p) : w == 1 ? shark(p) : saw(p);
            double e = fabs(a - b);
            if (e > worst) worst = e;
        }
        printf("%-6s against Model V: max error %.1e %s\n", name[w], worst, worst < 1e-5 ? "ok" : "FAIL");
        failures += worst >= 1e-5;
    }

    /* 2^16 samples hold an odd number of cycles, so aliases fall between the harmonics */
    enum { N = 65536, SKIP = 8192 };
    static float out[N];
    const int cycles[4] = { 389, 1555, 3111, 6221 };     /* 262, 1047, 2093, 4186 Hz */
    for (int wave = 0; wave <= MW_INVSAW; wave++)
        for (int c = 0; c < 4; c++)
            for (int clean = 0; clean < 2; clean++) {
                struct maug m;
                float ph = 0, inc = cycles[c] / (float)N, pw = wave == MW_WIDE ? 0.29f : wave == MW_NARROW ? 0.17f : 0.48f;
                float naive_ph = 0;
                maug_reset(&m, 0);
                for (int i = -SKIP; i < N; i++) {
                    float y = maug_sample(&m, wave, &ph, inc, pw);
                    naive_ph += inc;
                    if (naive_ph >= 1.0f) naive_ph -= 1.0f;
                    if (!clean)
                        y = wave == MW_TRI ? maug_tri(naive_ph) : wave == MW_SHARK ? maug_shark(naive_ph)
                          : wave == MW_SAW ? maug_saw(naive_ph) : wave == MW_INVSAW ? -maug_saw(naive_ph)
                          : naive_ph < pw ? 1.0f : -1.0f;
                    if (i >= 0) out[i] = y;
                }
                char path[256];
                snprintf(path, sizeof path, "%s/w%d-%d-%d.raw", argv[1], wave, cycles[c], clean);
                FILE *f = fopen(path, "wb");
                fwrite(out, sizeof *out, N, f);
                fclose(f);
            }

    /* moving pulse width, high notes: stays bounded */
    float peak = 0;
    for (int note = 0; note < 4; note++) {
        struct maug m;
        float ph = 0, inc = 0.011f * (1 << (2 * note));
        if (inc > 0.35f) inc = 0.35f;
        maug_reset(&m, 0);
        for (int i = 0; i < 200000; i++) {
            float pw = 0.5f + 0.48f * sinf(i * 0.0007f * (1 + note * note));
            float y = maug_sample(&m, MW_SQUARE, &ph, inc, pw);
            if (!(fabsf(y) < 1e6f)) { peak = 1e9f; break; }
            if (fabsf(y) > peak) peak = fabsf(y);
        }
    }
    printf("PWM sweep: peak %.2f %s\n", peak, peak < 3.0f ? "ok" : "FAIL");
    failures += peak >= 3.0f;
    return failures != 0;
}
