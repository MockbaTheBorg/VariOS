/* The roland driver against a VariOS 303 emulator (v8emu.c, v8_init_303), with the VariOS-303 description file:
 * told apart from a VariOS-8 (same model ID and Setup) by the probes, read block by block from 00 10 00, the tempo
 * in two nibbles, the unit's patterns read and written as the Sequencer tab does (vs_client_map_read/write) and
 * converted (vs_pattern_from_tb303 / to_tb303). usage: test_varios303 LOOKS */
#include <stdio.h>
#include <string.h>
#include <glib.h>
#include "vs_client.h"
#include "vs_look.h"
#include "vs_seq.h"
#include "v8emu.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct v8 unit;
static struct vs_client *cl;
static uint64_t now = 1;
static int events[VS_EV_DATA + 8], found = -1, data_addr = -1;
static uint8_t inbox[256][300];
static int inlen[256], nin;
static uint8_t got[6][VS_TB303_BYTES];
static int have, pat_addr, pat_stride;

static void to_client(void *user, const uint8_t *m, int n)
{
    (void)user;
    if (nin < 256 && n <= 300) { memcpy(inbox[nin], m, (size_t)n); inlen[nin++] = n; }
}
static void io_send(void *user, const uint8_t *m, int n) { (void)user; v8_midi(&unit, m, n, to_client, 0); }
static void io_short(void *user, int status, int d1, int d2)
{
    (void)user;
    uint8_t m[3] = { (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    v8_midi(&unit, m, (status & 0xF0) == 0xC0 ? 2 : 3, to_client, 0);
}
static void event(void *user, enum vs_event e, int arg)
{
    (void)user;
    events[e]++;
    if (e == VS_EV_FOUND) found = arg;
    if (e == VS_EV_DATA) {                      /* as the app: the bytes are read when the event comes */
        int addr, len;
        const uint8_t *d = vs_client_map_data(cl, &addr, &len);
        int k = pat_stride ? (addr - pat_addr) / pat_stride : -1;
        data_addr = arg;
        if (k >= 0 && k < 6 && len == 80) { memcpy(got[k], d, 80); have++; }
    }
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

/* which of the two descriptions the unit answers */
static int probe(struct vs_look *v8, struct vs_look *tb)
{
    struct vs_probe p[2] = { v8->probe, tb->probe };
    struct vs_io io = { io_send, event, 0, io_short };
    found = -1;
    cl = vs_client_new(&io);
    vs_client_probes(cl, p, 2);
    run(4000);
    vs_client_free(cl);
    return found;
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s LOOKS\n", argv[0]); return 2; }
    setvbuf(stdout, 0, _IONBF, 0);
    char *p8 = g_build_filename(argv[1], "varios8.json", NULL), *p3 = g_build_filename(argv[1], "varios303.json", NULL);
    char *error = 0;
    struct vs_look *v8 = vs_look_load(p8, &error), *tb = v8 ? vs_look_load(p3, &error) : 0;
    if (!tb) { printf("FAIL %s\n", error); return 1; }
    const struct vs_rmap *map = tb->map;
    CHECK(map->read_ranges && map->nranges == 3 && map->pattern_count == 6 && map->pattern_steps == 16, "the map");

    /* the probes tell them apart */
    v8_init(&unit);
    CHECK(probe(v8, tb) == 0, "a VariOS-8 is found as one: %d", found);
    v8_init_303(&unit);
    CHECK(probe(v8, tb) == 1, "a VariOS 303 is found as one: %d", found);

    unit.setup[2] = 4;                                          /* the unit is on 005 */
    memcpy(unit.temp, unit.user[4], V8_PATCH);
    struct vs_io io = { io_send, event, 0, io_short };
    cl = vs_client_new(&io);
    vs_client_probes(cl, &tb->probe, 1);
    run(3000);
    vs_client_use_map(cl, map);
    run(5000);
    const struct vs_synth *s = vs_client_synth(cl);
    const struct vs_state *st = vs_client_state(cl);
    CHECK(vs_client_ready(cl) && !events[VS_EV_LOST], "ready");
    CHECK(st->slot == 4 && !strcmp(st->name, "Patch 005"), "patch: %d %s", st->slot, st->name);
    int cutoff = param(s, "FILTER", "Cutoff"), tempo = param(s, "PATTERN", "Tempo"), delay = param(s, "DELAY", "Time");
    CHECK(cutoff >= 0 && tempo >= 0 && delay >= 0, "parameters by page");
    CHECK(vs_client_value(cl, cutoff) == unit.temp[256 + 0x02], "tone block: %d", vs_client_value(cl, cutoff));
    CHECK(vs_client_value(cl, delay) == unit.temp[128 + 0x2A], "effect block");
    CHECK(!strcmp(vs_client_text(cl, tempo, vs_client_value(cl, tempo)), "120"), "tempo: %s",
          vs_client_text(cl, tempo, vs_client_value(cl, tempo)));
    vs_client_set(cl, tempo, 140 - 20);
    run(50);
    CHECK(unit.temp[0x0D] == 8 && unit.temp[0x0E] == 12, "tempo 140 written as 08 0C");

    /* the unit's patterns, as From unit reads them */
    pat_addr = map->pattern_address;
    pat_stride = map->pattern_stride;
    for (int k = 0; k < 6; k++) CHECK(vs_client_map_read(cl, map->pattern_address + k * map->pattern_stride, 80), "asked");
    run(3000);
    CHECK(have == 6, "6 patterns read: %d", have);
    CHECK(!memcmp(got[2], unit.temp + 5 * 128, 80), "pattern 3's bytes");

    /* To unit: pattern 3 changed and written back */
    struct vs_pattern p;
    vs_pattern_init(&p);
    vs_pattern_from_tb303(&p, got[2]);
    p.step[0].degrees = 1u << 7;
    p.step[0].accent = 1;
    uint8_t out[VS_TB303_BYTES];
    vs_pattern_to_tb303(&p, out);
    vs_client_map_write(cl, map->pattern_address + 2 * map->pattern_stride, out, 80);
    run(500);
    const uint8_t *u3 = unit.temp + 5 * 128;
    CHECK(u3[0] == 7 && u3[48] == 1 && u3[64] == 0, "step 1 of pattern 3 on the unit: G, accented: %d %d", u3[0], u3[48]);

    vs_client_free(cl);
    vs_look_free(v8);
    vs_look_free(tb);
    g_free(p8);
    g_free(p3);
    printf(failed ? "%d FAILED\n" : "varios303: all passed\n", failed);
    return failed != 0;
}
