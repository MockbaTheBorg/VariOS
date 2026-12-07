/* MOD-CZ engine against Model X: the eight CZ waves, then whole-voice renders with several settings.
 * Whole-voice renders leave noise out (Model X uses a different
 * random source); the generators are checked for level. Differences from the original on purpose:
 * sustain follows the knob while held (not exercised here: patches do not change during a note).
 * Built with MX_TEST_EXACT_EXP2: the engine's exp2 approximation (relative error 2e-6) would otherwise show
 * as slow phase drift against the reference. Also built with MX_TEST_FULL_RATE: the reduced update rates under
 * modulation are compared separately (test/ratecmp.py). */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "patch.h"
#include "../engine.c"

float ref_cz(int wave, float phase, float shape);
void ref_run(const uint8_t *v, int note, int gate, int n, float *out);
uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;

static int failures;

static void check_waves(void)
{
    for (int w = 0; w < 8; w++) {
        double worst = 0;
        for (int si = 1; si <= 99; si++)
            for (int pi = 0; pi < 2000; pi++) {
                float s = si / 100.0f, p = pi / 2000.0f, r1 = 1.0f / (1.0f - s);
                double e = fabs(cz_wave(w, p, s, r1, s * r1, s / (1.0f + s)) - ref_cz(w, p, s));
                if (e > worst) worst = e;
            }
        printf("wave %d: max error %.2e %s\n", w, worst, worst < 2e-3 ? "ok" : "FAIL");
        failures += worst >= 2e-3;
    }
}

struct set { int p, v; };

static void check_voice(const char *name, const struct set *s, int ns, int note)
{
    enum { BLOCKS = 700, GATE = 500 };
    static float ref[BLOCKS * N], got[BLOCKS * N];
    instrument_init();
    lfo_phase = 0.0f; last_cv = 0.0f;
    va_patch_load(0);
    mx_set(P_SPREAD, 0);
    mx_set(P_VOLUME, 40);
    for (int i = 0; i < ns; i++) mx_set(s[i].p, s[i].v);
    apply_dirty();
    for (int i = 0; i < MAX_VOICES; i++) for (int j = 0; j < 3; j++) voices[i].ph[j] = 0.0f;
    uint8_t vals[NPARAM];
    for (int p = 0; p < NPARAM; p++) vals[p] = mx_value[p];
    ref_run(vals, note, GATE * N, BLOCKS * N, ref);
    for (int b = 0; b < BLOCKS; b++) {
        uint8_t on[3] = { 0x90, (uint8_t)note, 100 }, off[3] = { 0x80, (uint8_t)note, 0 };
        if (b == 0) instrument_midi(on);
        if (b == GATE) instrument_midi(off);
        va_bus_t bus;
        instrument_render(bus);
        for (int i = 0; i < N; i++) got[b * N + i] = bus[i][0] / OUT_SCALE;
    }
    double err = 0, sig = 0;
    float x1 = 0, y1 = 0;                       /* the engine's output stage: gain, DC blocker, soft clip */
    for (int i = 0; i < BLOCKS * N; i++) {
        float x = ref[i] * GAIN;
        y1 = x - x1 + DC_POLE * y1;
        x1 = x;
        double r = sat(y1);
        err += (got[i] - r) * (got[i] - r);
        sig += r * r;
    }
    double db = 10 * log10(err / (sig + 1e-30) + 1e-30), level = 10 * log10(sig / (BLOCKS * N) + 1e-30);
    int ok = db < -60 && level > -60;
    printf("%-22s level %6.1f dB, difference %6.1f dB %s\n", name, level, db, ok ? "ok" : "FAIL");
    failures += !ok;
}

/* both noise generators: finite, and the level of Model X's (pink: 8 rows of uniforms / 8, white: normal / 2) */
static void check_noise(int white, double rms_want)
{
    instrument_init();
    P.white = white;
    struct voice *v = &voices[0];
    double sum = 0, sq = 0;
    int n = 0, bad = 0;
    for (int b = 0; b < 20000; b++) {
        noise_block(v);
        for (int i = 0; i < N; i++, n++) {
            if (!isfinite(B.noise[i])) bad++;
            sum += B.noise[i]; sq += (double)B.noise[i] * B.noise[i];
        }
    }
    double rms = sqrt(sq / n), mean = sum / n;
    int ok = !bad && fabs(rms / rms_want - 1) < 0.15 && fabs(mean) < 0.03 && voices[1].pink_frame == -1;
    printf("%s noise: rms %.3f (expected %.3f), mean %+.4f, non-finite %d %s\n", white ? "white" : "pink",
           rms, rms_want, mean, bad, ok ? "ok" : "FAIL");
    failures += !ok;
}

/* Split: with the shape knob and amount equal to cutoff and contour it sounds like the linked setting; and
 * the filter can then move without moving the wave shape. */
static void check_split(void)
{
    enum { BLOCKS = 300 };
    static float a[BLOCKS * N], b[BLOCKS * N];
    float *out[2] = { a, b };
    for (int split = 0; split < 2; split++) {
        instrument_init();
        lfo_phase = 0.0f; last_cv = 0.0f;
        va_patch_load(0);
        mx_set(P_CUTOFF, 50); mx_set(P_CONTOUR, 90); mx_set(P_SHAPE, 50); mx_set(P_SCONT, 90); mx_set(P_SPLIT, split);
        for (int k = 0; k < BLOCKS; k++) {
            uint8_t on[3] = { 0x90, 50, 100 };
            if (k == 0) instrument_midi(on);
            va_bus_t bus;
            instrument_render(bus);
            for (int i = 0; i < N; i++) out[split][k * N + i] = bus[i][0];
        }
    }
    int same = !memcmp(a, b, sizeof a);
    printf("split with equal settings: %s\n", same ? "identical to linked ok" : "FAIL");
    failures += !same;

    for (int modulated = 0; modulated < 2; modulated++) {
        instrument_init();
        va_patch_load(0);
        mx_set(P_CUTOFF, 20); mx_set(P_CONTOUR, 127); mx_set(P_FA, 60);
        mx_set(P_SPLIT, 1); mx_set(P_SHAPE, 100); mx_set(P_SCONT, 0);
        if (modulated) { mx_set(P_DEPTH, 40); mx_set(P_FMOD, 1); mx_set(P_MIX, 127); }
        uint8_t on[3] = { 0x90, 50, 100 };
        instrument_midi(on);
        float want = log_pot(100 / 127.0f), shape_error = 0, lo = 1, hi = 0;
        for (int k = 0; k < BLOCKS; k++) {
            va_bus_t bus;
            instrument_render(bus);
            for (int i = 0; i < N; i++) {
                shape_error = fmaxf(shape_error, fabsf(B.w[0].shape[i] - want));
                lo = fminf(lo, B.cut[i]); hi = fmaxf(hi, B.cut[i]);
            }
        }
        int ok = shape_error < 1e-6f && hi - lo > 0.15f;
        printf("split, filter %s: shape error %.1e, cutoff %.2f..%.2f %s\n", modulated ? "modulated" : "swept",
               shape_error, lo, hi, ok ? "ok" : "FAIL");
        failures += !ok;
    }
}

/* ---------- modulation matrix ---------- */

static void slot(int n, int src, int dst, int amount)
{
    mx_set(P_SLOT1 + 3 * n, src); mx_set(P_SLOT1 + 3 * n + 1, dst); mx_set(P_SLOT1 + 3 * n + 2, amount);
}

static void play(int blocks, float *out)
{
    for (int k = 0; k < blocks; k++) {
        va_bus_t bus;
        instrument_render(bus);
        if (out) for (int i = 0; i < N; i++) out[k * N + i] = bus[i][0] / OUT_SCALE;
    }
}

/* one note with all three oscillators on and the given modulation setting */
static void start(const struct set *s, int ns)
{
    instrument_init();
    lfo_phase = 0.0f; last_cv = 0.0f; wheel = 0.0f;
    va_patch_load(0);
    mx_set(P_L2, 90); mx_set(P_L3, 90); mx_set(P_T2, 70); mx_set(P_CUTOFF, 60); mx_set(P_EMPH, 50); mx_set(P_CONTOUR, 60);
    for (int i = 0; i < ns; i++) mx_set(s[i].p, s[i].v);
    for (int i = 0; i < MAX_VOICES; i++) for (int j = 0; j < 3; j++) voices[i].ph[j] = 0.0f;
}
static void note(void) { uint8_t on[3] = { 0x90, 50, 100 }; instrument_midi(on); }

/* Routed from the mod wheel at 0, every destination at once must sound as with empty slots, on every
 * engine path (still pitch, glide, slow and audio-rate modulation, oscillator 3 feedback). */
static void check_matrix_neutral(void)
{
    static const struct { const char *name; struct set s[6]; int n; } path[] = {
        { "no modulation", { { P_CUTOFF, 60 } }, 1 },
        { "glide", { { P_GLIDE, 60 } }, 1 },
        { "LFO modulation", { { P_DEPTH, 30 }, { P_MIX, 127 }, { P_OSCMOD, 1 }, { P_FMOD, 1 } }, 4 },
        { "noise modulation", { { P_DEPTH, 10 }, { P_MIX, 127 }, { P_MODR, 0 }, { P_FMOD, 1 }, { P_NOISE, 60 } }, 5 },
        { "osc 3 feedback", { { P_DEPTH, 10 }, { P_OSCMOD, 1 }, { P_FMOD, 1 }, { P_O3KBD, 0 } }, 4 },
    };
    enum { BLOCKS = 200 };
    static float a[BLOCKS * N], b[BLOCKS * N];
    for (unsigned k = 0; k < sizeof path / sizeof path[0]; k++) {
        double worst = 0, level = 0;
        for (int group = 0; group < 2; group++) {               /* 11 destinations in two sets of up to 6 slots */
            start(path[k].s, path[k].n);
            if (k == 1) { uint8_t on[3] = { 0x90, 40, 100 }; instrument_midi(on); }
            note(); play(BLOCKS, a);
            start(path[k].s, path[k].n);
            for (int n = 0; n < NSLOTS && group * NSLOTS + n < NDST; n++) slot(n, S_WHEEL, group * NSLOTS + n, 127);
            if (k == 1) { uint8_t on[3] = { 0x90, 40, 100 }; instrument_midi(on); }
            note(); play(BLOCKS, b);
            for (int i = 0; i < BLOCKS * N; i++) {
                worst = fmax(worst, fabs(a[i] - b[i]));
                level = fmax(level, fabs(a[i]));
            }
        }
        int ok = level > 0.01 && worst < 2e-3;
        printf("matrix at zero, %-18s peak %.3f, largest difference %.1e %s\n", path[k].name, level, worst, ok ? "ok" : "FAIL");
        failures += !ok;
    }
}

#define EXPECT(what, c) do { int ok_ = (c); printf("matrix %-52s %s\n", what, ok_ ? "ok" : "FAIL"); failures += !ok_; } while (0)

static int near(float a, float b) { return fabsf(a - b) < 2e-3f; }

static void check_matrix_targets(void)
{
    static const struct set none[] = { { P_CONTOUR, 0 } };
    const float vel = 100 / 127.0f, full = 1.0f;
    static const struct set open_wave[] = { { P_CONTOUR, 0 }, { P_CUTOFF, 120 } };    /* room below the shape */
    start(open_wave, 2);
    slot(0, S_VEL, D_SHP2, 32);                 /* amount -32/63 */
    slot(1, S_VEL, D_CUT, 80);                  /* +16/63 */
    slot(2, S_VEL, D_LVL1, 0);                  /* -1: level 127 minus velocity */
    slot(3, S_VEL, D_EMPH, 127);
    slot(4, S_VEL, D_PIT3, 127);                /* +2 octaves times velocity */
    note(); play(4, 0);
    float base = clampf(P.cutoff, 0.01f, 0.99f);
    EXPECT("shape of osc 2 moves, the shared shape does not",
           near(B.w[0].shape[31], base) && near(B.w[2].shape[31], base - vel * 32 / 63.0f));
    EXPECT("cutoff offset", near(B.cut[31], clampf(P.cutoff + vel * 16 / 63.0f, 0, 1)) && B.cut[31] > P.cutoff + 0.1f);
    EXPECT("level of osc 1", near(B.m[D_LVL1][31], clampf(full - vel, 0, 1)));
    EXPECT("emphasis", near(B.m[D_EMPH][31], 1.4f * clampf(P.emph + vel, 0, 1)));
    EXPECT("pitch of osc 3: +2 octaves x velocity", fabsf(B.m[D_PIT3][31] / powf(2.0f, 2 * vel) - 1) < 1e-4f);

    /* pitch is heard: the phase of oscillator 3 advances faster by that factor */
    float ph0 = voices[0].ph[2];
    play(1, 0);
    float moved = voices[0].ph[2] - ph0;
    moved -= floorf(moved);
    float inc = C4_INC * powf(2.0f, P.oct[2] + P.tune + (50 - 60) / 12.0f + 2 * vel) * (1 + voices[0].det[2] * P.spread);
    float want = 32 * inc - floorf(32 * inc);
    EXPECT("pitch moves the oscillator", fabsf(moved - want) < 2e-3f || fabsf(fabsf(moved - want) - 1) < 2e-3f);

    /* an envelope moves a shape over time, and releases */
    start(none, 1);
    mx_set(P_CUTOFF, 30); mx_set(P_EA_A, 60); mx_set(P_EA_S, 127); mx_set(P_EA_D, 40);
    slot(0, S_ENVA, D_SHP1, 127);
    note();
    play(2, 0); float early = B.w[1].shape[31];
    play(1200, 0); float late = B.w[1].shape[31];
    EXPECT("envelope A opens the shape of osc 1", early < late - 0.2f && near(B.w[0].shape[31], clampf(P.cutoff, .01f, .99f)));
    uint8_t off[3] = { 0x80, 50, 0 };
    instrument_midi(off); play(200, 0);
    EXPECT("... and it falls after note off", voices[0].x[0].v < 0.9f);

    /* a level slot makes an oscillator with level 0 audible */
    static const struct set silent[] = { { P_L1, 0 }, { P_L2, 0 }, { P_L3, 0 } };
    static float out[100 * N];
    start(silent, 3);
    slot(0, S_LENV, D_LVL2, 127);
    note(); play(100, out);
    float peak = 0;
    for (int i = 0; i < 100 * N; i++) peak = fmaxf(peak, fabsf(out[i]));
    EXPECT("level from the matrix alone is audible", peak > 0.01f);
}

/* random patches with random slots, notes and controllers: finite output (also run with sanitizers) */
static void check_matrix_random(void)
{
    unsigned x = 12345, bad = 0;
    float peak = 0;
    instrument_init();
    for (int k = 0; k < 4000; k++) {
        for (int c = 0; c < 6; c++) {
            x = x * 1103515245u + 12345u;
            int p = (x >> 16) % NPARAM, v = (x >> 4) % (va_param_max(&mx_params[p]) + 1);
            if (c & 1) { p = P_SLOT1 + (x >> 16) % (3 * NSLOTS); v = (x >> 4) % (va_param_max(&mx_params[p]) + 1); }
            mx_set(p, v);
        }
        x = x * 1103515245u + 12345u;
        uint8_t m[3] = { (uint8_t)((x & 3) == 0 ? 0x80 : (x & 3) == 1 ? 0xB0 : 0x90), (uint8_t)((x >> 8) % 90 + 20),
                         (uint8_t)((x >> 20) % 127 + 1) };
        if (m[0] == 0xB0) m[1] = 1;
        instrument_midi(m);
        for (int b = 0; b < 3; b++) {
            va_bus_t bus;
            instrument_render(bus);
            for (int i = 0; i < N; i++) {
                float y = bus[i][0] / OUT_SCALE;
                if (!isfinite(y)) bad++;
                peak = fmaxf(peak, fabsf(y));
            }
        }
    }
    printf("matrix random patches: non-finite %u, peak %.3f %s\n", bad, peak, !bad && peak <= 1.0f ? "ok" : "FAIL");
    failures += bad || peak > 1.0f;
}

/* ---------- mono, legato, unison ---------- */

static void midi3(int st, int a, int b) { uint8_t m[3] = { (uint8_t)st, (uint8_t)a, (uint8_t)b }; instrument_midi(m); }
static int sounding(void) { int n = 0; for (int i = 0; i < MAX_VOICES; i++) n += voices[i].l.state != E_IDLE; return n; }
static int gated(void) { int n = 0; for (int i = 0; i < MAX_VOICES; i++) n += voices[i].gate; return n; }

static void voice_setup(int mode, int unison)
{
    instrument_init();
    lfo_phase = 0.0f; last_cv = 0.0f;
    va_patch_load(0);
    mx_set(P_VMODE, mode); mx_set(P_UNI, unison - 1); mx_set(P_LA, 20); mx_set(P_FA, 20);               /* attack over well within 800 blocks */
    play(1, 0);
}

#define VOICE(what, c) do { int ok_ = (c); printf("voice mode: %-48s %s\n", what, ok_ ? "ok" : "FAIL"); failures += !ok_; } while (0)

static void check_voice_modes(void)
{
    for (int mode = VM_MONO; mode <= VM_LEGATO; mode++) {
        voice_setup(mode, 1);
        midi3(0x90, 48, 100); play(800, 0);                     /* past the attack */
        int before = voices[0].l.state;
        midi3(0x90, 55, 60);
        int after = voices[0].l.state;
        VOICE(mode == VM_MONO ? "mono: a second key retriggers" : "legato: a second key does not retrigger",
              before != E_ATTACK && (mode == VM_MONO ? after == E_ATTACK : after == before));
        VOICE("one voice, newest key", sounding() == 1 && voices[0].note == 55);
        midi3(0x80, 55, 0);
        VOICE("back to the key still held", voices[0].note == 48 && voices[0].gate);
        midi3(0x80, 70, 0);
        VOICE("a stray note off changes nothing", voices[0].note == 48 && voices[0].gate);
        midi3(0x80, 48, 0);
        VOICE("released when no key is left", gated() == 0 && voices[0].l.state == E_RELEASE);
        midi3(0x90, 50, 90);
        VOICE("the next key starts the envelopes", voices[0].l.state == E_ATTACK && voices[0].gate);
        midi3(0xB0, 64, 127); midi3(0x80, 50, 0);
        VOICE("sustain pedal holds it", voices[0].held && voices[0].l.state != E_RELEASE);
        midi3(0xB0, 64, 0);
        VOICE("pedal up releases", voices[0].l.state == E_RELEASE && !voices[0].held);
    }
    voice_setup(VM_MONO, 4);
    midi3(0x90, 48, 100); play(2, 0);
    VOICE("unison 4: four voices on one note", sounding() == 4 && voices[3].note == 48);
    VOICE("spread -1 .. 1, level 1/2 each", voices[0].upos == -1.0f && voices[3].upos == 1.0f && voices[0].gain == 0.5f);
    for (int i = 0; i < 4; i++) voices[i].ph[0] = 0.0f;
    float ph[4];
    play(1, 0);
    for (int i = 0; i < 4; i++) ph[i] = voices[i].ph[0];
    VOICE("detuned: the phases advance differently", ph[0] < ph[1] && ph[1] < ph[2] && ph[2] < ph[3]);
    midi3(0x80, 48, 0);
    VOICE("all four release", gated() == 0);
    voice_setup(VM_MONO, 8);
    mx_set(P_UDET, 127); mx_voices = 4;
    play(2, 0); midi3(0x90, 48, 100); play(2, 0);
    VOICE("unison limited to the voice setting", sounding() == 4 && voices[3].upos == 1.0f);
    mx_voices = DEF_VOICES;
    midi3(0xB0, 114, 0);                                       /* CC: back to poly while the key is down */
    play(1, 0);
    VOICE("changing the mode releases the notes", gated() == 0);
    midi3(0xC0, 0, 0); play(1, 0);
    midi3(0x90, 48, 100); midi3(0x90, 52, 100); midi3(0x90, 55, 100); play(2, 0);
    VOICE("poly again: three voices, full level", gated() == 3 && voices[0].upos == 0.0f && voices[0].gain == 1.0f);

    /* a mono patch selected right before a note (no block in between) plays that note in mono */
    voice_setup(VM_POLY, 1);
    midi3(0xB0, 114, 50); midi3(0x90, 48, 100); midi3(0x90, 52, 100); play(2, 0);
    VOICE("a mode change applies to the next note at once", gated() == 1 && voices[0].note == 52);
}

/* the CPU display rises at once and falls again within a second, with no Panic */
static void check_load_meter(void)
{
    instrument_init();
    load_peak = load_blocks = 0; mx_cpu_peak = 0;
    load_meter(VA_BLOCK_TICKS * 7 / 10 + 1);
    uint32_t rise = mx_cpu_peak;
    for (int i = 0; i < LOAD_BLOCKS - 1; i++) load_meter(VA_BLOCK_TICKS / 50 + 1);
    uint32_t held = mx_cpu_peak;                /* first window: still shows the busy block */
    for (int i = 0; i < LOAD_BLOCKS; i++) load_meter(VA_BLOCK_TICKS / 50 + 1);
    uint32_t fell = mx_cpu_peak;
    int ok = rise == 70 && held == 70 && fell == 2;
    printf("CPU display: %u %%, then %u %%, then %u %% %s\n", rise, held, fell, ok ? "ok" : "FAIL");
    failures += !ok;
}

/* the sound goes to the multi-effect's inputs only while one is chosen and running; otherwise nothing changes */
static void check_mfx_routing(void)
{
    instrument_init();
    va_patch_load(0); mx_set(P_REVERB, 80);
    uint8_t on[3] = { 0x90, 50, 100 };
    instrument_midi(on);
    play(20, 0);
    static const char *const when[] = { "no effect", "chosen, not yet loaded", "running", "switched off again" };
    for (int step = 0; step < 4; step++) {
        if (step == 1) mx_set(P_MFTYPE, 1);
        if (step == 2) mx_fx_poll();                            /* the effects task runs (synchronous on the PC) */
        if (step == 3) { mx_set(P_MFTYPE, 0); mx_fx_poll(); }
        va_bus_t bus;
        double peak[VA_BUS_CHANNELS] = { 0 };
        for (int b = 0; b < 40; b++) {
            instrument_render(bus);
            for (int i = 0; i < N; i++)
                for (int c = 0; c < VA_BUS_CHANNELS; c++) peak[c] = fmax(peak[c], fabs(bus[i][c]));
        }
        int mfx = step == 2;
        int ok = (peak[0] > 0) == !mfx && (peak[1] > 0) == !mfx && (peak[4] > 0) == mfx && (peak[5] > 0) == mfx &&
                 peak[2] > 0 && peak[6] == 0 && peak[7] == 0;
        printf("multi-effect routing, %-24s main %s, effect inputs %s %s\n", when[step], peak[0] > 0 ? "on " : "off",
               peak[4] > 0 ? "on " : "off", ok ? "ok" : "FAIL");
        failures += !ok;
    }
}

/* the send knobs reach their bus slots (0.9 lost the chorus send: a range check swallowed the parameter) */
static void check_sends(void)
{
    static const struct { const char *what; int type, send; double reverb, chorus; } c[] = {
        { "nothing sent", 0, 80, 0, 0 },                        /* chorus "keep": its send stays shut */
        { "chorus chosen", 3, 127, 0, 1 },
        { "chorus chosen, half", 3, 64, 0, 0.254 },
        { "chorus off", 1, 127, 0, 0 },
    };
    for (unsigned k = 0; k < 5; k++) {
        instrument_init();
        va_patch_load(0);
        if (k < 4) { mx_set(P_CHTYPE, c[k].type); mx_set(P_CHSEND, c[k].send); }
        else mx_set(P_REVERB, 127);
        uint8_t on[3] = { 0x90, 50, 100 };
        instrument_midi(on);
        double peak[VA_BUS_CHANNELS] = { 0 };
        for (int b = 0; b < 100; b++) {
            va_bus_t bus;
            instrument_render(bus);
            for (int i = 0; i < N; i++)
                for (int s = 0; s < VA_BUS_CHANNELS; s++) peak[s] = fmax(peak[s], fabs(bus[i][s]));
        }
        double rev = peak[2] / peak[0], cho = peak[3] / peak[0];
        double want_rev = k < 4 ? c[k].reverb : 1, want_cho = k < 4 ? c[k].chorus : 0;
        int ok = peak[0] > 0 && fabs(rev - want_rev) < 0.01 && fabs(cho - want_cho) < 0.01;
        printf("sends, %-20s reverb %.3f chorus %.3f %s\n", k < 4 ? c[k].what : "reverb full", rev, cho, ok ? "ok" : "FAIL");
        failures += !ok;
    }
}

#define RUN(name, note, ...) do { static const struct set s[] = { __VA_ARGS__ }; \
    check_voice(name, s, sizeof s / sizeof s[0], note); } while (0)

int main(void)
{
    check_waves();
    check_noise(0, sqrt(8.0 / 12) / 8);
    check_noise(1, 0.5);
    check_split();
    check_matrix_neutral();
    check_matrix_targets();
    check_matrix_random();
    check_voice_modes();
    check_load_meter();
    check_sends();
    check_mfx_routing();
    RUN("init", 48, { P_VOLUME, 40 });
    RUN("contour+emphasis", 48, { P_CUTOFF, 40 }, { P_EMPH, 80 }, { P_CONTOUR, 100 });
    RUN("3 osc, kbd track", 67, { P_W2, 1 }, { P_L2, 100 }, { P_T2, 90 }, { P_W3, 2 }, { P_L3, 90 }, { P_R3, 2 },
        { P_CUTOFF, 70 }, { P_KBDTR, 3 }, { P_CONTOUR, 60 });
    for (int w = 3; w < 8; w++) {
        struct set s[] = { { P_W1, w }, { P_CUTOFF, 60 }, { P_CONTOUR, 90 }, { P_EMPH, 30 } };
        char name[24];
        snprintf(name, sizeof name, "wave %d sweep", w);
        check_voice(name, s, 4, 52);
    }
    RUN("high-pass", 48, { P_FMODE, 1 }, { P_CUTOFF, 50 }, { P_EMPH, 60 }, { P_CONTOUR, 70 });
    RUN("band-pass", 55, { P_FMODE, 2 }, { P_CUTOFF, 60 }, { P_EMPH, 60 }, { P_CONTOUR, 70 });
    RUN("LFO mod pitch+filter", 60, { P_DEPTH, 20 }, { P_MIX, 127 }, { P_OSCMOD, 1 }, { P_FMOD, 1 }, { P_CONTOUR, 60 },
        { P_CUTOFF, 70 }, { P_LFOR, 40 });
    RUN("osc3 feedback mod", 60, { P_DEPTH, 8 }, { P_OSCMOD, 1 }, { P_R3, 0 }, { P_O3KBD, 0 }, { P_W3, 3 }, { P_CUTOFF, 100 });
    RUN("filter env mod, no rel", 45, { P_MODL, 1 }, { P_DEPTH, 15 }, { P_OSCMOD, 1 }, { P_LDSW, 0 }, { P_FDSW, 0 },
        { P_CONTOUR, 50 }, { P_CUTOFF, 70 }, { P_TUNE, 90 });
    printf(failures ? "FAILED (%d)\n" : "all DSP checks passed\n", failures);
    return failures != 0;
}
