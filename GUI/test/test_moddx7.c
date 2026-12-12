/* The PC library against Mod-DX7's firmware code, in one process: handshake, number-range parameters, the
 * folder and voice browser, editing an operator, saving the settings. Run in a folder that holds SYX/DX7/ with
 * Dexed's banks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "moddx7.h"
#include "remote.h"
#include "fx.h"
#include "vs_client.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
extern struct host_fx { int rev_type, rev_level, rev_on, rev_param[24], cho_type, cho_level, cho_rsend, cho_on,
                        cho_param[10], rev_commits, cho_commits, posts; } host_fx;
extern struct host_mfx { int type, force, n, value[32], on, level, csend, rsend, loads, switches, fail; } host_mfx;
void va_service(void);

static struct vs_client *cl;
static uint8_t reply[VSR_MAX_REPLY];
static int reply_n, drop_every, sent, longest;
static int events[32];
static uint64_t now = 1;
static int failures;
static float peak_main, peak_mfx;

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void send(void *u, const uint8_t *m, int n)
{
    (void)u;
    sent++;
    if (n > longest) longest = n;
    if (drop_every && sent % drop_every == 0) return;                       /* request lost */
    reply_n = va_remote_handle(m, n, reply);
    if (drop_every && sent % drop_every == 1) reply_n = 0;                  /* reply lost */
}
static void event(void *u, enum vs_event e, int arg) { (void)u; (void)arg; events[e]++; }

static void run(int ms)
{
    for (int t = 0; t < ms; t++) {
        now++;
        now_ms = (uint32_t)now;
        vs_client_tick(cl, now);
        for (int k = 0; k < 20 && reply_n; k++) {
            static uint8_t m[VSR_MAX_REPLY];
            int n = reply_n;
            memcpy(m, reply, (size_t)n);
            reply_n = 0;
            vs_client_input(cl, m, n, now);
        }
        if (now % 5 == 0) {
            va_bus_t bus = { { 0 } };
            instrument_render(bus);
            for (int i = 0; i < 32; i++) {
                if (bus[i][0] > peak_main) peak_main = bus[i][0];
                if (bus[i][4] > peak_mfx) peak_mfx = bus[i][4];
            }
        }
        if (va_service_wake || now % 500 == 0) { va_service_wake = 0; va_service(); }
    }
}

static int param(int cc)
{
    const struct vs_synth *s = vs_client_synth(cl);
    for (int p = 0; p < s->nparams; p++) if (s->param[p].cc == cc) return p;
    return -1;
}

static int entry(const char *name)
{
    const struct vs_browser *b = vs_client_browser(cl);
    for (int i = 0; i < b->got_entries; i++) if (!strcmp(b->entry[i].name, name)) return i;
    return -1;
}

static void note(int on)
{
    uint8_t m[3] = { (uint8_t)(on ? 0x90 : 0x80), 60, 100 };
    peak_main = peak_mfx = 0;
    instrument_midi(m);
}

int main(void)
{
    remove("MODDX7.cfg");
    instrument_init();
    struct vs_io io = { send, event, 0 };
    cl = vs_client_new(&io);
    run(8000);
    CHECK(vs_client_ready(cl) && !events[VS_EV_ERROR]);
    const struct vs_synth *s = vs_client_synth(cl);
    CHECK(!strcmp(s->name, "MOD-DX7") && s->nparams == NPARAM && s->npages == NPAGES);
    const struct vs_browser *b = vs_client_browser(cl);
    CHECK(b != 0);
    if (!b) return 1;
    CHECK(b->state == VSR_LOAD_OK && !strcmp(b->dir, "B:\\SYX\\DX7\\") && b->npresets == 32 && b->got_presets == 32);
    printf("handshake and lists: %d requests, longest %d bytes\n", sent, longest);

    /* every parameter as the unit describes it; number ranges have no choice names but a highest value */
    for (int p = 0; p < NPARAM; p++) {
        int c = dy_params[p].choices;
        CHECK(s->param[p].cc == dy_params[p].cc && s->param[p].max == (c ? c - 1 : 127));
        CHECK(s->param[p].choices == (c > VSR_MAX_CHOICE_NAMES ? 0 : c));
        CHECK(vs_client_value(cl, p) == dy_value[p]);
        for (int q = 0; q < p; q++) CHECK(dy_params[q].cc != dy_params[p].cc);
    }
    CHECK(!strcmp(vs_client_text(cl, param(29), 99), "99") && !strcmp(vs_client_text(cl, param(62), 39), "C3"));

    vs_client_select(cl, 7);
    run(2000);
    CHECK(dy_preset[0] == 7 && b->preset == 7);

    /* an operator edit reaches the voice; selecting another operator shows its values */
    vs_client_set(cl, param(27), 2);            /* OP3 */
    vs_client_set(cl, param(29), 42);
    run(1000);
    CHECK(dy_voice[0][3 * DX_OP_SIZE + DXO_OL] == 42);
    vs_client_set(cl, param(29), 200);          /* clamped */
    run(1000);
    CHECK(dy_voice[0][3 * DX_OP_SIZE + DXO_OL] == 99);
    vs_client_set(cl, param(27), 0);
    run(1000);
    CHECK(vs_client_value(cl, param(29)) == dy_voice[0][5 * DX_OP_SIZE + DXO_OL]);

    vs_client_set(cl, param(27), 0);
    run(3000);
    note(1);
    run(1000);
    CHECK(peak_main > 1e6f);
    CHECK(vs_client_state(cl)->active == dy_active && dy_active >= 1 && vs_client_state(cl)->voice_limit == 16);
    note(0);

    /* two parts: "Edit part" moves the controls and the voice list to part B */
    int a_alg = dy_voice[0][DXV_ALG];
    vs_client_set(cl, param(160), DY_DUAL);
    vs_client_set(cl, param(161), 1);
    run(1000);
    vs_client_select(cl, 20);
    run(2000);
    CHECK(dy_preset[1] == 20 && dy_preset[0] == 7 && b->preset == 20);
    CHECK(vs_client_value(cl, param(21)) == dy_voice[1][DXV_ALG] && dy_voice[0][DXV_ALG] == a_alg);
    vs_client_set(cl, param(161), 0);
    run(3000);
    CHECK(b->preset == 7 && vs_client_value(cl, param(21)) == a_alg);

    vs_client_save_settings(cl);
    run(2000);
    CHECK(vs_client_state(cl)->save == VSR_SAVE_OK);

    puts(failures ? "FAILED" : "all Mod-DX7 client checks passed");
    return failures != 0;
}
