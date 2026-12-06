/* Small deflate decoder, written for these tests (canonical Huffman decoding one bit at a time). */
#include "inflate.h"

static struct {
    const volatile uint8_t *in, *in_end;
    uint32_t bits, nbits;
    uint8_t *out;
    uint32_t n, max;
    int error;
} z;

struct huffman { uint16_t count[16], symbol[288]; };
static struct huffman lengths_code, distance_code;

static uint32_t take(uint32_t need)
{
    while (z.nbits < need) {
        if (z.in >= z.in_end) {
            z.error = -2;
            return 0;
        }
        z.bits |= (uint32_t)*z.in++ << z.nbits;
        z.nbits += 8;
    }
    uint32_t v = z.bits & ((1u << need) - 1);
    z.bits >>= need;
    z.nbits -= need;
    return v;
}

static void build(struct huffman *h, const uint8_t *length, int n)
{
    uint16_t offset[16];
    for (int i = 0; i < 16; i++)
        h->count[i] = 0;
    for (int i = 0; i < n; i++)
        h->count[length[i]]++;
    h->count[0] = 0;
    offset[1] = 0;
    for (int i = 1; i < 15; i++)
        offset[i + 1] = (uint16_t)(offset[i] + h->count[i]);
    for (int i = 0; i < n; i++)
        if (length[i])
            h->symbol[offset[length[i]]++] = (uint16_t)i;
}

static int decode(const struct huffman *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)take(1);
        int count = h->count[len];
        if (code - first < count)
            return h->symbol[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    z.error = -3;
    return 256;
}

static void put(uint8_t v)
{
    if (z.n >= z.max)
        z.error = -4;
    else
        z.out[z.n++] = v;
}

static void compressed_block(void)
{
    static const uint16_t len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
                                          67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3,
                                          4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
                                           513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385,
                                           24577};
    static const uint8_t dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
                                           9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    while (!z.error) {
        int s = decode(&lengths_code);
        if (s < 256) {
            put((uint8_t)s);
            continue;
        }
        if (s == 256)
            return;
        if (s > 285) {
            z.error = -5;
            return;
        }
        uint32_t len = len_base[s - 257] + take(len_extra[s - 257]);
        int d = decode(&distance_code);
        if (z.error || d > 29) {
            z.error = -5;
            return;
        }
        uint32_t dist = dist_base[d] + take(dist_extra[d]);
        if (dist > z.n) {
            z.error = -5;
            return;
        }
        while (len-- && !z.error)
            put(z.out[z.n - dist]);
    }
}

static void stored_block(void)
{
    z.bits = z.nbits = 0;
    uint32_t len = take(8);
    len |= take(8) << 8;
    uint32_t check = take(8);
    check |= take(8) << 8;
    if ((len ^ check) != 0xFFFF)
        z.error = -6;
    while (len-- && !z.error)
        put((uint8_t)take(8));
}

static void fixed_codes(void)
{
    uint8_t length[288];
    int i = 0;
    while (i < 144) length[i++] = 8;
    while (i < 256) length[i++] = 9;
    while (i < 280) length[i++] = 7;
    while (i < 288) length[i++] = 8;
    build(&lengths_code, length, 288);
    for (i = 0; i < 30; i++)
        length[i] = 5;
    build(&distance_code, length, 30);
}

static void dynamic_codes(void)
{
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t length[288 + 32];
    int nlen = (int)take(5) + 257, ndist = (int)take(5) + 1, ncode = (int)take(4) + 4;
    if (nlen > 286 || ndist > 30) {
        z.error = -7;
        return;
    }
    for (int i = 0; i < 19; i++)
        length[order[i]] = (uint8_t)(i < ncode ? take(3) : 0);
    build(&lengths_code, length, 19);
    for (int i = 0; i < nlen + ndist && !z.error;) {
        int s = decode(&lengths_code);
        if (s < 16) {
            length[i++] = (uint8_t)s;
            continue;
        }
        uint8_t v = 0;
        int repeat;
        if (s == 16) {
            if (i == 0) {
                z.error = -7;
                return;
            }
            v = length[i - 1];
            repeat = 3 + (int)take(2);
        } else if (s == 17) {
            repeat = 3 + (int)take(3);
        } else {
            repeat = 11 + (int)take(7);
        }
        if (i + repeat > nlen + ndist) {
            z.error = -7;
            return;
        }
        while (repeat--)
            length[i++] = v;
    }
    if (z.error)
        return;
    build(&distance_code, length + nlen, ndist);
    build(&lengths_code, length, nlen);
}

int zlib_unpack(const volatile uint8_t *src, uint32_t src_max, uint8_t *dst, uint32_t dst_max,
                uint32_t *length, uint32_t *adler)
{
    z.in = src;
    z.in_end = src + src_max;
    z.bits = z.nbits = 0;
    z.out = dst;
    z.n = 0;
    z.max = dst_max;
    z.error = 0;

    uint32_t method = take(8), flags = take(8);
    if ((method & 15) != 8 || (flags & 0x20) || ((method << 8) + flags) % 31)
        return -1;
    int last = 0;
    while (!last && !z.error) {
        last = (int)take(1);
        uint32_t type = take(2);
        if (type == 0) {
            stored_block();
        } else if (type == 3) {
            z.error = -8;
        } else {
            if (type == 1)
                fixed_codes();
            else
                dynamic_codes();
            if (!z.error)
                compressed_block();
        }
    }
    z.bits = z.nbits = 0;               /* the checksum starts on a byte boundary */
    uint32_t want = 0;
    for (int i = 0; i < 4; i++)
        want = want << 8 | take(8);
    if (z.error)
        return z.error;

    uint32_t a = 1, b = 0;
    for (uint32_t i = 0; i < z.n;) {
        uint32_t end = z.n - i > 5000 ? i + 5000 : z.n;
        for (; i < end; i++) {
            a += dst[i];
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    *length = z.n;
    *adler = b << 16 | a;
    return *adler == want ? 0 : -9;
}
