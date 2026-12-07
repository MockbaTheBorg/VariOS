/* The PC library against Mod-VS's firmware code, in one process: handshake, the two preset lists (factory, user),
 * selecting patches, the large display (SHOW), the Time Trip pad's controls, saving the settings. Run with VA_ROOT =
 * a folder that holds ROM/VS/ as made for "make -C GUI test-modvs (RomCard/ROM/VS)". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "varios.h"
#include "modvs.h"
#include "remote.h"
#include "vs_client.h"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
volatile uint32_t va_service_wake;
struct va_tx va_tx_midi, va_tx_status;
extern uint32_t now_ms;
void va_service(void);
void instrument_panel_flush(void);

static struct vs_client *cl;
static uint8_t reply[VSR_MAX_REPLY];
static int reply_n, sent, longest;
static int events[32];
static uint64_t now = 1;
static int failures;
static float peak;

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void send(void *u, const uint8_t *m, int n)
{
    (void)u;
    sent++;
    if (n > longest) longest = n;
    reply_n = va_remote_handle(m, n, reply);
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
            for (int i = 0; i < 32; i++)                /* dry, or into the multi-effect */
                for (int ch = 0; ch < 8; ch += 4) if (bus[i][ch] > peak) peak = bus[i][ch];
        }
        if (va_service_wake || now % 100 == 0) { va_service_wake = 0; va_service(); instrument_panel_flush(); }
    }
}

static int param(int cc)
{
    const struct vs_synth *s = vs_client_synth(cl);
    for (int p = 0; p < s->nparams; p++) if (s->param[p].cc == cc) return p;
    return -1;
}

static const char *show(const char *key) { return vs_show_get(vs_client_show(cl), key); }

extern int host_osc_off;
static float rms_note(int key, int vel, int ms)
{
    double s = 0; long n = 0;
    uint8_t on[3] = { 0x90, (uint8_t)key, (uint8_t)vel }, off[3] = { 0x80, (uint8_t)key, 0 };
    instrument_midi(on);
    for (int t = 0; t < ms; t++) {
        now++; now_ms = (uint32_t)now; vs_client_tick(cl, now);
        if (now % 5 == 0) {
            va_bus_t bus = { { 0 } };
            instrument_render(bus);
            for (int i = 0; i < 32; i++) for (int ch = 0; ch < 8; ch++) { s += (double)bus[i][ch] * bus[i][ch]; n++; }
        }
        if (va_service_wake || now % 100 == 0) { va_service_wake = 0; va_service(); instrument_panel_flush(); }
    }
    instrument_midi(off);
    run(3000);
    return (float)__builtin_sqrt(s / (double)(n ? n : 1));
}

int main(void)
{
    remove("MODVS.cfg");
    instrument_init();
    struct vs_io io = { send, event, 0 };
    cl = vs_client_new(&io);
    vs_client_show_on(cl, 1);
    run(12000);
    CHECK(vs_client_ready(cl) && !events[VS_EV_ERROR]);
    const struct vs_synth *s = vs_client_synth(cl);
    CHECK(!strcmp(s->name, "MOD-VS") && s->nparams == NPARAM && s->npages == NPAGES);
    const struct vs_browser *b = vs_client_browser(cl);
    CHECK(b != 0);
    if (!b) return 1;
    CHECK(b->nentries == 2 && !strcmp(b->entry[0].name, "Preset") && !strcmp(b->entry[1].name, "User"));
    CHECK(b->npresets == VS_FACTORY && b->got_presets == b->npresets && b->preset == 0 && b->state == VSR_LOAD_OK);
    CHECK(!strcmp(b->list[0].name, "Da 'V' Code") && b->list[0].bank == 0 && b->list[0].program == 0);
    CHECK(b->list[300].bank == 2 && b->list[300].program == 300 - 256);
    printf("handshake and lists: %d requests, longest %d bytes, %d presets\n", sent, longest, b->npresets);

    /* the large display */
    const struct vs_show *sh = vs_client_show(cl);
    CHECK(sh->known == 1 && sh->n == VSR_SHOW_LINES && events[VS_EV_SHOW] > 0);
    CHECK(!strcmp(show("name"), "Da 'V' Code") && !strcmp(show("bank"), "PRESET"));
    CHECK(!strcmp(show("struct"), "3") && !strncmp(show("osc1"), "PCM|", 4) && !strcmp(show("tempo"), "87.3"));
    for (int k = 0; k < sh->n; k++) printf("  %s\n", sh->line[k]);

    if (getenv("VS_VOICE")) {           /* the voice of patch 1 through the GUI's path */
        vs_client_select(cl, 1); run(3000); vs_client_select(cl, 0); run(3000);
        for (int o = 0; o < 3; o++) { host_osc_off = o; printf("osc_off %d rms %.3g active %d\n", o, rms_note(60, 100, 3000), 0); }
        host_osc_off = 0;
    }

    /* select a patch: the display follows */
    vs_client_select(cl, 39);
    run(3000);
    CHECK(vs_sound == 39 && b->preset == 39);
    CHECK(!strcmp(show("name"), "SnakeCharmer"));
    CHECK(!strncmp(vs_client_state(cl)->name, "SnakeCharmer", 12));
    uint8_t on[3] = { 0x90, 60, 100 }, off[3] = { 0x80, 60, 64 };
    peak = 0;
    instrument_midi(on);
    run(500);
    CHECK(peak > 1e6f && vs_client_state(cl)->active > 0);
    instrument_midi(off);
    run(2000);

    /* a program change on the unit (CC32 = group of 128) shows in the program */
    uint8_t b32[3] = { 0xB0, 32, 2 }, pc[3] = { 0xC0, 5, 0 };
    instrument_midi(b32);
    instrument_midi(pc);
    run(3000);
    CHECK(vs_sound == 261 && b->preset == 261 && show("name")[0] != 0);

    /* the Time Trip pad's controls reach the unit */
    int px = param(16), py = param(17);
    CHECK(px >= 0 && py >= 0);
    vs_client_set(cl, px, 20);
    vs_client_set(cl, py, 100);
    run(1000);
    CHECK(vs_value[P_PAD_X] == 20 && vs_value[P_PAD_Y] == 100);

    /* the arpeggio switch: the display says so */
    vs_client_select(cl, 0);
    run(3000);
    vs_client_set(cl, param(21), 2);
    run(1500);
    CHECK(!strncmp(show("arp"), "ON|", 3));
    vs_client_set(cl, param(21), 1);
    run(1500);
    CHECK(!strncmp(show("arp"), "OFF", 3));

    /* the patch menu's actions: save as a new file, over it, rename it, delete it (B:\VS\ is VA_ROOT/VS) */
    {
        int before = vs_nfiles;
        char n[13];
        vs_request_save("First       ", -1);
        run(500);
        CHECK(vs_nfiles == before + 1 && vs_sound >= VS_FACTORY);
        int f = vs_sound - VS_FACTORY;
        vs_file_name(f, n);
        CHECK(!strncmp(n, "First", 5));
        vs_request_save("Second      ", f);                 /* over the same file: no new one */
        run(500);
        vs_file_name(f, n);
        CHECK(vs_nfiles == before + 1 && !strncmp(n, "Second", 6) && vs_sound == VS_FACTORY + f);
        vs_request_rename("Third       ");
        run(500);
        vs_file_name(f, n);
        CHECK(!strncmp(n, "Third", 5) && !strncmp(show("name"), "Third", 5));
        vs_request_delete(f);
        run(500);
        CHECK(vs_nfiles == before);
    }

    printf("%d requests in all, %d failures\n", sent, failures);
    return failures != 0;
}
