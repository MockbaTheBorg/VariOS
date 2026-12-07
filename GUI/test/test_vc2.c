/* The roland driver of vs_client against a VC-2 emulator (vc2emu.c), with the VC-2 description file: 4-byte
 * addresses, replies with gaps, the unit saying its bank and program, banks at their own addresses, presets without
 * names, values with a minimum, storing only the parts of a patch that exist. usage: test_vc2 LOOKS */
#include <stdio.h>
#include <string.h>
#include <glib.h>
#include "vs_client.h"
#include "vs_look.h"
#include "vc2emu.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct vc2 unit;
static struct vs_client *cl;
static uint64_t now = 1;
static int events[VS_EV_FOUND + 1], error_arg, last_channel = -1;
static uint8_t inbox[256][300];
static int inlen[256], nin;

static void to_client(void *user, const uint8_t *m, int n)
{
    (void)user;
    if (nin < 256 && n <= 300) { memcpy(inbox[nin], m, (size_t)n); inlen[nin++] = n; }
}

static void io_send(void *user, const uint8_t *m, int n) { (void)user; vc2_midi(&unit, m, n, to_client, 0); }

static void io_short(void *user, int status, int d1, int d2)
{
    (void)user;
    last_channel = (status & 15) + 1;
    uint8_t m[3] = { (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    vc2_midi(&unit, m, (status & 0xF0) == 0xC0 ? 2 : 3, to_client, 0);
}

static void event(void *user, enum vs_event e, int arg)
{
    (void)user;
    events[e]++;
    if (e == VS_EV_ERROR) error_arg = arg;
}

static void run(int ms)
{
    for (int t = 0; t < ms; t += 5) {
        now += 5;
        vs_client_tick(cl, now);
        for (int i = 0; i < nin; i++) vs_client_input(cl, inbox[i], inlen[i], now);
        nin = 0;
    }
}

static int param(const struct vs_synth *s, const char *page, const char *label)
{
    for (int g = 0; g < s->npages; g++)
        if (!strcmp(s->page[g].title, page))
            for (int k = 0; k < VS_PAGE_PARAMS && s->page[g].param[k] < s->nparams; k++)
                if (!strcmp(s->param[s->page[g].param[k]].label, label)) return s->page[g].param[k];
    return -1;
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s LOOKS\n", argv[0]); return 2; }
    setvbuf(stdout, 0, _IONBF, 0);
    char *path = g_build_filename(argv[1], "vc2.json", NULL), *error = 0;
    struct vs_look *look = vs_look_load(path, &error);
    if (!look) { printf("FAIL %s\n", error); return 1; }
    const struct vs_rmap *map = look->map;
    CHECK(map->address_bytes == 4 && map->nmodel == 3 && map->channel == 1 && map->nranges == 4, "the map");
    CHECK(map->synth.nbanks == 8 && map->synth.writable == 7, "banks: %d", map->synth.nbanks);

    vc2_init(&unit);
    unit.setup[1] = 2; unit.setup[2] = 70; unit.lsb = 2;        /* the unit is on U199 (bank User 193-256) */
    memcpy(unit.temp, unit.user[198], VC2_PATCH);
    struct vs_io io = { io_send, event, 0, io_short };
    cl = vs_client_new(&io);
    vs_client_probes(cl, &look->probe, 1);
    run(3000);
    CHECK(events[VS_EV_FOUND] == 1, "found by the probe");
    vs_client_use_map(cl, map);
    run(3000);
    const struct vs_synth *s = vs_client_synth(cl);
    const struct vs_state *st = vs_client_state(cl);
    CHECK(vs_client_ready(cl), "ready");
    CHECK(s->bank == 3 && st->slot == 6, "bank and slot from the unit: %d %d", s->bank, st->slot);
    CHECK(!strcmp(st->name, "User 199"), "edit name: %s", st->name);
    CHECK(!strcmp(vs_client_patch(cl, 0)->name, "User 193") && !strcmp(vs_client_patch(cl, 63)->name, "User 256"),
          "that bank's names: %s", vs_client_patch(cl, 0)->name);

    int level = param(s, "TVA", "Level"), octave = param(s, "OSC1", "Octave"), pan = param(s, "OSC1", "Pan");
    int coarse = param(s, "TUNE", "Coarse"), reverb = param(s, "REVERB", "Level");
    CHECK(level >= 0 && octave >= 0 && pan >= 0 && coarse >= 0 && reverb >= 0, "parameters by page");
    CHECK(vs_client_value(cl, level) == unit.user[198][3 * 128 + 0x38], "a carrier value (after a gap): %d",
          vs_client_value(cl, level));
    CHECK(s->param[octave].max == 8 && vs_client_value(cl, octave) == 4 && !strcmp(vs_client_text(cl, octave, 4), "0"),
          "a value with a minimum: %d", vs_client_value(cl, octave));
    CHECK(!strcmp(vs_client_text(cl, pan, 64), "0") && !strcmp(vs_client_text(cl, pan, 0), "L64"), "pan names");
    CHECK(!strcmp(vs_client_text(cl, coarse, 0), "-48"), "coarse: %s", vs_client_text(cl, coarse, 0));

    /* edits: the unit's value is the control's plus the minimum */
    vs_client_set(cl, octave, 8);
    vs_client_set(cl, reverb, 99);
    run(50);
    CHECK(unit.temp[3 * 128 + 0x0F] == 68, "octave +4 written as 68: %d", unit.temp[3 * 128 + 0x0F]);
    CHECK(unit.temp[1 * 128 + 0x6A] == 99, "reverb level written");

    /* the unit changes patch itself (to U139, in bank User 129-192): seen by polling */
    uint8_t pc[2] = { 0xC0, 10 };
    vc2_midi(&unit, pc, 2, to_client, 0);
    run(1500);
    CHECK(s->bank == 2 && st->slot == 10 && !strcmp(st->name, "User 139"), "the unit's own program change: %d %d %s",
          s->bank, st->slot, st->name);

    /* load from the list: bank select and program change on channel 1 (slot 20 of User 129-192: U149) */
    vs_client_load(cl, 20);
    run(800);
    CHECK(last_channel == 1 && unit.setup[1] == 2 && unit.setup[2] == 20, "selected U149: %d %d", unit.setup[1],
          unit.setup[2]);
    CHECK(!strcmp(st->name, "User 149"), "loaded: %s", st->name);

    /* another bank: second half of a bank select LSB */
    vs_client_bank(cl, 1);
    run(3000);
    CHECK(unit.setup[1] == 1 && unit.setup[2] == 64 && s->bank == 1, "User 65-128: %d %d", unit.setup[1], unit.setup[2]);
    CHECK(!strcmp(vs_client_patch(cl, 5)->name, "User 70"), "its names: %s", vs_client_patch(cl, 5)->name);

    /* store: only the parts of the patch that exist, into the bank's own address */
    vs_client_set(cl, level, 33);
    int writes = unit.writes;
    vs_client_store(cl, 3, "Stored VC2");
    run(1500);
    char name[16];
    vc2_get_name(unit.user[67], name);
    CHECK(!strcmp(name, "Stored VC2"), "stored as U068: %s", name);
    CHECK(unit.user[67][3 * 128 + 0x38] == 33, "its value");
    CHECK(!memcmp(unit.user[67], unit.temp, VC2_PATCH), "the stored patch is the temporary patch");
    CHECK(unit.writes - writes == 1 + 12 + (2 * 128 + 0x4B) + 0x43 + 0x0F + 0x0E, "bytes written: %d", unit.writes - writes);
    CHECK(!strcmp(vs_client_patch(cl, 3)->name, "Stored VC2"), "list updated");

    /* presets: names from the description file, not writable */
    vs_client_bank(cl, 7);
    run(3000);
    CHECK(unit.setup[1] == 0 && s->bank == 7 && !strcmp(vs_client_patch(cl, 0)->name, "LargeChoir 1"),
          "presets, named by the description: %d '%s'", unit.setup[1],
          vs_client_patch(cl, 0)->name);
    CHECK(!strcmp(st->name, "Preset 1"), "preset loaded: %s", st->name);
    writes = unit.writes;
    vs_client_store(cl, 2, "Nope");
    run(500);
    CHECK(unit.writes == writes && error_arg == 0x12, "presets not written");

    /* the unit goes away */
    unit.silent = 1;
    run(3000);
    CHECK(events[VS_EV_LOST] == 1, "lost");

    vs_client_free(cl);
    vs_look_free(look);
    g_free(path);
    printf(failed ? "%d FAILED\n" : "vc2: all passed\n", failed);
    return failed != 0;
}
