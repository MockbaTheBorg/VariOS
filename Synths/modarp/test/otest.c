/* MOD-ARP on the PC: every engine path stays finite and sounding, each control changes the sound, the three
 * filter revisions differ, duophonic and sync behave, the panel table is consistent, and the user bank goes
 * to BNK/ARP/User.bnk and back. Run in build/. */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "patch.h"
#include "../engine.c"
#include "bank.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

enum { BLOCKS = 900 };
static float snd[BLOCKS * N];

struct set { int p, v; };

static void midi3(int a, int b, int c) { uint8_t m[3] = { (uint8_t)a, (uint8_t)b, (uint8_t)c }; instrument_midi(m); }

/* notes on a fresh instrument (all at block 0, off at block 700); returns the RMS */
static double play_notes(int preset, const struct set *s, int ns, const int *notes, int nn)
{
    instrument_init();
    va_patch_service();                         /* the Factory bank (build/BNK/ARP/Factory.bnk) */
    va_patch_load(preset);
    for (int i = 0; i < ns; i++) mo_set(s[i].p, s[i].v);
    apply_dirty();
    double sum = 0;
    for (int b = 0; b < BLOCKS; b++) {
        for (int k = 0; k < nn; k++) {
            if (b == 0) midi3(0x90, notes[k], 100);
            if (b == 700) midi3(0x80, notes[k], 0);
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

static double play(int preset, const struct set *s, int ns, int low)
{
    const int chord[4] = { low, low + 7, low + 12, low + 16 };
    return play_notes(preset, s, ns, chord, 4);
}

static double distance(const float *a)
{
    double d = 0;
    for (int i = 0; i < BLOCKS * N; i++) d += (a[i] - snd[i]) * (a[i] - snd[i]);
    return sqrt(d / (BLOCKS * N));
}

/* the extra settings change the sound of `base` audibly */
static void changes(const char *name, const struct set *base, int nb, const struct set *extra, int ne)
{
    static float before[BLOCKS * N];
    struct set s[32];
    for (int i = 0; i < nb; i++) s[i] = base[i];
    for (int i = 0; i < ne; i++) s[nb + i] = extra[i];
    play(0, s, nb, 48);
    memcpy(before, snd, sizeof snd);
    double level = play(0, s, nb + ne, 48), d = distance(before);
    int ok = d > 0.002 && level > 0.005;
    printf("%-26s level %.3f  difference %.4f %s\n", name, level, d, ok ? "ok" : "FAIL");
    failures += !ok;
}

/* zero crossings per second of the output (rising), from block 50 to 650 */
static double crossings(void)
{
    int n = 0;
    for (int i = 50 * N + 1; i < 650 * N; i++) n += snd[i - 1] < 0.0f && snd[i] >= 0.0f;
    return n / (600.0 * N / FS);
}

#define N_OF(a) (int)(sizeof a / sizeof a[0])

int main(void)
{
    /* every switch of every section on, with its slider up, on each filter and in each voice mode */
    static const int sw[] = { P_FM1S1, P_FM1S2, P_PWM1S, P_LF1, P_FM2S1, P_FM2S2, P_PWM2S, P_SYNC, P_MXAS, P_MX1S,
                              P_MX2S, P_SH1S, P_SH2S, P_SHTRIG, P_VF1S, P_VF2S, P_VF3S, P_VCAS, P_ARTRIG, P_ADTRIG,
                              P_GATE, P_NTYPE };
    for (int rev = 0; rev < 3; rev++)
        for (int mode = 0; mode < 4; mode++)
            for (int on = 0; on < 2; on++) {
                struct set s[64];
                int n = 0;
                static const int sl[] = { P_FM1A1, P_FM1A2, P_PWM1, P_FM2A1, P_FM2A2, P_PWM2, P_MXA, P_MX2, P_SH1,
                                          P_SH2, P_VF1, P_VF2, P_VF3, P_HPF, P_RES };
                for (int i = 0; i < N_OF(sw); i++) s[n++] = (struct set){ sw[i], on };
                for (int i = 0; i < N_OF(sl); i++) s[n++] = (struct set){ sl[i], 60 };
                s[n++] = (struct set){ P_REV, rev };
                s[n++] = (struct set){ P_VMODE, mode };
                s[n++] = (struct set){ P_LAG, 40 };
                CHECK(play(0, s, n, 36) > 0.002);
                CHECK(play(0, s, n, 84) > 0.002);
            }
    instrument_init();
    va_patch_service();
    CHECK(!va_patch_error() && va_patch_slot_used(15));      /* the Factory bank was read: 16 patches */
    for (int p = 0; p < VA_NFACTORY; p++) if (va_patch_slot_used(p)) CHECK(play(p, 0, 0, 48) > 0.005);

    /* each control alone is heard */
    struct set base[] = { { P_CUT, 70 }, { P_VF3, 30 }, { P_MX2, 90 }, { P_C2, COARSE_MID + 7 } };
#define CH(name, ...) do { struct set x[] = { __VA_ARGS__ }; changes(name, base, N_OF(base), x, N_OF(x)); } while (0)
    CH("VCO 1 coarse", { P_C1, COARSE_MID + 5 });
    CH("VCO 1 fine", { P_F1, 100 });
    CH("VCO 1 pulse width", { P_MX1S, 1 }, { P_PW1, 100 });
    CH("VCO 1 FM LFO", { P_FM1A1, 100 });
    CH("VCO 1 FM ADSR", { P_FM1A2, 30 }, { P_FM1S2, 1 });
    CH("VCO 1 PWM", { P_MX1S, 1 }, { P_PWM1, 120 });
    CH("VCO 1 LF mode", { P_LF1, 1 });
    CH("VCO 2 FM S/H mixer", { P_FM2A1, 60 }, { P_FM2S1, 1 }, { P_SH1, 127 });
    CH("VCO 2 sync", { P_SYNC, 1 });
    CH("ring modulator", { P_MXA, 120 }, { P_MXAS, 1 });
    CH("noise", { P_MXA, 120 });
    CH("pink noise", { P_MXA, 120 }, { P_NTYPE, 1 });
    CH("S/H to VCF", { P_SH2, 127 }, { P_VF2, 100 });
    CH("S/H keyboard trigger", { P_SH2, 127 }, { P_VF2, 100 }, { P_SHTRIG, 1 });
    CH("S/H lag", { P_SH2, 127 }, { P_VF2, 100 }, { P_LFO, 100 }, { P_LAG, 90 });
    CH("VCF keyboard", { P_VF1, 127 });
    CH("VCF S/H mixer (audio)", { P_VF1, 80 }, { P_VF1S, 1 }, { P_SH1, 127 });
    CH("VCF resonance", { P_RES, 100 });
    CH("HPF", { P_HPF, 80 });
    CH("VCA gain", { P_GAIN, 40 });
    CH("VCA from AR", { P_VCAS, 0 }, { P_ARR, 100 });
    CH("ADSR release", { P_R, 110 });
    CH("LFO repeat", { P_ADTRIG, 1 }, { P_D, 20 }, { P_S, 0 });
    CH("transpose", { P_TRANS, 2 });
    CH("portamento (mono)", { P_VMODE, VM_MONO }, { P_PORT, 90 });
    CH("velocity to VCF", { P_VELF, 127 });
    CH("filter rev 1", { P_REV, REV_1 }, { P_RES, 90 });
    CH("filter rev 2", { P_REV, REV_2 }, { P_RES, 90 });

    /* the three filters differ from each other at the same settings */
    {
        static float r[3][BLOCKS * N];
        for (int rev = 0; rev < 3; rev++) {
            struct set s[] = { { P_CUT, 60 }, { P_RES, 100 }, { P_REV, rev }, { P_MX1S, 1 } };
            play(0, s, N_OF(s), 48);
            memcpy(r[rev], snd, sizeof snd);
        }
        for (int a = 0; a < 3; a++) {
            memcpy(snd, r[(a + 1) % 3], sizeof snd);
            double d = distance(r[a]);
            printf("rev %d against rev %d: difference %.4f %s\n", a + 1, (a + 1) % 3 + 1, d, d > 0.002 ? "ok" : "FAIL");
            failures += !(d > 0.002);
        }
    }

    /* self-oscillation: resonance full, no oscillators, a held key: a tone near the cutoff */
    for (int rev = 0; rev < 3; rev++) {
        struct set s[] = { { P_MX1, 0 }, { P_RES, 127 }, { P_REV, rev }, { P_CUT, 64 }, { P_S, 127 } };
        const int key[1] = { 60 };
        double level = play_notes(0, s, N_OF(s), key, 1), hz = crossings();
        double want = exp2(4.0 + 10.0 * 64 / 127);
        int ok = level > 0.005 && hz > want * 0.5 && hz < want * 2.0;
        printf("rev %d self-oscillation: %.0f Hz (cutoff %.0f Hz), level %.3f %s\n", rev + 1, hz, want, level, ok ? "ok" : "FAIL");
        failures += !ok;
    }

    /* Duo: VCO 1 the lowest key, VCO 2 the highest. VCO 1 alone sounding, two keys: the low one's pitch */
    {
        struct set s[] = { { P_VMODE, VM_DUO }, { P_MX1S, 1 }, { P_CUT, 127 } };
        const int two[2] = { 69, 81 };
        play_notes(0, s, N_OF(s), two, 2);
        double hz1 = crossings();
        struct set t[] = { { P_VMODE, VM_DUO }, { P_MX1, 0 }, { P_MX2, 110 }, { P_MX2S, 1 }, { P_CUT, 127 } };
        play_notes(0, t, N_OF(t), two, 2);
        double hz2 = crossings();
        int ok = fabs(hz1 - 440) < 10 && fabs(hz2 - 880) < 20;
        printf("duo: VCO 1 %.0f Hz (440), VCO 2 %.0f Hz (880) %s\n", hz1, hz2, ok ? "ok" : "FAIL");
        failures += !ok;
    }

    /* sync: VCO 2 tuned up a fifth keeps VCO 1's period */
    {
        struct set s[] = { { P_MX1, 0 }, { P_MX2, 110 }, { P_MX2S, 1 }, { P_PW2, 60 }, { P_C2, COARSE_MID + 7 },
                           { P_SYNC, 1 }, { P_CUT, 127 } };
        const int key[1] = { 57 };
        play_notes(0, s, N_OF(s), key, 1);
        /* autocorrelation peak at VCO 1's period (220 Hz) */
        int lag = (int)(FS / 220.0 + 0.5);
        double ac = 0, e = 0;
        for (int i = 100 * N; i < 600 * N; i++) { ac += snd[i] * snd[i + lag]; e += snd[i] * snd[i]; }
        printf("sync: correlation at VCO 1's period %.3f %s\n", ac / e, ac / e > 0.9 ? "ok" : "FAIL");
        failures += !(ac / e > 0.9);
    }

    /* the matrix: every source and destination changes the sound */
    {
        static const struct set base[] = { { P_CUT, 45 }, { P_RES, 40 }, { P_MX1, 90 }, { P_MX2, 60 }, { P_MX1S, 1 },
                                           { P_MX2S, 1 }, { P_PW1, 30 }, { P_PW2, 30 } };
        static const char *const dst[NDST] = { "PW1", "PW2", "Pit1", "Pit2", "Lvl1", "Lvl2", "Noise", "Cut", "Reso", "HPF" };
        for (int d = 0; d < NDST; d++) {
            struct set x[] = { { P_MM + MM_SLOT, MM_S_LFO }, { P_MM + MM_SLOT + 1, d }, { P_MM + MM_SLOT + 2, 127 } };
            char name[32];
            snprintf(name, sizeof name, "matrix LFO to %s", dst[d]);
            changes(name, base, N_OF(base), x, 3);
        }
        for (int src = MM_S_ENVA; src < MM_NSRC; src++) {
            if (src == MM_S_WHEEL || src == MM_S_AFTER || src == MM_S_EXPR) continue;     /* controllers: below */
            struct set x[] = { { P_MM + MM_SLOT, src }, { P_MM + MM_SLOT + 1, D_CUT }, { P_MM + MM_SLOT + 2, 120 } };
            char name[32];
            snprintf(name, sizeof name, "matrix %s to cutoff", va_mm_src_names[src]);
            changes(name, base, N_OF(base), x, 3);
        }
        static const struct { int src, status, d1; } ctl[] = { { MM_S_WHEEL, 0xB0, 1 }, { MM_S_AFTER, 0xD0, 127 },
                                                               { MM_S_EXPR, 0xB0, 11 } };
        for (int c = 0; c < 3; c++) {
            instrument_init();
            va_patch_load(0);
            mo_set(P_CUT, 40);
            mo_set(P_VIB, 0);
            mo_set(P_MM + MM_SLOT, ctl[c].src);
            mo_set(P_MM + MM_SLOT + 1, D_CUT);
            mo_set(P_MM + MM_SLOT + 2, 127);
            apply_dirty();
            midi3(0x90, 48, 100);
            double rms[2] = { 0, 0 };
            for (int half = 0; half < 2; half++) {
                if (half) midi3(ctl[c].status, ctl[c].d1, 127);
                for (int b = 0; b < 300; b++) {
                    va_bus_t bus;
                    instrument_render(bus);
                    if (b >= 100) for (int i = 0; i < N; i++) rms[half] += (double)bus[i][0] * bus[i][0];
                }
            }
            printf("matrix %-6s opens the filter: %.2f times the level %s\n", va_mm_src_names[ctl[c].src],
                   sqrt(rms[1] / rms[0]), rms[1] > rms[0] * 1.2 ? "ok" : "FAIL");
            failures += !(rms[1] > rms[0] * 1.2);
        }
    }

    /* the panel table */
    for (int a = 0; a < NPARAM; a++) {
        CHECK(mo_params[a].label && strlen(mo_params[a].label) <= 5);
        CHECK(mo_params[a].cc != 0 && mo_params[a].cc != 1 && mo_params[a].cc != 64 && (mo_params[a].cc < 120 || mo_params[a].cc >= 128));    /* 128+: NRPN */
        for (int b = a + 1; b < NPARAM; b++) CHECK(mo_params[a].cc != mo_params[b].cc);
        for (int v = 0; v <= va_param_max(&mo_params[a]); v++) {
            char t[16];
            memset(t, 0, sizeof t);
            mo_set(P_LF1, v & 1);
            mo_format(a, v, t);
            if (strlen(t) > 5) { printf("FAIL format %s %d: \"%s\"\n", mo_params[a].label, v, t); failures++; break; }
        }
    }
    {
        int seen[NPARAM] = { 0 };
        for (int g = 0; g < NPAGES; g++)
            for (int k = 0; k < mo_pages[g].n; k++) {
                const int q = mo_pages[g].param[k];
                if (q >= VA_FXV_TIME && q <= VA_FXV_BAL) continue;         /* the effect type's own (fxstd.h) */
                CHECK(q < NPARAM);
                seen[q] = 1;
            }
        for (int p = 0; p < NPARAM; p++) {
            const int k = p - P_FX;                                         /* effect slots: reached through C1-C3 */
            if (k >= VA_FXP_RV && k < VA_FXP_RV + VA_REVERB_SLOTS) continue;
            if (k >= VA_FXP_CH && k < VA_FXP_CH + VA_CHORUS_SLOTS) continue;
            if (k >= VA_FXP_MF && k < VA_FXP_MF + VA_MFX_SLOTS) continue;
            if (!seen[p]) { printf("FAIL parameter %d on no page\n", p); failures++; }
        }
    }

    /* the user bank */
    remove("BNK/ARP/User.bnk");
    mo_params_init();
    va_patch_service();
    mo_set(P_CUT, 33); mo_set(P_REV, REV_1);
    va_patch_store(2);
    va_patch_service();
    mo_params_init();
    va_patch_service();
    {
        uint8_t v[NPARAM];
        va_patch_get(VA_NFACTORY + 2, 0, v);
        CHECK(v[P_CUT] == 33 && v[P_REV] == REV_1);
    }

    printf(failures ? "FAILED (%d)\n" : "all MOD-ARP checks passed\n", failures);
    return failures != 0;
}
