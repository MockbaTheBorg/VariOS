/* See vs_alsa.h */
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <time.h>
#include <alsa/asoundlib.h>
#include "vs_alsa.h"

#define SYSEX_MAX 1024
#define SOURCES   8

struct vs_alsa {
    snd_seq_t *seq;
    int port, in_port, fd, connected;
    int queue;                      /* for vs_alsa_short_at(); -1 = none */
    uint64_t queue_start;           /* monotonic microseconds when it started */
    snd_seq_addr_t dest;
    char match[64];
    struct { char name[64]; snd_seq_addr_t addr; int connected, warned; } from[SOURCES];
    int nfrom;
    void (*sysex)(void *, const uint8_t *, int);
    void (*input)(void *, int, int, int);
    void *user;
    uint8_t buf[SYSEX_MAX];
    int n;
};

struct vs_alsa *vs_alsa_open(const char *client_name, const char *match,
                             void (*sysex)(void *, const uint8_t *, int),
                             void (*input)(void *, int, int, int), void *user)
{
    struct vs_alsa *a = calloc(1, sizeof *a);
    if (!a) return 0;
    if (snd_seq_open(&a->seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) { free(a); return 0; }
    snd_seq_set_client_name(a->seq, client_name);
    a->port = snd_seq_create_simple_port(a->seq, "control",
        SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    a->in_port = snd_seq_create_simple_port(a->seq, "midi in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    struct pollfd p;
    if (a->port < 0 || a->in_port < 0 || snd_seq_poll_descriptors(a->seq, &p, 1, POLLIN) != 1) { vs_alsa_close(a); return 0; }
    a->fd = p.fd;
    a->queue = snd_seq_alloc_named_queue(a->seq, "sequencer");
    if (a->queue >= 0) {
        struct timespec t;
        snd_seq_start_queue(a->seq, a->queue, 0);
        snd_seq_drain_output(a->seq);
        clock_gettime(CLOCK_MONOTONIC, &t);
        a->queue_start = (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
    }
    snprintf(a->match, sizeof a->match, "%s", match);
    a->sysex = sysex;
    a->input = input;
    a->user = user;
    return a;
}

void vs_alsa_close(struct vs_alsa *a)
{
    if (!a) return;
    snd_seq_close(a->seq);
    free(a);
}

int vs_alsa_fd(const struct vs_alsa *a) { return a->fd; }

int vs_alsa_from(struct vs_alsa *a, const char *source)
{
    if (a->nfrom == SOURCES) return 0;
    snprintf(a->from[a->nfrom++].name, sizeof a->from[0].name, "%s", source);
    return 1;
}

int vs_alsa_list(void)
{
    snd_seq_t *seq;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, 0) < 0) return 0;
    snd_seq_client_info_t *c;
    snd_seq_port_info_t *p;
    snd_seq_client_info_alloca(&c);
    snd_seq_port_info_alloca(&p);
    printf("MIDI sources you can pass to --midi-from:\n");
    snd_seq_client_info_set_client(c, -1);
    while (snd_seq_query_next_client(seq, c) >= 0) {
        int id = snd_seq_client_info_get_client(c);
        snd_seq_port_info_set_client(p, id);
        snd_seq_port_info_set_port(p, -1);
        while (snd_seq_query_next_port(seq, p) >= 0) {
            unsigned need = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
            if ((snd_seq_port_info_get_capability(p) & need) != need) continue;
            printf("  %3d:%-2d %s / %s\n", id, snd_seq_port_info_get_port(p), snd_seq_client_info_get_name(c),
                   snd_seq_port_info_get_name(p));
        }
    }
    snd_seq_close(seq);
    return 1;
}

/* the sources of vs_alsa_from(): a keyboard plugged in later, or again, gets connected too */
static void check_sources(struct vs_alsa *a)
{
    snd_seq_port_info_t *p;
    snd_seq_port_info_alloca(&p);
    for (int i = 0; i < a->nfrom; i++) {
        typeof(a->from[0]) *f = &a->from[i];
        if (f->connected && snd_seq_get_any_port_info(a->seq, f->addr.client, f->addr.port, p) >= 0) continue;
        f->connected = 0;
        int r = -1;
        if (snd_seq_parse_address(a->seq, &f->addr, f->name) >= 0) {
            r = snd_seq_connect_from(a->seq, a->in_port, f->addr.client, f->addr.port);
            if (r == -EBUSY) r = 0;                                 /* connected already, by aconnect */
        }
        if (r >= 0) {
            f->connected = 1;
            f->warned = 0;
            fprintf(stderr, "MIDI in from %s (%d:%d)\n", f->name, f->addr.client, f->addr.port);
        } else if (!f->warned) {
            f->warned = 1;
            fprintf(stderr, "MIDI source %s not found (yet): see --midi-list\n", f->name);
        }
    }
}

static int find(struct vs_alsa *a, snd_seq_addr_t *out)
{
    snd_seq_client_info_t *c;
    snd_seq_port_info_t *p;
    snd_seq_client_info_alloca(&c);
    snd_seq_port_info_alloca(&p);
    snd_seq_client_info_set_client(c, -1);
    while (snd_seq_query_next_client(a->seq, c) >= 0) {
        int id = snd_seq_client_info_get_client(c);
        if (id == snd_seq_client_id(a->seq)) continue;
        snd_seq_port_info_set_client(p, id);
        snd_seq_port_info_set_port(p, -1);
        while (snd_seq_query_next_port(a->seq, p) >= 0) {
            unsigned need = SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_SUBS_WRITE;
            if ((snd_seq_port_info_get_capability(p) & need) != need) continue;
            if (!strstr(snd_seq_port_info_get_name(p), a->match)) continue;
            *out = *snd_seq_port_info_get_addr(p);
            return 1;
        }
    }
    return 0;
}

int vs_alsa_check(struct vs_alsa *a)
{
    check_sources(a);
    if (a->connected) {
        snd_seq_port_info_t *p;
        snd_seq_port_info_alloca(&p);
        if (snd_seq_get_any_port_info(a->seq, a->dest.client, a->dest.port, p) >= 0 &&
            strstr(snd_seq_port_info_get_name(p), a->match)) return 1;
        a->connected = 0;
    }
    if (!find(a, &a->dest)) return 0;
    if (snd_seq_connect_to(a->seq, a->port, a->dest.client, a->dest.port) < 0) return 0;
    if (snd_seq_connect_from(a->seq, a->port, a->dest.client, a->dest.port) < 0) {
        snd_seq_disconnect_to(a->seq, a->port, a->dest.client, a->dest.port);
        return 0;
    }
    a->n = 0;
    a->connected = 1;
    return 1;
}

void vs_alsa_read(struct vs_alsa *a)
{
    snd_seq_event_t *ev;
    int r;
    while ((r = snd_seq_event_input(a->seq, &ev)) >= 0 || r == -ENOSPC) {
        if (r < 0) continue;
        if (ev->dest.port == a->in_port) {                          /* a keyboard: channel messages only */
            const snd_seq_ev_note_t *n = &ev->data.note;
            const snd_seq_ev_ctrl_t *c = &ev->data.control;
            if (!a->input) continue;
            switch (ev->type) {
            case SND_SEQ_EVENT_NOTEON:     a->input(a->user, 0x90 | n->channel, n->note, n->velocity); break;
            case SND_SEQ_EVENT_NOTEOFF:    a->input(a->user, 0x80 | n->channel, n->note, n->velocity); break;
            case SND_SEQ_EVENT_KEYPRESS:   a->input(a->user, 0xA0 | n->channel, n->note, n->velocity); break;
            case SND_SEQ_EVENT_CONTROLLER: a->input(a->user, 0xB0 | c->channel, c->param & 127, c->value & 127); break;
            case SND_SEQ_EVENT_PGMCHANGE:  a->input(a->user, 0xC0 | c->channel, c->value & 127, 0); break;
            case SND_SEQ_EVENT_CHANPRESS:  a->input(a->user, 0xD0 | c->channel, c->value & 127, 0); break;
            case SND_SEQ_EVENT_PITCHBEND: {
                int v = c->value + 8192;
                v = v < 0 ? 0 : v > 16383 ? 16383 : v;
                a->input(a->user, 0xE0 | c->channel, v & 127, v >> 7);
                break;
            }
            }
            continue;
        }
        if (ev->type != SND_SEQ_EVENT_SYSEX) continue;
        const uint8_t *d = ev->data.ext.ptr;
        for (unsigned i = 0; i < ev->data.ext.len; i++) {       /* long messages arrive in pieces */
            if (d[i] == 0xF0) a->n = 0;
            if (a->n < SYSEX_MAX) a->buf[a->n++] = d[i];
            if (d[i] == 0xF7) {
                if (a->n > 1 && a->buf[0] == 0xF0 && a->sysex) a->sysex(a->user, a->buf, a->n);
                a->n = 0;
            }
        }
    }
}

static void output(struct vs_alsa *a, snd_seq_event_t *ev)
{
    snd_seq_ev_set_source(ev, a->port);
    snd_seq_ev_set_dest(ev, a->dest.client, a->dest.port);
    snd_seq_ev_set_direct(ev);
    snd_seq_event_output_direct(a->seq, ev);                    /* a lost request is repeated by vs_client */
}

void vs_alsa_send(struct vs_alsa *a, const uint8_t *msg, int n)
{
    if (!a->connected) return;
    snd_seq_event_t ev;
    snd_seq_ev_clear(&ev);
    snd_seq_ev_set_sysex(&ev, (unsigned)n, (void *)msg);
    output(a, &ev);
}

/* a channel message as an event; 0 = not one */
static int channel_event(snd_seq_event_t *ev, int status, int d1, int d2)
{
    snd_seq_ev_clear(ev);
    int ch = status & 15;
    switch (status & 0xF0) {
    case 0x90: snd_seq_ev_set_noteon(ev, ch, d1, d2); break;
    case 0x80: snd_seq_ev_set_noteoff(ev, ch, d1, d2); break;
    case 0xA0: snd_seq_ev_set_keypress(ev, ch, d1, d2); break;
    case 0xB0: snd_seq_ev_set_controller(ev, ch, d1, d2); break;
    case 0xC0: snd_seq_ev_set_pgmchange(ev, ch, d1); break;
    case 0xD0: snd_seq_ev_set_chanpress(ev, ch, d1); break;
    case 0xE0: snd_seq_ev_set_pitchbend(ev, ch, (d2 << 7 | d1) - 8192); break;
    default: return 0;
    }
    return 1;
}

void vs_alsa_short(struct vs_alsa *a, int status, int d1, int d2)
{
    snd_seq_event_t ev;
    if (a->connected && channel_event(&ev, status, d1, d2)) output(a, &ev);
}

void vs_alsa_short_at(struct vs_alsa *a, uint64_t at, int status, int d1, int d2)
{
    snd_seq_event_t ev;
    if (!a->connected || !channel_event(&ev, status, d1, d2)) return;
    if (a->queue < 0 || at <= a->queue_start) { output(a, &ev); return; }
    uint64_t t = at - a->queue_start;
    snd_seq_real_time_t rt = { (unsigned)(t / 1000000u), (unsigned)(t % 1000000u * 1000u) };
    snd_seq_ev_set_source(&ev, a->port);
    snd_seq_ev_set_dest(&ev, a->dest.client, a->dest.port);
    snd_seq_ev_schedule_real(&ev, a->queue, 0, &rt);
    snd_seq_event_output_direct(a->seq, &ev);           /* a time already past is sent at once by ALSA */
}

void vs_alsa_drop(struct vs_alsa *a)
{
    if (a->queue < 0) return;
    snd_seq_remove_events_t *r;
    snd_seq_remove_events_alloca(&r);
    snd_seq_remove_events_set_condition(r, SND_SEQ_REMOVE_OUTPUT);
    snd_seq_remove_events_set_queue(r, a->queue);
    snd_seq_remove_events(a->seq, r);
}
