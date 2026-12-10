/* MOD-WAVE on the PC: the wave loader (card set and odd files), pitch of every pitched wave, one-shots and loops,
 * and every factory patch (level, bad samples, WAV in build/wav). Run in build/ (VA_ROOT=.), under ASan/UBSan.
 * The engine is included to reach its oscillators and parameters. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include "patch.h"
#include "engine.c"

uint32_t va_midi_queue, va_midi_consume, va_midi_ext;
struct va_tx va_tx_midi, va_tx_status;
volatile uint32_t va_service_wake;
void va_service(void);

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define SECONDS 1
#define FRAMES  (44100 * SECONDS)
static float rec[FRAMES];

static void midi(int st, int d1, int d2) { uint8_t m[4] = { (uint8_t)st, (uint8_t)d1, (uint8_t)d2, 0 }; instrument_midi(m); }

static void run(float *to, int frames)
{
    for (int at = 0; at < frames; at += N) {
        va_bus_t bus = { { 0 } };
        instrument_render(bus);
        for (int i = 0; i < N && at + i < frames; i++) to[at + i] = bus[i][0] / 2147483648.0f;
    }
}

static float rms(const float *x, int from, int n)
{
    double s = 0;
    for (int i = from; i < from + n; i++) s += (double)x[i] * x[i];
    return (float)sqrt(s / n);
}

/* power at one frequency (Goertzel) */
static double power(const float *x, int n, double hz)
{
    double w = 2 * M_PI * hz / 44100, c = 2 * cos(w), a = 0, b = 0;
    for (int i = 0; i < n; i++) {
        double h = 0.5 - 0.5 * cos(2 * M_PI * i / n), s = h * x[i] + c * a - b;
        b = a; a = s;
    }
    return a * a + b * b - c * a * b;
}

static void write_wav(const char *path, const float *x, int n)
{
    FILE *f = fopen(path, "wb");
    uint32_t h[11] = { 0x46464952, 36 + n * 2, 0x45564157, 0x20746d66, 16, 0x00010001, 44100, 88200, 0x00100002,
                       0x61746164, (uint32_t)n * 2 };
    fwrite(h, 4, 11, f);
    for (int i = 0; i < n; i++) { short s = (short)lrintf(x[i] * 32767); fwrite(&s, 2, 1, f); }
    fclose(f);
}

/* the strongest frequency within a semitone of hz, in cents from it */
static double cents_off(const float *x, int n, double hz)
{
    double best = 0, at = 0;
    for (int c = -100; c <= 100; c++) {
        double p = power(x, n, hz * pow(2, c / 1200.0));
        if (p > best) { best = p; at = c; }
    }
    return at;
}

static void oscillators(void)
{
    static const int pitched[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 13, 14, 15, 16, 17, 18, 24, 25, 27, 28, 30 };
    for (unsigned k = 0; k < sizeof pitched / sizeof pitched[0]; k++) {
        const struct mw_wave *w = &mw_wave[pitched[k]];
        struct mw_pos p = { 0, 0 };
        float phase = 0, inc = 261.6256f / 44100;
        for (int i = 0; i < 4096; i++) rec[i] = mw_one(w, &p, &phase, inc);
        /* a harmonic or the fundamental: some waves have little fundamental */
        double best = 0, off = 0;
        for (int h = 1; h <= 8; h++) {
            double pw = power(rec, 4096, 261.6256 * h);
            if (pw > best) { best = pw; off = cents_off(rec, 4096, 261.6256 * h); }
        }
        CHECK(fabs(off) <= 30, "wave %d %s is %.0f cents off", pitched[k], mw_names[pitched[k]], off);
    }
    for (int i = 0; i < mw_count; i++) {
        const struct mw_wave *w = &mw_wave[i];
        struct mw_pos p = { 0, 0 };
        float phase = 0, inc = 261.6256f / 44100;
        for (int j = 0; j < FRAMES; j++) rec[j] = mw_one(w, &p, &phase, inc);
        float tail = rms(rec, FRAMES - 4410, 4410);
        if (w->kind == MW_ONESHOT) CHECK(tail == 0, "one-shot %d still sounds", i);
        else CHECK(tail > 0.01f, "wave %d is silent (rms %g)", i, tail);
        for (int j = 0; j < FRAMES; j++) if (!isfinite(rec[j]) || fabsf(rec[j]) > 1.01f) { CHECK(0, "wave %d: bad sample", i); break; }
    }
    /* five octaves up: the loop and end arithmetic stays inside the data (ASan) */
    for (int i = 0; i < mw_count; i++) {
        struct mw_pos p = { 0, 0 };
        float phase = 0;
        for (int j = 0; j < 20000; j++) mw_one(&mw_wave[i], &p, &phase, 0.35f);
    }
    /* the octave tables of a saw: no harmonic above half the rate comes back */
    struct mw_pos p = { 0, 0 };
    float phase = 0;
    double f0 = 2793.83;                                    /* F7 */
    for (int i = 0; i < 8192; i++) rec[i] = mw_one(&mw_wave[0], &p, &phase, (float)(f0 / 44100));
    double alias = power(rec, 8192, 44100 - 9 * f0), main_ = power(rec, 8192, f0);
    CHECK(alias < main_ * 1e-3, "saw at F7: alias %.1f dB", 10 * log10(alias / main_));
}

static void patches(void)
{
    CHECK(!va_patch_error() && va_patch_slot_used(15), "the Factory bank (build/BNK/WAVE/Factory.bnk)");
    for (int n = 0; n < VA_NFACTORY; n++) {
        char path[64];
        if (!va_patch_slot_used(n)) continue;
        midi(0xB0, 120, 0);
        midi(0xB0, 0, 0);
        midi(0xC0, n, 0);
        midi(0x90, 60, 100);
        run(rec, FRAMES / 2);
        midi(0x80, 60, 0);
        run(rec + FRAMES / 2, FRAMES / 2);
        float peak = 0;
        int bad = 0;
        for (int i = 0; i < FRAMES; i++) { bad += !isfinite(rec[i]); if (fabsf(rec[i]) > peak) peak = fabsf(rec[i]); }
        CHECK(!bad && peak > 0.03f && peak <= 0.5f, "patch %d: peak %.3f, %d bad", n, peak, bad);
        snprintf(path, sizeof path, "wav/%d.wav", n);
        write_wav(path, rec, FRAMES);
        printf("patch %d: peak %.3f rms %.3f\n", n, peak, rms(rec, 0, FRAMES / 2));
    }
}

/* every matrix route, modulation by oscillator 3 and wave changes under held notes */
static void stress(void)
{
    srand(1);
    midi(0xC0, 0, 0);
    for (int round = 0; round < 400; round++) {
        for (int k = 0; k < 6; k++) {
            int p = rand() % NPARAM;
            if (p == P_VOLUME) continue;
            mx_set(p, rand() % (va_param_max(&mx_params[p]) + 1));
        }
        mx_set(P_W1, rand() % mw_count);
        if (round & 1) { mx_set(P_MODL, 0); mx_set(P_MIX, 0); mx_set(P_DEPTH, 100); mx_set(P_OSCMOD, 1); }
        midi(0x90, rand() % 128, 1 + rand() % 127);
        if (rand() & 1) midi(0x80, rand() % 128, 0);
        run(rec, 640);
        for (int i = 0; i < 640; i++) if (!isfinite(rec[i])) { CHECK(0, "round %d: not finite", round); return; }
    }
}

static void put32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }

static void odd_file(const char *name, int channels, int bits, int frames, uint32_t claim)
{
    char path[96];
    snprintf(path, sizeof path, "odd/WAV/%s", name);
    FILE *f = fopen(path, "wb");
    int bytes = bits / 8, data = frames * channels * bytes;
    fputs("RIFF", f); put32(f, 36 + data); fputs("WAVEfmt ", f); put32(f, 16);
    put32(f, 1u | (uint32_t)channels << 16); put32(f, 22050); put32(f, 22050u * channels * bytes);
    put32(f, (uint32_t)(channels * bytes) | (uint32_t)bits << 16);
    fputs("data", f); put32(f, claim ? claim : (uint32_t)data);
    for (int i = 0; i < data; i++) fputc(i * 7, f);
    fclose(f);
}

/* a loop of 1 s at 44.1 kHz (root C4): 1 kHz and 15 kHz, whole cycles, so it loops cleanly */
static void tone_file(const char *path)
{
    FILE *f = fopen(path, "wb");
    int frames = 44100, data = frames * 2;
    fputs("RIFF", f); put32(f, 36 + data); fputs("WAVEfmt ", f); put32(f, 16);
    put32(f, 1u | 1u << 16); put32(f, 44100); put32(f, 88200); put32(f, 2u | 16u << 16);
    fputs("data", f); put32(f, (uint32_t)data);
    for (int i = 0; i < frames; i++) {
        short v = (short)lrint(12000 * (sin(2 * M_PI * 1000 * i / 44100) + sin(2 * M_PI * 15000 * i / 44100)));
        fwrite(&v, 2, 1, f);
    }
    fclose(f);
}

/* a sample played above its root: the 15 kHz tone, moved above half the rate, does not come back. Below half the
 * rate it stays within 10 dB (the crossfade to the next octave takes some of it; linear interpolation 3 dB).
 * Checked up to 18 kHz; above, the crossfade takes more of it. Each line also shows the sample without octave copies. */
static void sample_alias(const struct mw_wave *w)
{
    CHECK(w->levels == MW_SMIPS, "octave copies: %d", w->levels);
    struct mw_wave plain = *w;
    plain.levels = 1;
    static const float steps[] = { 1.2f, 1.4f, 1.6f, 2.0f, 3.0f, 5.0f, 12.0f, 16.0f };
    for (unsigned n = 0; n < sizeof steps / sizeof steps[0]; n++) {
        float st = steps[n];
        struct mw_pos p = { 0, 0 };
        float phase = 0, inc = st / mw_period(w);
        double sx = (double)inc * mw_period(w);         /* the step as played */
        double hi = 15000.0 * sx, fold = hi, db[2];
        while (fold > 22050) fold = fabs(44100 - fold);
        for (int v = 0; v < 2; v++) {
            p = (struct mw_pos){ 0, 0 };
            for (int i = 0; i < 16384; i++) rec[i] = mw_one(v ? &plain : w, &p, &phase, inc);
            db[v] = 10 * log10(power(rec, 16384, fold) / power(rec, 16384, 1000.0 * sx) + 1e-30);
        }
        printf("sample at %4.1fx: 15 kHz tone at %5.0f Hz %s %4.0f dB (without octaves %4.0f dB)\n", st, fold,
               hi > 22050 ? "folded" : "      ", db[0], db[1]);
        if (hi > 22050) CHECK(db[0] < -60, "sample at %.1fx: folded tone %.0f dB", st, db[0]);
        else if (hi < 18500) CHECK(db[0] > -10, "sample at %.1fx: tone below half the rate lost (%.0f dB)", st, db[0]);
    }
}

/* other formats load; damaged files are skipped; the folder decides the type */
static void loader(void)
{
    mkdir("odd", 0755);
    mkdir("odd/WAV", 0755);
    mkdir("odd/WAV/waveforms", 0755);
    mkdir("odd/WAV/loops", 0755);
    mkdir("odd/WAV/oneshots", 0755);
    odd_file("waveforms/a_8bit.wav", 1, 8, 256, 0);
    odd_file("waveforms/b_long.wav", 1, 16, 5000, 0);        /* too long for one cycle */
    odd_file("loops/c_32.wav", 1, 32, 700, 0);
    odd_file("loops/d_short.wav", 1, 16, 4000, 100000);      /* data chunk longer than the file */
    odd_file("loops/e_empty.wav", 1, 16, 0, 0);
    odd_file("oneshots/f_24st.wav", 2, 24, 300, 0);
    odd_file("oneshots/g_12bit.wav", 1, 12, 100, 0);
    tone_file("odd/WAV/loops/c_tones.wav");
    FILE *f = fopen("odd/WAV/oneshots/h_junk.wav", "wb");
    fputs("RIFFxxxxWAVEfmt ", f); put32(f, 0xFFFFFFFFu); fclose(f);
    setenv("VA_ROOT", "odd", 1);
    mw_ready = 0;
    mw_load();
    CHECK(mw_count == 4 && mw_skipped == 5, "loaded %d, skipped %d", mw_count, mw_skipped);
    CHECK(mw_wave[0].kind == MW_CYCLE && mw_wave[1].kind == MW_LOOP && mw_wave[2].kind == MW_LOOP &&
          mw_wave[3].kind == MW_ONESHOT, "kinds");
    sample_alias(&mw_wave[2]);
    CHECK(!strcmp(mw_names[0], "a_8bi"), "name %s", mw_names[0]);
}

int main(void)
{
    instrument_init();
    midi(0x90, 60, 100);                                    /* before the waves are there: silence */
    run(rec, 3200);
    CHECK(rms(rec, 0, 3200) == 0, "sound before loading");
    va_service();
    CHECK(mw_ready && mw_count == 32 && !mw_skipped, "loaded %d, skipped %d", mw_count, mw_skipped);
    CHECK(mw_wave[0].kind == MW_CYCLE && mw_wave[12].kind == MW_LOOP && mw_wave[13].kind == MW_LOOP &&
          mw_wave[21].kind == MW_ONESHOT, "kinds");
    CHECK(!strcmp(mw_names[0], "Saw") && !strcmp(mw_names[31], "Thump") && !strcmp(mw_names[32], "-"), "names");
    oscillators();
    patches();
    stress();
    loader();
    printf(failed ? "%d checks failed\n" : "all tests passed\n", failed);
    return failed != 0;
}
