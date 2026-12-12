/* PC harness: the real loader, panel code and engine, built natively.
 *   VA_ROOT=<folder with ROM\M1\ and SYX\M1\> render <bank> <sound> <out.wav> <blocks> [--sends] < events
 *   VA_ROOT=<folder> render --all        plays every sound of every bank: load errors, NaN, silence
 * events: <block> <status hex> <data1> <data2> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "modm1.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
void va_service(void);
void instrument_panel_flush(void);
extern struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on,
                            cho_param[10], rev_commits, cho_commits, posts; } host_fx;
extern struct host_mfx { int type, force, n, value[32], on, level, csend, rsend, loads, switches, fail; } host_mfx;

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

static void load(int bank, int sound)
{
    mm_request_program(bank, -1, sound);
    va_service();
    instrument_panel_flush();
}

static int all(void)
{
    int total = 0, errors = 0, silent = 0, most_voices = 0;
    double peak_all = 0;
    for (int bank = 0; bank < mm_nbanks; bank++) {
        load(bank, 0);
        int n = mm_nsounds;
        for (int s = 0; s < n; s++, total++) {
            load(bank, s);
            char name[16];
            mm_sound_name(s, name);
            if (mm_state != MM_OK || mm_sound != s) { errors++; printf("error %s %s: %s\n", mm_bank_name, name, mm_error); continue; }
            double peak = 0;
            va_bus_t bus;
            static const int keys[4] = { 36, 48, 60, 84 };
            for (int k = 0; k < 8; k++) {
                midi(0x90, keys[k & 3], k < 4 ? 40 : 120);
                midi(0xB0, 1, k * 16); midi(0xD0, k * 16, 0); midi(0xE0, 0, 32 + k * 8);
                for (int b = 0; b < 400; b++) {
                    if (b == 300) midi(0x80, keys[k & 3], 0);
                    if (block(bus, &peak)) { printf("non-finite %s %s\n", mm_bank_name, name); return 1; }
                    if (mm_active > most_voices) most_voices = mm_active;
                }
            }
            midi(0xB0, 121, 0);
            midi(0xB0, 120, 0);
            if (peak > peak_all) peak_all = peak;
            if (peak < 0.002) { silent++; printf("quiet %s %s: peak %.5f\n", mm_bank_name, name, peak); }
        }
    }
    printf("%d banks, %d sounds, %d load errors, %d quiet, most voices %d, peak %.3f\n", mm_nbanks, total, errors,
           silent, most_voices, peak_all);
    return errors != 0 || total == 0;
}

int main(int argc, char **argv)
{
    instrument_init();
    va_service();
    now_ms = 5000;                      /* past the boot delay: the panel code boots the loader */
    va_service();
    if (argc >= 2 && !strcmp(argv[1], "--all")) return all();
    if (argc < 5) { fprintf(stderr, "usage: render bank sound out.wav blocks [--sends]\n"); return 2; }
    int sends = argc > 5 && !strcmp(argv[5], "--sends");
    long blocks = atol(argv[4]);
    load(atoi(argv[1]), atoi(argv[2]));
    char name[16];
    mm_sound_name(mm_sound, name);
    printf("load: state %d %s, banks %d, bank %d \"%s\" (%d programs, %d combis), sound %d \"%s\"\n", mm_state,
           mm_state == MM_ERROR ? mm_error : "", mm_nbanks, mm_bank, mm_bank_name, mm_nprogs, mm_ncombis, mm_sound, name);
    printf("fx: reverb %d level %d, chorus %d level %d, mfx type %d on %d\n", host_fx.rev_type, host_fx.rev_level,
           host_fx.cho_type, host_fx.cho_level, host_mfx.type, host_mfx.on);
    printf("mfx values:");
    for (int i = 0; i < 10; i++) printf(" %d", host_mfx.value[i]);
    printf("\n");
    printf("timbres:");
    for (int i = 0; i < mm_cur.ntimbres; i++)
        printf(" [level %d keys %d-%d vel %d-%d ch %d \"%.10s\" mode %d vdf %d/%d/%d/%d vda %d/%d]", mm_cur.t[i].level,
               mm_cur.t[i].key_low, mm_cur.t[i].key_high, mm_cur.t[i].vel_low, mm_cur.t[i].vel_high, mm_cur.t[i].channel,
               (const char *)mm_cur.t[i].prog, mm_cur.t[i].prog[M_MODE], mm_cur.t[i].prog[M_OSC_BLOCK1 + O_F_CUTOFF],
               mm_cur.t[i].prog[M_OSC_BLOCK1 + O_F_EG_INT], (int8_t)mm_cur.t[i].prog[M_OSC_BLOCK1 + O_F_VEL_INT],
               mm_cur.t[i].prog[M_OSC_BLOCK1 + O_F_SUSTAIN], mm_cur.t[i].prog[M_OSC_BLOCK1 + O_A_LEVEL],
               (int8_t)mm_cur.t[i].prog[M_OSC_BLOCK1 + O_A_VEL]);
    printf("\n");
    printf("M1 effects:");
    for (int i = 0; i < 25; i++) printf(" %d", mm_cur.fx[i]);
    printf("\n");
    if (mm_state != MM_OK) return 1;

    FILE *f = fopen(argv[3], "wb");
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
        if (mm_active > most) most = mm_active;
        for (int i = 0; i < 32; i++) {
            /* dry: the main outputs and the multi-effect's inputs (the unit's MFX passes them on) */
            double l = sends ? bus[i][2] : bus[i][0] + bus[i][4], r = sends ? bus[i][3] : bus[i][1] + bus[i][5];
            short s[2] = { (short)lrint(l / 2147483648.0 * 32767), (short)lrint(r / 2147483648.0 * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f, most voices %d, active at end %d\n", peak, most, mm_active);
    return 0;
}
