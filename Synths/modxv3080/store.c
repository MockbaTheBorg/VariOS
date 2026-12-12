/* Sample memory, bank files and patch loading. xv_service() runs in the CHLD task and is the only code that
 * touches files; panel and MIDI code only leave requests. Integer code only: no float, no libc, and no
 * division by a non-constant. The card file layout is described in Tools/rom/modxv3080/xvcard.py.
 *
 * Memory, from the bottom: tables of XV-5080.bin (the internal waves), tables of the current bank, waves of the current patch.
 * Only the waves the patch plays are read: a card file is 32 MB. */
#include "ui.h"
#include "modxv3080.h"
#include "patch.h"
#include "fs.h"
#include "remote_proto.h"
#ifndef VA_HOST
#include "varios.h"
#endif

#ifndef XV_ARENA_MAX
#define XV_ARENA_MAX (40u << 20)
#endif

#define DIR_PATH    "B:\\ROM\\XV\\"
#define INTERNAL    "XV-5080.bin"         /* the internal waves, and the XV-5080 plugin's patches */
#define HEADER      60
#define SAMPLE_SIZE 24
#define BLOCK       (1u << 20)
#define MAX_WAVES   1024                /* samples of one patch */
#define MAX_PATCHES 2048
_Static_assert(sizeof(struct xv_patch) == XV_PATCH_SIZE, "struct xv_patch has padding");

struct bank {
    char path[XV_PATH];
    char name[XV_BANK_NAME + 1];
    uint32_t nmulti, nsample, npatch, rate, audio;
    uint32_t nrhythm, rhythm;           /* rhythm sets, where their table starts in the file */
    uint8_t gtype[2], gid[2];           /* the wave groups of the file's own waves (type 0: none) */
    uint32_t first[2];                  /* the multisample each group's wave 1 is */
    const uint8_t *tables, *sample, *patch;
    const uint32_t *multi;              /* where each multisample's record starts, in tables */
};

/* where a patch's waves and record come from: the extra data of the patch bank (sdk/patch.h). Only bytes. */
struct source_ref {
    uint8_t kind;                       /* 1 = the record kept here, 2 = patch number of the file */
    uint8_t spare, patch_lo, patch_hi;
    char file[XV_NAME];
    uint8_t record[XV_PATCH_SIZE];
};

struct xv_loaded xv_cur;
volatile int xv_ready;
volatile uint32_t xv_blocks;
volatile uint32_t xv_loads;
volatile uint8_t xv_state;
volatile uint8_t xv_named;
char xv_name[17] = "Init";
volatile uint8_t xv_percent;
volatile uint32_t xv_listrev;
const char *volatile xv_error = "";
struct xv_bank_file xv_banks[XV_MAX_BANKS];
volatile int xv_nbanks, xv_bank, xv_npatches, xv_patchno;
char xv_bank_name[XV_BANK_NAME + 1];
uint32_t xv_used_bytes, xv_total_bytes;

static uint8_t *arena;
static uint32_t used, internal_mark, bank_mark, keys_mark;
static const struct xv_rkey *edit_keys;  /* the keys of the rhythm set in the edit buffer, 0 = a patch */
static struct bank internal, other, *current;  /* current: the tables the patch in the edit buffer takes waves from */
static char other_file[XV_NAME];        /* what `other` holds, "" = nothing */
static char source[XV_NAME];            /* the file `current` comes from */
static int have_internal;
static struct xv_wave waves[MAX_WAVES];
#define EXP_BYTES   0x7C00u             /* exponent table of one block, at block + 0x400 */
static uint8_t exps[EXP_BYTES];
static const struct bank *exp_bank;     /* what exps[] holds */
static uint32_t exp_block;

/* requests: each writer stores the value, then bumps the serial */
static volatile int req_patch, req_bank, req_pbank, req_program;
static volatile uint32_t serial_patch, serial_bank, serial_program, serial_waves, serial_revert, serial_ref;
static uint32_t done_patch, done_bank, done_program, done_waves, done_revert, done_ref;
static struct source_ref req_ref;

/* ---------- helpers ---------- */

uint32_t xv_udiv(uint32_t n, uint32_t d)
{
    uint32_t q = 0, r = 0;
    if (!d) return 0;
    for (int i = 31; i >= 0; i--) {
        uint32_t carry = r >> 31;
        r = r << 1 | ((n >> i) & 1u);
        if (carry || r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}

int xv_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static void copy(char *to, const char *from, int size)
{
    int i = 0;
    for (; i < size - 1 && from[i]; i++) to[i] = from[i];
    to[i] = 0;
}

static void bytes(void *to, const void *from, uint32_t n)
{
    volatile uint8_t *t = to;                   /* volatile: no memcpy from the compiler */
    const uint8_t *f = from;
    while (n--) *t++ = *f++;
}

static int compare(const char *a, const char *b)
{
    int i = 0;
    while (a[i] && lower(a[i]) == lower(b[i])) i++;
    return lower((unsigned char)a[i]) - lower((unsigned char)b[i]);
}

/* ---------- memory ---------- */

static void *alloc(uint32_t n)
{
    n = (n + 3u) & ~3u;
    if (n > xv_total_bytes - used) return 0;
    void *p = arena + used;
    used += n;
    xv_used_bytes = used;
    return p;
}

static void release(uint32_t mark) { used = mark; xv_used_bytes = used; }

/* ---------- files ---------- */

struct stream { int fd; uint32_t pos; const char *path; };

static int s_open(struct stream *s, const char *path)
{
    s->path = path;
    s->pos = 0;
    s->fd = va_fs_open(path);
    return s->fd < 0 ? -1 : 0;
}

static int s_read(struct stream *s, void *buf, uint32_t n)
{
    int got = va_fs_read(s->fd, buf, (int)n);
    if (got > 0) s->pos += (uint32_t)got;
    return got == (int)n ? 0 : -1;
}

static int s_goto(struct stream *s, uint32_t pos)
{
    static uint8_t skip[2048];
    if (pos == s->pos) return 0;
    if (va_fs_seek(s->fd, (int)pos, VA_SEEK_SET) == (int)pos) {
        s->pos = pos;
        return 0;
    }
    /* seek did not do it: read forward (reopening to go back) */
    if (pos < s->pos) {
        va_fs_close(s->fd);
        if (s_open(s, s->path)) return -1;
    }
    while (s->pos < pos) {
        uint32_t n = pos - s->pos > sizeof skip ? sizeof skip : pos - s->pos;
        if (s_read(s, skip, n)) return -1;
    }
    return 0;
}

/* ---------- banks ---------- */

static void scan(void)
{
    int n = 0;
    void *d = va_fs_opendir(DIR_PATH);
    if (!d) return;
    for (int guard = 0; guard < 4096 && n < XV_MAX_BANKS; guard++) {
        const uint8_t *de = va_fs_readdir(d);
        if (!de) break;
        uint32_t l = VA_DE_NAMELEN(de);
        if (l < 4 || l >= XV_NAME) continue;
        static char name[XV_NAME];
        for (uint32_t i = 0; i < l; i++) name[i] = VA_DE_NAME(de)[i];
        name[l] = 0;
        if (name[0] == '.' || compare(name + l - 4, ".bin")) continue;
        /* Internal.bin first, the others by name */
        int top = !compare(name, INTERNAL), at = n;
        while (at > 0 && compare(xv_banks[at - 1].file, INTERNAL) && (top || compare(name, xv_banks[at - 1].file) < 0)) {
            bytes(&xv_banks[at], &xv_banks[at - 1], sizeof xv_banks[0]);
            at--;
        }
        copy(xv_banks[at].file, name, XV_NAME);
        n++;
    }
    va_fs_closedir(d);
    xv_nbanks = n;
    xv_listrev++;
}

int xv_loading(void) { return xv_state == XV_LOADING; }

/* reads the header and the three tables of a file into sample memory; 0 = ok */
static int open_bank(struct bank *b, const char *file)
{
    static uint8_t h[HEADER];
    struct stream s;
    copy(b->path, DIR_PATH, XV_PATH);
    copy(b->path + xv_len(b->path), file, XV_PATH - xv_len(b->path));
    if (s_open(&s, b->path)) { xv_error = "File not found"; return -1; }
    int bad = s_read(&s, h, HEADER) || h[0] != 'X' || h[1] != 'V' || h[2] != 'C' || h[3] != '1';
    if (!bad) {
        b->nmulti = le16(h + 4);
        b->nsample = le16(h + 6);
        b->npatch = le16(h + 8);
        b->rate = le16(h + 10) * 100u;
        b->gtype[0] = (uint8_t)le16(h + 16);
        b->gid[0] = (uint8_t)le16(h + 18);
        b->gtype[1] = h[52];
        b->gid[1] = h[53];
        b->first[0] = 0;
        b->first[1] = le16(h + 54);
        b->nrhythm = le16(h + 14);
        b->rhythm = le32(h + 56);
        for (int i = 0; i < XV_BANK_NAME; i++) b->name[i] = (char)h[20 + i];
        b->name[XV_BANK_NAME] = 0;
        uint32_t multi_at = le32(h + 36), sample_at = le32(h + 40), patch_at = le32(h + 44);
        b->audio = le32(h + 48);
        /* a file without waves of its own (nmulti 0) holds patches for the internal waves */
        bad = le16(h + 12) != XV_PATCH_SIZE || b->nmulti > 4096 || b->nsample > 16384 || !b->nmulti != !b->nsample ||
              (!b->npatch && compare(file, INTERNAL)) || b->npatch > MAX_PATCHES || !b->rate || multi_at != HEADER || sample_at < multi_at ||
              patch_at != sample_at + b->nsample * SAMPLE_SIZE || b->first[1] > b->nmulti ||
              b->nrhythm > b->npatch || (b->nrhythm && b->rhythm < b->audio);
        uint32_t tables_end = patch_at + b->npatch * XV_PATCH_SIZE;
        bad = bad || b->audio < tables_end || b->audio > tables_end + 3;
        if (!bad) {
            uint32_t size = b->audio - HEADER;
            uint8_t *t = alloc(size);
            uint32_t *index = alloc(b->nmulti * 4u + 4u);
            if (!t || !index) { xv_error = "No memory"; va_fs_close(s.fd); return -1; }
            bad = s_read(&s, t, size);
            b->tables = t;
            b->sample = t + (sample_at - HEADER);
            b->patch = t + (patch_at - HEADER);
            b->multi = index;
            /* the multisample records have their own lengths: name, zone count, 4 bytes a zone */
            uint32_t at = 0, end = sample_at - HEADER;
            for (uint32_t m = 0; m < b->nmulti && !bad; m++) {
                index[m] = at;
                if (at + 14 > end) { bad = 1; break; }
                uint32_t n = le16(t + at + 12);
                at += 14 + 4 * n;
                bad = n > XV_ZONES || at > end;
            }
        }
    }
    va_fs_close(s.fd);
    if (bad) { xv_error = "Bad file"; return -1; }
    return 0;
}

static void silence(void)
{
    xv_ready = 0;
    xv_loads++;
#ifndef VA_HOST
    /* nothing may play from memory that is about to be reused: wait until the render has seen xv_ready = 0 */
    uint32_t from = xv_blocks;
    for (uint32_t spin = 0; spin < 20000000u && xv_blocks - from < 2; spin++) { }
#endif
}

/* makes the tables of a file the current ones (call after silence()) */
static int use_source(const char *file)
{
    current = 0;
    if (have_internal && !compare(file, INTERNAL)) {
        current = &internal;
    } else if (other_file[0] && !compare(file, other_file)) {
        current = &other;
    } else {
        other_file[0] = 0;
        release(internal_mark);
        if (!open_bank(&other, file)) {
            copy(other_file, file, XV_NAME);
            current = &other;
        }
        bank_mark = used;
    }
    if (!current) { source[0] = 0; return -1; }
    copy(source, file, XV_NAME);
    return 0;
}

/* chooses a bank; no patch of it is loaded yet. 0 = ok */
static int select_bank(int n)
{
    if (n < 0 || n >= xv_nbanks) return -1;
    silence();
    release(bank_mark);
    edit_keys = 0;
    keys_mark = bank_mark;
    xv_bank = n;
    xv_npatches = 0;
    xv_bank_name[0] = 0;
    xv_listrev++;
    if (use_source(xv_banks[n].file)) { xv_state = XV_ERROR; return -1; }
    keys_mark = used;
    copy(xv_bank_name, current->name, sizeof xv_bank_name);
    xv_npatches = (int)current->npatch;
    xv_listrev++;
    return 0;
}

void xv_patch_name(int patch, char *out)
{
    int i = 0;
    const uint8_t *p = 0;
    if (patch >= 0 && patch < xv_npatches) {
        if (current && !compare(source, xv_banks[xv_bank].file) && (uint32_t)patch < current->npatch)
            p = current->patch + (uint32_t)patch * XV_PATCH_SIZE;
    }
    if (p) for (; i < 12; i++) out[i] = (char)p[i];
    out[i] = 0;
}

/* ---------- waves ---------- */

struct job { const struct bank *b; uint32_t id; };

static void reverse(int16_t *d, uint32_t n)
{
    for (uint32_t i = 0, j = n; i + 1 < j; i++) {
        int16_t t = d[i];
        d[i] = d[--j];
        d[j] = t;
    }
}

/* Reads one sample and decodes it to 16 bit. Loop types: 0 forward, 1 ping-pong (unrolled to a forward loop),
 * 2 one-shot, 4 / 5 / 6 reversed one-shot (the emulated JV-880 plays 4 and 5 once through too).
 *
 * Ping-pong is not a mirror image of the audio. The chip reads the deltas backwards and goes on adding them, each
 * end of the loop twice (Nuked-SC55, pcm.cpp), so behind frame k of the way back stands 2 end - audio[k - 1].
 * The deltas of such a loop sum to zero, which makes the period of twice the loop close. */
static int load_wave(struct stream *s, const struct bank *b, uint32_t id, struct xv_wave *w)
{
    const uint8_t *r = b->sample + id * SAMPLE_SIZE;
    uint32_t start = le32(r), loop = le32(r + 4), end = le32(r + 8);
    int type = r[12];
    uint32_t low = loop < start ? loop : start;
    if (low > end || start > end || loop > end || (low >> 20) != (end >> 20) || (low & (BLOCK - 1)) < 0x8000u) {
        xv_error = "Bad sample";
        return -1;
    }
    uint32_t aligned = low & ~15u, frames = ((end - aligned) >> 4) + 1;
    uint32_t block = aligned & ~(BLOCK - 1);
    uint32_t first = (aligned - block - 0x8000u) >> 4;      /* nibble number in the exponent table */
    int pingpong = type == 1;

    uint32_t decoded = 16u * frames;
    uint32_t span = end - loop;
    /* room for the decoded audio, or for the unrolled ping-pong loop, and the guard frame */
    uint32_t room = decoded + (pingpong ? span + 1 : 0) + 4;
    int16_t *d = alloc(room * 2);
    if (!d) { xv_error = "No memory"; return -1; }
    if (exp_bank != b || exp_block != block) {
        exp_bank = 0;
        if (s_goto(s, b->audio + block + 0x400u) || s_read(s, exps, EXP_BYTES)) goto bad;
        exp_bank = b;
        exp_block = block;
    }
    /* the deltas go to the upper half of the destination and are expanded forwards */
    uint8_t *raw = (uint8_t *)d + decoded;
    if (s_goto(s, b->audio + aligned) || s_read(s, raw, decoded)) goto bad;
    int32_t acc = 0;
    for (uint32_t f = 0; f < frames; f++) {
        uint32_t n = first + f;
        int e = exps[n >> 1] >> ((n & 1) << 2) & 15;
        for (uint32_t i = 16 * f; i < 16 * f + 16; i++) {
            acc += (int32_t)((uint32_t)(int32_t)(int8_t)raw[i] << e);
            int32_t v = acc >> 1;                           /* 24-bit output is acc << 7; keep the top 16 bits */
            d[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }

    uint32_t from = start - aligned, ls = loop - aligned, len = end - aligned + 1;
    /* the plugin adds up the deltas from the sample's start, not from the frame before it: what came first is an
     * offset (measured: a DC the sample keeps) */
    if (start > aligned) {
        int32_t base = d[from - 1];
        for (uint32_t i = 0; i < len; i++) {
            int32_t v = d[i] - base;
            d[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    w->looped = type < 2 && loop < end;
    if (type >= 4) {                                        /* reversed */
        len -= from;
        for (uint32_t i = 0; i < len; i++) d[i] = d[i + from];
        reverse(d, len);
        from = ls = 0;
    }
    if (w->looped && pingpong) {                            /* append the way back */
        int32_t top = d[len - 1];
        uint32_t out = len;
        for (uint32_t k = len; k-- > ls; ) {
            int32_t v = 2 * top - (k ? d[k - 1] : 0);
            d[out++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        len = out;
    }
    if (!w->looped) ls = from;
    d[len] = w->looped ? d[ls] : 0;
    uint32_t base = ls < from ? ls : from;                  /* the loop may begin before the sample does */
    w->data = d + base;
    w->start = from - base;
    w->loop_start = ls - base;
    w->loop_end = len - base;
    w->root = r[13] & 127;
    w->volume = r[14] & 127;
    /* 1024 = in tune, 0.1 cent steps, larger = the sample is flat. The loop has its own correction on top. */
    w->tune = (int32_t)le16(r + 16) - 1024;
    w->loop_tune = (int32_t)le16(r + 18) - 1024;
    w->rate = le16(r + 20) ? le16(r + 20) * 100u : b->rate;
    release((uint32_t)((uint8_t *)(d + len + 1) - arena + 3) & ~3u);
    return 0;
bad:
    xv_error = "Read error";
    return -1;
}

static int newer_request(void)
{
    return serial_patch != done_patch || serial_bank != done_bank || serial_program != done_program ||
           serial_waves != done_waves || serial_revert != done_revert || serial_ref != done_ref;
}

/* Wave `side` (0 left or mono, 1 right) of tone t: its multisample record, 0 = none. Wave group type 0 = the
 * internal waves of XV-5080.bin, whatever the id (the XV-5080 plugin plays ids 1 and 2 alike); any other group
 * comes from the chosen file, when it holds that group (an SRX card, type 1 or 2, with the plugin's id). */
static const uint8_t *multisample(const struct xv_patch *p, int t, int side, const struct bank **b)
{
    const struct xv_tone *tone = &p->t[t];
    uint32_t w = side ? tone->wave_r : tone->wave_l, ms = w - 1u;
    if (!p->tmt.tone_switch[t] || !w) return 0;
    *b = 0;
    if (tone->wave_group_type == 0) {
        if (have_internal) *b = &internal;
    } else if (current) {
        for (int g = 0; g < 2; g++)
            if (current->gtype[g] && current->gtype[g] == tone->wave_group_type &&
                current->gid[g] == tone->wave_group_id) {
                *b = current;
                ms += current->first[g];
            }
    }
    if (!*b || ms >= (*b)->nmulti) return 0;
    return (*b)->tables + (*b)->multi[ms];
}

/* zone k of a multisample joins the zones z, and its sample the load jobs; 0 = the zone is unused */
static int add_zone(struct xv_zones *z, const struct bank *b, const uint8_t *m, int k, struct job *job, int *njobs)
{
    const uint8_t *e = m + 14 + 4 * k;
    uint32_t id = le16(e + 2);
    if (id >= b->nsample || z->n >= XV_ZONES) return 0;
    int j = 0;
    while (j < *njobs && (job[j].b != b || job[j].id != id)) j++;
    if (j == *njobs) {
        if (j >= MAX_WAVES) return 0;
        job[j].b = b, job[j].id = id, (*njobs)++;
    }
    z->hikey[z->n] = e[0];
    z->wave[z->n] = &waves[j];
    z->n++;
    return 1;
}

/* the patch bank's name buffer follows the edit buffer */
static void take_name(void)
{
    int n = 0;
    for (; n < 12; n++) xv_name[n] = xv_edit.name[n] ? xv_edit.name[n] : ' ';
    while (n > 0 && xv_name[n - 1] == ' ') n--;
    for (; n < 17; n++) xv_name[n] = 0;
}

/* the keys of rhythm set n of bank b (when it is one) into sample memory, above the bank's tables; 0 = ok */
static int fetch_keys(const struct bank *b, int n)
{
    static uint8_t entry[4];
    const uint32_t size = 4u + XV_RKEYS * XV_RKEY_SIZE;
    struct stream s;
    edit_keys = 0;
    keys_mark = used;
    if (!b->nrhythm) return 0;
    if (s_open(&s, b->path)) { xv_error = "File not found"; return -1; }
    int bad = 0;
    for (uint32_t i = 0; i < b->nrhythm && !bad && !edit_keys; i++) {
        bad = s_goto(&s, b->rhythm + i * size) || s_read(&s, entry, 4) || le16(entry + 2) != XV_RKEY_SIZE;
        if (bad || le16(entry) != (uint32_t)n) continue;
        struct xv_rkey *k = alloc(XV_RKEYS * XV_RKEY_SIZE);
        if (!k) { va_fs_close(s.fd); xv_error = "No memory"; return -1; }
        bad = s_read(&s, k, XV_RKEYS * XV_RKEY_SIZE);
        edit_keys = k;
    }
    va_fs_close(s.fd);
    if (bad) { edit_keys = 0; release(keys_mark); xv_error = "Bad file"; return -1; }
    keys_mark = used;
    return 0;
}

/* puts patch n of the chosen bank into the edit buffer; 0 = ok */
static int fetch_patch(int n)
{
    if (n < 0 || n >= xv_npatches) return -1;
    const uint8_t *record = 0;
    const char *file = xv_banks[xv_bank].file;
    silence();
    release(bank_mark);
    if (use_source(file)) { xv_state = XV_ERROR; return -1; }
    if ((uint32_t)n >= current->npatch) { xv_state = XV_ERROR; return -1; }
    record = current->patch + (uint32_t)n * XV_PATCH_SIZE;
    if (fetch_keys(current, n)) { xv_state = XV_ERROR; return -1; }
    xv_patchno = n;
    bytes(&xv_edit, record, XV_PATCH_SIZE);
    xv_named = 0;
    take_name();
    xv_params_view();
    return 0;
}

/* loads the waves the edit buffer asks for and lets it play */
/* the sample memory load_wave() takes for a sample */
static uint32_t wave_bytes(const struct bank *b, uint32_t id)
{
    const uint8_t *r = b->sample + id * SAMPLE_SIZE;
    uint32_t start = le32(r), loop = le32(r + 4), end = le32(r + 8);
    uint32_t low = loop < start ? loop : start;
    if (low > end || loop > end) return 0;
    uint32_t frames = ((end - (low & ~15u)) >> 4) + 1;
    return ((16u * frames + (r[12] == 1 ? end - loop + 1 : 0) + 4) * 2 + 3) & ~3u;
}

/* a rhythm set: the wave of each key's layers, the zone its fixed pitch falls in (as start() in engine.c finds) */
static int plan_keys(struct xv_loaded *p, int sides, struct job *job)
{
    static struct xv_zones z;
    static struct xv_patch one;         /* multisample() takes a patch: the layer as its tone 1 */
    int njobs = 0;
    one.tmt.tone_switch[0] = 1;
    for (int k = 0; k < XV_RKEYS; k++) {
        for (int l = 0; l < 4; l++) {
            const struct xv_tone *t = &p->keys[k].t[l];
            bytes(&one.t[0], t, sizeof *t);
            for (int side = 0; side < 2; side++) {
                const struct bank *b;
                const uint8_t *m = p->keys[k].wave_switch[l] && side < sides ? multisample(&one, 0, side, &b) : 0;
                p->kwave[k][l][side] = 0;
                if (!m) continue;
                int key = (int)t->coarse - 64 + 60, n = (int)le16(m + 12), i = 0;
                if (key < 0) key = 0;
                if (key > 127) key = 127;
                while (i < n - 1 && key > m[14 + 4 * i]) i++;
                z.n = 0;
                if (n && add_zone(&z, b, m, i, job, &njobs)) p->kwave[k][l][side] = z.wave[0];
            }
        }
    }
    return njobs;
}

/* the zones of the patch p into its tones' waves, with `sides` waves a tone (1: the left ones only) and the first
 * `tones` tones; returns the samples to load */
static int plan(struct xv_loaded *p, int sides, int tones, struct job *job)
{
    int njobs = 0;
    if (p->keys) return plan_keys(p, sides, job);
    for (int t = 0; t < 4; t++) {
        for (int side = 0; side < 2; side++) {
            const struct bank *b;
            const uint8_t *m = side < sides && t < tones ? multisample(&p->patch, t, side, &b) : 0;
            p->wave[t][side].n = 0;
            if (!m) continue;
            uint32_t n = le16(m + 12);
            for (uint32_t k = 0; k < n; k++) add_zone(&p->wave[t][side], b, m, (int)k, job, &njobs);
        }
    }
    return njobs;
}

static void load_waves(void)
{
    static struct job job[MAX_WAVES];
    static struct xv_loaded next;
    if (!current) return;
    silence();
    release(keys_mark);
    exp_bank = 0;
    xv_state = XV_LOADING;
    xv_percent = 0;
    bytes(&next.patch, &xv_edit, XV_PATCH_SIZE);
    next.keys = edit_keys;

    /* A stereo patch that does not fit plays its left waves only (SRX pianos are larger than the memory), and if
     * that is still too much, its first tones only */
    int njobs = 0;
    for (int fit = 8; fit > 1; fit--) {
        njobs = plan(&next, fit > 4 ? 2 : 1, fit > 4 ? 4 : fit, job);
        uint32_t need = 0;
        for (int i = 0; i < njobs; i++) need += wave_bytes(job[i].b, job[i].id);
        if (need <= xv_total_bytes - used) break;
    }

    /* by file, then in file order: backward seeks may be slow */
    static uint16_t order[MAX_WAVES];
    for (int i = 0; i < njobs; i++) {
        uint32_t key = le32(job[i].b->sample + job[i].id * SAMPLE_SIZE);
        int at = i;
        while (at > 0) {
            const struct job *p = &job[order[at - 1]];
            if (p->b < job[i].b || (p->b == job[i].b && le32(p->b->sample + p->id * SAMPLE_SIZE) <= key)) break;
            order[at] = order[at - 1];
            at--;
        }
        order[at] = (uint16_t)i;
    }
    struct stream s;
    const struct bank *open = 0;
    int failed = 0;
    for (int i = 0; i < njobs && !failed; i++) {
        const struct job *j = &job[order[i]];
        if (j->b != open) {
            if (open) va_fs_close(s.fd);
            open = 0;
            if (s_open(&s, j->b->path)) { xv_error = "File not found"; failed = 1; break; }
            open = j->b;
        }
        failed = load_wave(&s, j->b, j->id, &waves[order[i]]);
        xv_percent = (uint8_t)xv_udiv((uint32_t)(i + 1) * 99u, (uint32_t)njobs);
        va_load_set(xv_percent);                        /* the menu's "Loading... NN%" */
        if (newer_request()) break;                         /* give up: the newer request loads again */
    }
    if (open) va_fs_close(s.fd);
    if (failed) { xv_state = XV_ERROR; return; }
    if (newer_request()) return;
    bytes(&xv_cur, &next, sizeof next);
    bytes(&xv_cur.patch, &xv_edit, XV_PATCH_SIZE);          /* with what was changed during the load */
    xv_percent = 100;
    xv_state = XV_OK;
    xv_ready = 1;
    xv_patch_loads++;
}

volatile uint32_t xv_patch_loads;

/* ---------- requests ---------- */

void xv_request_patch(int patch) { xv_params_patch(); req_patch = patch; serial_patch++; }
void xv_request_bank(int bank) { xv_params_patch(); req_bank = bank; serial_bank++; }
void xv_request_program(int bank, int patch)
{
    /* the patch that is playing, asked for again, keeps its settings */
    if (!(xv_ready && !xv_named && patch == xv_patchno && (bank < 0 || bank == xv_bank))) xv_params_patch();
    req_pbank = bank;
    req_program = patch;
    serial_program++;
}
void xv_request_waves(void) { serial_waves++; }
void xv_request_revert(void) { xv_params_patch(); serial_revert++; }

/* ---------- patches of our bank (sdk/patch.h) ---------- */

void xv_rename(void)                    /* xv_name -> the playing patch (the XV-3080's names have 12 characters) */
{
    int end = 0;
    for (int i = 0; i < 12; i++) {
        if (!xv_name[i]) end = 1;
        xv_edit.name[i] = end ? ' ' : xv_name[i];
        xv_cur.patch.name[i] = xv_edit.name[i];
    }
}

/* loading a patch: the loader gets the request, the knobs of the bank's values follow */
void xv_apply_patch(const uint8_t *v, const uint8_t *extra, int extra_len)
{
    if (extra_len >= (int)sizeof req_ref) {
        bytes(&req_ref, extra, sizeof req_ref);
        req_ref.file[XV_NAME - 1] = 0;
        serial_ref++;
    }
    for (int p = 0; p < P_TONE; p++) xv_set(p, v[p]);
}

int xv_capture_patch(uint8_t *extra)
{
    struct source_ref *r = (struct source_ref *)extra;
    if (!source[0] || xv_state != XV_OK) return -1;
    for (unsigned i = 0; i < sizeof *r; i++) extra[i] = 0;
    copy(r->file, source, XV_NAME);
    if (edit_keys) {                    /* a rhythm set: kept as its place in the file (the keys are not edited) */
        r->kind = 2;
        r->patch_lo = (uint8_t)xv_patchno;
        r->patch_hi = (uint8_t)(xv_patchno >> 8);
        xv_named = 1;
        return (int)sizeof *r;
    }
    r->kind = 1;
    xv_rename();
    bytes(r->record, &xv_edit, XV_PATCH_SIZE);
    xv_named = 1;                       /* saved: it is one of ours now */
    return (int)sizeof *r;
}

_Static_assert(sizeof(struct source_ref) == 4 + XV_NAME + XV_PATCH_SIZE, "params.c sizes the bank by this");

static void load_ref(void)
{
    static struct source_ref r;
    bytes(&r, &req_ref, sizeof r);
    if (r.kind == 2) {                          /* a patch of a file: as if chosen from the list */
        for (int i = 0; i < xv_nbanks; i++) {
            if (compare(xv_banks[i].file, r.file)) continue;
            int n = r.patch_lo | r.patch_hi << 8;
            if (select_bank(i)) return;
            if (!fetch_patch(n)) load_waves();
            return;
        }
        xv_error = "No such file";
        xv_state = XV_ERROR;
        return;
    }
    if (r.kind != 1) return;
    silence();
    release(bank_mark);
    if (use_source(r.file)) { xv_state = XV_ERROR; return; }
    edit_keys = 0;
    keys_mark = used;
    bytes(&xv_edit, r.record, XV_PATCH_SIZE);
    xv_named = 1;
    xv_rename();
    xv_params_view();
    load_waves();
}

/* the first patch of the chosen bank that there is */
static void load_first(void)
{
    if (!fetch_patch(0)) load_waves();
    else xv_state = XV_ERROR;
}

static void start(void)
{
    for (uint32_t size = XV_ARENA_MAX; size >= (4u << 20); size -= 4u << 20) {
        arena = va_fw_malloc(size);
        /* the allocator carves from the top of the heap, next to the boot stack: leave the last 256 KB alone */
        if (arena) { xv_total_bytes = size - 0x40000u; break; }
    }
    if (!arena) { xv_error = "No memory"; xv_state = XV_ERROR; return; }
    scan();
    if (!xv_nbanks) { xv_error = "No ROM\\XV files"; xv_state = XV_ERROR; return; }
    if (!compare(xv_banks[0].file, INTERNAL)) have_internal = !open_bank(&internal, INTERNAL);
    if (!compare(xv_banks[0].file, INTERNAL) && (!have_internal || !internal.npatch)) {
        /* the internal waves without patches of their own (made from a card's plugin): not in the bank list */
        for (int i = 1; i < xv_nbanks; i++) bytes(&xv_banks[i - 1], &xv_banks[i], sizeof xv_banks[0]);
        xv_nbanks--;
        xv_listrev++;
        if (!xv_nbanks) { xv_error = "No ROM\\XV files"; xv_state = XV_ERROR; return; }
    }
    if (have_internal) copy(source, INTERNAL, XV_NAME);
    if (!have_internal) release(0);
    internal_mark = bank_mark = used;
}

void xv_service(void)
{
    static int started;
    if (!started) {
        started = 1;
        start();
    }
    if (!arena || !xv_nbanks) return;
    for (int guard = 0; guard < 8 && newer_request(); guard++) {
        if (serial_bank != done_bank) {
            done_bank = serial_bank;
            if (!select_bank(req_bank)) load_first();
        } else if (serial_program != done_program) {
            done_program = serial_program;
            int bank = req_pbank, patch = req_program, changed = 0;
            if (bank >= 0 && (bank != xv_bank || !xv_npatches)) {
                if (select_bank(bank)) continue;
                changed = 1;
            }
            if (!changed && xv_ready && !xv_named && patch == xv_patchno) continue;
            if (!fetch_patch(patch)) load_waves();
            else if (changed) load_first();                 /* a bank without that patch */
        } else if (serial_patch != done_patch) {
            done_patch = serial_patch;
            if (!fetch_patch(req_patch)) load_waves();
        } else if (serial_ref != done_ref) {
            done_ref = serial_ref;
            load_ref();
        } else if (serial_revert != done_revert) {
            done_revert = serial_revert;
            if (!fetch_patch(xv_patchno)) load_waves();
        } else if (serial_waves != done_waves) {
            done_waves = serial_waves;
            load_waves();
        }
    }
    /* a request can cancel a load without starting another one: load again */
    if (xv_state == XV_LOADING && !newer_request()) load_waves();
}

/* a sound is loading or asked for (the menu shows "Loading...", the runtime holds MIDI back) */
int xv_busy(void) { return newer_request() || xv_state == XV_LOADING; }
