/* Mod-WS loader: the wave ROM, the twelve banks of the Wavestation, the SysEx files of B:\SYX\WS\ and the sound that
 * plays. Integer code only (CHLD task through va_service, and the PC tests): no float, no libc, no division by a
 * non-constant, no multi-byte reads through casted pointers into unaligned data.
 *
 * SysEx (Korg, Wavestation = model 0x28; wslib.py has the format): F0 42 3n 28 ff ... F7 with the data as two
 * nibbles a byte (low first). ff = 40 one patch, 49 one performance, 4C 35 patches, 4D 50 performances, 54 wave
 * sequences, 50 all data. A bank dump names its bank: the file loads into those banks, as it would into the unit.
 *
 * The list of entries: RAM1 ... ROM11 (the factory banks of FACTORY.syx), CARD1 ... CARD6 (the plugin's cards, those
 * whose CARDn.bin is there), then the files of B:\SYX\WS\. Choosing a factory bank brings the factory data back (a file before may have replaced some banks); choosing a file loads the
 * factory data, then the file over it. An entry's sounds are the patches of its first bank, then its performances
 * (a patch alone plays as a performance of one part, full range): the order of every synth (README). */
#include "ui.h"
#include "modws.h"
#include "fs.h"

#define ROM_MAGIC       0x31525357u     /* "WSR1" */
#define CARD_MAGIC      0x31435357u     /* "WSC1" */
#define FILE_MAX        (1024u * 1024u) /* a SysEx file (FACTORY.syx is 720 KB) */

struct ws_rom ws_rom;
struct ws_bank *ws_banks;
struct ws_sound ws_cur;
volatile int ws_ready;
volatile uint32_t ws_loads;
volatile uint8_t ws_state;
const char *volatile ws_error = "";
struct ws_entry ws_entries[WS_FACTORY_BANKS + WS_CARDS + WS_MAX_FILES];
volatile int ws_nentries, ws_entry = -1, ws_nsounds, ws_sound;
int ws_nperfs, ws_npatches;
char ws_entry_name[17];
volatile uint32_t ws_listrev;

const char *const ws_bank_names[WS_BANKS] = {
    "RAM1", "RAM2", "RAM3", "ROM4", "ROM5", "ROM6", "ROM7", "ROM8", "ROM9", "ROM10", "ROM11", "CARD",
    "CARD1", "CARD2", "CARD3", "CARD4", "CARD5", "CARD6",
};
/* bank numbers: on the wire (a dump's bank byte) and inside the records (2 bits + 2 expansion bits); a SysEx file
 * reaches banks 0-11 only */
static const uint8_t wire2bank[16] = { 0, 1, 10, 11, 2, 3, 4, 5, 6, 7, 8, 9, 0xFF, 0xFF, 0xFF, 0xFF };
static const uint8_t exp2bank[16] = { 0, 1, 10, 11, 3, 4, 2, 5, 6, 7, 8, 9, 0xFF, 0xFF, 0xFF, 0xFF };

static struct ws_bank *factory;         /* [WS_BANKS] as FACTORY.syx left them */
static uint32_t factory_has;            /* bit per bank */
static uint32_t entry_has;              /* the banks the chosen entry's file wrote */
static int entry_bank;                  /* the bank whose sounds the entry lists */
static uint8_t listed_bank[WS_FACTORY_BANKS + WS_CARDS];       /* the bank of each bank entry */
static int nlisted;                     /* bank entries: RAM1 ... ROM11 and the cards there */
static uint8_t *file_buf;
static int have_rom = -1;
static volatile int want_entry = -1, want_sound = -1, want_multi = -1;
static volatile uint32_t want_rev, done_rev;

int ws_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

static void zero(void *p, uint32_t n) { uint8_t *b = p; while (n--) *b++ = 0; }
static void copy(void *to, const void *from, uint32_t n) { uint8_t *t = to; const uint8_t *f = from; while (n--) *t++ = *f++; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static void fail(const char *why) { ws_error = why; ws_state = WS_ERROR; }

/* ---------- wave ROM ---------- */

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

/* the header of WS.bin or a CARDn.bin (wsrom.py): the tables in order from byte 64, the PCM after them */
struct head { uint32_t nw, nz, ns, words, z_at, s_at, p_at, x_at; };

static int read_head(int fd, uint32_t magic, struct head *h, uint8_t *raw)
{
    if (va_fs_read(fd, raw, 64) != 64 || le32(raw) != magic) return -1;
    h->nw = le16(raw + 4); h->nz = le16(raw + 6); h->ns = le16(raw + 8); h->words = le32(raw + 16);
    h->z_at = le32(raw + 24); h->s_at = le32(raw + 28); h->p_at = le32(raw + 32); h->x_at = le32(raw + 36);
    if (!h->nw || le32(raw + 20) != 64u || h->z_at != 64u + h->nw * 16u || h->s_at != h->z_at + h->nz * 8u
        || h->p_at < h->s_at + h->ns * 16u || (h->p_at & 15u) || h->p_at > 4u * 1024u * 1024u
        || h->words > 32u * 1024u * 1024u) return -1;
    return 0;
}

/* a loaded file's tables into set; every reference must stay inside the tables: the engine does not check again */
static const char *take_set(struct ws_set *set, const uint8_t *mem, const struct head *h)
{
    const struct ws_wave *w = (const struct ws_wave *)(mem + 64);
    const struct ws_zone *z = (const struct ws_zone *)(mem + h->z_at);
    const struct ws_sample *s = (const struct ws_sample *)(mem + h->s_at);
    for (uint32_t i = 0; i < h->nw; i++)
        if (!w[i].nzones || (uint32_t)w[i].first + w[i].nzones > h->nz) return "Bad ROM: zones";
    for (uint32_t i = 0; i < h->nz; i++)
        if (z[i].sample >= h->ns) return "Bad ROM: samples";
    for (uint32_t i = 0; i < h->ns; i++)
        if (s[i].start > s[i].end || s[i].loop > s[i].end || s[i].end >= h->words) return "Bad ROM: addresses";
    set->wave = w;
    set->zone = z;
    set->sample = s;
    set->pcm = (const int16_t *)(mem + h->p_at);
    set->nwaves = (int)h->nw;
    return 0;
}

#define BANK_BYTES (WS_NPERF * WS_PERF_SIZE + WS_NPATCH * WS_PATCH_SIZE + WS_SEQ_SIZE)
static const uint8_t *card_bank[WS_CARDS];      /* a card file's bank, in its file's memory */

static void card_path(char *p, int c)
{
    const char *d = WS_ROM_DIR "CARD";
    int k = 0;
    while (*d) p[k++] = *d++;
    p[k++] = (char)('1' + c);
    p[k++] = '.'; p[k++] = 'b'; p[k++] = 'i'; p[k++] = 'n'; p[k] = 0;
}

/* a card file's size, or 0 when it is not there or not a card */
static uint32_t card_size(int c)
{
    char path[32];
    uint8_t raw[64];
    struct head h;
    card_path(path, c);
    int fd = va_fs_open(path);
    if (fd < 0) return 0;
    int bad = read_head(fd, CARD_MAGIC, &h, raw) || le16(raw + 10) != (uint32_t)c + 1u || h.x_at < h.p_at + h.words * 2u
              || h.x_at > 64u * 1024u * 1024u;
    va_fs_close(fd);
    return bad ? 0 : ((h.x_at + BANK_BYTES + 15u) & ~15u);
}

/* WS.bin and the card files (wsrom.py): one allocation (the bare runtime gives only one) holds them, the banks and
 * the file buffer */
static int load_rom(void)
{
    uint8_t raw[64];
    struct head h;
    int fd = va_fs_open(WS_ROM_FILE);
    if (fd < 0) { fail("No ROM\\WS\\WS.bin"); return -1; }
    if (read_head(fd, ROM_MAGIC, &h, raw) || h.nw < WS_WAVES) { va_fs_close(fd); fail("Bad WS.bin"); return -1; }
    uint32_t csize[WS_CARDS], cards = 0;
    for (int c = 0; c < WS_CARDS; c++) cards += csize[c] = card_size(c);
    uint32_t rom = (h.p_at + h.words * 2u + 15u) & ~15u;
    uint32_t banks = 2u * WS_BANKS * sizeof(struct ws_bank);
    uint8_t *mem = va_fw_malloc(rom + cards + banks + FILE_MAX + 64u);
    if (!mem) { va_fs_close(fd); fail("No memory for ROM"); return -1; }
    mem = (uint8_t *)(((uintptr_t)mem + 15u) & ~(uintptr_t)15u);
    ws_state = WS_LOADING;
    va_load_begin(rom + cards);                 /* the ROM and every card: the menu's percentage */
    copy(mem, raw, 64);
    int bad = read_all(fd, mem + 64, h.p_at - 64u) || read_all(fd, mem + h.p_at, h.words * 2u);
    va_fs_close(fd);
    if (bad) { fail("ROM read error"); return -1; }
    const char *e = take_set(&ws_rom.set[0], mem, &h);
    if (e) { fail(e); return -1; }
    ws_rom.rate = le32(raw + 12);
    ws_rom.pcm_words = h.words;
    uint32_t c_at = le32(raw + 40);
    if (c_at < h.s_at + h.ns * 16u || (c_at & 3u) || c_at + 1828u > h.p_at || le32(mem + c_at) != 0x31565243u) {
        fail("Old WS.bin: rebuild it");                 /* "CRV1" */
        return -1;
    }
    ws_rom.eg_ticks = (const float *)(mem + c_at + 4);
    ws_rom.fall = ws_rom.eg_ticks + 100;
    ws_rom.lfo_rate = (const uint16_t *)(ws_rom.fall + 256);
    ws_rom.lfo_ticks = ws_rom.lfo_rate + 100;
    /* the cards: one that cannot be read is left out */
    uint8_t *at = mem + rom;
    for (int c = 0; c < WS_CARDS; c++) {
        card_bank[c] = 0;
        ws_rom.set[1 + c].nwaves = 0;
        if (!csize[c]) continue;
        char path[32];
        card_path(path, c);
        fd = va_fs_open(path);
        if (fd < 0) continue;
        bad = read_head(fd, CARD_MAGIC, &h, at) || read_all(fd, at + 64, h.x_at + BANK_BYTES - 64u);
        va_fs_close(fd);
        if (bad || ((h.x_at + BANK_BYTES + 15u) & ~15u) != csize[c] || take_set(&ws_rom.set[1 + c], at, &h)) {
            ws_rom.set[1 + c].nwaves = 0;
            continue;
        }
        card_bank[c] = at + h.x_at;
        ws_rom.pcm_words += h.words;
        at += csize[c];
    }
    ws_banks = (struct ws_bank *)(mem + rom + cards);
    factory = ws_banks + WS_BANKS;
    file_buf = (uint8_t *)(factory + WS_BANKS);
    zero(ws_banks, banks);
    return 0;
}

/* ---------- SysEx ---------- */

static void denibble(const uint8_t *p, uint8_t *out, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) out[i] = (uint8_t)((p[2 * i] & 15) | (p[2 * i + 1] & 15) << 4);
}

/* the start of a Wavestation message: F0 42 3n 28 in a .SYX file; in a Standard MIDI File the F0 is followed by the
 * message's length (1-4 bytes) before the 42. Returns the index of the 42, or -1. */
static int ws_message(const uint8_t *buf, uint32_t i, uint32_t len)
{
    if (buf[i] != 0xF0) return -1;
    for (uint32_t k = i + 1; k <= i + 5 && k + 4 < len; k++) {
        if (buf[k] == 0x42 && (buf[k + 1] & 0xF0) == 0x30 && buf[k + 2] == 0x28) return (int)k;
        if (k > i + 1 && !(buf[k - 1] & 0x80)) break;
    }
    return -1;
}

/* all data (50): system 75, multisets 16 x 81 ... the sizes in front of the banks are not documented well enough
 * to count on; the RAM1 / RAM2 banks are found from the end instead: the dump ends with RAM1, RAM2 performances,
 * RAM1, RAM2 patches, RAM1, RAM2 wave sequences, so they are the last (2 x 50 x 181 + 2 x 35 x 426 + 2 x 8784)
 * bytes. */
#define ALL_TAIL (2u * WS_NPERF * WS_PERF_SIZE + 2u * WS_NPATCH * WS_PATCH_SIZE + 2u * WS_SEQ_SIZE)

static int all_data(const uint8_t *body, uint32_t nib, struct ws_bank *banks, uint32_t *which)
{
    uint32_t n = nib / 2u;
    if (n < ALL_TAIL) return 0;
    const uint8_t *p = body + 2u * (n - ALL_TAIL);
    for (int b = 0; b < 2; b++, p += 2u * WS_NPERF * WS_PERF_SIZE) denibble(p, banks[b].perf, WS_NPERF * WS_PERF_SIZE);
    for (int b = 0; b < 2; b++, p += 2u * WS_NPATCH * WS_PATCH_SIZE) denibble(p, banks[b].patch, WS_NPATCH * WS_PATCH_SIZE);
    for (int b = 0; b < 2; b++, p += 2u * WS_SEQ_SIZE) denibble(p, banks[b].seq, WS_SEQ_SIZE);
    *which |= 3u;
    return 1;
}

int ws_parse_syx(const uint8_t *buf, uint32_t len, struct ws_bank *banks, uint32_t *which)
{
    int dumps = 0;
    for (uint32_t i = 0; i + 5 < len; i++) {
        int at = ws_message(buf, i, len);
        if (at < 0) continue;
        uint32_t e = (uint32_t)at + 4;
        while (e < len && buf[e] != 0xF7) e++;
        if (e >= len) break;
        const uint8_t *body = buf + at + 4;     /* after the function byte */
        uint32_t nib = e - (uint32_t)(at + 4);  /* to the F7, with the bank / number bytes and the checksum */
        int bank = nib ? wire2bank[body[0] & 15] : 0xFF;
        switch (buf[at + 3]) {
        case 0x4D:                              /* bank, 50 performances, checksum */
            if (bank < WS_BANKS && nib >= 2u + 2u * WS_NPERF * WS_PERF_SIZE) {
                denibble(body + 1, banks[bank].perf, WS_NPERF * WS_PERF_SIZE); *which |= 1u << bank; dumps++;
            }
            break;
        case 0x4C:
            if (bank < WS_BANKS && nib >= 2u + 2u * WS_NPATCH * WS_PATCH_SIZE) {
                denibble(body + 1, banks[bank].patch, WS_NPATCH * WS_PATCH_SIZE); *which |= 1u << bank; dumps++;
            }
            break;
        case 0x54:
            if (bank < WS_BANKS && nib >= 2u + 2u * WS_SEQ_SIZE) {
                denibble(body + 1, banks[bank].seq, WS_SEQ_SIZE); *which |= 1u << bank; dumps++;
            }
            break;
        case 0x49:                              /* bank, number, one performance */
            if (bank < WS_BANKS && body[1] < WS_NPERF && nib >= 3u + 2u * WS_PERF_SIZE) {
                denibble(body + 2, banks[bank].perf + body[1] * WS_PERF_SIZE, WS_PERF_SIZE); *which |= 1u << bank; dumps++;
            }
            break;
        case 0x40:
            if (bank < WS_BANKS && body[1] < WS_NPATCH && nib >= 3u + 2u * WS_PATCH_SIZE) {
                denibble(body + 2, banks[bank].patch + body[1] * WS_PATCH_SIZE, WS_PATCH_SIZE); *which |= 1u << bank; dumps++;
            }
            break;
        case 0x50:
            dumps += all_data(body, nib >= 1 ? nib - 1u : 0u, banks, which);
            break;
        }
        i = e;
    }
    return dumps;
}

/* ---------- the list ---------- */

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

static void list_entries(void)
{
    int n = 0;
    for (int b = 0; b < WS_BANKS; b++) {
        if (b == WS_CARD || (b >= WS_CARD1 && !card_bank[b - WS_CARD1])) continue;
        int k = 0;
        for (const char *s = ws_bank_names[b]; *s; s++) ws_entries[n].file[k++] = *s;
        ws_entries[n].file[k] = 0;
        listed_bank[n++] = (uint8_t)b;
    }
    nlisted = n;
    void *d = va_fs_opendir(WS_SYX_DIR);
    const int first = n;
    if (d) {
        const uint8_t *e;
        while ((e = va_fs_readdir(d)) && n < WS_FACTORY_BANKS + WS_CARDS + WS_MAX_FILES) {
            int len = (int)VA_DE_NAMELEN(e);
            const char *name = VA_DE_NAME(e);
            if (len >= WS_NAME || !is_syx(name, len)) continue;
            for (int k = 0; k < len; k++) ws_entries[n].file[k] = name[k];
            ws_entries[n].file[len] = 0;
            n++;
        }
        va_fs_closedir(d);
    }
    for (int i = first + 1; i < n; i++)
        for (int j = i; j > first && before(ws_entries[j].file, ws_entries[j - 1].file); j--)
            for (int k = 0; k < WS_NAME; k++) {
                char t = ws_entries[j].file[k]; ws_entries[j].file[k] = ws_entries[j - 1].file[k]; ws_entries[j - 1].file[k] = t;
            }
    ws_nentries = n;
    ws_listrev++;
}

static uint32_t read_file(const char *dir, const char *name)
{
    char path[WS_NAME + 16];
    int p = 0;
    while (*dir) path[p++] = *dir++;
    while (*name) path[p++] = *name++;
    path[p] = 0;
    int fd = va_fs_open(path);
    if (fd < 0) return 0;
    uint32_t len = 0;
    for (;;) {
        int got = va_fs_read(fd, file_buf + len, (int)(FILE_MAX - len > 65536u ? 65536u : FILE_MAX - len));
        if (got <= 0) break;
        len += (uint32_t)got;
        if (len >= FILE_MAX) break;
    }
    va_fs_close(fd);
    return len;
}

static int load_factory(void)
{
    uint32_t len = read_file(WS_ROM_DIR, "FACTORY.syx");
    zero(factory, WS_BANKS * sizeof(struct ws_bank));
    factory_has = 0;
    if (len) ws_parse_syx(file_buf, len, factory, &factory_has);
    for (int c = 0; c < WS_CARDS; c++) {
        const uint8_t *k = card_bank[c];
        if (!k) continue;
        struct ws_bank *b = &factory[WS_CARD1 + c];
        copy(b->perf, k, WS_NPERF * WS_PERF_SIZE);
        copy(b->patch, k + WS_NPERF * WS_PERF_SIZE, WS_NPATCH * WS_PATCH_SIZE);
        copy(b->seq, k + WS_NPERF * WS_PERF_SIZE + WS_NPATCH * WS_PATCH_SIZE, WS_SEQ_SIZE);
        factory_has |= 1u << (WS_CARD1 + c);
    }
    copy(ws_banks, factory, WS_BANKS * sizeof(struct ws_bank));
    return factory_has != 0;
}

static int named(const uint8_t *p) { return p[0] >= 0x20 && p[0] < 0x7F; }

static int count_named(const uint8_t *recs, int n, uint32_t size)
{
    int last = 0;
    for (int i = 0; i < n; i++) if (named(recs + (uint32_t)i * size)) last = i + 1;
    return last;
}

/* entry i into ws_banks: the factory, then a file over it */
static int load_entry(int i)
{
    ws_ready = 0;                       /* the engine drops its voices: their banks change */
    copy(ws_banks, factory, WS_BANKS * sizeof(struct ws_bank));
    entry_has = 0;
    if (i < nlisted) {
        entry_bank = listed_bank[i];
        entry_has = 1u << entry_bank;
    } else {
        uint32_t len = read_file(WS_SYX_DIR, ws_entries[i].file);
        if (!len) { fail("Cannot open file"); return -1; }
        /* a file loads into the banks it names; its single performances / patches into their places too */
        struct ws_bank *b = ws_banks;
        uint32_t which = 0;
        if (!ws_parse_syx(file_buf, len, b, &which) || !which) { fail("No WS data in file"); return -1; }
        entry_has = which;
        entry_bank = 0;
        while (entry_bank < WS_BANKS && !(which >> entry_bank & 1)) entry_bank++;
    }
    struct ws_bank *b = &ws_banks[entry_bank];
    ws_nperfs = count_named(b->perf, WS_NPERF, WS_PERF_SIZE);
    ws_npatches = count_named(b->patch, WS_NPATCH, WS_PATCH_SIZE);
    if (!ws_nperfs && !ws_npatches) { fail("No sounds in bank"); return -1; }
    ws_nsounds = ws_nperfs + ws_npatches;
    ws_entry = i;
    /* the name: the bank, or the file without ".syx" */
    const char *f = ws_entries[i].file;
    int k = 0, dot = i < nlisted ? ws_len(f) : ws_len(f) - 4;
    for (; k < dot && k < 16; f++) ws_entry_name[k++] = *f;
    ws_entry_name[k] = 0;
    ws_listrev++;
    return 0;
}

/* ---------- the sound ---------- */

static void name_of(const uint8_t *d, char *out)
{
    int i = 0;
    for (; i < 16; i++) out[i] = d[i] >= 0x20 && d[i] < 0x7F ? (char)d[i] : ' ';
    while (i > 0 && out[i - 1] == ' ') i--;
    out[i] = 0;
}

static char *two(char *o, int n)
{
    int t = n >= 90 ? 9 : n >= 80 ? 8 : n >= 70 ? 7 : n >= 60 ? 6 : n >= 50 ? 5 : n >= 40 ? 4 : n >= 30 ? 3 :
            n >= 20 ? 2 : n >= 10 ? 1 : 0;
    o[0] = (char)('0' + t);
    o[1] = (char)('0' + n - t * 10);
    return o + 2;
}

/* "P:Wave Dance": P patch, C performance (C as in every synth: the multi-part sounds); no number on the LCD, the
   PC program shows bank:program */
void ws_sound_name(int s, char *out)
{
    if (s < 0 || s >= ws_nsounds) { out[0] = 0; return; }
    int perf = s >= ws_npatches, n = perf ? s - ws_npatches : s;
    out[0] = perf ? 'C' : 'P';
    char *o = out + 1;
    *o++ = ':';
    const struct ws_bank *b = &ws_banks[entry_bank];
    name_of(perf ? b->perf + n * WS_PERF_SIZE : b->patch + n * WS_PATCH_SIZE, o);
}

void ws_sound_place(int s, char *out)
{
    const char *b = ws_bank_names[entry_bank];
    int k = 0;
    while (*b) out[k++] = *b++;
    out[k++] = ' ';
    const char *kind = s >= ws_npatches ? "perf " : "patch ";
    while (*kind) out[k++] = *kind++;
    *two(out + k, s >= ws_npatches ? s - ws_npatches : s) = 0;
}

/* the bank a record of bank home names with number e (exp2bank): in a card of the plugin, CARD is that card */
static int bank_of(int e, int home)
{
    int b = exp2bank[e & 15];
    return b == WS_CARD && home >= WS_CARD1 ? home : b;
}

/* the bank oscillator o of a patch of bank home names: its wave sequence's, or its waves' when it is a card */
static int osc_bank(const uint8_t *patch, int o, int home)
{
    const uint8_t *q = patch + PA_OSC + o * O_SIZE;
    int be = patch[PA_BANK_EXP];
    return bank_of((q[O_WAVE_BANK] & 3) + ((be >> (o + 4)) & 1 ? 8 : (be >> o) & 1 ? 4 : 0), home);
}

static void part_from_patch(struct ws_part *p, const uint8_t *patch, int home)
{
    copy(p->patch, patch, WS_PATCH_SIZE);
    for (int o = 0; o < 4; o++) {
        const uint8_t *q = patch + PA_OSC + o * O_SIZE;
        int bank = osc_bank(patch, o, home);
        int wave = (int)be16(q + O_WAVE) + (int8_t)q[O_WAVE_EXP];
        p->seq[o] = wave < 32 && bank < WS_BANKS ? ws_banks[bank].seq : 0;
        p->card[o] = (uint8_t)(bank >= WS_CARD1 && bank < WS_BANKS ? bank - WS_CARD1 + 1 : 0);
    }
    p->level = 99;
    p->output = 104;                    /* the patch's own buses */
    p->mode = 0x10 | 0x04 | 0x02;       /* local, poly, last-note priority */
    p->key_lo = 0; p->key_hi = 127; p->vel_lo = 1; p->vel_hi = 127;
    p->sustain = 1;
    p->transpose = p->detune = 0;
    p->delay_ms = 0;
}

static void select_sound(int s)
{
    ws_ready = 0;                       /* the engine drops its voices and keeps away from ws_cur */
    struct ws_sound *c = &ws_cur;
    const struct ws_bank *b = &ws_banks[entry_bank];
    if (s < ws_npatches) {
        const uint8_t *patch = b->patch + s * WS_PATCH_SIZE;
        c->patch_only = 1;
        c->nparts = 1;
        part_from_patch(&c->p[0], patch, entry_bank);
        zero(c->fx, sizeof c->fx);
        c->fx[0] = 0x80 | 25;           /* a patch alone: crossover chorus into a small hall (as RAM1's sounds use) */
        c->fx[1] = 3;
        name_of(patch, c->name);
    } else {
        const uint8_t *d = b->perf + (s - ws_npatches) * WS_PERF_SIZE;
        int n = 0;
        c->patch_only = 0;
        for (int k = 0; k < WS_PARTS; k++) {
            const uint8_t *t = d + PF_PART + k * PT_SIZE;
            if (t[PT_PATCH] >= WS_NPATCH || t[PT_BANK] > 3) continue;
            int bank = bank_of((t[PT_BANK] & 3) + ((t[PT_MODE] >> 6) & 3) * 4, entry_bank);
            if (bank >= WS_BANKS) continue;
            if (!((t[PT_MODE] >> 4) & 1)) continue;             /* MIDI only: plays nothing here */
            const uint8_t *patch = ws_banks[bank].patch + t[PT_PATCH] * WS_PATCH_SIZE;
            if (!named(patch)) continue;
            struct ws_part *p = &c->p[n++];
            part_from_patch(p, patch, bank);
            p->level = t[PT_LEVEL] > 99 ? 99 : t[PT_LEVEL];
            p->output = t[PT_OUTPUT];
            p->mode = t[PT_MODE];
            p->key_lo = t[PT_KEY_LO]; p->key_hi = t[PT_KEY_HI];
            p->vel_lo = t[PT_VEL_LO]; p->vel_hi = t[PT_VEL_HI];
            p->transpose = (int8_t)t[PT_TRANS];
            p->detune = (int8_t)t[PT_DETUNE];
            p->sustain = t[PT_SUSTAIN] != 0;
            p->delay_ms = (uint16_t)be16(t + PT_DELAY);
        }
        c->nparts = (uint8_t)n;
        copy(c->fx, d + PF_FX, sizeof c->fx);
        name_of(d, c->name);
    }
    ws_sound = s;
    ws_loads++;
    ws_ready = 1;
}

/* ---------- requests ---------- */

void ws_request_sound(int s) { want_multi = -1; want_sound = s; want_rev++; }
void ws_request_entry(int e) { want_entry = e; want_multi = -1; want_sound = 0; want_rev++; }
void ws_request_program(int e, int multi, int n) { if (e >= 0) want_entry = e; want_multi = multi; want_sound = n; want_rev++; }

void ws_service(void)
{
    if (have_rom < 0) {
        have_rom = !load_rom();
        if (have_rom) {
            list_entries();
            if (!load_factory() && ws_nentries == nlisted) { fail("No FACTORY.syx"); have_rom = 0; }
            else ws_state = WS_IDLE;
        }
    }
    if (have_rom <= 0 || want_rev == done_rev) return;
    uint32_t rev = want_rev;
    int e = want_entry, s = want_sound, multi = want_multi;
    if (e >= ws_nentries) e = ws_nentries - 1;
    if (e < 0) e = ws_entry >= 0 ? ws_entry : 0;
    if (e != ws_entry) {
        ws_state = WS_LOADING;
        if (load_entry(e)) { done_rev = rev; return; }
    }
    if (ws_entry >= 0 && ws_nsounds) {
        if (multi > 0) s = ws_nperfs ? ws_npatches + (s < ws_nperfs ? s : ws_nperfs - 1) : 0;
        else if (multi == 0 && ws_npatches && s >= ws_npatches) s = ws_npatches - 1;
        if (s < 0) s = 0;
        if (s >= ws_nsounds) s = ws_nsounds - 1;
        select_sound(s);
        ws_state = WS_OK;
    }
    done_rev = rev;
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int ws_busy(void) { return want_rev != done_rev || ws_state == WS_LOADING; }
