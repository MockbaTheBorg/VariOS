/* PROXY on the PC, as a virtual MIDI port "VariOS MIDI (sim)": the unit's own file service (sdk/files.c) on the
 * folder $VA_ROOT (default: the current folder) as card B:, for trying build/varios's file manager without the
 * unit. SIM_LOG=1 prints the requests. */
#include <stdio.h>
#include <stdlib.h>
#include <poll.h>
#include <alsa/asoundlib.h>
#include <stdint.h>
#include "files_proto.h"
int va_files_handle(const uint8_t *in, int n, uint8_t *out);

static snd_seq_t *seq;
static int port;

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
    snd_seq_set_client_name(seq, "PROXY-sim");
    port = snd_seq_create_simple_port(seq, "VariOS MIDI (sim)",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    printf("simulated PROXY on port \"VariOS MIDI (sim)\" (no sound); Ctrl-C ends it\n");
    fflush(stdout);
    static uint8_t in[VSF_MAX_REQUEST], out[VSF_MAX_REPLY];
    int n = 0, log = getenv("SIM_LOG") != 0;
    for (;;) {
        snd_seq_event_t *ev;
        if (snd_seq_event_input(seq, &ev) < 0) continue;
        switch (ev->type) {
        case SND_SEQ_EVENT_SYSEX: {
            const uint8_t *d = ev->data.ext.ptr;
            for (unsigned i = 0; i < ev->data.ext.len; i++) {
                if (d[i] == 0xF0) n = 0;
                if (n < (int)sizeof in) in[n++] = d[i];
                if (d[i] != 0xF7) continue;
                int k = va_files_handle(in, n, out);
                if (k) reply(0, out, k);
                if (log && k) printf("request %d: status %d, %d bytes back\n", in[3], out[5], k);
                n = 0;
            }
            break;
        }
        }
        if (log) fflush(stdout);
    }
}
