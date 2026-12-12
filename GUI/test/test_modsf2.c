/* The PC library against Mod-SF2's firmware code, in one process: handshake, parameters (effects included),
 * the folder and preset browser, loading, saving the settings, lost messages. Run in a folder that holds
 * SF2/00.sf2 (any General MIDI set) and SFZ/ with "Pluck Saw.sfz" and "Soft Saw.sfz". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "patch.h"
#include "varios.h"
#include "modsf2.h"
#include "remote.h"
#include "fx.h"
#include "vs_client.h"
#include "vs_patchfile.h"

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
static int reply_n, drop_every, drop_open, sent, longest;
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
    if (drop_open && m[3] == VSR_OPEN) drop_open--, reply_n = 0;            /* done, but the PC never hears */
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
    remove("MODSF2.cfg");
    instrument_init();
    struct vs_io io = { send, event, 0 };
    cl = vs_client_new(&io);
    run(8000);
    CHECK(vs_client_ready(cl) && !events[VS_EV_ERROR]);
    const struct vs_synth *s = vs_client_synth(cl);
    CHECK(!strcmp(s->name, "MOD-SF2") && s->nparams == NPARAM && s->npages == NPAGES && s->nfactory == VA_NFACTORY && s->nuser == VA_NUSER);
    const struct vs_browser *b = vs_client_browser(cl);
    CHECK(b != 0);
    if (!b) return 1;
    CHECK(b->state == VSR_LOAD_OK && !strcmp(b->file, "00.sf2") && !strcmp(b->dir, "B:\\SF2\\"));
    CHECK(b->npresets > 100 && b->got_presets == b->npresets && b->got_entries == b->nentries);
    CHECK(entry("..") == 0 && entry("00.sf2") > 0);
    for (int i = 0; i < b->npresets; i++) {
        char want[MS_PRESET_NAME];
        int bank, program;
        ms_preset_name(i, want);
        ms_preset_number(i, &bank, &program);
        if (strcmp(want, b->list[i].name) || bank != b->list[i].bank || program != b->list[i].program) {
            CHECK(!"preset list"); break;
        }
    }
    CHECK(!strcmp(vs_client_state(cl)->name, "Piano 1"));
    printf("handshake and lists: %d requests, longest %d bytes, %d presets\n", sent, longest, b->npresets);

    /* every parameter as the unit describes it */
    for (int p = 0; p < NPARAM; p++) {
        CHECK(s->param[p].cc == ms_params[p].cc && s->param[p].choices == ms_params[p].choices);
        CHECK(vs_client_value(cl, p) == ms_value[p]);
        for (int q = 0; q < p; q++) CHECK(ms_params[q].cc != ms_params[p].cc);      /* patch files key on CC */
    }

    /* select a preset */
    vs_client_select(cl, 40);
    run(2000);
    CHECK(ms_preset == 40 && b->preset == 40 && b->state == VSR_LOAD_OK);
    CHECK(!strncmp(vs_client_state(cl)->name, b->list[40].name, VSR_NAME_LEN - 1));

    /* our patches on top of the file player: settings, file and preset come back together */
    vs_client_set(cl, param(74), 30);
    vs_client_store(cl, 3, "Dark Forty");
    run(2000);
    CHECK(va_patch_used(3) && vs_client_state(cl)->save == VSR_SAVE_OK && !strcmp(vs_client_state(cl)->name, "Dark Forty"));
    vs_client_set(cl, param(74), 64);
    vs_client_select(cl, 7);
    run(2000);
    CHECK(ms_preset == 7 && !ms_named);
    uint8_t cc0[3] = { 0xB0, 0, 100 }, pc3[3] = { 0xC0, 3, 0 }, off0[3] = { 0xB0, 0, 0 };
    instrument_midi(cc0);                               /* CC 0 = 100: the user bank User0 */
    instrument_midi(pc3);
    instrument_midi(off0);
    run(3000);
    CHECK(va_patch_slot == VA_NFACTORY + 3 && ms_preset == 40 && ms_value[P_CUTOFF] == 30 && ms_named);
    pc3[1] = 48;                                        /* CC 0 = 0: the soundfont's bank 0, program 48 */
    instrument_midi(pc3);
    run(3000);
    {
        int bank, program;
        ms_preset_number(ms_preset, &bank, &program);
        CHECK(!ms_named && bank == 0 && program == 48);
    }
    vs_client_select(cl, 40);
    run(2000);
    vs_client_set(cl, param(74), 64);
    run(500);

    /* effects: reverb, chorus and multi-effect reach the effects task, the sound moves to the MFX inputs */
    note(1);
    run(200);
    CHECK(peak_main > 1e6f && peak_mfx == 0);
    note(0);
    vs_client_set(cl, param(256), 5);
    vs_client_set(cl, param(384), 3);
    vs_client_set(cl, param(385), 100);
    vs_client_set(cl, param(512), 12);
    vs_client_set(cl, param(513), 90);
    run(2000);
    CHECK(host_fx.rev_type == 4 && host_fx.cho_type == 2 && host_mfx.type == 11 && host_mfx.level == 90 && host_mfx.on == 1);
    CHECK(va_fx_mfx_active == 11);
    note(1);
    run(200);
    CHECK(peak_mfx > 1e6f && peak_main == 0);
    note(0);
    vs_client_set(cl, param(512), 0);
    run(1000);
    CHECK(va_fx_mfx_active == -1 && host_mfx.on == 0);
    /* RPN data entry LSB (CC 38) changes nothing */
    uint8_t rpn[][3] = { { 0xB0, 101, 0 }, { 0xB0, 100, 0 }, { 0xB0, 6, 12 }, { 0xB0, 38, 0 }, { 0xB0, 101, 127 },
                         { 0xB0, 100, 127 } };
    ms_set(P_MFTYPE, 2);                                /* Parametric EQ: C3 changes the high gain (0..30) */
    int before = ms_value[P_MF + 9];
    for (int i = 0; i < 6; i++) instrument_midi(rpn[i]);
    CHECK(ms_value[P_MF + 9] == before && ms_value[P_BEND] == 12);
    uint8_t cc39[3] = { 0xB0, 39, 99 };                 /* Home knob C3 (docs/ui.md): Release, offset +35 */
    int rel = ms_value[P_RELEASE];
    instrument_midi(cc39);
    run(300);
    CHECK(ms_value[P_MF + 9] == before && ms_value[P_RELEASE] == (rel + 35 > 127 ? 127 : rel + 35));
    uint8_t nrpn[][3] = { { 0xB0, 99, 3 }, { 0xB0, 98, 16 + 9 }, { 0xB0, 6, 7 } };      /* the same by NRPN */
    for (int i = 0; i < 3; i++) instrument_midi(nrpn[i]);
    CHECK(ms_value[P_MF + 9] == 7);
    ms_set(P_MFTYPE, 0);

    /* folders and SFZ: the drive's top shows SF2 and SFZ only */
    vs_client_open(cl, entry(".."));
    run(2000);
    CHECK(!strcmp(b->dir, "B:\\") && b->nentries == 2 && entry("SF2") >= 0 && entry("SFZ") >= 0 &&
          b->entry[entry("SFZ")].is_dir);
    vs_client_open(cl, entry("SFZ"));
    run(2000);
    CHECK(!strcmp(b->dir, "B:\\SFZ\\") && entry("..") == 0 && entry("Soft Saw.sfz") > 0);
    vs_client_open(cl, entry("Soft Saw.sfz"));
    run(2000);
    CHECK(!strcmp(b->file, "Soft Saw.sfz") && b->state == VSR_LOAD_OK && b->npresets == 1 && b->got_presets == 1);
    CHECK(!strcmp(b->list[0].name, "Soft Saw"));

    /* settings on the unit */
    vs_client_set(cl, param(74), 30);
    vs_client_save_settings(cl);
    run(2000);
    CHECK(vs_client_state(cl)->save == VSR_SAVE_OK);
    FILE *f = fopen("MODSF2.cfg", "rb");
    CHECK(f != 0);
    if (f) fclose(f);

    /* settings in a file on the PC */
    struct vs_file_patch one;
    vs_client_current(cl, &one.patch);
    one.user = -1;
    CHECK(!vs_patchfile_save("sound.vspatch", s, &one, 1));
    vs_client_set(cl, param(74), 100);
    run(500);
    static struct vs_file_patch read[4];
    CHECK(vs_patchfile_load("sound.vspatch", s, read, 4) == 1);
    vs_client_apply(cl, &read[0].patch);
    run(1000);
    CHECK(ms_value[P_CUTOFF] == 30);

    /* a lossy link */
    drop_open = 1;              /* the retry of ".." must not go up a second folder */
    drop_every = 7;
    vs_client_open(cl, entry(".."));
    run(900000);            /* the user patches read again too */
    CHECK(vs_client_ready(cl) && !strcmp(b->dir, "B:\\") && b->got_entries == b->nentries && entry("SF2") >= 0);
    vs_client_open(cl, entry("SF2"));
    run(900000);
    CHECK(!strcmp(b->dir, "B:\\SF2\\") && b->got_entries == b->nentries && entry("00.sf2") >= 0);
    vs_client_open(cl, entry("00.sf2"));
    run(900000);
    CHECK(b->got_presets == b->npresets && b->npresets > 100 && b->state == VSR_LOAD_OK);
    drop_every = 0;

    /* damaged requests: refused or ignored, never harmful */
    srand(1);
    for (int i = 0; i < 200000; i++) {
        uint8_t m[100], r[VSR_MAX_REPLY];
        int n = 6 + rand() % 20;
        m[0] = 0xF0; m[1] = VSR_ID0; m[2] = VSR_ID1; m[3] = (uint8_t)(rand() % 24);
        for (int k = 4; k < n - 1; k++) m[k] = (uint8_t)(rand() & (rand() & 1 ? 127 : 3));
        m[n - 1] = 0xF7;
        int got = va_remote_handle(m, n, r);
        CHECK(got <= VSR_MAX_REPLY);
        if (i % 1000 == 0) va_service();
    }

    puts(failures ? "FAILED" : "all Mod-SF2 client checks passed");
    return failures != 0;
}
