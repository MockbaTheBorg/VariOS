/* The whole instrument on the PC, driven by a script on stdin. VA_ROOT = the "card".
 *   boot | menu | enter | exit | left | right | turn N | knob K V | wait MS
 *   midi ss d1 d2 | sysex FILE | load NAME | voice N | store SLOT | info
 *   play KEY VEL MS   (note on, render, note off, render; prints peak and RMS)
 *   set CC VALUE      (a parameter by its controller number, as the PC program sets it)
 *   hold CH KEY       (note on on channel CH, render 200 ms: peaks left / right and sounding voices per part)
 *   release CH KEY
 *   sweep             (every voice of the bank: plays a chord, reports silent / broken ones) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "moddx7.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern char lcd[2][17];
extern uint32_t now_ms;
void instrument_panel(uint32_t raw);
void instrument_panel_flush(void);
void va_service(void);

static double peak, peak_r, sum2;
static long frames;

static void render(int blocks)
{
    static uint32_t n;
    va_bus_t bus;
    for (int b = 0; b < blocks; b++) {
        instrument_render(bus);
        for (int i = 0; i < 32; i++) {
            double l = bus[i][0] / 1073741824.0;
            if (!isfinite(l) || fabs(l) > 1.001) { printf("BAD SAMPLE %f\n", l); exit(1); }
            if (fabs(l) > peak) peak = fabs(l);
            if (fabs(bus[i][1] / 1073741824.0) > peak_r) peak_r = fabs(bus[i][1] / 1073741824.0);
            sum2 += l * l;
            frames++;
        }
        if (++n % 69 == 0) now_ms += 50;
    }
}

static void run(int ms)
{
    for (int t = 0; t < ms; t += 50) {
        render(69);
        if (va_service_wake || now_ms % 500 < 50) { va_service_wake = 0; va_service(); }
    }
}

static void midi(unsigned s, unsigned a, unsigned b)
{
    uint8_t m[4] = { (uint8_t)s, (uint8_t)a, (uint8_t)b, 0 };
    instrument_midi(m);
}

static void raw(uint32_t cmd, uint32_t a, uint32_t b, uint32_t c)
{
    instrument_panel(c << 24 | b << 16 | a << 8 | cmd);
    instrument_panel_flush();
}

static void measure(int key, int vel, int ms)
{
    peak = sum2 = 0;
    frames = 0;
    midi(0x90, (unsigned)key, (unsigned)vel);
    render(ms * 1378 / 1000);
    midi(0x80, (unsigned)key, 0);
    render(300);
}

int main(void)
{
    char line[256];
    instrument_init();
    now_ms = 1000;
    while (fgets(line, sizeof line, stdin)) {
        char w[16] = "", arg[128] = "";
        int x = 0, y = 0, z = 0, quiet = 0;
        sscanf(line, "%15s %i %i %i", w, &x, &y, &z);
        sscanf(line, "%*s %127[^\n]", arg);
        if (!w[0] || w[0] == '#') continue;
        now_ms += 300;
        if (!strcmp(w, "boot")) run(7000);
        else if (!strcmp(w, "menu")) { raw(0x91, 0, 0, 0); raw(0x90, 0, 0, 0); }
        else if (!strcmp(w, "enter")) { raw(0x91, 0, 3, 0); raw(0x90, 0, 3, 0); }
        else if (!strcmp(w, "exit")) { raw(0x91, 0, 1, 0); raw(0x90, 0, 1, 0); }
        else if (!strcmp(w, "left")) { raw(0x91, 1, 0, 0); raw(0x90, 1, 0, 0); }
        else if (!strcmp(w, "right")) { raw(0x91, 1, 1, 0); raw(0x90, 1, 1, 0); }
        else if (!strcmp(w, "turn")) for (int i = 0; i < abs(x); i++) raw(0x95, 0, x > 0 ? 1 : 15, x > 0 ? 0 : 15);
        else if (!strcmp(w, "knob")) raw(0x94, (uint32_t)(x + 1) << 3, (uint32_t)y & 63, (uint32_t)y >> 6);
        else if (!strcmp(w, "wait")) run(x);
        else if (!strcmp(w, "midi")) {
            unsigned s = 0, d1 = 0, d2 = 0;
            sscanf(line, "%*s %x %u %u", &s, &d1, &d2);
            midi(s, d1, d2);
        } else if (!strcmp(w, "sysex")) {
            static uint8_t b[8192];
            FILE *f = fopen(arg, "rb");
            if (!f) { printf("no file %s\n", arg); return 1; }
            int n = (int)fread(b, 1, sizeof b, f);
            fclose(f);
            dy_sysex(b, n);
        } else if (!strcmp(w, "load")) {
            int e = -1;
            for (int i = 0; i < dy_nentries; i++) if (!strcmp(dy_entries[i].name, arg)) e = i;
            if (e < 0) { printf("no entry %s\n", arg); return 1; }
            dy_request_entry(e);
            va_service();
        } else if (!strcmp(w, "voice")) dy_select(x);
        else if (!strcmp(w, "store")) { dy_request_store(x); va_service(); }
        else if (!strcmp(w, "info")) {
            char name[11];
            dy_voice_name(dy_voice[DY_EDIT] + DXV_NAME, name);
            printf("info: file %s voice %d/%d \"%s\" alg %d state %d store %d entries %d\n", dy_file, dy_preset[DY_EDIT] + 1,
                   dy_npresets, name, dy_voice[DY_EDIT][DXV_ALG] + 1, dy_state, dy_store_state, dy_nentries);
        } else if (!strcmp(w, "set")) {
            for (int p = 0; p < NPARAM; p++) if (dy_params[p].cc == x) dy_set(p, y);
        } else if (!strcmp(w, "hold") || !strcmp(w, "release")) {
            int on = w[0] == 'h';
            midi((unsigned)((on ? 0x90 : 0x80) | x), (unsigned)y, on ? 100u : 0u);
            peak = peak_r = 0;
            render(on ? 276 : 2000);
            printf("%s %d %d: left %.4f right %.4f voices %d\n", w, x, y, peak, peak_r, dy_active);
            quiet = 1;
        } else if (!strcmp(w, "play")) {
            measure(x, y, z);
            printf("play %d %d: peak %.4f rms %.5f active after %d\n", x, y, peak, sqrt(sum2 / (double)frames), dy_active);
            quiet = 1;
        } else if (!strcmp(w, "sweep")) {
            int silent = 0;
            double top = 0;
            for (int p = 0; p < dy_npresets; p++) {
                dy_select(p);
                render(2);
                peak = 0;
                for (int k = 0; k < 4; k++) midi(0x90, (unsigned)(48 + 7 * k), 100);
                render(1378);
                for (int k = 0; k < 4; k++) midi(0x80, (unsigned)(48 + 7 * k), 0);
                render(200);
                if (peak < 0.002) silent++;
                if (peak > top) top = peak;
            }
            printf("sweep %s: %d voices, %d silent, loudest %.3f\n", dy_file, dy_npresets, silent, top);
            quiet = 1;
        }
        if (!strcmp(w, "sweep") || !strcmp(w, "info") || quiet) continue;
        run(100);
        line[strcspn(line, "\n")] = 0;
        printf("%-18.18s |%-16s|%-16s|\n", line, lcd[0], lcd[1]);
    }
    return 0;
}
