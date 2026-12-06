/* A VariOS instrument on the PC, as a virtual MIDI port "VariOS MIDI (sim)": for trying the PC programs
 * without the unit. It answers the remote protocol and plays notes into the engine, but makes no sound.
 * Link with the instrument's sources and hostfw.c (see an instrument's `make sim`). The user bank is read
 * and written in the current directory. */
#include <stdio.h>
#include <stdlib.h>
#include <poll.h>
#include <time.h>
#include <alsa/asoundlib.h>
#include "varios.h"
#include "remote.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;
volatile uint32_t va_service_wake;
extern uint32_t now_ms;                 /* hostfw.c: the firmware tick */
void va_service(void);

static uint64_t clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}

int main(void)
{
    snd_seq_t *seq;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) {
        fprintf(stderr, "cannot open the ALSA sequencer\n");
        return 1;
    }
    snd_seq_set_client_name(seq, "VariOS-sim");
    int port = snd_seq_create_simple_port(seq, "VariOS MIDI (sim)",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    instrument_init();
    printf("simulated unit on port \"VariOS MIDI (sim)\" (no sound); Ctrl-C ends it\n");
    fflush(stdout);
    uint64_t service = 0, rendered = clock_ms();
    static uint8_t in[1024], out[VSR_MAX_REPLY];
    int n = 0;
    for (;;) {
        struct pollfd p;
        snd_seq_poll_descriptors(seq, &p, 1, POLLIN);
        poll(&p, 1, 5);
        uint64_t t = clock_ms();
        now_ms = (uint32_t)t;
        for (int k = 0; rendered < t && k < 100; k++, rendered++) {     /* about one block per millisecond */
            va_bus_t bus = { { 0 } };
            instrument_render(bus);
        }
        if (t - service >= 500 || va_service_wake) { va_service_wake = 0; service = t; va_service(); }
        snd_seq_event_t *ev;
        while (snd_seq_event_input(seq, &ev) >= 0) {
            uint8_t m[4] = { 0 };
            int ch = ev->data.note.channel;
            switch (ev->type) {
            case SND_SEQ_EVENT_NOTEON:  m[0] = (uint8_t)(0x90 | ch); m[1] = ev->data.note.note; m[2] = ev->data.note.velocity; break;
            case SND_SEQ_EVENT_NOTEOFF: m[0] = (uint8_t)(0x80 | ch); m[1] = ev->data.note.note; break;
            case SND_SEQ_EVENT_CONTROLLER: m[0] = (uint8_t)(0xB0 | ev->data.control.channel); m[1] = (uint8_t)ev->data.control.param; m[2] = (uint8_t)ev->data.control.value; break;
            case SND_SEQ_EVENT_PGMCHANGE: m[0] = (uint8_t)(0xC0 | ev->data.control.channel); m[1] = (uint8_t)ev->data.control.value; break;
            case SND_SEQ_EVENT_SYSEX: {
                const uint8_t *d = ev->data.ext.ptr;
                for (unsigned i = 0; i < ev->data.ext.len; i++) {
                    if (d[i] == 0xF0) n = 0;
                    if (n < (int)sizeof in) in[n++] = d[i];
                    if (d[i] != 0xF7) continue;
                    int len = va_remote_handle(in, n, out);
                    n = 0;
                    if (!len) continue;
                    snd_seq_event_t r;
                    snd_seq_ev_clear(&r);
                    snd_seq_ev_set_sysex(&r, (unsigned)len, out);
                    snd_seq_ev_set_source(&r, port);
                    snd_seq_ev_set_subs(&r);
                    snd_seq_ev_set_direct(&r);
                    snd_seq_event_output_direct(seq, &r);
                }
                break;
            }
            }
            if (m[0]) {
                instrument_midi(m);
                if (getenv("SIM_LOG")) { printf("midi %02X %u %u\n", m[0], m[1], m[2]); fflush(stdout); }
            }
        }
    }
}
