/* Glue between the firmware and an instrument. Do not edit per instrument. */
#include "varios.h"
#include "remote_proto.h"

#define VA_STATUS_BLOCKS 689                /* the status line and va_service: about every 0.5 s */

#ifndef INSTRUMENT_NAME
#define INSTRUMENT_NAME "CUSTOM"
#endif
#ifndef INSTRUMENT_VERSION
#define INSTRUMENT_VERSION "0.1"
#endif

/* Boot splash (build.py repoints the firmware's splash strings here). */
const char splash_line1[] = INSTRUMENT_NAME;
const char splash_label[] = "Ver";
const char splash_version[] = INSTRUMENT_VERSION;

/* Written by hook.S before C runs, so they must not be in .bss (cleared on the first entry). */
#define VA_DATA __attribute__((section(".data")))
static int initialized VA_DATA;
uint32_t va_midi_queue VA_DATA;
uint32_t va_midi_consume VA_DATA;
uint32_t va_midi_ext VA_DATA;
/* set to 1 to have va_service() called at once instead of at the next status interval */
volatile uint32_t va_service_wake VA_DATA;
struct va_tx va_tx_midi, va_tx_status;

/* Optional debug monitor (sdk/monitor.c): sees every message first. */
int va_monitor_midi(const uint8_t *msg) __attribute__((weak));

int va_render_c(va_bus_t bus);
void va_midi_c(const uint8_t *msg);
int va_status_c(void);

/* Optional status line (LCD row 1, 16 characters), see varios.h. */
int instrument_status(char *line) __attribute__((weak));
char va_status_line[VA_STATUS_LEN + 1];
static uint32_t status_blocks;
volatile uint32_t va_blocks;            /* blocks rendered (sdk/fxchip.c waits on it) */

extern uint32_t __bss_start[], __bss_end[];

static void ensure_init(void)
{
    if (!initialized) {
        for (uint32_t *p = __bss_start; p < __bss_end; p++) *p = 0;
        instrument_init();
        initialized = 1;
    }
}

/* From hook.S, once per 32-frame block, after the Roland engine has filled the bus.
 * Returns 1 when hook.S should wake the splash task for a status-line update. */
int va_render_c(va_bus_t bus)
{
    ensure_init();
    instrument_render(bus);
    va_blocks++;
    if (instrument_status && (++status_blocks >= VA_STATUS_BLOCKS || va_service_wake)) {
        status_blocks = 0;
        va_service_wake = 0;
        return 1;
    }
    return 0;
}

/* From hook.S in the splash task. Returns 1 if va_status_line holds a line to show. */
int va_status_c(void)
{
    ensure_init();                       /* also clears va_tx_status before hook.S looks at it */
    if (!instrument_status) return 0;
    int i;
    for (i = 0; i < VA_STATUS_LEN; i++) va_status_line[i] = ' ';
    va_status_line[VA_STATUS_LEN] = 0;
    if (!instrument_status(va_status_line)) return 0;
    for (i = 0; i < VA_STATUS_LEN; i++) if (!va_status_line[i]) va_status_line[i] = ' ';
    va_status_line[VA_STATUS_LEN] = 0;
    return 1;
}

/* Remote protocol (sdk/remote.c, optional): hands it a SysEx as the firmware delivers it and queues the
 * reply. Returns 1 if the message was one of ours. */
int va_remote_handle(const uint8_t *in, int n, uint8_t *out) __attribute__((weak));

int va_remote_midi(const uint8_t *msg)
{
    static struct { uint32_t len; uint8_t data[VSR_MAX_REPLY]; } reply;
    if (!va_remote_handle || msg[0] != 0x01 || va_midi_ext < 0x8C000000u || va_midi_ext >= 0x8FFFFFF0u) return 0;
    const struct va_sysex *s = (const struct va_sysex *)(uintptr_t)va_midi_ext;
    if (s->len >= 0x8C000000u && s->len < 0x8FFFFFF0u) s = (const struct va_sysex *)(uintptr_t)s->len;
    int n = va_remote_handle(s->data, (int)s->len, reply.data);
    if (!n) return 0;
    reply.len = (uint32_t)n;
    va_tx_midi.cable = 0;
    va_tx_midi.sysex = (struct va_sysex *)(void *)&reply;
    va_tx_midi.pending = 1;
    return 1;
}

void va_tempo_clock(uint8_t status) __attribute__((weak));

/* From hook.S, for every MIDI message read by the RXMI task, before the firmware handles it. */
void va_midi_c(const uint8_t *msg)
{
    ensure_init();
    if (va_monitor_midi && va_monitor_midi(msg)) {
        va_midi_consume = 1;
        return;
    }
    if (msg[0] >= 0xF8) {                   /* MIDI clock, start, stop */
        if (va_tempo_clock) va_tempo_clock(msg[0]);
        return;
    }
    instrument_midi(msg);
}
