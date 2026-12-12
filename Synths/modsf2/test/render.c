/* PC harness: loads a preset through the real loader and renders MIDI events to a WAV.
 *   VA_ROOT=<folder> render <file> <preset|-1> <out.wav> <blocks> [--noseek] [--all] < events
 * events: <block> <status hex> <data1> <data2>.   --all loads every preset in turn (robustness). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "varios.h"
#include "loader.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern int host_seek_broken;

static void report(const char *what)
{
    char name[MS_PRESET_NAME];
    int bank, program;
    ms_preset_name(ms_preset, name);
    ms_preset_number(ms_preset, &bank, &program);
    printf("%s: state %d%s%s, preset %d/%d %03d:%03d \"%s\", regions %d, memory %.2f MB\n", what, ms_state,
           ms_state == MS_ERROR ? " " : "", ms_state == MS_ERROR ? ms_error : "", ms_preset, ms_npresets, bank,
           program, name, ms_nregions, ms_used_bytes / 1048576.0);
}

static int interrupt_left;
static void interrupt(void)                     /* a request that loads nothing, while loading */
{
    if (interrupt_left > 0) { interrupt_left--; ms_request_dir("B:\\"); }
}

int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: render file preset out.wav blocks\n"); return 2; }
    int preset = atoi(argv[2]), all = 0;
    long blocks = atol(argv[4]);
    for (int i = 5; i < argc; i++) {
        if (!strcmp(argv[i], "--noseek")) host_seek_broken = 1;
        if (!strcmp(argv[i], "--all")) all = 1;
        if (!strcmp(argv[i], "--interrupt")) interrupt_left = 1;
    }
    instrument_init();
    if (interrupt_left) ms_set_progress_hook(interrupt);
    int n = (int)strlen(argv[1]);                  /* the browser stays in X:\SF2\ and X:\SFZ\ */
    ms_request_dir(n > 4 && !strcasecmp(argv[1] + n - 4, ".sf2") ? "B:\\SF2\\" : "B:\\SFZ\\");
    ms_service();
    int entry = -1;
    for (int i = 0; i < ms_nentries; i++) if (!strcmp(ms_entries[i].name, argv[1])) entry = i;
    if (entry < 0) { printf("no entry %s (%d entries)\n", argv[1], ms_nentries); return 1; }
    ms_request_entry(entry);
    ms_service();
    if (preset >= 0 && ms_npresets > 1) { ms_request_preset(preset); ms_service(); }
    if (all) {
        int errors = 0, most = 0;
        double mb = 0;
        for (int p = 0; p < ms_npresets; p++) {
            ms_request_preset(p);
            ms_service();
            if (ms_state != MS_OK) { errors++; report("failed"); }
            else {                              /* play it: every key region at least once */
                for (int k = 12; k < 120; k += 7) {
                    uint8_t on[3] = { 0x90, (uint8_t)k, (uint8_t)(1 + (k * 11) % 127) };
                    instrument_midi(on);
                    va_bus_t bus;
                    for (int b = 0; b < 40; b++) {
                        instrument_render(bus);
                        for (int i = 0; i < 32; i++)
                            if (!isfinite(bus[i][0]) || !isfinite(bus[i][1])) { printf("non-finite\n"); return 1; }
                    }
                    on[0] = 0x80;
                    instrument_midi(on);
                }
            }
            if (ms_nregions > most) most = ms_nregions;
            if (ms_used_bytes / 1048576.0 > mb) mb = ms_used_bytes / 1048576.0;
        }
        printf("%d presets, %d errors, most regions %d, most memory %.1f MB\n", ms_npresets, errors, most, mb);
        return 0;
    }
    report("load");
    if (ms_state != MS_OK) return 1;

    FILE *f = fopen(argv[3], "wb");
    uint32_t data = (uint32_t)blocks * 32 * 4;
    uint32_t hdr[11] = { 0x46464952, 36 + data, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 44100 * 4, 0x00100004,
                         0x61746164, data };
    fwrite(hdr, 4, 11, f);
    long at = -1;
    unsigned st = 0, d1 = 0, d2 = 0;
    double peak = 0;
    int bad = 0, most = 0;
    if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
    for (long b = 0; b < blocks; b++) {
        while (at >= 0 && at <= b) {
            uint8_t m[4] = { (uint8_t)st, (uint8_t)d1, (uint8_t)d2, 0 };
            instrument_midi(m);
            if (va_service_wake) { va_service_wake = 0; ms_service(); report("midi"); }
            if (scanf("%ld %x %u %u", &at, &st, &d1, &d2) != 4) at = -1;
        }
        va_bus_t bus;
        instrument_render(bus);
        if (ms_active > most) most = ms_active;
        for (int i = 0; i < 32; i++) {
            double l = bus[i][0] / 2147483648.0, r = bus[i][1] / 2147483648.0;
            if (!isfinite(l) || !isfinite(r)) bad++, l = r = 0;
            if (fabs(l) > peak) peak = fabs(l);
            if (fabs(r) > peak) peak = fabs(r);
            short s[2] = { (short)lrint(l * 32767), (short)lrint(r * 32767) };
            fwrite(s, 2, 2, f);
        }
    }
    fclose(f);
    printf("peak %.4f, non-finite %d, most voices %d, active at end %d\n", peak, bad, most, ms_active);
    return bad != 0;
}
