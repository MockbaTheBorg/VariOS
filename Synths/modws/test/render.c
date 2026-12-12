/* PC harness (Mod-WS): the real loader, panel code and engine, built natively.
 *   VA_ROOT=<folder with ROM\M1\ and SYX\M1\> render <bank> <sound> <out.wav> <blocks> [--sends] < events
 *   VA_ROOT=<folder> render --all        plays every sound of every bank: load errors, NaN, silence
 * events: <block> <status hex> <data1> <data2> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "modws.h"
#include "tempo.h"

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
    ws_request_program(bank, -1, sound);
    va_service();
    instrument_panel_flush();
}

static int all(void)
{
    int total = 0, errors = 0, silent = 0, most_voices = 0;
    double peak_all = 0;
    for (int bank = 0; bank < ws_nentries; bank++) {
        load(bank, 0);
        int n = ws_nsounds;
        for (int s = 0; s < n; s++, total++) {
            load(bank, s);
            char name[24];
            ws_sound_name(s, name);
            if (ws_state != WS_OK || ws_sound != s) { errors++; printf("error %s %s: %s\n", ws_entry_name, name, ws_error); continue; }
            double peak = 0;
            va_bus_t bus;
            static const int keys[4] = { 36, 48, 60, 84 };
            for (int k = 0; k < 8; k++) {
                midi(0x90, keys[k & 3], k < 4 ? 40 : 120);
                midi(0xB0, 1, k * 16); midi(0xD0, k * 16, 0); midi(0xE0, 0, 32 + k * 8);
                for (int b = 0; b < 400; b++) {
                    if (b == 300) midi(0x80, keys[k & 3], 0);
                    if (block(bus, &peak)) { printf("non-finite %s %s\n", ws_entry_name, name); return 1; }
                    if (ws_active > most_voices) most_voices = ws_active;
                }
            }
            midi(0xB0, 121, 0);
            midi(0xB0, 120, 0);
            if (peak > peak_all) peak_all = peak;
            if (peak < 0.002) { silent++; printf("quiet %s %s: peak %.5f\n", ws_entry_name, name, peak); }
        }
    }
    printf("%d banks, %d sounds, %d load errors, %d quiet, most voices %d, peak %.3f\n", ws_nentries, total, errors,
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
    if (argc < 5) { fprintf(stderr, "usage: render bank sound out.wav blocks [--sends] [--set PART BYTE VALUE]...\n"); return 2; }
    int sends = 0;
    for (int i = 5; i < argc; i++) if (!strcmp(argv[i], "--sends")) sends = 1;
    long blocks = atol(argv[4]);
    const char *tempo = getenv("VA_TEMPO");             /* a set tempo, BPM (the menu's "Tempo") */
    if (tempo) {
        int t10 = (int)(atof(tempo) * 10.0 + 0.5);
        const uint8_t rec[3] = { 0, (uint8_t)t10, (uint8_t)(t10 >> 8) };
        va_tempo_load(rec, 3);
    }
    load(atoi(argv[1]), atoi(argv[2]));
    for (int i = 5; i < argc; i++)          /* --set PART BYTE VALUE: edit the loaded patch */
        if (!strcmp(argv[i], "--set") && i + 3 < argc) {
            int part = atoi(argv[i + 1]), at = atoi(argv[i + 2]), val = atoi(argv[i + 3]);
            if (part >= 0 && part < WS_PARTS && at >= 0 && at < WS_PATCH_SIZE) ws_cur.p[part].patch[at] = (uint8_t)val;
            if (part == -1) ws_cur.nparts = (uint8_t)at;              /* --set -1 N 0: keep the first N parts */
            if (part == -2) ws_cur.p[0].output = (uint8_t)at;         /* --set -2 OUTPUT 0: part 0's output */
            if (part == -3) ws_cur.p[0].level = (uint8_t)at;          /* --set -3 LEVEL 0: part 0's level */
            if (part == -4 && at < ws_cur.nparts) { ws_cur.p[0] = ws_cur.p[at]; ws_cur.nparts = 1; }  /* --set -4 K 0: part K alone */
            i += 3;
        }
    if (getenv("WS_SEQDUMP")) {                         /* part 0's oscillator sequences: header and steps */
        for (int o = 0; o < 4; o++) {
            const uint8_t *q = ws_cur.p[0].patch + PA_OSC + O_SIZE * o, *sq = ws_cur.p[0].seq[o];
            int w = q[O_WAVE] << 8 | q[O_WAVE + 1];
            if (w >= 32 || !sq) continue;
            const uint8_t *h = sq + 16 * w;
            printf("osc %d seq %d:", o, w);
            for (int i = 0; i < 16; i++) printf(" %d", h[i]);
            printf("\n");
            int st = h[SQ_LINK] << 8 | h[SQ_LINK + 1];
            for (int n = 0; st > 0 && st < WS_NSTEP && n < 40; n++) {
                const uint8_t *r = sq + WS_STEP_AT + 16 * st;
                printf("  step %d wave %d hi %02x coarse %d fine %d xf %d dur %d level %d mod %d\n", st,
                       ((r[ST_WAVE_HI] & 3) << 8 | r[ST_WAVE]) - 32, r[ST_WAVE_HI], (int8_t)r[ST_COARSE],
                       (int8_t)r[ST_FINE], r[ST_XFADE] << 8 | r[ST_XFADE + 1], r[ST_DURATION] << 8 | r[ST_DURATION + 1],
                       r[ST_LEVEL], r[ST_MOD_INDEX]);
                st = r[ST_FLINK] << 8 | r[ST_FLINK + 1];
            }
        }
    }
    char name[24];
    ws_sound_name(ws_sound, name);
    printf("load: state %d %s, banks %d, bank %d \"%s\" (%d perfs, %d patches), sound %d \"%s\"\n", ws_state,
           ws_state == WS_ERROR ? ws_error : "", ws_nentries, ws_entry, ws_entry_name, ws_nperfs, ws_npatches, ws_sound, name);
    printf("fx: reverb %d level %d, chorus %d level %d, mfx type %d on %d\n", host_fx.rev_type, host_fx.rev_level,
           host_fx.cho_type, host_fx.cho_level, host_mfx.type, host_mfx.on);
    printf("mfx values:");
    for (int i = 0; i < 10; i++) printf(" %d", host_mfx.value[i]);
    printf("\n");
    printf("WS effects:");
    for (int i = 0; i < 21; i++) printf(" %d", ws_cur.fx[i]);
    printf("\n");
    for (int k = 0; k < ws_cur.nparts; k++) {         /* the parts and their oscillators */
        const struct ws_part *p = &ws_cur.p[k];
        printf("part %d \"%.16s\" level %d keys %d-%d transpose %d detune %d waves %d:", k, (const char *)p->patch,
               p->level, p->key_lo, p->key_hi, p->transpose, p->detune, p->patch[PA_NWAVES]);
        printf(" mix x/y");
        for (int m = 0; m < 5; m++) printf(" %d/%d", p->patch[PA_MIX_X + m], p->patch[PA_MIX_Y + m]);
        printf(" rates %d %d %d %d,", p->patch[PA_MIX_RATE], p->patch[PA_MIX_RATE + 1], p->patch[PA_MIX_RATE + 2],
               p->patch[PA_MIX_RATE + 3]);
        for (int o = 0; o < 4; o++) {
            const uint8_t *q = p->patch + PA_OSC + O_SIZE * o;
            printf(" [coarse %d fine %d bank %d wave %d cutoff %d level %d]", (int8_t)q[O_COARSE], (int8_t)q[O_FINE],
                   q[O_WAVE_BANK], q[O_WAVE] | q[O_WAVE + 1] << 8, q[O_CUTOFF], q[O_LEVEL]);
        }
        printf("\n");
    }
    if (ws_state != WS_OK) return 1;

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
        if (ws_active > most) most = ws_active;
        for (int i = 0; i < 32; i++) {
            /* dry: the main outputs and the multi-effect's inputs (the unit's MFX passes them on) */
            double l = sends ? bus[i][2] : bus[i][0] + bus[i][4], r = sends ? bus[i][3] : bus[i][1] + bus[i][5];
            short s[2] = { (short)lrint(l / 2147483648.0 * 32767), (short)lrint(r / 2147483648.0 * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f, most voices %d, active at end %d\n", peak, most, ws_active);
    return 0;
}
