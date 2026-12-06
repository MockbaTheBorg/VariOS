/* Parameters of our own multi-effects (ours/mfx, types 42 and up), the counterpart of fxparam.c for Roland's types.
 * The coefficient code is bare/espfx.c's (the whole-chip originals), moved to the slot versions: the output gains
 * (filter outputs, dry, wet, wavefolder level) are 1/8 of the originals there, because the base program applies the
 * x 8 after the slot (tools/port_espfx.py). Word addresses: fxours.h, generated from the .param names.
 *
 * Every parameter is 0..127 (the synths' knobs); fxl_ours_types gives count, factory values and maxima. */
#include "fxlib.h"
#include "fxours.h"

#define SR  44100
#define Q14 16384

static const uint8_t f42[] = { 80, 30, 0, 127 }, m42[] = { 127, 127, 2, 127 };        /* cutoff, resonance, mode, balance */
static const uint8_t f43[] = { 64, 127 },        m43[] = { 127, 127 };                /* frequency, balance */
static const uint8_t f44[] = { 40, 64, 80, 127 }, m44[] = { 127, 127, 127, 127 };     /* drive, bias, tone, balance */
static const uint8_t f45[] = { 72, 127 },        m45[] = { 127, 127 };                /* shift (64 = 0 Hz), balance */
const fxl_ours_type fxl_ours_types[FXL_OURS] = {
    { 4, f42, m42 }, { 2, f43, m43 }, { 4, f44, m44 }, { 2, f45, m45 },
};

static int type = -1;                   /* 0.. = type 42.. loaded, -1 = none of ours */
static uint8_t value[4];

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* g = hi / 128 + lo / 16384 (mac + sp6): the 10-bit coefficient fields of both words in one transaction */
static void set15(int address, int q14)
{
    q14 = clamp(q14, -Q14, Q14 - 1);
    int hi = clamp((q14 + 64) >> 7, -128, 127);
    const int lo = q14 - hi * 128;
    const unsigned b0 = (unsigned)hi & 0xFF, l = (unsigned)lo & 0xFF;
    fxl_send(0x35, address, b0 | (l & 0x3F) << 10 | (l >> 6) << 16);
}

/* an 8-bit gain in the range the word's shift gives it */
static void set8(int address, int q14)
{
    const uint32_t w = fxl_prog[address & 0x7FF];
    const unsigned op = (w >> 16) & 0x7C, sb = (w >> 8) & 3;
    static const int shifts[4] = { 7, 6, 5, 3 };
    const int shift = op == 0x20 || op == 0x24 ? ((sb & 1) ? 6 : 7) : shifts[sb];
    const int c = clamp((int)(((int64_t)q14 * (1 << shift) + (q14 >= 0 ? Q14 / 2 : -Q14 / 2)) / Q14), -128, 127);
    fxl_send(0x34, address, (w & ~0xFFu) | ((unsigned)c & 0xFF));
}

/* 0..127 -> lo..hi exponentially (a step of 1/16 octave) */
static int expo(int v, int lo, int octaves)
{
    int64_t x = (int64_t)lo << 16;
    for (int i = 0, n = v * octaves * 16 / 127; i < n; i++) x = x * 68296 >> 16;     /* 2^(1/16) */
    return (int)(x >> 16);
}

/* q14 of 2 sin(pi hz / SR), hz up to 7350: sin x = x - x^3/6 + x^5/120 in Q28 */
static int svf_f(int hz)
{
    const int64_t x = (int64_t)clamp(hz, 1, 7350) * 843314857LL / SR;
    const int64_t x2 = x * x >> 28, x3 = x2 * x >> 28, x5 = x3 * x2 >> 28;
    return (int)((2 * (x - x3 / 6 + x5 / 120)) >> 14);
}

static void apply(void)
{
    const int bal = type == 0 || type == 2 ? value[3] : value[1];
    const int wet = bal * Q14 / 127, dry = (127 - bal) * Q14 / 127;
    switch (type) {
    case 0: {                           /* Filter: cutoff 40 Hz..7 kHz, Q 0.5..20, low-pass / band-pass / high-pass */
        const int f = svf_f(expo(value[0], 40, 7)), b = value[1];
        const int qh = -(Q14 * 100 / clamp(50 + b * b * 1950 / (127 * 127), 50, 2000)) / 2;
        const int lp = value[2] == 0 ? wet : 0, bp = value[2] == 1 ? wet : 0, hp = value[2] == 2 ? wet : 0;
        set15(FXO_FILTER_FL1, f); set15(FXO_FILTER_FL2, f); set15(FXO_FILTER_FR1, f); set15(FXO_FILTER_FR2, f);
        set15(FXO_FILTER_QLA, qh); set15(FXO_FILTER_QLB, qh); set15(FXO_FILTER_QRA, qh); set15(FXO_FILTER_QRB, qh);
        set8(FXO_FILTER_LPL, lp); set8(FXO_FILTER_LPR, lp);
        set8(FXO_FILTER_BPL, bp); set8(FXO_FILTER_BPR, bp);
        set8(FXO_FILTER_HPL, hp); set8(FXO_FILTER_HPR, hp);
        set8(FXO_FILTER_DRYL, dry); set8(FXO_FILTER_DRYR, dry);
        break;
    }
    case 1: {                           /* Ring Modulator: 20 Hz..5 kHz */
        const int hz = expo(value[0], 20, 8);
        set15(FXO_RING_FREQ, (int)(((int64_t)clamp(hz, 0, 11000) * 4 * Q14 + SR / 2) / SR));
        set8(FXO_RING_WETL, wet); set8(FXO_RING_WETR, wet);
        set8(FXO_RING_DRYL, dry); set8(FXO_RING_DRYR, dry);
        break;
    }
    case 2: {                           /* Wavefolder: drive 1..8, bias, tone */
        const int d = 2 * Q14 * (16 + value[0] * 112 / 127) / 16, bias = (value[1] - 64) * 256;
        /* the level word has a coarse coefficient (shift 7): a fixed make-up gain, near the other types' loudness;
         * the balance sets the dry part only */
        const int tone = clamp(1000 + value[2] * 15000 / 127, 1, Q14 - 1), level = 6000 / 16;
        set8(FXO_FOLD_D1L, d); set8(FXO_FOLD_D2L, d); set8(FXO_FOLD_D1R, d); set8(FXO_FOLD_D2R, d);
        set8(FXO_FOLD_BIASL, bias); set8(FXO_FOLD_BIASR, bias);
        set15(FXO_FOLD_TAL, -tone); set15(FXO_FOLD_TBL, tone); set15(FXO_FOLD_TAR, -tone); set15(FXO_FOLD_TBR, tone);
        set8(FXO_FOLD_LEVELL, level); set8(FXO_FOLD_LEVELR, level);
        set8(FXO_FOLD_DRYL, dry); set8(FXO_FOLD_DRYR, dry);
        break;
    }
    case 3: {                           /* Frequency Shifter: -2 kHz..+2 kHz, finer near 0 */
        const int d = value[0] - 64, a = d * d * 20000 / (63 * 63), hz10 = clamp(d < 0 ? -a : a, -50000, 50000);
        set15(FXO_FSHIFT_FREQ, (int)(((int64_t)hz10 * 4 * Q14 + (hz10 >= 0 ? 1 : -1) * SR * 5) / (SR * 10)));
        set8(FXO_FSHIFT_WETL, wet); set8(FXO_FSHIFT_WETL2, wet);
        set8(FXO_FSHIFT_WETR, wet); set8(FXO_FSHIFT_WETR2, -wet);
        set8(FXO_FSHIFT_DRYL, dry); set8(FXO_FSHIFT_DRYR, dry);
        break;
    }
    }
}

void fxl_ours_loaded(int t)
{
    type = t >= FXL_OURS_FIRST && t < FXL_OURS_FIRST + FXL_OURS ? t - FXL_OURS_FIRST : -1;
    if (type < 0) return;
    const fxl_ours_type *o = &fxl_ours_types[type];
    for (int i = 0; i < o->count; i++) value[i] = o->factory[i];
    apply();
}

int fxl_ours_active(void) { return type >= 0; }

int fxl_ours_params(const int *v, int n)
{
    if (type < 0) return -1;
    const fxl_ours_type *o = &fxl_ours_types[type];
    int changed = 0;
    for (int i = 0; i < n && i < o->count; i++) {
        const int x = clamp(v[i], 0, o->max[i]);
        changed |= value[i] != x;
        value[i] = (uint8_t)x;
    }
    if (changed) apply();
    return 0;
}
