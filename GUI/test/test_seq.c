/* The step sequencer (lib/vs_seq.c): timing, swing, gate, accent, slide and ties, scales, following the keyboard,
 * stopping, saving steps as text. */
#include <stdio.h>
#include <string.h>
#include <glib.h>
#include "vs_seq.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct { uint64_t at; int status, d1, d2; } ev[1024];
static int nev;
static void emit(void *u, uint64_t at, int status, int d1, int d2)
{
    (void)u;
    if (nev < 1024) { ev[nev].at = at; ev[nev].status = status; ev[nev].d1 = d1; ev[nev++].d2 = d2; }
}
/* the n-th event of a kind */
static int find(int status, int nth)
{
    for (int i = 0; i < nev; i++) if (ev[i].status == status && !nth--) return i;
    return -1;
}
static int count(int status)
{
    int n = 0;
    for (int i = 0; i < nev; i++) n += ev[i].status == status;
    return n;
}

#define STEP_US 125000ull           /* a 16th at 120 BPM */

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    /* scales */
    CHECK(vs_seq_semitones(0, 13) == 13 && vs_seq_semitones(2, 2) == 3 && vs_seq_semitones(2, 7) == 12 &&
          vs_seq_semitones(2, -1) == -2 && vs_seq_semitones(1, -7) == -12, "degrees to semitones");
    CHECK(vs_seq_rows(0) == 25 && vs_seq_rows(1) == 15 && vs_seq_rows(8) == 11, "rows");

    struct vs_seq *s = vs_seq_new(emit, 0);
    struct vs_pattern p;
    vs_pattern_init(&p);
    p.length = 4;
    p.scale = 0;                                    /* chromatic: degrees are semitones */
    p.step[0].degrees = 1u << 0;                    /* C3 */
    p.step[1].degrees = 1u << 3; p.step[1].accent = 1;             /* D#3, accented */
    p.step[2].degrees = 1u << 7; p.step[2].slide = 1;              /* G3 slides into */
    p.step[3].degrees = 1u << 12; p.step[3].octave = -1;           /* C3 (C4 an octave down) */
    vs_seq_set_pattern(s, &p);
    vs_seq_set_tempo(s, 120);

    /* plain playing */
    vs_seq_start(s, 1000000);
    vs_seq_render(s, 1000000 + 4 * STEP_US);
    CHECK(count(0x90) == 4, "four notes: %d", count(0x90));
    int a = find(0x90, 0), b = find(0x90, 1), c = find(0x90, 2), d = find(0x90, 3);
    CHECK(ev[a].d1 == 48 && ev[b].d1 == 51 && ev[c].d1 == 55 && ev[d].d1 == 48, "notes %d %d %d %d", ev[a].d1,
          ev[b].d1, ev[c].d1, ev[d].d1);
    CHECK(ev[a].at == 1005000 && ev[b].at == 1005000 + STEP_US, "16ths at 120 BPM: %llu",
          (unsigned long long)(ev[b].at - ev[a].at));
    CHECK(ev[a].d2 == 100 && ev[b].d2 == 127, "accent velocity");
    int off0 = find(0x80, 0);
    CHECK(ev[off0].d1 == 48 && ev[off0].at == ev[a].at + STEP_US / 2, "50 %% gate");
    /* the slide: G3 ends 1 ms after C3 began */
    int gof = -1;
    for (int i = 0; i < nev; i++) if (ev[i].status == 0x80 && ev[i].d1 == 55) gof = i;
    CHECK(gof > d && ev[gof].at == ev[d].at + 1000, "slide: legato off %lld us after the next on",
          gof >= 0 ? (long long)(ev[gof].at - ev[d].at) : -1);
    CHECK(vs_seq_position(s, ev[c].at + 10) == 2, "position");

    /* stop: the note still sounding ends now, the scheduled ones are dropped */
    nev = 0;
    vs_seq_stop(s, ev[d].at + 10);
    CHECK(nev == 3 && ev[0].status == 0 && count(0x80) == 2, "stop: drop, then offs for C3 and the sliding G3 (%d)", nev);
    CHECK(vs_seq_position(s, 0) == -1, "stopped");

    /* a tie: sliding into the same note does not play it again */
    p.step[2].degrees = 1u << 3; p.step[2].slide = 1;              /* D#3 slides into D#3 */
    p.step[3].degrees = 1u << 3; p.step[3].octave = 0;
    vs_seq_set_pattern(s, &p);
    nev = 0;
    vs_seq_start(s, 0);
    vs_seq_render(s, 4 * STEP_US);
    CHECK(count(0x90) == 3, "tied: three note ons: %d", count(0x90));
    vs_seq_stop(s, 4 * STEP_US);

    /* swing: the second 16th of a pair comes later */
    p.swing = 66;
    vs_seq_set_pattern(s, &p);
    nev = 0;
    vs_seq_start(s, 0);
    vs_seq_render(s, 2 * STEP_US);
    a = find(0x90, 0); b = find(0x90, 1);
    CHECK(ev[b].at - ev[a].at == 2 * STEP_US * 66 / 100, "swing 66 %%: %llu", (unsigned long long)(ev[b].at - ev[a].at));
    vs_seq_stop(s, 2 * STEP_US);
    p.swing = 50;

    /* follow the keyboard: transpose, in a minor scale */
    vs_pattern_init(&p);
    p.length = 2;
    p.step[0].degrees = 1u << 0;
    p.step[1].degrees = 1u << 2;                    /* the third degree: a minor third */
    vs_seq_set_pattern(s, &p);
    vs_seq_set_follow(s, VS_SEQ_FOLLOW_OFF, 0);
    CHECK(vs_seq_key(s, 60, 1, 0) == 0, "follow off: keys are played as usual");
    vs_seq_set_follow(s, VS_SEQ_FOLLOW_TRANSPOSE, 0);
    CHECK(vs_seq_key(s, 60, 0, 0) == 0, "releasing a key it never took: not its own");
    nev = 0;
    CHECK(vs_seq_key(s, 52, 1, 0) == 1 && vs_seq_running(s), "a key starts it");
    vs_seq_render(s, 2 * STEP_US);
    a = find(0x90, 0); b = find(0x90, 1);
    CHECK(ev[a].d1 == 52 && ev[b].d1 == 55, "transposed to E, minor: %d %d", ev[a].d1, ev[b].d1);
    vs_seq_key(s, 52, 0, 2 * STEP_US);
    CHECK(!vs_seq_running(s), "releasing it stops it");

    /* in key: C minor stays C minor; D moves it one degree (D, F) */
    vs_seq_set_follow(s, VS_SEQ_FOLLOW_KEY, 0);
    nev = 0;
    vs_seq_key(s, 50, 1, 0);
    vs_seq_render(s, 2 * STEP_US);
    a = find(0x90, 0); b = find(0x90, 1);
    CHECK(ev[a].d1 == 50 && ev[b].d1 == 53, "in key from D: %d %d", ev[a].d1, ev[b].d1);
    vs_seq_key(s, 50, 0, 2 * STEP_US);

    /* latch: keeps playing after the key is let go */
    vs_seq_set_follow(s, VS_SEQ_FOLLOW_TRANSPOSE, 1);
    vs_seq_key(s, 48, 1, 0);
    vs_seq_key(s, 48, 0, 1000);
    CHECK(vs_seq_running(s), "latched");
    vs_seq_stop(s, 2000);

    /* chord, mono: an arpeggio of the keys held */
    vs_seq_set_follow(s, VS_SEQ_FOLLOW_CHORD, 0);
    p.step[1].degrees = 1u << 0;
    vs_seq_set_pattern(s, &p);
    nev = 0;
    vs_seq_key(s, 48, 1, 0);
    vs_seq_key(s, 52, 1, 0);
    vs_seq_key(s, 55, 1, 0);
    vs_seq_render(s, 3 * STEP_US);
    a = find(0x90, 0); b = find(0x90, 1); c = find(0x90, 2);
    CHECK(ev[a].d1 == 48 && ev[b].d1 == 52 && ev[c].d1 == 55, "arpeggio: %d %d %d", ev[a].d1, ev[b].d1, ev[c].d1);
    vs_seq_stop(s, 3 * STEP_US);

    /* chord, poly: every key on a step */
    p.mode = VS_SEQ_POLY;
    vs_seq_set_pattern(s, &p);
    nev = 0;
    vs_seq_start(s, 0);
    vs_seq_render(s, STEP_US / 2);
    CHECK(count(0x90) == 3, "poly chord: %d notes", count(0x90));
    vs_seq_stop(s, STEP_US);

    /* steps as text */
    vs_pattern_init(&p);
    p.step[0].degrees = 5; p.step[0].octave = -1; p.step[0].accent = 1; p.step[0].slide = 1;
    p.step[31].degrees = 1u << 24;
    char *t = vs_pattern_steps_text(&p);
    struct vs_pattern q;
    vs_pattern_init(&q);
    CHECK(vs_pattern_steps_parse(&q, t) && !memcmp(q.step, p.step, sizeof p.step), "steps as text: %s", t);
    CHECK(!vs_pattern_steps_parse(&q, "zz"), "bad text refused");
    g_free(t);

    /* random patterns stay in their scale's rows */
    p.scale = 8;
    vs_pattern_random(&p, 1234);
    int rests = 0, outside = 0;
    for (int i = 0; i < VS_SEQ_STEPS; i++) {
        rests += !p.step[i].degrees;
        outside += (p.step[i].degrees >> vs_seq_rows(8)) != 0;
    }
    CHECK(rests > 0 && rests < VS_SEQ_STEPS && !outside, "random: %d rests, %d outside", rests, outside);

    /* VariOS-303 patterns: there and back */
    uint8_t tb[VS_TB303_BYTES] = { 0 }, back[VS_TB303_BYTES];
    const uint8_t notes[16] = { 0, 3, 12, 7, 0, 10, 5, 0, 0, 2, 12, 12, 3, 0, 7, 11 };
    for (int i = 0; i < 16; i++) {
        tb[i] = notes[i];
        tb[32 + i] = (uint8_t)(i % 3);
        tb[48 + i] = i % 4 == 0;
        tb[64 + i] = i == 7;
    }
    tb[16 + 3] = 1;                                 /* glide into step 4 */
    for (int i = 0; i < 16; i++) if (tb[i] == 12) tb[32 + i] = 0;      /* a tie has no octave of its own */
    vs_pattern_init(&p);
    p.root = 50;
    vs_pattern_from_tb303(&p, tb);
    CHECK(p.root == 48 && p.length == 16 && p.scale == 0 && p.mode == VS_SEQ_MONO, "imported: root %d", p.root);
    CHECK(p.step[1].degrees == 1u << 3 && p.step[1].slide && p.step[2].degrees == p.step[1].degrees,
          "a tie: step 2 slides into the same note");
    CHECK(p.step[2].slide, "glide into step 4: step 3 slides");
    CHECK(!p.step[7].degrees, "a muted step is a rest");
    CHECK(p.step[0].octave == -1 && p.step[1].octave == 0 && p.step[3].octave == -1, "octaves: %d %d %d",
          p.step[0].octave, p.step[1].octave, p.step[3].octave);
    vs_pattern_to_tb303(&p, back);
    int same = 1;
    for (int i = 0; i < 16; i++) {
        if (tb[64 + i]) { same &= back[64 + i] == 1; continue; }
        same &= back[i] == tb[i] && back[48 + i] == tb[48 + i] && back[16 + i] == tb[16 + i] &&
                (tb[i] == 12 || back[32 + i] == tb[32 + i]);
        if (!same) { printf("step %d: %d/%d %d/%d\n", i + 1, back[i], tb[i], back[32 + i], tb[32 + i]); break; }
    }
    CHECK(same, "VariOS-303 pattern there and back");

    vs_seq_free(s);
    printf(failed ? "%d FAILED\n" : "seq: all passed\n", failed);
    return failed != 0;
}
