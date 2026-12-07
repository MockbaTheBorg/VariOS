/* Panel simulation: prints the LCD after each action. usage: VA_ROOT=<folder> uitest < script
 * script lines: boot | menu | enter | exit | left | right | turn N | knob 1..3 V | wait MS | midi s d1 d2 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "loader.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern char lcd[2][17];
extern uint32_t now_ms;
void instrument_panel(uint32_t raw);
void instrument_panel_flush(void);
void va_service(void);

static void run(int ms)
{
    va_bus_t bus;
    for (int t = 0; t < ms; t += 50) {
        now_ms += 50;
        for (int b = 0; b < 69; b++) instrument_render(bus);
        if (va_service_wake || now_ms % 500 == 0) { va_service_wake = 0; va_service(); }
    }
}

static void raw(uint32_t cmd, uint32_t a, uint32_t b, uint32_t c)
{
    instrument_panel(c << 24 | b << 16 | a << 8 | cmd);
    instrument_panel_flush();
}

int main(void)
{
    char line[128];
    instrument_init();
    now_ms = 1000;
    while (fgets(line, sizeof line, stdin)) {
        char w[16] = "";
        int x = 0, y = 0, z = 0;
        sscanf(line, "%15s %i %i %i", w, &x, &y, &z);
        if (!w[0]) continue;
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
            uint8_t m[4] = { (uint8_t)s, (uint8_t)d1, (uint8_t)d2, 0 };
            instrument_midi(m);
        }
        run(100);
        line[strcspn(line, "\n")] = 0;
        printf("%-14s |%-16s|%-16s|\n", line, lcd[0], lcd[1]);
    }
    return 0;
}
