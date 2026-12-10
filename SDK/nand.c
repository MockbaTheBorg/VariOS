/* The internal flash (nand.h), driven as Roland's loader drives it: data port 0xB2000000 (area 4, the bus as the
 * loader leaves it), control latch 0xB3000000, ready / busy on PDTRA bit 14 (high = ready). The latch values are the
 * loader's: bit 2 command, bit 0 address, bit 3 write enable (programs and erases), bit 1 while a command or address
 * goes out, 0 while data is read.
 *
 * Spare area of a page (SmartMedia): 4 data status, 5 block status (0xFF = good), 6-7 and 11-12 the block address
 * field (0x1000 | logical block in the zone << 1 | even parity), 8-10 the ECC of the second 256 bytes, 13-15 of the
 * first. The first good block of zone 0 holds the card information (CIS) and is never used. */
#include "hw.h"
#include "nand.h"

#define DATA        0xB2000000u
#define LATCH       0xB3000000u
#define RDY         0x4000u             /* PDTRA */
#define L_ALE       0x01
#define L_SEL       0x02
#define L_CLE       0x04
#define L_WE        0x08

#define PAGE        512
#define SPARE       16
#define PAGES       32
#define BLOCKS      2048
#define ZONE        1024                /* physical blocks of a zone */
#define LZONE       1000                /* logical blocks of a zone */
#define LBLOCKS     (2 * LZONE)
#define NONE        0xFFFFu
#define PATIENCE    4000000u

static uint8_t state;                   /* 0 not tried, 1 there, 2 none */
static uint16_t map[LBLOCKS];           /* logical block -> physical, NONE = never written */
static uint8_t free_map[BLOCKS / 8];    /* 1: erased or never used, may take a block */
static uint16_t next_free[2];           /* where each zone's search starts (spreads the wear) */
static uint8_t page_buf[PAGE + SPARE];

static int is_free(int b) { return free_map[b >> 3] >> (b & 7) & 1; }
static void set_free(int b, int on) { if (on) free_map[b >> 3] |= (uint8_t)(1 << (b & 7)); else free_map[b >> 3] &= (uint8_t)~(1 << (b & 7)); }

static int wait_ready(void)
{
    for (uint32_t n = 0; n < PATIENCE; n++)
        if (r16(PDTRA) & RDY) return 0;
    return -1;
}

static void command(uint8_t cmd, uint8_t we)
{
    w8(LATCH, (uint8_t)(L_CLE | L_SEL | we));
    w8(DATA, cmd);
}
static void address(const uint8_t *a, int n, uint8_t we)
{
    w8(LATCH, (uint8_t)(L_ALE | L_SEL | we));
    for (int i = 0; i < n; i++) w8(DATA, a[i]);
    w8(LATCH, (uint8_t)(L_SEL | we));
}

static int status(void)
{
    command(0x70, 0);
    w8(LATCH, L_SEL);
    w8(LATCH, 0);
    return r8(DATA);
}

/* n bytes of page p from column col: cmd 0x00 the data (col < 256), 0x50 the spare area (col = 512 + k) */
static int read_page(uint32_t p, int col, uint8_t *out, int n)
{
    uint8_t a[3] = { (uint8_t)(col >= PAGE ? col - PAGE : col), (uint8_t)p, (uint8_t)(p >> 8) };
    command(col >= PAGE ? 0x50 : 0x00, 0);
    address(a, 3, 0);
    w8(LATCH, 0);
    if (wait_ready()) return -1;
    for (int i = 0; i < n; i++) out[i] = r8(DATA);
    command(0x00, 0);                   /* back to the first half for the next read */
    w8(LATCH, 0);
    return 0;
}

static int program_page(uint32_t p, const uint8_t *data)
{
    uint8_t a[3] = { 0, (uint8_t)p, (uint8_t)(p >> 8) };
    command(0x00, L_WE);                /* the pointer at the first half */
    command(0x80, L_WE);
    address(a, 3, L_WE);
    for (int i = 0; i < PAGE + SPARE; i++) w8(DATA, data[i]);
    command(0x10, L_WE);
    w8(LATCH, L_SEL | L_WE);
    if (wait_ready()) return -1;
    return status() & 1 ? -1 : 0;
}

static int erase_block(int b)
{
    const uint32_t p = (uint32_t)b * PAGES;
    uint8_t a[2] = { (uint8_t)p, (uint8_t)(p >> 8) };
    command(0x60, L_WE);
    address(a, 2, L_WE);
    command(0xD0, L_WE);
    w8(LATCH, L_SEL | L_WE);
    if (wait_ready()) return -1;
    return status() & 1 ? -1 : 0;
}

/* ---------- ECC (SmartMedia, 3 bytes for 256) ---------- */
static uint8_t parity_table[256];       /* bit 6: odd parity of the byte; bits 0-5: the column parities */

static void ecc_init(void)
{
    for (int v = 0; v < 256; v++) {
        int b[8];
        for (int k = 0; k < 8; k++) b[k] = v >> k & 1;
        int cp0 = b[0] ^ b[2] ^ b[4] ^ b[6], cp1 = b[1] ^ b[3] ^ b[5] ^ b[7];
        int cp2 = b[0] ^ b[1] ^ b[4] ^ b[5], cp3 = b[2] ^ b[3] ^ b[6] ^ b[7];
        int cp4 = b[0] ^ b[1] ^ b[2] ^ b[3], cp5 = b[4] ^ b[5] ^ b[6] ^ b[7];
        int all = cp0 ^ cp1;
        parity_table[v] = (uint8_t)(cp0 | cp1 << 1 | cp2 << 2 | cp3 << 3 | cp4 << 4 | cp5 << 5 | all << 6);
    }
}

/* as Vemu's ecc256 (the firmware's code, Linux nand_ecc.c of the 2.6 days) */
static void ecc256(const uint8_t *d, uint8_t *code)
{
    uint8_t reg1 = 0, reg2 = 0, reg3 = 0;
    for (int j = 0; j < 256; j++) {
        const uint8_t idx = parity_table[d[j]];
        reg1 ^= idx & 0x3F;
        if (idx & 0x40) { reg3 ^= (uint8_t)j; reg2 ^= (uint8_t)~j; }
    }
    uint8_t t1 = (uint8_t)((reg3 & 0x80) | (reg2 & 0x80) >> 1 | (reg3 & 0x40) >> 1 | (reg2 & 0x40) >> 2 | (reg3 & 0x20) >> 2 |
                           (reg2 & 0x20) >> 3 | (reg3 & 0x10) >> 3 | (reg2 & 0x10) >> 4);
    uint8_t t2 = (uint8_t)((reg3 & 0x08) << 4 | (reg2 & 0x08) << 3 | (reg3 & 0x04) << 3 | (reg2 & 0x04) << 2 | (reg3 & 0x02) << 2 |
                           (reg2 & 0x02) << 1 | (reg3 & 0x01) << 1 | (reg2 & 0x01));
    code[0] = (uint8_t)~t2;
    code[1] = (uint8_t)~t1;
    code[2] = (uint8_t)((uint8_t)~reg1 << 2 | 0x03);
}

static int same3(const uint8_t *a, const uint8_t *b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }

/* 256 bytes against their stored code: 0 good or corrected (one bit), -1 not correctable. Rare: tries each bit. */
static int ecc_check(uint8_t *d, const uint8_t *stored)
{
    uint8_t c[3];
    ecc256(d, c);
    if (same3(c, stored)) return 0;
    int diff = 0;
    for (int k = 0; k < 3; k++) for (uint8_t x = c[k] ^ stored[k]; x; x &= (uint8_t)(x - 1)) diff++;
    if (diff == 1) return 0;            /* the code itself took the bit */
    for (int i = 0; i < 256; i++)
        for (int bit = 0; bit < 8; bit++) {
            d[i] ^= (uint8_t)(1 << bit);
            ecc256(d, c);
            if (same3(c, stored)) return 0;
            d[i] ^= (uint8_t)(1 << bit);
        }
    return -1;
}

/* ---------- the block table ---------- */
static uint16_t field_of(unsigned lba)
{
    unsigned v = 0x1000 | lba << 1, ones = 0;
    for (unsigned x = v; x; x >>= 1) ones += x & 1;
    return (uint16_t)(v | (ones & 1));
}

/* the logical block of a block's address field, -1 unused (erased), -2 not one of ours */
static int field_block(const uint8_t *s)
{
    uint16_t f = (uint16_t)(s[6] << 8 | s[7]);
    if (f == 0xFFFF) f = (uint16_t)(s[11] << 8 | s[12]);
    if (f == 0xFFFF) return -1;
    unsigned ones = 0;
    for (unsigned x = f; x; x >>= 1) ones += x & 1;
    if ((f & 0xF800) != 0x1000 || (ones & 1)) return -2;
    const int n = (f >> 1) & 0x3FF;
    return n < LZONE ? n : -2;
}

static int good(uint8_t status_byte)
{
    int zeros = 0;
    for (int k = 0; k < 8; k++) zeros += !(status_byte >> k & 1);
    return zeros < 2;                   /* SmartMedia: a bad block has two zero bits or more */
}

static int scan(void)
{
    uint8_t id[2];
    command(0xFF, 0);                   /* reset */
    w8(LATCH, L_SEL);
    if (wait_ready()) return -1;
    command(0x90, 0);
    { uint8_t z = 0; address(&z, 1, 0); }
    w8(LATCH, 0);
    id[0] = r8(DATA);
    id[1] = r8(DATA);
    if (id[1] != 0x75) return -1;       /* 32 MB, 512-byte pages: the unit's chip */
    ecc_init();
    for (int i = 0; i < LBLOCKS; i++) map[i] = NONE;
    for (int i = 0; i < BLOCKS / 8; i++) free_map[i] = 0;
    int cis = 0;
    uint8_t s[SPARE];
    for (int b = 0; b < BLOCKS; b++) {
        if (read_page((uint32_t)b * PAGES, PAGE, s, SPARE)) return -1;
        if (!good(s[5])) continue;
        const int zone = b / ZONE;
        if (!zone && !cis) { cis = 1; continue; }       /* the card information */
        const int n = field_block(s);
        if (n == -1) set_free(b, 1);
        else if (n >= 0 && map[zone * LZONE + n] == NONE) map[zone * LZONE + n] = (uint16_t)b;
        /* a second block of one logical block (a write cut short) or a stranger: left alone */
    }
    return 0;
}

int nand_present(void)
{
    if (!state) state = scan() ? 2 : 1;
    return state == 1;
}

/* sector k (0..31) of logical block lb into out: zeros if never written */
static int read_sector(int lb, int k, uint8_t *out)
{
    if (map[lb] == NONE) { for (int i = 0; i < PAGE; i++) out[i] = 0; return 0; }
    if (read_page((uint32_t)map[lb] * PAGES + (uint32_t)k, 0, page_buf, PAGE + SPARE)) return -1;
    if (ecc_check(page_buf, page_buf + PAGE + 13) || ecc_check(page_buf + 256, page_buf + PAGE + 8)) return -1;
    for (int i = 0; i < PAGE; i++) out[i] = page_buf[i];
    return 0;
}

int nand_read_many(uint32_t lba, uint8_t *buf, unsigned count)
{
    if (!nand_present() || lba + count > NAND_SECTORS) return -1;
    for (unsigned i = 0; i < count; i++)
        if (read_sector((int)((lba + i) / PAGES), (int)((lba + i) % PAGES), buf + (uint32_t)i * PAGE)) return -1;
    return 0;
}

static int take_free(int zone, int not)
{
    for (int k = 0; k < ZONE; k++) {
        const int b = zone * ZONE + (next_free[zone] + k) % ZONE;
        if (b != not && is_free(b)) { next_free[zone] = (uint16_t)((b + 1) % ZONE); return b; }
    }
    return -1;
}

/* sectors first..first+n-1 of logical block lb from data, the rest kept: into a fresh block, then the old one erased */
static int write_block(int lb, int first, int n, const uint8_t *data)
{
    const int zone = lb / LZONE, old = map[lb] == NONE ? -1 : map[lb];
    const uint16_t f = field_of((unsigned)(lb % LZONE));
    for (int tries = 0; tries < 8; tries++) {
        const int b = take_free(zone, old);
        if (b < 0) return -1;
        set_free(b, 0);
        if (erase_block(b)) continue;   /* a block that will not erase stays out of use */
        int ok = 1;
        for (int k = 0; k < PAGES && ok; k++) {
            static uint8_t page[PAGE + SPARE];
            if (k >= first && k < first + n) for (int i = 0; i < PAGE; i++) page[i] = data[(k - first) * PAGE + i];
            else if (read_sector(lb, k, page)) { ok = 0; break; }
            uint8_t *s = page + PAGE;
            for (int i = 0; i < SPARE; i++) s[i] = 0xFF;
            s[6] = s[11] = (uint8_t)(f >> 8);
            s[7] = s[12] = (uint8_t)f;
            ecc256(page, s + 13);
            ecc256(page + 256, s + 8);
            if (program_page((uint32_t)b * PAGES + (uint32_t)k, page)) ok = 0;
        }
        if (!ok) { erase_block(b); continue; }       /* not freed: it failed once */
        map[lb] = (uint16_t)b;
        if (old >= 0 && !erase_block(old)) set_free(old, 1);
        return 0;
    }
    return -1;
}

int nand_write_many(uint32_t lba, const uint8_t *buf, unsigned count)
{
    if (!nand_present() || lba + count > NAND_SECTORS) return -1;
    while (count) {
        const int lb = (int)(lba / PAGES), k = (int)(lba % PAGES);
        unsigned n = PAGES - (unsigned)k;
        if (n > count) n = count;
        if (write_block(lb, k, (int)n, buf)) return -1;
        lba += n; buf += n * PAGE; count -= n;
    }
    return 0;
}
