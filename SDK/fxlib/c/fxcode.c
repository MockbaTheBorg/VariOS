/* Multi-effect parameter routines that tables cannot hold (FXL_P_CODE parts): Roland's code, ported from VariOS-8
 * 1.20, checked against Roland's own writes in Vemu (fxlib/README.md). Roland's tables come from the generated file
 * (fxlib/tools/gen_params.py): private. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("fp-contract=off")     /* Roland's arithmetic step by step: no fused multiply-adds but the explicit
                                             * __builtin_fmaf (SH-4 FMAC) */
#endif
#include "fxlib.h"
#include "fxfloat.h"
#include "fxmath.h"

extern const uint16_t fxl_rt_time[106];     /* 0x8C1F3F5A: delay time values 0-105, in samples */
extern const uint16_t fxl_rt_time_max;      /* 0x8C1F402C */
extern const int16_t fxl_rt_note[16];       /* 0x8C1F3614: note lengths, 480 = whole note */
extern const int16_t fxl_rt_feedback[99];   /* sub_8C02BF10 */
extern const uint16_t fxl_rt_lfo[112];      /* 0x8C1F3974: LFO rate values 0-111 */

/* sub_8C02B330: a note length at a tempo (0.01 BPM), in samples; at least 1 */
static uint32_t note_samples(int note, int tempo)
{
    if (note > 15) note = 15;
    uint32_t t = (uint32_t)(tempo & 0xFFFF) * 120u;
    if (!t) return 0x7FFFFFFFu;         /* Roland divides by zero: infinity, the time's maximum */
    unsigned r = round_zero();
    volatile float x = (float)fxl_rt_note[note] * 6000.0f / (float)(int32_t)t * 44100.0f;
    round_back(r);
    return x < 1.0f ? 1u : (uint32_t)x;
}

/* sub_8C02B2E0: a note length at a tempo as an LFO rate value; at least 2 */
static uint32_t note_rate(int note, int tempo)
{
    if (note > 15) note = 15;
    unsigned r = round_zero();
    volatile float x = (float)(int32_t)((uint32_t)(tempo & 0xFFFF) * 120u) / ((float)fxl_rt_note[note] * 264600000.0f) * 134217728.0f;
    round_back(r);
    return x < 2.0f ? 2u : (uint32_t)x;
}

/* sub_8C02C030 / sub_8C02C0C0: a delay time parameter (0-105 table, 106-121 tempo-synced notes) in samples */
static uint32_t time1(int v, int tempo)
{
    if (v < 106) return fxl_rt_time[v];
    if ((tempo & 0xFFFF) == 0xFFFF) return fxl_rt_time[105];
    uint32_t s = note_samples(v - 106, tempo);
    return s > fxl_rt_time_max ? fxl_rt_time_max : s;
}
static uint32_t time0(int v, int tempo)       /* twice the range (mode 0 of Stereo Delay) */
{
    uint32_t max = (uint32_t)(fxl_rt_time[105] << 1) & 0xFFFFu;
    if (v < 106) return (uint32_t)(fxl_rt_time[v] << 1) & 0xFFFFu;
    if ((tempo & 0xFFFF) == 0xFFFF) return max;
    uint32_t s = note_samples(v - 106, tempo);
    return s > max ? max : s;
}
static uint32_t limit(uint32_t x) { return x > fxl_rt_time_max ? fxl_rt_time_max : x; }   /* sub_8C02C1B0 */

/* sub_8C029490: one coefficient (host command 0x35) */
static void coef(int address, int value, int shift)
{
    uint32_t v = (uint16_t)value, s = (uint32_t)shift & 3u;
    fxl_send(0x35, address, ((s << 8) | (v >> 8)) | (((s << 8) | ((v & 0xFFu) >> 1)) << 10));
}

/* Stereo Delay (type 11), parameters 0-4: Mode, Delay Time, L-R Shift, L-R Order, Feedback. Roland's commit
 * sub_8C045D40: a mode change rewrites program words (the part's table, sub_8C0453B0), then the delay
 * (sub_8C0454F0) and the feedback (sub_8C045670). */
/* w: the two delay coefficients, then the four feedback coefficients (Stereo Delay 5C8 5CB 632 634 640 642) */
static void stereo_delay(const fxl_part *p, const uint8_t *value, int changed, const uint16_t *w)
{
    int mode = value[0], time = value[1], shift = value[2], order = value[3], fb = value[4], tempo = fxl_tempo();
    if (changed == 0 || changed < 0) fxl_part_table(p, mode);
    if (changed != 4) {
        if (mode == 0) {
            uint32_t v = time0(time, tempo) >> 1;
            coef(w[0], (int)(v < 2 ? 2 : v), 1);
        } else if (mode == 2) {
            uint32_t v = limit(time1(time, tempo));
            if (v < 4) v = 4;
            coef(w[0], (int)(order == 1 ? v : v >> 1), 1);
            coef(w[1], (int)(order == 1 ? v >> 1 : v), 1);
        } else {
            uint32_t a = time1(time, tempo), c = limit(a + time1(shift, tempo));
            if (a < 4) a = 4;
            if (c < 4) c = 4;
            coef(w[0], (int)((order == 1 ? c : a) >> 1), 1);
            coef(w[1], (int)((order == 1 ? a : c) >> 1), 1);
        }
    }
    if (changed == 0 || changed == 3 || changed == 4 || changed < 0) {
        int f = fxl_rt_feedback[fb > 98 ? 98 : fb];
        int a632 = 0, a634 = 0, a642 = 0;
        if (mode == 0) a632 = f;
        else if (mode == 2) { if (order == 1) a632 = f; else a634 = f; }
        else { a632 = f; a642 = f; }
        coef(w[2], a632, 0); coef(w[4], 0, 0); coef(w[3], a634, 0); coef(w[5], a642, 0);
    }
}

void fxl_code_stereo_delay(const fxl_part *p, const uint8_t *value, int changed)
{
    static const uint16_t w[6] = { 0x5C8, 0x5CB, 0x632, 0x634, 0x640, 0x642 };
    stereo_delay(p, value, changed, w);
}

/* Reverb Delay (reverb type 10), parameters 0-4: the same routines in the reverb module (commit sub_8C0491A0: mode
 * sub_8C048BF0, delay sub_8C048D30, feedback sub_8C048EB0), other words */
void fxl_code_rev_delay(const fxl_part *p, const uint8_t *value, int changed)
{
    static const uint16_t w[6] = { 0x46F, 0x472, 0x4DD, 0x4DF, 0x4EB, 0x4ED };
    stereo_delay(p, value, changed, w);
}

/* a tempo-synced value of a table part (fxparam.c): note = value - first synced value, base = the unit's payload
 * at that first value at tempo 0. Form (fxlib/tools/gen_params.py, SYNC_KINDS): bits 0-1 coefficient shift; bits 2-4
 * kind: 1 LFO rate (sub_8C02BEC0 / sub_8C02B2E0), 2 samples up to the time maximum (sub_8C02C030), 3 up to twice
 * that (sub_8C02C0C0), 4 up to 22050 (Stereo Pitch Shifter pre delay); bit 5: delay offset (0x36) instead of a
 * coefficient: base is the offset at tempo 0 (the cap), moved by (samples - cap) << 5. Tempo 0xFFFF (Roland: "no tempo") takes the longest
 * table value; for kind 4 that is a guess (Mod-ARP never sends it). */
uint32_t fxl_synced(int form, int note, uint32_t base)
{
    int tempo = fxl_tempo(), kind = form >> 2 & 7;
    uint32_t v, cap = 0;
    if (kind == 1) {
        v = (tempo & 0xFFFF) == 0xFFFF ? fxl_rt_lfo[111] : note_rate(note, tempo);
        if (v > 0x7FFF) v = 0x7FFF;
    } else {
        cap = kind == 2 ? fxl_rt_time_max : kind == 3 ? (uint32_t)(fxl_rt_time_max << 1) & 0xFFFFu : 22050u;
        v = (tempo & 0xFFFF) == 0xFFFF ? (kind == 3 ? (uint32_t)(fxl_rt_time[105] << 1) & 0xFFFFu : kind == 2 ? fxl_rt_time[105] : cap)
                                       : note_samples(note, tempo);
        if (v > cap) v = cap;
    }
    if (form & 32) {
        uint32_t b0 = base & 255u, b1 = base >> 8 & 255u, b2 = base >> 16 & 255u, b3 = base >> 24 & 255u, d[5];
        uint32_t n = (b0 >> 3) | (b1 & 31u) << 5 | ((b1 >> 5) | (b2 & 3u) << 3) << 10 | (b2 >> 2 & 31u) << 15 |
                     ((b2 >> 7) | (b3 & 15u) << 1) << 20;
        n += (v - cap) << 5;
        for (int i = 0; i < 5; i++) d[i] = n >> 5 * i & 31u;
        return d[0] << 3 | (d[1] | (d[2] & 7u) << 5) << 8 | ((d[2] >> 3) | d[3] << 2 | (d[4] & 1u) << 7) << 16 | (d[4] >> 1) << 24;
    }
    uint32_t s = (uint32_t)form & 3u, c = v & 0xFFFFu;
    return ((s << 8) | (c >> 8)) | (((s << 8) | ((c & 0xFFu) >> 1)) << 10);
}

/* Phonograph (type 38), parameters 8-11: Total Wow/Flutter, Wow, Flutter, Random. Roland's commit sub_8C03E5A0:
 * each amount (sub_8C03DF80 / DFB0 / E010) and, on a Total change, all three (sub_8C03E900): the low byte of word
 * 631 / 647 / 664 = amount x total / 127 (sub_8C029770: bits 9-8 cleared, the rest kept; here from the factory
 * word in the part's column). */
void fxl_code_phonograph(const fxl_part *p, const uint8_t *value, int changed)
{
    for (int k = 0; k < 3; k++) {
        if (changed > 8 && changed != 9 + k) continue;
        uint32_t x = (uint32_t)(value[9 + k] * value[8] / 127) & 0xFFu;
        fxl_send(0x34, p->unit[k] & 0xFFF, (p->column[k][0] & ~0x3FFu) | x);
    }
}

/* Hexa Chorus (type 19): six voices, voice i = base + i x deviation, clamped to 0..max (Roland's loops, unrolled 3 a
 * pass). The part's units are the voices' coefficients in Roland's address-table order. */
extern const int16_t fxl_rt_predelay[101];  /* 0x8C1F3E90: pre delay values 0-100 in samples (sub_8C02C010) */
static int pre_delay(int v) { return fxl_rt_predelay[v > 100 ? 100 : v]; }
static void voices(const fxl_part *p, int base, int dev, int max, int down, int shift)
{
    int x = base;
    for (int i = 0; i < 6; i++, x += dev) coef(p->unit[i] & 0xFFF, (x < 0 ? 0 : x > max ? max : x) >> down, shift);
}
/* parameters 0-1, Pre Dly Time / Dev: sub_8C036F90 (addresses 0x8C1FB4DC, shift 3) */
void fxl_code_hexa_predelay(const fxl_part *p, const uint8_t *value, int changed)
{
    (void)changed;
    voices(p, pre_delay(value[0]), pre_delay(value[1]), pre_delay(127), 0, 3);
}
/* parameters 3-4, Depth / Depth Deviation: sub_8C037080 (sub_8C02BF50: v x 8753 / 127; addresses 0x8C1FB4F4,
 * value >> 2, shift 0) */
void fxl_code_hexa_depth(const fxl_part *p, const uint8_t *value, int changed)
{
    (void)changed;
    voices(p, value[3] * 8753 / 127, value[4] * 8753 / 127, 8753, 2, 0);
}

/* Band Pass Delay (type 15), parameters 5 and 7, Delay Time / Dly Time Dev: sub_8C02FA20. Five taps, tap i = time +
 * i x deviation (both sub_8C02C0C0: tempo-synced), clamped to 0..57330, written by sub_8C029770's sibling
 * sub_8C0295D0: a delay offset (0x36) whose first field (b0) stays and whose samples fill b1-b2 (addresses
 * 0x8C1F690C). */
void fxl_code_bpd_taps(const fxl_part *p, const uint8_t *value, int changed)
{
    int tempo = fxl_tempo(), t = (int)time0(value[5], tempo), d = (int)time0(value[7], tempo), max = (int)time0(127, 0xFFFF);
    (void)changed;
    for (int i = 0, x = t; i < 5; i++, x += d) {
        uint32_t v = (uint32_t)(x < 0 ? 0 : x > max ? max : x) & 0xFFFFu;
        fxl_send(0x36, p->unit[i] & 0xFFF, (p->column[i][0] & 0xF8u) | v << 8);
    }
}

/* sub_8C02B3A0: a note length at a tempo as a depth scale for LFO depths (32768 = 0.025 Hz, falling by 0.8 per
 * decade of 200) */
static int note_depth(int note, int tempo)
{
    if ((unsigned)note >= 16) note = 15;
    unsigned r = round_zero();
    volatile float t = (float)(int32_t)((uint32_t)(tempo & 0xFFFF) * 120u), hz = t / ((float)fxl_rt_note[note] * 6000.0f);
    volatile float a = hz / 0.024999998509883881f, la = roland_logf(a) * 0.79999995231628418f, l2 = roland_logf(200.0f);
    volatile float q = la / l2, x = (-q + 1.0f) * 32768.0f;
    int v = ftrc(x);
    round_back(r);
    return v;
}

extern const uint16_t fxl_rt_lfo_depth[112];   /* 0x8C1F3DB0: depth scale by LFO rate value 0-111 */

/* Analog Flanger (type 20), parameters 0-2 (Mode, Rate, Depth) -> word 5D4: sub_8C042700. Mode 3: depth << 16 / 635;
 * else sub_8C02BF70: depth x scale(rate) / 127, scale from the table, or for synced rates sub_8C02B3A0 (at most
 * 0x7FFF; tempo 0xFFFF: the table's last entry). Coefficient shift 1. */
void fxl_code_flanger_depth(const fxl_part *p, const uint8_t *value, int changed)
{
    int mode = value[0], rate = value[1], depth = value[2], tempo = fxl_tempo(), v;
    (void)changed;
    if (mode == 3) v = (depth << 16) / 635;
    else if (rate < 112) v = depth * fxl_rt_lfo_depth[rate] / 127;
    else if ((tempo & 0xFFFF) == 0xFFFF) v = depth * fxl_rt_lfo_depth[111] / 127;
    else { int x = note_depth(rate - 112, tempo); v = depth * (x > 0x7FFF ? 0x7FFF : x) / 127; }
    coef(p->unit[0] & 0xFFF, v, 1);
}

/* Resonant Filter (type 3), parameters 0, 1, 2, 5 (Cutoff Freq, Resonance, Band Mode, Sweep Depth): Roland's commit
 * sub_8C03AE50. sub_8C03A940 clamps the cutoff to the mode's range (0x8C1FD2B2) and sets the sweep words 5E7 = (cut -
 * base) x depth x 2 >> 8 (shift 0) and 5E9 = cut - that (shift 1), cut = 0x8C1FD248[cutoff], base = 0x8C1FD21C[mode];
 * sub_8C03AA00 sets the resonance words 63D / 6BB = -(q x resonance >> 7) (shift 2), q = 0x8C1FD2BE[clamped cutoff].
 * A Resonance change writes only those two. */
extern const int8_t fxl_rt_rf_range[12];
extern const uint16_t fxl_rt_rf_cutoff[53], fxl_rt_rf_base[6], fxl_rt_rf_q[53];
void fxl_code_resonant_filter(const fxl_part *p, const uint8_t *value, int changed)
{
    int mode = value[2] > 5 ? 5 : value[2], c = value[0], res = value[1];
    if (c < fxl_rt_rf_range[2 * mode]) c = fxl_rt_rf_range[2 * mode];
    else if (c > fxl_rt_rf_range[2 * mode + 1]) c = fxl_rt_rf_range[2 * mode + 1];
    if (changed != 1) {
        int u = fxl_rt_rf_cutoff[c], x = ((u - fxl_rt_rf_base[mode]) * value[5] * 2) >> 8;
        coef(p->unit[0] & 0xFFF, x, 0);
        coef(p->unit[1] & 0xFFF, (int16_t)u - x, 1);
    }
    int v = res ? -(int)((uint32_t)(fxl_rt_rf_q[c > 52 ? 52 : c] * res) >> 7) : 0;
    coef(p->unit[2] & 0xFFF, v, 2);
    coef(p->unit[3] & 0xFFF, v, 2);
}

/* Amp Simulator (type 6), parameters 3-4 (Amp Type, Volume): Roland's sub_8C0349C0(type, volume), called on Volume
 * and Amp Type changes, with its bug fixed. i = volume x 100 / 127; the low bytes (sub_8C029770: bits 9-0 = shift << 8
 * | byte) of 609 (shift 3), 60C (0), 5F2 (2), 60B (1) from row i of 0x8C1F9CA6; then per amp type a curve over i:
 * JC-120 .. BG LEAD (0-3) -> 639 = 0 (3), 60A = 0x8C1F9E9F[i] (1); MS1959I (4) -> 60A from 0x8C1F9F04; SLDN LEAD,
 * METAL 5150, METAL LEAD, DISTORTION (7-9, 12) -> 0x8C1F9F69; OD-1 (10) -> 639 = 0x8C1F9E3A[i] (3), 60A = 0;
 * MS1959II, MS1959I+II, OD-2 TURBO, FUZZ (5, 6, 11, 13): 60A and 639 not written.
 * Roland's bug: the routine clamps and switches on the volume index instead of the type (the type register is
 * overwritten before use; the sibling Brightness routine sub_8C034C80 has the intended form, min(type, 13)). So in
 * Roland's firmware the cases run by volume index 0-12 only (volume 0-16), and at higher volumes these two words keep
 * the program image's value; the 101-entry curves were never used past index 12 (fxlib/README.md). */
extern const int8_t fxl_rt_amp_volume[404], fxl_rt_amp_case[4][101];
static void low_byte(const fxl_part *p, int u, int byte, int shift)
{
    fxl_send(0x34, p->unit[u] & 0xFFF, (p->column[u][0] & ~0x3FFu) | (uint32_t)(shift & 3) << 8 | ((uint32_t)byte & 0xFFu));
}
void fxl_code_amp_volume(const fxl_part *p, const uint8_t *value, int changed)
{
    int i = (int8_t)value[4] * 100 / 127, type = value[3] > 13 ? 13 : value[3];
    const int8_t *row = &fxl_rt_amp_volume[4 * i];
    (void)changed;
    low_byte(p, 0, row[0], 3);
    low_byte(p, 1, row[1], 0);
    low_byte(p, 2, row[2], 2);
    low_byte(p, 3, row[3], 1);
    switch (type) {                     /* Roland: switch (i > 13 ? 13 : i), its jump table 13 cases */
    case 0: case 1: case 2: case 3: low_byte(p, 5, 0, 3); low_byte(p, 4, fxl_rt_amp_case[1][i], 1); break;
    case 4: low_byte(p, 5, 0, 3); low_byte(p, 4, fxl_rt_amp_case[2][i], 1); break;
    case 7: case 8: case 9: case 12: low_byte(p, 5, 0, 3); low_byte(p, 4, fxl_rt_amp_case[3][i], 1); break;
    case 10: low_byte(p, 5, fxl_rt_amp_case[0][i], 3); low_byte(p, 4, 0, 1); break;
    default: break;
    }
}
