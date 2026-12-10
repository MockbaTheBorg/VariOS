/* MOD-MOOG on the PC: every engine path stays finite and sounding, the new controls change the sound, and the
 * user bank goes to BNK/MOOG/User.bnk and back. Run in build/. */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "patch.h"
#include "../../modcz/engine.c"
#include "bank.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

enum { BLOCKS = 900 };
static float snd[BLOCKS * N];

struct set { int p, v; };

/* a chord on a fresh instrument; returns the RMS */
static double play(int preset, const struct set *s, int ns, int low)
{
    instrument_init();
    lfo_phase = 0.0f; last_cv = 0.0f; bend = 0.0f; dc_in = dc_out = 0.0f;
    va_patch_service();                         /* the Factory bank (build/BNK/MOOG/Factory.bnk) */
    va_patch_load(preset);
    for (int i = 0; i < ns; i++) mx_set(s[i].p, s[i].v);
    apply_dirty();
    static const int chord[4] = { 0, 7, 12, 52 };
    double sum = 0;
    for (int b = 0; b < BLOCKS; b++) {
        for (int k = 0; k < 4; k++) {
            uint8_t on[3] = { 0x90, (uint8_t)(low + chord[k]), 100 }, off[3] = { 0x80, (uint8_t)(low + chord[k]), 0 };
            if (b == 0) instrument_midi(on);
            if (b == 700) instrument_midi(off);
        }
        va_bus_t bus;
        instrument_render(bus);
        for (int i = 0; i < N; i++) {
            float x = bus[i][0] / OUT_SCALE;
            if (!(fabsf(x) <= 1.0f)) { CHECK(!"output out of range"); return 0; }
            snd[b * N + i] = x;
            sum += x * x;
        }
    }
    return sqrt(sum / (BLOCKS * N));
}

static double distance(const float *a)
{
    double d = 0;
    for (int i = 0; i < BLOCKS * N; i++) d += (a[i] - snd[i]) * (a[i] - snd[i]);
    return sqrt(d / (BLOCKS * N));
}

/* each setting alone is audible against `base` */
static void changes(const char *name, const struct set *base, int nb, const struct set *extra, int ne)
{
    static float before[BLOCKS * N];
    struct set s[24];
    for (int i = 0; i < nb; i++) s[i] = base[i];
    for (int i = 0; i < ne; i++) s[nb + i] = extra[i];
    play(0, s, nb, 48);
    memcpy(before, snd, sizeof snd);
    double level = play(0, s, nb + ne, 48), d = distance(before);
    printf("%-28s level %.3f  difference %.4f %s\n", name, level, d, d > 0.002 && level > 0.01 ? "ok" : "FAIL");
    failures += !(d > 0.002 && level > 0.01);
}

#define N_OF(a) (int)(sizeof a / sizeof a[0])

int main(void)
{
    /* every wave on every oscillator, every mode of modulation, extreme notes */
    for (int w = 0; w < 6; w++) {
        struct set s[] = { { P_W1, w }, { P_W2, w }, { P_W3, w }, { P_L2, 100 }, { P_L3, 100 } };
        CHECK(play(0, s, N_OF(s), 0) > 0.005);
        CHECK(play(0, s, N_OF(s), 75) > 0.005);
        struct set m[] = { { P_W1, w }, { P_W3, w }, { P_L3, 100 }, { P_DEPTH, 127 }, { P_OSCMOD, 1 }, { P_FMOD, 1 },
                           { P_MIX, 0 }, { P_SHAPE, 127 }, { P_EMPH, 127 }, { P_SCONT, 127 },
                           { P_SLOT1, S_LFO }, { P_SLOT1 + 1, D_SHP3 }, { P_SLOT1 + 2, 127 },
                           { P_SLOT1 + 3, S_LFO }, { P_SLOT1 + 4, D_PIT3 }, { P_SLOT1 + 5, 127 }, { P_BOARD, 127 } };
        CHECK(play(0, m, N_OF(m), 36) > 0.005);
    }

    struct set base[] = { { P_CUTOFF, 70 }, { P_CONTOUR, 40 }, { P_W2, MW_SQUARE }, { P_L2, 90 } };
    struct set fb[] = { { P_SHAPE, 110 } }, pw[] = { { P_SCONT, 110 } }, board[] = { { P_BOARD, 127 } };
    struct set pwm[] = { { P_SLOT1, S_LFO }, { P_SLOT1 + 1, D_SHP2 }, { P_SLOT1 + 2, 120 } };
    struct set emph[] = { { P_EMPH, 90 } };
    changes("feedback", base, N_OF(base), fb, 1);
    changes("pulse width", base, N_OF(base), pw, 1);
    changes("voice boards", base, N_OF(base), board, 1);
    changes("matrix to pulse width", base, N_OF(base), pwm, 3);
    changes("emphasis", base, N_OF(base), emph, 1);
    instrument_init();
    va_patch_service();
    CHECK(!va_patch_error() && va_patch_slot_used(15));      /* the Factory bank was read: 16 patches */
    for (int p = 0; p < VA_NFACTORY; p++) if (va_patch_slot_used(p)) CHECK(play(p, 0, 0, 48) > 0.005);

    /* the user bank */
    remove("BNK/MOOG/User.bnk");
    mx_params_init();
    va_patch_service();
    mx_set(P_CUTOFF, 33); mx_set(P_BOARD, 99);
    va_patch_store(2);
    va_patch_service();
    mx_params_init();
    va_patch_service();
    uint8_t v[NPARAM];
    va_patch_get(VA_NFACTORY + 2, 0, v);
    CHECK(v[P_CUTOFF] == 33 && v[P_BOARD] == 99);
    for (int a = 0; a < NPARAM; a++) for (int b = a + 1; b < NPARAM; b++) CHECK(mx_params[a].cc != mx_params[b].cc);

    printf(failures ? "FAILED (%d)\n" : "all MOD-MOOG checks passed\n", failures);
    return failures != 0;
}
