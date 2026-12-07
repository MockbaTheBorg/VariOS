/* PC harness (Mod-VS): the real loader, panel code and engine, built natively.
 *   VA_ROOT=<folder with ROM\VS\> render <sound> <out.wav> <blocks> [--sends] < events
 *   VA_ROOT=<folder> render --all [first count]     plays every factory patch: load errors, NaN, silence, time
 * events: <block> <status hex> <data1> <data2> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "varios.h"
#include "modvs.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
void va_service(void);
void instrument_panel_flush(void);
extern struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on,
                            cho_param[10], rev_commits, cho_commits, posts; } host_fx;
extern struct host_mfx { int type, force, n, value[32], on, level, csend, rsend, loads, switches, fail; } host_mfx;

extern int host_osc_off;                /* VS_OSC_OFF=1/2: OSC1 / OSC2 muted */
extern int host_cosm_off;               /* VS_COSM_OFF=1/2/3: COSM1 / COSM2 off (to find a quiet one) */

static void midi(unsigned st, unsigned a, unsigned b)
{
    uint8_t m[4] = { (uint8_t)st, (uint8_t)a, (uint8_t)b, 0 };
    instrument_midi(m);
}

static int block(va_bus_t bus, double *peak)
{
    instrument_render(bus);
    for (int i = 0; i < 32; i++)
        for (int c = 0; c < 8; c++) {
            double v = bus[i][c] / 2147483648.0;
            if (!isfinite(v)) return -1;
            if (fabs(v) > *peak) *peak = fabs(v);
        }
    return 0;
}

static void load(int sound)
{
    vs_request_sound(sound);
    va_service();
    instrument_panel_flush();
}

static double secs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

static int all(int first, int count)
{
    int total = 0, errors = 0, silent = 0, most_voices = 0;
    double peak_all = 0, worst = 0;
    int worst_s = -1;
    vs_voices = 8;
    for (int s = first; s < first + count && s < vs_nsounds; s++, total++) {
        load(s);
        char name[24];
        vs_sound_name(s, name);
        if (vs_state != VS_OK || vs_sound != s) { errors++; printf("error %s: %s\n", name, vs_error); continue; }
        double peak = 0, t0 = secs();
        va_bus_t bus;
        static const int keys[4] = { 36, 48, 60, 84 };
        long nblocks = 0;
        for (int k = 0; k < 6; k++) {
            if (k == 5) { midi(0x90, 60, 100); midi(0x90, 64, 100); midi(0x90, 67, 100); midi(0x90, 72, 100); }
            else midi(0x90, keys[k & 3], k < 2 ? 40 : 120);
            midi(0xB0, 1, k * 25); midi(0xD0, k * 20, 0); midi(0xE0, 0, 32 + k * 12);
            midi(0xB0, 16, k == 3 ? 20 : 64); midi(0xB0, 17, k == 3 ? 100 : 64); midi(0xB0, 18, k * 20);
            int hold = vs_cur.c[VC_ARPEGGIO_SWITCH] ? 1400 : 200;     /* an arpeggio may start with rests */
            for (int b = 0; b < hold + 100; b++, nblocks++) {
                if (b == hold) {
                    if (k == 5) { midi(0x80, 60, 0); midi(0x80, 64, 0); midi(0x80, 67, 0); midi(0x80, 72, 0); }
                    else midi(0x80, keys[k & 3], 0);
                }
                if (block(bus, &peak)) { printf("non-finite %s\n", name); return 1; }
                if (vs_active > most_voices) most_voices = vs_active;
            }
        }
        double t = (secs() - t0) / ((double)nblocks * 32.0 / 44100.0);
        midi(0xB0, 123, 0);
        int tail = 0;                   /* the longest release is 127 = about 28 s (estimate) */
        for (; tail < 45000 && vs_active; tail++) block(bus, &peak);
        if (vs_active) printf("hanging %s: %d voices 30 s after release\n", name, vs_active);
        midi(0xB0, 120, 0);
        midi(0xB0, 121, 0);
        midi(0xB0, 16, 64); midi(0xB0, 17, 64);
        if (t > worst) worst = t, worst_s = s;
        if (peak > peak_all) peak_all = peak;
        if (getenv("VS_PEAKS")) printf("peak %s %.4f\n", name, peak);
        if (peak < 0.003) { silent++; printf("quiet %s: peak %.5f\n", name, peak); }
        if (peak > 0.49) printf("loud %s: peak %.3f\n", name, peak);
    }
    char wn[24];
    vs_sound_name(worst_s, wn);
    printf("%d sounds, %d load errors, %d quiet, most voices %d, peak %.3f, slowest %s at %.1f %% of real time (PC)\n",
           total, errors, silent, most_voices, peak_all, wn, worst * 100.0);
    return errors != 0 || total == 0;
}

/* a plain voice: OSC1 alone (analog SAW, or PCM wave w), no MOD, COSM, LFO, pitch envelope, arpeggio; the
 * pitch of A4 by zero crossings of the fundamental (a saw: its falling edges) */
static int pitch(int w)
{
    load(0);
    int32_t *z = vs_cur.z[0];
    vs_cur.c[VC_ARPEGGIO_SWITCH] = 0;
    vs_cur.c[VC_PATCH_COARSE_TUNE] = vs_cur.c[VC_PATCH_FINE_TUNE] = vs_cur.c[VC_OCTAVE_SHIFT] = 0;
    for (int k = 0; k < 8; k++) vs_cur.c[VC_MATRIX_CONTROL_1_SOURCE + 5 * k] = 0;
    z[VZ_STRUCTURE_TYPE] = 0; z[VZ_MOD_SWITCH] = 0; z[VZ_COSM1_SWITCH] = z[VZ_COSM2_SWITCH] = 0;
    z[VS_OSC(1, SWITCH)] = 0;
    z[VS_OSC(0, SWITCH)] = 1;
    int vari = w > 0;
    if (w < 0) w = -w;
    z[VS_OSC(0, TYPE)] = w ? 1 : 0;
    z[VS_OSC(0, ANALOG_WAVEFORM)] = 0;
    z[VS_OSC(0, WAVE_NUMBER)] = w;
    z[VS_OSC(0, VARI_SW)] = vari;
    z[VS_OSC(0, LOOP_SW)] = 1;
    z[VS_OSC(0, TIME_OFFSET)] = 2;
    z[VS_OSC(0, TEMPO_SYNC_SW)] = 0;
    z[VS_OSC(0, TIME_TRIP_SW)] = 0;
    z[VS_OSC(0, START_OFFSET)] = 0;
    z[VS_OSC(0, PITCH)] = z[VS_OSC(0, COARSE_TUNE)] = z[VS_OSC(0, FINE_TUNE)] = 0;
    z[VS_OSC(0, PITCH_KF)] = 10;
    z[VS_OSC(0, PITCH_ENVELOPE_DEPTH)] = z[VS_OSC(0, PITCH_LFO_DEPTH)] = z[VS_OSC(0, RANDOM_PITCH_DEPTH)] = 0;
    z[VS_OSC(0, FORMANT)] = z[VS_OSC(0, TIME)] = 0;
    z[VS_OSC(0, FORMANT_ENVELOPE_DEPTH)] = z[VS_OSC(0, TIME_ENVELOPE_DEPTH)] = 0;
    z[VS_OSC(0, FORMANT_LFO_DEPTH)] = z[VS_OSC(0, TIME_LFO_DEPTH)] = 0;
    z[VS_OSC(0, FORMANT_KF)] = z[VS_OSC(0, TIME_KF)] = 0;
    z[VS_OSC(0, LEVEL)] = 127;
    z[VS_OSCX(0, SUB_OSCILLATOR_OCTAVE)] = 0;
    z[VS_OSC(0, FAT)] = 0;
    for (int key = 45; key <= 93; key += 12) {
        static float buf[44100];
        va_bus_t bus;
        double peak = 0;
        midi(0x90, key, 100);
        for (int b = 0; b < 1378; b++) {
            block(bus, &peak);
            for (int i = 0; i < 32; i++) buf[b * 32 + i] = (float)(bus[i][0] + bus[i][4]);
        }
        midi(0x80, key, 0);
        for (int b = 0; b < 3000 && vs_active; b++) block(bus, &peak);
        /* the period: the first autocorrelation peak within 10 % of the highest (lags 20..2000) */
        double want = 440.0 * pow(2.0, (key - 69) / 12.0);
        static double r[2001];
        const float *x = buf + 22050;
        double best = 0;
        for (int lag = 20; lag <= 2000; lag++) {
            double s = 0, e0 = 0, e1 = 0;
            for (int i = 0; i < 8192; i++) { s += x[i] * x[i + lag]; e0 += x[i] * x[i]; e1 += x[i + lag] * x[i + lag]; }
            r[lag] = e0 > 0 && e1 > 0 ? s / sqrt(e0 * e1) : 0;
            if (r[lag] > best) best = r[lag];
        }
        int n = 0;
        double first = 0, last = 1;
        for (int lag = 21; lag < 2000; lag++)
            if (r[lag] >= 0.9 * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) {
                double d = r[lag - 1] - 2 * r[lag] + r[lag + 1], at = lag + (d != 0 ? 0.5 * (r[lag - 1] - r[lag + 1]) / d : 0);
                n = 1; last = at; break;
            }
        double f = n > 0 ? 44100.0 / (last - first) : 0;
        if (getenv("VS_DUMP")) { char fn[64]; sprintf(fn, "build/pitch%d.raw", key); FILE *o = fopen(fn, "wb"); fwrite(buf, 4, 44096, o); fclose(o); }
        printf("key %d: %.2f Hz, want %.2f (%+.1f cents)\n", key, f, want, f > 0 ? 1200 * log2(f / want) : 0.0);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (getenv("VS_COSM_OFF")) host_cosm_off = atoi(getenv("VS_COSM_OFF"));
    if (getenv("VS_OSC_OFF")) host_osc_off = atoi(getenv("VS_OSC_OFF"));
    instrument_init();
    va_service();
    now_ms = 5000;                      /* past the boot delay: the panel code boots the loader */
    va_service();
    if (vs_state == VS_ERROR) { printf("load error: %s\n", vs_error); return 1; }
    if (argc >= 2 && !strcmp(argv[1], "--all"))
        return all(argc > 2 ? atoi(argv[2]) : 0, argc > 3 ? atoi(argv[3]) : 100000);
    if (argc >= 2 && !strcmp(argv[1], "--pitch")) return pitch(argc > 2 ? atoi(argv[2]) : 0);
    if (argc < 4) { fprintf(stderr, "usage: render sound out.wav blocks [--sends]\n"); return 2; }
    int sends = argc > 4 && !strcmp(argv[4], "--sends");
    long blocks = atol(argv[3]);
    load(atoi(argv[1]));
    char name[24];
    vs_sound_name(vs_sound, name);
    printf("load: state %d %s, sound %d \"%s\", structure %d, zones %d\n", vs_state,
           vs_state == VS_ERROR ? vs_error : "", vs_sound, name, (int)vs_cur.z[0][VZ_STRUCTURE_TYPE], vs_cur.nzones);
    printf("fx: reverb %d level %d, chorus %d level %d, mfx type %d on %d\n", host_fx.rev_type, host_fx.rev_level,
           host_fx.cho_type, host_fx.cho_level, host_mfx.type, host_mfx.on);
    if (vs_state != VS_OK) return 1;
    if (getenv("VS_FIELDS"))                /* zone 0's OSC, MOD, COSM and TVA fields */
        for (int k = 0; k < VZ_N; k++) printf("field %d %d\n", k, (int)vs_cur.z[0][k]);
    if (getenv("VS_FIELDS"))
        for (int k = 0; k < VC_N; k++) printf("common %d %d\n", k, (int)vs_cur.c[k]);

    FILE *f = fopen(argv[2], "wb");
    uint32_t data = (uint32_t)blocks * 32 * 4;
    uint32_t hdr[11] = { 0x46464952, 36 + data, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 44100 * 4, 0x00100004,
                         0x61746164, data };
    fwrite(hdr, 4, 11, f);
    long at = -1;
    unsigned st = 0, d1 = 0, d2 = 0;
    double peak = 0;
    int most = 0;
    if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
    for (long b = 0; b < blocks; b++) {
        while (at >= 0 && at <= b) {
            midi(st, d1, d2);
            if (va_service_wake) { va_service_wake = 0; va_service(); instrument_panel_flush(); }
            if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
        }
        va_bus_t bus;
        if (block(bus, &peak)) { printf("non-finite\n"); return 1; }
        if (vs_active > most) most = vs_active;
        for (int i = 0; i < 32; i++) {
            double l = sends ? bus[i][2] : bus[i][0] + bus[i][4], r = sends ? bus[i][3] : bus[i][1] + bus[i][5];
            short s[2] = { (short)lrint(l / 2147483648.0 * 32767), (short)lrint(r / 2147483648.0 * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f, most voices %d, active at end %d\n", peak, most, vs_active);
    return 0;
}
