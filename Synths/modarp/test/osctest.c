/* odyosc.h on the PC: sample files for test/alias.py (band-limited against naive waves), and bounded output
 * under fast pulse-width and sync sweeps. usage: osctest outdir */
#include <math.h>
#include <stdio.h>
#include "odyosc.h"

enum { N = 65536, SKIP = 8192 };
static float out[N];

static void save(const char *dir, const char *name, int cycles, int clean)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s-%d-%d.raw", dir, name, cycles, clean);
    FILE *f = fopen(path, "wb");
    fwrite(out, sizeof *out, N, f);
    fclose(f);
}

static float naive_saw(float p) { return 2.0f * p - 1.0f; }
static float naive_pls(float p, float pw) { return p < pw ? 1.0f : -1.0f; }

int main(int argc, char **argv)
{
    int failures = 0;
    /* 2^16 samples hold an odd number of cycles, so aliases fall between the harmonics */
    const int cycles[4] = { 389, 1555, 3111, 6221 };     /* 262, 1047, 2093, 4186 Hz */
    const float widths[3] = { 0.5f, 0.2f, 0.05f };
    for (int c = 0; c < 4; c++)
        for (int wave = 0; wave < 4; wave++)            /* saw, pulse 50 %, 20 %, 5 % */
            for (int clean = 0; clean < 2; clean++) {
                struct ovco o;
                float inc = cycles[c] / (float)N, pw = wave ? widths[wave - 1] : 0.5f, np = 0.0f;
                ovco_reset(&o, 0.0f);
                for (int i = -SKIP; i < N; i++) {
                    float s, p;
                    ovco_advance(&o, inc, 0.0f, inc, pw, 1, 1);
                    ovco_out(&o, &s, &p);
                    np += inc;
                    if (np >= 1.0f) np -= 1.0f;
                    float y = clean ? (wave ? p : s) : wave ? naive_pls(np, pw) : naive_saw(np);
                    if (i >= 0) out[i] = y;
                }
                static const char *const name[4] = { "saw", "pls50", "pls20", "pls05" };
                save(argv[1], name[wave], cycles[c], clean);
            }

    /* sync: VCO 2 at 2.37 times VCO 1, restarted by it; the result repeats with VCO 1 */
    for (int c = 0; c < 3; c++)
        for (int wave = 0; wave < 2; wave++)
            for (int clean = 0; clean < 2; clean++) {
                struct ovco m, s;
                float inc1 = cycles[c] / (float)N, inc2 = inc1 * 2.37f, n1 = 0.0f, n2 = 0.0f;
                ovco_reset(&m, 0.0f);
                ovco_reset(&s, 0.0f);
                for (int i = -SKIP; i < N; i++) {
                    float w = ovco_advance(&m, inc1, 0.0f, inc1, 0.5f, 0, 0);
                    if (w >= 0.0f) {
                        ovco_advance(&s, inc2 * (1.0f - w), w, inc2, 0.3f, 1, 1);
                        ovco_sync(&s, w, 1, 1);
                        ovco_advance(&s, inc2 * w, 0.0f, inc2, 0.3f, 1, 1);
                    } else {
                        ovco_advance(&s, inc2, 0.0f, inc2, 0.3f, 1, 1);
                    }
                    float a, b, sw, sp;
                    ovco_out(&m, &a, &b);
                    ovco_out(&s, &sw, &sp);
                    n1 += inc1; n2 += inc2;
                    if (n1 >= 1.0f) { n1 -= 1.0f; n2 = n1 * 2.37f; }
                    if (n2 >= 1.0f) n2 -= 1.0f;
                    float y = clean ? (wave ? sp : sw) : wave ? naive_pls(n2, 0.3f) : naive_saw(n2);
                    if (i >= 0) out[i] = y;
                }
                save(argv[1], wave ? "syncpls" : "syncsaw", cycles[c], clean);
            }

    /* ring modulator: product of the two pulses. Free-running pairs repeat every 311 cycles; with sync (VCO 2 at
     * 2.37 times VCO 1) the product repeats with VCO 1 */
    static const struct { const char *name; int c1, c2, sync, base; float pw1, pw2; } rings[] = {
        { "ring",     1555,  2488, 0,  311, 0.5f, 0.5f },       /* 1047 and 1675 Hz */
        { "ringpw",   1555,  2488, 0,  311, 0.2f, 0.35f },
        { "ringhi",   6220,  9952, 0,  311, 0.5f, 0.3f },       /* 4186 and 6698 Hz */
        { "ringsync", 1555,     0, 1, 1555, 0.5f, 0.3f },
    };
    for (int r = 0; r < 4; r++)
        for (int clean = 0; clean < 2; clean++) {
            struct ovco a, b;
            float i1 = rings[r].c1 / (float)N, i2 = rings[r].sync ? i1 * 2.37f : rings[r].c2 / (float)N;
            float pw1 = rings[r].pw1, pw2 = rings[r].pw2, n1 = 0.0f, n2 = 0.0f;
            ovco_reset(&a, 0.0f);
            ovco_reset(&b, 0.0f);
            for (int i = -SKIP; i < N; i++) {
                float s, p1, p2;
                float w = ovco_advance(&a, i1, 0.0f, i1, pw1, 0, 1);
                if (rings[r].sync && w >= 0.0f) {
                    ovco_advance(&b, i2 * (1.0f - w), w, i2, pw2, 0, 1);
                    ovco_sync(&b, w, 0, 1);
                    ovco_advance(&b, i2 * w, 0.0f, i2, pw2, 0, 1);
                } else {
                    ovco_advance(&b, i2, 0.0f, i2, pw2, 0, 1);
                }
                float rm = ovco_ring(&a, &b);
                ovco_out(&a, &s, &p1);
                ovco_out(&b, &s, &p2);
                n1 += i1; n2 += i2;
                if (n1 >= 1.0f) { n1 -= 1.0f; if (rings[r].sync) n2 = n1 * 2.37f; }
                if (n2 >= 1.0f) n2 -= 1.0f;
                float y = clean ? rm : -naive_pls(n1, pw1) * naive_pls(n2, pw2);
                if (i >= 0) out[i] = y;
            }
            save(argv[1], rings[r].name, rings[r].base, clean);
        }

    /* fast PWM and a swept sync ratio at high notes stay bounded */
    float peak = 0.0f;
    for (int note = 0; note < 4; note++) {
        struct ovco m, s;
        float inc = 0.011f * (float)(1 << (2 * note));
        if (inc > 0.35f) inc = 0.35f;
        ovco_reset(&m, 0.0f);
        ovco_reset(&s, 0.0f);
        for (int i = 0; i < 200000; i++) {
            float pw = 0.5f + 0.48f * sinf(i * 0.0007f * (1 + note * note));
            float inc2 = fminf(inc * (1.0f + 3.0f * (0.5f + 0.5f * sinf(i * 0.0003f))), 0.35f);
            float w = ovco_advance(&m, inc, 0.0f, inc, pw, 1, 1);
            if (w >= 0.0f) {
                ovco_advance(&s, inc2 * (1.0f - w), w, inc2, pw, 1, 1);
                ovco_sync(&s, w, 1, 1);
                ovco_advance(&s, inc2 * w, 0.0f, inc2, pw, 1, 1);
            } else {
                ovco_advance(&s, inc2, 0.0f, inc2, pw, 1, 1);
            }
            float y[5];
            y[4] = ovco_ring(&m, &s);
            ovco_out(&m, &y[0], &y[1]);
            ovco_out(&s, &y[2], &y[3]);
            for (int k = 0; k < 5; k++) {
                if (!(fabsf(y[k]) < 1e6f)) { peak = 1e9f; break; }
                if (fabsf(y[k]) > peak) peak = fabsf(y[k]);
            }
        }
    }
    printf("PWM and sync sweep: peak %.2f %s\n", peak, peak < 3.0f ? "ok" : "FAIL");
    failures += peak >= 3.0f;
    return failures != 0;
}
