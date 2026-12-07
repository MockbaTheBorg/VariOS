/* The roland driver of vs_client against a D-50 emulator (d50emu.c), with the VC-1 description file:
 * finding the synth, reading it, edits both ways, patches, banks, storing, losing it. usage: test_roland LOOKS */
#include <stdio.h>
#include <string.h>
#include <glib.h>
#include "vs_client.h"
#include "vs_look.h"
#include "d50emu.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct d50 unit;
static struct vs_client *cl;
static uint64_t now = 1;
static int events[VS_EV_FOUND + 1], found_arg = -1, error_arg;
/* replies wait here and reach the client from the loop, as from MIDI */
static uint8_t inbox[64][300];
static int inlen[64], nin;
static int sysex_sent, shorts_sent;

static void to_client(void *user, const uint8_t *m, int n)
{
    (void)user;
    if (nin < 64 && n <= 300) { memcpy(inbox[nin], m, (size_t)n); inlen[nin++] = n; }
}

static void io_send(void *user, const uint8_t *m, int n)
{
    (void)user;
    sysex_sent++;
    d50_midi(&unit, m, n, to_client, 0);
}

static void io_short(void *user, int status, int d1, int d2)
{
    (void)user;
    shorts_sent++;
    uint8_t m[3] = { (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    d50_midi(&unit, m, (status & 0xF0) == 0xC0 ? 2 : 3, to_client, 0);
}

static void event(void *user, enum vs_event e, int arg)
{
    (void)user;
    events[e]++;
    if (e == VS_EV_FOUND) found_arg = arg;
    if (e == VS_EV_ERROR) error_arg = arg;
}

/* time passes in steps of 5 ms; replies arrive */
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
    char *path = g_build_filename(argv[1], "vc1.json", NULL), *error = 0;
    struct vs_look *look = vs_look_load(path, &error);
    if (!look) { printf("FAIL %s\n", error); return 1; }
    const struct vs_rmap *map = look->map;
    CHECK(map && map->synth.nparams == 320, "320 parameters: %d", map ? map->synth.nparams : -1);
    CHECK(look->has_probe && !strcmp(look->driver, "roland"), "a roland description with a probe");
    CHECK(map->synth.nbanks == 14 && map->synth.writable == 8 && map->synth.d50_numbers, "banks");

    /* the probes of the folder: VC-1's is found */
    const char *dirs[] = { argv[1], 0 };
    struct vs_probe probes[VS_MAX_PROBES];
    char *files[VS_MAX_PROBES];
    int np = vs_look_probes(dirs, probes, files, VS_MAX_PROBES);
    int vc1 = 0;
    for (int i = 0; i < np; i++) { vc1 += g_str_has_suffix(files[i], "vc1.json"); g_free(files[i]); }
    CHECK(np >= 2 && vc1 == 1, "the roland descriptions, VC-1's among them: %d", np);

    d50_init(&unit);
    struct vs_io io = { io_send, event, 0, io_short };
    cl = vs_client_new(&io);
    vs_client_probes(cl, &look->probe, 1);

    /* INFO goes unanswered, then the probe finds it */
    run(3000);
    CHECK(events[VS_EV_FOUND] == 1 && found_arg == 0, "found by the probe (%d)", events[VS_EV_FOUND]);
    CHECK(!vs_client_ready(cl), "not ready before the map");
    vs_client_use_map(cl, map);
    CHECK(!strcmp(vs_client_driver(cl), "roland"), "roland driver");
    run(2000);
    CHECK(vs_client_ready(cl) && events[VS_EV_READY] == 1, "ready");
    const struct vs_synth *s = vs_client_synth(cl);
    const struct vs_state *st = vs_client_state(cl);
    CHECK(s->nuser == 64 && s->nfactory == 0 && s->name_len == 18, "64 slots, 18-character names");
    CHECK(!strcmp(st->name, "Int1 Patch 11"), "edit name: %s", st->name);
    CHECK(!strcmp(vs_client_patch(cl, 9)->name, "Int1 Patch 22"), "slot 22: %s", vs_client_patch(cl, 9)->name);
    CHECK(vs_client_lcd(cl)->known < 0 && st->channel == 1, "no LCD, channel 1");

    int vol = param(s, "VOLUME", "x");          /* not a page: -1 */
    CHECK(vol < 0, "no such page");
    vol = param(s, "KEY MODE", "Volume");
    int cutoff = param(s, "U1 TVF CUTOFF", "Cutoff"), keymode = param(s, "KEY MODE", "Key mode");
    int l2cut = param(s, "L2 TVF CUTOFF", "Cutoff");
    CHECK(vol >= 0 && cutoff >= 0 && keymode >= 0 && l2cut >= 0, "parameters by page");
    CHECK(vs_client_value(cl, vol) == 50 && vs_client_value(cl, cutoff) == 0, "values read: %d %d",
          vs_client_value(cl, vol), vs_client_value(cl, cutoff));
    CHECK(s->param[keymode].choices == 9 && !strcmp(vs_client_text(cl, keymode, 2), "Split"), "key mode names");
    CHECK(!strcmp(vs_client_text(cl, param(s, "TONES", "Upper fine"), 50), "0"), "shifted numbers");
    CHECK(!strcmp(vs_client_text(cl, param(s, "U1 WG PITCH", "Coarse"), 24), "C3"), "notes: %s",
          vs_client_text(cl, param(s, "U1 WG PITCH", "Coarse"), 24));
    CHECK(st->slot == 0 && s->bank == -1, "slot found by name, bank unknown: %d %d", st->slot, s->bank);

    /* edits from the PC: one DT1 each, at the right address */
    vs_client_set(cl, vol, 33);
    vs_client_set(cl, l2cut, 77);
    run(50);
    CHECK(unit.edit[0x180 + 0x20] == 33, "volume written: %d", unit.edit[0x180 + 0x20]);
    CHECK(unit.edit[0x100 + 0x0D] == 77, "lower partial 2 cutoff written: %d", unit.edit[0x100 + 0x0D]);
    CHECK(st->edited, "edited");
    vs_client_set(cl, vol, 200);
    run(50);
    CHECK(unit.edit[0x1A0] == 100, "clamped to the maximum: %d", unit.edit[0x1A0]);

    /* edits on the unit: seen by polling */
    int before = events[VS_EV_VALUES];
    unit.edit[0x0D] = 64;
    run(1000);
    CHECK(vs_client_value(cl, cutoff) == 64 && events[VS_EV_VALUES] > before, "unit edit seen: %d",
          vs_client_value(cl, cutoff));

    /* load: program change (and bank select), then the new edit area */
    int shorts = shorts_sent;
    vs_client_load(cl, 12);
    run(800);
    CHECK(shorts_sent - shorts == 1, "bank unknown: program change only: %d", shorts_sent - shorts);
    CHECK(!strcmp(st->name, "Int1 Patch 25") && st->slot == 12 && !st->edited, "loaded: %s", st->name);
    CHECK(vs_client_value(cl, vol) == 62, "its volume: %d", vs_client_value(cl, vol));

    /* rename in the D-50 character set; characters outside it become spaces */
    vs_client_rename(cl, "My Pad-2!");
    run(50);
    char name[24];
    d50_get_name(unit.edit + 0x180, 18, name);
    CHECK(!strcmp(name, "My Pad-2"), "renamed: '%s'", name);
    CHECK(!strcmp(st->name, "My Pad-2"), "state name: '%s'", st->name);

    /* store into the work area: the whole edit area, renamed */
    vs_client_set(cl, cutoff, 99);
    vs_client_store(cl, 40, "Stored Sound");
    run(800);
    d50_get_name(unit.bank[0][40] + 0x180, 18, name);
    CHECK(!strcmp(name, "Stored Sound"), "stored name: '%s'", name);
    CHECK(unit.bank[0][40][0x0D] == 99 && unit.bank[0][40][0x1A0] == 62, "stored values");
    CHECK(!memcmp(unit.bank[0][40], unit.edit, D50_PATCH), "the stored patch is the edit area");
    CHECK(!strcmp(vs_client_patch(cl, 40)->name, "Stored Sound"), "bank list updated: %s", vs_client_patch(cl, 40)->name);
    CHECK(st->slot == 40 && !st->edited, "now on the stored slot");

    /* another bank: its names; presets cannot be stored into */
    vs_client_bank(cl, 9);
    run(3000);
    CHECK(unit.current == 9 && s->bank == 9, "bank 9 selected: %d", unit.current);
    CHECK(!strcmp(vs_client_patch(cl, 0)->name, "Pre2 Patch 11"), "preset 2 names: %s", vs_client_patch(cl, 0)->name);
    CHECK(!strcmp(st->name, "Pre2 Patch 11"), "its first patch: %s", st->name);
    int writes = unit.writes;
    vs_client_store(cl, 3, "Nope");
    run(500);
    CHECK(unit.writes == writes && events[VS_EV_ERROR] == 1 && error_arg == 0x12, "preset bank not written");
    shorts = shorts_sent;
    vs_client_load(cl, 5);
    run(800);
    CHECK(shorts_sent - shorts == 3, "bank known: bank select MSB, LSB, program change: %d", shorts_sent - shorts);
    vs_client_bank(cl, 0);
    run(3000);
    CHECK(!strcmp(vs_client_patch(cl, 40)->name, "Stored Sound"), "back on Internal 1");

    /* the unit goes away: lost, then found again */
    unit.silent = 1;
    run(3000);
    CHECK(events[VS_EV_LOST] == 1 && !vs_client_ready(cl), "lost");
    CHECK(!strcmp(vs_client_driver(cl), "vsr"), "map dropped");
    unit.silent = 0;
    run(3000);
    CHECK(events[VS_EV_FOUND] == 2, "found again: %d", events[VS_EV_FOUND]);

    vs_client_free(cl);
    vs_look_free(look);
    g_free(path);
    printf(failed ? "%d FAILED\n" : "roland: all passed\n", failed);
    return failed != 0;
}
