/* Mod-TRex loader: the ROM files of B:\ROM\TRITON\, the sample cache, the PCG files of B:\PCG\TRITON\ and the
 * sound that plays. Integer code only (CHLD task through va_service, and the PC tests): no float, no libc, no
 * division by a non-constant, no multi-byte reads through casted pointers into unaligned data.
 *
 * Memory: the bare runtime gives one allocation. It holds the ROM tables, the banks (and a copy of the factory
 * banks), and the rest is the sample cache. The internal ROM alone is 44 MB of PCM, the cards 14-22 MB each: the
 * cache holds the samples of the sounds that were played, and a new sound reads the samples it lacks from the card
 * (README "Sample cache"). */
#include "ui.h"
#include "modtrex.h"
#include "fs.h"

#define ROM_MAGIC       0x31585254u     /* "TRX1" */
#define ARENA_MAX       (56u << 20)
#define ARENA_MIN       (16u << 20)
#define HEAD            64u
#define FLT_BYTES       (4u + 2u * TX_FLT_WORDS)        /* INT.bin "FLT1" block */
#define GM_PROGS        384             /* G 128, the variations 128, g(d) 128 */
#define GAP_WORDS       2048u           /* samples closer than this are read in one go */
#define READ_CHUNK      65536u

struct tx_region tx_rom[TX_REGIONS];
const uint16_t *tx_flt;
int16_t *tx_cache;
uint32_t tx_cache_words, tx_cache_used;
struct tx_sound tx_cur;
volatile int tx_ready;
volatile uint32_t tx_loads;
volatile uint8_t tx_state, tx_percent;
const char *volatile tx_error = "";
struct tx_entry tx_entries[TX_LIST_BANKS + TX_MAX_FILES];
volatile int tx_nentries, tx_entry = -1, tx_nsounds, tx_sound;
int tx_nprogs, tx_ncombis;
char tx_entry_name[17];
volatile uint32_t tx_listrev;
struct tx_banks *tx_banks;

static struct tx_banks *factory;        /* the factory banks as FACTORY.PCG has them */
static const uint8_t *gm_progs;         /* GM_PROGS records */
static uint16_t gm_map[10][128];        /* G, g(1)..g(9): record, 0xFFFF = none */
static const uint8_t *gm_kits;          /* TX_GM_KITS kits */
static uint16_t *by_addr[TX_REGIONS];   /* sample numbers in PCM order */
static uint32_t stamp_now;
static int have_rom = -1;               /* -1 not tried, 0 failed, 1 loaded */
static int list_bank = 0;               /* the bank the entry shows (0-13: A-E, G, g(d), H-N) */
static volatile int want_entry = -1, want_sound = -1, want_combi = -1;
static volatile uint32_t want_rev, done_rev;

int tx_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

static void zero(void *p, uint32_t n) { uint8_t *b = p; while (n--) *b++ = 0; }
static void copy(void *to, const void *from, uint32_t n) { uint8_t *t = to; const uint8_t *f = from; while (n--) *t++ = *f++; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static uint32_t al4(uint32_t n) { return (n + 3u) & ~3u; }
static void fail(const char *why) { tx_error = why; tx_state = TX_ERROR; }

int tx_region_of(int code) { return code == 0 ? 0 : code >= 6 && code <= 13 ? code - 5 : -1; }

static int read_all(int fd, void *to, uint32_t n)
{
    uint8_t *t = to;
    while (n) {
        int chunk = n > READ_CHUNK ? (int)READ_CHUNK : (int)n;
        int got = va_fs_read(fd, t, chunk);
        if (got <= 0) return -1;
        va_load_add((uint32_t)got);               /* the menu's "Loading... NN%" (when a total was given) */
        t += got;
        n -= (uint32_t)got;
    }
    return 0;
}

static void path_of(char *out, const char *dir, const char *name)
{
    int p = 0;
    while (*dir) out[p++] = *dir++;
    while (*name && p < TX_NAME + 30) out[p++] = *name++;
    out[p] = 0;
}

/* ---------- ROM files ---------- */

struct rom_head { uint8_t h[HEAD]; char file[16]; };
static struct rom_head heads[TX_REGIONS];

/* the table bytes of a ROM file: header to PCM */
static uint32_t table_bytes(const uint8_t *h) { return le32(h + 36) - HEAD; }

static int is_bin(const char *n, int len)
{
    return len > 4 && len < 16 && n[len - 4] == '.' && upper(n[len - 3]) == 'B' && upper(n[len - 2]) == 'I' &&
           upper(n[len - 1]) == 'N';
}

/* the headers of the ROM files (any name; the code in the header says which ROM it is) */
static void find_roms(void)
{
    void *d = va_fs_opendir(TX_ROM_DIR);
    if (!d) return;
    const uint8_t *e;
    while ((e = va_fs_readdir(d))) {
        int len = (int)VA_DE_NAMELEN(e);
        const char *name = VA_DE_NAME(e);
        if (!is_bin(name, len)) continue;
        char f[16], path[TX_NAME + 32];
        for (int k = 0; k < len; k++) f[k] = name[k];
        f[len] = 0;
        path_of(path, TX_ROM_DIR, f);
        uint8_t h[HEAD];
        int fd = va_fs_open(path);
        if (fd < 0) continue;
        int got = va_fs_read(fd, h, HEAD);
        va_fs_close(fd);
        if (got != HEAD || le32(h) != ROM_MAGIC) continue;
        int r = tx_region_of((int)le16(h + 4));
        if (r < 0 || heads[r].file[0]) continue;
        uint32_t ms = le32(h + 20), zn = le32(h + 24), sm = le32(h + 28), dr = le32(h + 32), pcm = le32(h + 36);
        if (ms != HEAD || zn < ms + le16(h + 6) * 20u || sm < zn + le16(h + 8) * 8u || dr < sm + le16(h + 10) * 28u
            || pcm < dr + le16(h + 12) * 2u || pcm > (8u << 20)) continue;
        if (r == 0 && (!le32(h + 40) || le32(h + 40) < dr || le32(h + 40) > pcm)) continue;
        copy(heads[r].h, h, HEAD);
        copy(heads[r].file, f, (uint32_t)len + 1u);
    }
    va_fs_closedir(d);
}

/* heap sort of a region's samples by their first word */
static void sort_by_addr(uint16_t *a, int n, const struct tx_sample *s)
{
    for (int start = n / 2 - 1, end = n; end > 1;) {
        int root;
        if (start >= 0) root = start--;
        else { end--; uint16_t t = a[0]; a[0] = a[end]; a[end] = t; root = 0; }
        for (;;) {
            int c = 2 * root + 1;
            if (c >= end) break;
            if (c + 1 < end && s[a[c + 1]].lo > s[a[c]].lo) c++;
            if (s[a[c]].lo <= s[a[root]].lo) break;
            uint16_t t = a[c]; a[c] = a[root]; a[root] = t;
            root = c;
        }
    }
}

static uint8_t *carve(uint8_t **at, uint32_t n) { uint8_t *p = *at; *at += al4(n); return p; }

/* the tables of region r (its file read up to the PCM) into place; 0 or a message */
static const char *read_tables(int r, uint8_t *buf, uint8_t **at)
{
    const uint8_t *h = heads[r].h;
    char path[TX_NAME + 32];
    path_of(path, TX_ROM_DIR, heads[r].file);
    int fd = va_fs_open(path);
    if (fd < 0) return "ROM read error";
    uint32_t n = table_bytes(h);
    int bad = va_fs_seek(fd, HEAD, VA_SEEK_SET) != (int)HEAD || read_all(fd, buf, n);
    va_fs_close(fd);
    if (bad) return "ROM read error";
    const uint8_t *f = buf - HEAD;                      /* file offsets */
    struct tx_region *g = &tx_rom[r];
    g->code = (uint8_t)le16(h + 4);
    g->nms = (uint16_t)le16(h + 6); g->nzones = (uint16_t)le16(h + 8);
    g->nsamples = (uint16_t)le16(h + 10); g->ndrums = (uint16_t)le16(h + 12);
    uint32_t words = le32(h + 16);
    g->pcm_at = le32(h + 36);
    struct tx_ms *ms = (struct tx_ms *)carve(at, g->nms * (uint32_t)sizeof *ms);
    struct tx_zone *zn = (struct tx_zone *)carve(at, g->nzones * (uint32_t)sizeof *zn);
    struct tx_sample *sm = (struct tx_sample *)carve(at, g->nsamples * (uint32_t)sizeof *sm);
    uint16_t *dr = (uint16_t *)carve(at, g->ndrums * 2u);
    g->loc = (uint32_t *)carve(at, g->nsamples * 4u);
    g->stamp = (uint32_t *)carve(at, g->nsamples * 4u);
    by_addr[r] = (uint16_t *)carve(at, g->nsamples * 2u);
    for (int i = 0; i < g->nms; i++) {
        const uint8_t *p = f + le32(h + 20) + i * 20;
        copy(ms[i].name, p, 16);
        ms[i].first = (uint16_t)le16(p + 16);
        ms[i].nzones = p[18];
        ms[i].flags = p[19];
        if ((uint32_t)ms[i].first + ms[i].nzones > g->nzones) return "Bad ROM: zones";
    }
    for (int i = 0; i < g->nzones; i++) {
        const uint8_t *p = f + le32(h + 24) + i * 8;
        zn[i].sample = (uint16_t)le16(p);
        zn[i].top = p[2]; zn[i].root = p[3]; zn[i].tune = (int8_t)p[4];
        zn[i].level = p[5]; zn[i].group = p[6]; zn[i].pad = 0;
        if (zn[i].sample != 0x7FFF && !(zn[i].sample & 0x8000) && zn[i].sample >= g->nsamples) return "Bad ROM: samples";
    }
    for (int i = 0; i < g->nsamples; i++) {
        const uint8_t *p = f + le32(h + 28) + i * 28;
        uint32_t a[6], lo = 0xFFFFFFFFu, hi = 0;
        for (int k = 0; k < 6; k++) {
            a[k] = le32(p + 4 * k);
            if (a[k] < lo) lo = a[k];
            if (a[k] > hi) hi = a[k];
        }
        hi += 2;                                        /* the interpolation reads one word past the end */
        if (hi > words || a[0] > a[3] || a[2] > a[3]) return "Bad ROM: addresses";
        sm[i].start = a[0] - lo; sm[i].ostart = a[1] - lo; sm[i].loop = a[2] - lo; sm[i].end = a[3] - lo;
        sm[i].rstart = a[4] - lo; sm[i].rend = a[5] - lo;
        sm[i].lo = lo; sm[i].words = hi - lo;
        sm[i].pitch = (int16_t)le16(p + 24);
        sm[i].flags = p[26]; sm[i].pad = 0;
        g->loc[i] = 0; g->stamp[i] = 0;
        by_addr[r][i] = (uint16_t)i;
    }
    for (int i = 0; i < g->ndrums; i++) {
        dr[i] = (uint16_t)le16(f + le32(h + 32) + i * 2);
        if (dr[i] >= g->nsamples) return "Bad ROM: drums";
    }
    sort_by_addr(by_addr[r], g->nsamples, sm);
    if (r == 0) {                                       /* the GM bank */
        const uint8_t *gm = f + le32(h + 40);
        uint8_t *p = carve(at, GM_PROGS * TX_PROG_SIZE + TX_GM_KITS * TX_KIT_SIZE);
        copy(p, gm, GM_PROGS * TX_PROG_SIZE);
        gm_progs = p;
        for (int b = 0; b < 10; b++)
            for (int k = 0; k < 128; k++) gm_map[b][k] = (uint16_t)le16(gm + GM_PROGS * TX_PROG_SIZE + (b * 128 + k) * 2);
        copy(p + GM_PROGS * TX_PROG_SIZE, gm + GM_PROGS * TX_PROG_SIZE + 10 * 128 * 2, TX_GM_KITS * TX_KIT_SIZE);
        gm_kits = p + GM_PROGS * TX_PROG_SIZE;
        uint32_t fa = le32(h + 60);                     /* the filter tables (trexrom.py filter_block) */
        if (!fa || fa + FLT_BYTES > g->pcm_at || le32(f + fa) != 0x31544C46u) return "Old INT.bin: rebuild it";
        uint16_t *t = (uint16_t *)carve(at, FLT_BYTES - 4u);
        for (uint32_t i = 0; i < (FLT_BYTES - 4u) / 2u; i++) t[i] = (uint16_t)le16(f + fa + 4 + 2 * i);
        tx_flt = t;
    }
    g->ms = ms; g->zone = zn; g->sample = sm; g->drum = dr;
    copy(g->file, heads[r].file, 16);
    copy(g->label, h + 44, 16);
    g->label[16] = 0;
    g->present = 1;
    return 0;
}

static uint32_t tables_ram(int r)
{
    const uint8_t *h = heads[r].h;
    uint32_t n = al4(le16(h + 6) * (uint32_t)sizeof(struct tx_ms)) + al4(le16(h + 8) * (uint32_t)sizeof(struct tx_zone))
               + al4(le16(h + 10) * (uint32_t)sizeof(struct tx_sample)) + al4(le16(h + 12) * 2u)
               + 3u * al4(le16(h + 10) * 4u);
    if (r == 0) n += GM_PROGS * TX_PROG_SIZE + TX_GM_KITS * TX_KIT_SIZE + al4(FLT_BYTES - 4u);
    return n;
}

/* the allocation: banks, factory copy, tables, then the cache */
static int load_rom(void)
{
    find_roms();
    if (!heads[0].file[0]) { fail("No ROM\\TRITON\\INT.bin"); return -1; }
    uint32_t fixed = 2u * al4(sizeof(struct tx_banks)) + 64u, biggest = 0;
    for (int r = 0; r < TX_REGIONS; r++)
        if (heads[r].file[0]) {
            fixed += tables_ram(r);
            if (table_bytes(heads[r].h) > biggest) biggest = table_bytes(heads[r].h);
        }
    uint8_t *mem = 0;
    uint32_t size = ARENA_MAX;
    for (; size >= ARENA_MIN; size -= 1u << 20)
        if (size > fixed + biggest + (8u << 20) && (mem = va_fw_malloc(size))) break;
    if (!mem) { fail("No memory"); return -1; }
    uint8_t *at = (uint8_t *)(((uintptr_t)mem + 31u) & ~(uintptr_t)31u), *end = mem + size;
    tx_banks = (struct tx_banks *)carve(&at, sizeof(struct tx_banks));
    factory = (struct tx_banks *)carve(&at, sizeof(struct tx_banks));
    /* the file tables pass through the cache's room (it is empty until the tables are in place) */
    uint8_t *scratch = end - al4(biggest) - 32u;
    uint32_t all = 0;
    for (int r = 0; r < TX_REGIONS; r++) if (heads[r].file[0]) all += table_bytes(heads[r].h);
    va_load_begin(all);
    for (int r = 0; r < TX_REGIONS; r++) {
        if (!heads[r].file[0]) continue;
        const char *e = read_tables(r, scratch, &at);
        if (e) {
            if (!r) { fail(e); return -1; }
            tx_error = e;                               /* a bad card: left out */
            tx_rom[r].present = 0;
        }
    }
    at = (uint8_t *)(((uintptr_t)at + 31u) & ~(uintptr_t)31u);
    tx_cache = (int16_t *)at;
    tx_cache_words = (uint32_t)(end - at) >> 1;
    tx_cache_used = 0;
    return 0;
}

/* ---------- sample cache ----------
 * The cache is filled from the bottom; tx_rom[r].loc[s] is a sample's place (+1). The samples of a new sound get the
 * current stamp; when they do not fit, the samples with the oldest stamps leave and the rest move down. All of this
 * runs while tx_ready is 0: the engine then plays nothing and the render cannot run in between (it interrupts the
 * CHLD task, not the other way round), and tx_ready is set again only when the sound's samples are in place. */

struct slot { uint8_t r; uint8_t pad; uint16_t s; };
static struct slot order[16384];        /* the loaded samples, in cache order */
static int norder;

/* n / d without a library call (shift and subtract) */
static uint32_t udiv(uint32_t n, uint32_t d)
{
    uint32_t q = 0, r = 0;
    if (!d) return 0;
    for (int i = 31; i >= 0; i--) {
        r = r << 1 | (n >> i & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}

static uint32_t live_words(void)
{
    uint32_t n = 0;
    for (int k = 0; k < norder; k++)
        if (tx_rom[order[k].r].loc[order[k].s]) n += tx_rom[order[k].r].sample[order[k].s].words;
    return n;
}

static uint32_t missing_words(void)
{
    uint32_t n = 0;
    for (int r = 0; r < TX_REGIONS; r++) {
        const struct tx_region *g = &tx_rom[r];
        if (!g->present) continue;
        for (int i = 0; i < g->nsamples; i++)
            if (g->stamp[i] == stamp_now && !g->loc[i]) n += g->sample[i].words;
    }
    return n;
}

/* drops the samples with the oldest stamp below stamp_now; 0 if none left to drop */
static int drop_oldest(void)
{
    uint32_t oldest = stamp_now;
    for (int k = 0; k < norder; k++) {                  /* the loaded ones: dropped samples stay listed until compact() */
        if (!tx_rom[order[k].r].loc[order[k].s]) continue;
        uint32_t t = tx_rom[order[k].r].stamp[order[k].s];
        if (t < oldest) oldest = t;
    }
    if (oldest == stamp_now) return 0;
    for (int k = 0; k < norder; k++)
        if (tx_rom[order[k].r].stamp[order[k].s] == oldest) tx_rom[order[k].r].loc[order[k].s] = 0;
    return 1;
}

/* moves the samples still loaded down, in order */
static void compact(void)
{
    uint32_t to = 0;
    int n = 0;
    for (int k = 0; k < norder; k++) {
        struct tx_region *g = &tx_rom[order[k].r];
        int s = order[k].s;
        if (!g->loc[s]) continue;
        uint32_t from = g->loc[s] - 1u, w = g->sample[s].words;
        if (from != to) {
            int16_t *d = tx_cache + to;
            const int16_t *f = tx_cache + from;
            for (uint32_t i = 0; i < w; i++) d[i] = f[i];
        }
        g->loc[s] = to + 1u;
        to += w;
        order[n++] = order[k];
    }
    norder = n;
    tx_cache_used = to;
}

static void push(int r, int s)
{
    if (norder < (int)(sizeof order / sizeof order[0])) { order[norder].r = (uint8_t)r; order[norder].s = (uint16_t)s; norder++; }
}

/* reads the marked samples that are not loaded; 0 or a message */
static const char *fill(void)
{
    uint32_t need = missing_words();
    if (!need) return 0;
    while (live_words() + need > tx_cache_words && drop_oldest()) {}
    compact();
    const char *err = 0;
    uint32_t done = 0;
    for (int r = 0; r < TX_REGIONS; r++) {
        struct tx_region *g = &tx_rom[r];
        if (!g->present) continue;
        int fd = -1;
        int k = 0;
        while (k < g->nsamples) {
            int s = by_addr[r][k];
            if (g->stamp[s] != stamp_now || g->loc[s]) { k++; continue; }
            /* a run of missing samples that follow each other in the file without overlapping */
            uint32_t lo = g->sample[s].lo, hi = lo + g->sample[s].words;
            int last = k;
            while (last + 1 < g->nsamples) {
                int t = by_addr[r][last + 1];
                const struct tx_sample *q = &g->sample[t];
                if (g->stamp[t] != stamp_now || g->loc[t] || q->lo < hi || q->lo > hi + GAP_WORDS) break;
                hi = q->lo + q->words;
                last++;
            }
            if (tx_cache_used + (hi - lo) > tx_cache_words) { err = "Cache full"; k = last + 1; continue; }
            if (fd < 0) {
                char path[TX_NAME + 32];
                path_of(path, TX_ROM_DIR, g->file);
                fd = va_fs_open(path);
                if (fd < 0) { err = "ROM read error"; break; }
            }
            int16_t *to = tx_cache + tx_cache_used;
            if (va_fs_seek(fd, (int)(g->pcm_at + lo * 2u), VA_SEEK_SET) < 0 || read_all(fd, to, (hi - lo) * 2u)) {
                err = "ROM read error";
                break;
            }
            for (int j = k; j <= last; j++) {
                int t = by_addr[r][j];
                if (g->stamp[t] != stamp_now || g->loc[t]) continue;
                g->loc[t] = tx_cache_used + (g->sample[t].lo - lo) + 1u;
                push(r, t);
            }
            tx_cache_used += hi - lo;
            done += hi - lo;
            tx_percent = (uint8_t)(done >= need ? 99u : udiv(done * 25u, (need >> 2) + 1u));
            va_load_set(tx_percent);                    /* the menu's "Loading... NN%" */
            k = last + 1;
        }
        if (fd >= 0) va_fs_close(fd);
        if (err && err[0] == 'R') break;
    }
    return err;
}

/* ---------- PCG files ----------
 * Korg's PCG: a 16-byte header ("KORG", ...), then chunks [4CC][u32 BE length][body]. PCG1, PRG1, CMB1, DKT1 and ARP1
 * hold others; the banks are PBK1 (programs, 540-byte records), CBK1 (combinations, 448), DBK1 (drum kits, 4112),
 * ABK1 (arpeggio patterns, 320), each [count][record size][bank id] (u32 BE) and the records. Bank ids: 0-4 A-E,
 * 0x20000-0x20006 the EXB banks (H-N); drum kits 0 = kits 0-15, 0x20000 + k = 16 + 16k; patterns 0 = U000-U199,
 * 0x20000 + k = U200 + 16k (k < 7), 0x20007 = U312. MOSS banks (MBK1) and anything else are skipped. */

static int bank_index(uint32_t id) { return id <= 4 ? (int)id : id >= 0x20000u && id <= 0x20006u ? (int)(id - 0x20000u) + 5 : -1; }

static int tag_is(const uint8_t *t, const char *s) { return t[0] == s[0] && t[1] == s[1] && t[2] == s[2] && t[3] == s[3]; }

static int skip(int fd, uint32_t n) { return va_fs_seek(fd, (int)n, VA_SEEK_CUR) < 0; }

const char *tx_read_pcg(const char *path, struct tx_banks *b, uint32_t *progs, uint32_t *combis)
{
    int fd = va_fs_open(path);
    if (fd < 0) return "Cannot open PCG";
    uint8_t h[20];
    const char *err = 0;
    int found = 0;
    if (va_fs_read(fd, h, 16) != 16 || !tag_is(h, "KORG")) { va_fs_close(fd); return "Not a PCG file"; }
    for (;;) {
        int got = va_fs_read(fd, h, 8);
        if (got <= 0) break;
        if (got != 8) { err = "PCG cut short"; break; }
        uint32_t len = be32(h + 4);
        if (tag_is(h, "PCG1") || tag_is(h, "PRG1") || tag_is(h, "CMB1") || tag_is(h, "DKT1") || tag_is(h, "ARP1")) continue;
        int pbk = tag_is(h, "PBK1"), cbk = tag_is(h, "CBK1"), dbk = tag_is(h, "DBK1"), abk = tag_is(h, "ABK1");
        if (!(pbk || cbk || dbk || abk) || len < 12) { if (skip(fd, len)) { err = "PCG cut short"; break; } continue; }
        uint8_t q[12];
        if (va_fs_read(fd, q, 12) != 12) { err = "PCG cut short"; break; }
        uint32_t count = be32(q), size = be32(q + 4), id = be32(q + 8), body = len - 12, used = 0;
        uint8_t *to = 0;
        uint32_t max = 0;
        if (pbk && size == TX_PROG_SIZE && bank_index(id) >= 0) {
            to = b->prog[bank_index(id)][0]; max = 128;
            if (progs) *progs |= 1u << bank_index(id);
        } else if (cbk && size == TX_COMBI_SIZE && bank_index(id) >= 0) {
            to = b->combi[bank_index(id)][0]; max = 128;
            if (combis) *combis |= 1u << bank_index(id);
        } else if (dbk && size == TX_KIT_SIZE && (id == 0 || (id >= 0x20000u && id <= 0x20007u))) {
            uint32_t first = id ? 16u + 16u * (id - 0x20000u) : 0u;
            to = b->kit[first]; max = TX_KITS - first;
        } else if (abk && size == TX_PAT_SIZE && (id == 0 || (id >= 0x20000u && id <= 0x20007u))) {
            uint32_t first = !id ? 0u : id == 0x20007u ? 312u : 200u + 16u * (id - 0x20000u);
            to = b->pattern[first]; max = TX_PATTERNS - first;
        }
        if (to) {
            if (count > max) count = max;
            uint32_t n = 0;
            for (uint32_t k = 0; k < count && n + size <= body; k++) n += size;
            if (read_all(fd, to, n)) { err = "PCG cut short"; break; }
            used = n;
            found++;
        }
        if (body > used && skip(fd, body - used)) { err = "PCG cut short"; break; }
    }
    va_fs_close(fd);
    if (!err && !found) err = "No TRITON banks";
    return err;
}

/* ---------- the list ---------- */

static const char *const bank_names[TX_LIST_BANKS] = {
    "BankA", "BankB", "BankC", "BankD", "BankG (GM)", "Bankg(d)",
    "BankH", "BankI", "BankJ", "BankK", "BankL", "BankM", "BankN",
};
/* factory entry -> list bank: no entry for bank E (a user PCG holding bank E still shows it) */
static const uint8_t entry_bank[TX_LIST_BANKS] = { 0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
static const char bank_letter[14] = { 'A', 'B', 'C', 'D', 'E', 'G', 'd', 'H', 'I', 'J', 'K', 'L', 'M', 'N' };
/* list bank -> bank of tx_banks (0-11), -1 G, -2 g(d) */
static int list_to_bank(int l) { return l < 5 ? l : l == 5 ? -1 : l == 6 ? -2 : l - 2; }
static int bank_to_list(int b) { return b < 5 ? b : b + 2; }

static int is_pcg(const char *n, int len)
{
    return len > 4 && n[len - 4] == '.' && upper(n[len - 3]) == 'P' && upper(n[len - 2]) == 'C' && upper(n[len - 1]) == 'G';
}

static int before(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) a++, b++;
    return upper(*a) < upper(*b);
}

static void list_entries(void)
{
    int n = 0;
    for (; n < TX_LIST_BANKS; n++) { int k = 0; for (const char *s = bank_names[n]; *s; s++) tx_entries[n].file[k++] = *s; tx_entries[n].file[k] = 0; }
    void *d = va_fs_opendir(TX_PCG_DIR);
    if (d) {
        const uint8_t *e;
        while ((e = va_fs_readdir(d)) && n < TX_LIST_BANKS + TX_MAX_FILES) {
            int len = (int)VA_DE_NAMELEN(e);
            const char *name = VA_DE_NAME(e);
            if (len >= TX_NAME || !is_pcg(name, len)) continue;
            int f = 1;                                  /* FACTORY.PCG is the factory banks, already listed */
            const char *fac = TX_FACTORY;
            if (len == tx_len(fac)) { f = 0; for (int k = 0; k < len; k++) if (upper(name[k]) != fac[k]) f = 1; }
            if (!f) continue;
            for (int k = 0; k < len; k++) tx_entries[n].file[k] = name[k];
            tx_entries[n].file[len] = 0;
            n++;
        }
        va_fs_closedir(d);
    }
    for (int i = TX_LIST_BANKS + 1; i < n; i++)
        for (int j = i; j > TX_LIST_BANKS && before(tx_entries[j].file, tx_entries[j - 1].file); j--)
            for (int k = 0; k < TX_NAME; k++) { char t = tx_entries[j].file[k]; tx_entries[j].file[k] = tx_entries[j - 1].file[k]; tx_entries[j - 1].file[k] = t; }
    tx_nentries = n;
    tx_listrev++;
}

static int load_factory(void)
{
    char path[TX_NAME + 32];
    path_of(path, TX_PCG_DIR, TX_FACTORY);
    zero(factory, sizeof *factory);
    int fd = va_fs_open(path);                          /* its size: the menu's percentage */
    if (fd >= 0) { int n = va_fs_seek(fd, 0, VA_SEEK_END); va_fs_close(fd); va_load_begin(n > 0 ? (uint32_t)n : 0u); }
    const char *e = tx_read_pcg(path, factory, 0, 0);
    if (e) { tx_error = e[0] == 'C' ? "No PCG\\TRITON\\FACTORY.PCG" : e; }
    copy(tx_banks, factory, sizeof *factory);
    return 0;
}

/* an entry: a factory bank (the factory data comes back), or a file loaded over the factory data */
static int load_entry(int i)
{
    copy(tx_banks, factory, sizeof *factory);
    if (i < TX_LIST_BANKS) list_bank = entry_bank[i];
    else {
        char path[TX_NAME + 32];
        path_of(path, TX_PCG_DIR, tx_entries[i].file);
        uint32_t progs = 0, combis = 0;
        const char *e = tx_read_pcg(path, tx_banks, &progs, &combis);
        if (e) { copy(tx_banks, factory, sizeof *factory); fail(e); return -1; }
        uint32_t m = progs ? progs : combis;
        int b = 0;
        while (b < TX_BANKS - 1 && !(m >> b & 1)) b++;
        list_bank = bank_to_list(b);
    }
    int lb = list_to_bank(list_bank);
    tx_nprogs = 128;
    tx_ncombis = lb >= 0 ? 128 : 0;
    tx_nsounds = tx_nprogs + tx_ncombis;
    tx_entry = i;
    int k = 0;
    const char *f = tx_entries[i].file;
    int stop = i < TX_LIST_BANKS ? tx_len(f) : tx_len(f) - 4;
    for (; k < stop && k < 16; k++) tx_entry_name[k] = f[k];
    if (i >= TX_LIST_BANKS && k < 14) { tx_entry_name[k++] = ' '; tx_entry_name[k++] = bank_letter[list_bank]; }
    tx_entry_name[k] = 0;
    tx_listrev++;
    return 0;
}

/* ---------- programs and combinations ---------- */

static const uint8_t *gm_program(int var, int p)
{
    uint16_t r = gm_map[var][p & 127];
    if (r == 0xFFFF) r = gm_map[0][p & 127];
    return r == 0xFFFF ? 0 : gm_progs + r * TX_PROG_SIZE;
}

/* list bank lb, program p */
static const uint8_t *program(int lb, int p)
{
    int b = list_to_bank(lb);
    if (b >= 0) return tx_banks->prog[b][p & 127];
    if (b == -1) return gm_program(0, p);
    return gm_progs + (256 + (p & 127)) * TX_PROG_SIZE;
}

/* a combination's timbre bank (TABLE 3): 0-4 A-E, 5 F (MOSS), 6 G, 7-15 g(1)-g(9), 16 g(d), 0x11-0x17 EXB A-G */
static const uint8_t *timbre_program(int bank, int p)
{
    if (bank <= 4) return tx_banks->prog[bank][p & 127];
    if (bank == 5) return 0;
    if (bank >= 6 && bank <= 15) return gm_program(bank - 6, p);
    if (bank == 16) return gm_progs + (256 + (p & 127)) * TX_PROG_SIZE;
    if (bank >= 0x11 && bank <= 0x17) return tx_banks->prog[bank - 0x11 + 5][p & 127];
    return 0;
}

static void name_of(const uint8_t *d, char *out)
{
    for (int i = 0; i < 16; i++) out[i] = d[i] >= 0x20 && d[i] < 0x7F ? (char)d[i] : ' ';
    int n = 16;
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = 0;
}

void tx_sound_name(int s, char *out)
{
    if (s < 0 || s >= tx_nsounds) { out[0] = 0; return; }
    int combi = s >= tx_nprogs, n = combi ? s - tx_nprogs : s;
    out[0] = combi ? 'C' : 'P';             /* no number on the LCD: the PC program shows bank:program */
    out[1] = ':';
    const uint8_t *d = combi ? tx_banks->combi[list_to_bank(list_bank)][n] : program(list_bank, n);
    if (!d) { out[2] = 0; return; }
    name_of(d, out + 2);
}

/* kit number of a drum program's OSC1 (TABLE 1 **1-9) -> its record */
static const uint8_t *kit_record(const uint8_t *prog)
{
    const uint8_t *o = prog + PR_OSC1;
    int n = (o[O_HI_MS] & 0x3F) << 8 | o[O_HI_MS + 1];
    if (n < 0x40) return tx_banks->kit[n];
    if (n <= 0x48) return gm_kits + (n - 0x40) * TX_KIT_SIZE;
    if (n <= 0x98) return tx_banks->kit[n - 0x49 + 64];
    return 0;
}

/* the ROM file a region is read from (trexrom.py), by region index */
static const char *const region_file[TX_REGIONS] = { "INT", "VINT", "ORCHS", "ORCHB", "PIANO", "SYNTH", "BEST", "NEW2", "NEW1" };
const char *volatile tx_missing;        /* the sound wants this ROM file, which is not on the card; 0 = none */

static int absent(int r)
{
    if (r < 0) return 1;
    if (tx_rom[r].present) return 0;
    tx_missing = region_file[r];
    return 1;
}

/* marks the samples a multisample needs */
static void mark_ms(int bank, int msb, int lsb)
{
    int r = tx_region_of(bank), m = (msb & 0x3F) << 8 | lsb;
    if (absent(r) || m >= tx_rom[r].nms) return;
    const struct tx_region *g = &tx_rom[r];
    const struct tx_ms *ms = &g->ms[m];
    for (int z = 0; z < ms->nzones; z++) {
        uint16_t s = g->zone[ms->first + z].sample;
        if (s == 0x7FFF) continue;
        if (s & 0x8000) { if ((s & 0x7FFF) < tx_rom[0].nsamples) tx_rom[0].stamp[s & 0x7FFF] = stamp_now; }
        else g->stamp[s] = stamp_now;
    }
}

static void mark_drum(const uint8_t *k)
{
    int r = tx_region_of(k[DS_BANK]), n = (k[DS_MSB] & 0x3F) << 8 | k[DS_LSB];
    if (absent(r) || n >= tx_rom[r].ndrums) return;
    tx_rom[r].stamp[tx_rom[r].drum[n]] = stamp_now;
}

static void mark_timbre(const struct tx_timbre *t)
{
    const uint8_t *p = t->prog;
    int mode = p[PR_MODE] & 3;
    if (mode == 2) {
        if (t->kit < 0) return;
        const uint8_t *k = tx_cur.kits[(int)t->kit] + 16;
        for (int key = 0; key < 128; key++, k += DK_KEY) { mark_drum(k + DK_HI); mark_drum(k + DK_LO); }
        return;
    }
    for (int osc = 0; osc < (mode == 1 ? 2 : 1); osc++) {
        if ((t->osc_select == 1 && osc == 1) || (t->osc_select == 2 && osc == 0 && mode == 1)) continue;
        const uint8_t *o = p + (osc ? PR_OSC2 : PR_OSC1);
        mark_ms(o[O_HI_BANK], o[O_HI_MS], o[O_HI_MS + 1]);
        mark_ms(o[O_LO_BANK], o[O_LO_MS], o[O_LO_MS + 1]);
    }
}

static void timbre_init(struct tx_timbre *t, const uint8_t *prog)
{
    copy(t->prog, prog, TX_PROG_SIZE);
    t->kit = -1;
    t->channel = 16;
    t->volume = 127;
    t->pan = 255;
    t->key_top = 127; t->key_bottom = 0; t->vel_top = 127; t->vel_bottom = 1;
    t->transpose = 0; t->bend = 127; t->detune = 0; t->delay = 0;
    t->osc_select = 0; t->force_mode = 0; t->arp = 1;
    t->send1 = t->send2 = t->porta = 255;
    int bus = prog[PR_BUS] & 0x7F;
    t->ifx = bus >= 1 && bus <= 5 ? (uint8_t)bus : 0;
}

/* the drum kit of a drum timbre into tx_cur.kits */
static void timbre_kit(struct tx_timbre *t)
{
    if ((t->prog[PR_MODE] & 3) != 2) return;
    const uint8_t *k = kit_record(t->prog);
    if (!k) return;
    for (int i = 0; i < tx_cur.nkits; i++) {
        int same = 1;
        for (int j = 0; j < 16 && same; j++) same = tx_cur.kits[i][j] == k[j];
        if (same) { t->kit = (int8_t)i; return; }      /* by name: the same kit twice */
    }
    if (tx_cur.nkits >= TX_TIMBRES) return;
    copy(tx_cur.kits[tx_cur.nkits], k, TX_KIT_SIZE);
    t->kit = (int8_t)tx_cur.nkits++;
}

static void arp_from(struct tx_arp *a, const uint8_t *set, int on)
{
    copy(a->set, set, 10);
    a->number = (uint16_t)(set[AR_PATTERN] | (set[AR_OCT_RES] & 0x20) << 3);
    a->on = (uint8_t)on;
    zero(a->pattern, TX_PAT_SIZE);
    if (a->number >= 5 && a->number - 5 < TX_PATTERNS) copy(a->pattern, tx_banks->pattern[a->number - 5], TX_PAT_SIZE);
}

/* ---------- effects: TRITON types onto the VariOS reverb, chorus and multi-effect ----------
 * per type 0-102 (MIDIFX.TXT): VariOS reverb (1-10), chorus (1-8), multi-effect (0-45, NO none), wet level */
#define NO 0xFF
static const uint8_t fx_map[103][4] = {
    { 0, 0, NO, 0 },                                                    /* 0 no effect */
    { 0, 0, 6, 127 }, { 0, 0, 9, 127 }, { 0, 0, 9, 127 }, { 0, 0, 9, 127 }, { 0, 0, 9, 127 },  /* amp sim, comp, limiters, gate */
    { 0, 0, 7, 127 }, { 0, 0, 1, 127 }, { 0, 0, 2, 127 }, { 0, 0, 7, 127 }, { 0, 0, 3, 127 },  /* OD wah, P4EQ, G7EQ, wah, random filter */
    { 0, 0, 1, 127 }, { 0, 0, NO, 0 }, { 0, 0, 7, 127 }, { 0, 0, 40, 127 }, { 0, 0, 38, 127 }, /* exciter, sub osc, talk mod, decimator, analog rec */
    { 0, 2, NO, 80 }, { 0, 4, NO, 80 }, { 0, 0, 12, 64 }, { 0, 3, NO, 90 },                    /* 16 chorus, harm cho, mtap cho/dly, ensemble */
    { 0, 6, NO, 72 }, { 0, 6, NO, 72 }, { 0, 6, NO, 72 },                                      /* 20 flangers */
    { 0, 0, 23, 80 }, { 0, 0, 24, 80 }, { 0, 0, 24, 80 }, { 0, 0, 23, 80 },                    /* 23 phasers, biphase */
    { 0, 0, 26, 64 }, { 0, 0, 26, 127 }, { 0, 0, NO, 0 }, { 0, 0, 12, 64 }, { 0, 0, NO, 0 },   /* 27 vibrato, fade, resonator, doppler, scratch */
    { 0, 0, 26, 127 }, { 0, 0, 26, 127 }, { 0, 0, 26, 127 }, { 0, 0, 23, 80 }, { 0, 0, 43, 127 }, /* 32 tremolo, env trem, auto pan, pha+trm, ring */
    { 0, 1, NO, 64 }, { 0, 0, 27, 64 }, { 0, 0, 27, 64 }, { 0, 0, 25, 127 },                   /* 37 detune, pitch shift, ps mod, rotary */
    { 9, 0, NO, 52 }, { 0, 0, 13, 40 },                                                        /* 41 early ref, auto reverse */
    { 0, 7, 12, 40 }, { 0, 7, 11, 40 }, { 0, 7, 12, 40 }, { 0, 5, 11, 40 }, { 0, 7, 11, 40 },  /* 43 LCR, st/cross, multitap, mod, dynamic delay */
    { 0, 7, 11, 40 }, { 0, 7, 12, 40 }, { 0, 7, 11, 40 }, { 0, 7, 12, 40 },                    /* 48 auto pan, LCR BPM, st BPM, sequence delay */
    { 5, 0, NO, 52 }, { 6, 0, NO, 52 }, { 8, 0, NO, 52 }, { 8, 0, NO, 44 },                    /* 52 hall, smooth hall, wet, dry plate */
    { 1, 0, NO, 44 }, { 2, 0, NO, 44 },                                                        /* 56 room, bright room */
    { 0, 0, 1, 127 }, { 0, 0, 7, 127 }, { 0, 0, 31, 100 }, { 0, 0, 24, 100 }, { 0, 0, 12, 64 },/* 58 P4EQ combos */
    { 0, 0, 7, 127 }, { 0, 0, 6, 127 }, { 0, 0, 5, 127 }, { 0, 0, 9, 127 }, { 0, 0, 31, 100 }, /* 63 comp combos */
    { 0, 0, 24, 100 }, { 0, 0, 12, 64 },
    { 0, 0, 9, 127 }, { 0, 0, 31, 100 }, { 0, 0, 24, 100 }, { 0, 0, 12, 64 },                  /* 70 limiter combos */
    { 0, 0, 1, 127 }, { 0, 0, 1, 127 }, { 0, 0, 31, 100 }, { 0, 0, 24, 100 }, { 0, 0, 32, 64 },/* 74 exciter combos */
    { 0, 0, 6, 127 }, { 0, 0, 28, 100 }, { 0, 0, 5, 127 }, { 0, 0, 29, 64 },                   /* 79 OD/HG combos */
    { 0, 0, 7, 127 }, { 0, 0, 40, 127 }, { 0, 0, 40, 127 }, { 0, 0, 6, 127 },                  /* 83 wah-amp, decimators, amp-trem */
    { 0, 0, 30, 64 }, { 0, 0, 24, 100 }, { 9, 0, NO, 52 },                                     /* 87 cho/flg-dly, pha-cho, reverb-gate */
    { 0, 0, 1, 127 }, { 0, 0, 9, 127 }, { 0, 0, 7, 127 }, { 0, 0, NO, 0 }, { 0, 0, 12, 64 },   /* 90 piano body, mb limiter, OD wah, vocoder, mtap */
    { 0, 0, 27, 64 }, { 0, 0, 25, 127 }, { 9, 0, NO, 52 },                                     /* 95 pitch shift, rotary OD, early ref */
    { 0, 7, 12, 40 }, { 0, 7, 11, 40 }, { 0, 7, 12, 40 }, { 0, 7, 11, 40 }, { 0, 7, 11, 40 },  /* 98 long delays, hold delay */
};

static int fx_type(int t) { return t >= 0 && t < 103 ? t : 0; }

/* the sound's effects (program or combination record, same layout up to 192) and what its notes send */
static void effects(const uint8_t *d, int bus_ifx)
{
    struct tx_sound *c = &tx_cur;
    c->rv_type = c->ch_type = 0;
    c->mfx_type = NO;
    c->send_rv = c->send_ch = 0;
    c->rv_wet = c->ch_wet = c->mfx_wet = 0;
    for (int k = 0; k < 2; k++) {                       /* MFX1 / MFX2: sends 1 / 2 */
        int t = fx_type(d[k ? PR_MFX2_TYPE : PR_MFX1_TYPE]);
        if (!(d[k ? PR_MFX2_ON : PR_MFX1_ON] & 0x40) || !t) continue;
        const uint8_t *m = fx_map[t];
        int ret = d[k ? PR_MFX2_RET : PR_MFX1_RET];
        if (m[0] && !c->rv_type) { c->rv_type = m[0]; c->send_rv = (uint8_t)(k + 1); c->rv_wet = (uint8_t)ret; }
        else if (m[1] && !c->ch_type) { c->ch_type = m[1]; c->send_ch = (uint8_t)(k + 1); c->ch_wet = (uint8_t)ret; }
        else if (m[0] && !c->ch_type) { c->ch_type = 2; c->send_ch = (uint8_t)(k + 1); c->ch_wet = (uint8_t)(ret >> 1); }
    }
    if (bus_ifx >= 1 && bus_ifx <= 5) {                 /* the insert effect the sound plays through */
        const uint8_t *x = d + PR_IFX + (bus_ifx - 1) * IFX_SIZE;
        int t = fx_type(x[16]);
        if ((x[17] & 0x40) && t && fx_map[t][2] != NO) { c->mfx_type = fx_map[t][2]; c->mfx_wet = fx_map[t][3]; }
    }
}

static void select_sound(int s)
{
    tx_ready = 0;                       /* the engine drops its voices and keeps away from tx_cur */
    struct tx_sound *c = &tx_cur;
    c->nkits = 0;
    int combi = s >= tx_nprogs;
    if (!combi) {
        const uint8_t *p = program(list_bank, s);
        c->combi = 0;
        c->ntimbres = p ? 1 : 0;
        if (p) {
            timbre_init(&c->t[0], p);
            timbre_kit(&c->t[0]);
            c->tempo = p[PR_ARP_TEMPO];
            arp_from(&c->arp[0], p + PR_ARP, p[PR_ARP_SW] & 1);
            c->arp[1].on = 0;
            effects(p, c->t[0].ifx);
            name_of(p, c->name);
        }
    } else {
        const uint8_t *d = tx_banks->combi[list_to_bank(list_bank)][s - tx_nprogs];
        int n = 0, ifx = 0;
        c->combi = 1;
        for (int i = 0; i < TX_TIMBRES; i++) {
            const uint8_t *t = d + CB_TIMBRE + i * T_SIZE;
            if (t[T_CHANNEL] >> 5) continue;            /* off, or external only */
            const uint8_t *p = timbre_program(t[T_BANK], t[T_PROG]);
            if (!p) continue;
            struct tx_timbre *m = &c->t[n++];
            timbre_init(m, p);
            m->channel = t[T_CHANNEL] & 0x1F;
            m->volume = t[T_VOLUME];
            m->pan = t[T_PAN];
            m->key_top = t[T_KEY_TOP]; m->key_bottom = t[T_KEY_BOTTOM];
            m->vel_top = t[T_VEL_TOP]; m->vel_bottom = t[T_VEL_BOTTOM];
            m->transpose = (int8_t)t[T_TRANSPOSE];
            m->bend = t[T_BEND] == 0xE7 ? 127 : (int8_t)t[T_BEND];
            m->detune = (int16_t)(t[T_DETUNE] << 8 | t[T_DETUNE + 1]);
            m->delay = t[T_DELAY];
            m->send1 = t[T_SEND1]; m->send2 = t[T_SEND2];
            m->porta = t[T_PORTA];
            m->force_mode = t[T_MODE] & 3;
            m->osc_select = (t[T_MODE] >> 2) & 3;
            m->arp = (t[T_MODE] >> 4) & 3;
            int bus = t[T_BUS];                         /* 0 DKit, 1 L/R, 2-6 IFX1-5 */
            m->ifx = bus >= 2 && bus <= 6 ? (uint8_t)(bus - 1) : 0;
            if (!ifx && m->ifx) ifx = m->ifx;
            timbre_kit(m);
        }
        c->ntimbres = (uint8_t)n;
        c->tempo = d[CB_ARP_TEMPO];
        arp_from(&c->arp[0], d + CB_ARP_A, (d[CB_ARP_SW] & 1) && (d[CB_ARP_SW] & 2));
        arp_from(&c->arp[1], d + CB_ARP_B, (d[CB_ARP_SW] & 1) && (d[CB_ARP_SW] & 4));
        effects(d, ifx);
        name_of(d, c->name);
    }
    if (c->tempo < 40 || c->tempo > 240) c->tempo = 120;
    /* the samples */
    stamp_now++;
    tx_missing = 0;
    for (int i = 0; i < c->ntimbres; i++) mark_timbre(&c->t[i]);
    tx_percent = 0;
    va_load_reset();                    /* the samples count by themselves (va_load_set) */
    const char *e = fill();
    tx_percent = 100;
    tx_sound = s;
    tx_loads++;
    tx_ready = 1;
    if (e) { tx_error = e; tx_state = TX_ERROR; }
    else tx_state = TX_OK;
}

/* ---------- requests ---------- */

void tx_request_sound(int s) { want_combi = -1; want_sound = s; want_rev++; }
void tx_request_entry(int e) { want_entry = e; want_combi = -1; want_sound = 0; want_rev++; }
void tx_request_program(int e, int combi, int n) { if (e >= 0) want_entry = e; want_combi = combi; want_sound = n; want_rev++; }

void tx_service(void)
{
    if (have_rom < 0) {
        list_entries();
        have_rom = !load_rom();
        if (have_rom) { load_factory(); tx_state = TX_IDLE; }
    }
    if (have_rom <= 0 || want_rev == done_rev) return;
    uint32_t rev = want_rev;
    int e = want_entry, s = want_sound, combi = want_combi;
    if (e >= tx_nentries) e = tx_nentries - 1;
    if (e < 0) e = tx_entry >= 0 ? tx_entry : 0;
    if (e != tx_entry) {
        tx_state = TX_LOADING;
        if (load_entry(e)) { done_rev = rev; return; }
    }
    if (combi > 0) s = tx_ncombis ? tx_nprogs + (s < tx_ncombis ? s : tx_ncombis - 1) : 0;
    else if (combi == 0 && s >= tx_nprogs) s = tx_nprogs - 1;
    if (s < 0) s = 0;
    if (s >= tx_nsounds) s = tx_nsounds - 1;
    tx_state = TX_LOADING;
    select_sound(s);
    done_rev = rev;
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int tx_busy(void) { return want_rev != done_rev || tx_state == TX_LOADING; }
