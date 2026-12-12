/* PC harness: the real loader, panel code and engine, built natively.
 *   VA_ROOT=<folder with ROM\TRITON\ and PCG\TRITON\> render <entry> <sound> <out.wav> <blocks> [--sends] < events
 *   VA_ROOT=<folder> render --all [entries]   plays every sound of the factory banks (or the first n entries):
 *                                              load errors, NaN, silence
 * events: <block> <status hex> <data1> <data2> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "varios.h"
#include "modtrex.h"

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

static void load(int entry, int sound)
{
    tx_request_program(entry, -1, sound);
    va_service();
    instrument_panel_flush();
}

static clock_t t_load, t_render;

static int all(int entries)
{
    int total = 0, errors = 0, silent = 0, most_voices = 0;
    double peak_all = 0;
    if (entries <= 0 || entries > tx_nentries) entries = tx_nentries;
    int first = getenv("TXFIRST") ? atoi(getenv("TXFIRST")) : 0;
    for (int e = first; e < entries; e++) {
        load(e, 0);
        int n = getenv("TXN") ? atoi(getenv("TXN")) : tx_nsounds;
        for (int s = 0; s < n; s++, total++) {
            clock_t c0 = clock();
            load(e, s);
            t_load += clock() - c0;
            char name[24];
            tx_sound_name(s, name);
            if (getenv("TXTRACE")) { fprintf(stderr, "%d %s %.3f\n", e, name, (double)clock() / CLOCKS_PER_SEC); }
            if (tx_state != TX_OK || tx_sound != s) { errors++; printf("error %s %s: %s\n", tx_entry_name, name, tx_error); continue; }
            double peak = 0;
            va_bus_t bus;
            static const int keys[4] = { 36, 48, 60, 84 };
            for (int k = 0; k < 4; k++) {
                midi(0x90, keys[k], k & 1 ? 120 : 60);
                midi(0xB0, 1, k * 32); midi(0xD0, k * 32, 0); midi(0xE0, 0, 32 + k * 16);
                for (int b = 0; b < 220; b++) {
                    if (b == 160) midi(0x80, keys[k], 0);
                    if (block(bus, &peak)) { printf("non-finite %s %s\n", tx_entry_name, name); return 1; }
                    if (tx_active > most_voices) most_voices = tx_active;
                }
            }
            t_render += clock() - c0;
            midi(0xB0, 121, 0);
            midi(0xB0, 123, 0);
            midi(0xB0, 120, 0);
            if (peak > peak_all) peak_all = peak;
            if (peak < 0.002) { silent++; printf("quiet %s %s: peak %.5f\n", tx_entry_name, name, peak); }
        }
        printf("load %.1f s, load+render %.1f s\n", (double)t_load / CLOCKS_PER_SEC, (double)t_render / CLOCKS_PER_SEC);
        printf("entry %d %s: cache %u of %u MB\n", e, tx_entry_name, tx_cache_used >> 19, tx_cache_words >> 19);
        fflush(stdout);
    }
    printf("%d entries, %d sounds, %d load errors, %d quiet, most voices %d, peak %.3f\n", entries, total, errors,
           silent, most_voices, peak_all);
    return errors != 0 || total == 0;
}

int main(int argc, char **argv)
{
    if (getenv("TXALARM")) alarm(atoi(getenv("TXALARM")));
    instrument_init();
    va_service();
    now_ms = 5000;                      /* past the boot delay: the panel code boots the loader */
    va_service();
    if (argc >= 2 && !strcmp(argv[1], "--all")) return all(argc > 2 ? atoi(argv[2]) : 0);
    if (argc < 5) { fprintf(stderr, "usage: render entry sound out.wav blocks [--sends] [--set BYTE VALUE]...\n"); return 2; }
    int sends = 0;
    for (int i = 5; i < argc; i++) if (!strcmp(argv[i], "--sends")) sends = 1;
    long blocks = atol(argv[4]);
    load(atoi(argv[1]), atoi(argv[2]));
    for (int i = 5; i + 2 < argc; i++)          /* --set BYTE VALUE: edit timbre 0's program record */
        if (!strcmp(argv[i], "--set")) {
            int at = atoi(argv[i + 1]), val = atoi(argv[i + 2]);
            if (at >= 0 && at < TX_PROG_SIZE) tx_cur.t[0].prog[at] = (uint8_t)val;
            i += 2;
        }
    char name[24];
    tx_sound_name(tx_sound, name);
    printf("load: state %d %s, entries %d, entry %d \"%s\" (%d programs, %d combis), sound %d \"%s\", %d timbres, cache %u KB\n",
           tx_state, tx_state == TX_ERROR ? tx_error : "", tx_nentries, tx_entry, tx_entry_name, tx_nprogs, tx_ncombis,
           tx_sound, name, tx_cur.ntimbres, tx_cache_used >> 9);
    if (tx_missing) printf("missing ROM file %s\n", tx_missing);
    printf("fx: reverb %d level %d, chorus %d level %d, mfx type %d on %d; sends rv %d ch %d; arp %d/%d tempo %d\n",
           host_fx.rev_type, host_fx.rev_level, host_fx.cho_type, host_fx.cho_level, host_mfx.type, host_mfx.on,
           tx_cur.send_rv, tx_cur.send_ch, tx_cur.arp[0].on, tx_cur.arp[1].on, tx_cur.tempo);
    for (int a = 0; a < 2; a++)
        if (tx_cur.arp[a].on) {
            printf("arp %c: pattern %d set", 'A' + a, tx_cur.arp[a].number);
            for (int i = 0; i < 10; i++) printf(" %d", tx_cur.arp[a].set[i]);
            printf(" mode %02x len %d\n", tx_cur.arp[a].pattern[AP_MODE], tx_cur.arp[a].pattern[AP_LENGTH]);
        }
    if (tx_state != TX_OK) return 1;
    for (int o = 0; o < 2; o++) {                       /* timbre 0's multisamples: high and low */
        const uint8_t *q = tx_cur.t[0].prog + (o ? PR_OSC2 : PR_OSC1);
        for (int h = 0; h < 2; h++) {
            const uint8_t *m = q + (h ? O_LO_MS : O_HI_MS);
            int bank = q[h ? O_LO_BANK : O_HI_BANK], n = (m[0] & 0x3F) << 8 | m[1], r = tx_region_of(bank);
            printf("osc %d %s: bank %d ms %d \"%.16s\" level %d switch %d\n", o + 1, h ? "low" : "high", bank, n,
                   r >= 0 && n < tx_rom[r].nms ? tx_rom[r].ms[n].name : "?", q[h ? O_LO_LEVEL : O_HI_LEVEL], q[O_VEL_SW]);
        }
    }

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
        if (tx_active > most) most = tx_active;
        for (int i = 0; i < 32; i++) {
            double l = sends ? bus[i][2] : bus[i][0] + bus[i][4], r = sends ? bus[i][3] : bus[i][1] + bus[i][5];
            short s[2] = { (short)lrint(l / 2147483648.0 * 32767), (short)lrint(r / 2147483648.0 * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f, most voices %d, active at end %d\n", peak, most, tx_active);
    return 0;
}
