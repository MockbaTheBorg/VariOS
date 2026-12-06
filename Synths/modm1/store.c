/* Mod-M1 loader: the wave ROM files, the list of SysEx banks in B:\M1\ and B:\SYX\M1\, the bank's programs and combinations, and
 * the sound that plays. Integer code only (CHLD task through va_service, and the PC tests): no float, no libc, no
 * division by a non-constant, no multi-byte reads through casted pointers into unaligned data.
 *
 * SysEx (Korg, M1 = model 0x19; README "SysEx"): F0 42 3n 19 ff ... F7 with the data 7-bit packed (a byte with
 * the top bits, then up to 7 bytes). ff = 40 program, 49 combination, 4C all programs, 4D all combinations,
 * 50 all data (global with the drum kits, combinations, programs, sequencer), 51 global. */
#include "ui.h"
#include "modm1.h"
#include "fs.h"

#define ROM_MAGIC1      0x3152314Du     /* "M1R1": no factory programs */
#define ROM_MAGIC2      0x3252314Du     /* "M1R2": the factory programs at the offset in bytes 60-63 */
#define ROM_MAGIC3      0x3352314Du     /* "M1R3": as M1R2, zones 8 bytes (+ level, cutoff) */
#define HAS_PROGS(h)    (le32(h) == ROM_MAGIC2 || le32(h) == ROM_MAGIC3)
#define FILE_MAX        (512u * 1024u)  /* a bank file */
#define UNPACK_MAX      48000u          /* the largest dump: all data, 43559 bytes on the factory file */
#define GLOBAL_SIZE     861u            /* 21 bytes of settings, then the four kits */
#define KIT_AT          21u

struct mm_rom mm_rom;
int mm_plus1;
struct mm_sound mm_cur;
volatile int mm_ready;
volatile uint32_t mm_loads;
volatile uint8_t mm_state;
const char *volatile mm_error = "";
struct mm_bank_file mm_banks[MM_MAX_BANKS];
volatile int mm_nbanks, mm_bank = -1, mm_nsounds, mm_sound;
int mm_nprogs, mm_ncombis;
char mm_bank_name[17];
volatile uint32_t mm_listrev;

static struct mm_bankdata bank;
static uint8_t unpacked[UNPACK_MAX];
static uint8_t *file_buf;
static uint8_t factory_kits[MM_KITS][MM_KIT_SIZE];
static uint8_t card_kits[MM_KITS][MM_KIT_SIZE];         /* the bank's card's kits, if card_has_kits */
static uint16_t plus_drums[255 - MM_M1_DRUMS];          /* the Plus+1's drum entries, put back after a card's */
static int card_has_kits;
static const uint8_t *factory_progs;    /* 100 programs, or 0 (an M1R1 ROM file) */
static int progs_avail;                 /* programs a combination of the bank may use: its own, then the factory's */
static int have_rom = -1;               /* -1 not tried, 0 failed, 1 loaded */
static volatile int want_bank = -1, want_sound = -1, want_combi = -1;   /* want_combi >= 0: want_sound is a number in that list */
static volatile uint32_t want_rev, done_rev;

int mm_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

static void zero(void *p, uint32_t n) { uint8_t *b = p; while (n--) *b++ = 0; }
static void copy(void *to, const void *from, uint32_t n) { uint8_t *t = to; const uint8_t *f = from; while (n--) *t++ = *f++; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static void fail(const char *why) { mm_error = why; mm_state = MM_ERROR; }

/* ---------- wave ROM ---------- */

/* M1.bin is the M1 itself; PLUS1.bin, if there, the Plus+1 board: its multisounds follow the M1's as 100 and up, its
 * drums as 45 and up, its PCM follows the M1's (both in B:\ROM\M1\). A bank in B:\SYX\M1\ may have a card: a .bin
 * file of the same name in B:\ROM\M1\ (m1cards.py), loaded with the bank; its multisounds are then the card multisounds 100 and up (mm_rom.card_first).
 * All go into one allocation (the bare runtime gives only one): the tables of all merged in front, room for the
 * largest card's, then the PCM of all, room for the largest card's, then the bank file buffer. */
static struct mm_multi *t_multi;
static struct mm_zone *t_zone;
static struct mm_sample *t_sample;
static uint16_t *t_drum;
static uint8_t *t_progs;
static uint16_t *t_curves;              /* EG rise, EG fall, velocity, MG rate, MG delay, PMG and VDF MG depth (INT M1.bin "CRV2") */
#define CURVE_WORDS     (256 * 3 + 100 * 4)
static int16_t *card_pcm;
static int fixed_nm, fixed_nz, fixed_ns, fixed_nd, plus_nm;    /* the M1 and the Plus+1, without a card */
static uint32_t fixed_words, card_nm, card_nz, card_ns, card_nd, card_words;  /* the largest card of the bank list */

static int read_all(int fd, uint8_t *to, uint32_t n)
{
    while (n) {
        int chunk = n > 65536u ? 65536 : (int)n;
        int got = va_fs_read(fd, to, chunk);
        if (got <= 0) return -1;
        va_load_add((uint32_t)got);           /* the "Loading... NN%" of the menu */
        to += got;
        n -= (uint32_t)got;
    }
    return 0;
}

/* 0, -1 no file, -2 not a ROM file */
static int rom_header(const char *path, uint8_t *h)
{
    int fd = va_fs_open(path);
    if (fd < 0) return -1;
    int got = va_fs_read(fd, h, 64);
    va_fs_close(fd);
    if (got != 64 || (le32(h) != ROM_MAGIC1 && !HAS_PROGS(h))) return -2;
    if (le32(h + 40) < 64u || le32(h + 40) - 64u > FILE_MAX) return -2;     /* the tables pass through file_buf */
    return 0;
}

static uint32_t max32(uint32_t a, uint32_t b) { return a > b ? a : b; }
static uint32_t al4(uint32_t n) { return (n + 3u) & ~3u; }

/* the M1's four kits of 30 keys (SysEx global, M1.bin) into kits of MM_KIT_KEYS: the other keys empty */
static void hw_kits(uint8_t to[MM_KITS][MM_KIT_SIZE], const uint8_t *from)
{
    for (int k = 0; k < MM_KITS; k++) {
        zero(to[k], MM_KIT_SIZE);
        copy(to[k], from + k * MM_HW_KIT, MM_HW_KIT);
    }
}

/* reads a ROM file: its tables into file_buf, its PCM to pcm; appends the tables to the merged ones. 0 or a message */
static const char *add_rom(const char *path, const uint8_t *h, int16_t *pcm, int base)
{
    uint32_t pcm_at = le32(h + 40), words = le32(h + 16);
    int nm = (int)le16(h + 4), nz = (int)le16(h + 6), ns = (int)le16(h + 8), nd = (int)le16(h + 10);
    int fd = va_fs_open(path);
    if (fd < 0) return "ROM read error";
    va_load_begin(pcm_at + words * 2u);
    int bad = read_all(fd, file_buf, 64) || read_all(fd, file_buf, pcm_at - 64u) || read_all(fd, (uint8_t *)pcm, words * 2u);
    va_fs_close(fd);
    if (bad) return "ROM read error";
    const uint8_t *f = file_buf - 64;                   /* file offsets */
    const uint8_t *m = f + le32(h + 20), *z = f + le32(h + 24), *s = f + le32(h + 28), *d = f + le32(h + 32);
    uint32_t end = pcm_at;
    const uint32_t zs = le32(h) == ROM_MAGIC3 ? 8u : 6u;
    if (le32(h + 20) + nm * 16u > end || le32(h + 24) + nz * zs > end || le32(h + 28) + ns * 16u > end
        || le32(h + 32) + nd * 2u > end) return "Bad ROM: tables";
    /* every reference must stay inside the tables: the engine does not check again */
    for (int i = 0; i < nm; i++)
        if ((int)le16(m + i * 16 + 12) + m[i * 16 + 11] > nz) return "Bad ROM: zones";
    for (int i = 0; i < nz; i++)
        if ((int)le16(z + i * zs + 4) >= ns) return "Bad ROM: samples";
    for (int i = 0; i < ns; i++) {
        const uint8_t *p = s + i * 16;
        if (le32(p) > le32(p + 8) || le32(p + 4) > le32(p + 8) || le32(p + 8) >= words) return "Bad ROM: addresses";
    }
    for (int i = 0; i < nd; i++)
        if ((int)le16(d + i * 2) >= ns) return "Bad ROM: drums";
    int z0 = mm_rom.nzones, s0 = mm_rom.nsamples;
    uint32_t w0 = mm_rom.pcm_words;
    for (int i = 0; i < nm; i++) {
        struct mm_multi *t = &t_multi[mm_rom.nmulti + i];
        copy(t->name, m + i * 16, 10);
        t->kind = m[i * 16 + 10];
        t->nzones = m[i * 16 + 11];
        t->first = (uint16_t)(le16(m + i * 16 + 12) + (uint32_t)z0);
        t->pad = 0;
    }
    for (int i = 0; i < nz; i++) {
        struct mm_zone *t = &t_zone[z0 + i];
        const uint8_t *q = z + i * zs;
        t->top = q[0];
        t->root = q[1];
        t->cents = (int8_t)q[2];
        t->level = zs == 8 ? (int8_t)q[6] : 0;
        t->cutoff = zs == 8 ? (int8_t)q[7] : 0;
        t->pad = 0;
        t->sample = (uint16_t)(le16(q + 4) + (uint32_t)s0);
    }
    for (int i = 0; i < ns; i++) {
        struct mm_sample *t = &t_sample[s0 + i];
        const uint8_t *p = s + i * 16;
        t->start = le32(p) + w0;
        t->loop = le32(p + 4) + w0;
        t->end = le32(p + 8) + w0;
        t->looped = p[12];
    }
    for (int i = 0; i < nd; i++) t_drum[mm_rom.ndrums + i] = (uint16_t)(le16(d + i * 2) + (uint32_t)s0);
    if (base) {
        mm_rom.rate = le32(h + 12);
        hw_kits(factory_kits, f + le32(h + 36));
        if (HAS_PROGS(h) && le32(h + 60) + MM_PROGS * MM_PROG_SIZE <= end && f[le32(h + 60)]) {
            copy(t_progs, f + le32(h + 60), MM_PROGS * MM_PROG_SIZE);
            factory_progs = t_progs;
        }                                               /* else built without the factory data */
        uint32_t c = le32(h + 60) + al4(MM_PROGS * MM_PROG_SIZE);
        if (!HAS_PROGS(h) || c + 4 + CURVE_WORDS * 2 > end || le32(f + c) != 0x32565243u)
            return "Old M1.bin: rebuild it";          /* "CRV2" */
        for (int i = 0; i < CURVE_WORDS; i++) t_curves[i] = (uint16_t)le16(f + c + 4 + 2 * i);
    } else if (le32(h + 12) != mm_rom.rate) return "ROM file: other rate";
    else if (HAS_PROGS(h) && le32(h + 60) - le32(h + 36) == sizeof card_kits && le32(h + 60) <= end) {
        copy(card_kits, f + le32(h + 36), sizeof card_kits);         /* a card's own kits (m1cards.py) */
        for (int k = 0; k < MM_KITS; k++)
            for (int i = 0; i < MM_KIT_SIZE; i += K_SIZE)
                if (card_kits[k][i + K_SOUND]) card_has_kits = 1;
    }
    mm_rom.nmulti += nm;
    mm_rom.nzones += nz;
    mm_rom.nsamples += ns;
    mm_rom.ndrums += nd;
    mm_rom.pcm_words += words;
    return 0;
}

static int load_rom(void)
{
    uint8_t h[64], hp[64];
    int r = rom_header(MM_ROM_FILE, h);
    if (r) { fail(r == -1 ? "No ROM\\M1\\INT M1.bin" : "Bad INT M1.bin"); return -1; }
    r = rom_header(MM_PLUS_FILE, hp);
    if (r == -2) { fail("Bad INT PLUS1.bin"); return -1; }
    int plus = !r;
    /* the Plus+1 numbers continue the M1's: 100 multisounds, 44 drums */
    if (plus && (le16(h + 4) != MM_CARD_MULTI || le16(h + 10) != MM_M1_DRUMS)) { fail("INT PLUS1.bin: M1.bin not an M1"); return -1; }
    uint32_t nm = le16(h + 4) + (plus ? le16(hp + 4) : 0u), nz = le16(h + 6) + (plus ? le16(hp + 6) : 0u);
    uint32_t ns = le16(h + 8) + (plus ? le16(hp + 8) : 0u), nd = le16(h + 10) + (plus ? le16(hp + 10) : 0u);
    uint32_t w1 = le32(h + 16), w2 = plus ? le32(hp + 16) : 0u;
    if (nz > 65535u || ns > 65535u) { fail("Bad ROM: tables"); return -1; }
    if (nz + card_nz > 65535u || ns + card_ns > 65535u) { fail("Card: too many zones"); return -1; }
    nm += card_nm; nz += card_nz; ns += card_ns;
    uint32_t ndr = max32(nd, MM_M1_DRUMS + card_nd);    /* a card's drums take the Plus+1's numbers, 45 and up */
    uint32_t tables = nm * 16u + nz * (uint32_t)sizeof(struct mm_zone) + ns * 16u + al4(ndr * 2u) + al4(MM_PROGS * MM_PROG_SIZE) + CURVE_WORDS * 2u;
    uint8_t *mem = va_fw_malloc(tables + (w1 + w2 + card_words) * 2u + FILE_MAX + 64u);
    if (!mem) { fail("No memory for ROM"); return -1; }
    mem = (uint8_t *)(((uintptr_t)mem + 3u) & ~(uintptr_t)3u);
    t_multi = (struct mm_multi *)mem;
    t_zone = (struct mm_zone *)(mem + nm * 16u);
    t_sample = (struct mm_sample *)((uint8_t *)t_zone + nz * (uint32_t)sizeof(struct mm_zone));
    t_drum = (uint16_t *)((uint8_t *)t_sample + ns * 16u);
    t_progs = (uint8_t *)t_drum + al4(ndr * 2u);
    t_curves = (uint16_t *)(t_progs + al4(MM_PROGS * MM_PROG_SIZE));
    int16_t *pcm = (int16_t *)(mem + tables);
    card_pcm = pcm + w1 + w2;
    file_buf = mem + tables + al4((w1 + w2 + card_words) * 2u);
    mm_rom.multi = t_multi;
    mm_rom.zone = t_zone;
    mm_rom.sample = t_sample;
    mm_rom.drum = t_drum;
    mm_rom.eg_rise = t_curves;
    mm_rom.eg_fall = t_curves + 256;
    mm_rom.vel_curve = t_curves + 512;
    mm_rom.mg_rate = t_curves + 768;
    mm_rom.mg_delay = t_curves + 868;
    mm_rom.pmg_depth = t_curves + 968;
    mm_rom.fmg_depth = t_curves + 1068;
    mm_rom.pcm = pcm;
    mm_state = MM_LOADING;
    const char *e = add_rom(MM_ROM_FILE, h, pcm, 1);
    if (!e && plus) e = add_rom(MM_PLUS_FILE, hp, pcm + w1, 0);
    if (e) { fail(e); return -1; }
    mm_plus1 = plus;
    fixed_nm = mm_rom.nmulti; fixed_nz = mm_rom.nzones; fixed_ns = mm_rom.nsamples; fixed_words = mm_rom.pcm_words;
    fixed_nd = mm_rom.ndrums;
    for (int i = MM_M1_DRUMS; i < fixed_nd; i++) plus_drums[i - MM_M1_DRUMS] = t_drum[i];
    plus_nm = plus ? (int)le16(hp + 4) : 0;
    mm_rom.card_first = MM_CARD_MULTI;
    mm_rom.ncard = plus_nm;
    return 0;
}

/* ---------- SysEx ---------- */

/* packed bytes from..end -> unpacked; returns the number of bytes */
static uint32_t unpack(const uint8_t *p, const uint8_t *end, uint8_t *out, uint32_t max)
{
    uint32_t n = 0;
    while (p < end) {
        uint8_t top = *p++;
        for (int j = 0; j < 7 && p < end && n < max; j++) out[n++] = (uint8_t)(*p++ | ((top >> j) & 1) << 7);
    }
    return n;
}

static int printable_name(const uint8_t *p)
{
    for (int i = 0; i < 10; i++) if (p[i] > 0x7E || (p[i] < 0x20 && p[i])) return 0;
    return 1;
}
static int plausible_program(const uint8_t *p) { return printable_name(p) && p[M_MODE] <= 2; }
static int plausible_combi(const uint8_t *p) { return printable_name(p) && p[C_TYPE] <= 4; }

static uint32_t packed_size(uint32_t n) { uint32_t g = n / 7u, r = n - g * 7u; return g * 8u + (r ? r + 1u : 0u); }

/* A dump of whole programs, combinations or a global block. The bytes between the function byte and the packed data
 * differ between dumps (0x4C has a memory byte) and between programs that wrote the files, so 0-3 are tried: the
 * one that leaves whole records with a plausible first one wins. Returns the unpacked bytes (in unpacked[]), 0 if
 * none fits. */
static uint32_t records(const uint8_t *body, const uint8_t *end, uint32_t unit, int (*ok)(const uint8_t *))
{
    int best = -1;
    for (int skip = 0; skip <= 3; skip++) {
        if (body + skip >= end) break;
        uint32_t n = unpack(body + skip, end, unpacked, UNPACK_MAX);
        if (n < unit || (ok && !ok(unpacked))) continue;
        uint32_t whole = 0;
        while (whole + unit <= n) whole += unit;                        /* no division: the unit is a variable */
        if (packed_size(whole) == (uint32_t)(end - body - skip)) return n;      /* exact: nothing left over */
        if (best < 0) best = skip;
    }
    return best < 0 ? 0 : unpack(body + best, end, unpacked, UNPACK_MAX);
}

static void add_programs(const uint8_t *d, uint32_t n, struct mm_bankdata *b)
{
    for (uint32_t at = 0; at + MM_PROG_SIZE <= n && b->nprogs < MM_PROGS; at += MM_PROG_SIZE)
        copy(b->prog[b->nprogs++], d + at, MM_PROG_SIZE);
}

static void add_combis(const uint8_t *d, uint32_t n, struct mm_bankdata *b)
{
    for (uint32_t at = 0; at + MM_COMBI_SIZE <= n && b->ncombis < MM_COMBIS; at += MM_COMBI_SIZE)
        copy(b->combi[b->ncombis++], d + at, MM_COMBI_SIZE);
}

static void take_kits(const uint8_t *global, struct mm_bankdata *b)
{
    hw_kits(b->kits, global + KIT_AT);
    b->have_kits = 1;
}

/* All data: the packing starts 3 bytes after the function byte on the factory file (README); other headers are
 * tried too, and the one whose first program decodes is taken. The sequencer data after the programs is not
 * used, so the length says nothing here. */
static int all_data(const uint8_t *body, const uint8_t *end, struct mm_bankdata *b)
{
    static const uint8_t skip[] = { 3, 1, 2, 0 };
    const uint32_t progs_at = GLOBAL_SIZE + MM_COMBIS * MM_COMBI_SIZE;
    for (unsigned k = 0; k < sizeof skip; k++) {
        if (body + skip[k] >= end) continue;
        uint32_t n = unpack(body + skip[k], end, unpacked, UNPACK_MAX);
        if (n < progs_at + MM_PROGS * MM_PROG_SIZE || !plausible_program(unpacked + progs_at)
            || !plausible_combi(unpacked + GLOBAL_SIZE)) continue;
        take_kits(unpacked, b);
        add_combis(unpacked + GLOBAL_SIZE, MM_COMBIS * MM_COMBI_SIZE, b);
        add_programs(unpacked + progs_at, MM_PROGS * MM_PROG_SIZE, b);
        return 1;
    }
    return 0;
}

/* The start of an M1 message: F0 42 3n 19 in a .SYX file; in a Standard MIDI File the F0 is followed by the
 * message's length (1-4 bytes) before the 42. Returns the index of the 42, or -1. */
static int m1_message(const uint8_t *buf, uint32_t i, uint32_t len)
{
    if (buf[i] != 0xF0) return -1;
    for (uint32_t k = i + 1; k <= i + 5 && k + 4 < len; k++) {
        if (buf[k] == 0x42 && (buf[k + 1] & 0xF0) == 0x30 && buf[k + 2] == 0x19) return (int)k;
        if (k > i + 1 && !(buf[k - 1] & 0x80)) break;  /* the length (a variable-length number) ended */
    }
    return -1;
}

int mm_parse_syx(const uint8_t *buf, uint32_t len, struct mm_bankdata *b)
{
    int dumps = 0;
    for (uint32_t i = 0; i + 5 < len; i++) {
        int at = m1_message(buf, i, len);
        if (at < 0) continue;
        uint32_t e = (uint32_t)at + 4;
        while (e < len && buf[e] != 0xF7) e++;
        if (e >= len) break;
        const uint8_t *body = buf + at + 4, *end = buf + e;
        uint32_t n;
        switch (buf[at + 3]) {
        case 0x40:                                      /* one program (edit buffer) */
        case 0x4C:                                      /* all programs */
            n = records(body, end, MM_PROG_SIZE, plausible_program);
            if (n) { add_programs(unpacked, n, b); dumps++; }
            break;
        case 0x49:                                      /* one combination (edit buffer) */
        case 0x4D:                                      /* all combinations */
            n = records(body, end, MM_COMBI_SIZE, plausible_combi);
            if (n) { add_combis(unpacked, n, b); dumps++; }
            break;
        case 0x50:
            dumps += all_data(body, end, b);
            break;
        case 0x51:                                      /* global: the drum kits */
            n = records(body, end, GLOBAL_SIZE, 0);
            if (n >= KIT_AT + MM_KITS * MM_HW_KIT) { take_kits(unpacked, b); dumps++; }
            break;
        }
        i = e;
    }
    return dumps;
}

/* ---------- banks ---------- */

/* .syx, or .mid (a Standard MIDI File with the dumps in it, as some M1 banks come) */
static int is_syx(const char *n, int len)
{
    if (len <= 4 || n[len - 4] != '.') return 0;
    int a = upper(n[len - 3]), b = upper(n[len - 2]), c = upper(n[len - 1]);
    return (a == 'S' && b == 'Y' && c == 'X') || (a == 'M' && b == 'I' && c == 'D');
}

static int before(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) a++, b++;
    return upper(*a) < upper(*b);
}

/* the path of bank i; card: of its card file (B:\ROM\M1\, .bin in place of .syx / .mid) */
static void bank_path(int i, int card, char *path)
{
    const char *dir = card ? MM_ROM_DIR : MM_SYX_DIR;
    int p = 0;
    while (*dir) path[p++] = *dir++;
    for (int k = 0; mm_banks[i].file[k]; k++) path[p++] = mm_banks[i].file[k];
    if (card) { path[p - 3] = 'b'; path[p - 2] = 'i'; path[p - 1] = 'n'; }
    path[p] = 0;
}


static int list_dir(const char *dir, int n)
{
    void *d = va_fs_opendir(dir);
    if (!d) return n;
    const uint8_t *e;
    while ((e = va_fs_readdir(d)) && n < MM_MAX_BANKS) {
        int len = (int)VA_DE_NAMELEN(e);
        const char *name = VA_DE_NAME(e);
        if (len >= MM_NAME || !is_syx(name, len)) continue;
        for (int k = 0; k < len; k++) mm_banks[n].file[k] = name[k];
        mm_banks[n].file[len] = 0;
        mm_banks[n].card = 0;
        char path[MM_NAME + 16];
        uint8_t h[64];
        bank_path(n, 1, path);
        /* a card: at most 155 multisounds (card numbers 100-255) and 211 drums (45-255) */
        if (!rom_header(path, h) && le16(h + 4) <= 255 - MM_CARD_MULTI && le16(h + 10) <= 255 - MM_M1_DRUMS) {
            mm_banks[n].card = 1;
            card_nm = max32(card_nm, le16(h + 4));
            card_nz = max32(card_nz, le16(h + 6));
            card_ns = max32(card_ns, le16(h + 8));
            card_nd = max32(card_nd, le16(h + 10));
            card_words = max32(card_words, le32(h + 16));
        }
        n++;
    }
    va_fs_closedir(d);
    return n;
}

/* the factory banks (m1rom.py, make rom) first, then by name */
static int same(const char *a, const char *b) { return !before(a, b) && !before(b, a); }

static int rank(const char *n) { return same(n, "MPC-00P M1 Presets.syx") ? 0 : same(n, "INT PLUS1.syx") ? 1 : 2; }

static int sorts_before(const char *a, const char *b)
{
    const int ra = rank(a), rb = rank(b);
    return ra != rb ? ra < rb : before(a, b);
}

/* the banks of B:\SYX\M1\ */
static void list_banks(void)
{
    const int n = list_dir(MM_SYX_DIR, 0);
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && sorts_before(mm_banks[j].file, mm_banks[j - 1].file); j--) {
            struct mm_bank_file *x = &mm_banks[j], *y = &mm_banks[j - 1];
            for (int k = 0; k < MM_NAME; k++) { char t = x->file[k]; x->file[k] = y->file[k]; y->file[k] = t; }
            uint8_t t = x->card; x->card = y->card; y->card = t;   /* byte by byte: a struct copy calls memcpy */
        }
    mm_nbanks = n;
    mm_listrev++;
}

/* the card of bank i, or none: the Plus+1 multisounds are then the card multisounds. A card that cannot be read
 * leaves the bank without one (its card oscillators silent) and says why in mm_error. */
static void load_card(int i)
{
    mm_ready = 0;                       /* the engine drops its voices: their samples may go */
    mm_rom.nmulti = fixed_nm; mm_rom.nzones = fixed_nz; mm_rom.nsamples = fixed_ns; mm_rom.pcm_words = fixed_words;
    mm_rom.ndrums = fixed_nd;
    for (int d = MM_M1_DRUMS; d < fixed_nd; d++) t_drum[d] = plus_drums[d - MM_M1_DRUMS];
    mm_rom.card_first = MM_CARD_MULTI;
    mm_rom.ncard = plus_nm;
    card_has_kits = 0;
    if (!mm_banks[i].card) return;
    char path[MM_NAME + 16];
    uint8_t h[64];
    bank_path(i, 1, path);
    const char *e = "Bad card file";
    /* the file may have changed since the list was made: it must still fit the room */
    if (!rom_header(path, h) && le16(h + 10) <= card_nd && le16(h + 4) <= card_nm && le16(h + 6) <= card_nz
        && le16(h + 8) <= card_ns && le32(h + 16) <= card_words) {
        if (le16(h + 10)) mm_rom.ndrums = MM_M1_DRUMS;  /* its drums are 45 and up, in place of the Plus+1's */
        e = add_rom(path, h, card_pcm, 0);
    }
    if (e) {
        mm_error = e;
        card_has_kits = 0;
        mm_rom.nmulti = fixed_nm; mm_rom.nzones = fixed_nz; mm_rom.nsamples = fixed_ns; mm_rom.pcm_words = fixed_words;
        mm_rom.ndrums = fixed_nd;
        mm_rom.ncard = 0;
        return;
    }
    if (le16(h + 4)) {                  /* a card of drums and kits only keeps the Plus+1 multisounds */
        mm_rom.card_first = fixed_nm;
        mm_rom.ncard = (int)le16(h + 4);
    }
}

static int load_bank(int i)
{
    char path[MM_NAME + 16];
    bank_path(i, 0, path);
    int fd = va_fs_open(path);
    if (fd < 0) { fail("Cannot open bank"); return -1; }
    uint32_t len = 0;
    for (;;) {
        int got = va_fs_read(fd, file_buf + len, (int)(FILE_MAX - len > 65536u ? 65536u : FILE_MAX - len));
        if (got <= 0) break;
        len += (uint32_t)got;
        if (len >= FILE_MAX) break;
    }
    va_fs_close(fd);
    zero(&bank, sizeof bank);
    if (!mm_parse_syx(file_buf, len, &bank) || bank.nprogs + bank.ncombis == 0) { fail("No M1 data in file"); return -1; }
    if (!bank.have_kits) copy(bank.kits, factory_kits, sizeof bank.kits);
    /* combinations whose programs are not in the file play the factory programs of those numbers */
    progs_avail = bank.nprogs;
    if (factory_progs && bank.ncombis)
        for (; progs_avail < MM_PROGS; progs_avail++) copy(bank.prog[progs_avail], factory_progs + progs_avail * MM_PROG_SIZE, MM_PROG_SIZE);
    mm_bank = i;
    mm_nprogs = bank.nprogs;
    mm_ncombis = bank.ncombis;
    mm_nsounds = bank.nprogs + bank.ncombis;
    load_card(i);
    if (!bank.have_kits && card_has_kits) copy(bank.kits, card_kits, sizeof bank.kits);  /* the card's kits */
    int k = 0, dot = mm_len(mm_banks[i].file) - 4;     /* without ".syx" (is_syx: the name ends so) */
    for (const char *f = mm_banks[i].file; k < dot && k < 16; f++) mm_bank_name[k++] = *f;
    mm_bank_name[k] = 0;
    mm_listrev++;
    return 0;
}

/* ---------- the sound ---------- */

static void name_of(const uint8_t *d, char *out)
{
    for (int i = 0; i < 10; i++) out[i] = d[i] >= 0x20 && d[i] < 0x7F ? (char)d[i] : ' ';
    out[10] = 0;
}

void mm_sound_name(int s, char *out)
{
    if (s < 0 || s >= mm_nsounds) { out[0] = 0; return; }
    int combi = s >= mm_nprogs, n = combi ? s - mm_nprogs : s;
    out[0] = combi ? 'C' : 'P';             /* no number on the LCD: the PC program shows bank:program */
    out[1] = ':';
    name_of(combi ? bank.combi[n] : bank.prog[n], out + 2);
}

static void timbre_program(struct mm_timbre *t, const uint8_t *prog)
{
    copy(t->prog, prog, MM_PROG_SIZE);
    t->transpose = t->detune = 0;
    t->level = 99;
    t->pan = 5;
    t->key_low = 0; t->key_high = 127; t->vel_low = 1; t->vel_high = 127;
    t->channel = 0;
}

static void select_sound(int s)
{
    mm_ready = 0;                       /* the engine drops its voices and keeps away from mm_cur */
    struct mm_sound *c = &mm_cur;
    copy(c->kits, bank.kits, sizeof c->kits);
    if (s < mm_nprogs) {
        c->combi = 0;
        c->type = 0;
        c->ntimbres = 1;
        timbre_program(&c->t[0], bank.prog[s]);
        copy(c->fx, bank.prog[s] + M_FX, 25);
        name_of(bank.prog[s], c->name);
    } else {
        const uint8_t *d = bank.combi[s - mm_nprogs];
        static const uint8_t used[5] = { 1, 2, 2, 2, 8 };
        int n = 0;
        c->combi = 1;
        c->type = d[C_TYPE] <= 4 ? d[C_TYPE] : 4;
        for (int i = 0; i < used[c->type]; i++) {
            const uint8_t *t = d + C_TIMBRE + i * T_SIZE;
            if (t[T_CHANNEL] & 0x10 || t[T_PROG] >= progs_avail) continue;     /* off, a card program, or none */
            struct mm_timbre *m = &c->t[n++];
            timbre_program(m, bank.prog[t[T_PROG]]);
            m->level = t[T_LEVEL] > 99 ? 99 : t[T_LEVEL];
            m->transpose = (int8_t)t[T_TRANSPOSE];
            m->detune = (int8_t)t[T_DETUNE];
            m->pan = (uint8_t)(t[T_PAN] & 15);
            m->key_high = t[T_KEY_TOP]; m->key_low = t[T_KEY_BOTTOM];
            m->vel_high = t[T_VEL_TOP]; m->vel_low = t[T_VEL_BOTTOM];
            m->channel = t[T_CHANNEL] & 15;
        }
        c->ntimbres = (uint8_t)n;
        copy(c->fx, d + C_FX, 25);
        name_of(d, c->name);
    }
    mm_sound = s;
    mm_loads++;
    mm_ready = 1;
}

/* ---------- requests ---------- */

void mm_request_sound(int s) { want_combi = -1; want_sound = s; want_rev++; }
void mm_request_bank(int b) { want_bank = b; want_combi = -1; want_sound = 0; want_rev++; }
/* the list is chosen when the bank is loaded: its number of programs is not known before */
void mm_request_program(int b, int combi, int n) { if (b >= 0) want_bank = b; want_combi = combi; want_sound = n; want_rev++; }

void mm_service(void)
{
    if (have_rom < 0) {
        list_banks();                   /* first: the room for the cards */
        have_rom = !load_rom();
        if (have_rom) mm_state = mm_nbanks ? MM_IDLE : MM_ERROR;
        if (have_rom && !mm_nbanks) mm_error = "No SYX\\M1 files";
    }
    if (have_rom <= 0 || want_rev == done_rev) return;
    uint32_t rev = want_rev;
    int b = want_bank, s = want_sound, combi = want_combi;
    if (b >= mm_nbanks) b = mm_nbanks - 1;
    if (b < 0) b = mm_bank >= 0 ? mm_bank : 0;
    if (b >= 0 && b != mm_bank) {
        mm_state = MM_LOADING;
        if (load_bank(b)) { done_rev = rev; return; }
    }
    if (mm_bank >= 0 && mm_nsounds) {
        if (combi > 0) s = mm_ncombis ? mm_nprogs + (s < mm_ncombis ? s : mm_ncombis - 1) : 0;
        else if (combi == 0 && mm_nprogs && s >= mm_nprogs) s = mm_nprogs - 1;
        if (s < 0) s = 0;
        if (s >= mm_nsounds) s = mm_nsounds - 1;
        select_sound(s);
        mm_state = MM_OK;
    }
    done_rev = rev;
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int mm_busy(void) { return want_rev != done_rev || mm_state == MM_LOADING; }
