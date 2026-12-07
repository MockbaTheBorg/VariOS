#include <stdio.h>
#include <stdlib.h>
// Decrypt the data blobs of Korg's software: M1 (m1ex.dat), WAVESTATION (wsdatex), TRITON Extreme
// (TritonExtremePcm.bin). usage: decrypt IN OUT
// XOR-decode with the LCG recovered from KORG M1 v2.4.1 engine dll,
// sub_180080D10: v = (v & 0x40000000) ? (2*(v ^ 0x1064)) | 1 : v*2 ; keystream = BYTE1(v)
int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: decrypt IN OUT\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    unsigned char *buf = malloc(n);
    if (fread(buf, 1, n, f) != (size_t)n) return 1;
    fclose(f);
    unsigned int v = 1;
    for (long i = 0; i < n; i++) {
        if (v & 0x40000000) v = (2 * (v ^ 0x1064)) | 1;
        else v *= 2;
        buf[i] ^= (v >> 8) & 0xff;
    }
    f = fopen(argv[2], "wb");
    fwrite(buf, 1, n, f);
    fclose(f);
    return 0;
}
