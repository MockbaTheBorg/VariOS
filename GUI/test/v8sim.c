/* A VariOS-8 on the PC, as a virtual MIDI port "VariOS MIDI (sim)": for trying build/varios without the
 * unit. It answers the VariOS-8 exclusive messages (v8emu.c) and makes no sound. SIM_LOG=1 prints what arrives. */
#include <stdio.h>
#include <stdlib.h>
#include <poll.h>
#include <alsa/asoundlib.h>
#include "v8emu.h"

static snd_seq_t *seq;
static int port;
static struct v8 unit;

static void reply(void *user, const uint8_t *m, int n)
{
    (void)user;
    snd_seq_event_t r;
    snd_seq_ev_clear(&r);
    snd_seq_ev_set_sysex(&r, (unsigned)n, (void *)m);
    snd_seq_ev_set_source(&r, port);
    snd_seq_ev_set_subs(&r);
    snd_seq_ev_set_direct(&r);
    snd_seq_event_output_direct(seq, &r);
}

int main(void)
{
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) {
        fprintf(stderr, "cannot open the ALSA sequencer\n");
        return 1;
    }
    snd_seq_set_client_name(seq, "VariOS-8-sim");
    port = snd_seq_create_simple_port(seq, "VariOS MIDI (sim)",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (getenv("SIM_303")) v8_init_303(&unit);              /* SIM_303=1: a VariOS 303 */
    else v8_init(&unit);
    printf("simulated %s on port \"VariOS MIDI (sim)\" (no sound); Ctrl-C ends it\n", unit.tb303 ? "VariOS 303" : "VariOS-8");
    fflush(stdout);
    static uint8_t in[1024];
    int n = 0, log = getenv("SIM_LOG") != 0;
    for (;;) {
        snd_seq_event_t *ev;
        if (snd_seq_event_input(seq, &ev) < 0) continue;
        uint8_t m[3];
        switch (ev->type) {
        case SND_SEQ_EVENT_CONTROLLER:
            m[0] = (uint8_t)(0xB0 | ev->data.control.channel); m[1] = (uint8_t)ev->data.control.param;
            m[2] = (uint8_t)ev->data.control.value;
            v8_midi(&unit, m, 3, reply, 0);
            if (log) printf("cc %u %u\n", m[1], m[2]);
            break;
        case SND_SEQ_EVENT_PGMCHANGE:
            m[0] = (uint8_t)(0xC0 | ev->data.control.channel); m[1] = (uint8_t)ev->data.control.value;
            v8_midi(&unit, m, 2, reply, 0);
            if (log) printf("program %u\n", m[1]);
            break;
        case SND_SEQ_EVENT_SYSEX: {
            const uint8_t *d = ev->data.ext.ptr;
            for (unsigned i = 0; i < ev->data.ext.len; i++) {
                if (d[i] == 0xF0) n = 0;
                if (n < (int)sizeof in) in[n++] = d[i];
                if (d[i] != 0xF7) continue;
                int w = unit.writes;
                v8_midi(&unit, in, n, reply, 0);
                if (log && unit.writes != w) printf("DT1 %02X-%02X-%02X-%02X, %d bytes\n", in[7], in[8], in[9], in[10], n - 13);
                n = 0;
            }
            break;
        }
        }
        if (log) fflush(stdout);
    }
}
