/* The roland driver of vs_client against an OS 1.07 emulator (os107emu.c), with looks/os107.json: data in separate
 * regions (System, Common, six parts, the sample of the part shown), a part selector kept by the client, the Sample
 * controls following the shown part's sample number (two 7-bit bytes), Load setting that number. Then a WAV made
 * fit for the unit (vs_vpw_convert) and sent through its drive (vs_vpw), and the sample's name read again.
 * usage: test_os107 LOOKS   (TEST_LOG=1 prints the traffic) */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "vs_client.h"
#include "vs_look.h"
#include "vs_vpw.h"
#include "os107emu.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct os107 unit;
static struct vs_client *cl;
static struct vs_vpw *vpw;
static uint64_t now = 1;
static int events[VS_EV_FOUND + 1];
static uint8_t inbox[256][300];
static int inlen[256], nin;

static void to_client(void *user, const uint8_t *m, int n)
{
    (void)user;
    if (nin < 256 && n <= 300) { memcpy(inbox[nin], m, (size_t)n); inlen[nin++] = n; }
}

static void io_send(void *user, const uint8_t *m, int n)
{
    (void)user;
    int before = nin;
    os107_midi(&unit, m, n, to_client, 0);
    if (getenv("TEST_LOG")) {                   /* TEST_LOG=1: every message, and whether the unit answered */
        printf("%s:", nin == before ? "no answer" : "answered");
        for (int i = 0; i < n && i < 16; i++) printf(" %02X", m[i]);
        printf("\n");
    }
}

static void io_short(void *user, int status, int d1, int d2)
{
    (void)user;
    uint8_t m[3] = { (uint8_t)status, (uint8_t)d1, (uint8_t)d2 };
    os107_midi(&unit, m, (status & 0xF0) == 0xC0 ? 2 : 3, to_client, 0);
}

static void event(void *user, enum vs_event e, int arg)
{
    (void)user;
    events[e]++;
    if (getenv("TEST_LOG")) printf("event %d %d at %llu\n", e, arg, (unsigned long long)now);
}

static void run(int ms)
{
    for (int t = 0; t < ms; t += 5) {
        now += 5;
        vs_client_tick(cl, now);
        if (vpw) vs_vpw_tick(vpw, now);
        if (vpw && vs_vpw_busy(vpw)) g_usleep(2000);    /* the copy runs in a real thread (and fsyncs): give it real time */
        int k = nin;
        nin = 0;
        for (int i = 0; i < k; i++)
            if (!vpw || !vs_vpw_input(vpw, inbox[i], inlen[i], now)) vs_client_input(cl, inbox[i], inlen[i], now);
    }
}

static int vpw_done, vpw_ok, vpw_percent;
static char vpw_text[256];
static void vpw_progress(void *user, int percent, const char *text) { (void)user; (void)text; vpw_percent = percent; }
static void vpw_finished(void *user, int ok, const char *text)
{
    (void)user;
    vpw_done++;
    vpw_ok = ok;
    snprintf(vpw_text, sizeof vpw_text, "%s", text);
}

/* a WAV of frames frames: 24-bit PCM, or 32-bit float when is_float */
static GBytes *wav(int channels, int rate, int frames, int is_float)
{
    int bytes = is_float ? 4 : 3, size = channels * bytes * frames;
    uint8_t *w = g_malloc0((size_t)(44 + 12 + size));
    memcpy(w, "RIFF", 4); w[4] = (uint8_t)(48 + size); w[5] = (uint8_t)((48 + size) >> 8); w[6] = (uint8_t)((48 + size) >> 16);
    memcpy(w + 8, "WAVEfmt ", 8); w[16] = 16; w[20] = is_float ? 3 : 1; w[22] = (uint8_t)channels;
    w[24] = (uint8_t)rate; w[25] = (uint8_t)(rate >> 8); w[26] = (uint8_t)(rate >> 16);
    w[32] = (uint8_t)(channels * bytes); w[34] = (uint8_t)(bytes * 8);
    memcpy(w + 36, "LIST", 4); w[40] = 4; memcpy(w + 44, "INFO", 4);                    /* a chunk to skip */
    memcpy(w + 48, "data", 4); w[52] = (uint8_t)size; w[53] = (uint8_t)(size >> 8); w[54] = (uint8_t)(size >> 16);
    for (int i = 0; i < frames * channels; i++) {
        uint8_t *p = w + 56 + i * bytes;
        if (is_float) { float f = i % 2 ? 2.0f : -0.5f; memcpy(p, &f, 4); }           /* 2.0 is clipped */
        else { p[0] = 0x00; p[1] = 0x00; p[2] = 0x40; }                                  /* +0.5 */
    }
    return g_bytes_new_take(w, (size_t)(56 + size));
}

/* a chunk of a RIFF file, or 0 */
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static const uint8_t *riff(const uint8_t *w, gsize n, const char *id, gsize *len)
{
    for (gsize i = 12; i + 8 <= n; ) {
        gsize l = le32(w + i + 4);
        if (l > n - i - 8) return 0;
        if (!memcmp(w + i, id, 4)) { *len = l; return w + i + 8; }
        i += 8 + l + (l & 1);
    }
    return 0;
}

/* SHA-1 of the encoder's chunks (vpfl vpsc vplp vpno vpdt rdmd), in that order */
#define ANALYSIS_SUM "eb9d48f5ccf6aa01de4cd45da3a8f4701ecd9b54"   /* VpEnc.dll on 4410 frames of 0x4000, stereo, BACKING, key 60 */
static char *analysis_sum(const uint8_t *w, gsize n)
{
    GChecksum *c = g_checksum_new(G_CHECKSUM_SHA1);
    static const char *const ids[] = { "vpfl", "vpsc", "vplp", "vpno", "vpdt", "rdmd" };
    for (unsigned k = 0; k < G_N_ELEMENTS(ids); k++) {
        gsize l; const uint8_t *p = riff(w, n, ids[k], &l);
        if (p) g_checksum_update(c, p, (gssize)l);
    }
    char *r = g_strdup(g_checksum_get_string(c));
    g_checksum_free(c);
    return r;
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
    char *path = g_build_filename(argv[1], "os107.json", NULL), *error = 0;
    struct vs_look *look = vs_look_load(path, &error);
    if (!look) { printf("FAIL %s\n", error); return 1; }
    const struct vs_rmap *map = look->map;
    CHECK(map->nmodel == 2 && map->nregions == 9, "the map: %d regions", map->nregions);
    CHECK(map->select_param >= 0 && map->indirect_param >= 0 && map->load_param == map->indirect_param, "selector and indirect");
    CHECK(map->nslots == 128 && map->synth.nbanks == 0, "128 samples, no banks");

    os107_init(&unit);
    unit.part[2][1] = 7;                                        /* part 3 plays sample 8 */
    unit.part[3][5] = 20;                                       /* part 4 pan L44 */
    unit.part[2][0x16] = 90;                                    /* part 3: C1 pitch depth +26 */
    struct vs_io io = { io_send, event, 0, io_short };
    cl = vs_client_new(&io);
    vs_client_probes(cl, &look->probe, 1);
    run(3000);
    CHECK(events[VS_EV_FOUND] == 1, "found by the probe");
    vs_client_use_map(cl, map);
    run(6000);
    const struct vs_synth *s = vs_client_synth(cl);
    const struct vs_state *st = vs_client_state(cl);
    CHECK(vs_client_ready(cl), "ready");
    CHECK(events[VS_EV_LOST] == 0, "no request left unanswered");
    CHECK(!strcmp(st->name, "NEW PERFORMANCE"), "performance name: %s", st->name);
    CHECK(!strcmp(vs_client_patch(cl, 0)->name, "Phrase 001") && !strcmp(vs_client_patch(cl, 127)->name, "Phrase 128"),
          "sample names: %s", vs_client_patch(cl, 127)->name);

    /* the mixer: one fixed block per part */
    int lvl1 = param(s, "P1 MIX", "Level"), ch2 = param(s, "P2 MIX", "Channel"), pan4 = param(s, "P4 MIX", "Pan");
    int smp3 = param(s, "P3 MIX", "Sample"), vo5 = param(s, "P5 KEYS", "Voices"), mfx = param(s, "MULTI-FX", "Type");
    CHECK(lvl1 >= 0 && ch2 >= 0 && pan4 >= 0 && smp3 >= 0 && vo5 >= 0 && mfx >= 0, "mixer parameters by page");
    CHECK(vs_client_value(cl, lvl1) == 100, "part 1 level: %d", vs_client_value(cl, lvl1));
    CHECK(!strcmp(vs_client_text(cl, ch2, vs_client_value(cl, ch2)), "2"), "part 2 channel 2: %s",
          vs_client_text(cl, ch2, vs_client_value(cl, ch2)));
    CHECK(!strcmp(vs_client_text(cl, pan4, vs_client_value(cl, pan4)), "-44"), "part 4 pan: %s",
          vs_client_text(cl, pan4, vs_client_value(cl, pan4)));
    CHECK(!strcmp(vs_client_text(cl, smp3, vs_client_value(cl, smp3)), "8"), "part 3 sample 8 (two bytes): %s",
          vs_client_text(cl, smp3, vs_client_value(cl, smp3)));
    CHECK(vs_client_value(cl, mfx) == unit.common[0], "MFX type: %d", vs_client_value(cl, mfx));
    vs_client_set(cl, pan4, 100);
    vs_client_set(cl, vo5, 4);
    run(100);
    CHECK(unit.part[3][5] == 100 && unit.common[0x66] == 4, "mixer writes: pan %d, voices %d", unit.part[3][5], unit.common[0x66]);

    /* the part shown, and its sample */
    int sel = map->select_param, c1p = param(s, "C1", "Pitch"), gain = param(s, "VOICE", "Wave gain");
    int loop = param(s, "PLAY", "Loop"), psmp = map->indirect_param;
    CHECK(c1p >= 0 && gain >= 0 && loop >= 0, "part and sample parameters by page");
    CHECK(vs_client_value(cl, sel) == 0 && st->slot == 0, "part 1 shown, its sample 001: %d", st->slot);
    CHECK(vs_client_value(cl, gain) == unit.sample[0][0], "sample 1 gain: %d", vs_client_value(cl, gain));
    vs_client_set(cl, sel, 2);
    run(300);
    CHECK(vs_client_value(cl, psmp) == 7 && st->slot == 7, "part 3 shown: sample %d, slot %d", vs_client_value(cl, psmp), st->slot);
    CHECK(vs_client_value(cl, c1p) == 90, "part 3 C1 pitch: %d", vs_client_value(cl, c1p));
    CHECK(vs_client_value(cl, gain) == unit.sample[7][0], "sample 8 gain: %d", vs_client_value(cl, gain));
    vs_client_set(cl, c1p, 30);
    vs_client_set(cl, loop, 1);
    int writes = unit.writes;
    run(100);
    CHECK(unit.part[2][0x16] == 30 && unit.part[0][0x16] == unit.part[1][0x16], "C1 pitch written to part 3 only");
    CHECK(unit.sample[7][0x24] == 1 && unit.sample[0][0x24] == 0, "loop written to sample 8 only");
    CHECK(unit.writes - writes == 2, "two bytes written: %d", unit.writes - writes);

    /* Load: the sample of the part shown, both bytes */
    vs_client_load(cl, 9);
    run(800);
    CHECK(os107_part_sample(&unit, 2) == 9 && unit.part[0][1] == 0, "part 3 plays sample 10: %d", os107_part_sample(&unit, 2));
    CHECK(st->slot == 9 && vs_client_value(cl, gain) == unit.sample[9][0], "sample 10 shown: %d %d", st->slot,
          vs_client_value(cl, gain));
    CHECK(!strcmp(vs_client_text(cl, smp3, vs_client_value(cl, smp3)), "10"), "the mixer follows: %s",
          vs_client_text(cl, smp3, vs_client_value(cl, smp3)));

    /* a program change on the unit (part 3's channel 3), seen by polling */
    uint8_t pc[2] = { 0xC2, 40 };
    os107_midi(&unit, pc, 2, to_client, 0);
    unit.sample[40][0x26] = 2;                                  /* sample 41 plays by step */
    run(1500);
    int play = param(s, "PLAY", "Playback");
    CHECK(st->slot == 40 && !strcmp(vs_client_text(cl, play, vs_client_value(cl, play)), "Step"),
          "the unit's program change: slot %d, %s", st->slot, vs_client_text(cl, play, vs_client_value(cl, play)));

    /* the other part again, then nothing to store */
    vs_client_set(cl, sel, 0);
    run(300);
    CHECK(st->slot == 0 && vs_client_value(cl, c1p) == unit.part[0][0x16], "part 1 again: slot %d", st->slot);
    int errors = events[VS_EV_ERROR];
    writes = unit.writes;
    vs_client_store(cl, 3, "Nope");
    run(300);
    CHECK(events[VS_EV_ERROR] == errors + 1 && unit.writes == writes, "store refused");

    /* a sample from a WAV, through the unit's drive */
    char name[VS_VPW_NAME + 1];
    GBytes *in = wav(2, 96000, 9600, 0), *out = vs_vpw_convert(g_bytes_get_data(in, 0), g_bytes_get_size(in), VS_VPW_BACKING, 60, &error);
    gsize n, cn;
    const uint8_t *o = out ? g_bytes_get_data(out, &n) : 0, *d = o ? riff(o, n, "data", &cn) : 0;
    CHECK(o && o[22] == 2 && o[24] == 0x44 && o[25] == 0xAC && o[34] == 16 && d && cn == 4410 * 4 && d[0] == 0 && d[1] == 0x40,
          "96 kHz 24-bit stereo made 44.1 kHz 16-bit: %s", error ? error : "");
    const uint8_t *fl0 = o ? riff(o, n, "vpfl", &cn) : 0, *sc = o ? riff(o, n, "vpsc", &cn) : 0;
    CHECK(fl0 && !memcmp(fl0, "0102", 4) && !memcmp(fl0 + 40, "LINR", 4) && le32(fl0 + 32) == 4410 * 4 && sc && sc[1] == VS_VPW_BACKING
          && riff(o, n, "vpno", &cn) && riff(o, n, "vpdt", &cn) && riff(o, n, "rdmd", &cn), "the VariPhrase chunks, BACKING");
    /* the encoder gives what V-Producer's VpEnc.dll gives for this sound (its chunks, all but the PCM) */
    char *sum = o ? analysis_sum(o, n) : 0;
    CHECK(sum && !strcmp(sum, ANALYSIS_SUM), "the analysis is VpEnc.dll's: %s", sum ? sum : "");
    g_free(sum);
    GBytes *fl = wav(3, 22050, 10, 1), *flo = vs_vpw_convert(g_bytes_get_data(fl, 0), g_bytes_get_size(fl), VS_VPW_SOLO, 48, &error);
    o = flo ? g_bytes_get_data(flo, &n) : 0;
    d = o ? riff(o, n, "data", &cn) : 0;
    gsize scn;
    sc = o ? riff(o, n, "vpsc", &scn) : 0;
    CHECK(d && cn == VS_VPW_MIN_FRAMES * 4 && d[0] == 0 && d[1] == 0xC0 && d[2] == 0xFF && d[3] == 0x7F && !d[cn - 1] && sc && sc[1] == VS_VPW_SOLO
          && sc[10] == 48, "float, three channels: two kept, clipped, silence up to the encoder's minimum, SOLO, key 48");
    CHECK(!vs_vpw_convert((const uint8_t *)"RIFF\0\0\0\0AIFF", 12, VS_VPW_BACKING, 60, &error) && error, "not a WAV");
    g_clear_pointer(&error, g_free);
    vs_vpw_name("/x/my kick (2).final.wav", name);
    CHECK(!strcmp(name, "MY_KICK_2_FI"), "name from the file: %s", name);
    vs_vpw_name("/x/.wav", name);
    CHECK(!strcmp(name, "SAMPLE"), "no name: %s", name);

    char *drive = g_dir_make_tmp("os107drive-XXXXXX", 0);
    struct vs_vpw_io vio = { io_send, vpw_progress, vpw_finished, 0 };
    vpw = vs_vpw_new(&vio);
    unit.drive = drive;
    CHECK(vs_vpw_start(vpw, drive, "MY_KICK", out, 4, now) && !vs_vpw_start(vpw, drive, "X", out, 5, now), "started, once");
    run(3000);
    char *left = g_build_filename(drive, "MY_KICK.vpw", NULL);
    CHECK(vpw_done == 1 && vpw_ok && vpw_percent == 100, "sent: %s", vpw_text);
    CHECK(unit.loads == 1 && !memcmp(unit.sample[4] + 0x2C, "MY_KICK     ", 12) && !unit.storage_open, "the unit loaded sample 5");
    CHECK(!g_file_test(left, G_FILE_TEST_EXISTS), "the file is not left on the drive");
    vs_client_reread(cl, 4);
    run(500);
    CHECK(!strcmp(vs_client_patch(cl, 4)->name, "MY_KICK"), "the name read again: %s", vs_client_patch(cl, 4)->name);
    unit.drive = 0;                                         /* the unit does not find the file */
    CHECK(vs_vpw_start(vpw, drive, "MY_KICK", out, 5, now), "again");
    run(3000);
    CHECK(vpw_done == 2 && !vpw_ok && strstr(vpw_text, "did not load MY_KICK.vpw (code 4: the file is not on its drive"), "refused: %s", vpw_text);
    CHECK(!g_file_test(left, G_FILE_TEST_EXISTS), "removed after a refusal too");
    g_rmdir(drive);
    g_free(left);
    g_free(drive);

    /* the tempo of a loop: 8 beats of clicks at 97 BPM, as a 16-bit 44.1 kHz WAV; none in a steady tone */
    {
        int frames = (int)lround(8 * 60.0 / 97 * 44100), size = frames * 2;
        uint8_t *w = g_malloc0((size_t)(44 + size));
        memcpy(w, "RIFF", 4); w[4] = (uint8_t)(36 + size); w[5] = (uint8_t)((36 + size) >> 8); w[6] = (uint8_t)((36 + size) >> 16);
        memcpy(w + 8, "WAVEfmt ", 8); w[16] = 16; w[20] = 1; w[22] = 1; w[24] = 0x44; w[25] = 0xAC; w[32] = 2; w[34] = 16;
        memcpy(w + 36, "data", 4); w[40] = (uint8_t)size; w[41] = (uint8_t)(size >> 8); w[42] = (uint8_t)(size >> 16);
        guint32 seed = 1;
        for (int b = 0; b < 8; b++)
            for (int i = 0; i < 3000; i++) {
                int at = (int)lround(b * 60.0 / 97 * 44100) + i;
                if (at >= frames) break;
                seed = seed * 1103515245 + 12345;
                int v = (int)((double)((int)(seed >> 16 & 0x7FFF) - 16384) * exp(-i / 400.0));
                w[44 + 2 * at] = (uint8_t)v; w[45 + 2 * at] = (uint8_t)(v >> 8);
            }
        GBytes *lp = g_bytes_new_take(w, (size_t)(44 + size));
        int t = vs_vpw_tempo(lp);
        CHECK(t == 970000, "tempo of a 97 BPM loop: %d", t);
        CHECK(!vs_vpw_tempo(out), "no tempo in a steady tone");
        g_bytes_unref(lp);
        vs_vpw_set_tempo(vpw, 6, 970000);
        run(300);
        const uint8_t *o = unit.wave[6];
        CHECK(o[0] == 0x00 && o[1] == 0x3B && o[2] == 0x1A && o[3] == 0x10, "Original Tempo written: %02X %02X %02X %02X",
              o[0], o[1], o[2], o[3]);
    }
    g_bytes_unref(in); g_bytes_unref(out); g_bytes_unref(fl); g_bytes_unref(flo);

    unit.silent = 1;
    run(3000);
    CHECK(events[VS_EV_LOST] == 1, "lost");

    vs_vpw_free(vpw);
    vs_client_free(cl);
    vs_look_free(look);
    g_free(path);
    printf(failed ? "%d FAILED\n" : "os107: all passed\n", failed);
    return failed != 0;
}
