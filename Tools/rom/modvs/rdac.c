/* RDAC decoder: the 2:1 sample compression of Roland's VariPhrase files (.vpw "data" chunk), as V-Producer 3's
 * VPSRDACStuff2.dll DecodeRDAC decodes it. Written from a static analysis of that routine (block routine 0x10001EA0,
 * the seven predictor modes 0x10001FA0 ... 0x100027E0); checked sample for sample against the DLL's own code run in
 * an emulator on all 224 V-Synth preset waves (README "Checks").
 *
 * The stream: 8 bytes of header, then blocks of 16 bytes = 16 samples (mono). Each block holds two halves of 8
 * samples. Byte 0's high nibble and byte 2's high nibble pick a mode (0-7) and a shift from mode_tab; each half is
 * decoded by that mode from a 32-bit word of its bit fields (bytes 0 1 4 5 / 2 3 6 7) and a second word (bytes
 * 8 9 12 13 / 10 11 14 15), predicted from the half sample carried from the half before.
 *
 * usage: rdac IN.data OUT.raw     (IN = the data chunk, header included; OUT = signed 16-bit little-endian) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "modetab.inc"

static int32_t S;                       /* shift of the block */
static uint32_t M, R;                   /* mask of the kept bits, rounding: the half of the dropped ones */

static inline int32_t shl(int32_t x, int n) { return (int32_t)((uint32_t)x << n); }
static inline int32_t sar(int32_t x, int n) { return x >> (n & 31); }
static inline uint32_t q(int32_t v) { return ((uint32_t)v & M) | R; }   /* a quantized difference */

static int32_t mode0(int32_t p1, int32_t p2, int16_t *o)
{
    uint32_t m = M >> 1, r = R >> 1;
    uint32_t u3 = ((uint32_t)sar(shl(p1, 4), 16) & m) | r;
    o[7] = (int16_t)u3;
    o[3] = (int16_t)((((uint32_t)p2 * 4u) >> 16 & m) | r);
    o[1] = (int16_t)(((uint32_t)p2 << 17 >> 16 & m) | r);
    o[5] = (int16_t)((uint32_t)sar(shl(p1, 19), 16) & m | r);
    uint16_t r2 = (uint16_t)(r << 1), m2 = (uint16_t)(m << 1);
    o[0] = (int16_t)((uint16_t)((uint32_t)p2 << 17 >> 8) | r2);
    o[6] = (int16_t)(((uint16_t)((uint32_t)shl(p1, 4) >> 8) & m2) | r2);
    o[2] = (int16_t)(((uint16_t)(((uint32_t)p2 * 4u) >> 8) & m2) | r2);
    o[4] = (int16_t)((((uint16_t)((uint32_t)shl(p1, 27) >> 16) | (uint16_t)((uint32_t)p2 >> 21)) & m2) | r2);
    return (int32_t)u3 >> 1;
}

static int32_t mode1(int32_t p1, uint32_t p2, int16_t *o, int32_t prev)
{
    int n = (0x18 - S) & 31;
    uint32_t u8 = (uint32_t)sar(shl(p1, 4), n) & M | R;
    o[7] = (int16_t)u8;
    uint32_t u9 = (uint32_t)sar((int32_t)(p2 << 2), n) & M | R;
    o[3] = (int16_t)u9;
    uint32_t u10 = (uint32_t)sar((int32_t)(p2 << 17), n) & M | R;
    o[1] = (int16_t)u10;
    uint32_t u11 = (uint32_t)sar(shl(p1, 19), n) & M | R;
    o[5] = (int16_t)u11;
    int n2 = (0x19 - S) & 31;
    int16_t s1 = (int16_t)((int32_t)u10 >> 1);
    o[0] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 25), n2)) | (uint16_t)R) + (int16_t)prev + s1);
    int16_t s3 = (int16_t)((int32_t)u9 >> 1);
    o[2] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 10), n2) & (uint16_t)M) | (uint16_t)R) + s1 + s3);
    s1 = (int16_t)((int32_t)u11 >> 1);
    o[4] = (int16_t)((((uint16_t)sar((int32_t)(p2 >> 5 | (uint32_t)p1 << 27), n2) & (uint16_t)M) | (uint16_t)R) + s1 + s3);
    o[6] = (int16_t)((((uint16_t)sar(shl(p1, 12), n2) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)((int32_t)u8 >> 1));
    return (int32_t)u8 >> 1;
}

static int32_t mode2(int32_t p1, uint32_t p2, int16_t *o, int32_t prev)
{
    uint32_t u7 = (uint32_t)sar(shl(p1, 2), (0x17 - S) & 31) & M | R;
    o[7] = (int16_t)u7;
    int32_t i8 = (int32_t)u7 >> 1;
    u7 = (uint32_t)sar((int32_t)(p2 * 2u), (0x17 - S) & 31) & M | R;
    o[3] = (int16_t)u7;
    int32_t i9 = (int32_t)u7 >> 1;
    int32_t i10 = (int32_t)((uint32_t)sar((int32_t)(p2 << 17), (0x18 - S) & 31) & M | R) + i9 + prev;
    o[1] = (int16_t)i10;
    int32_t i12 = (int32_t)((uint32_t)sar(shl(p1, 18), (0x18 - S) & 31) & M | R) + i9 + i8;
    o[5] = (int16_t)i12;
    int n = (0x19 - S) & 31;
    int16_t s1 = (int16_t)(i10 >> 1);
    o[0] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 25), n)) | (uint16_t)R) + (int16_t)prev + s1);
    o[2] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 10), n) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)i9);
    s1 = (int16_t)(i12 >> 1);
    o[4] = (int16_t)((((uint16_t)sar((int32_t)(p2 >> 6 | (uint32_t)p1 << 26), n) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)i9);
    o[6] = (int16_t)((((uint16_t)sar(shl(p1, 11), n) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)i8);
    return i8;
}

static int32_t mode3(int32_t p1, uint32_t p2, int16_t *o, int32_t prev)
{
    int32_t i5;
    uint32_t u8;
    int b6;
    if (S == 6) {
        uint32_t u4 = (uint32_t)sar(shl(p1, 4), 16) & M | R;
        o[7] = (int16_t)u4;
        u8 = (uint32_t)sar((int32_t)(p2 << 2), 16) & M | R;
        i5 = (int32_t)u4 >> 1;
        o[3] = (int16_t)u8;
        b6 = 0x12;
    } else {
        u8 = (uint32_t)sar(shl(p1, 3), (0x15 - S) & 31) & M | R;
        o[7] = (int16_t)u8;
        i5 = (int32_t)u8 >> 1;
        u8 = ((uint32_t)sar((int32_t)(p2 << 2), (0x16 - S) & 31) & M | R) + (uint32_t)i5 + (uint32_t)prev;
        o[3] = (int16_t)u8;
        b6 = (0x18 - S) & 31;
    }
    int32_t i10s = (int32_t)u8 >> 1;
    int b7 = (b6 + 2) & 31;
    int32_t i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 18), b6) & M | R) + i10s + prev;
    o[1] = (int16_t)i9;
    int32_t i10 = (int32_t)((uint32_t)sar(shl(p1, 20), b6) & M | R) + i10s + i5;
    o[5] = (int16_t)i10;
    i9 >>= 1;
    o[0] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 26), b7)) | (uint16_t)R) + (int16_t)prev + (int16_t)i9);
    i10 >>= 1;
    i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 12), b7) & M | R) + i9 + i10s;
    if (i9 < -0x8000) i9 = -0x8000;
    o[2] = (int16_t)i9;
    i9 = (int32_t)((uint32_t)sar((int32_t)(p2 >> 4 | (uint32_t)p1 << 28), b7) & M | R) + i10s + i10;
    if (i9 < -0x8000) i9 = -0x8000;
    o[4] = (int16_t)i9;
    o[6] = (int16_t)((((uint16_t)sar(shl(p1, 14), b7) & (uint16_t)M) | (uint16_t)R) + (int16_t)i10 + (int16_t)i5);
    return i5;
}

static int32_t mode4(int32_t p1, uint32_t p2, int16_t *o, int32_t prev)
{
    uint32_t u4 = S == 4 ? (uint32_t)sar(shl(p1, 3), 16) : (uint32_t)sar(shl(p1, 2), (0x13 - S) & 31);
    u4 = u4 & M | R;
    o[7] = (int16_t)u4;
    int32_t i5 = (int32_t)u4 >> 1;
    int32_t i8 = (int32_t)((uint32_t)sar((int32_t)(p2 * 8u), (0x17 - S) & 31) & M | R) + i5 + prev;
    o[3] = (int16_t)i8;
    i8 >>= 1;
    int b6 = (0x1a - S) & 31;
    int32_t i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 18), (0x18 - S) & 31) & M | R) + i8 + prev;
    o[1] = (int16_t)i9;
    int32_t i7 = (int32_t)((uint32_t)sar(shl(p1, 21), (0x18 - S) & 31) & M | R) + i8 + i5;
    o[5] = (int16_t)i7;
    i7 >>= 1;
    i9 >>= 1;
    o[0] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 26), b6)) | (uint16_t)R) + (int16_t)prev + (int16_t)i9);
    i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 12), b6) & M | R) + i9 + i8;
    if (i9 < -0x8000) i9 = -0x8000;
    o[2] = (int16_t)i9;
    i8 = (int32_t)((uint32_t)sar((int32_t)(p2 >> 3 | (uint32_t)p1 << 29), b6) & M | R) + i8 + i7;
    if (i8 < -0x8000) i8 = -0x8000;
    o[4] = (int16_t)i8;
    o[6] = (int16_t)((((uint16_t)sar(shl(p1, 15), b6) & (uint16_t)M) | (uint16_t)R) + (int16_t)i7 + (int16_t)i5);
    return i5;
}

static int32_t mode5(int32_t p1, uint32_t p2, int16_t *o, int32_t prev)
{
    uint32_t u4 = (uint32_t)sar(shl(p1, 3), (0x12 - S) & 31) & M | R;
    o[7] = (int16_t)u4;
    int32_t i5 = (int32_t)u4 >> 1;
    int32_t i8 = (int32_t)((uint32_t)sar((int32_t)(p2 << 4), (0x17 - S) & 31) & M | R) + i5 + prev;
    o[3] = (int16_t)i8;
    i8 >>= 1;
    int32_t i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 19), (0x19 - S) & 31) & M | R) + i8 + prev;
    o[1] = (int16_t)i9;
    i9 >>= 1;
    int32_t i7 = (int32_t)((uint32_t)sar(shl(p1, 23), (0x19 - S) & 31) & M | R) + i8 + i5;
    o[5] = (int16_t)i7;
    i7 >>= 1;
    int b6 = (0x1a - S) & 31;
    o[0] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 26), b6)) | (uint16_t)R) + (int16_t)prev + (int16_t)i9);
    i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 13), b6) & M | R) + i9 + i8;
    if (i9 < -0x8000) i9 = -0x8000;
    o[2] = (int16_t)i9;
    i8 = (int32_t)((uint32_t)sar((int32_t)(p2 >> 2 | (uint32_t)p1 << 30), b6) & M | R) + i8 + i7;
    if (i8 < -0x8000) i8 = -0x8000;
    o[4] = (int16_t)i8;
    o[6] = (int16_t)((((uint16_t)sar(shl(p1, 17), b6) & (uint16_t)M) | (uint16_t)R) + (int16_t)i7 + (int16_t)i5);
    return i5;
}

static int32_t mode6(int32_t p1, uint32_t p2, int16_t *o, int32_t prev)
{
    int b10 = (0x19 - S) & 31;
    uint32_t u6 = (uint32_t)sar(shl(p1, 4), (0x15 - S) & 31) & M | R;
    o[7] = (int16_t)u6;
    int32_t i7 = (int32_t)u6 >> 1;
    int32_t i8 = (int32_t)((uint32_t)sar((int32_t)(p2 << 4), b10) & M | R) + i7 + prev;
    o[3] = (int16_t)i8;
    i8 >>= 1;
    int32_t i9 = (int32_t)((uint32_t)sar((int32_t)(p2 << 18), b10) & M | R) + i8 + prev;
    o[1] = (int16_t)i9;
    int32_t i11 = (int32_t)((uint32_t)sar(shl(p1, 22), b10) & M | R) + i8 + i7;
    o[5] = (int16_t)i11;
    int16_t s1 = (int16_t)(i9 >> 1);
    o[0] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 25), b10)) | (uint16_t)R) + (int16_t)prev + s1);
    o[2] = (int16_t)((((uint16_t)sar((int32_t)(p2 << 11), b10) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)i8);
    s1 = (int16_t)(i11 >> 1);
    o[4] = (int16_t)((((uint16_t)sar((int32_t)(p2 >> 3 | (uint32_t)p1 << 29), b10) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)i8);
    o[6] = (int16_t)((((uint16_t)sar(shl(p1, 15), b10) & (uint16_t)M) | (uint16_t)R) + s1 + (int16_t)i7);
    return i7;
}

/* one 16-byte block -> 16 samples; returns the carry for the next block */
static int32_t block(const uint8_t *b, int16_t *out, int32_t prev)
{
    uint32_t w1 = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[4] << 8 | b[5];
    uint32_t w2 = (uint32_t)b[2] << 24 | (uint32_t)b[3] << 16 | (uint32_t)b[6] << 8 | b[7];
    uint32_t x1 = (uint32_t)b[8] << 24 | (uint32_t)b[9] << 16 | (uint32_t)b[12] << 8 | b[13];
    uint32_t x2 = (uint32_t)b[10] << 24 | (uint32_t)b[11] << 16 | (uint32_t)b[14] << 8 | b[15];
    int t = mode_tab[(b[0] & 0xF0) | b[2] >> 4];
    int mode = t & 7;
    S = t >> 3;
    if (S < 0) { M = 0xFFFFFFFFu; R = 0; }
    else { M = 0xFFFFFFFFu << S; R = (1u << S) >> 1; }
    int32_t c;
    switch (mode) {
    case 0: mode0((int32_t)w1, (int32_t)x1, out); return mode0((int32_t)w2, (int32_t)x2, out + 8);
    case 1: c = mode1((int32_t)w1, x1, out, prev); return mode1((int32_t)w2, x2, out + 8, c);
    case 2: c = mode2((int32_t)w1, x1, out, prev); return mode2((int32_t)w2, x2, out + 8, c);
    case 3: c = mode3((int32_t)w1, x1, out, prev); return mode3((int32_t)w2, x2, out + 8, c);
    case 4: c = mode4((int32_t)w1, x1, out, prev); return mode4((int32_t)w2, x2, out + 8, c);
    case 5: c = mode5((int32_t)w1, x1, out, prev); return mode5((int32_t)w2, x2, out + 8, c);
    default: c = mode6((int32_t)w1, x1, out, prev); return mode6((int32_t)w2, x2, out + 8, c);
    }
}

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: rdac IN.data OUT.raw\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    static uint8_t in[64 << 20];
    size_t n = fread(in, 1, sizeof in, f);
    fclose(f);
    if (n < 8) return 1;
    FILE *o = fopen(argv[2], "wb");
    if (!o) { perror(argv[2]); return 1; }
    int32_t prev = 0;
    for (size_t i = 8; i + 16 <= n; i += 16) {
        int16_t s[16];
        prev = block(in + i, s, prev);
        uint8_t le[32];
        for (int k = 0; k < 16; k++) { le[2 * k] = (uint8_t)s[k]; le[2 * k + 1] = (uint8_t)((uint16_t)s[k] >> 8); }
        fwrite(le, 1, 32, o);
    }
    fclose(o);
    return 0;
}
