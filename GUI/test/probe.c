/* Reads the synth like the app does and prints its patch and selected parameters.
 * usage: probe port-match cc...        (output: "slot N name X edited E", "ccN V" lines, then the LCD) */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "vs_alsa.h"
#include "vs_client.h"

static struct vs_client *cl;
static uint64_t now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u; }
static void send(void *a, const uint8_t *m, int n) { vs_alsa_send(a, m, n); }
static void got(void *u, const uint8_t *m, int n) { (void)u; vs_client_input(cl, m, n, now()); }

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    struct vs_alsa *a = vs_alsa_open("VariOS probe", argv[1], got, 0, 0);
    if (!a || !vs_alsa_check(a)) { fprintf(stderr, "no port\n"); return 1; }
    struct vs_io io = { send, 0, a };
    cl = vs_client_new(&io);
    for (uint64_t end = now() + 10000; !vs_client_ready(cl);) {
        struct pollfd p = { vs_alsa_fd(a), POLLIN, 0 };
        poll(&p, 1, 5);
        vs_alsa_read(a);
        vs_client_tick(cl, now());
        if (now() > end) { fprintf(stderr, "no answer\n"); return 1; }
    }
    const struct vs_state *s = vs_client_state(cl);
    printf("slot %d name %s edited %d\n", s->slot, s->name, s->edited);
    for (int i = 2; i < argc; i++)             /* "cc=value" sets a parameter */
        if (strchr(argv[i], '=')) {
            for (int q = 0; q < vs_client_synth(cl)->nparams; q++)
                if (vs_client_synth(cl)->param[q].cc == atoi(argv[i])) vs_client_set(cl, q, atoi(strchr(argv[i], '=') + 1));
            for (uint64_t end = now() + 500; now() < end;) {
                struct pollfd p = { vs_alsa_fd(a), POLLIN, 0 };
                poll(&p, 1, 5);
                vs_alsa_read(a);
                vs_client_tick(cl, now());
            }
        }
    for (int i = 2; i < argc; i++)
        for (int q = 0; q < vs_client_synth(cl)->nparams; q++)
            if (vs_client_synth(cl)->param[q].cc == atoi(argv[i])) printf("cc%s %d\n", argv[i], vs_client_value(cl, q));
    for (uint64_t end = now() + 1000; !vs_client_lcd(cl)->known && now() < end;) {
        struct pollfd p = { vs_alsa_fd(a), POLLIN, 0 };
        poll(&p, 1, 5);
        vs_alsa_read(a);
        vs_client_tick(cl, now());
    }
    const struct vs_lcd *l = vs_client_lcd(cl);
    if (l->known > 0) printf("lcd |%.16s|\nlcd |%.16s| cursor %d at %d,%d\n", l->text[0], l->text[1], l->cursor, l->col, l->row);
    vs_client_free(cl);
    vs_alsa_close(a);
    return 0;
}
