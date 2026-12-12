/* PC harness: loads patches through the real loader and renders MIDI events to a WAV.
 *   VA_ROOT=<folder with ROM\XV\> render <bank> <patch> <out.wav> <blocks> [--sends] [--set P V]... < events
 *   VA_ROOT=<folder> render --all           plays every patch of every bank
 *   VA_ROOT=<folder> render --scan [bank]   lists left-out waves and silent keys and velocities of every patch
 * events: <block> <status hex> <data1> <data2>
 * panel actions as events: ff <parameter> <value> sets a parameter (the numbers of modxv3080.h / params.c),
 * fe <slot> 0 writes the edit buffer to a user slot, fd <bank> <patch> loads (bank 100: a patch of our user bank
 * User0), fc 0 0 reverts */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "modxv3080.h"
#include "patch.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern int host_seek_broken;
extern uint32_t now_ms;
void va_service(void);
void instrument_panel_flush(void);
extern struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on,
                            cho_param[10], rev_commits, cho_commits, posts; } host_fx;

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

/* every patch: three keys, soft and loud, with wheel, pressure and bend moving */
static int all(void)
{
    int total = 0, errors = 0, silent = 0, most_voices = 0;
    double most_mb = 0, peak_all = 0, sum_mb = 0;
    static int hist[100];
    for (int bank = 0; bank < xv_nbanks; bank++) {
        xv_request_bank(bank);
        xv_service();
        for (int p = 0; p < xv_npatches; p++, total++) {
            xv_request_patch(p);
            xv_service();
            char name[13];
            xv_patch_name(p, name);
            if (xv_state != XV_OK) { errors++; printf("error %s %d %s: %s\n", xv_bank_name, p + 1, name, xv_error); continue; }
            double mb = xv_used_bytes / 1048576.0;
            if (mb > most_mb) most_mb = mb;
            sum_mb += mb;
            hist[mb < 9.9 ? (int)(mb * 10) : 99]++;
            double peak = 0;
            va_bus_t bus;
            static const int keys[3] = { 36, 60, 84 };
            for (int n = 0; n < 6; n++) {
                midi(0x90, keys[n % 3], n < 3 ? 40 : 120);
                midi(0xB0, 1, n * 25); midi(0xD0, n * 25, 0); midi(0xE0, 0, 32 + n * 12);
                for (int b = 0; b < 500; b++) {
                    if (b == 350) midi(0x80, keys[n % 3], 0);
                    if (block(bus, &peak)) { printf("non-finite %s %d\n", xv_bank_name, p + 1); return 1; }
                    if (xv_active > most_voices) most_voices = xv_active;
                }
                if (n % 3 == 2) midi(0xB0, 120, 0);
            }
            if (peak > peak_all) peak_all = peak;
            if (peak < 0.002) { silent++; printf("quiet %s %d %s: peak %.5f\n", xv_bank_name, p + 1, name, peak); }
        }
    }
    printf("%d banks, %d patches, %d load errors, %d quiet, most voices %d, most memory %.1f MB, peak %.3f\n",
           xv_nbanks, total, errors, silent, most_voices, most_mb, peak_all);
    int median = 0;
    for (int seen = 0; median < 99 && (seen += hist[median]) < total / 2; median++) { }
    printf("sample memory in use per patch, tables included: median %.1f MB, mean %.2f MB\n", median / 10.0, sum_mb / total);
    return errors != 0;
}

/* every patch of bank `only` (-1: all banks): the tones whose waves were left out and the keys and velocities
 * that stay silent */
static int scan(int only)
{
    int flagged = 0;
    static const int vels[3] = { 30, 80, 127 };
    for (int bank = 0; bank < xv_nbanks; bank++) {
        if (only >= 0 && bank != only) continue;
        xv_request_bank(bank);
        xv_service();
        for (int p = 0; p < xv_npatches; p++) {
            xv_request_patch(p);
            xv_service();
            char name[13], line[600];
            xv_patch_name(p, name);
            int at = 0;
            if (xv_state != XV_OK) { printf("error %s %d %s\n", xv_bank_name, p + 1, name); flagged++; continue; }
            if (!xv_cur.keys)
                for (int t = 0; t < 4; t++) {
                    const struct xv_tone *tn = &xv_cur.patch.t[t];
                    if (!xv_cur.patch.tmt.tone_switch[t]) continue;
                    if (tn->wave_l && !xv_cur.wave[t][0].n) at += snprintf(line + at, sizeof line - at, " T%dL-dropped", t + 1);
                    if (tn->wave_r && !xv_cur.wave[t][1].n) at += snprintf(line + at, sizeof line - at, " T%dR-dropped", t + 1);
                }
            int silent = 0, cells = 0;
            for (int key = 21; key <= 108; key += 3)
                for (int v = 0; v < 3; v++) {
                    double peak = 0;
                    va_bus_t bus;
                    midi(0x90, key, vels[v]);
                    for (int b = 0; b < 140; b++) {
                        if (b == 100) midi(0x80, key, 0);
                        if (block(bus, &peak)) return 1;
                    }
                    midi(0xB0, 120, 0);
                    for (int b = 0; b < 4; b++) block(bus, &peak);
                    cells++;
                    if (peak < 0.0002) {
                        silent++;
                        if (at < 500) at += snprintf(line + at, sizeof line - at, " %d/%d", key, vels[v]);
                    }
                }
            if (at) {
                flagged++;
                printf("%s %d %s: %d/%d silent:%s\n", xv_bank_name, p + 1, name, silent, cells, line);
            }
        }
    }
    printf("%d patches flagged\n", flagged);
    return 0;
}

int main(int argc, char **argv)
{
    instrument_init();
    va_service();
    now_ms = 5000;                      /* past the boot delay: the panel code boots the loader */
    va_service();
    if (argc >= 2 && !strcmp(argv[1], "--all")) return all();
    if (argc >= 2 && !strcmp(argv[1], "--scan")) return scan(argc >= 3 ? atoi(argv[2]) : -1);
    if (argc < 5) { fprintf(stderr, "usage: render bank patch out.wav blocks\n"); return 2; }
    int bank = atoi(argv[1]), patch = atoi(argv[2]), sends = 0;
    long blocks = atol(argv[4]);
    for (int i = 5; i < argc; i++) {
        if (!strcmp(argv[i], "--noseek")) host_seek_broken = 1;
        if (!strcmp(argv[i], "--sends")) sends = 1;
        if (!strcmp(argv[i], "--set") && i + 2 < argc) xv_set(atoi(argv[i + 1]), atoi(argv[i + 2])), i += 2;
    }
    va_patch_service();                 /* our bank, if the folder has one */
    if (bank >= VA_USER_BANK_CC) {
        va_service();                   /* the files are listed first */
        va_patch_load(VA_NFACTORY + patch);
    } else {
        xv_request_program(bank, patch);
    }
    va_service();
    instrument_panel_flush();
    char name[13];
    xv_patch_name(xv_patchno, name);
    printf("load: state %d %s, banks %d, bank %d \"%s\", patch %d/%d \"%s\", memory %.2f MB\n", xv_state,
           xv_state == XV_ERROR ? xv_error : "", xv_nbanks, xv_bank, xv_bank_name, xv_patchno, xv_npatches, name,
           xv_used_bytes / 1048576.0);
    printf("fx: reverb %d level %d, chorus %d level %d to reverb %d, rate %d depth %d feedback %d\n", host_fx.rev_type,
           host_fx.rev_level, host_fx.cho_type, host_fx.cho_level, host_fx.cho_rsend, host_fx.cho_param[5],
           host_fx.cho_param[6], host_fx.cho_param[7]);
    if (xv_state != XV_OK) return 1;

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
            if (st == 0xFF) {
                xv_set((int)d1, (int)d2);
                va_service();
                instrument_panel_flush();
                printf("set %u %u: value %u, state %d, fx: reverb %d level %d\n", d1, d2, xv_value[d1], xv_state,
                       host_fx.rev_type, host_fx.rev_level);
            } else if (st >= 0xFC) {
                if (st == 0xFE) {
                    va_patch_state = 0;
                    va_patch_rename("WRITTEN");
                    va_patch_store((int)d1);
                }
                if (st == 0xFD && d1 >= VA_USER_BANK_CC) va_patch_load(VA_NFACTORY + (int)d2);
                else if (st == 0xFD) xv_request_program((int)d1, (int)d2);
                if (st == 0xFC) xv_request_revert();
                va_service();
                printf("action %x: bank %d \"%s\" patch %d state %d %s user %d write %d name \"%.12s\"\n", st, xv_bank,
                       xv_bank_name, xv_patchno, xv_state, xv_state == XV_ERROR ? xv_error : "", xv_named, va_patch_state,
                       xv_edit.name);
            } else {
                midi(st, d1, d2);
            }
            if (va_service_wake) { va_service_wake = 0; va_service(); printf("midi: bank %d patch %d state %d\n", xv_bank, xv_patchno, xv_state); }
            if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
        }
        va_bus_t bus;
        if (block(bus, &peak)) { printf("non-finite\n"); return 1; }
        if (xv_active > most) most = xv_active;
        for (int i = 0; i < 32; i++) {
            int c = sends ? 2 : 0;
            short s[2] = { (short)lrint(bus[i][c] / 2147483648.0 * 32767), (short)lrint(bus[i][c + 1] / 2147483648.0 * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f, most voices %d, active at end %d\n", peak, most, xv_active);
    return 0;
}
