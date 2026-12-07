/* The roland driver of vs_client against a VariOS-8 emulator (v8emu.c), with the VariOS-8 description file: the
 * unit answers a request only with the block it starts in, so the edit area is read block by block ("read_ranges").
 * usage: test_varios8 LOOKS */
#include <stdio.h>
#include <string.h>
#include <glib.h>
#include "vs_client.h"
#include "vs_look.h"
#include "v8emu.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct v8 unit;
static struct vs_client *cl;
static uint64_t now = 1;
static int events[VS_EV_FOUND + 1], last_channel = -1;
static uint8_t inbox[256][300];
static int inlen[256], nin;

static void to_client(void *user, const uint8_t *m, int n)
{
    (void)user;
    if (nin < 256 && n <= 300) { memcpy(inbox[nin], m, (size_t)n); inlen[nin++] = n; }
}

static void io_send(void *user, const uint8_t *m, int n) { (void)user; v8_midi(&unit, m, n, to_client, 0); }

static void io_short(void *user, int status, int d1, int d2)
{
    (void)user;
    last_channel = (status & 15) + 1;
    uint8_t m[3] = { (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    v8_midi(&unit, m, (status & 0xF0) == 0xC0 ? 2 : 3, to_client, 0);
}

static void event(void *user, enum vs_event e, int arg) { (void)user; (void)arg; events[e]++; }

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
    char *path = g_build_filename(argv[1], "varios8.json", NULL), *error = 0;
    struct vs_look *look = vs_look_load(path, &error);
    if (!look) { printf("FAIL %s\n", error); return 1; }
    const struct vs_rmap *map = look->map;
    CHECK(map->address_bytes == 4 && map->nmodel == 2 && map->read_ranges && map->nranges == 3, "the map");
    CHECK(map->synth.nbanks == 1 && map->nslots == 128, "one bank of 128: %d %d", map->synth.nbanks, map->nslots);

    v8_init(&unit);
    unit.setup[2] = 41;                                         /* the unit is on 042 */
    memcpy(unit.temp, unit.user[41], V8_PATCH);
    struct vs_io io = { io_send, event, 0, io_short };
    cl = vs_client_new(&io);
    vs_client_probes(cl, &look->probe, 1);
    run(3000);
    CHECK(events[VS_EV_FOUND] == 1, "found by the probe");
    vs_client_use_map(cl, map);
    run(5000);
    const struct vs_synth *s = vs_client_synth(cl);
    const struct vs_state *st = vs_client_state(cl);
    CHECK(vs_client_ready(cl), "ready");
    CHECK(events[VS_EV_LOST] == 0, "no request left unanswered");
    CHECK(s->bank == 0 && st->slot == 41, "slot from the unit: %d %d", s->bank, st->slot);
    CHECK(!strcmp(st->name, "Patch 042"), "edit name: %s", st->name);
    CHECK(!strcmp(vs_client_patch(cl, 0)->name, "Patch 001") && !strcmp(vs_client_patch(cl, 127)->name, "Patch 128"),
          "names: %s", vs_client_patch(cl, 127)->name);

    /* a value of each block */
    int solo = param(s, "PLAY", "Solo"), delay = param(s, "DELAY", "Time"), level = param(s, "TVA", "Level");
    int coarse = param(s, "OSC1 TUNE", "Coarse");
    CHECK(solo >= 0 && delay >= 0 && level >= 0 && coarse >= 0, "parameters by page");
    CHECK(vs_client_value(cl, solo) == unit.temp[0x0D], "common: %d", vs_client_value(cl, solo));
    CHECK(vs_client_value(cl, delay) == unit.temp[128 + 0x1B], "effect: %d", vs_client_value(cl, delay));
    CHECK(vs_client_value(cl, level) == unit.temp[256 + 0x5F], "tone: %d", vs_client_value(cl, level));
    CHECK(!strcmp(vs_client_text(cl, coarse, vs_client_value(cl, coarse)), "0"), "coarse 64 shows 0: %s",
          vs_client_text(cl, coarse, vs_client_value(cl, coarse)));

    /* edits */
    vs_client_set(cl, level, 99);
    vs_client_set(cl, coarse, 112 - 16);
    run(50);
    CHECK(unit.temp[256 + 0x5F] == 99, "TVA level written");
    CHECK(unit.temp[256 + 0x03] == 112, "coarse +48 written as 112: %d", unit.temp[256 + 0x03]);

    /* the tempo: two nibbles, 20-250, past what one byte holds */
    int tempo = param(s, "ARPEGGIO", "Tempo");
    CHECK(tempo >= 0 && s->param[tempo].max == 230, "tempo 20-250");
    unit.temp[0x10] = 0x07; unit.temp[0x11] = 0x08;             /* 0x78 = 120 */
    run(1500);
    CHECK(vs_client_value(cl, tempo) == 100 && !strcmp(vs_client_text(cl, tempo, 100), "120"), "tempo read: %d %s",
          vs_client_value(cl, tempo), vs_client_text(cl, tempo, vs_client_value(cl, tempo)));
    CHECK(!strcmp(vs_client_text(cl, tempo, 200), "220"), "a value past 127 shown: %s", vs_client_text(cl, tempo, 200));
    vs_client_set(cl, tempo, 230);
    run(50);
    CHECK(unit.temp[0x10] == 0x0F && unit.temp[0x11] == 0x0A, "250 written as 0F 0A: %02X %02X", unit.temp[0x10],
          unit.temp[0x11]);

    /* the unit's own edit and program change, seen by polling */
    unit.temp[128 + 0x1B] = 77;
    run(1500);
    CHECK(vs_client_value(cl, delay) == 77, "an edit on the unit: %d", vs_client_value(cl, delay));
    uint8_t pc[2] = { 0xC0, 9 };
    v8_midi(&unit, pc, 2, to_client, 0);
    run(1500);
    CHECK(st->slot == 9 && !strcmp(st->name, "Patch 010"), "the unit's program change: %d %s", st->slot, st->name);

    /* load from the list */
    vs_client_load(cl, 100);
    run(1500);
    CHECK(last_channel == 1 && unit.setup[2] == 100 && !strcmp(st->name, "Patch 101"), "loaded 101: %d %s",
          unit.setup[2], st->name);

    /* store: the three blocks into the user patch */
    vs_client_set(cl, level, 33);
    int writes = unit.writes;
    vs_client_store(cl, 5, "Stored V8");
    run(1500);
    char name[16];
    v8_get_name(unit.user[5], name);
    CHECK(!strcmp(name, "Stored V8"), "stored as 006: %s", name);
    CHECK(unit.user[5][256 + 0x5F] == 33, "its value");
    CHECK(!memcmp(unit.user[5], unit.temp, V8_PATCH), "the stored patch is the temporary patch");
    CHECK(unit.writes - writes == 1 + 12 + 0x26 + 0x50 + 0x64, "bytes written: %d", unit.writes - writes);
    CHECK(!strcmp(vs_client_patch(cl, 5)->name, "Stored V8"), "list updated");

    unit.silent = 1;
    run(3000);
    CHECK(events[VS_EV_LOST] == 1, "lost");

    vs_client_free(cl);
    vs_look_free(look);
    g_free(path);
    printf(failed ? "%d FAILED\n" : "varios8: all passed\n", failed);
    return failed != 0;
}
